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
  uint8_t b[4];
  (void)ud;
  if (num_bytes == 0 || num_bytes > 4 || !agent_mem_read(address, b, num_bytes))
    return 0;
  switch (num_bytes) {
    case 1: return b[0];
    case 2: return b[0] | b[1] << 8;
    case 3: return b[0] | b[1] << 8 | b[2] << 16;
    default: return rd32(b);
  }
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

int offach_load(const uint8_t* data, uint32_t len, const uint32_t* skip, int n_skip)
{
  uint32_t count, records_bytes, pos, need, active;
  uint32_t i;
  uint8_t* p = 0;
  int pass;

  offach_unload();
  if (len < OFFACH_HEADER || memcmp(data, "RAS1", 4) != 0)
    return -1;
  count = rd32(data + 4);
  records_bytes = rd32(data + 8);
  s_badges_offset = rd32(data + 12);
  if (count > 2000 || OFFACH_HEADER + records_bytes > len)
    return -1;

  /* two passes over the records: first sizes, then the real thing */
  need = 0;
  active = 0;
  for (pass = 0; pass < 2; pass++) {
    pos = OFFACH_HEADER;
    if (pass == 1) {
      uint32_t table = (active * (uint32_t)sizeof(rule) + 7) & ~7u;
      s_arena = offach_alloc(table + need);
      if (!s_arena)
        return -1;
      s_rules = (rule*)s_arena;
      p = (uint8_t*)s_arena + table;
    }
    for (i = 0; i < count; i++) {
      const uint8_t* r = data + pos;
      uint32_t id, tl, dl, ml;
      const char *title, *desc, *memaddr;
      int size;

      if (pos + 16 > OFFACH_HEADER + records_bytes)
        return pass ? (offach_unload(), -1) : -1;
      id = rd32(r);
      tl = rd16(r + 10); dl = rd16(r + 12); ml = rd16(r + 14);
      if (pos + 16 + tl + dl + ml > OFFACH_HEADER + records_bytes || !tl || !dl || !ml)
        return pass ? (offach_unload(), -1) : -1;
      title = (const char*)r + 16;
      desc = title + tl;
      memaddr = desc + dl;
      pos += 16 + tl + dl + ml;
      if (memaddr[ml - 1] != '\0' || title[tl - 1] != '\0' || desc[dl - 1] != '\0')
        return pass ? (offach_unload(), -1) : -1;

      if ((r[6] & OFFACH_FLAG_UNLOCKED) || skipped(id, skip, n_skip))
        continue;
      size = rc_trigger_size(memaddr);
      if (size <= 0)
        continue;               /* a rule this rcheevos cannot read: no card for it */
      size = (size + 7) & ~7;

      if (pass == 0) {
        need += (uint32_t)size + ((tl + dl + 7) & ~7u);
        active++;
      } else {
        rule* ru;
        if ((uint32_t)s_count >= active)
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
        ru->info.points = rd16(r + 4);
        ru->info.badge_index = (int)rd16(r + 8) - 1;
        s_count++;
      }
    }
    if (pass == 0 && active == 0)
      return 0;
  }
  s_active = s_count;
  return s_count;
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
