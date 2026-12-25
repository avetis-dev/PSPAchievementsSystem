/* What the plugin keeps on the memory stick about each game's achievements.
 * Read only, except achievements.txt (our own small list of game names). */
#ifndef SETS_H
#define SETS_H

#include <stdint.h>

#define MAX_GAMES 256
#define BADGE_PX  48

typedef struct {
  uint32_t id;
  const char *title, *desc;
  uint16_t points;
  int16_t badge;            /* index in the file, -1 = none */
  uint8_t unlocked;         /* 1 = yes, 2 = earned offline, not yet with RetroAchievements */
} ach_t;

typedef struct {
  char hash[33], serial[16], title[96], path[112];
  uint32_t time, badges_at;
  int n, unlocked, points, points_all;
  uint8_t* got;             /* n times: unlocked */
  ach_t* a;                 /* only while the game is open */
  char* text;
} game_t;

extern game_t* g_games;
extern int g_count;

/* root: "ms0:/SEPLUGINS/pspforxerabora". Returns the number of games. `alive` is called now and then. */
int sets_load(const char* root, void (*alive)(void));
/* Titles and descriptions of one game, in memory only while it is shown. */
int sets_open(game_t* g);
void sets_close(game_t* g);
/* One badge, 48 x 48 RGB (6912 bytes). */
int sets_badge(const game_t* g, int index, uint8_t* rgb);
/* "ules-00502" -> "ULES00502" */
void serial_clean(char* out, int size, const char* in);

#endif
