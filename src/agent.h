/*
 * agent.h - the console side of the xeRAbora protocol, portable core.
 *
 * Talks to the Mac bridge over a byte stream (USB channel) in frames:
 *     tag[4]  length u32 (little-endian)  payload[length]
 *
 * PSP -> Mac                         Mac -> PSP
 *   HELO  text: agent, serial, hash,   WLHD  u32 count, bytes, nodes, total
 *         title, version (one/line)    WLCH  u32 offset, then data
 *   WLAK  u32 bytes received so far    STOP  forget the watch list
 *   WLOK  u32 count, bytes, nodes,     UNLK  u32 id, u32 points, text title
 *         snapshot bytes               PING  anything -> PONG same payload
 *   WLER  text reason
 *   SNAP  u32 seq, u32 read_us, u32 skipped, u32 nbytes, values
 *   PONG  echo of PING
 *
 * The watch list is the xeRAbora one (protocol/ra_watch.h): entries packed
 * as size<<28 | address, and pointer-chain nodes {w, offset, scale}.
 * A snapshot holds the direct values in list order, then one
 * (address, value) pair per node - exactly what the xeRAbora client expects.
 *
 * The platform supplies agent_mem_read() and agent_send().
 */
#ifndef AGENT_H
#define AGENT_H

#include <stdint.h>

#define AGENT_WATCH_MAX   4096   /* RA_WATCH_MAX */
#define AGENT_NODE_MAX    512    /* RA_NODE_MAX */
#define AGENT_SNAP_MAX    16384  /* direct values + 8 bytes per node */
#define AGENT_CHUNK_MAX   2048   /* largest WLCH payload we accept */

/* ---- provided by the platform ---- */

/* Copy n bytes of console memory at RetroAchievements address ra_addr.
 * Return 1 if the whole range is valid memory, 0 otherwise (dst untouched). */
int  agent_mem_read(uint32_t ra_addr, uint8_t* dst, uint32_t n);

/* Set by the platform for a PS1 game (POPS): pointers are PS1 addresses. */
extern int agent_ps1;

/* Send one frame to the Mac. Return < 0 if the link is down. */
int  agent_send(const char tag[4], const void* payload, uint32_t len);

/* An achievement was unlocked (UNLK from the Mac). title/desc may be "". */
void agent_on_unlock(uint32_t id, uint32_t points, const char* title, const char* desc);

/* The bridge put this game's achievement set on the computer
 * (host0:/sets/<hash>.set), for offline cards (SETR). */
void agent_on_set_ready(const char* hash);

/* 48x48 RGB888 badge of achievement id, if the Mac sent it; else 0. */
const uint8_t* agent_badge(uint32_t id);

/* ---- provided by the core ---- */

void agent_reset(void);

/* Feed bytes received from the Mac (any split). */
void agent_rx(const uint8_t* data, int len);

/* 1 once a complete, valid watch list is loaded. */
int  agent_streaming(void);

/* Read every watched value now into the snapshot buffer (fast, do it right
 * after vblank). seq: frame counter, clock_us: optional timer for statistics.
 * Returns 1 if a snapshot was captured, 0 when no list is loaded. */
int  agent_capture(uint32_t seq, uint32_t (*clock_us)(void), uint32_t skipped);

/* Send the captured snapshot as one SNAP frame. Returns agent_send() result. */
int  agent_send_captured(void);

/* ---- offline mode ---- */

/* The loaded list as stored on the memory stick: entries (count u32), then
 * nodes (3 u32 each). Valid while agent_streaming(). */
const uint32_t* agent_list_entries(void);
const uint32_t* agent_list_nodes(void);
uint32_t agent_list_bytes(void);

/* Loads a list from such a blob (cached from an earlier session).
 * Returns 0 on success, else a short reason. */
const char* agent_load_list(const uint8_t* blob, uint32_t count, uint32_t bytes, uint32_t nodes);

/* Values of the last captured snapshot (direct values + node pairs). */
const uint8_t* agent_captured_values(void);

/* Counters for the log. */
uint32_t agent_watch_count(void);
uint32_t agent_node_count(void);
uint32_t agent_snap_bytes(void);
uint32_t agent_unlocks(void);
uint32_t agent_last_unlock_id(void);

#endif /* AGENT_H */
