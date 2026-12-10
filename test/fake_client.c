/*
 * fake_client: plays the xeRAbora client on UDP 127.0.0.1:18194.
 * Answers RAP1 / RAQ1 / RAG1 with a watch list made with xeRAbora's own
 * ra_watch.h, and feeds every RA15 packet to xeRAbora's REAL snapshot.c
 * (client/src/snapshot.c), then checks the values against fake_psp memory.
 * After 30 good snapshots it sends one RAU1 unlock notice.
 */
#include "protocol.h"
#include "snapshot.h"

#include <arpa/inet.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>

/* ---- stubs for what snapshot.c needs from the rest of the client ---- */
static unsigned char g_values[RA_SNAP_MAX_BYTES];
static int g_count, g_bytes, g_nodes, g_have_nodes, g_have_values;
unsigned char* watchlist_values(void) { return g_values; }
int watchlist_count(void) { return g_count; }
int watchlist_bytes(void) { return g_bytes; }
int watchlist_snapshot_bytes(void) { return g_bytes + g_nodes * RA_NODE_PAIR_BYTES; }
void watchlist_set_have_nodes(int h) { g_have_nodes = h; }
void watchlist_set_have_values(int h) { g_have_values = h; }
void diag_reset(void) {}
void log_info(const char* f, ...) { va_list a; va_start(a, f); fprintf(stderr, "[client log] "); vfprintf(stderr, f, a); fprintf(stderr, "\n"); va_end(a); }

/* ---- the watch list ---- */
static unsigned char g_file[32768];
static int g_big;
static int g_file_len;

static void build_big_list(void)
{
  /* 2000 direct 32-bit entries + 1 pointer node: 8000 + 8 bytes, 7 RA15 parts, 10 RAG1 chunks */
  struct ra_watch_file h = { RA_WATCH_MAGIC, RA_WATCH_VERSION, 2000, 8000 };
  struct ra_node_file nh = { RA_NODE_MAGIC, 1 };
  struct ra_node n = { RA_NODE_PACK(0, 0, 4, 0, 0), 0x00000010u, 1 }; /* entry0 value (0x01000000) + 0x10 */
  int at = 0, i;
  memcpy(g_file + at, &h, sizeof(h)); at += sizeof(h);
  for (i = 0; i < 2000; i++) {
    unsigned int e = RA_WATCH_PACK(0x01000000u + 4u * (unsigned)i, 4);
    memcpy(g_file + at, &e, 4); at += 4;
  }
  memcpy(g_file + at, &nh, sizeof(nh)); at += sizeof(nh);
  memcpy(g_file + at, &n, sizeof(n)); at += sizeof(n);
  g_file_len = at;
  g_count = 2000; g_bytes = 8000; g_nodes = 1;
}

static void build_list(void)
{
  struct ra_watch_file h = { RA_WATCH_MAGIC, RA_WATCH_VERSION, 3, 1 + 4 + 4 };
  unsigned int e[3] = {
    RA_WATCH_PACK(0x00800000, 1),   /* frame counter */
    RA_WATCH_PACK(0x00800010, 4),   /* 0x11223344 */
    RA_WATCH_PACK(0x00900000, 4),   /* pointer */
  };
  struct ra_node_file nh = { RA_NODE_MAGIC, 1 };
  /* RA address = pointer - 0x08000000 + 4, 32-bit read; parent = entry 2 */
  struct ra_node n = { RA_NODE_PACK(2, 0, 4, 0, 0), 0xF8000004u, 1 };
  struct ra_hash_file hh;
  int at = 0;

  hh.magic = RA_HASH_MAGIC;
  memcpy(hh.hash, "a8703172016952d001c5a4ef61a14625", 32);
  memcpy(g_file + at, &h, sizeof(h)); at += sizeof(h);
  memcpy(g_file + at, e, sizeof(e)); at += sizeof(e);
  memcpy(g_file + at, &nh, sizeof(nh)); at += sizeof(nh);
  memcpy(g_file + at, &n, sizeof(n)); at += sizeof(n);
  memcpy(g_file + at, &hh, sizeof(hh)); at += sizeof(hh);
  g_file_len = at;
  g_count = 3; g_bytes = 9; g_nodes = 1;
}

static void reply(int s, struct sockaddr_in* to, const char* msg, int len)
{
  char buf[1200];
  int n = len < 128 ? 128 : (len + 63) / 64 * 64; /* padding like the real client */
  memset(buf, 0, sizeof(buf));
  memcpy(buf, msg, (size_t)len);
  sendto(s, buf, (size_t)n, 0, (struct sockaddr*)to, sizeof(*to));
}

int main(int argc, char** argv)
{
  int s = socket(AF_INET, SOCK_DGRAM, 0), seconds = argc > 1 ? atoi(argv[1]) : 6;
  struct sockaddr_in a, from;
  socklen_t fl;
  char pkt[4096];
  int good = 0, bad = 0, sent_unlock = 0, waits = 0;
  unsigned last_frame = 0;
  struct timeval tv = { 1, 0 };
  time_t t_end = time(NULL) + seconds;

  g_big = getenv("BIG") != NULL;
  if (g_big) build_big_list(); else build_list();
  memset(&a, 0, sizeof(a));
  a.sin_family = AF_INET;
  a.sin_port = htons(18194);
  a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  bind(s, (struct sockaddr*)&a, sizeof(a));
  setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));

  while (time(NULL) < t_end) {
    int n;
    fl = sizeof(from);
    n = (int)recvfrom(s, pkt, sizeof(pkt) - 1, 0, (struct sockaddr*)&from, &fl);
    if (n <= 0) continue;
    pkt[n] = '\0';

    if (strncmp(pkt, "RAP1 ", 5) == 0) {
      reply(s, &from, "RAO1 OK xerabora/test", 21);
    } else if (strncmp(pkt, "RAQ1 ", 5) == 0) {
      char r[128];
      /* answer WAIT twice first, like a real identification */
      if (waits++ < 2) { reply(s, &from, "RAA1 WAIT", 9); continue; }
      n = snprintf(r, sizeof(r), "RAA1 OK %d %d 2 0 0 LittleBigPlanet", g_file_len,
                   (g_file_len + XERABORA_CHUNK - 1) / XERABORA_CHUNK);
      reply(s, &from, r, n);
    } else if (strncmp(pkt, "RAG1 ", 5) == 0) {
      char r[XERABORA_CHUNK + 64], hash[64];
      int idx, hdr, take;
      sscanf(pkt + 5, "%63s %d", hash, &idx);
      take = g_file_len - idx * XERABORA_CHUNK;
      if (take > XERABORA_CHUNK) take = XERABORA_CHUNK;
      hdr = snprintf(r, sizeof(r), "RAC1 %d %d ", idx, take);
      memcpy(r + hdr, g_file + idx * XERABORA_CHUNK, (size_t)take);
      reply(s, &from, r, hdr + take);
    } else if (strncmp(pkt, "RAD1 ", 5) == 0) {
      /* xeRAbora 2.5.0: the set as JSON, in 896-byte pieces, padded to 64 */
      static const char set[] =
        "{\"Success\":true,\"GameId\":1,\"Title\":\"LittleBigPlanet\",\"Sets\":[{\"Achievements\":["
        "{\"ID\":123456,\"Title\":\"Fake one\",\"Description\":\"from the fake client\",\"Points\":10,"
        "\"Flags\":3,\"MemAddr\":\"0xX1000000=0\",\"BadgeName\":\"00000\"},"
        "{\"ID\":101000001,\"Title\":\"Warning\",\"Description\":\"server notice\",\"Points\":0,"
        "\"Flags\":3,\"MemAddr\":\"0xX1000000=0\",\"BadgeName\":\"00000\"}]}]}";
      char r[1024], hash[64];
      int idx, hdr, take, total = (int)sizeof(set) - 1;
      sscanf(pkt + 5, "%63s %d", hash, &idx);
      take = total - idx * 896;
      if (take > 896) take = 896;
      if (take < 0) continue;
      hdr = snprintf(r, sizeof(r), "RAE1 %d %d %d ", idx, take, total);
      memcpy(r + hdr, set + idx * 896, (size_t)take);
      hdr += take;
      while (hdr % 64) r[hdr++] = 0;
      reply(s, &from, r, hdr);
    } else if (strncmp(pkt, "RA15", 4) == 0) {
      int complete = snapshot_feed(pkt, (size_t)n) == 1;
      if (complete && g_big) {
        int i, ok = g_have_nodes;
        unsigned v, pa, pv;
        for (i = 0; i < 2000 && ok; i++) {
          memcpy(&v, g_values + 4 * i, 4);
          ok = v == 0x01000000u + 4u * (unsigned)i;
        }
        memcpy(&pa, g_values + 8000, 4);
        memcpy(&pv, g_values + 8004, 4);
        ok = ok && pa == 0x01000010u && pv == 0x01000010u;
        if (ok) good++; else { bad++; fprintf(stderr, "[fake client] BAD big snapshot (i=%d)\n", i); }
        if (good == 30 && !sent_unlock) { reply(s, &from, "RAU1 123456 10", 14); sent_unlock = 1; }
      } else if (complete) {
        unsigned frame = g_values[0];
        unsigned v1, paddr, pval, ptr;
        memcpy(&v1, g_values + 1, 4);
        memcpy(&ptr, g_values + 5, 4);
        memcpy(&paddr, g_values + 9, 4);
        memcpy(&pval, g_values + 13, 4);
        if (v1 == 0x11223344 && ptr == 0x08A00010 && paddr == 0x00A00014 && pval == 0xDEADBEEF &&
            g_have_nodes && frame != last_frame) {
          good++;
        } else {
          bad++;
          fprintf(stderr, "[fake client] BAD snapshot: v1=%08X ptr=%08X node=(%08X,%08X) nodes=%d\n",
                  v1, ptr, paddr, pval, g_have_nodes);
        }
        last_frame = frame;
        if (good == 30 && !sent_unlock) {
          reply(s, &from, "RAU1 123456 10", 14);
          sent_unlock = 1;
        }
      }
    }
  }
  {
    const struct snapshot_stats* st = snapshot_stats();
    fprintf(stderr, "[fake client] snapshots OK: %d, bad: %d, torn: %u, gaps: %u, stale: %d\n",
            good, bad, st->torn, st->gaps, snapshot_stale());
  }
  return (good > 50 && bad == 0) ? 0 : 1;
}
