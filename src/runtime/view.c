/*
 * view.c - the picture's settings: how much the game draws, and how finely. Each
 * is off by default and off with --classic, and none touches the simulation
 * (docs/testing.md: the same script ends in the same state with and without).
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>

#include "native32.h"
#include "recomp_funcs.h"
#include "present/present.h"
#include "view.h"

int view_wide, view_smooth;

/* The line across the weapon dial, in a window larger than the mode. The panel's
 * pictures lie on texture pages, holes between them. The game gives their edges
 * exactly (and a tenth of a texel more, for cards that round down): right when
 * a pixel takes one texel. In a larger window the filter mixes two, and at an edge
 * the second is the hole: the sea shows through. So the edges go to the middle of
 * their last texels, without the tenth. At the mode's own size (--classic's window)
 * nothing is touched. */
/* The pictures among these vertices: four corners, flat on the screen, square to it. */
static void whole_edges(uint32_t from, uint32_t to) {
    for (uint32_t a = from; a + 0x80 <= to; ) {
        float (*v)[8] = (void*)(uintptr_t)a;             /* x y z 1/w, colors, u v */
        int flat = 1;
        for (int i = 0; i < 4; i++)
            if (v[i][3] != 1 || (v[i][0] != v[0][0] && v[i][0] != v[2][0]) || (v[i][1] != v[0][1] && v[i][1] != v[2][1])) flat = 0;
        if (!flat || v[0][0] == v[2][0] || v[0][1] == v[2][1]) { a += 0x20; continue; }
        for (int t = 6; t < 8; t++) {
            float lo = v[0][t] < v[2][t] ? v[0][t] : v[2][t], hi = v[0][t] < v[2][t] ? v[2][t] : v[0][t];
            if (hi - lo > 1.0f / 256) for (int i = 0; i < 4; i++) v[i][t] += v[i][t] == lo ? 0.4f / 256 : v[i][t] == hi ? -0.6f / 256 : 0;
        }
        a += 0x80;
    }
}

#define SCREEN_W MEM32(0x4E255C)     /* the mode it draws in */
#define SCREEN_H MEM32(0x4E2560)
#define MODES    0x530410u           /* its list of them: width and height */
#define MODE     MEM32(0x4E28C4)     /* the player's choice in it, kept in ob.cfg */
#define ASKED_W  MEM32(0x4C2F54)     /* its own menu's request for a mode, taken at its next picture */
#define ASKED_H  MEM32(0x4C2F58)
#define ASKED    MEM32(0x4C2F50)
#define FOCAL    MEM32(0x4EE498)     /* pixels: 273/320 of the mode's width, set with the mode */

#define VIEW     0x4E2440u           /* the level's view: 18 edges and centers in pixels, then its matrix */
#define CAMERA   0x4E3080u

/* A game function that takes its arguments in eax and edx, called from here. */
static void guest(void (*f)(void), uint32_t eax, uint32_t edx) {
    uint32_t a = g_eax, d = g_edx;
    g_eax = eax, g_edx = edx;
    g_esp -= 4, MEM32(g_esp) = 0;
    f();
    g_eax = a, g_edx = d;
}

/* ---- wide: a mode of the window's shape ---------------------------------
 * As high as the one the player chose, so the panel keeps its size; wider, and
 * the lens kept to that of 4:3, so the sides show more sea and nothing is cut.
 * In the levels only: the menus and the films are pictures of 4:3. */
static int g_level;
void sub_0043E504(void) { g_level = 1; orig_0043E504(); }       /* a level's picture */
void sub_00418AFC(void) { g_level = 0; orig_00418AFC(); }       /* the game is over or left */

static void wanted(int* w, int* h) {
    int cw = 0, ch = 0;
    *w = MEM32(MODES + MODE * 8), *h = MEM32(MODES + MODE * 8 + 4);
    if (!view_wide || !g_level) return;
    present_client(&cw, &ch);
    if (cw > 21 * ch / 9) cw = 21 * ch / 9;
    if (ch > 0 && cw * *h > *w * ch) *w = (cw * *h / ch + 1) & ~1;
}

/* The game takes the mode its choice names out of the list. */
void sub_00440BBA(void) {
    int w, h;
    orig_00440BBA();
    wanted(&w, &h);
    ASKED_W = w, ASKED_H = h;
}

/* Once a message pump, on the game's thread. */
void view_tick(void) {
    static int ours, was_w, was_h;
    static DWORD since;
    int w, h;
    if (!SCREEN_W || !(view_wide || ours)) return;
    wanted(&w, &h);
    if (w != was_w || h != was_h) was_w = w, was_h = h, since = GetTickCount();   /* the window is being pulled */
    if (((int)SCREEN_W != w || (int)SCREEN_H != h) && !ASKED && GetTickCount() - since > 400)
        ASKED_W = w, ASKED_H = h, ASKED = 1;
    ours = view_wide || (int)SCREEN_W != w;   /* the mode is still to go back */
    uint32_t lens = 273 * (SCREEN_H * 4 / 3) / 320;
    if (view_wide && g_level && FOCAL != lens) FOCAL = lens, guest(sub_00451154, VIEW, 0);   /* the view's matrix holds it */
}

/* ---- smooth: places finer than a pixel ----------------------------------
 * The game moves everything at every picture, but puts each corner on a whole
 * pixel of its mode: in a bigger window the scene steps and its edges tremble.
 * While it draws the scene, and only then, it is told of a screen FINE times the
 * size; the vertices it wrote are brought back before Direct3D has them. The
 * panel, the menus and the mode are as they were. */
#define FINE     4                   /* the game's own places are no finer: view space / 8 */
#define VERTS    MEM32(0x525864)     /* the next vertex in its execute buffer */
static const uint32_t k_sizes[] = { 0x4E255C, 0x4E2560, 0x4EE498 /* the lens */, 0x4EE900, 0x4EE904 /* the center */,
                                    0x5303FC, 0x530400 /* vertices are held inside these */ };
#define NSIZES   (sizeof k_sizes / sizeof k_sizes[0])
static int g_scene, g_fine;          /* the scene is being drawn; with these sizes */
static uint32_t g_from;              /* the first vertex not brought back yet */
static uint32_t g_sizes[NSIZES], g_view[18];

/* Two pieces of a wall reckon the corner they share each for itself, and may be
 * one step apart: on whole pixels that hardly ever shows, on quarters the sea
 * shines through the crack. A corner one step from another of the same picture
 * is put on it. */
#define CELLS 16384
static struct { int x, y; uint32_t picture; } g_corner[CELLS];
static uint32_t g_picture = 1;
static int corner(int x, int y, int add) {
    uint32_t h = ((uint32_t)x * 73856093u ^ (uint32_t)y * 19349663u) >> 8 & (CELLS - 1);
    for (int n = 0; n < 64; n++, h = (h + 1) & (CELLS - 1)) {
        if (g_corner[h].picture != g_picture) {
            if (add) g_corner[h].x = x, g_corner[h].y = y, g_corner[h].picture = g_picture;
            return 0;
        }
        if (g_corner[h].x == x && g_corner[h].y == y) return 1;
    }
    return 0;
}
static void join(float* v) {
    static const signed char near_[8][2] = { {0,-1}, {0,1}, {-1,0}, {1,0}, {-1,-1}, {1,-1}, {-1,1}, {1,1} };
    int x = (int)v[0], y = (int)v[1];
    if (x != v[0] || y != v[1] || corner(x, y, 0)) return;   /* cut at the screen's edge, or there already */
    for (int i = 0; i < 8; i++)
        if (corner(x + near_[i][0], y + near_[i][1], 0)) { v[0] = (float)(x + near_[i][0]), v[1] = (float)(y + near_[i][1]); return; }
    corner(x, y, 1);
}

static void bring_back(void) {
    if (g_fine) for (uint32_t a = g_from; a < VERTS; a += 0x20) {
        float* v = (float*)(uintptr_t)a;
        join(v);
        v[0] /= FINE, v[1] /= FINE;
    }
    int w = 0, h = 0;
    if (g_level && !g_scene) present_client(&w, &h);
    if (h && h != (int)SCREEN_H) whole_edges(g_from, VERTS);
    g_from = VERTS;
}
void sub_00462720(void) { bring_back(); orig_00462720(); }      /* the buffer goes to Direct3D */
void sub_004622EC(void) { orig_004622EC(); g_from = VERTS; }    /* and a new one starts */

/* The world, then the sea and what is on it: always one after the other. */
void sub_0046A160(void) {
    bring_back();
    g_scene = 1;
    if (view_smooth && !g_fine) {
        for (int i = 0; i < NSIZES; i++) g_sizes[i] = MEM32(k_sizes[i]), MEM32(k_sizes[i]) *= FINE;
        for (int i = 0; i < 18; i++) {
            int last = i >= 6 && i <= 9 || i >= 14;   /* a last pixel, not a size */
            g_view[i] = MEM32(VIEW + i * 4);
            MEM32(VIEW + i * 4) = (g_view[i] + last) * FINE - last;
        }
        g_fine = 1, g_picture++;
        guest(sub_0045409C, VIEW, CAMERA);   /* its own set-up of a picture's view, with these sizes */
    }
    orig_0046A160();
}
void sub_00436890(void) {
    orig_00436890();
    bring_back();
    g_scene = 0;
    if (!g_fine) return;
    for (int i = 0; i < NSIZES; i++) MEM32(k_sizes[i]) = g_sizes[i];
    for (int i = 0; i < 18; i++) MEM32(VIEW + i * 4) = g_view[i];
    g_fine = 0;
    guest(sub_0045409C, VIEW, CAMERA);   /* the panel's arrows are placed by it */
}
