/* What a CPU did to the chipset, recorded in Rigel's own harness and replayed
 * through chipset.h. All numbers in the recorder's byte order. */
#ifndef CHIPSET_REPLAY_TRACE_H
#define CHIPSET_REPLAY_TRACE_H
#include <stdint.h>

#define REPLAY_MAGIC 0x31525043u
enum ReplayKind {
    REPLAY_READ = 1,    /* registers; value is what the recorded machine read */
    REPLAY_WRITE,       /* registers */
    REPLAY_RAM,         /* the CPU wrote Chip RAM */
    REPLAY_DISK         /* disk DMA wrote Chip RAM: there is no disk in a replay */
};
struct ReplayHeader { uint32_t magic, chip_ram_size, events, instructions, frames, unused[3]; };
struct ReplayEvent { uint32_t time_cck, address; uint8_t kind, size; uint16_t unused; uint32_t value; };
/* Events, then one byte for each instruction: how many colour clocks it took. */
#endif
