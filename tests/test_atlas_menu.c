// Fait tourner le menu avec un faux VISE et une fausse fenêtre de jeu, placée hors de l'écran.
#include <windows.h>
#include <stdio.h>
static HWND front; static HWND fake_front(void) { return front; }
static volatile SHORT keys_down[256]; static SHORT fake_key(int k) { return keys_down[k & 255]; }
static LANGID windows_language = MAKELANGID(LANG_FRENCH, SUBLANG_FRENCH_CANADIAN); static LANGID fake_language(void) { return windows_language; }
static volatile LONG refuse_draw; static BOOL WINAPI fake_update(HWND w, HDC a, POINT *b, SIZE *c, HDC d, POINT *e, COLORREF f, BLENDFUNCTION *g, DWORD h) { return !refuse_draw && UpdateLayeredWindow(w, a, b, c, d, e, f, g, h); }
static volatile LONG miss; static BOOL WINAPI fake_enum(WNDENUMPROC f, LPARAM l) { return miss || EnumWindows(f, l); }
#define EnumWindows fake_enum
#define GetForegroundWindow fake_front
#define GetAsyncKeyState fake_key
#define GetUserDefaultUILanguage fake_language
#define UpdateLayeredWindow fake_update
// Deux faux mods, présents ou non ; 3 = chargé sans notre export.
static volatile LONG mod_here[3]; static int kept_mods; static void *fake_link(int i);
static void *link0(void) { return fake_link(0); } static void *link1(void) { return fake_link(1); } static void *link2(void) { return fake_link(2); }
static BOOL WINAPI fake_get(DWORD flags, LPCWSTR n, HMODULE *m) {
    if (flags) return GetModuleHandleExW(flags, n, m);
    int i = !wcscmp(n, L"VI_Speedometer.asi") ? 0 : !wcscmp(n, L"VI_Ringtones.asi") ? 1 : !wcscmp(n, L"VI_Markers.asi") ? 2 : -1;
    if (i < 0 || !mod_here[i]) return FALSE;
    kept_mods++; *m = (HMODULE)(intptr_t)(i + 1); return TRUE;
}
static int fake_ui(void *out, unsigned size); static volatile LONG phone_here = 1;
static FARPROC WINAPI fake_proc(HMODULE m, LPCSTR n) {
    if (!strcmp(n, "vise_core_get_gameui_api")) return phone_here ? (FARPROC)(void *)fake_ui : NULL;
    intptr_t i = (intptr_t)m - 1; if (i < 0 || i > 2) return GetProcAddress(m, n);
    return mod_here[i] == 3 || strcmp(n, "atlas_link_v1") ? NULL : (FARPROC)(void *)(i == 2 ? link2 : i ? link1 : link0);
}
static BOOL WINAPI fake_free(HMODULE m) { (void)m; kept_mods--; return TRUE; }
#define GetModuleHandleExW fake_get
#define GetProcAddress fake_proc
#define FreeLibrary fake_free
#define SERVE_MAX 1500 // le vrai délai est d'une minute
static wchar_t list_url[96]; // jamais atteint : personne n'écoute là
#define SHOP_LOCAL
#define SHOP_HOME L"http://127.0.0.1:9/"
#define SHOP_LIST list_url
static volatile LONG fake_pad;
#define PAD_STATE(now) ((unsigned)fake_pad)
#include "../src/atlas_menu.c"
#define CHECK(c) do { if (!(c)) { printf("ECHEC ligne %d: %s\n", __LINE__, #c); exit(1); } } while (0)

static vise_tick_fn ticker; static char said[8192]; static int paused, calls, refuse, jump, duck, phone; static uint64_t caller = 41; // script du jeu d'où VISE nous appelle
static void VISE_CALL f_log(void *c, vise_log_level_t l, vise_str_view_t m) { (void)c; (void)l; if (strlen(said) + m.len + 2 < sizeof said) { strncat(said, m.data, m.len); strcat(said, "\n"); } }
static vise_status_t VISE_CALL f_tick(void *c, vise_tick_fn f, void *u, vise_handle_t *h) { (void)c; (void)u; ticker = f; h->id = 1; return VISE_OK; }
static vise_status_t VISE_CALL f_untick(void *c, vise_handle_t h) { (void)c; (void)h; ticker = NULL; return VISE_OK; }
static vise_status_t VISE_CALL f_native(void *c, uint64_t hash, vise_native_ctx_v1 *n) {
    (void)c;
    if (hash == THIS_SCRIPT_ID) { n->return_count = caller != 0; n->returns[0] = 0xABCD00000000 | caller; return caller ? VISE_OK : VISE_ERR_NOT_FOUND; }
    if (hash == 0xF863094301664992ULL && n->arg_count == 3 && !n->args[0] && n->args[2] == 1) { jump += n->args[1] == 0xD9D0E1C0; duck += n->args[1] == 0xDB096B85; phone += n->args[1] == 0x4CF871D0; return VISE_OK; }
    if (hash != SET_GAME_PAUSED || n->arg_count != 1 || n->args[0] > 1) return VISE_ERR_INVALID_ARG;
    if (refuse) return VISE_ERR_UNAVAILABLE;
    calls++; paused = (int)n->args[0]; return VISE_OK;
}
static volatile LONG blocked; static void fake_block(uint32_t what) { blocked = (LONG)what; }
static vise_host_api_v1 h; static int h_ui;
static vise_plugin_info_v1 info;

static void test_pause(void) { // sans fil d'affichage : on joue son rôle
    host = &h; ticker = tick; for (int i = 0; i < 12; i++) ticker(NULL, .016);
    menu_open = 1; beat = (LONG)GetTickCount(); ticker(NULL, .016); CHECK(paused == 1 && calls == 1);
    ticker(NULL, .016); CHECK(calls == 1); // une seule demande
    menu_open = 0; ticker(NULL, .016); CHECK(paused == 0 && calls == 2);
    menu_open = 1; beat = (LONG)GetTickCount(); ticker(NULL, .016); CHECK(paused == 1);
    beat = (LONG)GetTickCount() - 600; ticker(NULL, .016); CHECK(paused == 0); // affichage bloqué : le jeu repart
    beat = (LONG)GetTickCount(); ticker(NULL, .016); CHECK(paused == 1);
    refuse = 1; menu_open = 0; ticker(NULL, .016); CHECK(paused == 1);
    refuse = 0; ticker(NULL, .016); CHECK(paused == 0); // reprise retentée
    calls = 0; for (int i = 0; i < 20; i++) ticker(NULL, .016);
    CHECK(!calls); // sans menu, on ne touche jamais à la pause
    block = fake_block; blocked = 0; menu_at = (LONG)GetTickCount(); ticker(NULL, .016); CHECK(blocked == 1);
    blocked = 0; menu_at = (LONG)GetTickCount() - 300; ticker(NULL, .016); CHECK(!blocked);
    CHECK(strstr(said, "game paused") && strstr(said, "game resumed"));
    ticker = NULL;
}
static void test_commandes(void) { // le bouton qui ferme le menu ne doit pas agir dans le jeu à la reprise : Croix faisait sauter, Rond s'accroupir
    host = &h; ticker = tick; block = fake_block; menu_open = 0; for (int i = 0; i < 12; i++) ticker(NULL, .016);
    Sleep(550); jump = 0; ticker(NULL, .016); CHECK(!jump); // sans menu, on ne touche pas aux commandes
    menu_open = 1; beat = (LONG)GetTickCount(); ticker(NULL, .016); ticker(NULL, .016); CHECK(paused && jump);
    menu_open = 0; menu_at = (LONG)GetTickCount() - 300; jump = duck = phone = 0; ticker(NULL, .016); CHECK(!paused && jump == 1 && duck == 1 && phone == 1); // dès le tick de la reprise
    Sleep(300); jump = 0; ticker(NULL, .016); CHECK(jump == 1);
    Sleep(300); jump = 0; ticker(NULL, .016); CHECK(!jump); // puis le joueur retrouve tout
    ticker = NULL;
}
static void test_script_stable(void) { // la pause arrête tous les scripts sauf celui qui la demande : jamais depuis un script de passage
    host = &h; ticker = tick; menu_open = 0; said[0] = 0; caller = 41; for (int i = 0; i < 12; i++) ticker(NULL, .016);
    caller = 99; menu_open = 1; beat = (LONG)GetTickCount(); ticker(NULL, .016); CHECK(!paused);
    caller = 41; for (int i = 0; i < 9; i++) { ticker(NULL, .016); CHECK(!paused); }
    ticker(NULL, .016); CHECK(paused && strstr(said, "from script 41"));
    caller = 99; menu_open = 0; ticker(NULL, .016); CHECK(!paused); // rendre le jeu : depuis n'importe quel script
    caller = 0; menu_open = 1; beat = (LONG)GetTickCount(); for (int i = 0; i < 30; i++) ticker(NULL, .016);
    CHECK(!paused && strstr(said, "no steady script")); // script inconnu : pas de pause, et le journal le dit
    caller = 41; menu_open = 0; ticker(NULL, .016); ticker = NULL;
}
static void test_demarrage(void) {
    CHECK(vise_plugin_init(NULL, &info) != VISE_OK);
    h.abi_major = 2; CHECK(vise_plugin_init(&h, &info) == VISE_ERR_ABI_MISMATCH); h.abi_major = 1;
    h.size = offsetof(vise_host_api_v1, invoke_native); CHECK(vise_plugin_init(&h, &info) == VISE_ERR_ABI_MISMATCH);
    h.size = offsetof(vise_host_api_v1, is_menu_open); h.abi_minor = 1; // le plus ancien VISE accepté
    CHECK(vise_plugin_init(&h, &info) == VISE_OK && info.abi_minor == 1 && ticker);
    LONG b = beat; Sleep(100); CHECK(beat != b); // le fil d'affichage bat
    held = 1; paused = 1; vise_plugin_shutdown(&h); CHECK(!paused && !ticker); // arrêté pendant la pause : le jeu repart
}
// Faux mods : dix lignes comme le Compteur (la dernière est une action), deux comme Sonneries.
static volatile LONG value0 = 50, busy0, turns, last_i, last_way, repeats, close_it; static int bad_size;
static int row0(int i, int en, wchar_t *l, wchar_t *v) { v[0] = 0; swprintf(l, 48, i == 8 ? (en ? L"Move the speedometer" : L"Déplacer le compteur") : i == 9 ? (en ? L"Default settings" : L"Réglages de départ") : i == 6 ? (en ? L"Background opacity" : L"Opacité du fond") : en ? L"Setting %d" : L"Réglage %d", i); if (i < 8) swprintf(v, 32, L"%ld %%", value0); return i > 7; }
static int row1(int i, int en, wchar_t *l, wchar_t *v) { wcscpy(l, i ? (en ? L"Message volume" : L"Volume des messages") : en ? L"Ringtone volume" : L"Volume de la sonnerie"); wcscpy(v, i ? (en ? L"game sound" : L"son du jeu") : L"100 %"); return 0; }
static int turn0(int i, int way, int repeat) { turns++; last_i = i; last_way = way; repeats += repeat; return close_it; }
static int is_busy(void) { return busy0; } static int never(void) { return 0; }
static volatile LONG markers = 13; // VI Markers : le nombre de lignes change pendant que la page est ouverte
static int row2(int i, int en, wchar_t *l, wchar_t *v) {
    static const wchar_t *const names[] = {L"Étoile", L"Maison", L"Voiture", L"Arme", L"Argent", L"Magasin", L"Trésor", L"Danger", L"Photo", L"Question"}; (void)en; v[0] = 0;
    if (i == markers - 1) { wcscpy(l, L"Tout supprimer"); return 1; }
    if (!i) { wcscpy(l, L"Afficher sur la carte"); wcscpy(v, L"Oui"); } else if (i == 1) { wcscpy(l, L"Valider = supprimer"); wcscpy(v, L"Page 1/2"); }
    else { swprintf(l, 48, i < 11 ? L"%d.  %d m" : L"%d.  12,3 km", i - 1, i * 85); wcscpy(v, i == 4 ? L"Valider encore" : names[i - 2]); }
    return 0;
}
static void *fake_link(int i) {
    static atlas_link k[3] = {[2] = {sizeof(atlas_link), {L"Repères", L"Markers"}, 13, row2, turn0, never}, [0] = {sizeof(atlas_link), {L"Compteur", L"Speedometer"}, 10, row0, turn0, is_busy}, {sizeof(atlas_link), {L"Sonneries", L"Ringtones"}, 2, row1, turn0, never}};
    k[0].size = bad_size ? 8 : sizeof(atlas_link); k[2].rows = (int)markers; return mod_here[i] == 2 ? NULL : &k[i];
}
// Messages entre mods : la carte répond, ou non.
static vise_event_fn listener; static int hellos, opens, opened_paused, map_answers, unsubscribed;
static vise_status_t VISE_CALL f_sub(void *c, vise_str_view_t n, vise_event_fn f, void *u, vise_handle_t *h) { (void)c; (void)u; CHECK(n.len == 20 && !memcmp(n.data, "atlas_menu.map_ready", 20)); listener = f; h->id = 5; return VISE_OK; }
static vise_status_t VISE_CALL f_unsub(void *c, vise_handle_t h) { (void)c; CHECK(h.id == 5); listener = NULL; unsubscribed++; return VISE_OK; }
static vise_status_t VISE_CALL f_emit(void *c, vise_str_view_t n, vise_str_view_t p, uint32_t flags) {
    (void)c; (void)flags; CHECK(!p.len); vise_str_view_t back = {"atlas_menu.map_ready", 20};
    if (n.len == 16 && !memcmp(n.data, "atlas_menu.hello", 16)) { hellos++; if (map_answers && listener) listener(NULL, back, p); }
    else { CHECK(n.len == 19 && !memcmp(n.data, "atlas_menu.open_map", 19)); opens++; opened_paused |= paused; }
    return VISE_OK;
}
static wchar_t settings[MAX_PATH]; static HWND game;
// Téléphone du jeu : une image, une icône, puis des lancements.
static volatile LONG launched, tiles, refuse_tile, short_table; static uint8_t sent[256 * 256 * 4];
static vise_status_t VISE_CALL f_picture(void *c, const char *n, uint32_t w, uint32_t h, const uint8_t *p, size_t len, uint64_t *key) { CHECK(c == &h_ui && !strcmp(n, "atlas_menu_icon") && w == 256 && h == 256 && len == sizeof sent); memcpy(sent, p, len); *key = 9; return VISE_OK; }
static vise_status_t VISE_CALL f_tile(void *c, const char *n, const char *label, uint64_t key, uint32_t *id) { CHECK(c == &h_ui && !strcmp(n, "atlas_menu") && !strcmp(label, "Atlas Menu") && key == 9); if (refuse_tile) return VISE_ERR_INVALID_ARG; tiles++; *id = 77; return VISE_ERR_UNAVAILABLE; } // téléphone rangé : en attente, accepté
static vise_status_t VISE_CALL f_launch(void *c, uint32_t id, uint32_t *got) { CHECK(c == &h_ui && id == 77); *got = InterlockedExchange(&launched, 0) ? 77 : 0; return VISE_OK; }
static int fake_ui(void *out, unsigned size) {
    uint64_t *t = out; CHECK(size == 744); memset(out, 0, size); *(uint32_t *)out = short_table ? 300 : 744;
    t[16 / 8] = (uintptr_t)&h_ui; t[144 / 8] = (uintptr_t)f_tile; t[384 / 8] = (uintptr_t)f_launch; t[592 / 8] = (uintptr_t)f_picture; return 1;
}
static void run(int ms) { // le jeu tourne : un tick toutes les 10 ms
    for (DWORD t = GetTickCount(); GetTickCount() - t < (DWORD)ms; Sleep(10)) {
        MSG m; while (PeekMessageW(&m, NULL, 0, 0, PM_REMOVE)) DispatchMessageW(&m);
        if (ticker) ticker(NULL, .016);
    }
}
static void hold(int k, int ms) { keys_down[k] = (SHORT)0x8000; run(ms); keys_down[k] = 0; run(60); if (!menu_open) run(100); } // le jeu repart 0,1 s après le relâchement
static void press(int k) { hold(k, 60); }
static void start(void) { CHECK(vise_plugin_init(&h, &info) == VISE_OK); block = fake_block; run(300); }
static void settings_page(void) { press(VK_END); press(VK_RETURN); CHECK(menu_open && page == SETTINGS && selected == 0); }

static void test_navigation(void) {
    press(VK_END); CHECK(menu_open && page == HOME && paused == 1 && blocked);
    press(VK_RETURN); CHECK(page == SETTINGS); press(VK_ESCAPE); CHECK(page == HOME && menu_open);
    press(VK_RIGHT); CHECK(page == SETTINGS); press(VK_BACK); CHECK(page == HOME && menu_open);
    press(VK_ESCAPE); CHECK(!menu_open && !paused);
}
static void test_fin(void) {
    settings_page(); press(VK_DOWN); press(VK_END); CHECK(!menu_open && !paused);
    press(VK_END); CHECK(menu_open && page == HOME && selected == 0); press(VK_END); CHECK(!menu_open);
}
static void test_boucle(void) {
    settings_page(); press(VK_UP); CHECK(selected == LANGUAGE); press(VK_DOWN); CHECK(selected == COLOUR); press(VK_END);
}
static void test_couleur(void) {
    settings_page(); CHECK(opt[COLOUR] == 1); press(VK_RIGHT); CHECK(opt[COLOUR] == 2);
    opt[COLOUR] = 6; press(VK_RIGHT); CHECK(opt[COLOUR] == 0); press(VK_LEFT); CHECK(opt[COLOUR] == 6);
    hold(VK_RIGHT, 700); CHECK(opt[COLOUR] == 0); // touche maintenue : un seul pas
    press(VK_RETURN); CHECK(opt[COLOUR] == 1); press(VK_END);
}
static void test_langue(void) {
    settings_page(); press(VK_DOWN); CHECK(opt[LANGUAGE] == 0); press(VK_RIGHT); CHECK(opt[LANGUAGE] == 1); press(VK_RIGHT); CHECK(opt[LANGUAGE] == 0); press(VK_END);
}
static void test_ferme(void) {
    run(400); blocked = 0; int row = selected, c = opt[COLOUR], l = opt[LANGUAGE];
    press(VK_RIGHT); press(VK_DOWN); press(VK_RETURN); CHECK(!menu_open && !blocked && selected == row && opt[COLOUR] == c && opt[LANGUAGE] == l);
}
static void test_alt_tab(void) {
    press(VK_END); CHECK(paused == 1); front = GetDesktopWindow(); run(200); CHECK(!menu_open && !paused);
    press(VK_END); CHECK(!menu_open); front = game; run(60); CHECK(!menu_open);
}
static void test_chargement(void) { // aucun tick : la pause arriverait en retard
    vise_tick_fn t = ticker; ticker = NULL; run(1500); press(VK_END); CHECK(!menu_open); ticker = t; run(60); CHECK(!menu_open);
}
static void test_touche_tenue(void) { hold(VK_END, 700); CHECK(menu_open); press(VK_END); CHECK(!menu_open); }
static void test_touche_rendue(void) { // la touche qui ferme ne doit pas arriver au jeu
    press(VK_END); keys_down[VK_ESCAPE] = (SHORT)0x8000; run(400); blocked = 0; run(60); CHECK(!menu_open && blocked);
    keys_down[VK_ESCAPE] = 0; run(400); blocked = 0; run(60); CHECK(!blocked);
}
static void pad_hold(unsigned b, int ms) { fake_pad = (LONG)b; run(ms); fake_pad = 0; run(60); if (!menu_open) run(100); }
static void pad_press(unsigned b) { pad_hold(b, 60); }
static void from_phone(unsigned b) { run(550); fake_pad = (LONG)b; launched = 1; run(60); fake_pad = 0; run(60); } // Croix choisit l'icône
static void test_manette(void) {
    run(400); static const unsigned alone[] = {PAD_UP, PAD_DOWN, PAD_LEFT, PAD_RIGHT, PAD_OK, PAD_BACK, PAD_R3};
    for (int i = 0; i < 7; i++) { pad_press(alone[i]); CHECK(!menu_open); } // un seul bouton n'ouvre jamais
    fake_pad = PAD_R3; run(60); fake_pad = PAD_R3 | PAD_DOWN; run(60); fake_pad = 0; run(60); CHECK(!menu_open); // l'ancienne combinaison n'ouvre plus
    from_phone(PAD_OK | PAD_SONY); CHECK(menu_open && paused && selected == 0 && page == HOME && by_pad & PAD_SONY); // la Croix qui choisit l'icône ne valide rien dans le menu
    launched = 1; run(60); CHECK(menu_open); press(VK_END); launched = 1; run(60); CHECK(!menu_open); // un lancement gardé par le téléphone ne rouvre pas
    from_phone(0); CHECK(menu_open);
    press(VK_END); settings_page(); pad_press(PAD_DOWN); CHECK(selected == 1); pad_press(PAD_UP); CHECK(selected == 0);
    int c = opt[COLOUR]; pad_press(PAD_RIGHT); CHECK(opt[COLOUR] == c + 1); pad_press(PAD_LEFT); CHECK(opt[COLOUR] == c);
    pad_press(PAD_BACK); CHECK(page == HOME && menu_open); pad_press(PAD_OK); CHECK(page == SETTINGS);
    pad_press(PAD_BACK); pad_press(PAD_BACK); CHECK(!menu_open && !paused);
    from_phone(PAD_OK); fake_pad = PAD_BACK; run(300); CHECK(!menu_open && paused); // Rond tenu : le jeu attend qu'il soit relâché
    fake_pad = 0; run(200); CHECK(!paused);
    from_phone(PAD_OK); fake_pad = PAD_BACK; run(1300); CHECK(!paused); fake_pad = 0; run(100); // une seconde au plus
    from_phone(PAD_OK); CHECK(by_pad); press(VK_DOWN); CHECK(!by_pad); pad_press(PAD_UP | PAD_SONY); CHECK(by_pad & PAD_SONY); press(VK_END); // le bas du menu suit l'appareil utilisé
    front = GetDesktopWindow(); from_phone(PAD_OK); CHECK(!menu_open); front = game; run(1100); CHECK(!menu_open);
}
static void test_icone(void) {
    CHECK(tiles == 1); // une seule fois
    CHECK(!sent[3] && sent[(128 * 256 + 128) * 4 + 3] == 255); // coins transparents, centre plein
    FILE *f = fopen("build/icone.rgba", "wb"); CHECK(f && fwrite(sent, 1, sizeof sent, f) == sizeof sent); fclose(f); // à regarder
    vise_plugin_shutdown(&h); tiles = 0; refuse_tile = 1; start(); run(300); CHECK(!tiles && strstr(said, "phone icon refused")); // refusée : le menu marche quand même
    refuse_tile = 0; run(400); CHECK(tiles == 1); // puis acceptée, sans attendre longtemps
    press(VK_END); CHECK(menu_open); press(VK_END); vise_plugin_shutdown(&h); tiles = 0; short_table = 1; start(); run(300); CHECK(!tiles && strstr(said, "too old"));
    vise_plugin_shutdown(&h); short_table = 0; phone_here = 0; start(); run(300); CHECK(!tiles); press(VK_END); CHECK(menu_open); press(VK_END);
    vise_plugin_shutdown(&h); phone_here = 1; start(); run(300); CHECK(tiles == 1);
}
static void test_reglages(void) {
    settings_page(); for (int i = 0; i < 3; i++) press(VK_RIGHT);
    press(VK_DOWN); press(VK_RIGHT); CHECK(opt[COLOUR] == 4 && opt[LANGUAGE] == 1); press(VK_END);
    vise_plugin_shutdown(&h); memset(opt, 0, sizeof opt); start(); CHECK(opt[COLOUR] == 4 && opt[LANGUAGE] == 1);
}
static void test_ini_abime(void) {
    vise_plugin_shutdown(&h); FILE *f = _wfopen(settings, L"w"); CHECK(f); fputs("[Atlas Menu]\nCouleur=88\nLangue=-3\n", f); fclose(f);
    start(); CHECK(opt[COLOUR] == 1 && opt[LANGUAGE] == 0);
    windows_language = MAKELANGID(LANG_GERMAN, SUBLANG_GERMAN); defaults(); CHECK(opt[LANGUAGE] == 1);
    windows_language = MAKELANGID(LANG_FRENCH, SUBLANG_FRENCH); defaults(); CHECK(opt[LANGUAGE] == 0);
}
static double light(ARGB c) { // luminance WCAG
    double sum = 0; static const double part[] = {.0722, .7152, .2126};
    for (int i = 0; i < 3; i++) { double v = (c >> 8 * i & 255) / 255.0; sum += part[i] * (v <= .04045 ? v / 12.92 : pow((v + .055) / 1.055, 2.4)); }
    return sum;
}
static void test_contraste(void) {
    for (int i = 0; i <= options[COLOUR].max; i++) {
        ARGB backs[] = {colours[i].ink, shade(colours[i].ink)};
        for (int k = 0; k < 2; k++) { double a = light(backs[k]), b = light(ink_on(backs[k])); CHECK((max(a, b) + .05) / (min(a, b) + .05) >= 4.5); }
    }
}
static void picture(const wchar_t *file, int p) { // image de contrôle, à regarder
    static const CLSID png = {0x557cf406, 0x1a04, 0x11d3, {0x9a, 0x73, 0, 0, 0xf8, 0x1e, 0xf3, 0x2e}};
    ULONG_PTR t; GdiplusStartupInput in = {1, NULL, FALSE, FALSE}; GpBitmap *b = NULL; ARGB top = 0, row = 0, foot = 0, seam = 0;
    page = p; selected = 0; CHECK(!GdiplusStartup(&t, &in, NULL) && !GdipCreateBitmapFromScan0(MENU_W, menu_height(p), 0, PixelFormat32bppPARGB, NULL, &b) && paint(b, 1));
    GdipBitmapGetPixel(b, 4, 4, &top); GdipBitmapGetPixel(b, 4, BANNER + 4, &row); GdipBitmapGetPixel(b, 4, menu_height(p) - 6, &foot);
    GdipBitmapGetPixel(b, 0, BANNER, &seam);
    CHECK(top == shade(colours[opt[COLOUR]].ink) && row == colours[opt[COLOUR]].ink && row != top && seam == row && foot >> 24 == 0xF2 && (foot & 0xFFFFFF) < 0x202020);
    CHECK(!GdipSaveImageToFile((GpImage *)b, file, &png, NULL)); GdipDisposeImage((GpImage *)b); GdiplusShutdown(t); go(HOME);
}
static void test_images(void) { by_pad = PAD_SONY; opt[LANGUAGE] = 1; picture(L"build/manette-en.png", HOME); opt[LANGUAGE] = 0; picture(L"build/manette.png", HOME); by_pad = 0;
    windows_language = MAKELANGID(LANG_FRENCH, SUBLANG_FRENCH); defaults();
    picture(L"build/accueil.png", HOME); picture(L"build/parametres.png", SETTINGS);
    opt[LANGUAGE] = 1; picture(L"build/accueil-en.png", HOME); picture(L"build/parametres-en.png", SETTINGS);
    opt[COLOUR] = 6; picture(L"build/parametres-blanc.png", SETTINGS); defaults();
}
static void test_images_mods(void) {
    mod_here[0] = mod_here[1] = 1; map_here = 1; find_links(); defaults(); opt[LANGUAGE] = 0;
    CHECK(link_count == 2 && rows_in(HOME) == 4 && rows_in(MOD) == 10 && rows_in(MOD + 1) == 2);
    picture(L"build/accueil-mods.png", HOME); picture(L"build/compteur.png", MOD); picture(L"build/sonneries.png", MOD + 1);
    opt[LANGUAGE] = 1; picture(L"build/accueil-mods-en.png", HOME); picture(L"build/compteur-en.png", MOD); picture(L"build/sonneries-en.png", MOD + 1);
    mod_here[2] = 1; find_links(); CHECK(link_count == 3 && rows_in(MOD + 2) == 13); go(MOD + 2); selected = 4; picture(L"build/menu-reperes.png", MOD + 2); mod_here[2] = 0;
    release_links(); CHECK(!link_count && !kept_mods); mod_here[0] = mod_here[1] = 0; map_here = 0; defaults();
}
static void fake_shop(void) { // six états et un téléchargement
    static const wchar_t *const names[][2] = {{L"Compteur", L"Speedometer"}, {L"Sonneries", L"Ringtones"}, {L"Leonida Atlas", L"Leonida Atlas"}};
    wcscpy(shop_root, L"C:\\faux"); shop_list = SHOP_READY; shop_count = 7;
    for (int i = 0; i < 7; i++) { shop_mod *m = &shop_mods[i]; memset(m, 0, sizeof *m); wcscpy(m->name[0], names[i % 3][0]); wcscpy(m->name[1], names[i % 3][1]); wcscpy(m->version, L"1.10.12"); m->state = i < 6 ? i : SHOP_OLD; }
}
static void test_images_boutique(void) {
    find_links(); defaults(); opt[LANGUAGE] = 0; fake_shop(); CHECK(rows_in(HOME) == 2 && rows_in(SHOP) == 7); shop_job = 1; shop_which = 6; shop_percent = 42;
    picture(L"build/accueil-boutique.png", HOME); picture(L"build/boutique.png", SHOP); opt[LANGUAGE] = 1; picture(L"build/boutique-en.png", SHOP);
    shop_job = 0; shop_which = -1; for (int i = 0; i < 5; i++) shop_mods[i].error = i; picture(L"build/boutique-echecs-en.png", SHOP); opt[LANGUAGE] = 0; picture(L"build/boutique-echecs.png", SHOP);
    shop_list = SHOP_OFFLINE; CHECK(rows_in(SHOP) == 1); picture(L"build/boutique-hors-ligne.png", SHOP); shop_list = SHOP_IDLE; shop_count = 0; shop_root[0] = 0; defaults();
}
static void test_images_publiques(void) { // pour la page GitHub
    static const struct { const wchar_t *name, *version; int state; } rows[] = {{L"Speedometer", L"1.1.2", SHOP_CURRENT}, {L"Ringtones", L"1.1.2", SHOP_OLD}, {L"VI Markers", L"1.0.0", SHOP_CURRENT}, {L"VI Jukebox", L"1.0.0", SHOP_ABSENT}, {L"Leonida Atlas", L"1.1.3", SHOP_ABSENT}};
    mod_here[0] = mod_here[1] = mod_here[2] = 1; map_here = 1; find_links(); defaults(); opt[LANGUAGE] = 1; wcscpy(shop_root, L"C:\\faux"); CHECK(rows_in(HOME) == 6); picture(L"build/menu.png", HOME);
    shop_list = SHOP_READY; shop_count = 5; for (int i = 0; i < 5; i++) { shop_mod *m = &shop_mods[i]; memset(m, 0, sizeof *m); wcscpy(m->name[1], rows[i].name); wcscpy(m->version, rows[i].version); m->state = rows[i].state; }
    shop_job = 1; shop_which = 4; shop_percent = 42; picture(L"build/my-mods.png", SHOP); shop_job = 0; shop_which = -1; shop_list = SHOP_IDLE; shop_count = 0; shop_root[0] = 0;
    release_links(); mod_here[0] = mod_here[1] = mod_here[2] = 0; map_here = 0; find_links(); defaults();
}
static HWND panel(void) {
    DWORD who; HWND w = NULL;
    while ((w = FindWindowExW(NULL, w, L"Atlas_Menu", NULL))) { GetWindowThreadProcessId(w, &who); if (who == GetCurrentProcessId()) return w; }
    return NULL;
}
static void test_fenetre(void) {
    CHECK(panel() && !IsWindowVisible(panel())); LONG_PTR ex = GetWindowLongPtrW(panel(), GWL_EXSTYLE), need = WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE;
    CHECK((ex & need) == need); // ne prend ni la souris ni le clavier
    press(VK_END); CHECK(IsWindowVisible(panel())); press(VK_END); CHECK(!IsWindowVisible(panel()));
    press(VK_END); front = GetDesktopWindow(); run(100); CHECK(!IsWindowVisible(panel())); front = game; run(60);
}
static void test_place(void) {
    static const int sizes[][2] = {{1280, 720}, {1920, 1080}, {2560, 1440}, {3440, 1440}, {3840, 2160}, {1280, 1024}};
    press(VK_END); press(VK_RETURN);
    for (int i = 0; i < 6; i++) {
        RECT g, r; SetWindowPos(game, NULL, -9500, -9100, sizes[i][0], sizes[i][1], SWP_NOZORDER | SWP_NOACTIVATE); run(150);
        GetWindowRect(game, &g); GetWindowRect(panel(), &r);
        CHECK(menu_open && r.left > g.left && r.top > g.top && r.right < g.right && r.bottom < g.bottom && r.right - r.left >= (g.right - g.left) / 8);
    }
    SetWindowPos(game, NULL, -9000, -9000, 1920, 1080, SWP_NOZORDER | SWP_NOACTIVATE); press(VK_END);
}
static void mods(int a, int b) { mod_here[0] = a; mod_here[1] = b; value0 = 50; busy0 = turns = repeats = close_it = 0; }
static void test_vivant(void) { CHECK(atlas_menu_alive()); }
static void test_accueil_mods(void) {
    mods(1, 1); press(VK_END); CHECK(rows_in(HOME) == 3 && kept_mods == 2); press(VK_UP); CHECK(selected == 2); press(VK_RETURN); CHECK(page == SETTINGS); press(VK_END);
    CHECK(!kept_mods); mods(0, 1); press(VK_END); CHECK(rows_in(HOME) == 2); press(VK_RETURN); CHECK(page == MOD && rows_in(page) == 2); press(VK_END);
    mods(0, 0); press(VK_END); CHECK(rows_in(HOME) == 1); press(VK_END);
}
static void test_page_mod(void) {
    mod_here[2] = 1; press(VK_END); CHECK(link_count == 1); press(VK_RETURN); press(VK_UP); CHECK(page == MOD && selected == 12);
    markers = 5; fake_link(2); run(60); CHECK(selected == 4 && menu_open); press(VK_DOWN); CHECK(!selected); press(VK_END); markers = 13; mod_here[2] = 0; // des lignes en moins : la sélection suit
    mods(1, 1); press(VK_END); press(VK_RETURN); CHECK(page == MOD && !turns); press(VK_DOWN); press(VK_RIGHT); CHECK(turns == 1 && last_i == 1 && last_way == 1);
    press(VK_LEFT); CHECK(last_way == -1); press(VK_RETURN); CHECK(turns == 3 && last_way == 0 && !repeats); press(VK_ESCAPE); CHECK(page == HOME && menu_open); press(VK_END);
}
static void test_repetition(void) {
    mods(1, 0); press(VK_END); hold(VK_RIGHT, 700); CHECK(page == MOD && !turns); // la touche qui ouvre la page n'y règle rien
    hold(VK_RIGHT, 700); CHECK(turns >= 4 && repeats == turns - 1); turns = 0; hold(VK_RETURN, 700); CHECK(turns == 1); press(VK_END);
}
static void test_ferme_demande(void) {
    mods(1, 0); press(VK_END); press(VK_RETURN); CHECK(paused); close_it = 1; keys_down[VK_RETURN] = (SHORT)0x8000; run(400); CHECK(!menu_open && paused && !kept_mods); // touche encore tenue : le jeu la prendrait pour un saut
    blocked = 0; run(60); CHECK(blocked); keys_down[VK_RETURN] = 0; run(60);
    CHECK(paused); run(200); CHECK(!paused);
    press(VK_END); press(VK_RETURN); keys_down[VK_RETURN] = (SHORT)0x8000; run(1400); CHECK(!menu_open && !paused); keys_down[VK_RETURN] = 0; run(300); // jamais plus d'une seconde sans menu
}
static void place_mod(void) { mods(1, 0); press(VK_END); press(VK_RETURN); close_it = busy0 = 1; press(VK_RETURN); run(400); CHECK(!menu_open && paused && kept_mods == 1); }
static void test_pause_placement(void) { // la caméra suit la souris malgré le blocage : le jeu reste en pause pendant le placement
    place_mod(); press(VK_END); CHECK(!menu_open && paused); busy0 = 0; run(100); CHECK(!paused && !kept_mods && !menu_open); // Fin valide le placement, sans rouvrir le menu
    place_mod(); front = GetDesktopWindow(); run(200); CHECK(!paused && !kept_mods); front = game; busy0 = 0; run(60);
    place_mod(); run(1500); CHECK(!paused && !kept_mods); busy0 = 0; run(60); // mod bloqué : le jeu repart quand même
    place_mod(); busy0 = 0; run(100); press(VK_END); CHECK(menu_open && paused); press(VK_END); CHECK(!paused);
}
static void test_occupe(void) { // le compteur valide sa position avec Fin : aucun menu derrière
    mods(1, 0); busy0 = 1; keys_down[VK_END] = (SHORT)0x8000; run(100); CHECK(!menu_open && !kept_mods); busy0 = 0; run(400); CHECK(!menu_open);
    keys_down[VK_END] = 0; run(60); press(VK_END); CHECK(menu_open); press(VK_END);
}
static void test_contrat_refuse(void) {
    for (int i = 2; i < 4; i++) { mods(i, 0); press(VK_END); CHECK(menu_open && rows_in(HOME) == 1 && !kept_mods); press(VK_END); }
    mods(1, 0); bad_size = 1; press(VK_END); CHECK(rows_in(HOME) == 1 && !kept_mods); press(VK_END); bad_size = 0;
}
static void test_valeur_vivante(void) { // la valeur change toute seule : redessiner, et seulement alors
    mods(1, 0); press(VK_END); press(VK_RETURN); run(100); unsigned n = draws; run(200); CHECK(draws == n); value0 = 55; for (int i = 0; i < 20 && draws == n; i++) run(50); run(100); CHECK(draws == n + 1); press(VK_END);
}
static void test_place_10(void) {
    static const int sizes[][2] = {{1280, 720}, {3440, 1440}}; mods(1, 0); press(VK_END); press(VK_RETURN);
    for (int i = 0; i < 2; i++) {
        RECT g, w; SetWindowPos(game, NULL, -9500, -9100, sizes[i][0], sizes[i][1], SWP_NOZORDER | SWP_NOACTIVATE); run(150);
        GetWindowRect(game, &g); GetWindowRect(panel(), &w); CHECK(menu_open && page == MOD && w.top > g.top && w.bottom < g.bottom && w.right < g.right);
    }
    SetWindowPos(game, NULL, -9000, -9000, 1920, 1080, SWP_NOZORDER | SWP_NOACTIVATE); press(VK_END); mods(0, 0);
}
static void restart(int minor, int size) { vise_plugin_shutdown(&h); h.abi_minor = (uint16_t)minor; h.size = (uint32_t)size; hellos = opens = opened_paused = 0; start(); }
static void test_carte(void) {
    map_answers = 0; restart(10, sizeof h); CHECK(hellos == 1 && listener); run(2100); CHECK(hellos == 2); // redemande : la carte peut se charger après
    press(VK_END); CHECK(rows_in(HOME) == 1); press(VK_END);
    map_answers = 1; run(2100); int n = hellos; run(2200); CHECK(hellos == n); // elle a répondu : plus de question
    mods(1, 0); press(VK_END); CHECK(rows_in(HOME) == 3 && paused); press(VK_DOWN); CHECK(!opens); press(VK_RETURN); run(100); CHECK(!menu_open && !paused && opens == 1 && !opened_paused);
    press(VK_END); press(VK_DOWN); press(VK_DOWN); press(VK_RETURN); CHECK(page == SETTINGS && opens == 1); press(VK_END); mods(0, 0);
    press(VK_END); refuse = 1; press(VK_RETURN); run(100); CHECK(!menu_open && paused && opens == 1); refuse = 0; run(60); CHECK(!paused && opens == 2); // reprise refusée : la carte attend
    int gone = unsubscribed; restart(1, offsetof(vise_host_api_v1, is_menu_open)); CHECK(unsubscribed == gone + 1 && !listener && !hellos); // VISE ancien : pas de carte, le reste marche
    press(VK_END); CHECK(menu_open && rows_in(HOME) == 1); press(VK_END); map_answers = 0;
}
static void test_boutique(void) {
    CHECK(!shop_root[0]); wcscpy(shop_root, L"Z:\\nulle part"); wcscpy(list_url, L"http://127.0.0.1:9/mods.ini"); mods(0, 0);
    press(VK_END); CHECK(rows_in(HOME) == 2 && shop_list == SHOP_IDLE); press(VK_DOWN); press(VK_UP); CHECK(shop_list == SHOP_IDLE); // aucun réseau avant la page
    press(VK_RETURN); CHECK(page == SHOP && shop_list != SHOP_IDLE); for (int i = 0; shop_job && i < 200; i++) run(50);
    CHECK(!shop_job && shop_list == SHOP_OFFLINE && rows_in(SHOP) == 1 && menu_open && paused); press(VK_LEFT); CHECK(shop_list == SHOP_OFFLINE);
    press(VK_ESCAPE); CHECK(page == HOME); press(VK_DOWN); press(VK_RETURN); CHECK(page == SETTINGS); press(VK_END);
    fake_shop(); shop_job = 1; shop_which = 1; shop_percent = 10; press(VK_END); press(VK_RETURN); CHECK(page == SHOP && shop_list == SHOP_READY && shop_count == 7); // téléchargement en cours : la liste reste
    run(60); unsigned n = draws; shop_percent = 11; run(100); CHECK(draws > n); press(VK_RETURN); CHECK(shop_which == 1); // un seul à la fois
    press(VK_END); run(60); CHECK(!menu_open && !paused && shop_job && !shop_quit); // le jeu repart, le téléchargement continue
    shop_job = 0; shop_which = -1; press(VK_END); press(VK_UP); CHECK(selected == 1); press(VK_END); shop_list = SHOP_IDLE; shop_count = 0; shop_root[0] = 0;
}
static void test_dessin_refuse(void) { // jamais de jeu en pause sans menu visible
    refuse_draw = 1; press(VK_END); run(100); CHECK(!menu_open && !paused && !IsWindowVisible(panel())); refuse_draw = 0;
    CHECK(strstr(said, "cannot draw")); press(VK_END); CHECK(menu_open && IsWindowVisible(panel())); press(VK_END); CHECK(!paused);
}
static void test_fenetre_ratee(void) { // Windows peut rater la fenêtre du jeu un instant : le menu reste
    press(VK_END); CHECK(menu_open); miss = 1; run(1300); CHECK(menu_open && paused); miss = 0; press(VK_END);
}
static int traced(const char *what) { // journal écrit sans passer par le jeu
    char t[8192] = ""; wchar_t file[MAX_PATH]; DWORD n = 0; wcscpy(file, ini); wcscpy(file + wcslen(file) - 4, L".log");
    HANDLE f = CreateFileW(file, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL); CHECK(f != INVALID_HANDLE_VALUE);
    ReadFile(f, t, sizeof t - 1, &n, NULL); CloseHandle(f); return strstr(t, what) != NULL;
}
static void test_jeu_muet(void) { // le jeu ne nous appelle plus pendant la pause : le journal le dit quand même
    press(VK_END); CHECK(paused && traced("opened") && !traced("no tick"));
    Sleep(1500); CHECK(traced("no tick")); keys_down[VK_END] = (SHORT)0x8000; Sleep(100); keys_down[VK_END] = 0; Sleep(60);
    CHECK(!menu_open && traced("closed by key 0x23") && paused && !traced("ticks back")); // fermé, mais personne pour rendre le jeu
    run(100); CHECK(!paused && traced("ticks back"));
    press(VK_END); front = GetDesktopWindow(); run(100); front = game; run(60); CHECK(traced("closed: game not in front"));
}
static void test_fenetre_perdue(void) { // le jeu cache sa fenêtre : même règle
    press(VK_END); CHECK(menu_open); ShowWindow(game, SW_HIDE); run(1300); CHECK(!menu_open && !paused); ShowWindow(game, SW_SHOWNOACTIVATE); run(60);
}
static const vise_host_api_v1 full = {.size = sizeof h, .abi_major = 1, .abi_minor = 10, .log = f_log, .register_tick = f_tick, .unregister_tick = f_untick, .invoke_native = f_native, .subscribe_event = f_sub, .unsubscribe_event = f_unsub, .emit_event = f_emit};
// Sans argument : tout. « menu », « fenetre », « mods » ou « carte » : une partie, à lancer depuis des copies pour avoir des fichiers de réglages séparés.
int main(int count, char **args) {
    int half = count < 2 ? 0 : !strcmp(args[1], "menu") ? 1 : !strcmp(args[1], "mods") ? 3 : !strcmp(args[1], "carte") ? 4 : 2; h = full;
    GetModuleFileNameW(NULL, settings, MAX_PATH); wcscpy(settings + wcslen(settings) - 4, L".ini"); DeleteFileW(settings);
    SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    if (!half || half == 2) { CHECK(!atlas_menu_alive()); test_contraste(); test_images(); test_images_mods(); test_images_boutique(); test_images_publiques(); test_pause(); test_commandes(); test_script_stable(); test_demarrage(); }
    WNDCLASSW wc = {.lpfnWndProc = DefWindowProcW, .hInstance = GetModuleHandleW(NULL), .lpszClassName = L"FauxJeu"}; RegisterClassW(&wc);
    HWND owner = CreateWindowExW(0, L"FauxJeu", L"", WS_POPUP, 0, 0, 1, 1, NULL, NULL, wc.hInstance, NULL); // jamais montrée : garde le faux jeu hors de la barre des tâches
    game = CreateWindowExW(0, L"FauxJeu", L"Faux jeu", WS_POPUP, -9000, -9000, 1920, 1080, owner, NULL, wc.hInstance, NULL);
    CHECK(game); ShowWindow(game, SW_SHOWNOACTIVATE); front = game; start();
    if (half < 2) { test_navigation(); test_fin(); test_boucle(); test_couleur(); test_langue(); test_ferme(); test_touche_tenue(); test_touche_rendue(); test_manette(); test_icone(); test_reglages(); test_ini_abime(); }
    if (!half || half == 3) { test_vivant(); test_accueil_mods(); test_page_mod(); test_repetition(); test_ferme_demande(); test_pause_placement(); test_occupe(); test_contrat_refuse(); test_valeur_vivante(); }
    if (!half || half == 4) { test_place_10(); test_carte(); test_boutique(); }
    if (!half || half == 2) { test_alt_tab(); test_chargement(); test_fenetre(); test_place(); test_dessin_refuse(); test_fenetre_ratee(); test_jeu_muet(); test_fenetre_perdue(); }
    vise_plugin_shutdown(&h); DeleteFileW(settings); DestroyWindow(game); DestroyWindow(owner);
    CHECK(!panel() && !atlas_menu_alive() && !kept_mods);
    HMODULE m = LoadLibraryW(L"build/Atlas_Menu.asi"); // le vrai fichier livré
    CHECK(m && GetProcAddress(m, "vise_plugin_init") && GetProcAddress(m, "vise_plugin_shutdown") && GetProcAddress(m, "atlas_menu_alive"));
    printf("%s : OK\n", count < 2 ? "tout" : args[1]);
    return 0;
}
