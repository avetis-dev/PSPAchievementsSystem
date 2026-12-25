/* A plugin in the XMB has no C library behind it: memory comes from one block that exists only
 * while the screen is open, files go straight to the system. Included before everything else. */
#ifndef XIO_H
#define XIO_H

#include <dirent.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

void  x_heap(void* block, uint32_t size);
void* x_malloc(size_t n);
void* x_calloc(size_t n, size_t s);
void* x_realloc(void* p, size_t n);
void  x_free(void* p);

typedef struct x_file x_file;
x_file* x_fopen(const char* path, const char* mode);
int    x_fclose(x_file* f);
size_t x_fread(void* p, size_t s, size_t n, x_file* f);
size_t x_fwrite(const void* p, size_t s, size_t n, x_file* f);
int    x_fseek(x_file* f, long off, int how);
long   x_ftell(x_file* f);
char*  x_fgets(char* s, int n, x_file* f);
int    x_fprintf(x_file* f, const char* fmt, ...);
int    x_snprintf(char* out, size_t size, const char* fmt, ...);   /* %s %d %u %c %x, width, 0, .precision */
int    x_vsnprintf(char* out, size_t size, const char* fmt, va_list ap);
unsigned long x_strtoul(const char* s, char** end, int base);      /* decimal */
int    x_remove(const char* path);
int    x_mkdir(const char* path, int mode);

struct x_stat { unsigned st_mode; };
int    x_stat(const char* path, struct x_stat* st);
struct x_dirent { char d_name[256]; };
typedef struct x_dir x_dir;
x_dir* x_opendir(const char* path);
struct x_dirent* x_readdir(x_dir* d);
int    x_closedir(x_dir* d);

#ifndef XIO_C
#define malloc x_malloc
#define calloc x_calloc
#define realloc x_realloc
#define free x_free
#define FILE x_file
#define fopen x_fopen
#define fclose x_fclose
#define fread x_fread
#define fwrite x_fwrite
#define fseek x_fseek
#define ftell x_ftell
#define fgets x_fgets
#define fprintf x_fprintf
#define snprintf x_snprintf
#define strtoul x_strtoul
#define remove x_remove
#define mkdir x_mkdir
#define stat x_stat
#define DIR x_dir
#define dirent x_dirent
#define opendir x_opendir
#define readdir x_readdir
#define closedir x_closedir
#define setvbuf(a, b, c, d) ((void)0)
#endif

#endif
