/*
 * script.c - --script FILE: a player made of text, for tests. One command a
 * line, run in order on a thread of its own; '#' starts a comment. When the
 * end is reached the file is read on, so lines can be added while it runs.
 *
 *   wait S               seconds, by the wall
 *   key NAME[+NAME] MS   held that long (names below, or a DIK number)
 *   down NAME / up NAME  held until let go
 *   mash NAME N MS       N presses, one every MS
 *   shot NAME            the next frame, to out\NAME.bmp beside --script's file
 *   dump NAME            the game's memory, to NAME.bin (to look for a variable)
 *   until VA OP N S      wait for the 16-bit word at VA: == != < > N, S seconds at most
 *   opened NAME S        wait until the game opens a file whose path holds NAME (since the last such wait)
 *   poke VA N            write the 16-bit word at VA (tests only, and it is logged)
 *   vk N                 a key the game takes from its window (0x7B is F12)
 *   peek VA              16 words from VA
 *   real                 the keyboard is the machine's from here, not this script's
 *   live                 from here a wait that times out goes on (without: it ends the run)
 *   say TEXT
 *   quit
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmsystem.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "native32.h"
#include "gpu3d/gpu3d.h"
#include "gpu3d/d3d6.h"

void wd_print(const char* fmt, ...);
static char g_path[MAX_PATH], g_dir[MAX_PATH];
static DWORD g_t0;

/* ---- keys: by name ------------------------------------------ */
static const struct { const char* name; int dik; } g_names[] = {
    { "up", 0xC8 }, { "down", 0xD0 }, { "left", 0xCB }, { "right", 0xCD },
    { "ok", 0x1C }, { "esc", 0x01 }, { "z", 0x2C }, { "x", 0x2D }, { "c", 0x2E }, { "v", 0x2F },
    { "a", 0x1E }, { "s", 0x1F }, { "d", 0x20 }, { "b", 0x30 }, { "space", 0x39 }, { "ctrl", 0x1D },
    { "shift", 0x2A }, { "alt", 0x38 }, { "enter", 0x1C }, { "tab", 0x0F }, { "bksp", 0x0E },
    { "q", 0x10 }, { "w", 0x11 }, { "e", 0x12 }, { "r", 0x13 }, { "t", 0x14 }, { "y", 0x15 }, { "u", 0x16 }, { "i", 0x17 },
    { "o", 0x18 }, { "p", 0x19 }, { "f", 0x21 }, { "g", 0x22 }, { "h", 0x23 }, { "j", 0x24 }, { "k", 0x25 }, { "l", 0x26 },
    { "n", 0x31 }, { "m", 0x32 }, { "f1", 0x3B }, { "f2", 0x3C }, { "f3", 0x3D }, { "f4", 0x3E },
};
static int dik_of(const char* s) {
    for (int i = 0; i < (int)(sizeof g_names / sizeof g_names[0]); i++) if (!_stricmp(s, g_names[i].name)) return g_names[i].dik;
    return (int)strtoul(s, NULL, 0);
}
static void press(const char* names, int down) {     /* "up+z" */
    char b[64];
    lstrcpynA(b, names, sizeof b);
    for (char* p = strtok(b, "+"); p; p = strtok(NULL, "+")) if (dik_of(p)) native32_input_key(dik_of(p), down);
}

static void region(FILE* o, uint32_t at, uint32_t n) {
    fwrite(&at, 4, 1, o), fwrite(&n, 4, 1, o), fwrite((void*)(uintptr_t)at, 1, n, o);
}
/* The data sections, then every private region a pointer in them leads to: { address, size, bytes }. */
static void dump(const char* name) {
    char f[MAX_PATH];
    uint32_t seen[256];
    int n = 0;
    _snprintf(f, sizeof f - 1, "%s%s.bin", g_dir, name);
    FILE* o = fopen(f, "wb");
    if (!o) return;
    region(o, 0x4B2000, 0x53D200 - 0x4B2000);
    for (uint32_t va = 0x4B2000; va < 0x53D200 && n < 256; va += 4) {
        MEMORY_BASIC_INFORMATION m;
        uint32_t p = MEM32(va);
        int k = 0;
        if (p < 0x800000 || p >= 0x60000000 || !VirtualQuery((void*)(uintptr_t)p, &m, sizeof m)) continue;
        if (m.State != MEM_COMMIT || m.Type != MEM_PRIVATE || m.Protect != PAGE_READWRITE || m.RegionSize > 64u << 20) continue;
        while (k < n && seen[k] != (uint32_t)(uintptr_t)m.AllocationBase) k++;   /* not BaseAddress: that is p's page */
        if (k < n) continue;
        seen[n++] = (uint32_t)(uintptr_t)m.AllocationBase;
        if (!VirtualQuery(m.AllocationBase, &m, sizeof m) || m.State != MEM_COMMIT || m.Protect != PAGE_READWRITE) continue;
        region(o, seen[n - 1], (uint32_t)m.RegionSize);
    }
    fclose(o);
}

/* The files opened, from CreateFileA's shim: each kept until a wait has passed it. */
static char g_opened[4096][32];
static volatile LONG g_nopen;
static LONG g_seen;
void script_opened(const char* path) {
    LONG i = g_nopen;
    size_t n = strlen(path);
    lstrcpynA(g_opened[i % 4096], n > 31 ? path + n - 31 : path, 32);
    InterlockedIncrement(&g_nopen);
}
static int opened(const char* name, DWORD ms) {
    char want[32];
    DWORD end = GetTickCount() + ms;
    lstrcpynA(want, name, sizeof want);
    _strlwr(want);
    do {
        while (g_seen < g_nopen) {
            char have[32];
            strcpy(have, g_opened[g_seen++ % 4096]);
            if (strstr(_strlwr(have), want)) return 1;
        }
        Sleep(10);
    } while (GetTickCount() < end);
    return 0;
}

static int g_live;
/* A wait that ran out: the rest would only play blind. */
static int late(const char* what) {
    char f[MAX_PATH];
    wd_print("[script] TIMED OUT waiting for %s\n", what);
    _snprintf(f, sizeof f - 1, "%slate.bmp", g_dir);
    gpu3d_shot(f);
    Sleep(500);
    return g_live;
}

static int run_line(char* l) {
    char cmd[16] = "", a[128] = "", b[64] = "", c[64] = "", d[64] = "";
    if (sscanf(l, "%15s %127s %63s %63s %63s", cmd, a, b, c, d) < 1 || cmd[0] == '#') return 1;
    wd_print("[script %6.1f] %s\n", (GetTickCount() - g_t0) / 1000.0, l);
    if (!strcmp(cmd, "wait")) Sleep((DWORD)(atof(a) * 1000));
    else if (!strcmp(cmd, "key")) { press(a, 1); Sleep(atoi(b) ? atoi(b) : 120); press(a, 0); Sleep(60); }
    else if (!strcmp(cmd, "down")) press(a, 1);
    else if (!strcmp(cmd, "up")) press(a, 0);
    else if (!strcmp(cmd, "mash")) for (int i = atoi(b); i > 0; i--) { press(a, 1); Sleep(100); press(a, 0); Sleep(max(atoi(c) - 100, 50)); }
    else if (!strcmp(cmd, "shot")) {
        char f[MAX_PATH];
        _snprintf(f, sizeof f - 1, "%s%s.bmp", g_dir, a);
        gpu3d_shot(f);
        for (int i = 0; i < 100 && gpu3d_shot_pending(); i++) Sleep(50);   /* taken at a present */
    }
    else if (!strcmp(cmd, "live")) g_live = 1;
    else if (!strcmp(cmd, "real")) native32_input_synthetic(0);
    else if (!strcmp(cmd, "dump")) dump(a);
    else if (!strcmp(cmd, "vk")) {          
        PostMessageA(d3d6_window(), WM_KEYDOWN, strtoul(a, NULL, 0), 1);
        Sleep(120);
        PostMessageA(d3d6_window(), WM_KEYUP, strtoul(a, NULL, 0), 0xC0000001);
    }
    else if (!strcmp(cmd, "peek")) {        /* 16 words */
        wd_print("[script] %s:", a);
        for (int i = 0; i < 16; i++) wd_print(" %04X", MEM16(strtoul(a, NULL, 16) + 2 * i));
        wd_print("\n");
    }
    else if (!strcmp(cmd, "poke")) MEM16(strtoul(a, NULL, 16)) = (uint16_t)strtoul(b, NULL, 0);
    else if (!strcmp(cmd, "until")) {
        uint32_t va = strtoul(a, NULL, 16);
        int n = (int)strtol(c, NULL, 0), ok = 0;
        DWORD end = GetTickCount() + (DWORD)(atof(d) * 1000);
        while (!ok && GetTickCount() < end) {
            int v = (int16_t)MEM16(va);
            ok = !strcmp(b, "==") ? v == n : !strcmp(b, "!=") ? v != n : !strcmp(b, "<") ? v < n : v > n;
            if (!ok) Sleep(1);
        }
        if (!ok) return late(a);
    }
    else if (!strcmp(cmd, "opened")) { if (!opened(a, (DWORD)(atof(b) * 1000))) return late(a); }
    else if (!strcmp(cmd, "quit")) return 0;
    else if (strcmp(cmd, "say")) wd_print("[script] ? %s\n", cmd);
    return 1;
}

static DWORD WINAPI script_thread(LPVOID unused) {
    char l[256];
    long at = 0;
    (void)unused;
    g_t0 = GetTickCount();
    for (;;) {
        FILE* f = fopen(g_path, "rb");
        if (f) {
            fseek(f, at, SEEK_SET);
            while (fgets(l, sizeof l, f) && strchr(l, '\n')) {   /* a line still being written waits */
                at = ftell(f);
                l[strcspn(l, "\r\n")] = 0;
                if (!run_line(l)) {
                    wd_print("[script] quit\n");
                    fclose(f);
                    TerminateProcess(GetCurrentProcess(), 0);
                }
            }
            fclose(f);
        }
        Sleep(100);
    }
}

void script_start(const char* path) {
    GetFullPathNameA(path, MAX_PATH, g_path, NULL);
    strcpy(g_dir, g_path);
    strrchr(g_dir, '\\')[1] = 0;
    native32_input_synthetic(1);
    CloseHandle(CreateThread(NULL, 0, script_thread, NULL, 0, NULL));
}
