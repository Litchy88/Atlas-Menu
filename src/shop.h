// « Mes mods » : la liste en ligne, le téléchargement vérifié et la mise en place au lancement suivant.
// Un fil à part travaille ; le fil d'affichage ne lit que shop_mods, une fois shop_list à SHOP_READY.
#include <windows.h>
#include <winhttp.h>
#include <bcrypt.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <wchar.h>
#ifndef SHOP_HOME
#define SHOP_HOME L"https://github.com/Litchy88/" // seuls les paquets de Litchy
#define SHOP_LIST L"https://raw.githubusercontent.com/Litchy88/Atlas-Menu/main/mods.ini"
#endif
#define SHOP_MAX 8
#define SHOP_LIST_MAX 65536
#define SHOP_PACK_MAX 0x40000000

enum { SHOP_ABSENT, SHOP_OLD, SHOP_CURRENT, SHOP_UNKNOWN, SHOP_DISABLED, SHOP_WAITING };
enum { SHOP_OK, SHOP_NET, SHOP_BAD, SHOP_DISK, SHOP_FILES };     // erreurs
enum { SHOP_IDLE, SHOP_LISTING, SHOP_READY, SHOP_OFFLINE };      // la liste
// Empreintes : une place de plus, pour voir celles qui sont trop longues.
typedef struct { wchar_t key[24], name[2][24], version[12], file[96], url[256], pack[66], now[66], old[1024]; DWORD size; volatile LONG state, error; } shop_mod;
static shop_mod shop_mods[SHOP_MAX];
static volatile LONG shop_count, shop_list, shop_job, shop_which = -1, shop_percent, shop_quit;
static int shop_failed; // mises en place annulées au lancement
static wchar_t shop_root[MAX_PATH]; // dossier de VODKA ; vide : pas de page

#ifdef SHOP_LOCAL
static int shop_stop_after; // essais : fait comme si le jeu était tué après tant de fichiers
#endif

// Chemin trop long : vide, donc refusé par toutes les fonctions de Windows.
static int shop_path(wchar_t out[MAX_PATH], const wchar_t *format, ...) {
    va_list a; va_start(a, format); int n = _vsnwprintf(out, MAX_PATH, format, a); va_end(a);
    if (n < 0 || n >= MAX_PATH) out[0] = 0;
    return out[0] != 0;
}
#define SHOP_DIR L"%ls\\plugins\\Atlas_Menu\\"
static int shop_there(const wchar_t *p) { return p[0] && GetFileAttributesW(p) != INVALID_FILE_ATTRIBUTES; }
static void shop_parents(const wchar_t *file) {
    wchar_t p[MAX_PATH]; wcscpy(p, file);
    for (wchar_t *s = wcschr(p, L'\\'); s && (s = wcschr(s + 1, L'\\'));) { *s = 0; CreateDirectoryW(p, NULL); *s = L'\\'; }
}
static void shop_wipe(const wchar_t *folder) { // seulement chez nous ; un lien est retiré sans être suivi
    wchar_t p[MAX_PATH]; WIN32_FIND_DATAW d; HANDLE f;
    if (!wcsstr(folder, L"\\plugins\\Atlas_Menu\\")) return;
    if (shop_path(p, L"%ls\\*", folder) && (f = FindFirstFileW(p, &d)) != INVALID_HANDLE_VALUE) {
        do {
            if (!wcscmp(d.cFileName, L".") || !wcscmp(d.cFileName, L"..") || !shop_path(p, L"%ls\\%ls", folder, d.cFileName)) continue;
            if (!(d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) { SetFileAttributesW(p, FILE_ATTRIBUTE_NORMAL); DeleteFileW(p); }
            else if (d.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) RemoveDirectoryW(p);
            else shop_wipe(p);
        } while (FindNextFileW(f, &d));
        FindClose(f);
    }
    RemoveDirectoryW(folder);
}

static int shop_hash(const wchar_t *file, wchar_t out[65]) { // SHA-256 ; fil de travail seulement
    static const wchar_t hex[] = L"0123456789abcdef"; static BYTE part[65536];
    BCRYPT_ALG_HANDLE a = NULL; BCRYPT_HASH_HANDLE h = NULL; BYTE sum[32]; DWORD n = 0; int ok = 0;
    HANDLE f = CreateFileW(file, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, NULL);
    if (f == INVALID_HANDLE_VALUE) return 0;
    if (!BCryptOpenAlgorithmProvider(&a, BCRYPT_SHA256_ALGORITHM, NULL, 0) && !BCryptCreateHash(a, &h, NULL, 0, NULL, 0, 0)) {
        while ((ok = ReadFile(f, part, sizeof part, &n, NULL)) && n && !shop_quit) if (BCryptHashData(h, part, n, 0)) { ok = 0; break; }
        ok = ok && !n && !BCryptFinishHash(h, sum, 32, 0);
    }
    if (h) BCryptDestroyHash(h);
    if (a) BCryptCloseAlgorithmProvider(a, 0);
    CloseHandle(f);
    for (int i = 0; ok && i < 32; i++) { out[2 * i] = hex[sum[i] >> 4]; out[2 * i + 1] = hex[sum[i] & 15]; }
    out[ok ? 64 : 0] = 0;
    return ok;
}

// Un chemin de paquet : dans plugins ou scripts, et nulle part ailleurs. Seule exception, l'outil de VI Jukebox qui relie le compte, à côté de vodka.exe.
#define SHOP_TOOL L"connexion.exe"
static int shop_inside(const wchar_t *rel) {
    return !wcscmp(rel, SHOP_TOOL) || ((!wcsncmp(rel, L"plugins\\", 8) || !wcsncmp(rel, L"scripts\\", 8)) && rel[8] && !wcsstr(rel, L"..") && !wcspbrk(rel, L":/*?\"<>|"));
}
static int shop_trusted(const wchar_t *url) {
    wchar_t host[256]; URL_COMPONENTS u = {.dwStructSize = sizeof u, .lpszHostName = host, .dwHostNameLength = 256}; static const wchar_t tail[] = L".githubusercontent.com";
    if (wcschr(url, L'@') || !WinHttpCrackUrl(url, 0, 0, &u)) return 0;
#ifdef SHOP_LOCAL
    if (!wcscmp(host, L"127.0.0.1")) return 1;
#endif
    size_t n = wcslen(host), t = wcslen(tail);
    return u.nScheme == INTERNET_SCHEME_HTTPS && (!_wcsicmp(host, L"github.com") || (n > t && !_wcsicmp(host + n - t, tail)));
}

static int shop_state(const shop_mod *m) {
    wchar_t p[MAX_PATH], sum[65]; const wchar_t *name = wcsrchr(m->file, L'\\') + 1;
    if (shop_path(p, SHOP_DIR L"attente\\%ls\\pret", shop_root, m->key) && shop_there(p)) return SHOP_WAITING;
    shop_path(p, L"%ls\\%ls", shop_root, m->file);
    if (!shop_there(p)) return shop_path(p, L"%ls\\%.*ls.disabled\\%ls", shop_root, (int)(name - m->file), m->file, name) && shop_there(p) ? SHOP_DISABLED : SHOP_ABSENT;
    if (!shop_hash(p, sum)) return SHOP_UNKNOWN;
    return !wcscmp(sum, m->now) ? SHOP_CURRENT : wcsstr(m->old, sum) ? SHOP_OLD : SHOP_UNKNOWN;
}
static int shop_hex(wchar_t *s) { CharLowerW(s); return wcslen(s) == 64 && wcsspn(s, L"0123456789abcdef") == 64; }
static int shop_read(const wchar_t *ini) { // nombre de mods lus ; un mod mal décrit est ignoré
    wchar_t keys[256], *next = NULL; int n = 0; shop_count = 0;
    if (GetPrivateProfileIntW(L"Liste", L"Format", 0, ini) != 1) return 0;
    GetPrivateProfileStringW(L"Liste", L"Mods", L"", keys, 256, ini);
    for (wchar_t *k = wcstok(keys, L", ", &next); k && n < SHOP_MAX; k = wcstok(NULL, L", ", &next)) {
        shop_mod *m = &shop_mods[n]; memset(m, 0, sizeof *m); if (wcslen(k) > 23) continue;
        wcscpy(m->key, k); int ok = 1; // sert de nom de dossier : lettres et chiffres seulement
        for (wchar_t *c = k; *c; c++) ok &= (*c >= L'0' && *c <= L'9') || (*c >= L'A' && *c <= L'Z') || (*c >= L'a' && *c <= L'z');
        if (!ok) continue;
#define SHOP_GET(name, field) GetPrivateProfileStringW(k, name, L"", field, sizeof field / sizeof *field, ini)
        ok = SHOP_GET(L"NomFR", m->name[0]) && SHOP_GET(L"NomEN", m->name[1]) && SHOP_GET(L"Version", m->version) && SHOP_GET(L"Fichier", m->file) && SHOP_GET(L"Adresse", m->url) && SHOP_GET(L"Paquet", m->pack) && SHOP_GET(L"Actuelle", m->now);
        SHOP_GET(L"Anciennes", m->old); CharLowerW(m->old);
#undef SHOP_GET
        int size = (int)GetPrivateProfileIntW(k, L"Taille", 0, ini); m->size = (DWORD)size;
        if (!ok || size <= 0 || size > SHOP_PACK_MAX || !wcschr(m->file, L'\\') || !shop_inside(m->file) || wcsncmp(m->url, SHOP_HOME, wcslen(SHOP_HOME)) || !shop_trusted(m->url) || !shop_hex(m->pack) || !shop_hex(m->now)) continue;
        m->state = shop_state(m); n++;
    }
    shop_count = n;
    return n;
}

// Télécharge url dans file. size : taille exacte attendue ; 0 : la liste, petite et sans taille annoncée.
static int shop_fetch(const wchar_t *url, const wchar_t *file, DWORD size) {
    static BYTE part[65536]; wchar_t host[256], path[1024], last[2048]; int error = SHOP_NET; DWORD n = 0, code = 0, l = sizeof code, total = 0, limit = size ? size : SHOP_LIST_MAX, wrote;
    URL_COMPONENTS u = {.dwStructSize = sizeof u, .lpszHostName = host, .dwHostNameLength = 256, .lpszUrlPath = path, .dwUrlPathLength = 1024};
    HINTERNET s = NULL, c = NULL, r = NULL; HANDLE f = INVALID_HANDLE_VALUE;
    if (!shop_trusted(url) || !WinHttpCrackUrl(url, 0, 0, &u)) return SHOP_NET;
    if ((s = WinHttpOpen(L"AtlasMenu", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, NULL, NULL, 0)) && WinHttpSetTimeouts(s, 5000, 5000, 10000, 15000) && (c = WinHttpConnect(s, host, u.nPort, 0)) &&
        (r = WinHttpOpenRequest(c, L"GET", path, NULL, NULL, NULL, u.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0)) &&
        WinHttpSendRequest(r, NULL, 0, NULL, 0, 0, 0) && WinHttpReceiveResponse(r, NULL) &&
        WinHttpQueryHeaders(r, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, NULL, &code, &l, NULL) && code == 200 &&
        (l = sizeof last, WinHttpQueryOption(r, WINHTTP_OPTION_URL, last, &l)) && shop_trusted(last)) { // GitHub renvoie vers un autre serveur : vérifier où
        f = CreateFileW(file, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL); error = f == INVALID_HANDLE_VALUE ? SHOP_FILES : SHOP_OK;
        while (!error) {
            if (shop_quit || !WinHttpReadData(r, part, sizeof part, &n)) { error = SHOP_NET; break; }
            if (!n) break;
            if (n > limit - total) { error = SHOP_BAD; break; }
            if (!WriteFile(f, part, n, &wrote, NULL) || wrote != n) { error = SHOP_DISK; break; }
            total += n; if (size) shop_percent = (LONG)((uint64_t)total * 100 / size);
        }
        if (!error && size && total != size) error = SHOP_NET; // connexion coupée : Windows ne le dit pas
        if (f != INVALID_HANDLE_VALUE) CloseHandle(f);
        if (error) DeleteFileW(file);
    }
    if (r) WinHttpCloseHandle(r);
    if (c) WinHttpCloseHandle(c);
    if (s) WinHttpCloseHandle(s);
    return error;
}
static int shop_unpack(const wchar_t *folder) { // paquet.zip vers f, avec le tar de Windows ; chemins relatifs, donc sans souci d'accents
    wchar_t tar[MAX_PATH], line[] = L"tar.exe -xf ..\\paquet.zip", in[MAX_PATH]; UINT n = GetSystemDirectoryW(tar, MAX_PATH - 9); DWORD code = 1;
    STARTUPINFOW s = {.cb = sizeof s}; PROCESS_INFORMATION p;
    if (!n || n >= MAX_PATH - 9 || !shop_path(in, L"%ls\\f", folder)) return 0;
    wcscat(tar, L"\\tar.exe");
    if (!CreateProcessW(tar, line, NULL, NULL, FALSE, CREATE_NO_WINDOW | BELOW_NORMAL_PRIORITY_CLASS, NULL, in, &s, &p)) return 0;
    DWORD begun = GetTickCount();
    while (WaitForSingleObject(p.hProcess, 50) == WAIT_TIMEOUT) if (shop_quit || GetTickCount() - begun > 300000) { TerminateProcess(p.hProcess, 1); WaitForSingleObject(p.hProcess, 2000); break; }
    GetExitCodeProcess(p.hProcess, &code); CloseHandle(p.hThread); CloseHandle(p.hProcess);
    return !code;
}
static int shop_line(HANDLE out, const wchar_t *rel) { DWORD n, size = (DWORD)(wcslen(rel) * 2); return WriteFile(out, rel, size, &n, NULL) && n == size && WriteFile(out, L"\n", 2, &n, NULL) && n == 2; }
static int shop_note(const wchar_t *f, const wchar_t *rel, HANDLE out) { // écrit les fichiers de f\rel, un par ligne
    wchar_t p[MAX_PATH], sub[MAX_PATH]; WIN32_FIND_DATAW d; int ok = 1;
    if (!shop_path(p, L"%ls\\%ls\\*", f, rel)) return 0;
    HANDLE h = FindFirstFileW(p, &d); if (h == INVALID_HANDLE_VALUE) return GetLastError() == ERROR_PATH_NOT_FOUND; // dossier facultatif
    do {
        if (!wcscmp(d.cFileName, L".") || !wcscmp(d.cFileName, L"..")) continue;
        ok = !(d.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) && shop_path(sub, L"%ls\\%ls", rel, d.cFileName);
        if (ok && d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ok = shop_note(f, sub, out);
        else if (ok) ok = shop_inside(sub) && shop_line(out, sub);
    } while (ok && FindNextFileW(h, &d));
    FindClose(h);
    return ok;
}

// Mise en place. attente\<mod> : f (les fichiers), pret (leur liste, écrite en dernier), sauve (l'ancienne version est à l'abri dans avant\<mod>).
static int shop_mine(const wchar_t *rel) { // réglages, musiques et sauvegardes du joueur : jamais écrasés
    static const wchar_t *const ends[] = {L".ini", L".mp3", L".data", L".log"}; const wchar_t *e = wcsrchr(rel, L'.');
    for (int i = 0; e && i < 4; i++) if (!_wcsicmp(e, ends[i])) return 1;
    return wcsstr(rel, L"\\Audio\\") || wcsstr(rel, L"\\.data\\");
}
static int shop_module(const wchar_t *rel) { const wchar_t *e = wcsrchr(rel, L'.'); return e && !_wcsicmp(e, L".asi"); }
static wchar_t *shop_lines(const wchar_t *file) { // liste lue, à rendre avec HeapFree
    HANDLE f = CreateFileW(file, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL); DWORD n = 0; wchar_t *t = NULL;
    if (f == INVALID_HANDLE_VALUE) return NULL;
    DWORD size = GetFileSize(f, NULL);
    if (size && size < 0x1000000 && (t = HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, size + 2)) && (!ReadFile(f, t, size, &n, NULL) || n != size)) { HeapFree(GetProcessHeap(), 0, t); t = NULL; }
    CloseHandle(f);
    return t;
}
typedef struct { wchar_t rel[MAX_PATH], from[MAX_PATH], to[MAX_PATH], safe[MAX_PATH]; const wchar_t *next; } shop_file;
static int shop_step(shop_file *x, const wchar_t *key) { // fichier suivant : 1, fini : 0, liste abîmée : -1
    const wchar_t *end = wcschr(x->next, L'\n'); if (!*x->next) return 0;
    if (!end || end - x->next >= MAX_PATH) return -1;
    wmemcpy(x->rel, x->next, (size_t)(end - x->next)); x->rel[end - x->next] = 0; x->next = end + 1;
    return shop_inside(x->rel) && shop_path(x->from, SHOP_DIR L"attente\\%ls\\f\\%ls", shop_root, key, x->rel) && shop_path(x->to, L"%ls\\%ls", shop_root, x->rel) &&
        shop_path(x->safe, SHOP_DIR L"avant\\%ls\\%ls", shop_root, key, x->rel) ? 1 : -1;
}
static void shop_undo(const wchar_t *lines, const wchar_t *key) { // from encore là : ce fichier n'a pas bougé
    shop_file x = {.next = lines};
    while (shop_step(&x, key) > 0) {
        if (shop_there(x.from)) continue;
        if (!shop_there(x.safe)) DeleteFileW(x.to);
        else if (!CopyFileW(x.safe, x.to, FALSE)) shop_failed++;
    }
}
// now : pendant la partie, seulement un mod pas encore là, et sans ses scripts (VISE les rechargerait aussitôt).
static int shop_apply(const wchar_t *key, int now) {
    wchar_t ready[MAX_PATH], saved[MAX_PATH], folder[MAX_PATH]; int ok = 1, k; shop_file x;
    if (!shop_path(ready, SHOP_DIR L"attente\\%ls\\pret", shop_root, key) || !shop_path(saved, SHOP_DIR L"attente\\%ls\\sauve", shop_root, key) || !shop_path(folder, SHOP_DIR L"avant\\%ls", shop_root, key)) return 0;
    wchar_t *lines = shop_lines(ready); if (!lines) return 0;
    for (x.next = lines; now && (k = shop_step(&x, key));) if (k < 0 || (shop_module(x.rel) && shop_there(x.to))) { HeapFree(GetProcessHeap(), 0, lines); return 1; } // module chargé : tout attend le lancement
    if (!shop_there(saved)) { // rien n'a encore bougé
        shop_wipe(folder);
        for (x.next = lines; ok && (k = shop_step(&x, key));) {
            if (k < 0) ok = 0;
            else if (shop_there(x.to) && !shop_mine(x.rel)) { shop_parents(x.safe); ok = CreateHardLinkW(x.safe, x.to, NULL) || CopyFileW(x.to, x.safe, FALSE); }
        }
        HANDLE f = ok ? CreateFileW(saved, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL) : INVALID_HANDLE_VALUE;
        if (f != INVALID_HANDLE_VALUE) CloseHandle(f); else ok = 0;
    }
    for (int module = 0; ok && module < 2; module++) // les modules en dernier
        for (x.next = lines; ok && (k = shop_step(&x, key));) {
            if (k < 0) { ok = 0; break; }
            if (shop_module(x.rel) != module || (now && x.rel[0] == L's') || !shop_there(x.from) || (shop_mine(x.rel) && shop_there(x.to))) continue;
#ifdef SHOP_LOCAL
            if (shop_stop_after && !--shop_stop_after) { HeapFree(GetProcessHeap(), 0, lines); return -1; }
#endif
            shop_parents(x.to); ok = MoveFileExW(x.from, x.to, MOVEFILE_REPLACE_EXISTING | MOVEFILE_COPY_ALLOWED);
        }
    if (!ok) { shop_failed++; shop_undo(lines, key); }
    HeapFree(GetProcessHeap(), 0, lines);
    if (!ok || !now) DeleteFileW(ready); // d'abord : sans lui, le reste n'est qu'à nettoyer
    return ok;
}
static int shop_apply_all(void) { // au lancement, avant que VISE charge les autres mods ; rend le nombre de mods mis en place
    wchar_t p[MAX_PATH]; WIN32_FIND_DATAW d; int did = 0; shop_failed = 0;
    if (!shop_path(p, SHOP_DIR L"attente\\*", shop_root)) return 0;
    HANDLE f = FindFirstFileW(p, &d); if (f == INVALID_HANDLE_VALUE) return 0;
    do {
        if (d.cFileName[0] == L'.' || !(d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) continue;
        int k = shop_apply(d.cFileName, 0); if (k < 0) break;
        did += k; if (shop_path(p, SHOP_DIR L"attente\\%ls", shop_root, d.cFileName)) shop_wipe(p);
    } while (FindNextFileW(f, &d));
    FindClose(f);
    return did;
}

static int shop_get(shop_mod *m) { // télécharge, vérifie, prépare ; 0 ou une erreur
    wchar_t folder[MAX_PATH], zip[MAX_PATH], p[MAX_PATH], q[MAX_PATH], tool[MAX_PATH], sum[65]; ULARGE_INTEGER room; HANDLE f; int error, ok; shop_percent = 0;
    if (!shop_path(folder, SHOP_DIR L"attente\\%ls", shop_root, m->key) || !shop_path(zip, L"%ls\\paquet.zip", folder) || !shop_path(p, L"%ls\\f\\", folder)) return SHOP_FILES;
    shop_wipe(folder); shop_parents(p);
    if (!GetDiskFreeSpaceExW(folder, &room, NULL, NULL)) error = SHOP_FILES;
    else error = room.QuadPart / 3 < m->size ? SHOP_DISK : shop_fetch(m->url, zip, m->size); // le paquet, son contenu et une marge
    if (!error && (!shop_hash(zip, sum) || wcscmp(sum, m->pack))) error = SHOP_BAD;
    if (!error && !shop_unpack(folder)) error = SHOP_FILES;
    if (!error && (!shop_path(p, L"%ls\\f\\%ls", folder, m->file) || !shop_hash(p, sum) || wcscmp(sum, m->now))) error = SHOP_BAD;
    if (!error) {
        shop_path(p, L"%ls\\f", folder); shop_path(q, L"%ls\\liste", folder); DeleteFileW(zip);
        ok = (f = CreateFileW(q, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL)) != INVALID_HANDLE_VALUE;
        if (ok) { ok = shop_note(p, L"plugins", f) && shop_note(p, L"scripts", f) && (!shop_path(tool, L"%ls\\" SHOP_TOOL, p) || !shop_there(tool) || shop_line(f, SHOP_TOOL)) && FlushFileBuffers(f); CloseHandle(f); }
        if (!ok || !shop_path(p, L"%ls\\pret", folder) || !MoveFileExW(q, p, 0) || !shop_apply(m->key, 1)) error = SHOP_FILES;
    }
    if (error) shop_wipe(folder);
    return error;
}
static DWORD WINAPI shop_work(void *self) {
    wchar_t ini[MAX_PATH]; int i = (int)shop_which;
    if (i >= 0) { shop_mods[i].error = shop_get(&shop_mods[i]); shop_mods[i].state = shop_state(&shop_mods[i]); }
    else if (shop_path(ini, SHOP_DIR L"mods.ini", shop_root)) {
        shop_parents(ini); int error = shop_fetch(SHOP_LIST, ini, 0); WritePrivateProfileStringW(NULL, NULL, NULL, ini); // Windows garde l'ancien contenu en mémoire
        shop_list = !error && shop_read(ini) ? SHOP_READY : SHOP_OFFLINE;
    }
    shop_which = -1; shop_job = 0;
    if (self) FreeLibraryAndExitThread(self, 0); // le mod peut s'arrêter sans nous attendre
    return 0;
}
static int shop_begin(int i) { // -1 : la liste ; sinon installe ou met à jour le mod i. Un seul travail à la fois
    HMODULE self = NULL;
    if (shop_job || !shop_root[0] || (i >= 0 && (i >= shop_count || shop_mods[i].state > SHOP_OLD))) return 0;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, (LPCWSTR)(void *)shop_work, &self);
    shop_quit = shop_percent = 0; shop_which = i; shop_job = 1; if (i < 0) { shop_count = 0; shop_list = SHOP_LISTING; } else shop_mods[i].error = 0;
    HANDLE t = CreateThread(NULL, 0, shop_work, self, 0, NULL);
    if (t) { SetThreadPriority(t, THREAD_PRIORITY_BELOW_NORMAL); CloseHandle(t); return 1; }
    shop_job = 0; shop_which = -1; if (i < 0) shop_list = SHOP_OFFLINE;
    if (self) FreeLibrary(self);
    return 0;
}
static void shop_find(HMODULE self) { // le dossier de VODKA, si le mod est bien rangé dans plugins
    DWORD n = GetModuleFileNameW(self, shop_root, MAX_PATH); wchar_t *s = n && n < MAX_PATH ? wcsrchr(shop_root, L'\\') : NULL;
    if (s) { *s = 0; s = wcsrchr(shop_root, L'\\'); }
    if (s && !_wcsicmp(s, L"\\plugins")) *s = 0; else shop_root[0] = 0;
}
