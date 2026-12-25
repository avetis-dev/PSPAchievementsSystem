/*
 * notice.h - "Achievement unlocked" card drawn over the game.
 *
 * Drawn into the frame buffer the PSP is showing, once per vblank, for about
 * 4 seconds. Every pixel of the card is computed from the card's own colours
 * (no blending with the game), so drawing twice into the same buffer looks
 * the same as drawing once: no flicker with 30 fps games.
 */
#ifndef NOTICE_H
#define NOTICE_H

#include <stdint.h>

/* Queue a card. title/desc: UTF-8 (shown as ASCII). id: achievement id, used
 * to find its badge picture (see agent_badge()). */
void notice_push(uint32_t id, uint32_t points, const char* title, const char* desc);

/* An achievement card with another top line, e.g. "UNLOCKED OFFLINE". */
void notice_push_label(uint32_t id, uint32_t points, const char* label, const char* title, const char* desc);

/* An information card (no points): e.g. "offline: recording". */
void notice_push_info(const char* label, const char* title, const char* desc);

/* Cards waiting or on screen. */
int notice_count(void);

/* Call right after vblank, every frame. */
void notice_draw(void);

/* Call from a sceDisplaySetFrameBuf hook, with the frame the game is about to
 * show: the card is drawn into it there, so it never blinks. */
void notice_on_frame(void* top, int bw, int fmt, int sync);

/* One log line about the last card (how it reached the screen), once. */
int notice_report(char* out, int n);

/* PS1 (POPS): call every millisecond or so while notice_active(). */
int notice_active(void);
void notice_poll(void);

/* Call right after the game waited for the GPU to finish drawing. */
void notice_after_gpu(void);

/* For games that never flip buffers: vblanks since the game last showed a
 * frame through the hook, where the card sits, and drawing it into a buffer. */
int notice_hook_age(void);
void notice_card_rect(int* x, int* y, int* w, int* h);
void notice_put_into(void* top, int bw, int fmt);

/* The card's visible columns in row y (0..card height-1), and keeping a copy
 * of the card current (time bar) in another buffer. */
int notice_card_span(int y, int* x0, int* x1);
void notice_refresh_into(void* top, int bw, int fmt);

/* Supplied by the platform: 48x48 RGB888 badge for this achievement, or 0. */
const uint8_t* notice_badge(uint32_t id);

/* Supplied by the platform: memory for the pre-rendered card while it shows. */
void* notice_alloc(uint32_t size);
void  notice_free(void* p);

#define NOTICE_BADGE_SIZE 48

#endif /* NOTICE_H */
