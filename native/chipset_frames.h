#ifndef CHIPSET_FRAMES_H
#define CHIPSET_FRAMES_H

#include <exec/tasks.h>
#include "chipset.h"

/* Private experiment: how completed frames leave the running program. m68kemu
 * only calls frame(); who presents them, and how, is the receiver's business. */
struct ChipsetFrameSink {
    struct ChipsetFrameSink *next;  /* m68kemu's while registered */
    struct Task *task;              /* only programs this task runs */
    void *opaque;
    /* Runs on the task that executes 68k code, between two instructions. The
     * pixels are valid during the call only. FALSE stops the program. */
    BOOL (*frame)(void *opaque, const struct ChipsetFrame *frame);
};

/* m68kemu.library's private vectors: 7 names the version, 8 takes a sink. */
#define CHIPSET_EXPERIMENT_VERSION 2u
#define CHIPSET_EXPERIMENT_MAGIC   0x43535002u

#endif
