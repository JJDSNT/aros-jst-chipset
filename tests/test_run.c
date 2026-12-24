/* chipset_run() must stop at the very clock at which stepping one by one sees the event. */
#include "chipset.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define RAM 0x80000u
static int failures;
#define CHECK(expr) do { if (!(expr)) { printf("FAIL %s:%d: %s\n", __func__, __LINE__, #expr); failures++; } } while (0)

static uint8_t memory[2][RAM];
static void changed(void *opaque, uint32_t address, uint32_t size) { (void)opaque; (void)address; (void)size; }
static void level(void *opaque, uint8_t ipl) { (void)opaque; (void)ipl; }

static Chipset *create(uint8_t *ram)
{
    struct ChipsetConfig config = {.profile = CHIPSET_PROFILE_RIGEL, .chip_ram = ram, .chip_ram_size = RAM,
        .dma_changed = changed, .set_ipl = level};
    return chipset_open(&config);
}

static void set(Chipset *chipset, uint32_t offset, uint16_t value)
{
    CHECK(chipset_write(chipset, chipset_state(chipset).time_cck, 0xdff000u + offset, 2, value) == CHIPSET_ACCESS_HANDLED);
}

static void put(uint8_t *ram, uint32_t offset, uint32_t value)
{
    for (int i = 0; i < 4; i++)
        ram[offset + (uint32_t)i] = (uint8_t)(value >> (24 - 8 * i));
}

/* The Copper raises its interrupt at three places in each picture. */
static Chipset *with_copper(uint8_t *ram)
{
    Chipset *chipset = create(ram);
    uint32_t at = 0x1000;
    for (uint32_t line = 60; line <= 200; line += 70, at += 8) {
        put(ram, at, line << 24 | (0x20u + line % 7u * 2u) << 16 | 0x1fffeu);
        put(ram, at + 4, 0x009c8010u);
    }
    put(ram, at, 0xfffffffeu);
    set(chipset, 0x80, 0);
    set(chipset, 0x82, 0x1000);
    set(chipset, 0x88, 0);
    set(chipset, 0x9a, 0xc010);
    set(chipset, 0x96, 0x8280);
    return chipset;
}

static uint16_t pending(Chipset *chipset)
{
    struct ChipsetState state = chipset_state(chipset);
    return state.intena & state.intreq & 0x3fffu;
}

static void test_exact(void)
{
    Chipset *run = with_copper(memory[0]), *step = with_copper(memory[1]);
    unsigned frames = 0, interrupts = 0;

    for (int i = 0; i < 14; i++) {
        uint32_t happened = chipset_run(run, UINT64_MAX, CHIPSET_RUN_FRAME | CHIPSET_RUN_INTERRUPT), seen = 0;
        while (seen == 0) {
            uint16_t before = pending(step);
            CHECK(chipset_sync(step, chipset_state(step).time_cck + 1));
            seen |= chipset_state(step).events & RIGEL_EVENT_FRAME_READY ? CHIPSET_RUN_FRAME : 0u;
            seen |= pending(step) & ~before ? CHIPSET_RUN_INTERRUPT : 0u;
        }
        CHECK(happened == seen);
        CHECK(chipset_state(run).time_cck == chipset_state(step).time_cck);
        frames += (happened & CHIPSET_RUN_FRAME) != 0;
        interrupts += (happened & CHIPSET_RUN_INTERRUPT) != 0;
        if (happened & CHIPSET_RUN_INTERRUPT) {
            set(run, 0x9c, 0x0010);
            set(step, 0x9c, 0x0010);
        }
    }
    CHECK(frames >= 3 && interrupts >= 9);
    chipset_close(run);
    chipset_close(step);
}

static void test_until(void)
{
    Chipset *chipset = with_copper(memory[0]);
    CHECK(chipset_run(chipset, 1234, 0) == 0 && chipset_state(chipset).time_cck == 1234);
    CHECK(chipset_run(chipset, 1000, CHIPSET_RUN_FRAME) == 0 && chipset_state(chipset).time_cck == 1234);
    CHECK(chipset_run(chipset, 1235, CHIPSET_RUN_FRAME) == 0 && chipset_state(chipset).time_cck == 1235);
    CHECK(chipset_run(chipset, 3u * 71051u, 0) == 0 && chipset_state(chipset).time_cck == 3u * 71051u);
    CHECK(chipset_clock_rate(chipset) == 3546895u);
    /* 312 lines of 227 clocks. Rigel makes a line more only in interlaced pictures. */
    chipset_run(chipset, UINT64_MAX, CHIPSET_RUN_FRAME);
    uint64_t begin = chipset_state(chipset).time_cck;
    chipset_run(chipset, UINT64_MAX, CHIPSET_RUN_FRAME);
    CHECK(chipset_state(chipset).time_cck - begin == 70824u);
    chipset_close(chipset);
    CHECK(chipset_run(NULL, 5, 0) == 0);
}

int main(void)
{
    test_exact();
    test_until();
    puts(failures ? "run: FAIL" : "run: PASS");
    return failures != 0;
}
