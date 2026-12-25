/* testpad.c - a pad made of software: an xinput1_4.dll for test machines, which
 * have no controller. Put beside the exe, it is what the presenter's pad.c
 * loads. It reads pad.txt beside the exe: "MASK
 * MS [LX LY RT LT]" (XInput's button bits in hex, sticks -100..100, triggers
 * 0..100) holds that for MS and empties the file.
 *   clang-cl -m32 /LD /MT testpad.c /Fexinput1_4.dll
 * Never shipped: Setup doesn't build it. */
#include <windows.h>
#include <stdio.h>
#include <string.h>
typedef struct { DWORD packet; WORD buttons; BYTE lt, rt; SHORT lx, ly, rx, ry; } STATE;
__declspec(dllexport) DWORD __stdcall XInputGetState(DWORD user, STATE* s) {
    static STATE now;
    static DWORD until, looked;
    static char box[MAX_PATH];
    if (user) return ERROR_DEVICE_NOT_CONNECTED;
    if (!box[0]) GetModuleFileNameA(NULL, box, MAX_PATH - 8), strcpy(strrchr(box, '\\') + 1, "pad.txt");
    if (GetTickCount() - looked > 15) {
        FILE* f = fopen(box, "r");
        unsigned mask, ms;
        int lx = 0, ly = 0, rt = 0, lt = 0;
        looked = GetTickCount();
        if (f) {
            int n = fscanf(f, "%x %u %d %d %d %d", &mask, &ms, &lx, &ly, &rt, &lt);
            fclose(f);
            if (n >= 2) {
                if ((f = fopen(box, "w"))) fclose(f);
                now.buttons = (WORD)mask, now.lx = (SHORT)(lx * 327), now.ly = (SHORT)(ly * 327);
                now.rt = (BYTE)(rt * 255 / 100), now.lt = (BYTE)(lt * 255 / 100), now.packet++;
                until = looked + ms;
            }
        }
        if (until && (int)(looked - until) >= 0) until = 0, now.buttons = 0, now.lx = now.ly = 0, now.rt = now.lt = 0, now.packet++;
    }
    *s = now;
    return ERROR_SUCCESS;
}
