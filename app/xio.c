#define XIO_C
#include "xio.h"

#include <pspkernel.h>

/* ---- memory: first fit in one block, 16-byte steps ---- */

typedef struct { uint32_t size, used, pad[2]; } chunk;     /* size with this header */
static uint8_t *s_heap, *s_end;
static volatile int s_lock;

static void lock(void) {
  for (;;) {
    int i = sceKernelCpuSuspendIntr();
    int was = s_lock;
    s_lock = 1;
    sceKernelCpuResumeIntr(i);
    if (!was) return;
    sceKernelDelayThread(100);
  }
}
static void unlock(void) { s_lock = 0; }

void x_heap(void* block, uint32_t size) {
  s_lock = 0;
  s_heap = block;
  s_end = s_heap + (size & ~15u);
  if (block) *(chunk*)s_heap = (chunk){ size & ~15u, 0, { 0 } };
}

void* x_malloc(size_t n) {
  if (!s_heap || n > 0x2000000) return NULL;
  uint32_t want = ((uint32_t)n + 15 + sizeof(chunk)) & ~15u;
  void* p = NULL;
  lock();
  for (uint8_t* a = s_heap; a < s_end;) {
    chunk* c = (chunk*)a;
    if (!c->used) {
      while (a + c->size < s_end && !((chunk*)(a + c->size))->used) c->size += ((chunk*)(a + c->size))->size;
      if (c->size >= want) {
        if (c->size - want >= 64) {
          *(chunk*)(a + want) = (chunk){ c->size - want, 0, { 0 } };
          c->size = want;
        }
        c->used = 1;
        p = c + 1;
        break;
      }
    }
    a += c->size;
  }
  unlock();
  return p;
}

void x_free(void* p) { if (p) ((chunk*)p - 1)->used = 0; }

void* x_calloc(size_t n, size_t s) {
  void* p = x_malloc(n * s);
  if (p) memset(p, 0, n * s);
  return p;
}

void* x_realloc(void* p, size_t n) {
  if (!p) return x_malloc(n);
  uint32_t have = ((chunk*)p - 1)->size - sizeof(chunk);
  if (have >= n) return p;
  void* q = x_malloc(n);
  if (q) { memcpy(q, p, have); x_free(p); }
  return q;
}

/* ---- files ---- */

#define BUF 4096
struct x_file { SceUID fd; int write; uint32_t at, have; uint8_t buf[BUF]; };   /* at: in buf */

x_file* x_fopen(const char* path, const char* mode) {
  int w = mode[0] == 'w';
  SceUID fd = sceIoOpen(path, w ? PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC : PSP_O_RDONLY, 0777);
  if (fd < 0) return NULL;
  x_file* f = x_malloc(sizeof(x_file));
  if (!f) { sceIoClose(fd); return NULL; }
  f->fd = fd;
  f->write = w;
  f->at = f->have = 0;
  return f;
}

int x_fclose(x_file* f) {
  int r = sceIoClose(f->fd);
  x_free(f);
  return r < 0 ? -1 : 0;
}

size_t x_fread(void* p, size_t s, size_t n, x_file* f) {
  uint8_t* d = p;
  size_t left = s * n;
  while (left) {
    if (f->at == f->have) {
      if (left >= BUF) {                              /* big pieces go straight through */
        int g = sceIoRead(f->fd, d, left);
        if (g <= 0) break;
        d += g;
        left -= g;
        continue;
      }
      int g = sceIoRead(f->fd, f->buf, BUF);
      f->at = f->have = 0;
      if (g <= 0) break;
      f->have = g;
    }
    uint32_t k = f->have - f->at < left ? f->have - f->at : left;
    memcpy(d, f->buf + f->at, k);
    f->at += k;
    d += k;
    left -= k;
  }
  return s ? (s * n - left) / s : 0;
}

size_t x_fwrite(const void* p, size_t s, size_t n, x_file* f) {
  int g = sceIoWrite(f->fd, p, s * n);
  return g > 0 && s ? g / s : 0;
}

int x_fseek(x_file* f, long off, int how) {
  if (how == SEEK_CUR) {
    if (off >= 0 && (uint32_t)off <= f->have - f->at) { f->at += off; return 0; }
    off -= f->have - f->at;
  }
  f->at = f->have = 0;
  return sceIoLseek32(f->fd, off, how == SEEK_SET ? PSP_SEEK_SET : how == SEEK_CUR ? PSP_SEEK_CUR : PSP_SEEK_END) < 0 ? -1 : 0;
}

long x_ftell(x_file* f) { return sceIoLseek32(f->fd, 0, PSP_SEEK_CUR) - (long)(f->have - f->at); }

char* x_fgets(char* s, int n, x_file* f) {
  int i = 0;
  char c;
  while (i < n - 1 && x_fread(&c, 1, 1, f) == 1) {
    s[i++] = c;
    if (c == '\n') break;
  }
  s[i] = 0;
  return i ? s : NULL;
}

int x_vsnprintf(char* out, size_t size, const char* fmt, va_list ap) {
  size_t n = 0;
#define PUT(c) do { if (n + 1 < size) out[n] = (c); n++; } while (0)
  for (; *fmt; fmt++) {
    if (*fmt != '%') { PUT(*fmt); continue; }
    int zero = 0, width = 0, prec = -1;
    fmt++;
    if (*fmt == '0') { zero = 1; fmt++; }
    while (*fmt >= '0' && *fmt <= '9') width = width * 10 + *fmt++ - '0';
    if (*fmt == '.') { prec = 0; fmt++; while (*fmt >= '0' && *fmt <= '9') prec = prec * 10 + *fmt++ - '0'; }
    if (*fmt == 's') {
      const char* s = va_arg(ap, const char*);
      for (int i = 0; s[i] && (prec < 0 || i < prec); i++) PUT(s[i]);
    } else if (*fmt == 'd' || *fmt == 'u' || *fmt == 'x') {
      char t[12];
      int i = 0, neg = 0;
      uint32_t v = va_arg(ap, uint32_t), b = *fmt == 'x' ? 16 : 10;
      if (*fmt == 'd' && (int32_t)v < 0) { neg = 1; v = -v; }
      do t[i++] = "0123456789abcdef"[v % b]; while (v /= b);
      if (neg) t[i++] = '-';
      for (int k = i; k < width; k++) PUT(zero ? '0' : ' ');
      while (i) PUT(t[--i]);
    } else if (*fmt == 'c') PUT(va_arg(ap, int));
    else if (*fmt == '%') PUT('%');
    else break;
  }
  if (size) out[n < size ? n : size - 1] = 0;
  return n;
}

int x_snprintf(char* out, size_t size, const char* fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  int n = x_vsnprintf(out, size, fmt, ap);
  va_end(ap);
  return n;
}

int x_fprintf(x_file* f, const char* fmt, ...) {
  char b[256];
  va_list ap;
  va_start(ap, fmt);
  int n = x_vsnprintf(b, sizeof(b), fmt, ap);
  va_end(ap);
  if (n > (int)sizeof(b) - 1) n = sizeof(b) - 1;
  return sceIoWrite(f->fd, b, n);
}

unsigned long x_strtoul(const char* s, char** end, int base) {
  unsigned long v = 0;
  while (*s == ' ') s++;
  while (*s >= '0' && *s <= '9') v = v * 10 + *s++ - '0';
  if (end) *end = (char*)s;
  return v;
}

int x_remove(const char* path) { return sceIoRemove(path); }
int x_mkdir(const char* path, int mode) { return sceIoMkdir(path, mode); }

int x_stat(const char* path, struct x_stat* st) {
  SceIoStat s;
  memset(&s, 0, sizeof(s));
  if (sceIoGetstat(path, &s) < 0) return -1;
  st->st_mode = FIO_S_ISDIR(s.st_mode) ? S_IFDIR : S_IFREG;
  return 0;
}

struct x_dir { SceUID fd; SceIoDirent e; struct x_dirent out; };

x_dir* x_opendir(const char* path) {
  SceUID fd = sceIoDopen(path);
  if (fd < 0) return NULL;
  x_dir* d = x_calloc(1, sizeof(x_dir));
  if (!d) { sceIoDclose(fd); return NULL; }
  d->fd = fd;
  return d;
}

struct x_dirent* x_readdir(x_dir* d) {
  memset(&d->e, 0, sizeof(d->e));
  if (sceIoDread(d->fd, &d->e) <= 0) return NULL;
  memcpy(d->out.d_name, d->e.d_name, 256);
  d->out.d_name[255] = 0;
  return &d->out;
}

int x_closedir(x_dir* d) {
  sceIoDclose(d->fd);
  x_free(d);
  return 0;
}
