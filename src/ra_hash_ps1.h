/*
 * ra_hash_ps1.h - RetroAchievements hash of a PS1 game packed as a PSP
 *                 EBOOT.PBP (PSISOIMG0000, one disc), computed on the console.
 *
 * Must give exactly the same result as rcheevos rc_hash_psx() on the disc:
 *   MD5( boot executable name  +  boot executable contents )
 * where the name comes from BOOT= in SYSTEM.CNF (or is PSX.EXE), and the
 * contents are the PS-X EXE header plus its text size (capped at 64 MB).
 *
 * The disc image inside the PBP is stored in blocks of 16 raw sectors
 * (16 x 2352 bytes), each block deflated (raw deflate) unless stored as is.
 */
#ifndef RA_HASH_PS1_H
#define RA_HASH_PS1_H

#include <stdint.h>

#define RA_PS1_BLOCK_BYTES (16u * 2352u)

/* Two block buffers: the compressed block and the decompressed one. */
#define RA_PS1_WORK_BYTES (2u * RA_PS1_BLOCK_BYTES)

/* Raw deflate: returns the number of bytes written to dst, or < 0. */
typedef int (*ra_inflate_fn)(uint8_t* dst, uint32_t dst_size, const uint8_t* src, uint32_t src_size);

/* What happened, for the log (filled in on success and on most errors). */
typedef struct {
  char exe_name[64];     /* the boot executable, as hashed */
  char disc_id[16];      /* from the PSISOIMG header, e.g. "SCUS94228" */
  uint32_t exe_bytes;    /* bytes of the executable that were hashed */
  uint32_t text_addr;    /* PS-X EXE: where its code loads in PS1 memory */
  uint8_t text_head[32]; /* PS-X EXE: the first bytes of that code */
  int have_text;         /* text_addr and text_head are set */
  int step;              /* where an error stopped, 0 when it did not */
} ra_ps1_info;

/* Optional: called with each step, for a log. NULL for none. */
typedef void (*ra_ps1_log_fn)(const char* line);
void ra_hash_ps1_set_log(ra_ps1_log_fn fn);

/* work: RA_PS1_WORK_BYTES, 4-byte aligned. Returns RA_HASH_OK (0) or < 0
 * (the RA_HASH_ERR_* codes of ra_hash.h). */
int ra_hash_ps1_pbp(const char* pbp_path, ra_inflate_fn inflate, uint8_t* work,
                    char out_hash[33], ra_ps1_info* info);

#endif /* RA_HASH_PS1_H */
