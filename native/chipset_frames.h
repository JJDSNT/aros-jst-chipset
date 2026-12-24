#ifndef CHIPSET_FRAMES_H
#define CHIPSET_FRAMES_H

#include <exec/tasks.h>
#include "chipset.h"

/* Private experiment: how pictures and sound leave the running program. m68kemu
 * only calls output(); who presents them, and how, is the receiver's business. */

/* What one video frame produced. Valid during the call only. */
struct ChipsetOutput {
    uint64_t time_cck;                  /* emulated time, in colour clocks */
    const struct ChipsetImage *frame;   /* NULL when nothing is displayed */
    const int16_t *sound;               /* pairs, left then right */
    uint32_t sound_frames;              /* the sound that ends at time_cck */
    const struct ChipsetSerialWord *serial; /* sent since the last output */
    uint32_t serial_words, serial_lost;     /* lost: since the program started */
};

struct ChipsetFrameSink {
    struct ChipsetFrameSink *next;  /* m68kemu's while registered */
    struct Task *task;              /* only programs this task runs */
    void *opaque;
    /* Samples a second, or 0 for no sound. Set when the program starts; output()
     * may change it to another rate, which applies from there on. */
    uint32_t sound_rate;
    /* Keys for the program, oldest first: raw codes, plus 0x80 when released.
     * output() may append some; m68kemu removes those the chipset has taken. */
    UBYTE keys[16];
    ULONG key_count;
    /* Runs on the task that executes 68k code, between two instructions, once
     * for each video frame. FALSE stops the program. */
    BOOL (*output)(void *opaque, const struct ChipsetOutput *output);
};

/* m68kemu.library's private vectors: 7 names the version, 8 takes a sink. */
#define CHIPSET_EXPERIMENT_VERSION 5u
#define CHIPSET_EXPERIMENT_MAGIC   0x43535005u

#endif
