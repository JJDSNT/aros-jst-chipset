/* An ALSA output that keeps the time of a sound card and records what it plays,
 * for scripts/measure-playback.py. It needs no sound card or sound server.
 *
 * ALSA_CLOCK_FILE receives the samples, silence included where the program did
 * not write in time. ALSA_CLOCK_FILE.txt receives a line for each start, with
 * the CLOCK_MONOTONIC at which that sample is heard, and each underrun. "heard" and
 * "closed" have the processor's counter, CLOCK_MONOTONIC_RAW and the process's CPU time.
 * With ALSA_CLOCK_EXCLUSIVE it refuses a second user, as sound hardware does.
 * With ALSA_CLOCK_HEARD, a file of that name appears with the first sample that is
 * not silence: the program has loaded and begun to play.
 * ALSA_CLOCK_PPM makes the card run fast or slow. With ALSA_CLOCK_STEP it takes that many
 * samples at once instead of one by one, as sound servers do. */
#include <alsa/asoundlib.h>
#include <alsa/pcm_external.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/eventfd.h>
#include <time.h>
#include <unistd.h>
#ifdef __x86_64__
#include <x86intrin.h>
#else
#define __rdtsc() 0ull
#endif

struct clock_card {
    snd_pcm_ioplug_t io;
    FILE *samples, *events;
    double rate_error, started;     /* CLOCK_MONOTONIC seconds */
    snd_pcm_uframes_t recorded, written, step;
    int running, heard;
};

static int users;

static double seconds(clockid_t id)
{
    struct timespec now;
    clock_gettime(id, &now);
    return now.tv_sec + now.tv_nsec / 1e9;
}

/* The processor's counter beside the hardware's time, for ChipsetRun's traces. */
static void note_clock(struct clock_card *card, const char *when)
{
    fprintf(card->events, "%s %llu %.6f %.6f\n", when, (unsigned long long)__rdtsc(), seconds(CLOCK_MONOTONIC_RAW),
        seconds(CLOCK_PROCESS_CPUTIME_ID));
    fflush(card->events);
}

static int card_start(snd_pcm_ioplug_t *io)
{
    struct clock_card *card = io->private_data;
    card->started = seconds(CLOCK_MONOTONIC);
    card->running = 1;
    fprintf(card->events, "start %lu %.6f\n", (unsigned long)(card->recorded - card->written), seconds(CLOCK_MONOTONIC));
    fflush(card->events);
    return 0;
}

static int card_stop(snd_pcm_ioplug_t *io)
{
    struct clock_card *card = io->private_data;
    card->running = 0;
    fflush(card->samples);
    return 0;
}

static int card_prepare(snd_pcm_ioplug_t *io)
{
    struct clock_card *card = io->private_data;
    card->written = 0;
    card->running = 0;
    return 0;
}

static snd_pcm_sframes_t card_pointer(snd_pcm_ioplug_t *io)
{
    struct clock_card *card = io->private_data;
    if (!card->running)
        return 0;
    snd_pcm_uframes_t played = (snd_pcm_uframes_t)
        ((seconds(CLOCK_MONOTONIC) - card->started) * io->rate * card->rate_error);
    if (played >= card->written && card->written > 0) {
        fprintf(card->events, "underrun %lu %.6f\n", (unsigned long)card->recorded, seconds(CLOCK_MONOTONIC));
        fflush(card->events);
        card->running = 0;
        return -EPIPE;
    }
    return played / card->step * card->step % io->buffer_size;
}

static snd_pcm_sframes_t card_transfer(snd_pcm_ioplug_t *io, const snd_pcm_channel_area_t *areas,
    snd_pcm_uframes_t offset, snd_pcm_uframes_t size)
{
    struct clock_card *card = io->private_data;
    const char *from = (const char *)areas[0].addr + (areas[0].first + areas[0].step * offset) / 8;
    const char *mark = getenv("ALSA_CLOCK_HEARD");
    for (snd_pcm_uframes_t i = 0; !card->heard && i < size; i++) {
        const short *pair = (const short *)(from + i * areas[0].step / 8);
        if (pair[0] == 0 && pair[1] == 0)
            continue;
        card->heard = 1;
        note_clock(card, "heard");
        FILE *file = mark != NULL ? fopen(mark, "w") : NULL;
        if (file != NULL)
            fclose(file);
    }
    fwrite(from, areas[0].step / 8, size, card->samples);
    card->recorded += size;
    card->written += size;
    return size;
}

static int card_close(snd_pcm_ioplug_t *io)
{
    struct clock_card *card = io->private_data;
    note_clock(card, "closed");
    fclose(card->samples);
    fclose(card->events);
    close(io->poll_fd);
    free(card);
    users--;
    return 0;
}

static const snd_pcm_ioplug_callback_t callbacks = {
    .start = card_start, .stop = card_stop, .prepare = card_prepare,
    .pointer = card_pointer, .transfer = card_transfer, .close = card_close
};

SND_PCM_PLUGIN_DEFINE_FUNC(clockcard)
{
    static const unsigned access[] = {SND_PCM_ACCESS_RW_INTERLEAVED}, format[] = {SND_PCM_FORMAT_S16_LE};
    const char *path = getenv("ALSA_CLOCK_FILE"), *error = getenv("ALSA_CLOCK_PPM");
    char events[4096];
    (void)root; (void)conf;
    if (path == NULL || stream != SND_PCM_STREAM_PLAYBACK)
        return -EINVAL;
    if (getenv("ALSA_CLOCK_EXCLUSIVE") != NULL && users > 0) {
        fprintf(stderr, "ALSA clock card: refused a second user\n");
        return -EBUSY;
    }
    struct clock_card *card = calloc(1, sizeof(*card));
    snprintf(events, sizeof(events), "%s.txt", path);
    card->samples = fopen(path, "ab");
    card->events = fopen(events, "a");
    if (card->samples == NULL || card->events == NULL)
        return -EIO;
    card->recorded = (snd_pcm_uframes_t)(ftell(card->samples) / 4);
    card->rate_error = 1 + (error != NULL ? atof(error) : 0) / 1e6;
    const char *step = getenv("ALSA_CLOCK_STEP");
    card->step = step != NULL && atoi(step) > 0 ? (snd_pcm_uframes_t)atoi(step) : 1;
    card->io.version = SND_PCM_IOPLUG_VERSION;
    card->io.name = "clock";
    card->io.callback = &callbacks;
    card->io.private_data = card;
    card->io.poll_fd = eventfd(1, EFD_NONBLOCK);
    card->io.poll_events = POLLIN;
    int result = snd_pcm_ioplug_create(&card->io, name, stream, mode);
    if (result >= 0)
        result = snd_pcm_ioplug_set_param_list(&card->io, SND_PCM_IOPLUG_HW_ACCESS, 1, access);
    if (result >= 0)
        result = snd_pcm_ioplug_set_param_list(&card->io, SND_PCM_IOPLUG_HW_FORMAT, 1, format);
    if (result >= 0)
        result = snd_pcm_ioplug_set_param_minmax(&card->io, SND_PCM_IOPLUG_HW_CHANNELS, 2, 2);
    if (result >= 0)
        result = snd_pcm_ioplug_set_param_minmax(&card->io, SND_PCM_IOPLUG_HW_RATE, 8000, 96000);
    if (result >= 0)
        result = snd_pcm_ioplug_set_param_minmax(&card->io, SND_PCM_IOPLUG_HW_BUFFER_BYTES, 1024, 65536);
    if (result < 0)
        return result;
    users++;
    *pcmp = card->io.pcm;
    return 0;
}
SND_PCM_PLUGIN_SYMBOL(clockcard);
