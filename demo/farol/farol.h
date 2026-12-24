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

/* scene.c, plain C. time in seconds from the beginning. */
void scene_prepare(void);
void scene_light(float time, UBYTE pixels[HEIGHT][WIDTH]);
void scene_colours(float time, UWORD colours[HEIGHT][16]);

/* tune.c. Puts the samples into Chip RAM and plays through registers. */
#define TUNE_RAM  0x40000
void tune_prepare(struct Chipset *chipset, UBYTE *ram);
void tune_frame(struct Chipset *chipset, float time);

#endif
