/* One busy thread, to see what other activity on the machine costs AROS. For
 * scripts/measure-host.py --beside. "work": sums in registers. "memory": reads
 * 64 MiB again and again. A second argument is the percentage of the time to be busy. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static double seconds(void)
{
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC_RAW, &now);
    return now.tv_sec + now.tv_nsec / 1e9;
}

int main(int argc, char **argv)
{
    size_t size = 64u << 20, at = 0;
    int memory = argc > 1 && strcmp(argv[1], "memory") == 0, share = argc > 2 ? atoi(argv[2]) : 100;
    uint64_t *data = malloc(size);
    volatile uint64_t result = 0;
    if (data == NULL)
        return 1;
    memset(data, 1, size);
    for (;;) {
        double start = seconds();
        while (seconds() - start < share / 5000.0) {        /* of every 20 ms */
            uint64_t a = 1, b = 2, c = 3, d = 4;
            for (int i = 0; i < 20000; i++) {
                if (memory) {
                    a += data[at];
                    at = (at + 8) % (size / 8);
                } else {
                    a += b ^ i; b += c ^ a; c += d ^ b; d += a ^ c;
                    __asm__ volatile("" : "+r"(a), "+r"(b), "+r"(c), "+r"(d));
                }
            }
            result += a + b + c + d;
        }
        struct timespec pause = {0, (100 - share) * 200000l};
        nanosleep(&pause, NULL);
    }
}
