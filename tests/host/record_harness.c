/* Runs a disk in Rigel's harness, with Musashi, one instruction at a time, and
 * records what the CPU did to the chipset, for replay_chipset.c. Neither Rigel nor
 * its harness is changed: the linker's --wrap puts these functions in between. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "harness.h"
#include "rigel/rigel.h"
#include "chipset_trace.h"

static harness_t *machine;
static struct ReplayEvent *events;
static uint8_t *lengths;
static uint32_t event_count, event_room, step_count, step_room;
static uint32_t reads, writes, registers, disk_words, chip;
static int in_disk;
static rigel_chip_ram_if_t memory;

static void add(uint8_t kind, uint32_t address, uint8_t size, uint32_t value)
{
    if (event_count == event_room) {
        event_room = event_room ? event_room * 2 : 1u << 20;
        events = realloc(events, event_room * sizeof(*events));
        if (events == NULL)
            exit(1);
    }
    events[event_count++] = (struct ReplayEvent){(uint32_t)rigel_get_time(harness_rigel(machine)),
        address, kind, size, 0, value};
}

static int is_register(uint32_t a)
{
    return (a >= 0xdf0000u && a < 0xe00000u) || (a >= 0xa00000u && a < 0xc00000u);
}

static void access_register(uint8_t kind, uint32_t address, unsigned size, uint32_t value)
{
    registers++;
    if (address < 0xc00000u) {          /* the CIAs, byte by byte as the harness does */
        for (unsigned i = 0; i < size; i++) {
            uint32_t a = address + i;
            uint8_t byte = (uint8_t)(value >> 8 * (size - 1 - i));
            if ((!(a & 0x1000u) && (a & 1u)) || (!(a & 0x2000u) && !(a & 1u)))
                add(kind, a, 1, byte);
        }
    } else if (size == 4) {
        add(kind, address, 2, value >> 16);
        add(kind, address + 2, 2, value & 0xffffu);
    } else {
        add(kind, address, (uint8_t)size, value);
    }
}

#define BUS(bits, bytes) \
unsigned __real_m68k_read_memory_##bits(unsigned address); \
void __real_m68k_write_memory_##bits(unsigned address, unsigned value); \
unsigned __wrap_m68k_read_memory_##bits(unsigned address) \
{ \
    unsigned value = __real_m68k_read_memory_##bits(address); \
    address &= 0xffffffu; \
    if (address < chip) \
        reads++; \
    else if (is_register(address)) \
        access_register(REPLAY_READ, address, bytes, value); \
    return value; \
} \
void __wrap_m68k_write_memory_##bits(unsigned address, unsigned value) \
{ \
    address &= 0xffffffu; \
    if (address < chip) { \
        writes++; \
        add(REPLAY_RAM, address, bytes, value); \
        __real_m68k_write_memory_##bits(address, value); \
    } else if (is_register(address)) { \
        __real_m68k_write_memory_##bits(address, value); \
        access_register(REPLAY_WRITE, address, bytes, value); \
    } else { \
        __real_m68k_write_memory_##bits(address, value); \
    } \
}
BUS(8, 1)
BUS(16, 2)
BUS(32, 4)

void __real_rigel_disk_domain_step_slot(RigelContext *rigel);
void __wrap_rigel_disk_domain_step_slot(RigelContext *rigel)
{
    in_disk = 1;
    __real_rigel_disk_domain_step_slot(rigel);
    in_disk = 0;
}

static void write_memory(void *opaque, rigel_u32 address, rigel_u16 value)
{
    if (in_disk) {
        disk_words++;
        add(REPLAY_DISK, address, 2, value);
    }
    memory.write16(opaque, address, value);
}

RigelContext *__real_rigel_create(const rigel_config_t *config);
RigelContext *__wrap_rigel_create(const rigel_config_t *config)
{
    rigel_config_t changed = *config;
    memory = config->chip_ram;
    changed.chip_ram.write16 = write_memory;
    return __real_rigel_create(&changed);
}

static uint8_t *load(const char *path, uint32_t *size)
{
    FILE *file = fopen(path, "rb");
    if (file == NULL || fseek(file, 0, SEEK_END) != 0)
        exit(1);
    *size = (uint32_t)ftell(file);
    rewind(file);
    uint8_t *data = malloc(*size);
    if (data == NULL || fread(data, 1, *size, file) != *size)
        exit(1);
    fclose(file);
    return data;
}

int main(int argc, char **argv)
{
    uint32_t size, frames = 0, before = 0;
    if (argc != 5) {
        fprintf(stderr, "usage: record KICKSTART ADF FRAMES OUTPUT\n");
        return 2;
    }
    harness_config_t config = {.chip_ram_size = chip = 0x100000u, .chipset_model = RIGEL_CHIPSET_ECS,
        .video_std = RIGEL_VIDEO_PAL, .want_framebuffer = true};
    machine = harness_create_ex(&config);
    uint8_t *data = load(argv[1], &size);
    if (machine == NULL || !harness_load_kickstart(machine, data, size))
        return 1;
    data = load(argv[2], &size);
    if (!harness_insert_adf(machine, (rigel_floppy_drive_id_t)0, data, size))
        return 1;
    step_room = 40000u * (uint32_t)atoi(argv[3]);
    lengths = malloc(step_room);
    puts("frame,instructions,ram_reads,ram_writes,register_accesses,disk_words");
    while (frames < (uint32_t)atoi(argv[3])) {
        uint64_t from = rigel_get_time(harness_rigel(machine));
        uint32_t happened = harness_step(machine, 1);
        uint64_t length = rigel_get_time(harness_rigel(machine)) - from;
        if (step_count == step_room || length > 255)
            return 1;
        lengths[step_count++] = (uint8_t)length;
        if (happened & RIGEL_EVENT_FRAME_READY) {
            printf("%u,%u,%u,%u,%u,%u\n", frames++, step_count - before, reads, writes, registers, disk_words);
            before = step_count;
            reads = writes = registers = disk_words = 0;
        }
    }
    struct ReplayHeader header = {REPLAY_MAGIC, chip, event_count, step_count, frames, {0}};
    FILE *file = fopen(argv[4], "wb");
    return file == NULL || fwrite(&header, sizeof(header), 1, file) != 1 ||
        fwrite(events, sizeof(*events), event_count, file) != event_count ||
        fwrite(lengths, 1, step_count, file) != step_count || fclose(file) != 0;
}
