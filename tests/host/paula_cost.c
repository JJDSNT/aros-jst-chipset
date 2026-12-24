/* What Paula's samples cost, and whether leaving them out changes anything else.
 *
 * paula_cost digest quiet|ending|playing on|off   everything a program can see, as one number
 * paula_cost time   quiet|ending|playing on|off   microseconds of processor time a frame
 *
 * quiet: the channels never start. ending: they play for ten frames and stop. playing: all
 * four play through DMA with their interrupts on. "off" asks for no samples (rate 0). */
#include "chipset.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define RAM 0x80000u
static uint8_t ram[RAM];
static uint64_t seen = 14695981039346656037u, heard = 14695981039346656037u;
static unsigned long interrupts, samples, pictures;

static void mix(uint64_t *digest, uint64_t value) { *digest = (*digest ^ value) * 1099511628211u; }
static void changed(void *opaque, uint32_t address, uint32_t size) { (void)opaque; mix(&seen, address); mix(&seen, size); }
static void level(void *opaque, uint8_t ipl) { (void)opaque; mix(&seen, ipl); }

static void set(Chipset *chipset, uint32_t offset, uint16_t value)
{
    if (chipset_write(chipset, chipset_state(chipset).time_cck, 0xdff000u + offset, 2, value) != CHIPSET_ACCESS_HANDLED)
        exit(1);
}

int main(int argc, char **argv)
{
    if (argc != 4)
        return 20;
    int timed = !strcmp(argv[1], "time"), quiet = !strcmp(argv[2], "quiet"), ending = !strcmp(argv[2], "ending");
    int on = !strcmp(argv[3], "on"), frames = timed ? 500 : 300;
    struct ChipsetConfig config = {.profile = CHIPSET_PROFILE_RIGEL, .chip_ram = ram, .chip_ram_size = RAM,
        .dma_changed = changed, .set_ipl = level};
    Chipset *chipset = chipset_open(&config);
    if (chipset == NULL || !chipset_sound_rate(chipset, on ? 44100 : 0))
        return 1;
    for (int i = 0; i < 0x2000; i++)
        ram[0x4000 + i] = (uint8_t)(i * 37 ^ i >> 3);
    for (uint32_t c = 0; !quiet && c < 4; c++) {
        set(chipset, 0xa0 + 16 * c, 0);
        set(chipset, 0xa2 + 16 * c, (uint16_t)(0x4000 + 0x400 * c));
        set(chipset, 0xa4 + 16 * c, (uint16_t)(100 + 61 * c));
        set(chipset, 0xa6 + 16 * c, (uint16_t)(160 + 73 * c));
        set(chipset, 0xa8 + 16 * c, (uint16_t)(64 - 9 * c));
    }
    /* A picture that Paula's DMA could disturb: four planes over the sound data, and colours. */
    static const uint16_t display[][2] = {{0x8e, 0x2c81}, {0x90, 0x2cc1}, {0x92, 0x38}, {0x94, 0xd0}, {0x100, 0x4200},
        {0x180, 0x123}, {0x182, 0xf80}, {0x184, 0x0f8}, {0x188, 0x80f}, {0x190, 0xfff}};
    for (unsigned i = 0; i < sizeof(display) / sizeof(display[0]); i++)
        set(chipset, display[i][0], display[i][1]);
    set(chipset, 0x9a, 0xc780);             /* the four channels' interrupts */
    set(chipset, 0x96, quiet ? 0x8300 : 0x830f);

    static int16_t sound[2 * 8192];
    struct timespec from, to;
    clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &from);
    for (int frame = 0; frame < frames;) {
        uint32_t happened = chipset_run(chipset, UINT64_MAX, CHIPSET_RUN_FRAME | CHIPSET_RUN_INTERRUPT);
        struct ChipsetState state = chipset_state(chipset);
        if (!timed) {
            mix(&seen, state.time_cck);
            mix(&seen, state.intreq);
            mix(&seen, state.ipl);
        }
        if (happened & CHIPSET_RUN_INTERRUPT) {
            interrupts++;
            set(chipset, 0x9c, 0x0780);
        }
        if (happened & CHIPSET_RUN_FRAME) {
            struct ChipsetImage image;
            if (!timed && chipset_frame(chipset, &image))
                for (uint32_t y = 0; y < image.height; y++, pictures += y == 1)
                    for (uint32_t x = 0; x < image.width; x++)
                        mix(&seen, ((const uint32_t *)(const void *)((const uint8_t *)image.pixels + (size_t)y * image.pitch))[x]);
            uint32_t count = chipset_sound_read(chipset, sound, 8192);
            samples += count;
            for (uint32_t i = 0; !timed && i < 2 * count; i++)
                mix(&heard, (uint16_t)sound[i]);
            if (++frame == 10 && ending) {  /* as programs do; the last level stays in the converters */
                set(chipset, 0x9a, 0x0780);
                set(chipset, 0x96, 0x000f);
            }
        }
    }
    clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &to);
    if (timed)
        printf("%.1f\n", ((to.tv_sec - from.tv_sec) * 1e6 + (to.tv_nsec - from.tv_nsec) / 1e3) / frames);
    else
        printf("chipset %016llx sound %016llx interrupts %lu samples %lu pictures %lu\n", (unsigned long long)seen,
            (unsigned long long)heard, interrupts, samples, pictures);
    chipset_close(chipset);
    return 0;
}
