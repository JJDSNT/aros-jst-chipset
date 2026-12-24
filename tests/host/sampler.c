/* Notes CHIPSET_SAMPLES_HZ times a second (default 500) where hosted AROS is executing, for
 * scripts/profile-aros.py. Loaded with LD_PRELOAD; AROS is not changed. The code
 * bytes found there tell the script which module and function it was, since AROS
 * loads its modules itself. While AROS keeps signals off, a sample waits.
 *
 * CHIPSET_SAMPLES names the file for the records. Sampling begins when a file with
 * ".go" added to that name exists. Earlier it could do harm: opening a large file on
 * an overlay is interrupted by each signal, and starts again. */
#define _GNU_SOURCE
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <time.h>
#include <ucontext.h>
#include <unistd.h>
#include <errno.h>
#include <x86intrin.h>

#define RECORDS (1u << 18)
#define CODE 48
struct record { uint64_t time, address; uint8_t code[CODE]; };
struct file { uint64_t count, unused[7]; struct record records[RECORDS]; };

static struct file *output;
static char maps[4096], go[4096];
static timer_t timer;
static int going;
static long period_ns = 2000000;

/* Which host library was where. Only system calls that are allowed in a signal. */
static void copy_maps(void)
{
    char buffer[4096];
    int from = open("/proc/self/maps", O_RDONLY), to = open(maps, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    ssize_t count;
    while (from >= 0 && to >= 0 && (count = read(from, buffer, sizeof(buffer))) > 0)
        if (write(to, buffer, (size_t)count) != count)
            break;
    if (from >= 0)
        close(from);
    if (to >= 0)
        close(to);
}

static void sample(int number, siginfo_t *info, void *context)
{
    int error = errno;
    if (!going) {
        struct itimerspec period = {{0, period_ns}, {0, period_ns}};
        if (access(go, F_OK) == 0) {
            going = 1;
            timer_settime(timer, 0, &period, NULL);
        }
        errno = error;
        return;
    }
    uint64_t i = output->count++;
    (void)number;
    (void)info;
    if (i < RECORDS) {
        struct record *record = &output->records[i];
        record->time = __rdtsc();
        record->address = (uint64_t)((ucontext_t *)context)->uc_mcontext.gregs[REG_RIP];
        /* Not past the page: the next one may not exist. */
        size_t rest = 4096 - record->address % 4096;
        memcpy(record->code, (const void *)record->address, rest < CODE ? rest : CODE);
    }
    if (i % 4096 == 4095)
        copy_maps();
    errno = error;
}

static void begin(void)
{
    struct sigaction action = {0};
    struct sigevent event = {0};
    struct itimerspec period = {{0, 250000000}, {0, 250000000}};
    action.sa_sigaction = sample;
    action.sa_flags = SA_SIGINFO | SA_RESTART;
    sigfillset(&action.sa_mask);
    sigaction(SIGRTMIN + 7, &action, NULL);
    event.sigev_notify = SIGEV_THREAD_ID;
    event.sigev_signo = SIGRTMIN + 7;
    event._sigev_un._tid = (pid_t)syscall(SYS_gettid);
    if (timer_create(CLOCK_MONOTONIC, &event, &timer) == 0)
        timer_settime(timer, 0, &period, NULL);
}

__attribute__((constructor)) static void start(void)
{
    const char *path = getenv("CHIPSET_SAMPLES");
    char name[16] = "";
    int file = open("/proc/self/comm", O_RDONLY);
    if (file >= 0) {
        ssize_t count = read(file, name, sizeof(name) - 1);
        close(file);
        if (count < 4)
            return;
    }
    if (path == NULL || strncmp(name, "AROS", 4) != 0)
        return;
    const char *rate = getenv("CHIPSET_SAMPLES_HZ");
    if (rate != NULL && atoi(rate) >= 10)
        period_ns = 997000000 / atoi(rate);     /* not in step with anything in AROS */
    snprintf(maps, sizeof(maps), "%s.maps", path);
    snprintf(go, sizeof(go), "%s.go", path);
    file = open(path, O_RDWR | O_CREAT, 0600);
    if (file < 0 || ftruncate(file, sizeof(struct file)) != 0)
        return;
    output = mmap(NULL, sizeof(struct file), PROT_READ | PROT_WRITE, MAP_SHARED, file, 0);
    close(file);
    if (output == MAP_FAILED)
        return;
    begin();
    pthread_atfork(NULL, NULL, begin);      /* a child has no timers */
}
