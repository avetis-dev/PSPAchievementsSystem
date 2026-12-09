/*
 * ra_io.h - tiny file I/O layer so the same hashing code runs
 *           on a real PSP (sceIo*) and on a PC (POSIX) for testing.
 */
#ifndef RA_IO_H
#define RA_IO_H

#include <stdint.h>

typedef int ra_fd;

#ifdef RA_PSP
#include <pspiofilemgr.h>

static inline ra_fd ra_open_read(const char* path) { return sceIoOpen(path, PSP_O_RDONLY, 0); }
static inline int   ra_read(ra_fd fd, void* buf, int len) { return sceIoRead(fd, buf, len); }
static inline int   ra_seek(ra_fd fd, uint32_t pos) { return sceIoLseek32(fd, (int)pos, PSP_SEEK_SET); }
static inline void  ra_close(ra_fd fd) { sceIoClose(fd); }

#else
#include <fcntl.h>
#include <unistd.h>

static inline ra_fd ra_open_read(const char* path) { return open(path, O_RDONLY); }
static inline int   ra_read(ra_fd fd, void* buf, int len) { return (int)read(fd, buf, (size_t)len); }
static inline int   ra_seek(ra_fd fd, uint32_t pos) { return (int)lseek(fd, (off_t)pos, SEEK_SET); }
static inline void  ra_close(ra_fd fd) { close(fd); }

#endif

#endif /* RA_IO_H */
