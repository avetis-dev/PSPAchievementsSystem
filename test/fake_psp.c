/*
 * fake_psp: plays "usbhostfs_pc + PSP" for the bridge, on 127.0.0.1:10004,
 * running the real agent.c over a fake 64 MB PSP memory.
 *
 * Memory it fakes (RA addresses):
 *   0x00800000 u8   frame counter (changes every frame)
 *   0x00800010 u32  0x11223344
 *   0x00900000 u32  pointer = PSP address 0x08A00010
 *   0x00A00014 u32  0xDEADBEEF   (pointer target + 4)
 */
#include "../src/agent.h"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#include <fcntl.h>

#define MEM_LIMIT 0x04000000u

static uint8_t* g_mem;
static int g_sock = -1;

int agent_mem_read(uint32_t ra, uint8_t* dst, uint32_t n)
{
  if (n == 0 || ra >= MEM_LIMIT || n > MEM_LIMIT - ra)
    return 0;
  memcpy(dst, g_mem + ra, n);
  return 1;
}

int agent_send(const char tag[4], const void* payload, uint32_t len)
{
  uint8_t hdr[8];
  memcpy(hdr, tag, 4);
  hdr[4] = (uint8_t)len; hdr[5] = (uint8_t)(len >> 8); hdr[6] = (uint8_t)(len >> 16); hdr[7] = (uint8_t)(len >> 24);
  if (send(g_sock, hdr, 8, MSG_NOSIGNAL) != 8) return -1;
  if (len && send(g_sock, payload, len, MSG_NOSIGNAL) != (ssize_t)len) return -1;
  return (int)len;
}

void agent_on_unlock(uint32_t id, uint32_t points, const char* title, const char* desc)
{
  fprintf(stderr, "[fake psp] NOTICE: unlocked %u (+%u): %s | %s | badge: %s\n", (unsigned)id, (unsigned)points,
          title, desc, agent_badge(id) ? "yes" : "no");
}

/* SETR: the set is on the computer; a real PSP copies it from host0:/sets */
void agent_on_set_ready(const char* hash)
{
  fprintf(stderr, "[fake psp] SET READY: %s\n", hash);
  agent_send("SETK", "fake", 4);
}

static uint32_t now_us(void)
{
  struct timeval tv;
  gettimeofday(&tv, NULL);
  return (uint32_t)(tv.tv_sec * 1000000u + tv.tv_usec);
}

static void put32(uint32_t ra, uint32_t v) { memcpy(g_mem + ra, &v, 4); }

int main(int argc, char** argv)
{
  int srv, one = 1, seconds = argc > 1 ? atoi(argv[1]) : 6;
  struct sockaddr_in a;
  uint32_t frame = 0, t_end, last_hello = 0;
  uint8_t buf[4096];
  const char* hello = "RA-Agent 0.3-fake\nUCUS98744\na8703172016952d001c5a4ef61a14625\nLittleBigPlanet (fake)\n1.00";

  g_mem = calloc(1, MEM_LIMIT);
  put32(0x00800010, 0x11223344);
  put32(0x00900000, 0x08A00010);
  put32(0x00A00014, 0xDEADBEEF);
  { uint32_t ra; for (ra = 0x01000000; ra < 0x01004000; ra += 4) put32(ra, ra); } /* BIG test pattern */

  srv = socket(AF_INET, SOCK_STREAM, 0);
  setsockopt(srv, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
  memset(&a, 0, sizeof(a));
  a.sin_family = AF_INET;
  a.sin_port = htons(10004);
  a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  if (bind(srv, (struct sockaddr*)&a, sizeof(a)) < 0 || listen(srv, 1) < 0) { perror("bind"); return 1; }
  g_sock = accept(srv, NULL, NULL);
  fcntl(g_sock, F_SETFL, O_NONBLOCK);
  fprintf(stderr, "[fake psp] bridge connected\n");

  agent_reset();
  t_end = now_us() + (uint32_t)seconds * 1000000u;
  while ((int32_t)(now_us() - t_end) < 0) {
    ssize_t n;
    while ((n = recv(g_sock, buf, sizeof(buf), 0)) > 0)
      agent_rx(buf, (int)n);

    if (!agent_streaming()) {
      if (now_us() - last_hello > 2000000u) {
        agent_send("HELO", hello, (uint32_t)strlen(hello));
        last_hello = now_us();
      }
      usleep(20000);
      continue;
    }
    frame++;
    g_mem[0x00800000] = (uint8_t)frame;
    agent_capture(frame, now_us, 0);
    agent_send_captured();
    usleep(16667);
  }
  fprintf(stderr, "[fake psp] done: %u frames, watch list %u entries / %u nodes, unlocks seen %u (last id %u)\n",
          frame, (unsigned)agent_watch_count(), (unsigned)agent_node_count(),
          (unsigned)agent_unlocks(), (unsigned)agent_last_unlock_id());
  return agent_unlocks() == 1 ? 0 : 2;
}
