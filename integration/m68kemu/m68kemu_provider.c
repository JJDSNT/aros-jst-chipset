/* Private integration proposal for the pinned m68kemu module. No executable
 * identity checks, automatic probing or default provider activation. */
#include <exec/memory.h>
#include <dos/var.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <string.h>

#include "m68kemu_intern.h"
#include "chipset_native.h"
#include "chipset_frames.h"

struct M68KChipsetProvider {
    struct ChipsetConnection connection;
    Chipset *chipset;
    struct M68KEmuContext *host;
    struct ChipsetFrameSink *sink;
    ULONG sound_rate;
    WORD sound[2 * 2048];       /* more than two video frames at 48 kHz */
    struct ChipsetSerialWord serial[1024];  /* all that the chipset keeps */
    struct ChipsetState state;  /* after the last operation */
    UQUAD time_cck;             /* the chipset's time */
    UQUAD cpu_cck;              /* the CPU's, which may be ahead: see m68k_provider_cycles() */
    ULONG accesses, dma_writes, irq_changes;
    UBYTE cycle_phase, ipl;
};

/* Private capability vector used by the explicit native experiment launcher.
 * An old/unpatched m68kemu must never silently ignore the requested backend. */
AROS_LH1(ULONG, ChipsetExperimentABI,
    AROS_LHA(ULONG, requested, D0),
    struct M68KEmuLibBase *, M68KEmuBase, 7, M68kemu)
{
    AROS_LIBFUNC_INIT
    (void)M68KEmuBase;
    return requested == CHIPSET_EXPERIMENT_VERSION ? CHIPSET_EXPERIMENT_MAGIC : 0u;
    AROS_LIBFUNC_EXIT
}

/* Receivers of pictures and sound, each for the programs its own task runs. The caller
 * keeps the sink until it has removed it, after its program returned. */
static struct ChipsetFrameSink *sinks;

AROS_LH2(ULONG, ChipsetExperimentFrames,
    AROS_LHA(APTR, sink, A0),
    AROS_LHA(ULONG, add, D0),
    struct M68KEmuLibBase *, M68KEmuBase, 8, M68kemu)
{
    AROS_LIBFUNC_INIT
    struct ChipsetFrameSink **link = &sinks;
    (void)M68KEmuBase;
    Forbid();
    while (*link != NULL && *link != sink)
        link = &(*link)->next;
    if (add && *link == NULL) {
        ((struct ChipsetFrameSink *)sink)->next = NULL;
        *link = sink;
    } else if (!add && *link != NULL) {
        *link = (*link)->next;
    }
    Permit();
    return TRUE;
    AROS_LIBFUNC_EXIT
}

static struct ChipsetFrameSink *own_sink(void)
{
    struct ChipsetFrameSink *sink;
    Forbid();
    for (sink = sinks; sink != NULL && sink->task != FindTask(NULL); sink = sink->next)
        ;
    Permit();
    return sink;
}

static void provider_failed(struct M68KEmuContext *ctx, const char *reason)
{
    if (!ctx->chipset_refused)
        m68k_log(ctx, "chipset provider: %s; the program is not run", reason);
    ctx->chipset_refused = TRUE;
    m68k_program_stop(ctx, TRUE);
}

static void dma_changed(void *opaque, uint32_t address, uint32_t size)
{
    struct M68KChipsetProvider *provider = opaque;
    provider->dma_writes++;
    m68k_engine_invalidate_range(provider->host, address, size);
}

static void set_ipl(void *opaque, uint8_t level)
{
    struct M68KChipsetProvider *provider = opaque;
    provider->ipl = level;
    provider->irq_changes++;
}

/* Keep the existing Exec-vector dispatcher looking at the provider's
 * pending/enabled sources. Never run the legacy wall-clock chipset. */
static void take_state(struct M68KEmuContext *ctx, struct M68KChipsetProvider *provider)
{
    provider->state = provider->connection.provider->state(provider->chipset);
    ctx->chipset.intena = provider->state.intena;
    ctx->chipset.intreq = provider->state.intreq;
}

static LONG get_setting(CONST_STRPTR name, char *value, LONG size)
{
    LONG saved_error = IoErr();
    LONG length = GetVar(name, (STRPTR)value, size, GVF_LOCAL_ONLY);
    SetIoErr(saved_error);
    if (length >= size - 1)
        return -1;
    length = length < 0 ? 0 : length;
    while (length > 0 && (value[length - 1] == '\n' || value[length - 1] == '\r' || value[length - 1] == ' '))
        value[--length] = 0;
    return length;
}

void m68k_provider_refresh(struct M68KEmuContext *ctx)
{
    struct M68KChipsetProvider *provider = ctx->chipset_provider;
    if (provider == NULL || provider->chipset == NULL || ctx->chipset_refused)
        return;
    m68k_provider_catch_up(ctx);        /* interrupt code writes memory too */
    if (!ctx->chipset_refused)
        take_state(ctx, provider);
}

/* M68KEMU_CPU as m68k_engine_select() reads it: unset, empty or "interpreter". */
static BOOL interpreter_requested(void)
{
    char value[32] = {0};
    LONG saved_error = IoErr();
    LONG length = GetVar((CONST_STRPTR)"M68KEMU_CPU", (STRPTR)value, sizeof(value), 0);
    SetIoErr(saved_error);
    if (length >= (LONG)sizeof(value) - 1)
        return FALSE;
    length = strlen(value);
    while (length > 0 && (value[length - 1] == '\n' || value[length - 1] == '\r' || value[length - 1] == ' '))
        value[--length] = 0;
    return length == 0 || strcmp(value, "interpreter") == 0;
}

LONG m68k_provider_select(struct M68KEmuContext *ctx)
{
    char value[32] = {0};
    LONG length = get_setting((CONST_STRPTR)"M68KEMU_CHIPSET", value, sizeof(value));
    if (length < 0) {
        provider_failed(ctx, "M68KEMU_CHIPSET value is too long");
        return -1;
    }
    if (length == 0 || strcmp(value, "existing") == 0)
        return 0;
    if (strcmp(value, "rigel") != 0) {
        provider_failed(ctx, "M68KEMU_CHIPSET must be existing or rigel");
        return -1;
    }
    /* The execution-engine ABI does not provide a CPU-cycle clock. Refuse that
     * combination here, before m68k_engine_select() opens an engine library. */
    if (!interpreter_requested()) {
        provider_failed(ctx, "rigel currently requires M68KEMU_CPU=interpreter");
        return -1;
    }
    /* For qualification only: the earlier way, which events must equal. */
    enum ChipsetSync sync = CHIPSET_SYNC_EVENTS;
    length = get_setting((CONST_STRPTR)"M68KEMU_CHIPSET_SYNC", value, sizeof(value));
    if (length > 0 && strcmp(value, "instructions") == 0) {
        sync = CHIPSET_SYNC_INSTRUCTIONS;
    } else if (length != 0 && (length < 0 || strcmp(value, "events") != 0)) {
        provider_failed(ctx, "M68KEMU_CHIPSET_SYNC must be events or instructions");
        return -1;
    }
    if (ctx->chipset_provider != NULL) {
        provider_failed(ctx, "provider selection is already fixed for this context");
        return -1;
    }
    struct M68KChipsetProvider *provider = AllocVec(sizeof(*provider), MEMF_CLEAR);
    if (provider == NULL) {
        provider_failed(ctx, "no memory for provider state");
        return -1;
    }
    provider->host = ctx;
    provider->sink = own_sink();
    ctx->chipset_provider = provider;
    enum ChipsetConnectResult result =
        chipset_native_connect(&provider->connection, CHIPSET_PROFILE_RIGEL);
    if (result != CHIPSET_CONNECT_ACTIVE) {
        provider_failed(ctx, result == CHIPSET_CONNECT_UNAVAILABLE ?
            "explicit request could not open chipset.library" :
            "explicit request found an incompatible chipset.library");
        return -1;
    }
    struct ChipsetConfig config = {
        .profile = CHIPSET_PROFILE_RIGEL,
        .chip_ram = ctx->mem,
        .chip_ram_size = M68KEMU_PROVIDER_CHIP_RAM,
        .sync = sync,
        .opaque = provider,
        .dma_changed = dma_changed,
        .set_ipl = set_ipl
    };
    provider->chipset = provider->connection.provider->open(&config);
    if (provider->chipset == NULL) {
        provider_failed(ctx, "explicit provider context could not be created");
        return -1;
    }
    if (provider->sink != NULL && provider->sink->sound_rate != 0) {
        provider->sound_rate = provider->sink->sound_rate;
        if (!provider->connection.provider->sound_rate(provider->chipset, provider->sound_rate)) {
            provider_failed(ctx, "the requested sound rate is not supported");
            return -1;
        }
    }
    /* This is still a fresh context, before hunks or shadows use the heap.
     * Keep CPU AllocMem(MEMF_CHIP) and the selected DMA window coherent. */
    struct M68KHeapRegion *chip = &ctx->rgn[RGN_CHIP];
    if (chip->free != ctx->heap_start || chip->start >= config.chip_ram_size) {
        provider_failed(ctx, "Chip RAM layout is already in use");
        return -1;
    }
    chip->end = config.chip_ram_size;
    chip->avail = chip->end - chip->start;
    take_state(ctx, provider);
    m68k_write32(ctx, chip->free + FB_SIZE, chip->avail);
#ifdef M68KEMU_ROM_STUBS
    /* From the separate patch 0003, which may be absent. No stub is written yet. */
    ctx->stubs = M68KEMU_ROM_STUBS;
#endif
#ifdef M68KEMU_HAS_SUPERVISOR_CACHE_OPS
    /* From the separate patch 0002, which may be absent. */
    ctx->supervisor_cache_ops = TRUE;
#endif
    m68k_log(ctx, "chipset: explicitly selected Rigel (interpreter experiment), synchronized by %s",
        sync == CHIPSET_SYNC_EVENTS ? "events" : "instructions");
    return 0;
}

BOOL m68k_provider_read(struct M68KEmuContext *ctx, ULONG addr, UBYTE size, ULONG *value)
{
    struct M68KChipsetProvider *provider = ctx->chipset_provider;
    if (provider == NULL)
        return FALSE;
    *value = 0;
    if (ctx->chipset_refused || provider->chipset == NULL)
        return TRUE;
    m68k_provider_catch_up(ctx);
    if (ctx->chipset_refused)
        return TRUE;
    uint32_t result = 0;
    provider->accesses++;
    enum ChipsetAccess access = provider->connection.provider->read(
        provider->chipset, provider->time_cck, addr, size, &result);
    if (access != CHIPSET_ACCESS_HANDLED)
        provider_failed(ctx, "unsupported or failed device read");
    else
        *value = result;
    m68k_provider_refresh(ctx);
    return TRUE;
}

BOOL m68k_provider_write(struct M68KEmuContext *ctx, ULONG addr, UBYTE size, ULONG value)
{
    struct M68KChipsetProvider *provider = ctx->chipset_provider;
    if (provider == NULL)
        return FALSE;
    if (ctx->chipset_refused || provider->chipset == NULL)
        return TRUE;
    m68k_provider_catch_up(ctx);
    if (ctx->chipset_refused)
        return TRUE;
    provider->accesses++;
    if (provider->connection.provider->write(provider->chipset, provider->time_cck,
            addr, size, value) != CHIPSET_ACCESS_HANDLED)
        provider_failed(ctx, "unsupported or failed device write");
    m68k_provider_refresh(ctx);
    return TRUE;
}

static void take_keys(struct M68KEmuContext *ctx, struct M68KChipsetProvider *provider)
{
    struct ChipsetFrameSink *sink = provider->sink;
    ULONG taken = 0;
    while (taken < sink->key_count && taken < sizeof(sink->keys) &&
           provider->connection.provider->key(provider->chipset,
               sink->keys[taken] & 0x7f, !(sink->keys[taken] & 0x80)))
        taken++;
    if (taken == 0)
        return;
    sink->key_count -= taken;
    memmove(sink->keys, sink->keys + taken, sink->key_count);
    take_state(ctx, provider);      /* the deadline has changed */
}

/* One video frame's picture and sound, and the keys. FALSE when the program must end. */
static BOOL hand_over(struct M68KEmuContext *ctx, struct M68KChipsetProvider *provider)
{
    const struct ChipsetProvider *ops = provider->connection.provider;
    struct ChipsetFrameSink *sink = provider->sink;
    struct ChipsetFrame frame;
    struct ChipsetOutput output = {
        .time_cck = provider->time_cck,
        .frame = ops->frame(provider->chipset, &frame) ? &frame : NULL,
        .sound = provider->sound
    };
    if (provider->sound_rate != 0)
        output.sound_frames = ops->sound_read(provider->chipset, provider->sound,
            sizeof(provider->sound) / (2 * sizeof(provider->sound[0])));
    output.serial = provider->serial;
    output.serial_words = ops->serial_read(provider->chipset, provider->serial,
        sizeof(provider->serial) / sizeof(provider->serial[0]));
    output.serial_lost = ops->serial_lost(provider->chipset);
    if (!sink->output(sink->opaque, &output))
        return FALSE;
    if (provider->sound_rate != 0 && sink->sound_rate != provider->sound_rate &&
        sink->sound_rate != 0 && ops->sound_rate(provider->chipset, sink->sound_rate))
        provider->sound_rate = sink->sound_rate;
    if (sink->key_count != 0)
        take_keys(ctx, provider);
    return TRUE;
}

/* The chipset lags behind the CPU as long as the CPU cannot notice: until the next
 * event, unless the chipset may surprise it at any time (state.follow). Registers and
 * Chip RAM are the other two places where they meet: see m68k_provider_read(), _write()
 * and chipset_behind. docs/synchronization.md has the rules and why they suffice. */
void m68k_provider_catch_up(struct M68KEmuContext *ctx)
{
    struct M68KChipsetProvider *provider = ctx->chipset_provider;
    if (provider == NULL || provider->chipset == NULL)
        return;
    ctx->chipset_behind = FALSE;
    while (provider->time_cck < provider->cpu_cck && !ctx->chipset_refused) {
        UQUAD next = chipset_next_stop(&provider->state, provider->time_cck, provider->cpu_cck);
        if (!provider->connection.provider->sync(provider->chipset, next)) {
            provider_failed(ctx, "chipset time or memory failure");
            return;
        }
        provider->time_cck = next;
        take_state(ctx, provider);
        if (provider->sink != NULL && (provider->state.events & RIGEL_EVENT_FRAME_READY)) {
            if (!hand_over(ctx, provider)) {
                m68k_log(ctx, "chipset: the receiver of the frames ended the program");
                m68k_program_stop(ctx, FALSE);
                return;
            }
        }
    }
}

void m68k_provider_cycles(struct M68KEmuContext *ctx, UQUAD cpu_cycles)
{
    struct M68KChipsetProvider *provider = ctx->chipset_provider;
    if (provider == NULL || ctx->chipset_refused || provider->chipset == NULL)
        return;
    /* PAL CPU clock / 2 -> CCK. This uses Moira's accounted cycles, not a
     * hardware-fidelity claim about its 68040 instruction timings. */
    UQUAD delta = cpu_cycles / 2u;
    unsigned phase = provider->cycle_phase + (unsigned)(cpu_cycles & 1u);
    delta += phase / 2u;
    provider->cycle_phase = phase & 1u;
    if (delta > UINT64_MAX - provider->cpu_cck) {
        provider_failed(ctx, "chipset clock overflow");
        return;
    }
    provider->cpu_cck += delta;
    if (chipset_must_sync(&provider->state, provider->cpu_cck))
        m68k_provider_catch_up(ctx);
    else
        ctx->chipset_behind = TRUE;
}

void m68k_provider_ack(struct M68KEmuContext *ctx, UWORD mask)
{
    if (ctx->chipset_provider != NULL)
        m68k_provider_write(ctx, 0x00dff09cu, 2u, mask & 0x7fffu);
}

void m68k_provider_start(struct M68KEmuContext *ctx)
{
    m68k_provider_write(ctx, 0x00dff096u, 2u, 0x8240u);
    m68k_provider_write(ctx, 0x00dff09au, 2u, 0xe008u);
    /* The power LED is bright, which also turns the audio filter on. */
    m68k_provider_write(ctx, 0x00bfe201u, 1u, 0x03u);
    m68k_provider_write(ctx, 0x00bfe001u, 1u, 0x00u);
}

void m68k_provider_close(struct M68KEmuContext *ctx)
{
    struct M68KChipsetProvider *provider = ctx->chipset_provider;
    if (provider == NULL)
        return;
    if (provider->chipset != NULL) {
        m68k_log(ctx, "chipset: %llu CCK, %lu MMIO accesses, %lu DMA writes, %lu IRQ changes",
            (unsigned long long)provider->time_cck, (unsigned long)provider->accesses,
            (unsigned long)provider->dma_writes, (unsigned long)provider->irq_changes);
        provider->connection.provider->close(provider->chipset);
    }
    chipset_native_disconnect(&provider->connection);
    ctx->chipset_provider = NULL;
    FreeVec(provider);
}
