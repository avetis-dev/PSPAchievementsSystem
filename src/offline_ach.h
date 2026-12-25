/*
 * offline_ach.h - achievement checks on the PSP itself, for offline play.
 *
 * Only for the card: while the PSP records offline, it runs the set's rules
 * (rcheevos, the same library the xeRAbora client uses) on the same memory it
 * records, and shows "unlocked" the moment a rule fires. Nothing is sent to
 * RetroAchievements from here: the client unlocks officially when it replays
 * the recording at home.
 *
 * The set comes from the xeRAbora client (2.5.0+, command RAD1) through the
 * bridge, as a ".set" file kept on the memory stick, never published:
 *
 *   header  52 bytes: "RAS1", u32 count, u32 records_bytes, u32 badges_offset,
 *                     char hash[32], u32 created (unix time)
 *   records count x { u32 id, u16 points, u8 flags, u8 pad, u16 badge_index_plus1,
 *                     u16 title_len, u16 desc_len, u16 memaddr_len,
 *                     title\0 desc\0 memaddr\0 }      (lengths include the \0)
 *   badges  48x48 RGB888 each (6912 bytes), from badges_offset, by badge index
 *
 * flags bit 0: already unlocked on the player's profile (not checked here).
 * All numbers little-endian.
 */
#ifndef OFFLINE_ACH_H
#define OFFLINE_ACH_H

#include <stdint.h>

#define OFFACH_HEADER 52
#define OFFACH_BADGE_BYTES (48 * 48 * 3)
#define OFFACH_FLAG_UNLOCKED 1

typedef struct offach_info {
  uint32_t id;
  uint32_t points;
  int badge_index;          /* -1: no badge */
  const char* title;
  const char* desc;
} offach_info;

/* Supplied by the platform. offach_alloc: one block for all rules, kept until
 * offach_unload(). The temp pair is only used inside offach_load(), as are the
 * malloc/calloc/free that rcheevos calls while it parses. */
void* offach_alloc(uint32_t size);
void  offach_free(void* p);
void* offach_alloc_temp(uint32_t size);
void  offach_free_temp(void* p);

/* The temp allocator calls this when it has no memory left: offach_load() then
 * returns OFFACH_ERR_MEMORY at once, without freeing its temp blocks. */
void offach_out_of_memory(void);

/* Reads n bytes at position pos of the .set file; returns how many it got. */
typedef int (*offach_read_fn)(void* ud, uint32_t pos, void* dst, uint32_t n);

#define OFFACH_ERR_FILE   -1
#define OFFACH_ERR_MEMORY -2

/* Loads the rules of a .set file, piece by piece (never the whole file).
 * skip: ids not to check (already shown offline), n_skip of them. need: the
 * size of the rules' block, once it is known. Returns the number of rules now
 * checked each frame, or OFFACH_ERR_*. */
int offach_load(offach_read_fn read, void* ud, const uint32_t* skip, int n_skip, uint32_t* need);

/* After offach_load(): rules left out because rcheevos could not read them, and
 * its error code for the first of them. */
int offach_unreadable(int* first_error);

/* Badges start here in the file (from the header). */
uint32_t offach_badges_offset(void);

/* Runs every rule once on the current memory (call once per frame, after the
 * frame's memory is final). For each rule that fires: on_unlock(info). */
typedef void (*offach_unlock_fn)(const offach_info* info);
void offach_frame(offach_unlock_fn on_unlock);

/* The same in three parts, so that only the first has to happen at once:
 *   offach_update()   reads every address (the frame's values)
 *   offach_check(i)   rule i on those values; 0 when i is past the last rule.
 *                     Any thread, any pace, but done before the next update.
 *   offach_collect()  reports the rules that fired in the checks */
void offach_update(void);
int  offach_check(int i);
void offach_collect(offach_unlock_fn on_unlock);

/* Rules being checked right now. */
int offach_active(void);

/* Frees everything offach_load took. */
void offach_unload(void);

/* Supplied by the platform: the 1..4 byte little-endian value at an RA address,
 * 0 outside readable memory. Called thousands of times a frame: keep it fast. */
uint32_t agent_mem_peek(uint32_t ra_addr, uint32_t n);

#endif /* OFFLINE_ACH_H */
