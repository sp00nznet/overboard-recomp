/*
 * profile.c - where a picture's time goes: --profile, and a script's
 * "profile NAME" lines, each of which reports on the time since the last.
 *
 * d3d6 counts its own time (draws and presents: gpu3d, Direct3D 11 and, with no
 * graphics card, WARP). The rest is sampled: every 2 ms, the function or the DLL
 * the game's thread is in. NAME.prof beside the script has the samples by
 * address, for names out of overboard.pdb.
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmsystem.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "native32.h"
#include "gpu3d/d3d6.h"

void wd_print(const char* fmt, ...);
typedef struct { uint32_t at, va; LONG n; } fn_t;
static fn_t* g_fn;
static HANDLE g_main;
static uint32_t g_lo, g_hi, *g_raw;            /* the program, and a count for every 16 bytes of it */
static struct { HMODULE m; LONG n; } g_mod[64];
static LONG g_all;

static int by_at(const void* a, const void* b) { uint32_t x = ((const fn_t*)a)->at, y = ((const fn_t*)b)->at; return x < y ? -1 : x > y; }
static int by_n(const void* a, const void* b) { return ((const fn_t*)b)->n - ((const fn_t*)a)->n; }

static DWORD WINAPI sampler(LPVOID unused) {
    (void)unused;
    for (;; Sleep(2)) {
        CONTEXT c = { 0 };
        c.ContextFlags = CONTEXT_CONTROL;
        if (SuspendThread(g_main) == (DWORD)-1) continue;
        BOOL ok = GetThreadContext(g_main, &c);
        ResumeThread(g_main);
        if (!ok) continue;
        g_all++;
        if (c.Eip >= g_lo && c.Eip < g_hi) { g_raw[(c.Eip - g_lo) >> 4]++; continue; }
        HMODULE m = NULL;
        GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           (LPCSTR)(uintptr_t)c.Eip, &m);
        for (int i = 0; i < 64; i++) if (g_mod[i].m == m || !g_mod[i].n) { g_mod[i].m = m; g_mod[i].n++; break; }
    }
}

void profile_start(HANDLE main_thread) {
    HMODULE h = GetModuleHandleA(NULL);
    g_main = main_thread;
    g_lo = (uint32_t)(uintptr_t)h;
    g_hi = g_lo + ((IMAGE_NT_HEADERS32*)((char*)h + ((IMAGE_DOS_HEADER*)h)->e_lfanew))->OptionalHeader.SizeOfImage;
    g_raw = calloc((g_hi - g_lo) / 16 + 1, sizeof *g_raw);
    g_fn = calloc(recomp_dispatch_count + 1, sizeof *g_fn);
    timeBeginPeriod(1);
    SetThreadPriority(CreateThread(NULL, 0, sampler, NULL, 0, NULL), THREAD_PRIORITY_TIME_CRITICAL);
}

void profile_report(const char* dir, const char* name) {
    static LARGE_INTEGER t0;
    static d3d6_counts c0;
    static ULONGLONG cpu0;
    LARGE_INTEGER t, f;
    FILETIME a, b, k, u;
    d3d6_counts c = g_d3d6_counts;
    uint32_t hosts = 0, n = recomp_dispatch_count, slots = (g_hi - g_lo) / 16;
    char path[MAX_PATH];
    if (!g_raw) return;
    QueryPerformanceCounter(&t), QueryPerformanceFrequency(&f);
    GetProcessTimes(GetCurrentProcess(), &a, &b, &k, &u);
    ULONGLONG cpu = *(ULONGLONG*)&k + *(ULONGLONG*)&u;
    long fr = max(c.frames - c0.frames, 1);
    double ms = (double)(t.QuadPart - t0.QuadPart) * 1000 / f.QuadPart / fr;
    if (t0.QuadPart) {
        wd_print("[profile] %s: %.1f pictures/s, %.2f ms each: gpu3d and Direct3D %.2f, DirectDraw's blits %.2f, the rest %.2f;"
                 " %ld draws, %ld triangles, %ld textures; all threads %.2f ms\n", name, 1000 / ms, ms, (c.us - c0.us) / 1000.0 / fr,
                 (c.blit_us - c0.blit_us) / 1000.0 / fr, ms - (c.us - c0.us + c.blit_us - c0.blit_us) / 1000.0 / fr,
                 (c.draws - c0.draws) / fr, (c.tris - c0.tris) / fr, (c.uploads - c0.uploads) / fr, (cpu - cpu0) / 10000.0 / fr);
        for (uint32_t i = 0; i < n; i++)
            g_fn[i].at = (uint32_t)(uintptr_t)recomp_dispatch_table[i].func, g_fn[i].va = recomp_dispatch_table[i].address, g_fn[i].n = 0;
        qsort(g_fn, n, sizeof *g_fn, by_at);
        _snprintf(path, sizeof path - 1, "%s%s.prof", dir, name);
        FILE* o = fopen(path, "w");
        for (uint32_t i = 0; i < slots; i++) {
            uint32_t at = g_lo + i * 16, lo = 0, hi = n;
            if (!g_raw[i]) continue;
            if (o) fprintf(o, "%x %u\n", i * 16, g_raw[i]);
            while (hi - lo > 1) { uint32_t m = (lo + hi) / 2; if (g_fn[m].at <= at + 15) lo = m; else hi = m; }
            /* ponytail: the host's own code past the last lifted function counts as host only by distance; the .pdb is exact */
            if (at + 15 < g_fn[0].at || at > g_fn[lo].at + 0x8000) hosts += g_raw[i]; else g_fn[lo].n += g_raw[i];
        }
        if (o) fclose(o);
        qsort(g_fn, n, sizeof *g_fn, by_n);
        wd_print("[profile]   its thread: host %.1f%%;", 100.0 * hosts / max(g_all, 1));
        for (int i = 0; i < 64 && g_mod[i].n; i++) if (g_mod[i].n * 100 > g_all) {
            char s[MAX_PATH] = "?";
            GetModuleFileNameA(g_mod[i].m, s, MAX_PATH);
            wd_print(" %s %.1f", strrchr(s, '\\') ? strrchr(s, '\\') + 1 : s, 100.0 * g_mod[i].n / g_all);
        }
        wd_print("\n[profile]   lifted:");
        for (uint32_t i = 0; i < 16 && g_fn[i].n; i++) wd_print(" %06X %.1f", g_fn[i].va, 100.0 * g_fn[i].n / g_all);
        wd_print("\n");
    }
    memset(g_raw, 0, slots * sizeof *g_raw), memset(g_mod, 0, sizeof g_mod);
    g_all = 0, t0 = t, c0 = c, cpu0 = cpu;
}
