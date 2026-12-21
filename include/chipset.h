#ifndef CHIPSET_H
#define CHIPSET_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <rigel/rigel_events.h>

/* Private experiment, not a proposed chipset.library ABI. All calls and hooks
 * run on one host thread; hooks must not reenter or destroy the context. */
typedef struct Chipset Chipset;

enum ChipsetProfile {
    CHIPSET_PROFILE_EXISTING = 0,
    CHIPSET_PROFILE_RIGEL = 1
};

enum ChipsetAccess {
    CHIPSET_ACCESS_UNMAPPED = 0,
    CHIPSET_ACCESS_HANDLED,
    CHIPSET_ACCESS_UNSUPPORTED,
    CHIPSET_ACCESS_ERROR
};

struct ChipsetConfig {
    enum ChipsetProfile profile;
    /* Borrowed byte array at guest address zero. The caller owns its lifetime.
     * This revision's ECS DMA window supports 512 KiB or 1 MiB here. */
    uint8_t *chip_ram;
    size_t chip_ram_size;
    void *opaque;
    /* Called after a DMA store, with the mapped guest address and byte count.
     * An execution engine must invalidate translations before resuming. */
    void (*dma_changed)(void *opaque, uint32_t address, uint32_t size);
    /* Current interrupt level, including deassertion. Delivery is host-owned.
     * Both hooks are mandatory for the explicit Rigel profile. */
    void (*set_ipl)(void *opaque, uint8_t level);
};

struct ChipsetState {
    uint64_t time_cck;
    uint64_t next_deadline_cck;
    uint32_t events; /* RIGEL_EVENT_* from the last sync/MMIO/reset operation */
    uint8_t ipl;
    bool memory_fault;
};

/* Zeroed configuration leaves all accesses for the existing backend. Explicit
 * Rigel selection fails with NULL on bad config/allocation, without fallback. */
Chipset *chipset_open(const struct ChipsetConfig *config);
void chipset_close(Chipset *chipset);
void chipset_reset(Chipset *chipset); /* preserves caller's RAM */
struct ChipsetState chipset_state(const Chipset *chipset);

/* Absolute colour clocks from reset, supplied by the host, not instructions.
 * Reject backward time or a delta > UINT32_MAX without advancing the core.
 * Hosts must honour deadlines for IRQ/event ordering; this is not a scheduler. */
bool chipset_sync(Chipset *chipset, uint64_t time_cck);

/* Synchronize before MMIO, using CPU-visible addresses and logical big-endian
 * values. An unhandled read preserves *value. Only UNMAPPED permits forwarding
 * to another backend; UNSUPPORTED/ERROR must be handled by the host. Ordinary
 * Chip RAM accesses remain the host's responsibility. */
enum ChipsetAccess chipset_read(Chipset *chipset, uint64_t time_cck,
    uint32_t address, uint8_t size, uint32_t *value);
enum ChipsetAccess chipset_write(Chipset *chipset, uint64_t time_cck,
    uint32_t address, uint8_t size, uint32_t value);

#endif
