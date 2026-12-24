/* A random program on a random processor must not be able to tell CHIPSET_SYNC_EVENTS
 * from CHIPSET_SYNC_INSTRUCTIONS when the host follows the rules in chipset.h. Rigel's
 * tests/test_event_stepping.c searches wider, on more chipsets; this one goes through
 * our own interface, with the helpers that m68kemu uses. */
#include "chipset.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define RAM 0x100000u
#define LIST 0x1000u
#define DATA 0x4000u

struct host {
    Chipset *chipset;
    struct ChipsetState state;
    uint8_t *ram, ipl;
    uint64_t now, cpu, random, seen, output, syncs, frames, interrupts, instructions;
};

static uint64_t mix(uint64_t hash, uint64_t value) { return (hash ^ value) * 1099511628211u ^ value >> 32; }
static void dma_changed(void *opaque, uint32_t address, uint32_t size) { (void)opaque; (void)address; (void)size; }
static void set_ipl(void *opaque, uint8_t level) { ((struct host *)opaque)->ipl = level; }

static uint32_t dice(struct host *host, uint32_t sides)
{
    host->random = host->random * 6364136223846793005u + 1442695040888963407u;
    return (uint32_t)((host->random >> 33) % sides);
}

static void frame_done(struct host *host)
{
    static int16_t sound[2 * 8192];
    struct ChipsetSerialWord words[64];
    struct ChipsetFrame frame;
    uint32_t count;

    if (chipset_frame(host->chipset, &frame))
        for (uint32_t y = 0; y < frame.height; y++)
            for (uint32_t x = 0; x < frame.width; x++)
                host->output = mix(host->output, frame.pixels[y * (frame.pitch / 4u) + x]);
    count = chipset_sound_read(host->chipset, sound, 8192);
    for (uint32_t i = 0; i < 2 * count; i++)
        host->output = mix(host->output, (uint16_t)sound[i]);
    count = chipset_serial_read(host->chipset, words, 64);
    for (uint32_t i = 0; i < count; i++)
        host->output = mix(mix(host->output, words[i].time_cck), words[i].word);
    host->frames++;
}

static void catch_up(struct host *host)
{
    while (host->now < host->cpu) {
        uint64_t next = chipset_next_stop(&host->state, host->now, host->cpu);
        if (!chipset_sync(host->chipset, next))
            exit(1);
        host->now = next;
        host->syncs++;
        host->state = chipset_state(host->chipset);
        if (host->state.events & RIGEL_EVENT_FRAME_READY)
            frame_done(host);
    }
}

static uint32_t get(struct host *host, uint32_t address, uint8_t size)
{
    uint32_t value = 0;
    if (address < RAM)
        return host->ram[address];
    catch_up(host);
    chipset_read(host->chipset, host->now, address, size, &value);
    host->state = chipset_state(host->chipset);
    return value;
}

static void put(struct host *host, uint32_t address, uint8_t size, uint32_t value)
{
    catch_up(host);
    if (address < RAM) {
        host->ram[address] = (uint8_t)(value >> 8);
        host->ram[address + 1] = (uint8_t)value;
        return;
    }
    chipset_write(host->chipset, host->now, address, size, value & (size == 1 ? 0xffu : 0xffffu));
    host->state = chipset_state(host->chipset);
}

static void custom(struct host *host, uint32_t reg, uint32_t value) { put(host, 0xdff000u + reg, 2, value); }

static void copper(struct host *host, uint32_t address)
{
    static const uint16_t moves[][2] = {{0x180, 0}, {0x182, 0}, {0x09c, 0x8010}, {0x09c, 0x8004}, {0x096, 0x8040},
        {0x058, 0x0146}, {0x0aa, 0}, {0x0a8, 0x20}, {0x102, 0}};
    uint32_t move = dice(host, 14), first, second = dice(host, 0x10000);
    if (move < 9) {
        first = moves[move][0];
        second = moves[move][1] ? moves[move][1] : second;
    } else {
        first = dice(host, 256) << 8 | dice(host, 114) << 1 | 1;
        second = dice(host, 3) ? 0xfffe : second & 0xfffe;
    }
    put(host, address, 2, first);
    put(host, address + 2, 2, second);
}

static void change(struct host *host)
{
    uint32_t value = dice(host, 0x10000), channel = dice(host, 4) * 16, cia = dice(host, 2) ? 0xbfd000 : 0xbfe001;
    uint16_t word = (uint16_t)(value & 0xff);

    switch (dice(host, 13)) {
    case 0: custom(host, 0x096, 0x8200 | (value & 0x05ef)); break;
    case 1: custom(host, 0x096, value & 0x056f); break;
    case 2: custom(host, 0x09a, 0xc000 | value); break;
    case 3: custom(host, 0x09c, value); break;
    case 4:
        custom(host, 0x040, 0x0900 | (value & 0xf6ff)); custom(host, 0x050, 0); custom(host, 0x052, DATA + (value & 0x1ffe));
        custom(host, 0x054, 0); custom(host, 0x056, DATA + dice(host, 0x1000) * 2); custom(host, 0x058, (1 + dice(host, 30)) << 6 | dice(host, 20));
        break;
    case 5:
        custom(host, 0x0a2 + channel, DATA + (value & 0x1ffe)); custom(host, 0x0a4 + channel, 1 + dice(host, 20));
        custom(host, 0x0a6 + channel, 124 + dice(host, 500)); custom(host, 0x0a8 + channel, dice(host, 65));
        break;
    case 6: custom(host, 0x088, 0); break;
    case 7: put(host, cia + 0x400, 1, value); put(host, cia + 0x500, 1, dice(host, 6)); put(host, cia + 0xe00, 1, 1 | (value & 8)); break;
    case 8: put(host, cia + 0xe00, 1, 0); break;                /* cancels what was scheduled */
    case 9: put(host, cia + 0xd00, 1, 0x80 | (value & 0x1f)); break;
    case 10: custom(host, 0x032, 30 + dice(host, 100)); custom(host, 0x030, 0x100 | (value & 0xff)); break;
    case 11: catch_up(host); chipset_serial_write(host->chipset, &word, 1); host->state = chipset_state(host->chipset); break;
    default: catch_up(host); chipset_key(host->chipset, value & 0x3f, value >> 15); host->state = chipset_state(host->chipset); break;
    }
}

static void instruction(struct host *host, uint32_t longest)
{
    static const uint16_t registers[] = {0x002, 0x004, 0x006, 0x018, 0x01c, 0x01e};
    uint32_t what = dice(host, 1000);

    if (what < 60)
        host->seen = mix(host->seen, get(host, DATA + dice(host, 0x4000), 1));
    else if (what < 90)
        put(host, DATA + dice(host, 0x2000) * 2, 2, dice(host, 0x10000));
    else if (what < 105)
        copper(host, LIST + dice(host, 0x100) * 4);
    else if (what < 130)
        host->seen = mix(host->seen, get(host, 0xdff000u + registers[dice(host, 6)], 2));
    else if (what < 140)
        host->seen = mix(host->seen, get(host, (dice(host, 2) ? 0xbfd000u : 0xbfe001u) + (dice(host, 14) << 8), 1));
    else if (what < 150)
        change(host);
    host->cpu += dice(host, longest + 1);
    if (chipset_must_sync(&host->state, host->cpu))
        catch_up(host);
    host->instructions++;
    if (host->ipl != 0) {
        host->interrupts++;
        host->seen = mix(host->seen, host->instructions << 3 | host->ipl);
        if (dice(host, 4) == 0) {
            get(host, dice(host, 2) ? 0xbfed01u : 0xbfdd00u, 1);
            custom(host, 0x09c, 0x3fff);
        }
    }
}

static void start(struct host *host, enum ChipsetSync sync, uint64_t seed)
{
    memset(host, 0, sizeof(*host));
    host->ram = calloc(1, RAM);
    host->random = seed * 2654435761u + 1;
    struct ChipsetConfig config = {.profile = CHIPSET_PROFILE_RIGEL, .chip_ram = host->ram, .chip_ram_size = RAM,
        .sync = sync, .opaque = host, .dma_changed = dma_changed, .set_ipl = set_ipl};
    host->chipset = chipset_open(&config);
    if (host->ram == NULL || host->chipset == NULL || !chipset_sound_rate(host->chipset, 44100))
        exit(1);
    host->state = chipset_state(host->chipset);
    for (uint32_t i = 0; i < 0x100; i++)
        copper(host, LIST + i * 4);
    custom(host, 0x080, 0); custom(host, 0x082, LIST); custom(host, 0x088, 0);
    custom(host, 0x100, 0x2200); custom(host, 0x092, 0x38); custom(host, 0x094, 0xd0); custom(host, 0x08e, 0x2c81); custom(host, 0x090, 0x2cc1);
    custom(host, 0x096, 0x83ef); custom(host, 0x09a, 0xffff);
}

int main(void)
{
    static const uint32_t longest[] = {2, 12, 79};
    int failures = 0;

    for (uint64_t seed = 1; seed <= 12; seed++) {
        struct host old, new;
        start(&old, CHIPSET_SYNC_INSTRUCTIONS, seed);
        start(&new, CHIPSET_SYNC_EVENTS, seed);
        while (old.cpu < 5u * 71051u) {
            instruction(&old, longest[seed % 3]);
            instruction(&new, longest[seed % 3]);
            if (old.cpu != new.cpu || old.random != new.random || old.seen != new.seen || old.ipl != new.ipl ||
                    old.output != new.output || old.frames != new.frames) {
                printf("FAIL program %u differs after instruction %llu\n", (unsigned)seed, (unsigned long long)old.instructions);
                failures++;
                break;
            }
        }
        catch_up(&old);
        catch_up(&new);
        if (memcmp(old.ram, new.ram, RAM) != 0) {
            printf("FAIL program %u: Chip RAM differs\n", (unsigned)seed);
            failures++;
        }
        printf("%2u: %llu instructions, %llu with an interrupt, %llu frames; %llu and %llu synchronizations\n", (unsigned)seed,
            (unsigned long long)old.instructions, (unsigned long long)old.interrupts, (unsigned long long)old.frames,
            (unsigned long long)old.syncs, (unsigned long long)new.syncs);
        chipset_close(old.chipset);
        chipset_close(new.chipset);
        free(old.ram);
        free(new.ram);
    }
    return failures != 0;
}
