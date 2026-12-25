#ifndef RLZ_H
#define RLZ_H
#include <stdint.h>
#define RLZ_WORK 3328
/* Unpacks Sony's RLZ. work: RLZ_WORK bytes. Returns the number of bytes, or -1. */
int rlz_unpack(const uint8_t* in, int in_size, uint8_t* out, int out_size, uint8_t* work);
#endif
