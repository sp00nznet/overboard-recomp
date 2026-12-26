/* view.c: the picture's settings. */
#pragma once
#include <stdint.h>
extern int view_wide, view_smooth;            /* the settings: overboard.ini's wide and smooth, and F10's */
void view_tick(void);                         /* from the message pump */
