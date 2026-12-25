/* The achievements screen itself: draws with the CPU into its own memory, so that it can lie over
 * the XMB without touching the XMB's graphics. */
#ifndef PANEL_H
#define PANEL_H

#include <stdint.h>

#define PANEL_MEM (2816 * 1024)     /* what panel_run needs; less than 1700 KB cannot work */

/* Shows the screen until the player leaves it. snap: 60 x 34 pixels of what was on screen.
 * Returns 0, or a negative number when there is not enough memory. */
int panel_run(const uint32_t* snap);

extern volatile uint32_t g_panel_beat;   /* moves while the screen is alive */
extern volatile int g_panel_quit;        /* set to 1 to make it leave */
extern int (*g_panel_log)(const char* fmt, ...);

#endif
