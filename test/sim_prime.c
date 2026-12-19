/* Replays the Gran Turismo false unlock (issue #9) with the rcheevos commit the
   xeRAbora client uses: a reset clears hits but keeps each address's previous value. */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "rc_runtime_types.h"
#include "rcheevos/rc_internal.h"

static unsigned X, Y, A, B, P;                 /* the watched values of one frame */
static uint32_t peek(uint32_t a, uint32_t n, void *ud) {
  (void)n; (void)ud;
  switch (a) { case 0x01027E6C: return X; case 0x01027E70: return Y; case 0x01017400: return A;
               case 0x01028340: return B; case 0x01D53248: return P; } return 0; }
static void frame(unsigned x, unsigned y, unsigned a, unsigned b, unsigned p) { X=x; Y=y; A=a; B=b; P=p; }
/* "Gold" as the client's report shows it: was >0 and now 0 (latched once), stable flags,
   reset while the base pointer was 0 */
static const char *GOLD = "0xX01027e6c=0_d0xX01027e6c>0.1._0xX01027e70=0_d0xX01027e70!=0.1."
                          "_0xX01017400=d0xX01017400_0xX01028340=d0xX01028340_R:d0xX01d53248=0";
static rc_trigger_t *t;
static int eval(void) { return rc_evaluate_trigger(t, peek, NULL, NULL) == RC_TRIGGER_STATE_TRIGGERED; }

static int run(const char *name, int prime, int legit) {
  static char buf[65536];
  int i, fired = 0;
  t = rc_parse_trigger(buf, GOLD, NULL, 0);
  for (i = 0; i < 5; i++) { frame(0x4160E2, 0x2D031E22, 0, 0, 0x8001234); fired |= eval(); }  /* end of the recording */
  rc_reset_trigger(t);                                 /* RAP1: the client's reset */
  if (prime) {                                         /* the fix: one frame of the new stream, then reset again */
    frame(0, 0, 0xFFFFFFFF, 0, 0x9D55438); eval();
    rc_reset_trigger(t);
  }
  for (i = 0; i < 120; i++) {                          /* live: the menu, nothing changes */
    frame(0, 0, 0xFFFFFFFF, 0, 0x9D55438);
    if (eval()) { fired = 1; printf("  %s: TRIGGERED on live frame %d\n", name, i + 1); break; }
  }
  if (legit && !fired) {                               /* then a real event: a time appears and is cleared */
    for (i = 0; i < 10; i++) { frame(5000, 7000, 0xFFFFFFFF, 0, 0x9D55438); fired |= eval(); }
    for (i = 0; i < 10 && !fired; i++) {
      frame(0, 0, 0xFFFFFFFF, 0, 0x9D55438);
      if (eval()) { fired = 1; printf("  %s: TRIGGERED by the real event\n", name); }
    }
  }
  if (!fired) printf("  %s: no unlock\n", name);
  return fired;
}

int main(void) {
  int a = run("replay -> live, as in 1.2.1      ", 0, 0);
  int b = run("replay -> live, with the fix      ", 1, 0);
  int c = run("with the fix, then a real event   ", 1, 1);
  int ok = a == 1 && b == 0 && c == 1;
  printf(ok ? "OK: the bug reproduces, the fix stops it, real unlocks still work\n" : "FAIL\n");
  return ok ? 0 : 1;
}
