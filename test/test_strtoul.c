/* src/strtoul.c against the C library's. Build with -Dstrtoul=our_strtoul for src/strtoul.c. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
unsigned long our_strtoul(const char* s, char** end, int base);
static int bad;
static void check(const char* s, int base)
{
  char *e1, *e2;
  unsigned long a = strtoul(s, &e1, base), b = our_strtoul(s, &e2, base);
  if (a != b || e1 != e2) { bad++; printf("\"%s\" base %d: %lx/%d, must be %lx/%d\n", s, base, b, (int)(e2 - s), a, (int)(e1 - s)); }
}
int main(void)
{
  static const char* const fixed[] = { "0b4f10=1", "0B4F10_", "000004=7", "0", "0x", "0xg", "0x1f", "00", "08=5", "-5", "+7", "",
    " 12", "zz", "0b", "0b2", "ffffffff", "99999999999999999999999", "1.5.", "0d1234!=3" };
  static const char alphabet[] = "0000001234567889abcdefABCDEFxXbB=_. -+gz";
  char s[16];
  int i, k;
  for (i = 0; i < (int)(sizeof(fixed) / sizeof(*fixed)); i++) { check(fixed[i], 16); check(fixed[i], 10); }
  srand(1);
  for (i = 0; i < 2000000; i++) {
    int n = rand() % 12;
    for (k = 0; k < n; k++) s[k] = alphabet[rand() % (sizeof(alphabet) - 1)];
    s[n] = 0;
    check(s, rand() % 2 ? 16 : 10);
    if (bad > 10) break;
  }
  printf("strtoul: %s\n", bad ? "FAILED" : "same as the C library");
  return bad != 0;
}
