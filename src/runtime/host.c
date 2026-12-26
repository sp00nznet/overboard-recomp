/*
 * Overboard! (Psygnosis, PC, 1997) - static recompilation host.
 *
 * A 32-bit host on pcrecomp's runtime/native32 (the native bridge, callbacks
 * and the machine lock; see its header). The lifted OB.EXE calls the real
 * DirectDraw, DirectInput and DirectSound through the bridge, its Direct3D
 * (DirectX 3's execute buffers) goes to pcrecomp's gpu3d/d3d6 on Direct3D 11,
 * and its CD music to native32's cdaudio, from the disc's audio tracks
 * (music.cue). What is here is only what is specific to this game: the guest
 * image, the registry values its installer wrote, scripted input, frame grabs
 * and the fault report.
 *
 * game\ is the disc's files. Saves and settings go to saves\ beside the program.
 *
 * Linked at /BASE:0x60000000 (CMakeLists.txt) so 0x00400000-0x00582000 is
 * free when main() maps the image.
 */
#define WIN32_LEAN_AND_MEAN
#define COBJMACROS
#include <windows.h>
#include <objbase.h>
#include <mmsystem.h>
#include <stdio.h>
#include <tlhelp32.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <io.h>

#include "native32.h"
#include "recomp_trace.h"
#include "gpu3d/gpu3d.h"
#include "gpu3d/d3d6.h"
#include "present/present.h"
#include "view.h"

#define OB_BASE 0x00400000u

static native32_module_t g_mods[] = { { "OB.EXE", OB_BASE } };
#define NMODS 1

static DWORD g_watchdog_s;
static uint32_t g_peek[16];        /* --peek VA: guest words the watchdog prints */
static int g_peek_n;
static HANDLE g_wd_err;            /* stderr's handle, for the watchdog */

/* Log lines go straight to the handle, not through the CRT's
 * stderr: the stuck thread may hold its lock. */
void wd_print(const char* fmt, ...) {
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    int n = _vsnprintf(buf, sizeof buf - 1, fmt, ap);
    va_end(ap);
    DWORD w;
    if (n < 0) n = sizeof buf - 1;
    WriteFile(g_wd_err, buf, (DWORD)n, &w, NULL);
}

static int   g_files;                       /* --files: every open is logged */
static int   g_headless;                    /* the --headless child: on a desktop of its own */
static char  g_game[MAX_PATH];              /* the disc's files, with a trailing '\' */
static char  g_guest_exe[MAX_PATH], g_guest_cmdline[MAX_PATH + 3];

#define ARG(n) MEM32(g_esp + 4 + 4 * (n))
#define RET(v, nargs) do { g_eax = (uint32_t)(v); g_esp += 4 + 4 * (nargs); } while (0)

/* ------------------------------------------------------------- the guest */

static void shim_GetCommandLineA(void) { RET((uintptr_t)g_guest_cmdline, 0); }

static void shim_ExitProcess(void) {
    fprintf(stderr, "[exit] ExitProcess(%u)\n", ARG(0));
    fflush(stderr);
    ExitProcess(ARG(0));
}

/* Modal boxes are logged (nobody answers one on a hidden desktop) and take
 * their safe button: Cancel where there is one. */
static void shim_MessageBoxA(void) {
    const char *t = (const char*)(uintptr_t)ARG(1), *c = (const char*)(uintptr_t)ARG(2);
    uint32_t type = ARG(3);
    fprintf(stderr, "[box] %s: %s (type 0x%X) from sub_%08X\n", c ? c : "", t ? t : "", type, g_cur_func);
    if (!g_headless) { RET(MessageBoxA((HWND)(uintptr_t)ARG(0), t, c, type), 4); return; }
    RET((type & 15) == MB_OK ? IDOK : (type & 15) == MB_YESNO ? IDNO : IDCANCEL, 4);
}

void script_opened(const char* path);   /* script.c */
/* Failed opens are logged: missing game data shows up as a null deref much later. */
static void shim_CreateFileA(void) {
    const char* n = (const char*)(uintptr_t)ARG(0);
    HANDLE h = CreateFileA(n, ARG(1), ARG(2), (void*)(uintptr_t)ARG(3), ARG(4), ARG(5), (HANDLE)(uintptr_t)ARG(6));
    if (h != INVALID_HANDLE_VALUE) script_opened(n);
    if (g_files) wd_print("[open] %s -> %s\n", n, h == INVALID_HANDLE_VALUE ? "no" : "ok");
    else if (h == INVALID_HANDLE_VALUE) wd_print("[open-miss] CreateFileA %s (%lu)\n", n, GetLastError());
    RET((uintptr_t)h, 7);
}

/* DirectDrawCreate through native32's own (which fixes up the objects), then
 * pcrecomp's d3d6: the engine's IDirect3D is drawn by
 * gpu3d on Direct3D 11, its full screen kept in the window. */
static void shim_DirectDrawCreate(void) {
    uint32_t out = ARG(1);
    native32_shim("DirectDrawCreate")();
    if (!g_eax && out && MEM32(out)) d3d6_attach((void*)(uintptr_t)MEM32(out));
}

/* ---- the window: pcrecomp's presenter ------------------------------------
 * d3d6 keeps the game's full screen in its own window (d3d6_window, from its
 * SetCooperativeLevel). At the game's next PeekMessage, on its thread, the
 * window goes to present_attach: resizable, F10's menu, F11 and Alt+Enter,
 * its place and size in overboard.ini. gpu3d draws into it at its size, and
 * ours, under the presenter's procedure, tells d3d6 when the size changed.
 * --ddraw leaves the window as the game made it (MechWarrior 3's host). */
static int g_size_w, g_size_h;      /* --size */
static void menu(void* m);
static void command(int id);
present_hooks present_title = { .name = "Overboard!", .section = "overboard", .menu = menu, .command = command };
/* The default keys of player 1 (ob.cfg); the menus take the arrows, Enter, Esc and Backspace. */
static const char k_controller[] =
    "; Overboard!'s pad: an Xbox controller pressing player 1's keys. The names on\r\n"
    "; the right are keys; NONE turns an input off.\r\n"
    "stick_up = UPARROW\r\n"
    "stick_down = DOWNARROW\r\n"
    "stick_left = LEFTARROW\r\n"
    "stick_right = RIGHTARROW\r\n"
    "dpad_up = UPARROW\r\n"
    "dpad_down = DOWNARROW\r\n"
    "dpad_left = LEFTARROW\r\n"
    "dpad_right = RIGHTARROW\r\n"
    "a = UPARROW      ; accelerate\r\n"
    "b = RCTRL        ; boost\r\n"
    "x = J            ; weapon select\r\n"
    "y = TAB          ; change view\r\n"
    "lb = K           ; next weapon\r\n"
    "rb = L           ; previous weapon\r\n"
    "lt = ,           ; fire left\r\n"
    "rt = .           ; fire right\r\n"
    "start = ENTER    ; choose in a menu; pause\r\n"
    "back = BACKSPACE ; back in a menu\r\n"
    "right_stick = SPACE ; map\r\n";
static WNDPROC g_game_proc;
static int g_classic, g_ddraw, g_profile;   /* --classic, --ddraw, --profile */
static LRESULT CALLBACK host_wndproc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    if ((m == WM_SIZE && wp != SIZE_MINIMIZED) ||
        (m == WM_WINDOWPOSCHANGED && !(((WINDOWPOS*)lp)->flags & SWP_NOSIZE) && !IsIconic(h)))
        d3d6_resized();
    if (m == WM_ERASEBKGND) return 1;   /* the swap chain covers it */
    return CallWindowProcA(g_game_proc, h, m, wp, lp);
}
static void attach_window(void) {
    static int done;
    HWND w = (HWND)d3d6_window();
    if (done || !w || g_ddraw) return;
    done = 1;
    RECT wa, r;   /* the first size: 16:9 at 80% of the work area's width (then the ini's) */
    SystemParametersInfoA(SPI_GETWORKAREA, 0, &wa, 0);
    int cw = min((wa.right - wa.left) * 80 / 100, (wa.bottom - wa.top) * 85 / 100 * 16 / 9);
    if (g_classic && !g_size_w) g_size_w = 640, g_size_h = 480;   /* the picture's; the game asks for a frame that size */
    SetRect(&r, 0, 0, cw, cw * 9 / 16);
    SetWindowPos(w, HWND_NOTOPMOST, 0, 0, r.right - r.left, r.bottom - r.top, SWP_NOMOVE);
    g_game_proc = (WNDPROC)SetWindowLongPtrA(w, GWLP_WNDPROC, (LONG_PTR)host_wndproc);
    present_attach(w);
    if (g_size_w) present_resize(g_size_w, g_size_h);
    d3d6_resized();                     /* gpu3d opened at the window's first size */
    if (!g_classic) {
        present_pad_sendinput = 1;      /* the game reads the keyboard through DirectInput */
        present_pad_keys(k_controller);
    }
    g_gpu3d.vsync = g_present.vsync;
    GetClientRect(w, &r);
    fprintf(stderr, "[host] the window: %dx%d (F10 settings, F11 fullscreen)\n", (int)r.right, (int)r.bottom);
}
/* F10's items: the picture's settings (view.c), kept in overboard.ini. --classic has none. */
static struct { const char *key, *label; int* on; } g_views[] = {
    { "wide", "Wider view", &view_wide }, { "smooth", "Smooth motion", &view_smooth },
};
static void menu(void* m) {
    for (int i = 0; i < 2 && !g_classic; i++) AppendMenuA((HMENU)m, *g_views[i].on ? MF_CHECKED : 0, i + 1, g_views[i].label);
}
static void command(int id) {
    if (id < 1 || id > 2 || g_classic) return;
    *g_views[id - 1].on = !*g_views[id - 1].on;
    present_ini_set_int(present_title.section, g_views[id - 1].key, *g_views[id - 1].on);
}
extern DWORD script_step;            /* --step MS: the game's clocks move that much a picture */
DWORD script_clock(DWORD real);
static void shim_GetTickCount(void) { RET(script_clock(GetTickCount()), 0); }
static void shim_timeGetTime(void) { RET(script_clock(timeGetTime()), 0); }
/* At start the game draws two quads and reads (50,100) back (0x46B664) to learn
 * whether the card fills bottom edges too, and if so pulls every tile's bottom up
 * a line (0x42E042). Drawn at the window's size, that edge falls inside the pixel
 * read, and the game would open a gap between the rows of sea. The answer of a
 * card that follows the fill rule is 0. */
#define OB_BOTTOM_EDGES MEM32(0x4B84D4)
static void shim_PeekMessageA(void) {
    attach_window();
    OB_BOTTOM_EDGES = 0;
    view_tick();
    script_clock(0);                /* some menus read no clock */
    BOOL got = PeekMessageA((LPMSG)(uintptr_t)ARG(0), (HWND)(uintptr_t)ARG(1), ARG(2), ARG(3), ARG(4));
    RET(got, 5);
}

void shim_DirectSoundCreate(void);   /* sound.c: --wav */
void sound_tap(const char* path);
void script_start(const char* path);
void profile_start(HANDLE main_thread);

/* What the disc's installer wrote: HKLM\SOFTWARE\Psygnosis\Studios\Overboard!.
 * native32's private registry (reg32) serves it from overboard.reg beside the
 * program, written again on every run; nothing of the user's is touched. */
#define OB_KEY "HKEY_LOCAL_MACHINE\\SOFTWARE\\Psygnosis\\Studios\\Overboard!"
static void value(FILE* f, const char* name, const char* dir, const char* leaf) {
    fprintf(f, "\"%s\"=\"", name);
    for (const char* s = dir; *s; s++) { if (*s == '\\') fputc('\\', f); fputc(*s, f); }
    fprintf(f, "%s\"\n", leaf);
}
static int registry(const char* file, const char* saves) {
    FILE* f = fopen(file, "w");
    if (!f) return 0;
    fprintf(f, "REGEDIT4\n\n[" OB_KEY "]\n");
    value(f, "Path", saves, "");      /* ob.cfg and the saved games: all it is used for */
    value(f, "Exe Path", g_game, "");
    value(f, "Resource Path", g_game, "");
    value(f, "FMV Path", g_game, "");
    value(f, "Configuration File", saves, "ob.cfg");
    value(f, "Saved Game File", saves, "ob.sav");
    fclose(f);
    return native32_registry(file);
}

/* S3DETDLL.DLL looks for an S3 card on the PCI bus. The 3D here is d3d6's, so
 * it is never loaded: the game, which will not start without it, is given the
 * host's own module, which has no S3ChipDetect: not an S3. */
static void shim_LoadLibraryA(void) {
    const char *n = (const char*)(uintptr_t)ARG(0), *b = strrchr(n, '\\');
    RET(_stricmp(b ? b + 1 : n, "s3detdll.dll") ? (uintptr_t)LoadLibraryA(n) : (uintptr_t)GetModuleHandleA(NULL), 1);
}

static native32_shim_t g_shims[] = {
    { "PeekMessageA", shim_PeekMessageA },
    { "GetTickCount", shim_GetTickCount },
    { "timeGetTime", shim_timeGetTime },
    { "LoadLibraryA", shim_LoadLibraryA },
    { "DirectSoundCreate", shim_DirectSoundCreate },
    { "DirectDrawCreate", shim_DirectDrawCreate },
    { "MessageBoxA", shim_MessageBoxA },
    { "CreateFileA", shim_CreateFileA },
    { "GetCommandLineA", shim_GetCommandLineA },
    { "ExitProcess", shim_ExitProcess },
};

/* ------------------------------------------------------------ reports */

recomp_func_t recomp_lookup_manual(uint32_t va) { (void)va; return NULL; }

/* Added after native32's own handler, so callbacks are resolved first and
 * only real faults get here. */
static LONG CALLBACK crash(EXCEPTION_POINTERS* ep) {
    EXCEPTION_RECORD* r = ep->ExceptionRecord;
    if ((r->ExceptionCode & 0xF0000000u) != 0xC0000000u) {
        fprintf(stderr, "[exception] 0x%08lX at 0x%p, in sub_%08X, last native call %s\n",
                r->ExceptionCode, r->ExceptionAddress, g_cur_func, g_cur_import);
        return EXCEPTION_CONTINUE_SEARCH;
    }
    HMODULE in = NULL;
    char mod[MAX_PATH] = "?";
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           (LPCSTR)r->ExceptionAddress, &in))
        GetModuleFileNameA(in, mod, sizeof mod);
    fprintf(stderr, "\n=== fault 0x%08lX at 0x%p (%s+0x%X) ===\n", r->ExceptionCode, r->ExceptionAddress,
            mod, (unsigned)((uintptr_t)r->ExceptionAddress - (uintptr_t)in));
    if (r->ExceptionCode == EXCEPTION_ACCESS_VIOLATION && r->NumberParameters >= 2) {
        ULONG_PTR op = r->ExceptionInformation[0];
        uint32_t at = (uint32_t)r->ExceptionInformation[1];
        fprintf(stderr, "  %s of 0x%08X%s\n", op == 0 ? "read" : op == 1 ? "write" : "execute", at,
                native32_in_guest(at) ? " (inside the guest image)" : at < 0x10000 ? " (null/low)" : "");
    }
    recomp_trace_flush();
    fprintf(stderr, "  in lifted sub_%08X, last native call %s\n", g_cur_func, g_cur_import);
    fprintf(stderr, "  eax=%08X ecx=%08X edx=%08X ebx=%08X esp=%08X ebp=%08X esi=%08X edi=%08X\n",
            g_eax, g_ecx, g_edx, g_ebx, g_esp, g_ebp, g_esi, g_edi);
    native32_dump_icalls(12);
    recomp_dump_trace("fault");
    fflush(stderr);
    TerminateProcess(GetCurrentProcess(), 3);
    return EXCEPTION_CONTINUE_SEARCH;
}

static HANDLE g_main_thread;

/* The watchdog's list of this process's top-level windows. */
static BOOL CALLBACK list_window(HWND w, LPARAM unused) {
    (void)unused;
    DWORD pid;
    GetWindowThreadProcessId(w, &pid);
    if (pid != GetCurrentProcessId()) return TRUE;
    char cls[64] = "", title[128] = "";
    RECT r = { 0 };
    GetClassNameA(w, cls, sizeof cls);
    GetWindowTextA(w, title, sizeof title);
    GetWindowRect(w, &r);
    wd_print("[window] %p %s \"%s\" %ldx%ld at %ld,%ld%s%s\n", (void*)w, cls, title, r.right - r.left,
             r.bottom - r.top, r.left, r.top, IsWindowVisible(w) ? " visible" : "",
             GetForegroundWindow() == w ? " foreground" : "");
    return TRUE;
}

/* One thread's place: its eip and the return-address candidates on its stack. */
static void wd_thread(DWORD tid) {
    HANDLE t = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT, FALSE, tid);
    CONTEXT c = { 0 };
    c.ContextFlags = CONTEXT_CONTROL;
    static uint32_t stk[200];
    SIZE_T got = 0;
    if (!t || SuspendThread(t) == (DWORD)-1) return;
    if (GetThreadContext(t, &c))
        ReadProcessMemory(GetCurrentProcess(), (void*)(uintptr_t)c.Esp, stk, sizeof stk, &got);
    ResumeThread(t);                         /* before anything that may want a lock it holds */
    HMODULE in;
    char mod[MAX_PATH], *name;
    int shown = 0;
    for (int i = -1; i < 200 && shown < 14; i++) {
        uint32_t v = i < 0 ? c.Eip : (SIZE_T)i < got / 4 ? stk[i] : 0;
        if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                (LPCSTR)(uintptr_t)v, &in) || !GetModuleFileNameA(in, mod, sizeof mod)) continue;
        name = strrchr(mod, '\\') + 1;
        if (i < 0) wd_print("[watchdog] thread %lu%s at %s+0x%X, stack:", tid,
                            tid == GetThreadId(g_main_thread) ? " (main)" : "", name, (unsigned)(v - (uintptr_t)in));
        else wd_print(" %s+%X", name, (unsigned)(v - (uintptr_t)in));
        shown++;
    }
    wd_print("\n");
}

static DWORD WINAPI watchdog(LPVOID unused) {
    (void)unused;
    for (DWORD s = 0, was = 0; s < g_watchdog_s; s += 10) {   /* and the frame rate on the way */
        Sleep(min(10, g_watchdog_s - s) * 1000);
        static d3d6_counts c0;
        d3d6_counts c = g_d3d6_counts;
        long n = max(d3d6_frames() - was, 1);
        wd_print("[fps] %lu s: %.1f, %ld draws and %ld triangles a picture\n", s + 10, (d3d6_frames() - was) / 10.0,
                 (c.draws - c0.draws) / n, (c.tris - c0.tris) / n);
        was = d3d6_frames(), c0 = c;
    }
    /* Where every thread is now: a hang inside a native call shows here. */
    wd_print("\n[watchdog] %lu s: in sub_%08X, last native call %s, %u indirect calls\n",
             g_watchdog_s, g_cur_func, g_cur_import, g_icall_count);
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    THREADENTRY32 te = { sizeof te };
    for (BOOL ok = Thread32First(snap, &te); ok; ok = Thread32Next(snap, &te))
        if (te.th32OwnerProcessID == GetCurrentProcessId() && te.th32ThreadID != GetCurrentThreadId())
            wd_thread(te.th32ThreadID);
    for (int i = 0; i < g_peek_n; i++) wd_print("[watchdog] [%08X] = %08X\n", g_peek[i], MEM32(g_peek[i]));
    EnumWindows(list_window, 0);
    native32_dump_icalls(8);
    recomp_dump_trace("watchdog");
    fflush(stderr);
    TerminateProcess(GetCurrentProcess(), 4);
    return 0;
}

static int host_main(int argc, char** argv) {
    const char *game = "game", *music = NULL, *script = NULL;
    const char* guest_args = "";
    int run = 0;
    /* Redirected stderr is block-buffered, and the guest can end the process
     * natively (TerminateProcess, MSVCRT's exit): keep every line. */
    setvbuf(stderr, NULL, _IONBF, 0);
    setvbuf(stdout, NULL, _IONBF, 0);
    /* --headless: run again on a desktop of its own that is never shown (safe
     * over RDP and on a test VM); this process waits and passes on the code. */
    for (int i = 1; i < argc; i++) {
        int rc;
        if (!strcmp(argv[i], "--headless") && (rc = native32_headless()) >= 0) return rc;
    }
    g_headless = GetEnvironmentVariableA("NATIVE32_HEADLESS", NULL, 0) != 0;
    /* A console this host was started in stays out of the way: in front, it
     * takes the active app away from the game, which then pauses. */
    if (GetConsoleWindow()) ShowWindow(GetConsoleWindow(), SW_MINIMIZE);
    /* A handle of its own for the log: the run loses stderr's (wd_print). */
    DuplicateHandle(GetCurrentProcess(), GetStdHandle(STD_ERROR_HANDLE), GetCurrentProcess(), &g_wd_err, 0, FALSE,
                    DUPLICATE_SAME_ACCESS);
    for (int i = 1; i < argc; i++)
        if (!strcmp(argv[i], "--classic")) {   /* as the cards of 1997 drew it: 640x480, 4:3, their filters, no smoothing */
            g_classic = 1, present_title.section = "classic";   /* a window of its own */
            g_gpu3d.filter = GPU3D_FILTER_GAME, g_gpu3d.msaa = 1, g_gpu3d.scale = GPU3D_NEAREST;
        }
    present_load_settings();   /* overboard.ini beside the program; the command line wins */
    for (int i = 0; i < 2 && !g_classic; i++) *g_views[i].on = present_ini_int(present_title.section, g_views[i].key, 0);
    for (int i = 1; i < argc; i++) {
        int n = recomp_trace_arg(argc, argv, i);
        if (n) { i += n - 1; continue; }
        if (!strcmp(argv[i], "--run")) run = 1;
        else if (!strcmp(argv[i], "--headless")) ;
        else if (!strcmp(argv[i], "--game") && i + 1 < argc) game = argv[++i];
        else if (!strcmp(argv[i], "--music") && i + 1 < argc) music = argv[++i];
        else if (!strcmp(argv[i], "--peek") && i + 1 < argc && g_peek_n < 16) g_peek[g_peek_n++] = strtoul(argv[++i], NULL, 16);
        else if (!strcmp(argv[i], "--watchdog") && i + 1 < argc) g_watchdog_s = strtoul(argv[++i], NULL, 0);
        else if (!strcmp(argv[i], "--script") && i + 1 < argc) script = argv[++i];
        else if (!strcmp(argv[i], "--step") && i + 1 < argc) script_step = strtoul(argv[++i], NULL, 0);
        else if (!strcmp(argv[i], "--wide")) view_wide = !g_classic;
        else if (!strcmp(argv[i], "--smooth")) view_smooth = !g_classic;
        else if (!strcmp(argv[i], "--size") && i + 1 < argc && sscanf(argv[i + 1], "%dx%d", &g_size_w, &g_size_h) == 2) i++;
        else if (!strcmp(argv[i], "--msaa") && i + 1 < argc) g_gpu3d.msaa = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--profile")) g_profile = 1;
        else if (!strcmp(argv[i], "--files")) g_files = 1;
        else if (!strcmp(argv[i], "--native-trace")) native32_trace_native = 1;
        else if (!strcmp(argv[i], "--d3d6-log")) g_d3d6.log = 1;
        else if (!strcmp(argv[i], "--classic")) continue;
        else if (!strcmp(argv[i], "--ddraw")) g_d3d6.gpu = 0, g_ddraw = 1;   /* Windows' own DirectDraw and Direct3D */
        else if (!strcmp(argv[i], "--wav") && i + 1 < argc) sound_tap(argv[++i]);
        else if (present_arg(argc, argv, &i)) continue;   /* --fullscreen, --windowed, --vsync 0|1, --no-pad */
        else if (!strcmp(argv[i], "--") && i + 1 < argc) guest_args = argv[++i];
        else if (!strcmp(argv[i], "--callbacks")) native32_trace_callbacks = 1;
        else {
            printf("usage: overboard [--run] [--headless] [--game DIR] [--music CUE] [--watchdog S] [--peek VA] [--script FILE]\n"
                   "              [--msaa N] [--files]\n"
                   "              [--wide] [--smooth] [--classic] [--size WxH] [--fullscreen] [--ddraw]\n"
                   "              [--step MS] [--profile] [--wav FILE] [--d3d6-log] [--native-trace] [--callbacks] [-- \"GUEST ARGS\"]\n"
                   "  without --run: map and bind OB.EXE, then stop (no window)\n");
            recomp_trace_help();
            return argv[i][1] == 'h' || argv[i][2] == 'h' ? 0 : 1;
        }
    }
    GetFullPathNameA(game, MAX_PATH - 8, g_game, NULL);
    if (g_game[strlen(g_game) - 1] != '\\') strcat(g_game, "\\");
    _snprintf(g_guest_exe, sizeof g_guest_exe - 1, "%sOB.EXE", g_game);
    _snprintf(g_guest_cmdline, sizeof g_guest_cmdline - 1, "\"%s\" %s", g_guest_exe, guest_args);

    char saves[MAX_PATH], cue[MAX_PATH + 16] = "";
    if (music) GetFullPathNameA(music, sizeof cue, cue, NULL);
    else _snprintf(cue, sizeof cue - 1, "%smusic.cue", g_game);
    native32_hold_image(g_guest_exe, OB_BASE);
    native32_init();
    if (!g_ddraw) present_dpi_aware();
    DisableProcessWindowsGhosting();   /* a level takes longer to load than Windows waits */
    AddVectoredExceptionHandler(0, crash);
    native32_input_reacquire(1);   /* it acquires the keyboard once, at start: a click elsewhere just then lost it for good */
    printf("Overboard! recomp host%s\n  lifted functions in dispatch: %u\n",
           g_headless ? " (headless)" : "", recomp_dispatch_count);
    if (!native32_modules_map(g_game, g_game, g_mods, NMODS)) return 1;
    char reg[MAX_PATH];
    GetModuleFileNameA(NULL, reg, sizeof reg);
    strcpy(saves, reg);
    strcpy(strrchr(reg, '\\') + 1, "overboard.reg");
    strcpy(strrchr(saves, '\\') + 1, "saves\\");
    CreateDirectoryA(saves, NULL);
    if (!registry(reg, saves)) { fprintf(stderr, "cannot write %s\n", reg); return 1; }   /* never the real one */
    native32_cdaudio(cue);          /* the music, and the game's own check of its disc (docs/bringup.md) */
    int unresolved = native32_modules_bind(g_shims, (int)(sizeof g_shims / sizeof g_shims[0]));
    printf("  imports bound, %d unresolved\n", unresolved);
    if (unresolved) return 1;
    IMAGE_NT_HEADERS32* nt = (IMAGE_NT_HEADERS32*)(uintptr_t)(OB_BASE + MEM32(OB_BASE + 0x3C));
    uint32_t entry = OB_BASE + nt->OptionalHeader.AddressOfEntryPoint;
    if (!run) {
        printf("\n(dry run: image mapped and bound; --run enters 0x%08X)\n", entry);
        return 0;
    }
    if (!SetCurrentDirectoryA(g_game)) { fprintf(stderr, "cannot enter %s\n", g_game); return 1; }
    DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), &g_main_thread, 0, FALSE,
                    DUPLICATE_SAME_ACCESS);
    if (g_watchdog_s) CloseHandle(CreateThread(NULL, 0, watchdog, NULL, 0, NULL));
    if (g_profile) profile_start(g_main_thread);
    if (script) script_start(script);
    printf("  entering 0x%08X\n\n", entry);
    if (!native32_attach_imports(OB_BASE)) return 1;
    native32_call_guest(entry, 0, NULL);
    printf("\nentry returned eax=%08X\n", g_eax);
    return (int)g_eax;
}

/* Lifted code runs on the host's C stack and nests deeply, so it gets 16 MB on
 * a thread of its own; the first thread is linked with 256 KB (CMakeLists.txt)
 * so its stack fits below the image (native32_hold_image). */
static int g_argc;
static char** g_argv;
static DWORD WINAPI host_thread(LPVOID unused) { (void)unused; return (DWORD)host_main(g_argc, g_argv); }

int main(int argc, char** argv) {
    DWORD code = 1;
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);   /* no error box */
    g_argc = argc;
    g_argv = argv;
    HANDLE t = CreateThread(NULL, 16u << 20, host_thread, NULL, STACK_SIZE_PARAM_IS_A_RESERVATION, NULL);
    if (!t) return 1;
    WaitForSingleObject(t, INFINITE);
    GetExitCodeThread(t, &code);
    return (int)code;
}
