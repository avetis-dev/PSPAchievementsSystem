/*
 * agent.c - see agent.h
 */
#include "agent.h"

int agent_ps1;

#include <string.h>

/* ---- watch list (from xeRAbora protocol/ra_watch.h) ---- */
#define WATCH_ADDR(e)   ((e) & 0x0FFFFFFFu)
#define WATCH_SIZE(e)   ((e) >> 28)
#define NODE_PARENT(w)    ((w) & 0x0FFFu)
#define NODE_FROM_NODE(w) (((w) >> 12) & 1u)
#define NODE_SIZE(w)      (((w) >> 13) & 7u)
#define NODE_SHIFT(w)     (((w) >> 16) & 31u)
#define NODE_WIDTH(w)     (((w) >> 21) & 63u)

struct node { uint32_t w, offset, scale; };

static uint32_t s_watch[AGENT_WATCH_MAX];
static uint16_t s_value_off[AGENT_WATCH_MAX];       /* where each entry's value sits in the snapshot */
static struct node s_nodes[AGENT_NODE_MAX];
static uint32_t s_node_val[AGENT_NODE_MAX];
static uint32_t s_count, s_bytes, s_node_count, s_snap_bytes;
static int s_ready;

/* incoming watch list transfer */
static uint32_t s_in_count, s_in_bytes, s_in_nodes, s_in_total, s_in_have;
static int s_in_active;

/* SNAP frame: 16-byte header + values */
static uint8_t s_snap[16 + AGENT_SNAP_MAX] __attribute__((aligned(64)));

/* receive state */
static uint8_t s_rx[8 + AGENT_CHUNK_MAX + 64];
static uint32_t s_rx_len;

static uint32_t s_unlocks, s_last_unlock;

#define BADGE_BYTES (48 * 48 * 3)
static uint8_t s_badge[BADGE_BYTES];
static uint32_t s_badge_id, s_badge_have;
static int s_badge_ok;

const uint8_t* agent_badge(uint32_t id)
{
  return (s_badge_ok && s_badge_id == id) ? s_badge : 0;
}

static void put32(uint8_t* p, uint32_t v)
{
  p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
}

static uint32_t get32(const uint8_t* p)
{
  return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static void send_text(const char tag[4], const char* text)
{
  agent_send(tag, text, (uint32_t)strlen(text));
}

static int s_captured;

void agent_reset(void)
{
  s_captured = 0;
  s_ready = 0;
  s_in_active = 0;
  s_count = s_bytes = s_node_count = s_snap_bytes = 0;
  s_rx_len = 0;
}

int agent_streaming(void) { return s_ready; }
uint32_t agent_watch_count(void) { return s_count; }
uint32_t agent_node_count(void) { return s_node_count; }
uint32_t agent_snap_bytes(void) { return s_snap_bytes; }
uint32_t agent_unlocks(void) { return s_unlocks; }
uint32_t agent_last_unlock_id(void) { return s_last_unlock; }

/* ---- offline mode ---- */

const uint32_t* agent_list_entries(void) { return s_watch; }
const uint32_t* agent_list_nodes(void) { return (const uint32_t*)s_nodes; }
uint32_t agent_list_bytes(void) { return s_count * 4 + s_node_count * 12; }
const uint8_t* agent_captured_values(void) { return s_snap + 16; }

static const char* finish_watch_list(void);

const char* agent_load_list(const uint8_t* blob, uint32_t count, uint32_t bytes, uint32_t nodes)
{
  const char* err;
  s_ready = 0;
  s_in_active = 0;
  if (count == 0 || count > AGENT_WATCH_MAX || nodes > AGENT_NODE_MAX)
    return "list too big";
  memcpy(s_watch, blob, count * 4);
  memcpy(s_nodes, blob + count * 4, nodes * 12);
  s_in_count = count;
  s_in_bytes = bytes;
  s_in_nodes = nodes;
  err = finish_watch_list();
  return err;
}

/* ---- watch list transfer ---- */

static const char* finish_watch_list(void)
{
  uint32_t i, off = 0;

  if (s_in_count == 0 || s_in_count > AGENT_WATCH_MAX)
    return "entry count out of range";
  if (s_in_nodes > AGENT_NODE_MAX)
    return "too many pointer nodes";

  for (i = 0; i < s_in_count; i++) {
    uint32_t n = WATCH_SIZE(s_watch[i]);
    if (n == 0)
      return "entry with size 0";
    s_value_off[i] = (uint16_t)off;
    off += n;
  }
  if (off != s_in_bytes)
    return "entry sizes do not add up to the byte count";
  if (off + s_in_nodes * 8 > AGENT_SNAP_MAX)
    return "snapshot too big";

  for (i = 0; i < s_in_nodes; i++) {
    uint32_t p = NODE_PARENT(s_nodes[i].w);
    if (NODE_FROM_NODE(s_nodes[i].w) ? (p >= i) : (p >= s_in_count))
      return "pointer node with a bad parent";
  }

  s_count = s_in_count;
  s_bytes = s_in_bytes;
  s_node_count = s_in_nodes;
  s_snap_bytes = s_bytes + s_node_count * 8;
  s_ready = 1;
  return 0;
}

static void on_wlhd(const uint8_t* p, uint32_t len)
{
  s_ready = 0;
  s_in_active = 0;
  if (len < 16) {
    send_text("WLER", "bad WLHD");
    return;
  }
  s_in_count = get32(p);
  s_in_bytes = get32(p + 4);
  s_in_nodes = get32(p + 8);
  s_in_total = get32(p + 12);
  s_in_have = 0;

  if (s_in_count == 0 || s_in_count > AGENT_WATCH_MAX || s_in_nodes > AGENT_NODE_MAX ||
      s_in_total != s_in_count * 4 + s_in_nodes * 12) {
    send_text("WLER", "watch list too big for this agent");
    return;
  }
  s_in_active = 1;
  {
    uint8_t ack[4];
    put32(ack, 0);
    agent_send("WLAK", ack, 4);
  }
}

static void on_wlch(const uint8_t* p, uint32_t len)
{
  uint32_t off, n, i;
  uint8_t ack[4];

  if (!s_in_active || len < 4)
    return;
  off = get32(p);
  n = len - 4;
  if (off != s_in_have || off + n > s_in_total) {
    s_in_active = 0;
    send_text("WLER", "watch list chunk out of order");
    return;
  }

  /* bytes [0, count*4) go to entries, the rest to nodes (3 words each) */
  for (i = 0; i < n; i++) {
    uint32_t at = off + i;
    uint8_t b = p[4 + i];
    if (at < s_in_count * 4) {
      uint32_t* w = &s_watch[at / 4];
      uint32_t sh = (at % 4) * 8;
      *w = (*w & ~(0xFFu << sh)) | ((uint32_t)b << sh);
    } else {
      uint32_t k = at - s_in_count * 4;
      uint32_t* w = &((uint32_t*)&s_nodes[k / 12])[(k % 12) / 4];
      uint32_t sh = (k % 4) * 8;
      *w = (*w & ~(0xFFu << sh)) | ((uint32_t)b << sh);
    }
  }
  s_in_have += n;

  put32(ack, s_in_have);
  agent_send("WLAK", ack, 4);

  if (s_in_have == s_in_total) {
    const char* err = finish_watch_list();
    s_in_active = 0;
    if (err) {
      send_text("WLER", err);
    } else {
      uint8_t ok[16];
      put32(ok, s_count);
      put32(ok + 4, s_bytes);
      put32(ok + 8, s_node_count);
      put32(ok + 12, s_snap_bytes);
      agent_send("WLOK", ok, 16);
    }
  }
}

static void on_frame(const char* tag, const uint8_t* p, uint32_t len)
{
  if (memcmp(tag, "WLHD", 4) == 0) {
    on_wlhd(p, len);
  } else if (memcmp(tag, "WLCH", 4) == 0) {
    on_wlch(p, len);
  } else if (memcmp(tag, "STOP", 4) == 0) {
    s_ready = 0;
    s_in_active = 0;
  } else if (memcmp(tag, "BDGH", 4) == 0) {
    if (len >= 4) {
      s_badge_id = get32(p);
      s_badge_have = 0;
      s_badge_ok = 0;
    }
  } else if (memcmp(tag, "BDGD", 4) == 0) {
    if (len >= 4 && get32(p) == s_badge_have && s_badge_have + (len - 4) <= BADGE_BYTES) {
      memcpy(s_badge + s_badge_have, p + 4, len - 4);
      s_badge_have += len - 4;
      s_badge_ok = s_badge_have == BADGE_BYTES;
    }
  } else if (memcmp(tag, "UNLK", 4) == 0) {
    if (len >= 8) {
      /* payload: id, points, "title\0description" */
      char text[200];
      const char* desc;
      uint32_t n = len - 8 < sizeof(text) - 2 ? len - 8 : (uint32_t)sizeof(text) - 2;
      memcpy(text, p + 8, n);
      text[n] = '\0';
      text[n + 1] = '\0';
      desc = text + strlen(text) + 1;
      s_unlocks++;
      s_last_unlock = get32(p);
      agent_on_unlock(get32(p), get32(p + 4), text, desc);
    }
  } else if (memcmp(tag, "PING", 4) == 0) {
    agent_send("PONG", p, len);
  } else if (memcmp(tag, "SETR", 4) == 0) {
    char hash[33];
    uint32_t n = len < 32 ? len : 32;
    memcpy(hash, p, n);
    hash[n] = '\0';
    agent_on_set_ready(hash);
  }
}

void agent_rx(const uint8_t* data, int len)
{
  while (len > 0) {
    uint32_t space = (uint32_t)sizeof(s_rx) - s_rx_len;
    uint32_t take = (uint32_t)len < space ? (uint32_t)len : space;

    memcpy(s_rx + s_rx_len, data, take);
    s_rx_len += take;
    data += take;
    len -= (int)take;

    /* handle every complete frame in the buffer */
    for (;;) {
      uint32_t flen;

      if (s_rx_len < 8)
        break;
      flen = get32(s_rx + 4);
      if (flen > AGENT_CHUNK_MAX + 16) {
        s_rx_len = 0; /* garbage: drop everything and resync on the next frame */
        break;
      }
      if (s_rx_len < 8 + flen)
        break;
      on_frame((const char*)s_rx, s_rx + 8, flen);
      memmove(s_rx, s_rx + 8 + flen, s_rx_len - 8 - flen);
      s_rx_len -= 8 + flen;
    }
  }
}

/* ---- snapshots ---- */

int agent_capture(uint32_t seq, uint32_t (*clock_us)(void), uint32_t skipped)
{
  uint8_t* vals = s_snap + 16;
  uint32_t i, off, t0;

  if (!s_ready)
    return 0;

  t0 = clock_us ? clock_us() : 0;

  /* direct values, in list order; invalid memory reads as zeros */
  for (i = 0; i < s_count; i++) {
    uint32_t n = WATCH_SIZE(s_watch[i]);
    uint8_t* dst = vals + s_value_off[i];
    if (!agent_mem_read(WATCH_ADDR(s_watch[i]), dst, n))
      memset(dst, 0, n);
  }

  /* pointer chains: same rules as the reference PS2 agent (ee_core/src/ra.c) */
  off = s_bytes;
  for (i = 0; i < s_node_count; i++) {
    uint32_t w = s_nodes[i].w;
    uint32_t parent = NODE_PARENT(w);
    uint32_t size = NODE_SIZE(w);
    uint32_t width = NODE_WIDTH(w);
    uint32_t base, addr, v = 0;
    uint8_t b[4] = { 0, 0, 0, 0 };

    if (size != 1 && size != 2 && size != 4) {
      size = 0;
      base = 0;
    } else if (NODE_FROM_NODE(w)) {
      base = parent < i ? s_node_val[parent] : 0;
    } else {
      uint32_t psize = WATCH_SIZE(s_watch[parent]);
      const uint8_t* at = vals + s_value_off[parent];
      base = at[0];
      if (psize >= 2) base |= (uint32_t)at[1] << 8;
      if (psize >= 4) base |= ((uint32_t)at[2] << 16) | ((uint32_t)at[3] << 24);
    }

    base >>= NODE_SHIFT(w);
    if (width != 0 && width < 32)
      base &= (1u << width) - 1;

    addr = base * s_nodes[i].scale + s_nodes[i].offset;

    /* PSP: a game pointer is a real PSP address (0x08xxxxxx/0x09xxxxxx, or the
     * 0x48../0x88.. mirrors). PSP sets mask it with 0x1FFFFFF to get the RA
     * address, but the xeRAbora client drops that mask (on the PS2 it is a
     * no-op), so do it here: rcheevos then asks the client for exactly the
     * address we report. */
    if (agent_ps1) {
      /* PS1: a game pointer is 0x80xxxxxx (or 0xA0..); RAM repeats every 2 MB
       * up to 8 MB; the scratchpad 0x1F800000 is RA 0x200000. */
      if (addr & 0x80000000u) {
        uint32_t a = addr & 0x1FFFFFFFu;
        if (a < 0x00800000u)
          addr = a & 0x001FFFFFu;
        else if (a >= 0x1F800000u && a < 0x1F800400u)
          addr = 0x00200000u + (a - 0x1F800000u);
      }
    } else if (addr & 0x08000000u) {
      addr = (addr & 0x3FFFFFFFu) - 0x08000000u;
    }

    if (size == 0 || !agent_mem_read(addr, b, size)) {
      addr = 0;
    } else {
      v = (uint32_t)b[0] | ((uint32_t)b[1] << 8) | ((uint32_t)b[2] << 16) | ((uint32_t)b[3] << 24);
    }
    s_node_val[i] = v;

    put32(vals + off, addr);
    put32(vals + off + 4, v);
    off += 8;
  }

  put32(s_snap, seq);
  put32(s_snap + 4, clock_us ? clock_us() - t0 : 0);
  put32(s_snap + 8, skipped);
  put32(s_snap + 12, s_snap_bytes);
  s_captured = 1;
  return 1;
}

int agent_send_captured(void)
{
  if (!s_captured || !s_ready)
    return 0;
  s_captured = 0;
  return agent_send("SNAP", s_snap, 16 + s_snap_bytes);
}
