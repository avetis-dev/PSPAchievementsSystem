/* Reads sets/<hash>.set (format: src/offline_ach.h), sets/<hash>.shown and the plugin's log. */
#include "sets.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#define HEADER      52
#define BADGE_BYTES (BADGE_PX * BADGE_PX * 3)
#define MAX_ACH     2048

game_t* g_games;
int g_count;

typedef struct { char hash[33], serial[16], title[96]; int set_at; } name_t;
typedef struct { uint32_t id; int at, how; } earned_t;

static name_t* s_names;
static int s_nnames, s_names_new;
static earned_t* s_earned;
static int s_nearned, s_cap;

static uint32_t le32(const uint8_t* p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
static uint32_t le16(const uint8_t* p) { return p[0] | p[1] << 8; }

static int is_hash(const char* s) {
  for (int i = 0; i < 32; i++)
    if (!((s[i] >= '0' && s[i] <= '9') || (s[i] >= 'a' && s[i] <= 'f'))) return 0;
  return 1;
}

void serial_clean(char* out, int size, const char* in) {
  int n = 0;
  for (; *in && n < size - 1; in++) {
    char c = *in >= 'a' && *in <= 'z' ? *in - 32 : *in;
    if ((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z')) out[n++] = c;
  }
  out[n] = 0;
}

static name_t* name_of(const char* hash, int add) {
  for (int i = 0; i < s_nnames; i++)
    if (!memcmp(s_names[i].hash, hash, 32)) return &s_names[i];
  if (!add || s_nnames == MAX_GAMES) return NULL;
  name_t* n = &s_names[s_nnames++];
  memset(n, 0, sizeof(*n));
  memcpy(n->hash, hash, 32);
  n->set_at = -1;
  return n;
}

static name_t* learn(const char* hash, const char* serial, const char* title) {
  char s[16];
  name_t* n = name_of(hash, 1);
  if (!n) return NULL;
  serial_clean(s, sizeof(s), serial);
  if (s[0] && strcmp(s, n->serial)) { strcpy(n->serial, s); s_names_new = 1; }
  if (title[0] && strncmp(title, n->title, sizeof(n->title) - 1)) {
    snprintf(n->title, sizeof(n->title), "%s", title);
    s_names_new = 1;
  }
  return n;
}

static void copy_trim(char* out, int size, const char* in) {
  while (*in == ' ') in++;
  snprintf(out, size, "%s", in);
  for (int n = strlen(out); n > 0 && (uint8_t)out[n - 1] <= ' ';) out[--n] = 0;
}

static void earned(const char* num, int at, int how) {
  if (s_nearned == s_cap) {
    int cap = s_cap ? s_cap * 2 : 64;
    earned_t* e = realloc(s_earned, cap * sizeof(*e));
    if (!e) return;
    s_earned = e;
    s_cap = cap;
  }
  s_earned[s_nearned].id = strtoul(num, NULL, 10);
  s_earned[s_nearned].how = how;
  s_earned[s_nearned++].at = at;
}

/* The log tells which game a hash is, and what was unlocked after its set was saved.
 * `at` numbers the lines through both files. */
static int read_log(const char* path, int at) {
  char line[256], title[96] = "", serial[32] = "";
  name_t* cur = NULL;
  FILE* f = fopen(path, "rb");
  if (!f) return at;
  while (fgets(line, sizeof(line), f)) {
    if (!strncmp(line, "=== ", 4)) { title[0] = serial[0] = 0; cur = NULL; }
    else if (!strncmp(line, "title:", 6)) copy_trim(title, sizeof(title), line + 6);
    else if (!strncmp(line, "serial:", 7)) copy_trim(serial, sizeof(serial), line + 7);
    else if (!strncmp(line, "RA hash:", 8)) {
      char h[48];
      copy_trim(h, sizeof(h), line + 8);
      if (strlen(h) == 32 && is_hash(h)) cur = learn(h, serial, title);
    }
    else if (!strncmp(line, "offline cards: set ", 19) && line[19] >= '0' && line[19] <= '9') {
      if (cur) cur->set_at = at;
    }
    else if (!strncmp(line, "achievement unlocked: id ", 25)) {
      if (!strstr(line, "[TEST]")) earned(line + 25, at, 1);
    }
    else if (!strncmp(line, "offline card: id ", 17)) earned(line + 17, at, 2);
    at++;
  }
  fclose(f);
  return at;
}

/* The log starts over when it is full: names are kept in achievements.txt. */
static void names_file(const char* root, int save) {
  char path[160], line[192];
  snprintf(path, sizeof(path), "%s/achievements.txt", root);
  FILE* f = fopen(path, save ? "wb" : "rb");
  if (!f) return;
  if (save) {
    for (int i = 0; i < s_nnames; i++)
      fprintf(f, "%s %s %s\n", s_names[i].hash, s_names[i].serial[0] ? s_names[i].serial : "-", s_names[i].title);
  } else {
    while (fgets(line, sizeof(line), f)) {
      char title[96], *sp;
      if (strlen(line) < 35 || !is_hash(line) || line[32] != ' ' || !(sp = strchr(line + 33, ' '))) continue;
      *sp = 0;
      copy_trim(title, sizeof(title), sp + 1);
      learn(line, line + 33, title);
    }
    s_names_new = 0;
  }
  fclose(f);
}

static int load_set(game_t* g) {
  uint8_t h[HEADER], r[16];
  char* text = NULL;
  uint32_t used = 0, cap = 0;
  FILE* f = fopen(g->path, "rb");
  if (!f) return 0;
  if (fread(h, 1, HEADER, f) != HEADER || memcmp(h, "RAS1", 4)) goto bad;
  uint32_t n = le32(h + 4);
  g->badges_at = le32(h + 12);
  g->time = le32(h + 48);
  if (!n || n > MAX_ACH || !(g->a = calloc(n, sizeof(ach_t)))) goto bad;
  for (uint32_t i = 0; i < n; i++) {
    if (fread(r, 1, 16, f) != 16) goto bad;
    uint32_t tl = le16(r + 10), dl = le16(r + 12), ml = le16(r + 14);
    if (used + tl + dl + 2 > cap) {
      cap = (used + tl + dl + 2) * 2 + 4096;
      char* t = realloc(text, cap);
      if (!t) goto bad;
      text = t;
    }
    ach_t* a = &g->a[i];
    a->id = le32(r);
    a->points = le16(r + 4);
    a->unlocked = r[6] & 1;
    a->badge = (int16_t)(le16(r + 8) - 1);
    a->title = (const char*)(uintptr_t)used;      /* offsets while the block still moves */
    if (fread(text + used, 1, tl, f) != tl) goto bad;
    text[used + tl] = 0;
    used += tl + 1;
    a->desc = (const char*)(uintptr_t)used;
    if (fread(text + used, 1, dl, f) != dl) goto bad;
    text[used + dl] = 0;
    used += dl + 1;
    if (fseek(f, ml, SEEK_CUR)) goto bad;
  }
  for (uint32_t i = 0; i < n; i++) {
    g->a[i].title = text + (uintptr_t)g->a[i].title;
    g->a[i].desc = text + (uintptr_t)g->a[i].desc;
  }
  g->n = n;
  g->text = text;
  fclose(f);
  return 1;
bad:
  fclose(f);
  free(text);
  free(g->a);
  g->a = NULL;
  return 0;
}

static void read_shown(game_t* g) {
  char path[112];
  uint8_t b[4];
  snprintf(path, sizeof(path), "%s", g->path);
  char* dot = strrchr(path, '.');
  strcpy(dot, ".shown");
  FILE* f = fopen(path, "rb");
  if (!f) return;
  while (fread(b, 1, 4, f) == 4)
    for (int i = 0; i < g->n; i++)
      if (g->a[i].id == le32(b) && !g->a[i].unlocked) g->a[i].unlocked = 2;
  fclose(f);
}

static int by_time(const void* a, const void* b) {
  const game_t *x = a, *y = b;
  return x->time != y->time ? (x->time < y->time ? 1 : -1) : strcasecmp(x->title, y->title);
}

int sets_open(game_t* g) {
  if (g->a) return 1;
  int n = g->n;
  if (!load_set(g)) return 0;
  if (g->n != n) { sets_close(g); g->n = n; return 0; }   /* the file changed meanwhile */
  for (int i = 0; i < n; i++) g->a[i].unlocked = g->got[i];
  return 1;
}

void sets_close(game_t* g) {
  free(g->a);
  free(g->text);
  g->a = NULL;
  g->text = NULL;
}

int sets_load(const char* root, void (*alive)(void)) {
  char path[160];
  struct dirent* e;
  g_count = s_nnames = s_names_new = s_nearned = s_cap = 0;
  s_earned = NULL;
  if (!(g_games = calloc(MAX_GAMES, sizeof(game_t)))) return 0;
  if (!(s_names = calloc(MAX_GAMES, sizeof(name_t)))) return 0;
  snprintf(path, sizeof(path), "%s/sets", root);
  DIR* d = opendir(path);
  if (!d) { free(s_names); return 0; }
  names_file(root, 0);
  snprintf(path, sizeof(path), "%s/log.old.txt", root);
  int at = read_log(path, 0);
  alive();
  snprintf(path, sizeof(path), "%s/log.txt", root);
  read_log(path, at);
  alive();

  while (g_count < MAX_GAMES && (e = readdir(d))) {
    if (strlen(e->d_name) != 36 || strcasecmp(e->d_name + 32, ".set") || !is_hash(e->d_name)) continue;
    game_t* g = &g_games[g_count];
    memset(g, 0, sizeof(*g));
    memcpy(g->hash, e->d_name, 32);
    snprintf(g->path, sizeof(g->path), "%.60s/sets/%.36s", root, e->d_name);
    alive();
    if (!load_set(g)) continue;
    if (!(g->got = malloc(g->n))) { sets_close(g); break; }
    read_shown(g);
    name_t* nm = name_of(g->hash, 0);
    if (nm) {
      strcpy(g->serial, nm->serial);
      strcpy(g->title, nm->title);
    }
    if (!g->title[0]) snprintf(g->title, sizeof(g->title), "Unknown game (%.6s)", g->hash);
    for (int i = 0; i < g->n; i++) {
      ach_t* a = &g->a[i];
      for (int k = 0; nm && nm->set_at >= 0 && k < s_nearned && a->unlocked != 1; k++)
        if (s_earned[k].id == a->id && s_earned[k].at > nm->set_at) a->unlocked = s_earned[k].how;
      g->got[i] = a->unlocked;
      g->points_all += a->points;
      if (a->unlocked) { g->unlocked++; g->points += a->points; }
    }
    sets_close(g);
    g_count++;
  }
  closedir(d);
  qsort(g_games, g_count, sizeof(game_t), by_time);
  if (s_names_new && g_count) names_file(root, 1);
  free(s_earned);
  free(s_names);
  return g_count;
}

int sets_badge(const game_t* g, int index, uint8_t* rgb) {
  FILE* f = index >= 0 ? fopen(g->path, "rb") : NULL;
  if (!f) return 0;
  int ok = !fseek(f, g->badges_at + index * BADGE_BYTES, SEEK_SET) && fread(rgb, 1, BADGE_BYTES, f) == BADGE_BYTES;
  fclose(f);
  return ok;
}
