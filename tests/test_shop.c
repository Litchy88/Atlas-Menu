// « Mes mods » hors du jeu : un faux dossier VODKA (accent et espace) et un petit serveur local. Aucun accès à Internet.
#include <winsock2.h>
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
static wchar_t home[64], list_url[96];
#define SHOP_LOCAL
#define SHOP_HOME home
#define SHOP_LIST list_url
// Déplacement refusé à partir du n-ième : disque plein ou fichier pris.
static int moves_left = -1; static BOOL WINAPI fake_move(LPCWSTR a, LPCWSTR b, DWORD f) { if (!moves_left) { SetLastError(ERROR_ACCESS_DENIED); return FALSE; } if (moves_left > 0) moves_left--; return MoveFileExW(a, b, f); }
static int disk_full; static BOOL WINAPI fake_space(LPCWSTR d, ULARGE_INTEGER *a, ULARGE_INTEGER *b, ULARGE_INTEGER *c) { BOOL ok = GetDiskFreeSpaceExW(d, a, b, c); if (disk_full) a->QuadPart = 1000; return ok; }
#define MoveFileExW fake_move
#define GetDiskFreeSpaceExW fake_space
#include "../src/shop.h"
#undef MoveFileExW
#undef GetDiskFreeSpaceExW
#define CHECK(c) do { if (!(c)) { printf("ECHEC ligne %d: %s (erreur Windows %lu)\n", __LINE__, #c, GetLastError()); exit(1); } } while (0)

static wchar_t base[MAX_PATH];
static const wchar_t *at(const wchar_t *rel) { static wchar_t t[4][MAX_PATH]; static int n; n = (n + 1) & 3; swprintf(t[n], MAX_PATH, L"%ls\\%ls", base, rel); return t[n]; }
static void spit(const wchar_t *rel, const char *text) {
    wchar_t p[MAX_PATH]; wcscpy(p, at(rel)); shop_parents(p); DWORD n; HANDLE f = CreateFileW(p, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    CHECK(f != INVALID_HANDLE_VALUE && WriteFile(f, text, (DWORD)strlen(text), &n, NULL)); CloseHandle(f);
}
static int holds(const wchar_t *rel, const char *text) { // text NULL : le fichier n'existe pas
    char t[256] = ""; DWORD n = 0; HANDLE f = CreateFileW(at(rel), GENERIC_READ, 7, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) return !text;
    ReadFile(f, t, 255, &n, NULL); CloseHandle(f); return text && !strcmp(t, text);
}
static void shell(const wchar_t *folder, const wchar_t *line) {
    wchar_t c[600]; wcscpy(c, line); STARTUPINFOW s = {.cb = sizeof s}; PROCESS_INFORMATION p; DWORD code = 1;
    CHECK(CreateProcessW(NULL, c, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, at(folder), &s, &p));
    WaitForSingleObject(p.hProcess, 20000); GetExitCodeProcess(p.hProcess, &code); CloseHandle(p.hProcess); CloseHandle(p.hThread); CHECK(!code);
}
static void clean(void) { shell(L".", L"cmd /c for /d %d in (*) do @rd /s /q \"%d\""); DeleteFileW(at(L"S.zip")); DeleteFileW(at(L"connexion.exe")); DeleteFileW(at(L"vieux.asi")); } // base est à nous, dans build

// Serveur : une réponse par adresse. cut = coupe la connexion après tant d'octets.
static struct { const char *path; const char *head; char *body; int size, cut; } pages[8]; static int page_count; static volatile LONG asked; static SOCKET door; static int port;
static DWORD WINAPI serve(void *x) {
    (void)x;
    for (;;) {
        SOCKET s = accept(door, NULL, NULL); if (s == INVALID_SOCKET) return 0;
        char q[2048] = "", h[512]; int n = 0, k, i; asked++;
        while (n < 2047 && !strstr(q, "\r\n\r\n") && (k = recv(s, q + n, 2047 - n, 0)) > 0) { n += k; q[n] = 0; }
        for (i = 0; i < page_count; i++) { size_t l = strlen(pages[i].path); if (!strncmp(q + 4, pages[i].path, l) && q[4 + l] == ' ') break; }
        if (i == page_count) send(s, "HTTP/1.1 404 No\r\nContent-Length: 0\r\nConnection: close\r\n\r\n", 57, 0);
        else {
            n = snprintf(h, sizeof h, "HTTP/1.1 %s\r\nContent-Length: %d\r\nConnection: close\r\n\r\n", pages[i].head, pages[i].size); send(s, h, n, 0);
            send(s, pages[i].body, pages[i].cut ? pages[i].cut : pages[i].size, 0);
        }
        shutdown(s, SD_SEND); while (recv(s, q, sizeof q, 0) > 0) {} closesocket(s);
    }
}
static void open_door(void) {
    WSADATA w; struct sockaddr_in a = {.sin_family = AF_INET, .sin_addr.s_addr = htonl(INADDR_LOOPBACK)}; int l = sizeof a;
    CHECK(!WSAStartup(0x202, &w)); door = socket(AF_INET, SOCK_STREAM, 0); CHECK(!bind(door, (void *)&a, l) && !listen(door, 8) && !getsockname(door, (void *)&a, &l));
    port = ntohs(a.sin_port); swprintf(home, 64, L"http://127.0.0.1:%d/", port); swprintf(list_url, 96, L"%lsmods.ini", home); CloseHandle(CreateThread(NULL, 0, serve, NULL, 0, NULL));
}
static char *slurp(const wchar_t *rel, int *size) {
    HANDLE f = CreateFileW(at(rel), GENERIC_READ, 7, NULL, OPEN_EXISTING, 0, NULL); CHECK(f != INVALID_HANDLE_VALUE); DWORD n = GetFileSize(f, NULL); char *b = malloc(n + 1);
    CHECK(ReadFile(f, b, n, &n, NULL)); CloseHandle(f); b[n] = 0; *size = (int)n; return b;
}

static const char *good = "[Liste]\r\nFormat=1\r\nMods=Speedo\r\n[Speedo]\r\nNomFR=Compteur\r\nNomEN=Speedometer\r\nVersion=1.1.0\r\nFichier=plugins\\S.asi\r\n"
    "Adresse=%lsS.zip\r\nTaille=%d\r\nPaquet=%ls\r\nActuelle=%ls\r\nAnciennes=%ls\r\n";
static wchar_t h_new[65], h_old[65], h_zip[65]; static int zip_size;
static void write_list(const char *from, const char *to) { // from remplacé par to
    char t[2048], u[2048]; snprintf(t, sizeof t, good, home, zip_size, h_zip, h_new, h_old); char *p = from ? strstr(t, from) : NULL; CHECK(!from || p);
    if (p) snprintf(u, sizeof u, "%.*s%s%s", (int)(p - t), t, to, p + strlen(from)); else strcpy(u, t);
    spit(L"plugins\\Atlas_Menu\\mods.ini", u); WritePrivateProfileStringW(NULL, NULL, NULL, at(L"plugins\\Atlas_Menu\\mods.ini"));
}
static int read_list(const char *from, const char *to) { write_list(from, to); return shop_read(at(L"plugins\\Atlas_Menu\\mods.ini")); }
static void package(void) { // paquet rangé comme VODKA
    spit(L"fab\\plugins\\S.asi", "neuf"); spit(L"fab\\plugins\\S\\config.ini", "ini neuf"); spit(L"fab\\plugins\\S\\aide.txt", "aide neuve"); spit(L"fab\\plugins\\S\\Audio\\LISEZ.txt", "audio neuf");
    spit(L"fab\\scripts\\s.luau", "script neuf"); spit(L"fab\\LICENSE", "licence"); spit(L"fab\\connexion.exe", "outil neuf"); shell(L"fab", L"C:\\Windows\\System32\\tar.exe -a -cf ..\\S.zip plugins scripts connexion.exe LICENSE");
    spit(L"vieux.asi", "vieux"); CHECK(shop_hash(at(L"fab\\plugins\\S.asi"), h_new) && shop_hash(at(L"vieux.asi"), h_old) && shop_hash(at(L"S.zip"), h_zip));
    int n; pages[0].path = "/S.zip"; pages[0].head = "200 OK"; pages[0].body = slurp(L"S.zip", &n); pages[0].size = zip_size = n; page_count = 1;
}
static void old_install(void) {
    spit(L"plugins\\S.asi", "vieux"); spit(L"plugins\\S\\config.ini", "mes reglages"); spit(L"plugins\\S\\aide.txt", "aide vieille"); spit(L"plugins\\S\\Audio\\LISEZ.txt", "a moi"); spit(L"plugins\\S\\Audio\\a.mp3", "ma musique"); spit(L"scripts\\s.luau", "script vieux"); spit(L"connexion.exe", "outil vieux");
}
static int is_old(void) { return holds(L"plugins\\S.asi", "vieux") && holds(L"plugins\\S\\aide.txt", "aide vieille") && holds(L"scripts\\s.luau", "script vieux") && holds(L"plugins\\S\\config.ini", "mes reglages") && holds(L"connexion.exe", "outil vieux"); }
static int is_new(void) { return holds(L"plugins\\S.asi", "neuf") && holds(L"plugins\\S\\aide.txt", "aide neuve") && holds(L"scripts\\s.luau", "script neuf") && holds(L"connexion.exe", "outil neuf"); }
static int mine_kept(void) { return holds(L"plugins\\S\\config.ini", "mes reglages") && holds(L"plugins\\S\\Audio\\LISEZ.txt", "a moi") && holds(L"plugins\\S\\Audio\\a.mp3", "ma musique"); }
static int nothing_waits(void) { return GetFileAttributesW(at(L"plugins\\Atlas_Menu\\attente\\Speedo")) == INVALID_FILE_ATTRIBUTES; }
static void again(int installed) { clean(); package(); if (installed) old_install(); CHECK(read_list(NULL, NULL) == 1); }

static void test_liste(void) {
    again(1); shop_mod *m = shop_mods; CHECK(!wcscmp(m->name[0], L"Compteur") && !wcscmp(m->name[1], L"Speedometer") && !wcscmp(m->version, L"1.1.0") && (int)m->size == zip_size);
    CHECK(m->state == SHOP_OLD); spit(L"plugins\\S.asi", "neuf"); CHECK(shop_state(m) == SHOP_CURRENT); spit(L"plugins\\S.asi", "autre"); CHECK(shop_state(m) == SHOP_UNKNOWN);
    DeleteFileW(at(L"plugins\\S.asi")); CHECK(shop_state(m) == SHOP_ABSENT); spit(L"plugins\\.disabled\\S.asi", "vieux"); CHECK(shop_state(m) == SHOP_DISABLED);
    static const char *const bad[][2] = {{"Format=1", "Format=2"}, {"Fichier=plugins\\S.asi", "Fichier=plugins\\..\\S.asi"}, {"Fichier=plugins", "Fichier=C:\\plugins"}, {"Fichier=plugins\\", "Fichier=autre\\"}, {"Fichier=plugins\\S.asi", "Fichier=connexion.exe"},
        {"Version=1.1.0", "Version="}, {"NomFR=Compteur", ""}, {"Adresse=http://127.0.0.1", "Adresse=http://exemple.test"}, {"Adresse=http", "Adresse=ftp"}, {"Taille=", "Taille=-"}, {"Paquet=", "Paquet=zz"}, {"Actuelle=", "Actuelle=0"}, {"Mods=Speedo", "Mods=..\\x"}, {"Mods=Speedo", "Mods="}};
    for (int i = 0; i < (int)(sizeof bad / sizeof *bad); i++) if (read_list(bad[i][0], bad[i][1])) { printf("ECHEC accepte: %s\n", bad[i][1]); exit(1); }
    CHECK(read_list("Mods=Speedo", "Mods=Inconnu,Speedo") == 1); // un mod mal décrit ne cache pas les autres
}
static void test_adresses(void) { // règles du vrai programme
    CHECK(shop_trusted(L"https://github.com/a") && shop_trusted(L"https://raw.githubusercontent.com/a") && shop_trusted(L"https://release-assets.githubusercontent.com/a?b=c"));
    CHECK(!shop_trusted(L"http://github.com/a") && !shop_trusted(L"https://github.com.exemple.test/a") && !shop_trusted(L"https://xgithubusercontent.com/a") && !shop_trusted(L"https://github.com@exemple.test/a") && !shop_trusted(L"n'importe quoi"));
}
static void test_mise_a_jour(void) {
    again(1); CHECK(!shop_get(shop_mods) && shop_percent == 100 && is_old() && shop_state(shop_mods) == SHOP_WAITING); // rien ne bouge pendant la partie
    CHECK(shop_apply_all() == 1 && !shop_failed && is_new() && mine_kept() && nothing_waits() && shop_state(shop_mods) == SHOP_CURRENT);
    CHECK(holds(L"plugins\\Atlas_Menu\\avant\\Speedo\\plugins\\S.asi", "vieux") && holds(L"LICENSE", NULL)); CHECK(!shop_apply_all() && is_new());
}
static void test_installation(void) { // le module se pose tout de suite, le script attend
    again(0); CHECK(!shop_get(shop_mods) && holds(L"plugins\\S.asi", "neuf") && holds(L"plugins\\S\\config.ini", "ini neuf") && holds(L"scripts\\s.luau", NULL) && shop_state(shop_mods) == SHOP_WAITING);
    CHECK(shop_apply_all() == 1 && is_new() && nothing_waits());
}
static void test_retour(void) { // échec à chaque étape de la copie : tout revient
    for (int n = 0; n < 4; n++) {
        again(1); CHECK(!shop_get(shop_mods)); moves_left = n; int did = shop_apply_all(); moves_left = -1; // le retour utilise aussi des déplacements : voir shop_undo
        CHECK(!did && shop_failed == 1 && is_old() && mine_kept() && nothing_waits() && shop_state(shop_mods) == SHOP_OLD);
    }
    again(1); CHECK(!shop_get(shop_mods)); HANDLE f = CreateFileW(at(L"plugins\\S.asi"), GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL); // fichier pris par un autre programme
    CHECK(!shop_apply_all() && shop_failed == 1); CloseHandle(f); CHECK(is_old() && mine_kept());
}
static void test_coupure(void) { // jeu tué au milieu de la copie : la suite au lancement suivant
    again(1); CHECK(!shop_get(shop_mods)); shop_stop_after = 2; CHECK(!shop_apply_all()); shop_stop_after = 0; CHECK(!is_old() && !is_new());
    CHECK(shop_apply_all() == 1 && is_new() && mine_kept() && holds(L"plugins\\Atlas_Menu\\avant\\Speedo\\plugins\\S.asi", "vieux") && holds(L"plugins\\Atlas_Menu\\avant\\Speedo\\plugins\\S\\aide.txt", "aide vieille"));
    again(1); CHECK(!shop_get(shop_mods)); DeleteFileW(at(L"plugins\\Atlas_Menu\\attente\\Speedo\\pret")); CHECK(!shop_apply_all() && is_old() && nothing_waits()); // téléchargement jamais fini
}
static void refused(int error) { int e = shop_get(shop_mods); if (e != error) printf("erreur %d au lieu de %d\n", e, error); CHECK(e == error && nothing_waits() && is_old() && shop_state(shop_mods) == SHOP_OLD); }
static void test_refus(void) {
    again(1); pages[0].body[60] ^= 1; refused(SHOP_BAD); pages[0].body[60] ^= 1;
    pages[0].size--; refused(SHOP_NET); pages[0].size++; pages[0].cut = 50; refused(SHOP_NET); pages[0].cut = 0;
    shop_mods->size--; refused(SHOP_BAD); shop_mods->size++; // plus gros qu'annoncé
    page_count = 0; refused(SHOP_NET); page_count = 1; disk_full = 1; refused(SHOP_DISK); disk_full = 0;
    char away[128]; snprintf(away, sizeof away, "302 Found\r\nLocation: http://localhost:%d/T.zip", port); pages[1] = pages[0]; pages[1].path = "/T.zip"; pages[0].head = away; page_count = 2; refused(SHOP_NET); // renvoi ailleurs
    snprintf(away, sizeof away, "302 Found\r\nLocation: http://127.0.0.1:%d/T.zip", port); CHECK(!shop_get(shop_mods)); // renvoi permis
    again(1); wcscpy(shop_mods->file, L"plugins\\Z.asi"); CHECK(shop_get(shop_mods) == SHOP_BAD && nothing_waits()); // paquet sans le module annoncé
}
static void test_page(void) { // le fil de travail, comme depuis le menu
    again(1); int n; pages[1] = pages[0]; pages[1].path = "/mods.ini"; pages[1].body = slurp(L"plugins\\Atlas_Menu\\mods.ini", &n); pages[1].size = n; page_count = 2; DeleteFileW(at(L"plugins\\Atlas_Menu\\mods.ini"));
    LONG before = asked; shop_count = 0; shop_list = SHOP_IDLE; CHECK(shop_begin(-1) && !shop_begin(-1)); while (shop_job) Sleep(5); CHECK(shop_list == SHOP_READY && shop_count == 1 && asked == before + 1);
    CHECK(shop_begin(0)); while (shop_job) Sleep(5); CHECK(shop_mods->state == SHOP_WAITING && !shop_mods->error && is_old());
    CHECK(!shop_begin(0)); // déjà en attente
    page_count = 0; CHECK(shop_begin(-1)); while (shop_job) Sleep(5); CHECK(shop_list == SHOP_OFFLINE && !shop_count);
}
int main(void) {
    GetFullPathNameW(L"build\\faux VODKA été", MAX_PATH, base, NULL); CreateDirectoryW(base, NULL); wcscpy(shop_root, base); open_door();
    test_adresses(); test_liste(); test_mise_a_jour(); test_installation(); test_retour(); test_coupure(); test_refus(); test_page(); clean(); RemoveDirectoryW(base);
    printf("shop : OK\n"); return 0;
}
