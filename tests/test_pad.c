// Lecture des rapports de manette, sur des rapports fabriqués d'après la disposition documentée. Aucune manette ouverte.
#include "../src/pad.h"
#include <stdio.h>
#include <stdlib.h>
#define CHECK(c) do { if (!(c)) { printf("ECHEC ligne %d: %s\n", __LINE__, #c); exit(1); } } while (0)
static unsigned read_as(int model, int bluetooth, int id, int flag, int at, int first, int second) {
    uint8_t r[78]; unsigned out = 0xBAD; memset(r, 0x80, sizeof r); r[0] = (uint8_t)id; r[1] = (uint8_t)flag; r[at] = (uint8_t)first; r[at + 1] = (uint8_t)second;
    return pad_decode(model, bluetooth, r, bluetooth ? 78 : 64, &out) ? out : 0xBAD;
}
int main(void) {
    int bt; static const struct { int model, bluetooth, id, flag, at; } ways[] = {{5, 0, 1, 0x80, 8}, {5, 1, 0x31, 0, 9}, {5, 1, 1, 0x80, 5}, {4, 0, 1, 0x80, 5}, {4, 1, 0x11, 0xC0, 7}, {4, 1, 1, 0x80, 5}};
    static const unsigned hats[] = {PAD_UP, PAD_UP, PAD_RIGHT, PAD_DOWN, PAD_DOWN, PAD_DOWN, PAD_LEFT, PAD_UP, 0};
    CHECK(pad_model(L"\\\\?\\HID#VID_054C&PID_0CE6&MI_03#8&1#{x}", &bt) == 5 && !bt);
    CHECK(pad_model(L"\\\\?\\HID#{00001124}_VID&0002054c_PID&0df2#9", &bt) == 5 && bt);
    CHECK(pad_model(L"\\\\?\\HID#VID_054C&PID_09CC", &bt) == 4 && pad_model(L"\\\\?\\HID#VID_054C&PID_05C4", &bt) == 4);
    CHECK(!pad_model(L"\\\\?\\HID#VID_046D&PID_0CE6", &bt) && !pad_model(L"\\\\?\\HID#VID_054C&PID_0BA0", &bt) && !pad_model(L"\\\\?\\HID#VID_054C", &bt));
    for (int w = 0; w < 6; w++) {
#define READ(a, b) read_as(ways[w].model, ways[w].bluetooth, ways[w].id, ways[w].flag, ways[w].at, a, b)
        for (int k = 0; k < 9; k++) CHECK(READ(k, 0) == hats[k]);
        CHECK(READ(0x28, 0) == PAD_OK && READ(0x48, 0) == PAD_BACK && READ(0x98, 0x7F) == 0); // Carré, Triangle et le reste : rien
        CHECK(READ(0x04, 0x80) == (PAD_R3 | PAD_DOWN));
    }
    CHECK(read_as(4, 1, 0x11, 0x40, 7, 0x28, 0) == 0xBAD && read_as(5, 0, 0x31, 0, 9, 0x28, 0) == 0xBAD && read_as(5, 1, 0x05, 0, 8, 0x28, 0) == 0xBAD); // sans boutons
    uint8_t cut[9] = {1}; unsigned o; CHECK(!pad_decode(5, 0, cut, 9, &o) && !pad_decode(5, 0, cut, 0, &o));
    CHECK(pad_xbox(2 | 0x80) == (PAD_R3 | PAD_DOWN) && pad_xbox(0x1000) == PAD_OK && pad_xbox(0x2000) == PAD_BACK && pad_xbox(1 | 8) == PAD_UP && pad_xbox(4) == PAD_LEFT && pad_xbox(8) == PAD_RIGHT && !pad_xbox(0xC370));
    puts("manette : OK");
    return 0;
}
