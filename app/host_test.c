/* PC test of the readers: host_test <copy of a memory stick> [out.ppm] */
#include <stdio.h>
#include "covers.h"
const char* host_dir;
static int turns;
void g_covers_wait(void) {}
void g_covers_idle(void) { if (++turns < g_count) g_cover_focus = turns; else g_covers_stop = 1; 
  for (int i = 0; i < COVERS; i++) if (g_covers[i].ready && g_covers[i].game == turns) printf("cover of %s\n", g_games[turns].serial); }
static void alive(void) {}
int main(int c, char** v) {
  char r[200]; host_dir = v[1];
  snprintf(r, sizeof(r), "%s/SEPLUGINS/pspforxerabora", v[1]);
  printf("%d games\n", sets_load(r, alive));
  static uint8_t b[6912];
  for (int i = 0; i < g_count; i++) {
    game_t* g = &g_games[i];
    if (!sets_open(g)) { printf("cannot open %s\n", g->title); continue; }
    printf("%-10s %3d/%3d %4d/%4d pts  %s | %.40s\n", g->serial, g->unlocked, g->n, g->points, g->points_all, g->title, g->a[0].desc);
    for (int k = 0; k < g->n; k++) if (g->a[k].badge >= 0 && !sets_badge(g, g->a[k].badge, b)) printf("BAD BADGE %d %d\n", i, k);
    sets_close(g);
  }
  covers_init();
  covers_run(r);
  if (c > 2) { FILE* f = fopen(v[2], "wb"); int n = 0; fprintf(f, "P6 %d %d 255\n", COVER_W, COVER_H * COVERS);
    for (int i = 0; i < COVERS; i++) for (int p = 0; p < COVER_W * COVER_H; p++) fwrite(g_covers[i].ready ? (void*)&g_covers[i].px[p] : (void*)&n, 1, 3, f); fclose(f); }
  return 0;
}
