/* ChipsetRun's window with synthetic frames: no m68kemu, Rigel or demo. */
#include <cybergraphx/cybergraphics.h>
#include <devices/input.h>
#include <intuition/intuition.h>
#include <proto/cybergraphics.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include <stdio.h>
#include <string.h>

#include "chipset_window.h"

#define TITLE "chipset window test"
#define WIDTH 352
#define HEIGHT 256
#define GAP 8           /* pixels between rows, which must never be shown */

static uint32_t pixels[HEIGHT][WIDTH + GAP];
static int failures;

#define CHECK(expr) do { \
    if (!(expr)) { \
        printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #expr); \
        failures++; \
    } \
} while (0)

static struct ChipsetFrame frame = {
    .pixels = pixels[0], .format = CHIPSET_PIXEL_XRGB32,
    .width = WIDTH, .height = HEIGHT, .pitch = sizeof(pixels[0])
};

static void fill(uint32_t colour)
{
    for (int y = 0; y < HEIGHT; y++) {
        for (int x = 0; x < WIDTH; x++)
            pixels[y][x] = colour;
        for (int x = WIDTH; x < WIDTH + GAP; x++)
            pixels[y][x] = 0x00ff00ff;
    }
}

static struct Window *find_window(void)
{
    struct Window *found = NULL;
    struct Screen *screen = LockPubScreen(NULL);
    if (screen == NULL)
        return NULL;
    Forbid();
    for (struct Window *w = screen->FirstWindow; w != NULL && found == NULL; w = w->NextWindow)
        if (w->Title != NULL && strcmp((const char *)w->Title, TITLE) == 0)
            found = w;
    Permit();
    UnlockPubScreen(NULL, screen);
    return found;
}

/* The colour at a position of the window's contents, in thousandths. */
static uint32_t shown(struct Window *window, ULONG x, ULONG y)
{
    UBYTE argb[4] = {0};
    ULONG width = window->Width - window->BorderLeft - window->BorderRight;
    ULONG height = window->Height - window->BorderTop - window->BorderBottom;
    ReadPixelArray(argb, 0, 0, 4, window->RPort, window->BorderLeft + width * x / 1000,
        window->BorderTop + height * y / 1000, 1, 1, RECTFMT_ARGB);
    return (uint32_t)argb[1] << 16 | (uint32_t)argb[2] << 8 | argb[3];
}

/* One pixel may be rounded on a 15 or 16 bit screen. */
static BOOL alike(uint32_t a, uint32_t b)
{
    for (int shift = 0; shift < 24; shift += 8) {
        int difference = (int)((a >> shift) & 255) - (int)((b >> shift) & 255);
        if (difference > 8 || difference < -8)
            return FALSE;
    }
    return TRUE;
}

static void test_colours(struct ChipsetWindow *shared, struct Window *window)
{
    fill(0);
    for (int y = 0; y < HEIGHT; y++)
        for (int x = 0; x < WIDTH; x++)
            pixels[y][x] = y < HEIGHT / 2 ? (x < WIDTH / 2 ? 0xff0000 : 0x00ff00) :
                (x < WIDTH / 2 ? 0x0000ff : 0x204080);
    CHECK(chipset_window_frame(shared, &frame));
    Delay(25);
    CHECK(alike(shown(window, 250, 250), 0xff0000));
    CHECK(alike(shown(window, 750, 250), 0x00ff00));
    CHECK(alike(shown(window, 250, 750), 0x0000ff));
    CHECK(alike(shown(window, 750, 750), 0x204080));
    CHECK(alike(shown(window, 500, 5), 0));         /* above the picture */

    /* The same number of pixels covers half the width in high resolution. */
    fill(0xffffff);
    frame.hires = true;
    CHECK(chipset_window_frame(shared, &frame));
    Delay(25);
    CHECK(alike(shown(window, 500, 500), 0xffffff));
    CHECK(alike(shown(window, 150, 500), 0));
    frame.hires = false;
}

/* Every frame has one colour, so a mixture is a torn one. Above the presenter's
 * priority, this task interrupts it anywhere in its work to replace frames, and
 * then reads a column of the window in one call, which drawing cannot split. */
static void test_whole(struct ChipsetWindow *shared, struct Window *window)
{
    static UBYTE column[600 * 4];
    UWORD height = window->Height - window->BorderTop - window->BorderBottom;
    UWORD middle = (window->Width + window->BorderLeft - window->BorderRight) / 2;
    BYTE priority = SetTaskPri(FindTask(NULL), 5);
    unsigned mixed = 0, seen[2] = {0, 0};

    CHECK(height <= 600);
    for (unsigned i = 1; i <= 400; i++) {
        fill(i % 2 ? 0xf0f0f0 : 0x101010);
        CHECK(chipset_window_frame(shared, &frame));
        if (i % 3 == 0)
            Delay(1);
        ReadPixelArray(column, 0, 0, 4, window->RPort, middle, window->BorderTop, 1, height, RECTFMT_ARGB);
        UBYTE first = column[(height / 2) * 4 + 1];
        for (ULONG y = height / 8; y < (ULONG)height * 7 / 8; y++)
            if (column[y * 4 + 1] != first) {
                mixed++;
                break;
            }
        if (i > 3)
            seen[first > 128]++;
    }
    SetTaskPri(FindTask(NULL), priority);
    printf("dark %u, light %u, mixed %u\n", seen[0], seen[1], mixed);
    CHECK(mixed == 0 && seen[0] > 0 && seen[1] > 0);
}

/* With drawing stopped, frames are still taken at once and the last one wins. */
static void test_stalled(struct ChipsetWindow *shared, struct Window *window)
{
    struct DateStamp before, after;

    LockLayerRom(window->WLayer);
    DateStamp(&before);
    for (unsigned i = 0; i < 200; i++) {
        fill(i == 199 ? 0x00c040 : 0xc00000);
        CHECK(chipset_window_frame(shared, &frame));
    }
    DateStamp(&after);
    UnlockLayerRom(window->WLayer);
    LONG ticks = (after.ds_Minute - before.ds_Minute) * 3000 + after.ds_Tick - before.ds_Tick;
    printf("200 frames during a stall took %ld ticks\n", (long)ticks);
    CHECK(ticks < 250);
    Delay(25);
    CHECK(alike(shown(window, 500, 500), 0x00c040));
}

static void press(struct IOStdReq *input, UWORD code, UWORD qualifier)
{
    struct InputEvent event = {.ie_Class = IECLASS_RAWKEY, .ie_Code = code, .ie_Qualifier = qualifier};
    input->io_Command = IND_WRITEEVENT;
    input->io_Data = &event;
    input->io_Length = sizeof(event);
    CHECK(DoIO((struct IORequest *)input) == 0);
}

static BOOL typed(struct ChipsetWindow *shared, const UBYTE *codes, ULONG count)
{
    struct ChipsetFrameSink sink = {0};
    Delay(10);
    chipset_window_keys(shared, &sink);
    for (ULONG i = 0; i < sink.key_count; i++)
        printf("key %02x\n", sink.keys[i]);
    return sink.key_count == count && memcmp(sink.keys, codes, count) == 0;
}

/* Keys as a keyboard driver reports them, through Intuition to the program. */
static void test_keys(struct ChipsetWindow *shared, struct Window *window)
{
    struct MsgPort *port = CreateMsgPort();
    struct IOStdReq *input = CreateIORequest(port, sizeof(*input));
    static const UBYTE order[] = {0x59, 0x20, 0xd9, 0xa0}, held[] = {0x45, 0x60}, released[] = {0xc5, 0xe0};

    CHECK(OpenDevice((CONST_STRPTR)"input.device", 0, (struct IORequest *)input, 0) == 0);
    ActivateWindow(window);
    Delay(10);
    press(input, 0x59, 0);
    press(input, 0x20, 0);
    press(input, 0x20, IEQUALIFIER_REPEAT);
    press(input, 0x59 | IECODE_UP_PREFIX, 0);
    press(input, 0x20 | IECODE_UP_PREFIX, 0);
    press(input, 0x7a, 0);                          /* a mouse wheel */
    CHECK(typed(shared, order, sizeof(order)));
    /* Escape and Shift are held while another window becomes active. */
    press(input, 0x45, 0);
    press(input, 0x60, IEQUALIFIER_LSHIFT);
    CHECK(typed(shared, held, sizeof(held)));
    struct Window *other = OpenWindowTags(NULL, WA_Width, 100, WA_Height, 60, WA_Activate, TRUE, TAG_DONE);
    CHECK(other != NULL);
    CHECK(typed(shared, released, sizeof(released)));
    press(input, 0x45 | IECODE_UP_PREFIX, 0);
    press(input, 0x60 | IECODE_UP_PREFIX, 0);
    press(input, 0x21, 0);
    press(input, 0x21 | IECODE_UP_PREFIX, 0);
    CHECK(typed(shared, NULL, 0));
    if (other != NULL)
        CloseWindow(other);
    CloseDevice((struct IORequest *)input);
    DeleteIORequest(input);
    DeleteMsgPort(port);
}

static void test_close(struct ChipsetWindow *shared, struct Window *window)
{
    struct MsgPort *replies = CreateMsgPort();
    struct IntuiMessage click = {0};

    click.ExecMessage.mn_ReplyPort = replies;
    click.ExecMessage.mn_Length = sizeof(click);
    click.Class = IDCMP_CLOSEWINDOW;
    click.IDCMPWindow = window;
    PutMsg(window->UserPort, &click.ExecMessage);
    WaitPort(replies);
    GetMsg(replies);
    DeleteMsgPort(replies);
    CHECK(!chipset_window_frame(shared, &frame));   /* asks for the program's end */
    CHECK(find_window() != NULL);                   /* open until its owner says so */
}

int main(void)
{
    struct ChipsetWindowTotals totals;
    const char *reason;

    for (int round = 0; round < 2; round++) {
        struct ChipsetWindow *shared = chipset_window_open((CONST_STRPTR)TITLE, &reason);
        if (shared == NULL) {
            printf("FAIL no window: %s\n", reason);
            return 20;
        }
        struct Window *window = find_window();
        CHECK(window != NULL);
        if (window != NULL && round == 0) {
            test_colours(shared, window);
            test_whole(shared, window);
            test_stalled(shared, window);
            test_keys(shared, window);
            test_close(shared, window);
        }
        chipset_window_close(shared, &totals);
        CHECK(find_window() == NULL);
        CHECK(FindTask((CONST_STRPTR)"ChipsetRun window") == NULL);
        CHECK(totals.closed == (round == 0));
        if (round == 0) {
            printf("%lu received, %lu presented\n", (unsigned long)totals.received, (unsigned long)totals.presented);
            CHECK(totals.received == 602 && totals.presented > 0 && totals.presented < totals.received);
        }
    }
    if (failures == 0)
        printf("WINDOW PASS\n");
    return failures ? 20 : 0;
}
