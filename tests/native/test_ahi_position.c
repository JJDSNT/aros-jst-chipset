/* What the "ring" experiment (docs/sound-buffering.md) assumes of ahi.device and AHI does not
 * promise: io_Actual of a request that plays counts the samples mixed so far, pass by pass. Runs with any
 * driver, AHI's silent one included. */
#include <devices/ahi.h>
#include <devices/timer.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <stdint.h>
#include <stdio.h>

#define LENGTH 8192u
#define RATE 44100u

static int failures;
#define CHECK(expr) do { if (!(expr)) { printf("FAIL line %d: %s\n", __LINE__, #expr); failures++; } } while (0)

static int16_t silence[2][LENGTH * 2];

int main(void)
{
    struct MsgPort *port = CreateMsgPort(), *timer_port = CreateMsgPort();
    struct AHIRequest *requests[2] = {(struct AHIRequest *)CreateIORequest(port, sizeof(struct AHIRequest)),
        (struct AHIRequest *)CreateIORequest(port, sizeof(struct AHIRequest))};
    struct timerequest *timer = (struct timerequest *)CreateIORequest(timer_port, sizeof(*timer));
    ULONG last = 0, updates = 0, least = ~0u, most = 0, finished = 0, base = 0;

    requests[0]->ahir_Version = 4;
    if (OpenDevice((CONST_STRPTR)AHINAME, AHI_DEFAULT_UNIT, (struct IORequest *)requests[0], 0) != 0 ||
        OpenDevice((CONST_STRPTR)TIMERNAME, UNIT_MICROHZ, &timer->tr_node, 0) != 0) {
        puts("FAIL ahi.device or timer.device");
        return 20;
    }
    *requests[1] = *requests[0];
    for (int i = 0; i < 2; i++) {
        struct AHIRequest *request = requests[i];
        request->ahir_Std.io_Command = CMD_WRITE;
        request->ahir_Std.io_Data = silence[i];
        request->ahir_Std.io_Length = sizeof(silence[i]);
        request->ahir_Std.io_Actual = 0;
        request->ahir_Type = AHIST_S16S;
        request->ahir_Frequency = RATE;
        request->ahir_Volume = 0x10000;
        request->ahir_Position = 0x8000;
        request->ahir_Link = i ? requests[0] : NULL;
        SendIO((struct IORequest *)request);
    }
    for (int i = 0; i < 2000 && finished < 2; i++) {
        Forbid();
        BOOL done = CheckIO((struct IORequest *)requests[finished]) != NULL;
        ULONG now = *(volatile ULONG *)&requests[finished]->ahir_Std.io_Actual;
        Permit();
        if (done) {
            CHECK(WaitIO((struct IORequest *)requests[finished]) == 0);
            CHECK(now == LENGTH * 4);           /* promised: bytes, once it is done */
            base += LENGTH;
            finished++;
        } else if (base + now != last && now != 0) {
            ULONG step = base + now - last;
            CHECK(base + now > last && now <= LENGTH);
            if (last != 0) {
                least = step < least ? step : least;
                most = step > most ? step : most;
            }
            last = base + now;
            updates++;
        }
        timer->tr_node.io_Command = TR_ADDREQUEST;
        timer->tr_time.tv_secs = 0;
        timer->tr_time.tv_micro = 1000;
        DoIO(&timer->tr_node);
    }
    printf("position: %lu updates in 372 ms, steps of %lu to %lu samples\n",
        (unsigned long)updates, (unsigned long)least, (unsigned long)most);
    CHECK(finished == 2 && updates >= 5);
    CHECK(most <= RATE / 10);
    CloseDevice(&timer->tr_node);
    CloseDevice((struct IORequest *)requests[0]);
    DeleteIORequest(&timer->tr_node);
    DeleteIORequest((struct IORequest *)requests[1]);
    DeleteIORequest((struct IORequest *)requests[0]);
    DeleteMsgPort(timer_port);
    DeleteMsgPort(port);
    puts(failures ? "AHI POSITION FAIL" : "AHI POSITION PASS");
    return failures ? 20 : 0;
}
