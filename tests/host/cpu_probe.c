/* What the host did to AROS while scripts/measure-playback.py --trace ran. It
 * uses Linux interfaces only, so it means the same with and without WSL.
 *
 * C time ms raw    the processor's counter against CLOCK_MONOTONIC, which AROS and the
 *                  test card follow, and against the hardware's own time
 * H time ms        this program's 1 ms sleep took this long: the whole machine,
 *                  or virtual machine, was held up
 * P time ms        AROS was ready to run and waited this long for a processor */
#include <dirent.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <x86intrin.h>

static volatile sig_atomic_t stop;

static void end(int signal)
{
    (void)signal;
    stop = 1;
}

static double read_clock(clockid_t clock)
{
    struct timespec now;
    clock_gettime(clock, &now);
    return now.tv_sec * 1e3 + now.tv_nsec / 1e6;
}

static double milliseconds(void)
{
    return read_clock(CLOCK_MONOTONIC);
}

static void print_clocks(void)
{
    printf("C %llu %.4f %.4f\n", (unsigned long long)__rdtsc(), milliseconds(), read_clock(CLOCK_MONOTONIC_RAW));
}

static int schedstat(int process, unsigned long long *ran, unsigned long long *waited)
{
    char path[64];
    snprintf(path, sizeof(path), "/proc/%d/schedstat", process);
    FILE *file = fopen(path, "r");
    int fields = file != NULL ? fscanf(file, "%llu %llu", ran, waited) : 0;
    if (file != NULL)
        fclose(file);
    return fields == 2;
}

/* The AROS process that has run the longest: the bootstrap's child. */
static int find_aros(void)
{
    DIR *processes = opendir("/proc");
    struct dirent *entry;
    unsigned long long most = 0, ran, waited;
    int found = 0;
    while (processes != NULL && (entry = readdir(processes)) != NULL) {
        char path[300], name[64] = "";
        int process = atoi(entry->d_name);
        if (process <= 0)
            continue;
        snprintf(path, sizeof(path), "/proc/%d/comm", process);
        FILE *file = fopen(path, "r");
        if (file == NULL)
            continue;
        if (fgets(name, sizeof(name), file) != NULL && strncmp(name, "AROS", 4) == 0 &&
            schedstat(process, &ran, &waited) && ran >= most) {
            most = ran;
            found = process;
        }
        fclose(file);
    }
    if (processes != NULL)
        closedir(processes);
    return found;
}

int main(int argc, char **argv)
{
    (void)argv;
    if (argc > 1) {     /* only the counts in a millisecond */
        double start = read_clock(CLOCK_MONOTONIC_RAW);
        unsigned long long count = __rdtsc();
        struct timespec pause = {0, 300000000};
        nanosleep(&pause, NULL);
        printf("%.0f\n", (__rdtsc() - count) / (read_clock(CLOCK_MONOTONIC_RAW) - start));
        return 0;
    }
    unsigned long long ran, waited, before = 0;
    double last = milliseconds(), checked = 0;
    int process = 0;

    signal(SIGTERM, end);
    signal(SIGINT, end);
    print_clocks();
    for (unsigned count = 1; !stop; count++) {
        struct timespec pause = {0, 1000000};
        nanosleep(&pause, NULL);
        double now = milliseconds();
        if (now - last > 5)
            printf("H %llu %.2f\n", (unsigned long long)__rdtsc(), now - last);
        last = now;
        if (count % 1000 == 0) {
            int latest = find_aros();
            if (latest != process)
                before = 0;
            process = latest;
        }
        if (process != 0 && now - checked >= 4) {
            checked = now;
            if (schedstat(process, &ran, &waited)) {
                if (before != 0 && waited - before > 2000000)
                    printf("P %llu %.2f\n", (unsigned long long)__rdtsc(), (waited - before) / 1e6);
                before = waited;
            }
        }
        /* The scan itself takes time that is not the host's doing. */
        if (count % 1000 == 0)
            last = milliseconds();
    }
    print_clocks();
    return 0;
}
