/*
 * ra_hash.h - RetroAchievements game hash for PSP, computed on the console.
 *
 * Must give exactly the same result as rcheevos rc_hash_psp():
 *   UMD / ISO : MD5( PSP_GAME/PARAM.SFO  +  PSP_GAME/SYSDIR/EBOOT.BIN )
 *   EBOOT.PBP : MD5( whole file )
 * Every hashed file is capped at the first 64 MB, like rcheevos does.
 */
#ifndef RA_HASH_H
#define RA_HASH_H

#include <stdint.h>

#define RA_HASH_OK          0
#define RA_HASH_ERR_OPEN   -1   /* file could not be opened  */
#define RA_HASH_ERR_READ   -2   /* read error while hashing  */
#define RA_HASH_ERR_FORMAT -3   /* file is not what we expected */

/* UMD disc or ISO: pass the two files as the console sees them,
 * normally "disc0:/PSP_GAME/PARAM.SFO" and "disc0:/PSP_GAME/SYSDIR/EBOOT.BIN". */
int ra_hash_disc(const char* param_sfo_path, const char* eboot_bin_path, char out_hash[33]);

/* PSN game or homebrew started from an EBOOT.PBP file. */
int ra_hash_pbp(const char* pbp_path, char out_hash[33]);

/* Reads a string value (e.g. "DISC_ID", "TITLE", "DISC_VERSION") from a PARAM.SFO.
 * Works for a standalone PARAM.SFO and for the one inside an EBOOT.PBP.
 * Returns RA_HASH_OK and fills out (always zero-terminated). */
int ra_sfo_read_string(const char* path, int is_pbp, const char* key, char* out, int out_size);

#endif /* RA_HASH_H */
