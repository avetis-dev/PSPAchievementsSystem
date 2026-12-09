/* Bitmap fonts for the banner (see tools/make_fonts.py). */
#ifndef FONT_DATA_H
#define FONT_DATA_H

#include <stdint.h>

typedef struct {
  uint8_t w, h;      /* bitmap size */
  int8_t  x, y;      /* bitmap offset from the pen (y from the top of the line) */
  uint8_t adv;       /* pen advance */
  uint16_t off;      /* byte offset of the 4-bit alpha bitmap */
} notice_glyph;

typedef struct {
  uint8_t line;               /* line height */
  const notice_glyph* glyphs; /* ASCII 32..126 */
  const uint8_t* bits;
} notice_font;

extern const notice_font font_label, font_title, font_desc;

#endif
