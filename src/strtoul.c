/*
 * strtoul.c - our own strtoul for rcheevos' rule parser.
 *
 * Without it the plugin gets the one in the PSP's kernel (sysclib). On a real PSP
 * no rule of a PS1 set could be read (RC_INVALID_OPERATOR for all of them), while
 * PSP sets were fine. What differs is the addresses: in PS1 sets they start with a
 * zero, like "0b4f10", which the kernel's version seems to take for a prefix. Plain C, tested in test/test_strtoul.c.
 */
#include <stddef.h>

static int digit(char c)
{
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'z') return c - 'a' + 10;
  if (c >= 'A' && c <= 'Z') return c - 'A' + 10;
  return 99;
}

unsigned long strtoul(const char* text, char** end, int base)
{
  const char* p = text;
  const char* last = text;       /* where the number ended; text = no number */
  unsigned long v = 0;
  int neg = 0, over = 0;

  while (*p == ' ' || (*p >= '\t' && *p <= '\r'))
    p++;
  if (*p == '+' || *p == '-')
    neg = *p++ == '-';
  if ((base == 0 || base == 16) && p[0] == '0' && (p[1] == 'x' || p[1] == 'X') && digit(p[2]) < 16) {
    p += 2;
    base = 16;
  } else if (base == 0) {
    base = *p == '0' ? 8 : 10;
  }
  for (; digit(*p) < base; last = ++p) {
    unsigned long d = (unsigned long)digit(*p);
    if (v > (~0ul - d) / (unsigned long)base)
      over = 1;
    v = v * (unsigned long)base + d;
  }
  if (end)
    *end = (char*)last;
  return over ? ~0ul : neg ? 0ul - v : v;
}
