/*
 * record.h - offline recording of snapshots (portable core).
 *
 * File (little-endian):
 *   header, REC_HEADER_BYTES:
 *     0  "RAR1"            4  u32 version (1)
 *     8  char hash[36]     44 char serial[16]
 *     60 u32 snap_bytes    64 u32 count   68 u32 bytes   72 u32 nodes
 *     76 u16 year, u8 month, day, hour, minute, second, pad (start time, PSP clock)
 *     84..95 reserved
 *   then the watch list blob: count u32 entries, nodes * 3 u32
 *   then records:
 *     0x01 KEY    u16 vdelta, snap_bytes raw values
 *     0x02 DELTA  u16 vdelta, u16 n, n * (u16 offset, u8 value)   (n = 0: same as before)
 *   vdelta = vblanks since the previous record (first record: 0).
 *   A file may end in the middle of a record (power off): readers stop there.
 *
 * Writes are double-buffered: the core fills one buffer while the platform
 * writes the other (on the PSP: a low-priority thread, open/append/close, so
 * a power-off loses at most the last few seconds).
 */
#ifndef RECORD_H
#define RECORD_H

#include <stdint.h>

#define REC_MAGIC        0x31524152u /* "RAR1" */
#define REC_VERSION      1
#define REC_HEADER_BYTES 96
#define REC_BUF_BYTES    (16 * 1024)
#define REC_KEY_EVERY    600         /* a full snapshot every ~10 s */
#define REC_FLUSH_US     (3 * 1000 * 1000)

typedef struct {
  uint16_t year;
  uint8_t month, day, hour, minute, second;
} rec_time;

/* ---- provided by the platform ---- */
void* rec_alloc(uint32_t size);
void  rec_free(void* p);
/* Write len bytes of buffer `which` (0/1) to the file; when done, call
 * rec_buffer_done(which). May do it later, from another thread. */
void  rec_write(int which, const uint8_t* data, uint32_t len);

/* ---- provided by the core ---- */
void rec_buffer_done(int which);

/* Starts a recording. blob = list entries then nodes. Returns 0 or a reason. */
const char* rec_start(const char* hash, const char* serial, const rec_time* t,
                      uint32_t snap_bytes, uint32_t count, uint32_t bytes, uint32_t nodes,
                      const uint8_t* blob, uint32_t blob_len, uint32_t now_us);

/* One snapshot. vdelta = vblanks since the previous call. */
void rec_frame(const uint8_t* values, uint32_t vdelta, uint32_t now_us);

/* Hands the filling buffer to the platform once REC_FLUSH_US has passed. */
void rec_tick(uint32_t now_us);

/* Stops taking frames. Then call rec_finish_step() until it returns 1 (all
 * written), then rec_release(). */
void rec_stop(void);
int  rec_finish_step(void);
int  rec_idle(void);
void rec_release(void);

int      rec_active(void);
uint32_t rec_frames(void);
uint32_t rec_dropped(void);
uint32_t rec_bytes_out(void);

#endif /* RECORD_H */
