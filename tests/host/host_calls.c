/* Times the calls that hosted AROS makes to X11 and ALSA, for scripts/measure-host.py.
 * Loaded with LD_PRELOAD: AROS finds those functions with dlsym(), which this replaces,
 * so AROS itself is not changed. Nothing is delayed, reordered or left out.
 *
 * CHIPSET_HOST_CALLS names the file for the records. A call's time includes other AROS
 * tasks if AROS switches to one meanwhile; its processor time tells work from waiting. */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>
#include <x86intrin.h>

#define RECORDS (1u << 20)
struct record { uint64_t start, end; uint32_t processor, kind; int64_t result; };
struct file { uint64_t count, unused[4]; struct record records[RECORDS]; };

/* The order is known to the script. The last is a fact, not a call. */
#define CALLS(X) X(0, XShmPutImage) X(1, XPutImage) X(2, XSync) X(3, XFlush) X(4, XEventsQueued) \
    X(5, XNextEvent) X(6, XCopyArea) X(7, XFillRectangle) X(8, snd_pcm_avail_update) \
    X(9, snd_pcm_writei) X(10, snd_pcm_prepare) X(11, snd_pcm_hw_params)
#define BUFFER_SIZE 12

typedef uintptr_t word;
typedef word (*function)(word, word, word, word, word, word, word, word, word, word, word, word);
static function real[BUFFER_SIZE];
static struct file *output;
static int (*get_params)(void *, unsigned long *, unsigned long *);

static uint32_t processor_time(void)
{
    struct timespec now;
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &now);
    return (uint32_t)(now.tv_sec * 1000000000ull + now.tv_nsec);
}

static void add(uint32_t kind, uint64_t start, uint32_t processor, int64_t result)
{
    uint64_t i = __atomic_fetch_add(&output->count, 1, __ATOMIC_RELAXED);
    if (i < RECORDS)
        output->records[i] = (struct record){start, __rdtsc(), processor, kind, result};
}

/* All arguments are integers or pointers. Passing on more than were given is harmless. */
#define WRAP(number, name) \
static word timed_##name(word a, word b, word c, word d, word e, word f, word g, word h, word i, word j, word k, word l) \
{ \
    uint32_t before = processor_time(); \
    uint64_t start = __rdtsc(); \
    word result = real[number](a, b, c, d, e, f, g, h, i, j, k, l); \
    int error = errno; \
    add(number, start, processor_time() - before, number == 8 || number == 9 ? (int64_t)result : (int32_t)result); \
    unsigned long buffer, period; \
    if (number == 11 && get_params != NULL && get_params((void *)a, &buffer, &period) == 0) \
        add(BUFFER_SIZE, start, (uint32_t)period, (int64_t)buffer); \
    errno = error; \
    return result; \
}
CALLS(WRAP)

static void *replacement(const char *name, function found, void *(*look_up)(void *, const char *), void *handle)
{
#define CASE(number, call) \
    if (strcmp(name, #call) == 0) { real[number] = found; return (void *)timed_##call; }
    if (strcmp(name, "snd_pcm_hw_params") == 0)
        get_params = (int (*)(void *, unsigned long *, unsigned long *))look_up(handle, "snd_pcm_get_params");
    CALLS(CASE)
    return (void *)found;
}

void *dlsym(void *restrict handle, const char *restrict name)
{
    static void *(*look_up)(void *, const char *);
    const char *path = getenv("CHIPSET_HOST_CALLS");
    if (look_up == NULL)
        look_up = (void *(*)(void *, const char *))dlvsym(RTLD_NEXT, "dlsym", "GLIBC_2.2.5");
    void *found = look_up(handle, name);
    if (found == NULL || path == NULL || (name[0] != 'X' && strncmp(name, "snd_pcm_", 8) != 0))
        return found;
    if (output == NULL) {
        int file = open(path, O_RDWR | O_CREAT, 0600);
        if (file < 0 || ftruncate(file, sizeof(struct file)) != 0)
            return found;
        void *memory = mmap(NULL, sizeof(struct file), PROT_READ | PROT_WRITE, MAP_SHARED, file, 0);
        close(file);
        if (memory == MAP_FAILED)
            return found;
        output = memory;
    }
    return replacement(name, (function)found, look_up, handle);
}
