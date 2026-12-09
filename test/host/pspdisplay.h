/* Just enough of pspdisplay.h to draw the unlock card on a PC. */
#ifndef HOST_PSPDISPLAY_H
#define HOST_PSPDISPLAY_H
enum { PSP_DISPLAY_PIXEL_FORMAT_565 = 0, PSP_DISPLAY_PIXEL_FORMAT_5551, PSP_DISPLAY_PIXEL_FORMAT_4444, PSP_DISPLAY_PIXEL_FORMAT_8888 };
enum { PSP_DISPLAY_SETBUF_IMMEDIATE = 0, PSP_DISPLAY_SETBUF_NEXTFRAME };
int sceDisplayGetFrameBuf(void** top, int* bw, int* fmt, int sync);
#endif
