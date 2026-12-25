/* The games' own pictures (ICON0.PNG), taken from the games on the memory stick once and
 * kept as <root>/icons/<serial>.png, so that they stay when the game is deleted.
 * Only the few near the selection are in memory. */
#ifndef COVERS_H
#define COVERS_H

#include "sets.h"

#define COVERS  12
#define COVER_W 108
#define COVER_H 60

typedef struct { volatile int ready; int game; uint32_t* px; } cover_t;   /* RGBA */

extern cover_t g_covers[COVERS];
extern volatile int g_covers_stop, g_cover_focus, g_covers_new;

int covers_init(void);
/* Runs in a thread of its own until g_covers_stop. */
void covers_run(const char* root);

/* from the screen: waits until the frame being drawn is done / a short sleep */
void g_covers_wait(void);
void g_covers_idle(void);

#endif
