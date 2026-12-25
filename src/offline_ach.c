/*
 * offline_ach.c - see offline_ach.h. Portable: the PSP plugin and the PC test
 * (test/test_offline_ach.c) build the same file.
 */
#include <string.h>

#include "offline_ach.h"
#include "rc_runtime_types.h"
#include "rcheevos/rc_internal.h"

typedef struct rule {
  rc_trigger_t* trigger;
  offach_info info;
  volatile int fired;
} rule;

static rule* s_rules;
static int s_count;
static int s_active;
static void* s_arena;
static rc_memrefs_t* s_memrefs;    /* every address the rules read, once for all of them */
static uint32_t s_badges_offset;
static int s_unreadable, s_unreadable_error;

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
int offach_unreadable(int* first_error) { *first_error = s_unreadable_error; return s_unreadable; }

void offach_unload(void)
{
  if (s_arena)
    offach_free(s_arena);
  s_arena = 0;
  s_memrefs = 0;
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

/* Rules of one set read the same addresses and follow the same pointers over and
 * over. As in rcheevos' own client, all rules share one list of them: each value
 * is read once a frame, whatever the number of rules that use it. */

/* The size of a rule without its addresses (those go to the shared list), or <= 0.
 * Its new addresses are added to `shared`, whose lists grow with malloc. */
static int measure_rule(const char* memaddr, rc_memrefs_t* shared)
{
  rc_preparse_state_t* pre = (rc_preparse_state_t*)offach_alloc_temp(sizeof(*pre));
  const char* text = memaddr;
  rc_trigger_t* t;
  void* buf = 0;
  int size;

  if (!pre)
    return RC_OUT_OF_MEMORY;
  rc_init_preparse_state(pre);
  pre->parse.existing_memrefs = shared;
  t = RC_ALLOC(rc_trigger_t, &pre->parse);
  rc_parse_trigger_internal(t, &text, &pre->parse);
  size = pre->parse.offset;
  if (size > 0) {
    buf = offach_alloc_temp((uint32_t)size + 8);
    if (!buf)
      size = RC_OUT_OF_MEMORY;
  }
  if (size > 0) {
    uint32_t want = rc_memrefs_count_memrefs(shared) + rc_memrefs_count_memrefs(&pre->memrefs);
    uint32_t want_mod = rc_memrefs_count_modified_memrefs(shared) + rc_memrefs_count_modified_memrefs(&pre->memrefs);
    const rc_memref_list_t* l;
    const rc_modified_memref_list_t* m;
    uint32_t cap = 0, cap_mod = 0;
    rc_reset_parse_state(&pre->parse, buf);
    rc_preparse_reserve_memrefs(pre, shared);
    for (l = &shared->memrefs; l; l = l->next) cap += l->items ? l->capacity : 0;
    for (m = &shared->modified_memrefs; m; m = m->next) cap_mod += m->items ? m->capacity : 0;
    if (!pre->parse.memrefs || cap < want || cap_mod < want_mod) {
      size = RC_OUT_OF_MEMORY;          /* the lists could not grow */
    } else {
      text = memaddr;
      t = RC_ALLOC(rc_trigger_t, &pre->parse);
      rc_parse_trigger_internal(t, &text, &pre->parse);
      if (pre->parse.offset != size)
        size = RC_OUT_OF_MEMORY;
    }
  }
  rc_destroy_preparse_state(pre);
  offach_free_temp(buf);
  offach_free_temp(pre);
  return size;
}

/* The size alone: the shared list is only looked at. */
static int rule_size(const char* memaddr)
{
  rc_preparse_state_t* pre = (rc_preparse_state_t*)offach_alloc_temp(sizeof(*pre));
  rc_trigger_t* t;
  int size;
  uint32_t room, room_mod;
  if (!pre)
    return RC_OUT_OF_MEMORY;
  rc_init_preparse_state(pre);
  pre->parse.existing_memrefs = s_memrefs;
  t = RC_ALLOC(rc_trigger_t, &pre->parse);
  rc_parse_trigger_internal(t, &memaddr, &pre->parse);
  size = pre->parse.offset;
  room = (uint32_t)(s_memrefs->memrefs.capacity - s_memrefs->memrefs.count);
  room_mod = (uint32_t)(s_memrefs->modified_memrefs.capacity - s_memrefs->modified_memrefs.count);
  if (size > 0 && (rc_memrefs_count_memrefs(&pre->memrefs) > room ||
                   rc_memrefs_count_modified_memrefs(&pre->memrefs) > room_mod))
    size = RC_OUT_OF_MEMORY;              /* cannot happen: the first pass counted them */
  rc_destroy_preparse_state(pre);
  offach_free_temp(pre);
  return size;
}

/* Parses a rule into buf (size bytes, measured before); its addresses are taken
 * from, or added to, s_memrefs. */
static rc_trigger_t* parse_rule(void* buf, int size, const char* memaddr)
{
  rc_parse_state_t* parse = (rc_parse_state_t*)offach_alloc_temp(sizeof(*parse));
  rc_trigger_t* t;
  int got;
  if (!parse)
    return 0;
  rc_init_parse_state(parse, buf);
  parse->memrefs = s_memrefs;
  t = RC_ALLOC(rc_trigger_t, parse);
  rc_parse_trigger_internal(t, &memaddr, parse);
  t->has_memrefs = 0;
  got = parse->offset;
  rc_destroy_parse_state(parse);
  offach_free_temp(parse);
  return got == size ? t : 0;
}

#define ALIGN8(n) (((n) + 7) & ~7u)

static int __attribute__((noinline)) load_set(offach_read_fn read, void* ud, const uint32_t* skip, int n_skip,
                                              uint32_t* need_bytes)
{
  uint32_t count, records_bytes, pos, need, active, i, n_mem = 0, n_mod = 0;
  uint8_t head[OFFACH_HEADER];
  uint8_t* p = 0;
  uint8_t* arena_end = 0;
  rc_memrefs_t* shared;
  window w;
  int pass, rc = OFFACH_ERR_FILE;

  offach_unload();
  s_unreadable = s_unreadable_error = 0;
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

  shared = (rc_memrefs_t*)offach_alloc_temp(sizeof(*shared));
  if (!shared)
    return OFFACH_ERR_MEMORY;
  rc_memrefs_init(shared);
  if (!shared->memrefs.items || !shared->modified_memrefs.items) {
    rc = OFFACH_ERR_MEMORY;
    goto fail;
  }

  /* two passes over the records: first sizes, then the real thing */
  need = 0;
  active = 0;
  for (pass = 0; pass < 2; pass++) {
    pos = OFFACH_HEADER;
    if (pass == 1) {
      uint32_t table = ALIGN8(active * (uint32_t)sizeof(rule));
      uint32_t mem = ALIGN8(n_mem * (uint32_t)sizeof(rc_memref_t));
      uint32_t mod = ALIGN8(n_mod * (uint32_t)sizeof(rc_modified_memref_t));
      uint32_t refs = ALIGN8((uint32_t)sizeof(rc_memrefs_t));
      uint32_t total = table + refs + mem + mod + need;
      if (n_mem > 0xFFFF || n_mod > 0xFFFF)
        goto fail;
      rc_memrefs_destroy(shared);         /* only its size was needed */
      shared = 0;
      *need_bytes = total;
      s_arena = offach_alloc(total);
      if (!s_arena) {
        rc = OFFACH_ERR_MEMORY;
        goto fail;
      }
      p = (uint8_t*)s_arena;
      s_rules = (rule*)p;                 p += table;
      s_memrefs = (rc_memrefs_t*)p;       p += refs;
      memset(s_memrefs, 0, sizeof(*s_memrefs));
      s_memrefs->memrefs.items = (rc_memref_t*)p;                    p += mem;
      s_memrefs->memrefs.capacity = (uint16_t)n_mem;
      s_memrefs->modified_memrefs.items = (rc_modified_memref_t*)p;  p += mod;
      s_memrefs->modified_memrefs.capacity = (uint16_t)n_mod;
      arena_end = p + need;
    }
    for (i = 0; i < count; i++) {
      const uint8_t* r = window_get(&w, pos, 16);
      uint32_t id, tl, dl, ml, flags, points, badge, texts;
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
      texts = ALIGN8(tl + dl);

      if (pass == 0) {
        size = measure_rule(memaddr, shared);
        if (size == RC_OUT_OF_MEMORY) {
          rc = OFFACH_ERR_MEMORY;
          goto fail;
        }
        if (size <= 0) {        /* a rule this rcheevos cannot read: no card for it */
          if (!s_unreadable++)
            s_unreadable_error = size;
          continue;
        }
        need += ALIGN8((uint32_t)size) + texts;
        active++;
        n_mem = rc_memrefs_count_memrefs(shared);
        n_mod = rc_memrefs_count_modified_memrefs(shared);
      } else {
        rule* ru;
        size = rule_size(memaddr);
        if (size == RC_OUT_OF_MEMORY) {
          rc = OFFACH_ERR_MEMORY;
          goto fail;
        }
        if (size <= 0)
          continue;
        if ((uint32_t)s_count >= active || ALIGN8((uint32_t)size) + texts > (uint32_t)(arena_end - p))
          goto fail;
        ru = &s_rules[s_count];
        ru->trigger = parse_rule(p, size, memaddr);
        if (!ru->trigger) {
          rc = OFFACH_ERR_MEMORY;
          goto fail;
        }
        p += ALIGN8((uint32_t)size);
        memcpy(p, title, tl);
        ru->info.title = (const char*)p;
        memcpy(p + tl, desc, dl);
        ru->info.desc = (const char*)p + tl;
        p += texts;
        ru->info.id = id;
        ru->info.points = points;
        ru->info.badge_index = (int)badge - 1;
        ru->fired = 0;
        s_count++;
      }
    }
    if (pass == 0 && active == 0)
      break;
  }
  offach_free_temp(w.buf);
  if (shared)
    rc_memrefs_destroy(shared);
  s_active = s_count;
  return s_count;

fail_read:
  if (!w.buf)
    rc = OFFACH_ERR_MEMORY;
fail:
  offach_free_temp(w.buf);
  if (shared)
    rc_memrefs_destroy(shared);
  offach_unload();
  return rc;
}

/* A failed malloc inside rcheevos comes back as a rule it "cannot read", or as a
 * write through a null pointer. So a failed allocation never returns to it: the
 * allocator calls offach_out_of_memory() and the whole loading ends right here.
 * What it had allocated goes with the loading heap. */
static void* s_oom_jump[5];
static volatile int s_loading;

void offach_out_of_memory(void)
{
  if (s_loading) {
    s_loading = 0;
    __builtin_longjmp(s_oom_jump, 1);
  }
}

int offach_load(offach_read_fn read, void* ud, const uint32_t* skip, int n_skip, uint32_t* need_bytes)
{
  int rc;
  if (__builtin_setjmp(s_oom_jump)) {
    offach_unload();
    return OFFACH_ERR_MEMORY;
  }
  s_loading = 1;
  rc = load_set(read, ud, skip, n_skip, need_bytes);
  s_loading = 0;
  return rc;
}

void offach_update(void)
{
  if (s_active && s_memrefs)
    rc_update_memref_values(s_memrefs, peek, NULL);
}

int offach_check(int i)
{
  rule* ru;
  if (i >= s_count)
    return 0;
  ru = &s_rules[i];
  if (ru->trigger && rc_evaluate_trigger(ru->trigger, peek, NULL, NULL) == RC_TRIGGER_STATE_TRIGGERED) {
    ru->trigger = 0;            /* once is enough */
    ru->fired = 1;
  }
  return 1;
}

void offach_collect(offach_unlock_fn on_unlock)
{
  int i;
  for (i = 0; i < s_count; i++) {
    rule* ru = &s_rules[i];
    if (!ru->fired)
      continue;
    ru->fired = 0;
    s_active--;
    if (on_unlock)
      on_unlock(&ru->info);
  }
}

void offach_frame(offach_unlock_fn on_unlock)
{
  int i;
  offach_update();
  for (i = 0; offach_check(i); i++)
    ;
  offach_collect(on_unlock);
}
