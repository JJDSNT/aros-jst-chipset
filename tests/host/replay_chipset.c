/* Replays a record of record_harness.c through the chipset, without a CPU, and times it:
 * what the chipset alone costs for the same work. On Linux it is linked with the
 * adapter and Rigel; on AROS it is a native program that opens chipset.library.
 *
 * replay TRACE instructions|events|lines FIRST_FRAME [CHECK_FILE]
 *
 * "lines" steps only before register accesses and once a raster line. It is no way to run
 * a program, but shows what remains when synchronization costs next to nothing. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef __AROS__
#include "chipset_native.h"
static struct ChipsetConnection connection;
#define CALL(name) connection.provider->name
#else
#include <time.h>
#include "chipset.h"
#define CALL(name) chipset_##name
#endif
#include "chipset_trace.h"

enum Mode { INSTRUCTIONS, EVENTS, LINES };
static const char *const names[] = {"instructions", "events", "lines"};

static struct { uint64_t steps, quiet, registers, ram_writes, instructions; } count;
static Chipset *chipset;
static struct ChipsetState state;
static uint64_t now;
static enum Mode mode;
static FILE *check;
static uint32_t frame_number;
static uint8_t known_ipl;

static uint64_t ticks(void)
{
    uint32_t low, high;
    __asm__ volatile("rdtsc" : "=a"(low), "=d"(high));
    return (uint64_t)high << 32 | low;
}

static void changed(void *opaque, uint32_t address, uint32_t size) { (void)opaque; (void)address; (void)size; }

static void set_ipl(void *opaque, uint8_t level)
{
    (void)opaque;
    known_ipl = level;
}

static uint64_t hash(const void *data, size_t size, uint64_t value)
{
    for (const uint8_t *byte = data; size-- > 0; byte++)
        value = (value ^ *byte) * 1099511628211u;
    return value;
}

static void frame_done(void)
{
    static int16_t sound[2 * 4096];
    struct ChipsetImage frame;
    bool visible = CALL(frame)(chipset, &frame);
    uint32_t samples = CALL(sound_read)(chipset, sound, 4096);
    if (check != NULL) {
        uint64_t picture = 14695981039346656037u;
        for (uint32_t y = 0; visible && y < frame.height; y++)
            picture = hash((const uint8_t *)frame.pixels + (size_t)y * frame.pitch, frame.width * 4, picture);
        fprintf(check, "F %u %016llx %016llx %llu\n", (unsigned)frame_number, (unsigned long long)picture,
            (unsigned long long)hash(sound, samples * 4, 14695981039346656037u), (unsigned long long)now);
    }
    frame_number++;
}

static void take_state(void)
{
    state = CALL(state)(chipset);
    if (mode == LINES) {
        state.follow = false;
        state.next_deadline_cck = now - now % 227u + 227u;
    }
}

static void catch_up(uint64_t cpu)
{
    while (now < cpu) {
        uint8_t ipl = state.ipl;
        uint16_t requests = state.intreq;
        now = chipset_next_stop(&state, now, cpu);
        if (!CALL(sync)(chipset, now))
            exit(1);
        take_state();
        count.steps++;
        count.quiet += ipl == state.ipl && requests == state.intreq &&
            !(state.events & (RIGEL_EVENT_FRAME_READY | RIGEL_EVENT_BLIT_DONE));
        if (state.events & RIGEL_EVENT_FRAME_READY)
            frame_done();
    }
}

static int replay(const char *path, uint32_t first)
{
    struct ReplayHeader header;
    FILE *file = fopen(path, "rb");
    if (file == NULL || fread(&header, sizeof(header), 1, file) != 1 || header.magic != REPLAY_MAGIC)
        return 1;
    struct ReplayEvent *events = malloc(header.events * sizeof(*events));
    uint8_t *lengths = malloc(header.instructions), *ram = calloc(1, header.chip_ram_size);
    if (events == NULL || lengths == NULL || ram == NULL ||
        fread(events, sizeof(*events), header.events, file) != header.events ||
        fread(lengths, 1, header.instructions, file) != header.instructions)
        return 1;
    fclose(file);
    struct ChipsetConfig config = {.profile = CHIPSET_PROFILE_RIGEL, .chip_ram = ram, .chip_ram_size = header.chip_ram_size,
        .sync = mode == INSTRUCTIONS ? CHIPSET_SYNC_INSTRUCTIONS : CHIPSET_SYNC_EVENTS, .dma_changed = changed, .set_ipl = set_ipl};
    chipset = CALL(open)(&config);
    if (chipset == NULL || !CALL(sound_rate)(chipset, 44100))
        return 1;
    take_state();

    uint64_t started = 0, time = 0;
#ifndef __AROS__
    struct timespec from, to;
#endif
    uint32_t e = 0, last_ipl = 0;
    for (uint32_t i = 0; i < header.instructions; i++) {
        uint64_t end = time + lengths[i];
        for (; e < header.events && events[e].time_cck < end; e++) {
            const struct ReplayEvent *event = &events[e];
            uint32_t value = event->value;
            catch_up(event->time_cck);
            if (event->kind == REPLAY_RAM || event->kind == REPLAY_DISK) {
                count.ram_writes += event->kind == REPLAY_RAM;
                for (unsigned b = event->size; b-- > 0; value >>= 8)
                    ram[event->address + b] = (uint8_t)value;
                continue;
            }
            count.registers++;
            if ((event->address & 0xfff1feu) == 0xdff024u)
                continue;                   /* DSKLEN: its data comes from the record */
            enum ChipsetAccess result = event->kind == REPLAY_READ ?
                CALL(read)(chipset, now, event->address, event->size, &value) :
                CALL(write)(chipset, now, event->address, event->size, value);
            if (result != CHIPSET_ACCESS_HANDLED && result != CHIPSET_ACCESS_UNMAPPED)
                return 1;
            take_state();
        }
        if (chipset_must_sync(&state, end))
            catch_up(end);
        time = end;
        count.instructions++;
        if (check != NULL && known_ipl != last_ipl)
            fprintf(check, "I %u %u\n", (unsigned)i, (unsigned)(last_ipl = known_ipl));
        if (frame_number >= first && started == 0) {
            memset(&count, 0, sizeof(count));
#ifndef __AROS__
            clock_gettime(CLOCK_MONOTONIC_RAW, &from);
#endif
            started = ticks();
        }
    }
    uint64_t elapsed = ticks() - started;
    double frames = frame_number - first;
    printf("REPLAY %s: %.0f ticks a frame; %.0f steps, %.1f%% without effect; %.0f instructions, %.0f register accesses, %.0f writes to Chip RAM\n",
        names[mode], elapsed / frames, count.steps / frames, 100.0 * count.quiet / count.steps, count.instructions / frames,
        count.registers / frames, count.ram_writes / frames);
#ifndef __AROS__
    clock_gettime(CLOCK_MONOTONIC_RAW, &to);
    printf("CLOCK %.1f ticks a millisecond\n", elapsed / ((to.tv_sec - from.tv_sec) * 1e3 + (to.tv_nsec - from.tv_nsec) / 1e6));
#endif
    CALL(close)(chipset);
    return 0;
}

int main(int argc, char **argv)
{
    if (argc < 4)
        return 20;
    while (strcmp(names[mode], argv[2]) != 0)
        if (++mode > LINES)
            return 20;
    if (argc > 4)
        check = fopen(argv[4], "w");
#ifdef __AROS__
    if (chipset_native_connect(&connection, CHIPSET_PROFILE_RIGEL) != CHIPSET_CONNECT_ACTIVE)
        return 20;
#endif
    int result = replay(argv[1], (uint32_t)atoi(argv[3]));
#ifdef __AROS__
    chipset_native_disconnect(&connection);
#endif
    if (check != NULL)
        fclose(check);
    puts(result == 0 ? "REPLAY PASS" : "REPLAY FAIL");
    return result;
}
