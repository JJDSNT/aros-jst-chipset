#ifndef FAROL_H
#define FAROL_H

#include <libraries/chipset.h>

#define WIDTH   320
#define HEIGHT  256
#define PLANES  4
#define HORIZON 156

/* Light is a level from 0 to LEVELS - 1 for each pixel; the colours it means are chosen
 * for each line. DARK is what stands before the light. */
#define LEVELS  15
#define DARK    15

/* Half a turn of the lamp and a bar of the tune take the same time. The beam points at us
 * when a bar begins, and in that light one scene becomes the next. */
#define BAR     4.8f
#define FOG_AT     8        /* bars */
#define STORM_AT   15
#define SIGNAL_AT  23
#define DAWN_AT    31
#define END_AT     40

/* script.c, plain C as are the scenes. time in seconds from the beginning. */
struct Picture {
    UBYTE pixels[HEIGHT][WIDTH];
    UWORD colours[HEIGHT][16];
    UWORD rain[8][HEIGHT];      /* a sprite's 16 pixels in each line */
    UWORD rain_x[8], rain_colour;
    BOOL raining;
};
void script_prepare(void);
void script_picture(float time, struct Picture *picture);

/* tune.c. Puts the samples into Chip RAM and plays through registers. */
#define TUNE_RAM  0x48000
void tune_prepare(struct Chipset *chipset, UBYTE *ram);
void tune_frame(struct Chipset *chipset, float time);

/* What both follow. */
float lightning(float time);            /* 0 to 1; time within the storm */
float lightning_last(float time);       /* seconds since the last one, or a large number */
float ship_lamp(float time);            /* 0 or 1; time within the signal */

#endif
