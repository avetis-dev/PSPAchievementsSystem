/*
 * offline_ach.c - see offline_ach.h. Portable: the PSP plugin and the PC test
 * (test/test_offline_ach.c) build the same file.
 */
#include <string.h>

#include "offline_ach.h"
#include "rc_runtime_types.h"

typedef struct rule {
  rc_trigger_t* trigger;
  offach_info info;
} rule;

static rule* s_rules;
static int s_count;
static int s_active;
static void* s_arena;
static uint32_t s_badges_offset;

static uint32_t rd32(const uint8_t* p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
static uint32_t rd16(const uint8_t* p) { return p[0] | p[1] << 8; }

/* rcheevos asks for memory by RA address; little-endian, as on the PSP */
static uint32_t peek(uint32_t address, uint32_t num_bytes, void* ud)
{
  (void)ud;
  return num_bytes == 0 || num_bytes > 4 ? 0 : agent_mem_peek(address, num_bytes);
}

static int skipped(uint32_t id, const uint32_t* skip, int n)
{
  int i;
  for (i = 0; i < n; i++)
    if (skip[i] == id)
      return 1;
  return 0;
}

uint32_t offach_badges_offset(void) { return s_badges_offset; }
int offach_active(void) { return s_active; }

void offach_unload(void)
{
  if (s_arena)
    offach_free(s_arena);
  s_arena = 0;
  s_rules = 0;
  s_count = s_active = 0;
}

/* ---- the set file, through a small window: a big set never has to be in
 * memory as a whole ---- */
#define WINDOW_MIN 4096u

typedef struct window {
  offach_read_fn read;
  void* ud;
  uint8_t* buf;
  uint32_t cap;
  uint32_t at;       /* file position of buf[0] */
  uint32_t len;
  uint32_t end;      /* end of the records */
} window;

/* n bytes at file position pos, valid until the next call; 0 = cannot */
static const uint8_t* window_get(window* w, uint32_t pos, uint32_t n)
{
  uint32_t want;
  if (pos > w->end || n > w->end - pos)
    return 0;
  if (w->buf && pos >= w->at && pos - w->at <= w->len && n <= w->len - (pos - w->at))
    return w->buf + (pos - w->at);
  if (n > w->cap || !w->buf) {
    uint32_t cap = n > WINDOW_MIN ? n : WINDOW_MIN;
    offach_free_temp(w->buf);
    w->len = w->cap = 0;
    w->buf = (uint8_t*)offach_alloc_temp(cap);
    if (!w->buf)
      return 0;
    w->cap = cap;
  }
  want = w->end - pos < w->cap ? w->end - pos : w->cap;
  w->at = pos;
  w->len = 0;
  if (w->read(w->ud, pos, w->buf, want) != (int)want)
    return 0;
  w->len = want;
  return w->buf;
}

int offach_load(offach_read_fn read, void* ud, const uint32_t* skip, int n_skip, uint32_t* need_bytes)
{
  uint32_t count, records_bytes, pos, need, active, i;
  uint8_t head[OFFACH_HEADER];
  uint8_t* p = 0;
  uint8_t* arena_end = 0;
  window w;
  int pass, rc = OFFACH_ERR_FILE;

  offach_unload();
  *need_bytes = 0;
  if (read(ud, 0, head, OFFACH_HEADER) != OFFACH_HEADER || memcmp(head, "RAS1", 4) != 0)
    return OFFACH_ERR_FILE;
  count = rd32(head + 4);
  records_bytes = rd32(head + 8);
  s_badges_offset = rd32(head + 12);
  if (count > 2000 || records_bytes > 16u * 1024 * 1024)
    return OFFACH_ERR_FILE;

  memset(&w, 0, sizeof(w));
  w.read = read;
  w.ud = ud;
  w.end = OFFACH_HEADER + records_bytes;

  /* two passes over the records: first sizes, then the real thing */
  need = 0;
  active = 0;
  for (pass = 0; pass < 2; pass++) {
    pos = OFFACH_HEADER;
    if (pass == 1) {
      uint32_t table = (active * (uint32_t)sizeof(rule) + 7) & ~7u;
      *need_bytes = table + need;
      s_arena = offach_alloc(table + need);
      if (!s_arena) {
        rc = OFFACH_ERR_MEMORY;
        goto fail;
      }
      s_rules = (rule*)s_arena;
      p = (uint8_t*)s_arena + table;
      arena_end = p + need;
    }
    for (i = 0; i < count; i++) {
      const uint8_t* r = window_get(&w, pos, 16);
      uint32_t id, tl, dl, ml, flags, points, badge, bytes;
      const char *title, *desc, *memaddr;
      int size;

      if (!r)
        goto fail_read;
      id = rd32(r);
      points = rd16(r + 4);
      flags = r[6];
      badge = rd16(r + 8);
      tl = rd16(r + 10); dl = rd16(r + 12); ml = rd16(r + 14);
      if (!tl || !dl || !ml)
        goto fail;
      if ((flags & OFFACH_FLAG_UNLOCKED) || skipped(id, skip, n_skip)) {
        pos += 16 + tl + dl + ml;
        continue;
      }
      r = window_get(&w, pos, 16 + tl + dl + ml);
      if (!r)
        goto fail_read;
      title = (const char*)r + 16;
      desc = title + tl;
      memaddr = desc + dl;
      pos += 16 + tl + dl + ml;
      if (memaddr[ml - 1] != '\0' || title[tl - 1] != '\0' || desc[dl - 1] != '\0')
        goto fail;

      size = rc_trigger_size(memaddr);
      if (size <= 0)
        continue;               /* a rule this rcheevos cannot read: no card for it */
      size = (size + 7) & ~7;
      bytes = (uint32_t)size + ((tl + dl + 7) & ~7u);

      if (pass == 0) {
        need += bytes;
        active++;
      } else {
        rule* ru;
        if ((uint32_t)s_count >= active || bytes > (uint32_t)(arena_end - p))
          break;
        ru = &s_rules[s_count];
        ru->trigger = rc_parse_trigger(p, memaddr, NULL, 0);
        p += size;
        if (!ru->trigger)
          continue;
        memcpy(p, title, tl);
        ru->info.title = (const char*)p;
        memcpy(p + tl, desc, dl);
        ru->info.desc = (const char*)p + tl;
        p += (tl + dl + 7) & ~7u;
        ru->info.id = id;
        ru->info.points = points;
        ru->info.badge_index = (int)badge - 1;
        s_count++;
      }
    }
    if (pass == 0 && active == 0)
      break;
  }
  offach_free_temp(w.buf);
  s_active = s_count;
  return s_count;

fail_read:
  if (!w.buf)
    rc = OFFACH_ERR_MEMORY;
fail:
  offach_free_temp(w.buf);
  offach_unload();
  return rc;
}

void offach_frame(offach_unlock_fn on_unlock)
{
  int i;
  for (i = 0; i < s_count; i++) {
    rule* ru = &s_rules[i];
    if (!ru->trigger)
      continue;
    if (rc_evaluate_trigger(ru->trigger, peek, NULL, NULL) == RC_TRIGGER_STATE_TRIGGERED) {
      ru->trigger = 0;          /* once is enough */
      s_active--;
      if (on_unlock)
        on_unlock(&ru->info);
    }
  }
}
