#include "chipset.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef CHIPSET_TEST_PROVIDER
#include "chipset_native.h"
static const struct ChipsetProvider *provider;
#define chipset_open provider->open
#define chipset_close provider->close
#define chipset_reset provider->reset
#define chipset_state provider->state
#define chipset_sync provider->sync
#define chipset_read provider->read
#define chipset_write provider->write
#define chipset_frame provider->frame
#define chipset_sound_rate provider->sound_rate
#define chipset_sound_read provider->sound_read
#define chipset_key provider->key
#define chipset_serial_read provider->serial_read
#define chipset_serial_lost provider->serial_lost
#define chipset_serial_write provider->serial_write
#endif

#define CHECK(expr) do { \
    if (!(expr)) { \
        fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #expr); \
        exit(1); \
    } \
} while (0)

struct Fixture {
    Chipset *chipset;
    uint8_t *storage;
    uint8_t *ram;
    size_t size;
    uint32_t dirty_address[16];
    uint16_t dirty_value[16];
    size_t dirty_count;
    uint8_t levels[16];
    size_t level_count;
};

static void dma_changed(void *opaque, uint32_t address, uint32_t size)
{
    struct Fixture *f = opaque;
    CHECK(size == 2u && address <= f->size - size);
    CHECK(f->dirty_count < 16u);
    f->dirty_address[f->dirty_count] = address;
    /* The hook must observe the completed big-endian store. */
    f->dirty_value[f->dirty_count++] =
        (uint16_t)(((uint16_t)f->ram[address] << 8) | f->ram[address + 1u]);
}

static void set_ipl(void *opaque, uint8_t level)
{
    struct Fixture *f = opaque;
    CHECK(level <= 7u && f->level_count < 16u);
    f->levels[f->level_count++] = level;
}

static struct Fixture *fixture_open(size_t size)
{
    struct Fixture *f = calloc(1, sizeof(*f));
    CHECK(f != NULL);
    f->size = size;
    f->storage = calloc(1, size + 2u);
    CHECK(f->storage != NULL);
    /* Deliberately unaligned backing store: host word casts would be wrong. */
    f->ram = f->storage + 1u;
    f->storage[0] = 0xa5u;
    f->storage[size + 1u] = 0x5au;
    struct ChipsetConfig config = {
        .profile = CHIPSET_PROFILE_RIGEL,
        .chip_ram = f->ram,
        .chip_ram_size = size,
        .opaque = f,
        .dma_changed = dma_changed,
        .set_ipl = set_ipl
    };
    f->chipset = chipset_open(&config);
    CHECK(f->chipset != NULL);
    return f;
}

static void fixture_close(struct Fixture *f)
{
    chipset_close(f->chipset);
    CHECK(f->storage[0] == 0xa5u && f->storage[f->size + 1u] == 0x5au);
    /* Caller still owns the buffer after teardown. */
    f->ram[0] = 0x42u;
    free(f->storage);
    free(f);
}

static void write_reg(struct Fixture *f, uint64_t time, uint32_t reg, uint16_t value)
{
    CHECK(chipset_write(f->chipset, time, 0x00dff000u + reg, 2u, value)
        == CHIPSET_ACCESS_HANDLED);
}

static uint32_t read_reg(struct Fixture *f, uint64_t time, uint32_t reg)
{
    uint32_t value = 0xdeadbeefu;
    CHECK(chipset_read(f->chipset, time, 0x00dff000u + reg, 2u, &value)
        == CHIPSET_ACCESS_HANDLED);
    return value;
}

static void put_word(struct Fixture *f, uint32_t address, uint16_t value)
{
    CHECK(address + 1u < f->size);
    f->ram[address] = (uint8_t)(value >> 8);
    f->ram[address + 1u] = (uint8_t)value;
}

static void test_default(void)
{
    struct ChipsetConfig config = {0};
    Chipset *chipset = chipset_open(&config);
    CHECK(chipset != NULL);
    uint32_t value = 0xdeadbeefu;
    CHECK(chipset_read(chipset, 0u, 0x00dff002u, 2u, &value) == CHIPSET_ACCESS_UNMAPPED);
    CHECK(value == 0xdeadbeefu);
    CHECK(chipset_write(chipset, 0u, 0x00dff096u, 2u, 0x8240u) == CHIPSET_ACCESS_UNMAPPED);
    CHECK(chipset_read(chipset, 0u, 0x00bfe001u, 1u, &value) == CHIPSET_ACCESS_UNMAPPED);
    CHECK(chipset_sync(chipset, 100u));
    CHECK(chipset_state(chipset).next_deadline_cck == UINT64_MAX);
    chipset_close(chipset);
}

static void test_selection(void)
{
    CHECK(chipset_open(NULL) == NULL);
    struct ChipsetConfig config = {.profile = (enum ChipsetProfile)99};
    CHECK(chipset_open(&config) == NULL);
    config.profile = CHIPSET_PROFILE_RIGEL;
    CHECK(chipset_open(&config) == NULL); /* no silent fallback */
    struct Fixture *f = fixture_open(0x100000u);
    struct Fixture *other = fixture_open(0x80000u);
    write_reg(f, 0u, 0x180u, 0x0123u);
    CHECK(read_reg(other, 0u, 0x180u) == 0u);
    CHECK(read_reg(f, 0u, 0x180u) == 0x0123u);
    CHECK(read_reg(f, 0u, 0x07cu) == 0x00fcu); /* ECS identity */
    CHECK((read_reg(f, 0u, 0x004u) & 0x7f00u) == 0x2000u); /* PAL */
    config.chip_ram = f->ram;
    config.chip_ram_size = f->size;
    config.opaque = f;
    config.set_ipl = set_ipl;
    CHECK(chipset_open(&config) == NULL); /* missing invalidation hook */
    config.dma_changed = dma_changed;
    config.set_ipl = NULL;
    CHECK(chipset_open(&config) == NULL);
    fixture_close(f);
    fixture_close(other);
}

static void test_mmio(void)
{
    struct Fixture *f = fixture_open(0x100000u);
    uint32_t value = 0;
    CHECK(chipset_write(f->chipset, 5u, 0x00dff180u, 4u, 0x01230456u) == CHIPSET_ACCESS_HANDLED);
    CHECK(chipset_read(f->chipset, 5u, 0x00dff180u, 4u, &value) == CHIPSET_ACCESS_HANDLED);
    CHECK(value == 0x01230456u);
    CHECK(chipset_read(f->chipset, 5u, 0x00dff180u, 1u, &value) == CHIPSET_ACCESS_HANDLED);
    CHECK(value == 0x01u);
    CHECK(chipset_read(f->chipset, 5u, 0x00dff181u, 1u, &value) == CHIPSET_ACCESS_HANDLED);
    CHECK(value == 0x23u);
    CHECK(chipset_write(f->chipset, 5u, 0x00bfed01u, 1u, 0x81u) == CHIPSET_ACCESS_HANDLED);
    CHECK(chipset_read(f->chipset, 5u, 0x00bfed01u, 1u, &value) == CHIPSET_ACCESS_HANDLED);
    CHECK(value == 0u);
    value = 0xdeadbeefu;
    CHECK(chipset_read(f->chipset, 5u, 0x00bfe001u, 2u, &value) == CHIPSET_ACCESS_UNSUPPORTED);
    CHECK(chipset_read(f->chipset, 5u, 0x00dff181u, 2u, &value) == CHIPSET_ACCESS_UNSUPPORTED);
    CHECK(chipset_read(f->chipset, 5u, 0x00e80000u, 1u, &value) == CHIPSET_ACCESS_UNMAPPED);
    CHECK(chipset_read(f->chipset, 5u, 0x01000000u, 1u, &value) == CHIPSET_ACCESS_UNMAPPED);
    CHECK(value == 0xdeadbeefu);
    CHECK(chipset_read(f->chipset, 5u, 0x00dff180u, 2u, NULL) == CHIPSET_ACCESS_ERROR);
    CHECK(chipset_state(f->chipset).time_cck == 5u);
    fixture_close(f);
}

static void test_irq(void)
{
    struct Fixture *f = fixture_open(0x100000u);
    write_reg(f, 0u, 0x09cu, 0x8040u); /* request BLIT while masked */
    CHECK(f->level_count == 0u);
    write_reg(f, 0u, 0x09au, 0xc040u); /* master + BLIT */
    CHECK(f->level_count == 1u && f->levels[0] == 3u);
    CHECK(chipset_state(f->chipset).events & RIGEL_EVENT_IRQ_CHANGED);
    write_reg(f, 0u, 0x09cu, 0x0040u); /* acknowledge without advancing */
    CHECK(f->level_count == 2u && f->levels[1] == 0u);
    CHECK(chipset_state(f->chipset).ipl == 0u);
    write_reg(f, 0u, 0x09cu, 0x8040u);
    CHECK(f->level_count == 3u && f->levels[2] == 3u);
    chipset_close(f->chipset);
    CHECK(f->level_count == 4u && f->levels[3] == 0u);
    f->chipset = NULL;
    fixture_close(f);
}

static void program_blit(struct Fixture *f, uint32_t source, uint32_t dest, uint16_t words)
{
    write_reg(f, 0u, 0x040u, 0x09f0u); /* A -> D */
    write_reg(f, 0u, 0x042u, 0u);
    write_reg(f, 0u, 0x044u, 0xffffu);
    write_reg(f, 0u, 0x046u, 0xffffu);
    CHECK(chipset_write(f->chipset, 0u, 0x00dff050u, 4u, source) == CHIPSET_ACCESS_HANDLED);
    CHECK(chipset_write(f->chipset, 0u, 0x00dff054u, 4u, dest) == CHIPSET_ACCESS_HANDLED);
    write_reg(f, 0u, 0x058u, (uint16_t)(0x0040u | words));
}

static void test_blitter(void)
{
    struct Fixture *f = fixture_open(0x100000u);
    put_word(f, 0x100u, 0x1234u);
    put_word(f, 0x102u, 0xabcdu);
    write_reg(f, 0u, 0x09au, 0xc040u);
    program_blit(f, 0x100u, 0x200u, 2u);
    CHECK(read_reg(f, 0u, 0x002u) & 0x4000u); /* busy */
    CHECK(chipset_sync(f->chipset, 8u));
    CHECK(f->dirty_count == 0u); /* DMA disabled */
    write_reg(f, 8u, 0x096u, 0x8240u);
    CHECK(chipset_sync(f->chipset, 64u));
    CHECK(chipset_state(f->chipset).events & RIGEL_EVENT_BLIT_DONE);
    CHECK(memcmp(f->ram + 0x100u, f->ram + 0x200u, 4u) == 0);
    CHECK(f->dirty_count == 2u);
    CHECK(f->dirty_address[0] == 0x200u && f->dirty_value[0] == 0x1234u);
    CHECK(f->dirty_address[1] == 0x202u && f->dirty_value[1] == 0xabcdu);
    CHECK(chipset_state(f->chipset).ipl == 3u);
    CHECK((read_reg(f, 64u, 0x002u) & 0x4000u) == 0u);
    CHECK(read_reg(f, 64u, 0x01eu) & 0x0040u);
    CHECK(!chipset_state(f->chipset).memory_fault);

    chipset_reset(f->chipset);
    f->dirty_count = 0u;
    put_word(f, 0x80000u, 0xa55au);
    write_reg(f, 0u, 0x096u, 0x8240u);
    program_blit(f, 0x80000u, 0xffffeu, 1u);
    CHECK(chipset_sync(f->chipset, 64u));
    CHECK(f->dirty_count == 1u && f->dirty_address[0] == 0xffffeu);
    CHECK(f->ram[0xffffeu] == 0xa5u && f->ram[0xfffffu] == 0x5au);
    CHECK(!chipset_state(f->chipset).memory_fault);
    fixture_close(f);
}

static void test_copper(void)
{
    struct Fixture *f = fixture_open(0x100000u);
    /* Original fixture: MOVE COLOR00; MOVE INTREQ; terminal WAIT. No ROM. */
    const uint16_t list[] = {0x0180u, 0x0123u, 0x009cu, 0x8004u, 0xffffu, 0xfffeu};
    for (size_t i = 0; i < sizeof(list) / sizeof(list[0]); ++i) {
        put_word(f, 0x1000u + (uint32_t)i * 2u, list[i]);
    }
    write_reg(f, 0u, 0x09au, 0xc004u);
    CHECK(chipset_write(f->chipset, 0u, 0x00dff080u, 4u, 0x1000u) == CHIPSET_ACCESS_HANDLED);
    write_reg(f, 0u, 0x096u, 0x8280u); /* master + copper DMA */
    write_reg(f, 0u, 0x088u, 0u); /* COPJMP1 */
    CHECK(chipset_sync(f->chipset, 227u));
    CHECK(chipset_state(f->chipset).events & RIGEL_EVENT_COPPER);
    CHECK(read_reg(f, 227u, 0x180u) == 0x0123u);
    CHECK(read_reg(f, 227u, 0x01eu) & 0x0004u);
    CHECK(f->level_count == 1u && f->levels[0] == 1u);
    CHECK(f->dirty_count == 0u); /* Copper reads, no RAM copy */
    fixture_close(f);
}

static void test_timing(void)
{
    struct Fixture *f = fixture_open(0x100000u);
    struct ChipsetState state = chipset_state(f->chipset);
    CHECK(state.time_cck == 0u && state.next_deadline_cck > 0u);
    CHECK(chipset_sync(f->chipset, state.next_deadline_cck));
    CHECK(chipset_state(f->chipset).time_cck == state.next_deadline_cck);
    CHECK(chipset_sync(f->chipset, 227u));
    CHECK(chipset_state(f->chipset).events & RIGEL_EVENT_HBLANK);
    CHECK(!chipset_sync(f->chipset, 226u));
    CHECK(!chipset_sync(f->chipset, 227u + (uint64_t)UINT32_MAX + 1u));
    CHECK(chipset_state(f->chipset).time_cck == 227u);
    uint32_t value = 0xdeadbeefu;
    CHECK(chipset_read(f->chipset, 226u, 0x00dff180u, 2u, &value) == CHIPSET_ACCESS_ERROR);
    CHECK(value == 0xdeadbeefu);
    CHECK(chipset_write(f->chipset, 226u, 0x00dff09au, 2u, 0xc040u) == CHIPSET_ACCESS_ERROR);
    CHECK(read_reg(f, 227u, 0x01cu) == 0u);
    CHECK(chipset_sync(f->chipset, 227u));
    CHECK(chipset_state(f->chipset).events == 0u);
    fixture_close(f);
}

static void test_frame(void)
{
    const uint64_t frame_cck = 227u * 313u;
    struct ChipsetFrame frame;
    struct Fixture *f = fixture_open(0x80000u);
    unsigned ready = 0u;

    write_reg(f, 0u, 0x08eu, 0x2c81u); /* the standard PAL display window */
    write_reg(f, 0u, 0x090u, 0x2cc1u);
    write_reg(f, 0u, 0x180u, 0x0f80u); /* COLOR00 */
    uint64_t now = 0u;
    while (now < 3u * frame_cck) {
        now += 227u;
        CHECK(chipset_sync(f->chipset, now));
        if (chipset_state(f->chipset).events & RIGEL_EVENT_FRAME_READY) {
            ++ready;
        }
    }
    CHECK(ready >= 2u);
    CHECK(chipset_frame(f->chipset, &frame));
    CHECK(frame.format == CHIPSET_PIXEL_XRGB32 && frame.field == CHIPSET_FIELD_NONE && !frame.hires);
    CHECK(frame.width >= 320u && frame.height >= 200u && frame.number >= 2u);
    CHECK(frame.pitch >= frame.width * sizeof(uint32_t));
    const uint32_t *row = (const uint32_t *)(const void *)
        ((const uint8_t *)frame.pixels + (frame.height / 2u) * frame.pitch);
    CHECK(row[frame.width / 2u] == 0x00ff8800u);
    CHECK(!chipset_frame(NULL, &frame) && !chipset_frame(f->chipset, NULL));
    fixture_close(f);
}

/* A square wave on channel 0: its interrupt, side, number of samples and pitch,
 * with nothing displayed. */
static void test_sound(void)
{
    static int16_t out[2 * 2048];
    struct Fixture *f = fixture_open(0x80000u);
    uint32_t total = 0u, crossings = 0u, frames_ready = 0u;
    int peak = 0, other = 0, last = 0;

    CHECK(chipset_sound_read(f->chipset, out, 10u) == 0u);
    CHECK(!chipset_sound_rate(f->chipset, 100u) && !chipset_sound_rate(NULL, 44100u));
    CHECK(chipset_sound_rate(f->chipset, 44100u));
    put_word(f, 0x1000u, 0x4040u);
    put_word(f, 0x1002u, 0xc0c0u);
    write_reg(f, 0u, 0x0a0u, 0u);
    write_reg(f, 0u, 0x0a2u, 0x1000u);
    write_reg(f, 0u, 0x0a4u, 2u);
    write_reg(f, 0u, 0x0a6u, 887u);         /* 1000 Hz */
    write_reg(f, 0u, 0x0a8u, 64u);
    write_reg(f, 0u, 0x09au, 0xc080u);
    write_reg(f, 0u, 0x096u, 0x8201u);
    for (uint64_t now = 0u; now < 3546895u;) {
        now += 227u;
        CHECK(chipset_sync(f->chipset, now));
        if (!(chipset_state(f->chipset).events & RIGEL_EVENT_FRAME_READY)) {
            continue;
        }
        ++frames_ready;
        uint32_t count = chipset_sound_read(f->chipset, out, 2048u);
        CHECK(count >= 880u && count <= 890u);
        for (uint32_t i = 0; i < count; ++i) {
            int level = out[i * 2u];
            peak = level > peak ? level : peak;
            other |= out[i * 2u + 1u];
            crossings += last < 0 && level >= 0;
            last = level;
        }
        total += count;
    }
    CHECK(frames_ready >= 49u && total > 43000u && total <= 44100u);
    CHECK(crossings >= 975u && crossings <= 1000u);
    CHECK(peak > 5000 && peak < 7000 && other == 0);
    CHECK(chipset_state(f->chipset).ipl == 4u);
    CHECK(chipset_state(f->chipset).intena == 0x4080u && (chipset_state(f->chipset).intreq & 0x0080u) != 0u);
    write_reg(f, chipset_state(f->chipset).time_cck, 0x09cu, 0x0080u);
    CHECK(chipset_state(f->chipset).ipl == 0u);
    fixture_close(f);
}

/* Two keys at once: the second waits for the program's acknowledgement. */
static void test_keyboard(void)
{
    static const uint8_t codes[] = {0x59u, 0xd9u};
    struct Fixture *f = fixture_open(0x80000u);
    uint32_t value = 0u;

    CHECK(!chipset_key(NULL, 0x59u, true) && !chipset_key(f->chipset, 0x78u, true));
    write_reg(f, 0u, 0x09au, 0xc008u);
    CHECK(chipset_write(f->chipset, 0u, 0x00bfed01u, 1u, 0x88u) == CHIPSET_ACCESS_HANDLED);
    CHECK(chipset_key(f->chipset, 0x59u, true) && chipset_key(f->chipset, 0x59u, false));
    for (size_t i = 0; i < 2u; ++i) {
        uint64_t now = chipset_state(f->chipset).time_cck, end = now + 10000u;
        while (chipset_state(f->chipset).ipl == 0u && now < end) {
            uint64_t next = chipset_state(f->chipset).next_deadline_cck;
            now = next > now && next < end ? next : now + 1u;
            CHECK(chipset_sync(f->chipset, now));
        }
        CHECK(chipset_state(f->chipset).ipl == 2u);
        CHECK(chipset_read(f->chipset, now, 0x00bfed01u, 1u, &value) == CHIPSET_ACCESS_HANDLED && (value & 0x08u) != 0u);
        CHECK(chipset_read(f->chipset, now, 0x00bfec01u, 1u, &value) == CHIPSET_ACCESS_HANDLED);
        value = ~value & 0xffu;
        CHECK((((value >> 1) | (value << 7)) & 0xffu) == codes[i]);
        CHECK(chipset_write(f->chipset, now, 0x00bfee01u, 1u, 0x40u) == CHIPSET_ACCESS_HANDLED);
        now += 302u;
        CHECK(chipset_write(f->chipset, now, 0x00bfee01u, 1u, 0u) == CHIPSET_ACCESS_HANDLED);
        write_reg(f, now, 0x09cu, 0x0008u);
        CHECK(chipset_state(f->chipset).ipl == 0u);
    }
    fixture_close(f);
}

/* Out at 31250 baud with exact times, and in with an interrupt for each word. */
static void test_serial(void)
{
    static const uint16_t in[] = {0x90u, 0x40u};
    struct ChipsetSerialWord words[80];
    struct Fixture *f = fixture_open(0x80000u);
    uint64_t now = 0u;

    CHECK(chipset_serial_read(NULL, words, 1u) == 0u && chipset_serial_write(NULL, in, 1u) == 0u);
    write_reg(f, 0u, 0x032u, 112u);
    for (uint32_t i = 0; i < 70u; ++i, now += 1130u) {
        write_reg(f, now, 0x030u, (uint16_t)(0x100u | i));
    }
    CHECK(chipset_sync(f->chipset, now));
    CHECK(chipset_serial_read(f->chipset, words, 80u) == 70u);
    for (uint32_t i = 0; i < 70u; ++i) {
        CHECK(words[i].word == (0x100u | i) && words[i].bits == 10u);
        CHECK(words[i].time_cck == (i + 1u) * 1130u);
    }
    CHECK(chipset_serial_lost(f->chipset) == 0u);
    write_reg(f, now, 0x09cu, 0x7fffu);
    write_reg(f, now, 0x09au, 0xc800u);
    CHECK(chipset_serial_write(f->chipset, in, 2u) == 2u);
    for (uint32_t i = 0; i < 2u; ++i) {
        CHECK(chipset_state(f->chipset).ipl == 0u);
        CHECK(chipset_sync(f->chipset, now += 1129u) && chipset_state(f->chipset).ipl == 0u);
        CHECK(chipset_sync(f->chipset, now += 1u) && chipset_state(f->chipset).ipl == 5u);
        CHECK((read_reg(f, now, 0x018u) & 0xc3ffu) == (0x4100u | in[i]));
        write_reg(f, now, 0x09cu, 0x0800u);
    }
    fixture_close(f);
}

static void test_lifecycle(void)
{
    for (size_t i = 0; i < 16u; ++i) {
        struct Fixture *f = fixture_open(0x80000u);
        put_word(f, 0x100u, 0x1234u);
        write_reg(f, 0u, 0x09au, 0xc040u);
        write_reg(f, 0u, 0x09cu, 0x8040u);
        CHECK(chipset_sync(f->chipset, 100u));
        chipset_reset(f->chipset);
        CHECK(chipset_state(f->chipset).time_cck == 0u);
        CHECK(chipset_state(f->chipset).ipl == 0u);
        CHECK(f->levels[1] == 0u && f->level_count == 2u);
        CHECK(read_reg(f, 0u, 0x01cu) == 0u);
        CHECK(read_reg(f, 0u, 0x01eu) == 0u);
        CHECK(f->ram[0x100u] == 0x12u && f->ram[0x101u] == 0x34u);
        fixture_close(f);
    }
    chipset_close(NULL);
    chipset_reset(NULL);
    CHECK(!chipset_sync(NULL, 0u));
}

int main(int argc, char **argv)
{
    const struct {
        const char *name;
        void (*run)(void);
    } tests[] = {
        {"default", test_default}, {"selection", test_selection},
        {"mmio", test_mmio}, {"irq", test_irq},
        {"blitter", test_blitter}, {"copper", test_copper},
        {"timing", test_timing}, {"frame", test_frame}, {"sound", test_sound},
        {"keyboard", test_keyboard}, {"serial", test_serial},
        {"lifecycle", test_lifecycle}
    };
    if (argc == 2) {
        for (size_t i = 0; i < sizeof(tests) / sizeof(tests[0]); ++i) {
            if (strcmp(argv[1], tests[i].name) == 0) {
#ifdef CHIPSET_TEST_PROVIDER
                struct ChipsetConnection connection = {0};
                CHECK(chipset_native_connect(&connection, CHIPSET_PROFILE_RIGEL) == CHIPSET_CONNECT_ACTIVE);
                provider = connection.provider;
#endif
                tests[i].run();
#ifdef CHIPSET_TEST_PROVIDER
                chipset_native_disconnect(&connection);
                provider = NULL;
#endif
                printf("PASS %s\n", tests[i].name);
                return 0;
            }
        }
    }
    fprintf(stderr, "usage: test_adapter <scenario>\n");
    return 2;
}
