#ifndef FONTS_H
#define FONTS_H
#include <stdint.h>
typedef struct { uint16_t code; uint8_t w, h; int8_t x, y; uint8_t adv; uint32_t off; } glyph_t;   /* x, y: from the pen on the baseline */
typedef struct { int n; const glyph_t* g; const uint8_t* bits; } font_t;                         /* sorted by code */
extern const font_t font_small, font_mid, font_big;
extern const uint8_t cup_mask[64 * 64];
#endif
