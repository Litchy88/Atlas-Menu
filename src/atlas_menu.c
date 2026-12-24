// Atlas Menu : le menu commun des mods, dans sa propre fenêtre transparente. Le jeu est en pause tant qu'il est ouvert.
#include <windows.h>
#include <math.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <gdiplus.h>
#include "vise.h"
#include "atlas_link.h"
#include "shop.h"
#include "pad.h"

#define VERSION "1.3.0"
#ifndef PAD_STATE
#define PAD_STATE(now) pad_state(now)
#endif
#ifndef SERVE_MAX
#define SERVE_MAX 60000
#endif
#define SET_GAME_PAUSED 0xD74E21B50513F772ULL // un booléen ; essayée en jeu 1.0.2.1 le 23 décembre 2026
// La pause arrête tous les scripts du jeu sauf celui qui la demande (lu dans le code du jeu). Si celui-là finit, VISE ne
// nous appelle plus et rien ne peut rendre le jeu : ne la demander que depuis un script qui nous appelle sans interruption.
#define THIS_SCRIPT_ID 0x9410969FAAADA3CBULL
#define DISABLE_CONTROL 0xF863094301664992ULL // groupe, nom de la commande, oui ; vaut pour un tick
#define STEADY 10 // ticks de suite, un tiers de seconde

static const vise_host_api_v1 *host;
static vise_handle_t ticking;
static HANDLE worker, stopping;
// Fil d'affichage vers fil de script. beat prouve que le menu vit encore ; menu_at, que le clavier doit rester coupé.
static volatile LONG menu_open, beat, menu_at;
static volatile LONG serving; static DWORD served; // un mod a fermé le menu pour se servir de l'écran (placement) : le jeu reste en pause
static volatile LONG ticked; // l'inverse : le jeu tourne
// Message du fil d'affichage, écrit dans vise.log par le fil de script.
static char note[160]; static volatile LONG noted;
// Fil de script seulement.
static volatile LONG held; static int refused; static unsigned still, same, waited; static uint32_t script; static DWORD since; // held : c'est nous qui tenons la pause
static void (*block)(uint32_t);

// Pages et réglages : fil d'affichage seulement.
enum { HOME, SETTINGS, SHOP, MOD }; // MOD + n : page du mod n
enum { COLOUR, LANGUAGE, OPTIONS };
static const struct { const char *key; int max; } options[OPTIONS] = {{"Couleur", 6}, {"Langue", 1}};
static int opt[OPTIONS], page, selected; static unsigned by_pad; // boutons de la dernière commande, 0 = clavier
static wchar_t ini[MAX_PATH];
// Mods trouvés à l'ouverture, gardés en mémoire jusqu'à la fermeture. Fil d'affichage seulement.
#define MODS 3
#define MOD_ROWS 16 // au-delà, la page sortirait de l'écran
static const wchar_t *const mod_files[MODS] = {L"VI_Speedometer.asi", L"VI_Ringtones.asi", L"VI_Markers.asi"};
static struct { HMODULE m; const atlas_link *link; } links[MODS]; static int link_count, with_map;
static unsigned draws;
// Leonida Atlas, par messages VISE : elle a répondu ; il faut l'ouvrir dès que le jeu est reparti.
static volatile LONG phone_asked; // heure du choix de notre icône dans le téléphone, 0 = non
static volatile LONG map_here, map_wanted; static vise_handle_t listening; static DWORD greeted;

// Vrai aussi si l'autre fil vient d'écrire une heure plus récente que la nôtre.
static int recent(LONG then, int ms) { return (int)(GetTickCount() - (DWORD)then) < ms; }
static void say(const char *m) { host->log(host->ctx, VISE_LOG_INFO, (vise_str_view_t){m, strlen(m)}); }
static int freeze(int yes) {
    vise_native_ctx_v1 c = {.size = sizeof c, .arg_count = 1, .args = {(uint64_t)yes}};
    return host->invoke_native(host->ctx, SET_GAME_PAUSED, &c) == VISE_OK;
}
// Le jeu garde les boutons appuyés pendant la pause et les joue à la reprise : Croix faisait sauter, Rond s'accroupir (vidéo du
// 23 décembre 2026). Commandes que nos boutons déclenchent, nommées par ui_kit_game.luau de VISE. La carte fait pareil.
static void hold_controls(void) {
    static const uint32_t names[] = {
        0x4CF871D0, 0x0F39B3D4, 0x972F8D1E, 0xE8342FF2, 0x580C4473, 0xF1301666, // téléphone, radar, personnages, infos, HUD, phares
        0xD9D0E1C0, 0x8FFC75D6, 0xCEFD9220, 0xB2F377E8, 0xE30CD707, 0xDE794E3E, 0xDB096B85, 0x06052D11, // saut, course, monter, coup, recharger, abri, accroupi, plongeon
        0x7DCA9C75, 0xB73BCA77, 0xF19BE385, 0xCEE12B50, 0xD0842EDF, 0xF78D7337, 0x7F8D09B8, 0x9959A6F0, // parler, actions, capacité, armes, caméra, regard arrière
        0xF6BB7378, 0x424BD2D2, 0xFEFAB9B4, 0x65D24C98, 0x22E0F7E7, 0x9785CE13, 0x889A626F, // interagir, descendre, frein à main, radio, arme du véhicule
        0x911CB09E, 0x0DC15ADD, 0x6319DB71, 0x4403F97F, 0xB1DA5574, 0x05CA7C52, 0xAD7FCC5B, 0x1AF81D9E, 0xA65EBAB4, 0x65F9EC5B, 0x82A9B758, 0xDEB34313, // menus et téléphone : haut, bas, gauche, droite
        0x43DBF61F, 0x37933367, 0xC7B5340A, 0x308588E6, 0x22A3B800, 0x156F7119}; // choisir, retour
    static int told; int refused_one = 0;
    for (unsigned i = 0; i < 2 * sizeof names / sizeof *names; i++) { // groupes 0 et 2 : personnage, menus
        vise_native_ctx_v1 c = {.size = sizeof c, .arg_count = 3, .args = {i & 1 ? 2 : 0, names[i / 2], 1}};
        refused_one |= host->invoke_native(host->ctx, DISABLE_CONTROL, &c) != VISE_OK;
    }
    if (refused_one && !told) { told = 1; say("[Atlas_Menu] VISE refused to hold the controls: a button may act when the menu closes"); }
}
static void follow_script(void) { // same : ticks de suite depuis le même script
    vise_native_ctx_v1 c = {.size = sizeof c}; uint32_t id = 0;
    if (host->invoke_native(host->ctx, THIS_SCRIPT_ID, &c) == VISE_OK && c.return_count) id = (uint32_t)c.returns[0];
    same = id && id == script ? same + 1 : id != 0; script = id;
}
static void VISE_CALL map_ready(void *user, vise_str_view_t name, vise_str_view_t payload) { (void)user; (void)name; (void)payload; map_here = 1; }
#define TELL(name) host->emit_event(host->ctx, (vise_str_view_t){name, sizeof name - 1}, (vise_str_view_t){"", 0}, VISE_EVENT_EMIT_EXCLUDE_SELF)
static void talk_to_map(void) {
    if (!listening.id) return; // VISE ancien : pas de messages
    if (!map_here && GetTickCount() - greeted >= 2000) { greeted = GetTickCount(); TELL("atlas_menu.hello"); } // la carte peut se charger après nous
    if (map_wanted && !menu_open && !held) { map_wanted = 0; say(TELL("atlas_menu.open_map") == VISE_OK ? "[Atlas_Menu] map asked to open" : "[Atlas_Menu] VISE refused to open the map"); }
}
// Icône dans le téléphone du jeu, pour ouvrir le menu à la manette sans combinaison de touches. Table d'interface de VISE
// (game_ui.hpp) : mêmes emplacements en 0.9.1 et 0.9.7, comparés le 23 décembre 2026 ; elle annonce sa taille.
#define ICON 256
static uint8_t icon[ICON * ICON * 4]; static volatile LONG icon_ready; // dessinée par le fil d'affichage
static uint64_t ui[744 / 8]; static uint32_t tile; static DWORD tile_next;
static void phone_tick(int busy) { // busy : menu ouvert ou à peine fermé, un lancement gardé par le téléphone ne doit pas le rouvrir
    static int told; uint32_t got = 0; uint64_t key = 0;
    typedef int (*table_fn)(void *, uint32_t);
    typedef vise_status_t (VISE_CALL *picture_fn)(void *, const char *, uint32_t, uint32_t, const uint8_t *, size_t, uint64_t *);
    typedef vise_status_t (VISE_CALL *add_fn)(void *, const char *, const char *, uint64_t, uint32_t *);
    typedef vise_status_t (VISE_CALL *poll_fn)(void *, uint32_t, uint32_t *);
    if (tile) {
        if (((poll_fn)(uintptr_t)ui[384 / 8])((void *)(uintptr_t)ui[16 / 8], tile, &got) == VISE_OK && got == tile && !busy) phone_asked = (LONG)GetTickCount() | 1;
        return;
    }
    if (!icon_ready || (tile_next && (int)(GetTickCount() - tile_next) < 0)) return;
    HMODULE core = GetModuleHandleW(L"vise_core.dll"); table_fn table = (table_fn)(void *)GetProcAddress(core, "vise_core_get_gameui_api");
    if (table && table(ui, sizeof ui) != 1) return; // prête un peu après le lancement : redemander à chaque tick, la première icône garde la première page
    tile_next = (GetTickCount() + 250) | 1; // Spotify réessaie toutes les 5 s : passer avant lui, la première page n'a que deux places libres
    if (!table || (uint32_t)ui[0] < 600 || !ui[144 / 8] || !ui[384 / 8] || !ui[592 / 8]) { if (!(told & 1)) say("[Atlas_Menu] no phone icon: this VISE is too old"); told |= 1; tile_next += 5000; return; }
    void *ctx = (void *)(uintptr_t)ui[16 / 8];
    vise_status_t s = ((picture_fn)(uintptr_t)ui[592 / 8])(ctx, "atlas_menu_icon", ICON, ICON, icon, sizeof icon, &key);
    if (s == VISE_OK && key) s = ((add_fn)(uintptr_t)ui[144 / 8])(ctx, "atlas_menu", "Atlas Menu", key, &tile); // UNAVAILABLE avec un numéro : posée à la prochaine ouverture du téléphone
    if (tile) say("[Atlas_Menu] phone icon added");
    else if (!(told & 2)) { char m[80]; told |= 2; snprintf(m, sizeof m, "[Atlas_Menu] phone icon refused (%d), trying again", (int)s); say(m); }
}
static void VISE_CALL tick(void *user, double dt) {
    (void)user; (void)dt;
    static DWORD opened; static LONG stopped; char m[120]; if (menu_open) opened = GetTickCount();
    // Le jeu prend pour lui la touche encore enfoncée à la reprise (Entrée fait sauter) : attendre qu'elle soit relâchée, une seconde au plus.
    int letting_go = held && recent(menu_at, 100) && GetTickCount() - opened < 1000;
    int want = (menu_open || serving || letting_go) && recent(beat, 500); // affichage bloqué : le jeu repart quand même
    ticked = (LONG)GetTickCount();
    if (held) still++;
    follow_script();
    if (!want) waited = 0;
    if (want && !held && same < STEADY) { if (++waited == 30) say("[Atlas_Menu] no steady script: the game is not paused"); }
    else if (want != held) {
        if (freeze(want)) {
            held = want; refused = 0;
            if (want) { since = GetTickCount(); still = 0; snprintf(m, sizeof m, "[Atlas_Menu] game paused from script %u, waited %u ticks", script, waited); say(m); }
            else { snprintf(m, sizeof m, "[Atlas_Menu] game resumed after %lu ms, %u ticks while paused", GetTickCount() - since, still); say(m); }
        } else if (!refused) { refused = 1; say(want ? "[Atlas_Menu] VISE refused the pause, trying again" : "[Atlas_Menu] VISE refused to resume, trying again"); }
    }
    if (held) stopped = (LONG)GetTickCount() | 1; // 0 = rien à retenir
    if (stopped && recent(stopped, 500)) hold_controls(); else stopped = 0;
    phone_tick(menu_open || stopped);
    talk_to_map();
    if (recent(menu_at, 250)) { // le pont de VISE oublie la demande à chaque tick
        HMODULE vh = block ? NULL : GetModuleHandleW(L"ViceHook.dll"); // le pont de VISE seulement, pas un autre ViceHook
        if (vh && GetProcAddress(vh, "vise_compat_vicehook_get_stats")) block = (void (*)(uint32_t))(void *)GetProcAddress(vh, "blockGameInput");
        if (block) block(1); // 1 = clavier
    }
    if (noted) { say(note); noted = 0; }
}

static void defaults(void) {
    opt[COLOUR] = 1; // rose
    opt[LANGUAGE] = PRIMARYLANGID(GetUserDefaultUILanguage()) != LANG_FRENCH;
}
static void load(HMODULE self) {
    DWORD n = GetModuleFileNameW(self, ini, MAX_PATH);
    defaults();
    if (n < 4 || n >= MAX_PATH) { ini[0] = 0; return; }
    wcscpy(ini + n - 4, L".ini");
    for (int i = 0; i < OPTIONS; i++) {
        wchar_t key[24]; swprintf(key, 24, L"%hs", options[i].key);
        int v = (int)GetPrivateProfileIntW(L"Atlas Menu", key, opt[i], ini);
        if (v >= 0 && v <= options[i].max) opt[i] = v;
    }
}
static int store(void) { // fichier à côté puis remplacement : jamais de réglages à moitié écrits
    char t[128]; wchar_t part[MAX_PATH + 4]; DWORD done = 0; int n = snprintf(t, sizeof t, "[Atlas Menu]\r\n");
    for (int i = 0; i < OPTIONS; i++) n += snprintf(t + n, sizeof t - (size_t)n, "%s=%d\r\n", options[i].key, opt[i]);
    if (!ini[0]) return 0;
    swprintf(part, MAX_PATH + 4, L"%ls.tmp", ini);
    HANDLE f = CreateFileW(part, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE) return 0;
    int ok = WriteFile(f, t, (DWORD)n, &done, NULL) && done == (DWORD)n;
    CloseHandle(f);
    return ok && MoveFileExW(part, ini, MOVEFILE_REPLACE_EXISTING);
}
// Journal du fil d'affichage, à côté du mod : vise.log s'écrit depuis tick, donc se tait si le jeu ne nous appelle plus.
static HANDLE trace_file = INVALID_HANDLE_VALUE;
static void trace_open(void) { // recommencé à chaque lancement
    wchar_t file[MAX_PATH]; if (!ini[0]) return;
    wcscpy(file, ini); wcscpy(file + wcslen(file) - 4, L".log");
    trace_file = CreateFileW(file, GENERIC_WRITE, FILE_SHARE_READ, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
}
static void trace(const char *format, ...) {
    char t[200]; SYSTEMTIME n; DWORD done; va_list a; if (trace_file == INVALID_HANDLE_VALUE) return;
    GetLocalTime(&n); int k = snprintf(t, sizeof t, "%02d:%02d:%02d.%03d ", n.wHour, n.wMinute, n.wSecond, n.wMilliseconds);
    va_start(a, format); vsnprintf(t + k, sizeof t - (size_t)k - 2, format, a); va_end(a);
    strcat(t, "\r\n"); WriteFile(trace_file, t, (DWORD)strlen(t), &done, NULL);
}
static int rows_in(int p) {
    if (p >= MOD) return links[p - MOD].link->rows;
    if (p == SHOP) return shop_list == SHOP_READY ? (int)shop_count : 1; // sinon une ligne dit où en est la liste
    return p == SETTINGS ? OPTIONS : link_count + with_map + (shop_root[0] != 0) + 1;
}
static void release_links(void) { while (link_count) FreeLibrary(links[--link_count].m); }
static int find_links(void) { // 0 = un mod se sert du clavier : ne pas ouvrir
    int free = 1; release_links(); with_map = (int)map_here;
    for (int i = 0; i < MODS; i++) {
        HMODULE m = NULL; if (!GetModuleHandleExW(0, mod_files[i], &m)) continue;
        atlas_link_fn get = (atlas_link_fn)(void *)GetProcAddress(m, "atlas_link_v1"); const atlas_link *k = get ? get() : NULL;
        if (!k || k->size < sizeof *k || k->rows < 1 || k->rows > MOD_ROWS) { FreeLibrary(m); continue; } // version sans lien, ou mod inactif
        links[link_count].m = m; links[link_count++].link = k; free &= !k->busy();
    }
    if (!free) release_links();
    return free;
}
static void go(int p) { page = p; selected = 0; }

// Dessin : mêmes outils que VI Speedometer.
static const struct { const wchar_t *name[2]; ARGB ink; } colours[] = {
    {{L"Turquoise", L"Turquoise"}, 0xFF2FD6C3}, {{L"Rose", L"Pink"}, 0xFFFF4FA3}, {{L"Orange", L"Orange"}, 0xFFFF9A3C}, {{L"Bleu", L"Blue"}, 0xFF4DA3FF},
    {{L"Violet", L"Purple"}, 0xFFA77BFF}, {{L"Vert", L"Green"}, 0xFF6FE07A}, {{L"Blanc", L"White"}, 0xFFF6F9FF},
};
#define T(fr, en) (opt[LANGUAGE] ? L##en : L##fr)
typedef struct { GpGraphics *g; GpFontFamily *family; GpStringFormat *line; GpSolidFill *ink; } pencil;
static void lift(pencil *p) {
    if (p->ink) GdipDeleteBrush((GpBrush *)p->ink);
    if (p->line) GdipDeleteStringFormat(p->line);
    if (p->family) GdipDeleteFontFamily(p->family);
    if (p->g) GdipDeleteGraphics(p->g);
}
static int take(pencil *p, GpBitmap *image) {
    *p = (pencil){0};
    if (GdipGetImageGraphicsContext((GpImage *)image, &p->g) ||
        (GdipCreateFontFamilyFromName(L"Segoe UI", NULL, &p->family) && GdipGetGenericFontFamilySansSerif(&p->family)) ||
        GdipCreateStringFormat(StringFormatFlagsNoWrap, LANG_NEUTRAL, &p->line) || GdipCreateSolidFill(0, &p->ink)) return 0;
    GdipSetSmoothingMode(p->g, SmoothingModeAntiAlias);
    GdipSetTextRenderingHint(p->g, TextRenderingHintAntiAlias);
    GdipGraphicsClear(p->g, 0);
    return 1;
}
static GpBrush *dip(pencil *p, ARGB c) { GdipSetSolidFillColor(p->ink, c); return (GpBrush *)p->ink; }
static void text(pencil *p, ARGB c, const wchar_t *s, float size, float x, float y, float width, StringAlignment side) {
    GpFont *f = NULL; RectF at = {x, y, width, size * 1.4f};
    if (GdipCreateFont(p->family, size, FontStyleBold, UnitPixel, &f)) return;
    GdipSetStringFormatAlign(p->line, side);
    GdipDrawString(p->g, s, -1, f, &at, p->line, dip(p, c));
    GdipDeleteFont(f);
}
#define MENU_W 460
#define BANNER 120
#define MENU_ROW 44
#define FOOTER 44
#define EDGE 40
#define BLACK 0xFF0A0B0F
static int menu_height(int p) { return BANNER + rows_in(p) * MENU_ROW + FOOTER; }
static ARGB ink_on(ARGB accent) { // noir ou blanc, le plus lisible (luminance WCAG)
    double sum = 0; static const double part[] = {.0722, .7152, .2126};
    for (int i = 0; i < 3; i++) sum += part[i] * pow((accent >> 8 * i & 255) / 255.0, 2.2);
    return sum > .18 ? BLACK : 0xFFFFFFFF;
}
static ARGB shade(ARGB c) { // bandeau plus sombre : la ligne choisie s'en détache
    ARGB out = 0xFF000000;
    for (int i = 0; i < 24; i += 8) out |= (c >> i & 255) * 45 / 100 << i;
    return out;
}
static void shop_cell(int i, wchar_t label[48], wchar_t value[32]) {
    static const wchar_t *const states[][2] = {{L"Installer", L"Install"}, {L"Mettre à jour", L"Update"}, {L"À jour", L"Up to date"}, {L"Version non publiée", L"Unpublished version"}, {L"Désactivé", L"Disabled"}, {L"Au prochain lancement", L"On next launch"}};
    static const wchar_t *const errors[][2] = {{0}, {L"Échec : connexion", L"Failed: connection"}, {L"Échec : fichier refusé", L"Failed: bad file"}, {L"Échec : disque plein", L"Failed: disk full"}, {L"Échec : copie", L"Failed: copy"}};
    int en = opt[LANGUAGE]; value[0] = 0;
    if (shop_list != SHOP_READY) { wcscpy(label, shop_list == SHOP_OFFLINE ? T("Liste indisponible", "List unavailable") : T("Recherche…", "Searching…")); if (shop_list == SHOP_OFFLINE) wcscpy(value, T("Réessayer", "Retry")); return; }
    const shop_mod *m = &shop_mods[i]; int state = (int)m->state;
    swprintf(label, 48, state <= SHOP_OLD ? L"%ls %ls" : L"%ls", m->name[en], m->version);
    if (shop_job && shop_which == i) { if (shop_percent < 100) swprintf(value, 32, L"%ld %%", shop_percent); else wcscpy(value, T("Vérification…", "Checking…")); }
    else wcscpy(value, m->error ? errors[m->error][en] : states[state][en]);
}
static int cell(int i, wchar_t label[48], wchar_t value[32]) { // textes d'une ligne ; 1 = ouvre une page ou agit
    int en = opt[LANGUAGE], map = with_map && i == link_count, shop = shop_root[0] && i == link_count + with_map; value[0] = 0;
    if (page >= MOD) return links[page - MOD].link->row(i, en, label, value);
    if (page == SHOP) { shop_cell(i, label, value); return 0; }
    if (page == HOME) { wcscpy(label, i < link_count ? links[i].link->name[en] : map ? L"Leonida Atlas" : shop ? T("Mes mods", "My mods") : T("Paramètres du menu", "Menu settings")); return 1; }
    wcscpy(label, i == COLOUR ? T("Couleur", "Colour") : T("Langue", "Language"));
    wcscpy(value, i == COLOUR ? colours[opt[COLOUR]].name[en] : T("Français", "English"));
    return 0;
}
static int moved(void) { // vrai si un texte a changé tout seul depuis le dernier appel
    static wchar_t seen[MOD_ROWS][80]; int changed = 0;
    if (page < SHOP) return 0;
    for (int i = 0; i < rows_in(page); i++) {
        wchar_t t[80] = {0}; cell(i, t, t + 48);
        if (memcmp(t, seen[i], sizeof t)) { memcpy(seen[i], t, sizeof t); changed = 1; }
    }
    return changed;
}
static int paint(GpBitmap *image, float u) { // u = 1 pour un écran de 1080 lignes
    pencil p; wchar_t t[40], label[48], v[32]; ARGB accent = colours[opt[COLOUR]].ink, on = ink_on(accent); int ok = take(&p, image), high = menu_height(page);
    if (ok) {
        GdipSetSmoothingMode(p.g, SmoothingModeNone); // que des rectangles : pas de trait entre deux blocs
        GdipGraphicsClear(p.g, 0xF20A0B0F);
        GdipFillRectangle(p.g, dip(&p, shade(accent)), 0, 0, MENU_W * u, BANNER * u);
        text(&p, ink_on(shade(accent)), L"ATLAS MENU", 38 * u, 0, 34 * u, MENU_W * u, StringAlignmentCenter);
        for (int i = 0; i < rows_in(page); i++) {
            float y = (BANNER + i * MENU_ROW) * u; ARGB c = i == selected ? on : 0xFFFFFFFF;
            if (i == selected) GdipFillRectangle(p.g, dip(&p, accent), 0, y, MENU_W * u, MENU_ROW * u);
            if (cell(i, label, v)) wcscpy(t, L">");
            else swprintf(t, 40, i == selected && page != SHOP ? L"<  %ls  >" : L"%ls", v);
            text(&p, c, label, 19 * u, 20 * u, y + 9 * u, 250 * u, StringAlignmentNear);
            text(&p, c, t, 19 * u, 200 * u, y + 9 * u, (MENU_W - 220) * u, StringAlignmentFar);
        }
        GdipFillRectangle(p.g, dip(&p, accent), 0, (high - FOOTER) * u, MENU_W * u, 3 * u); // sépare la dernière ligne du bas
        text(&p, 0xFFC3CEE0, !by_pad ? T("Flèches   Entrée   Échap   Fin", "Arrows   Enter   Esc   End") : by_pad & PAD_SONY ? T("Flèches   Croix   Rond", "D-pad   Cross   Circle") : T("Flèches   A   B", "D-pad   A   B"), 15 * u, 20 * u, (high - 30) * u, 330 * u, StringAlignmentNear);
        swprintf(t, 40, L"%d/%d", selected + 1, rows_in(page));
        text(&p, accent, t, 15 * u, (MENU_W - 100) * u, (high - 30) * u, 80 * u, StringAlignmentFar);
    }
    lift(&p);
    return ok;
}

static BOOL CALLBACK biggest(HWND w, LPARAM found) { // la fenêtre du jeu, pas celles des autres mods
    DWORD pid; RECT r, best = {0}; HWND *out = (HWND *)found;
    GetWindowThreadProcessId(w, &pid);
    if (pid != GetCurrentProcessId() || !IsWindowVisible(w) || IsIconic(w) || !GetClientRect(w, &r) || r.right < 320 || r.bottom < 240 ||
        (GetWindowLongPtrW(w, GWL_EXSTYLE) & (WS_EX_TOOLWINDOW | WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE | WS_EX_NOREDIRECTIONBITMAP))) return TRUE;
    if (*out) GetClientRect(*out, &best);
    if ((int64_t)r.right * r.bottom > (int64_t)best.right * best.bottom) *out = w;
    return TRUE;
}
static void block_in(pencil *p, ARGB c, float x, float y, float w, float h, float r) { // rectangle aux coins ronds
    GpPath *q = NULL; if (GdipCreatePath(FillModeAlternate, &q)) return;
    GdipAddPathArc(q, x, y, 2 * r, 2 * r, 180, 90); GdipAddPathArc(q, x + w - 2 * r, y, 2 * r, 2 * r, 270, 90);
    GdipAddPathArc(q, x + w - 2 * r, y + h - 2 * r, 2 * r, 2 * r, 0, 90); GdipAddPathArc(q, x, y + h - 2 * r, 2 * r, 2 * r, 90, 90);
    GdipClosePathFigure(q); GdipFillPath(p->g, dip(p, c), q); GdipDeletePath(q);
}
static void draw_icon(void) { // un petit menu, à la couleur choisie
    GpBitmap *b = NULL; pencil p; ARGB accent = colours[opt[COLOUR]].ink; int ok = 1;
    if (icon_ready || GdipCreateBitmapFromScan0(ICON, ICON, 0, PixelFormat32bppARGB, NULL, &b)) return;
    if ((ok = take(&p, b))) {
        block_in(&p, shade(accent), 4, 4, 248, 248, 48); block_in(&p, 0xFF14151F, 10, 10, 236, 236, 42);
        for (int i = 0; i < 4; i++) block_in(&p, i == 1 ? accent : i ? 0xFF4A4F63 : 0xFFFFFFFF, i == 1 ? 34 : 50, 50 + i * 43.f, i == 1 ? 188 : i ? 156 : 100, 26, 13);
    }
    lift(&p);
    for (int i = 0; ok && i < ICON * ICON; i++) {
        ARGB c = 0; ok = !GdipBitmapGetPixel(b, i % ICON, i / ICON, &c);
        icon[i * 4] = (uint8_t)(c >> 16); icon[i * 4 + 1] = (uint8_t)(c >> 8); icon[i * 4 + 2] = (uint8_t)c; icon[i * 4 + 3] = (uint8_t)(c >> 24);
    }
    GdipDisposeImage((GpImage *)b); icon_ready = ok;
}
typedef struct { HWND w; HDC dc; HBITMAP dib; HGDIOBJ old; GpBitmap *image; int wide, high, visible; } layer;
static void drop(layer *l) {
    if (l->image) GdipDisposeImage((GpImage *)l->image);
    if (l->old) SelectObject(l->dc, l->old);
    if (l->dib) DeleteObject(l->dib);
    if (l->dc) DeleteDC(l->dc);
    *l = (layer){.w = l->w, .visible = l->visible};
}
static int resize(layer *l, int wide, int high) {
    void *bits = NULL;
    BITMAPINFO bi = {.bmiHeader = {.biSize = sizeof(BITMAPINFOHEADER), .biWidth = wide, .biHeight = -high, .biPlanes = 1, .biBitCount = 32}};
    if (l->image && l->wide == wide && l->high == high) return 1;
    drop(l);
    if (!(l->dc = CreateCompatibleDC(NULL)) || !(l->dib = CreateDIBSection(l->dc, &bi, DIB_RGB_COLORS, &bits, NULL, 0))) return 0;
    l->old = SelectObject(l->dc, l->dib);
    if (GdipCreateBitmapFromScan0(wide, high, wide * 4, PixelFormat32bppPARGB, bits, &l->image)) return 0;
    l->wide = wide; l->high = high;
    return 1;
}
static int put(layer *l, POINT at) {
    SIZE z = {l->wide, l->high}; POINT zero = {0}; BLENDFUNCTION mix = {AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    GdiFlush();
    return UpdateLayeredWindow(l->w, NULL, &at, &z, l->dc, &zero, 0, &mix, ULW_ALPHA);
}
static void hide(layer *l) { if (l->visible) ShowWindow(l->w, SW_HIDE); l->visible = 0; }
static void raise_(layer *l, int again) {
    if (!l->visible || again) SetWindowPos(l->w, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
    l->visible = 1;
}
static int in_front(void) {
    DWORD pid = 0; HWND w = GetForegroundWindow();
    return w && !IsIconic(w) && GetWindowThreadProcessId(w, &pid) && pid == GetCurrentProcessId();
}
// Boutons de la manette, rangés comme les touches de keyboard(). Aucun n'ouvre le menu : c'est l'icône du téléphone.
static unsigned pad_keys(unsigned b) {
    return (b & PAD_UP ? 2 : 0) | (b & PAD_DOWN ? 4 : 0) | (b & PAD_LEFT ? 8 : 0) | (b & PAD_RIGHT ? 16 : 0) | (b & PAD_OK ? 32 : 0) | (b & PAD_BACK ? 128 : 0);
}
// Lit le clavier avec GetAsyncKeyState : register_key de VISE se tait avec la génération d'images.
static int keyboard(int front, DWORD now) { // 1 = redessiner, 2 = réglage changé
    static const int keys[] = {VK_END, VK_UP, VK_DOWN, VK_LEFT, VK_RIGHT, VK_RETURN, VK_BACK, VK_ESCAPE};
    static int down_since[8], drain; static DWORD next[8]; // 1 = enfoncée menu ouvert, 2 = avant
    int result = 0, any = 0, before = page; unsigned buttons = PAD_STATE(now), by_button = pad_keys(buttons);
    static unsigned pad_last; static DWORD pad_when; if (buttons & ~PAD_SONY) { pad_last = buttons; pad_when = now; }
    LONG when = InterlockedExchange(&phone_asked, 0); int asked = when && recent(when, 500) && !menu_open;
    if (asked) down_since[0] = 0;
    for (int i = 0; i < 8; i++) {
        int repeat = 0;
        int key = GetAsyncKeyState(keys[i]) & 0x8000;
        if (!front || (!key && !(by_button >> i & 1) && !(asked && !i))) { down_since[i] = 0; continue; }
        any = 1;
        if (down_since[i]) { // les flèches se répètent ; Gauche et Droite, seulement sur la page d'un mod
            if (down_since[i] == 2 || i < 1 || i > (page >= MOD ? 4 : 2) || (int)(now - next[i]) < 0) continue;
            repeat = 1;
        }
        by_pad = key ? 0 : asked && !i ? now - pad_when < 2000 ? pad_last : 0 : buttons; // icône choisie : dernier appareil touché
        next[i] = now + (!repeat ? 400 : i > 2 ? 50 : 100);
        down_since[i] = menu_open ? 1 : 2;
        if (!menu_open) {
            if (i || serving || !recent(ticked, 1000)) continue; // jeu en chargement : la pause arriverait en retard
            if (!find_links()) { trace("not opened: a mod is using the keyboard"); continue; }
            go(HOME); map_wanted = 0; menu_open = 1; result |= 1; trace(asked ? "opened from the phone" : "opened");
            for (int k = 0; k < 8; k++) down_since[k] = 2;
            break;
        }
        result |= 1;
        if (i == 0 || (i > 5 && page == HOME)) { menu_open = 0; drain = 1; trace("closed by key 0x%02X", keys[i]); break; }
        if (i > 5) go(HOME);
        else if (i < 3) selected = (selected + (i == 1 ? rows_in(page) - 1 : 1)) % rows_in(page);
        else if (page == HOME) {
            if (i == 3) continue;
            if (with_map && selected == link_count) { map_wanted = 1; menu_open = 0; drain = 1; trace("closed: opening the map"); break; }
            if (shop_root[0] && selected == link_count + with_map) { go(SHOP); shop_begin(-1); } // rien sur Internet avant ; un téléchargement en cours garde sa liste
            else go(selected < link_count ? MOD + selected : SETTINGS);
        }
        else if (page == SHOP) {
            if (i != 3 && shop_begin(shop_list == SHOP_READY ? selected : -1)) trace("shop: %s", shop_list == SHOP_READY ? "download" : "list");
        }
        else if (page >= MOD) {
            if (links[page - MOD].link->turn(selected, i == 3 ? -1 : i == 4, repeat)) { served = now; serving = 1; menu_open = 0; drain = 1; trace("closed by a mod"); break; }
        }
        else {
            int turn = options[selected].max + 1;
            opt[selected] = (opt[selected] + (i == 3 ? turn - 1 : 1)) % turn; result |= 2;
        }
    }
    if (page != before) for (int k = 0; k < 8; k++) down_since[k] = 2; // une touche tenue ne règle rien sur la nouvelle page
    if (!any) drain = 0;
    if ((menu_open && front) || drain) menu_at = (LONG)now; // jusqu'au relâchement de la touche qui ferme
    return result;
}

static void show_loop(HWND window) {
    layer menu = {.w = window}; HWND game = NULL;
    int unsaved = 0, high0 = 0, mute = 0, working = 0; DWORD searched = 0, changed = 0; POINT p0 = {0};
    while (WaitForSingleObject(stopping, 16) == WAIT_TIMEOUT) {
        MSG m; while (PeekMessageW(&m, NULL, 0, 0, PM_REMOVE)) DispatchMessageW(&m);
        RECT area = {0}; POINT base = {0}; DWORD now = GetTickCount();
        int again = !game || !IsWindow(game) || now - searched > 1000;
        if (again) { // recherche ratée : garder la fenêtre connue si elle est toujours là
            HWND found = NULL; EnumWindows(biggest, (LPARAM)&found); searched = now;
            if (found || !IsWindow(game) || !IsWindowVisible(game)) game = found;
        }
        int front = in_front() && game && GetClientRect(game, &area) && ClientToScreen(game, &base);
        if (menu_open && !front) { menu_open = 0; trace("closed: game not in front"); } // Alt+Tab : le jeu repart
        int did = keyboard(front, now);
        beat = (LONG)now;
        int quiet = held && !recent(ticked, 1000);
        if (quiet && !mute) trace("no tick for 1 s while paused, menu %s", menu_open ? "open" : "closed");
        if (mute && !quiet) trace("ticks back");
        mute = quiet;
        if (working && !shop_job) { trace("shop: list %ld, %ld mods", shop_list, shop_count); for (int i = 0; i < shop_count; i++) trace("shop: %ls state %ld error %ld", shop_mods[i].key, shop_mods[i].state, shop_mods[i].error); }
        working = shop_job != 0;
        if (page == SHOP && selected >= rows_in(SHOP)) selected = 0; // liste relue, plus courte
        else if (selected >= rows_in(page)) selected = rows_in(page) - 1; // un mod a retiré des lignes
        if (did & 2) { unsaved = 1; changed = now; }
        // Le jeu se ferme sans prévenir : ne pas attendre l'arrêt pour enregistrer.
        if (unsaved && (!menu_open || now - changed > 1000)) {
            unsaved = 0;
            if (!store() && !noted) { snprintf(note, sizeof note, "[Atlas_Menu] settings not saved, Windows error %lu", GetLastError()); noted = 1; }
        }
        if (serving) { // le mod a 300 ms pour se dire occupé ; une minute au plus, s'il se bloque
            int busy = now - served < 300;
            for (int i = 0; i < link_count; i++) busy |= links[i].link->busy();
            if (!front || !busy || now - served > SERVE_MAX) { serving = 0; trace("mod done after %lu ms", now - served); }
        }
        if (!menu_open) { hide(&menu); if (!serving) release_links(); continue; }
        float u = fminf((float)area.bottom, area.right * 9 / 16.0f) / 1080; int high = (int)(menu_height(page) * u);
        POINT at = {base.x + (int)(EDGE * u), base.y + (int)(EDGE * u)};
        if (moved() || !menu.visible || did || high != high0 || at.x != p0.x || at.y != p0.y) {
            if (!resize(&menu, (int)(MENU_W * u), high) || !paint(menu.image, u) || !put(&menu, at)) {
                if (!noted) { snprintf(note, sizeof note, "[Atlas_Menu] cannot draw, Windows error %lu", GetLastError()); noted = 1; }
                trace("closed: cannot draw"); menu_open = 0; hide(&menu); drop(&menu); // jamais de jeu en pause sans menu visible
                continue;
            }
            high0 = high; p0 = at; draws++;
        }
        raise_(&menu, again);
    }
    if (unsaved) store();
    pad_close(); release_links(); drop(&menu);
}
static DWORD WINAPI show(void *module) {
    ULONG_PTR token; GdiplusStartupInput in = {1, NULL, FALSE, FALSE};
    WNDCLASSW wc = {.lpfnWndProc = DefWindowProcW, .hInstance = module, .lpszClassName = L"Atlas_Menu"};
    SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2); // ce fil seulement, pas le jeu
    if (GdiplusStartup(&token, &in, NULL)) { snprintf(note, sizeof note, "[Atlas_Menu] GDI+ unavailable"); noted = 1; return 1; }
    RegisterClassW(&wc);
    HWND window = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW | WS_EX_TOPMOST, // transparente aux clics, ne prend jamais le clavier
        wc.lpszClassName, L"Atlas Menu", WS_POPUP, 0, 0, 1, 1, NULL, NULL, module, NULL);
    trace_open(); trace(VERSION " started");
    draw_icon();
    if (window) { show_loop(window); DestroyWindow(window); }
    else { snprintf(note, sizeof note, "[Atlas_Menu] cannot create the window, Windows error %lu", GetLastError()); noted = 1; }
    UnregisterClassW(wc.lpszClassName, module);
    if (trace_file != INVALID_HANDLE_VALUE) CloseHandle(trace_file);
    trace_file = INVALID_HANDLE_VALUE;
    GdiplusShutdown(token);
    return 0;
}

// Les autres mods laissent Fin à Atlas Menu tant que son affichage vit.
__declspec(dllexport) int atlas_menu_alive(void) { return worker && recent(beat, 1000); }

VISE_PLUGIN_SHUTDOWN(const vise_host_api_v1 *h) {
    shop_quit = 1; // un téléchargement s'arrête seul, sans rien laisser à installer
    if (listening.id) h->unsubscribe_event(h->ctx, listening);
    if (ticking.id) h->unregister_tick(h->ctx, ticking);
    if (worker) { SetEvent(stopping); WaitForSingleObject(worker, INFINITE); CloseHandle(worker); }
    if (stopping) CloseHandle(stopping);
    worker = stopping = NULL; ticking = listening = (vise_handle_t){0}; menu_open = 0;
    if (held) freeze(0); // VISE peut refuser à ce moment : rien de plus à faire
    held = 0;
}
VISE_PLUGIN_ENTRY(const vise_host_api_v1 *h, vise_plugin_info_v1 *info) {
    // VISE donne une fiche vide : ne pas la contrôler. Seulement l'ABI 1.1 : vise_host_compatible() exigerait la version du SDK.
    if (!h || !info) return VISE_ERR_INVALID_ARG;
    if (h->abi_major != 1 || h->abi_minor < 1 || h->size < offsetof(vise_host_api_v1, is_menu_open)) return VISE_ERR_ABI_MISMATCH;
    HMODULE self = NULL;
    host = h; menu_open = serving = noted = 0; held = refused = 0; same = waited = script = 0; map_here = map_wanted = phone_asked = 0; tile = 0; tile_next = 0; greeted = GetTickCount() - 2000;
    beat = menu_at = ticked = (LONG)(GetTickCount() - 2000);
    *info = (vise_plugin_info_v1){sizeof *info, 1, 1, {"Atlas Menu", 10}, {VERSION, sizeof VERSION - 1}, {"Litchy", 6}};
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)(void *)tick, &self);
    load(self); go(HOME); shop_find(self);
    int fresh = shop_apply_all(); // avant que VISE charge les autres mods
    if (h->register_tick(h->ctx, tick, NULL, &ticking) != VISE_OK) return VISE_ERR_UNAVAILABLE;
    if (!(stopping = CreateEventW(NULL, TRUE, FALSE, NULL)) || !(worker = CreateThread(NULL, 0, show, self, 0, NULL))) {
        vise_plugin_shutdown(h);
        return VISE_ERR_INTERNAL;
    }
    static const vise_str_view_t answer = {"atlas_menu.map_ready", 20}; // messages : ABI 1.3, facultatifs
    if (h->abi_minor >= 3 && h->size >= offsetof(vise_host_api_v1, register_script) && h->subscribe_event && h->unsubscribe_event && h->emit_event &&
        h->subscribe_event(h->ctx, answer, map_ready, NULL, &listening) != VISE_OK) listening = (vise_handle_t){0};
    say("[Atlas_Menu] " VERSION " loaded, End = menu, controller = icon in the phone");
    if (fresh || shop_failed) { char t[96]; snprintf(t, sizeof t, "[Atlas_Menu] mods installed: %d, failed and undone: %d", fresh, shop_failed); say(t); }
    return VISE_OK;
}
