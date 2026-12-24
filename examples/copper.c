/* The smallest complete program for chipset.library: bars of colour made by the Copper.
 *
 * The program computes where the bars are and writes a Copper list into Chip RAM; the
 * emulated chipset makes the picture. No 68k code, and only public interfaces.
 *   copper          until its window is closed
 *   copper TEST     one picture, without a window
 */
#include <cybergraphx/cybergraphics.h>
#include <intuition/intuition.h>
#include <libraries/chipset.h>
#include <proto/chipset.h>
#include <proto/cybergraphics.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <proto/graphics.h>
#include <proto/intuition.h>
#include <stdio.h>
#include <string.h>

#define FIRST 44                /* the first visible line of a PAL picture */
#define LINES 200
#define LISTS 0x1000            /* two Copper lists: one is shown, one is written */
#define LIST_SIZE 0x1000

struct Library *ChipsetBase, *CyberGfxBase;

/* Rises from 0 to 1024 and returns, 256 steps long. Smooth enough for a bar. */
static LONG wave(ULONG step)
{
    LONG x = step % 256 < 128 ? step % 256 : 256 - step % 256;
    return (3 * 128 - 2 * x) * x * x / 2048;
}

static void write_list(UBYTE *ram, ULONG at, ULONG time)
{
    static const UWORD tint[3] = {0x100, 0x010, 0x001};
    UWORD colour[LINES] = {0};

    for (ULONG bar = 0; bar < 9; bar++) {
        LONG middle = 12 + wave(time * 2 + bar * 14) * (LINES - 24) / 1024;
        for (LONG y = -11; y <= 11; y++)
            colour[middle + y] = (15 - (y < 0 ? -y : y)) * tint[bar % 3];
    }
    ChipPutLong(ram, at, CHIPCOP_MOVE(CREG_COLOR(0), 0));
    at += 4;
    for (ULONG line = 0; line < LINES; line++, at += 8) {
        ChipPutLong(ram, at, CHIPCOP_WAIT(0, FIRST + line));
        ChipPutLong(ram, at + 4, CHIPCOP_MOVE(CREG_COLOR(0), colour[line]));
    }
    ChipPutLong(ram, at, CHIPCOP_END);
}

static void show(struct Window *window, const struct ChipsetFrame *frame)
{
    WritePixelArray((APTR)frame->cf_Pixels, 0, 0, frame->cf_BytesPerRow, window->RPort,
        window->BorderLeft, window->BorderTop, frame->cf_Width, frame->cf_Height, RECTFMT_0RGB32);
}

int main(int argc, char **argv)
{
    BOOL test = argc > 1 && strcmp(argv[1], "TEST") == 0, open = TRUE;
    struct Window *window = NULL;
    struct Chipset *chipset = NULL;
    struct ChipsetFrame frame = {.cf_Size = sizeof(frame)};
    ULONG error = 0, shown = LISTS;
    UQUAD ram;
    int result = 20;

    ChipsetBase = OpenLibrary((CONST_STRPTR)CHIPSETNAME, 1);
    CyberGfxBase = OpenLibrary((CONST_STRPTR)"cybergraphics.library", 41);
    if (ChipsetBase == NULL || CyberGfxBase == NULL) {
        puts("chipset.library or cybergraphics.library is missing");
        goto out;
    }
    chipset = CreateChipsetA(&error, NULL);
    if (chipset == NULL) {
        printf("No chipset: error %lu\n", (unsigned long)error);
        goto out;
    }
    GetChipsetAttr(chipset, CHIPSETA_ChipRAM, &ram);
    write_list((UBYTE *)(IPTR)ram, shown, 0);
    WriteChipsetReg(chipset, CREG_DIWSTRT, 0x2c81);     /* 320 x 256 */
    WriteChipsetReg(chipset, CREG_DIWSTOP, 0x2cc1);
    WriteChipsetReg(chipset, CREG_COP1LC, 0);
    WriteChipsetReg(chipset, CREG_COP1LC + 2, shown);
    WriteChipsetReg(chipset, CREG_DMACON, 0x8280);      /* Copper on */
    RunChipset(chipset, CHIPSETEV_FRAME, CHIPSET_FOREVER);
    for (ULONG time = 1; open; time++) {
        ULONG next = shown == LISTS ? LISTS + LIST_SIZE : LISTS;

        /* The Copper takes the new list when the next picture begins. */
        write_list((UBYTE *)(IPTR)ram, next, time);
        WriteChipsetReg(chipset, CREG_COP1LC + 2, next);
        shown = next;
        if (RunChipset(chipset, CHIPSETEV_FRAME, CHIPSET_FOREVER) != CHIPSETEV_FRAME ||
            !GetChipsetFrame(chipset, &frame)) {
            puts("COPPER FAIL: no picture");
            goto out;
        }
        if (test) {
            ULONG colours = 0;
            for (ULONG y = 1; y < frame.cf_Height; y++)
                colours += frame.cf_Pixels[y * frame.cf_BytesPerRow / 4] != frame.cf_Pixels[(y - 1) * frame.cf_BytesPerRow / 4];
            printf("%lu x %lu, %lu changes of colour\n", (unsigned long)frame.cf_Width,
                (unsigned long)frame.cf_Height, (unsigned long)colours);
            puts(colours > 60 ? "COPPER PASS" : "COPPER FAIL");
            result = colours > 60 ? 0 : 20;
            goto out;
        }
        if (window == NULL) {
            window = OpenWindowTags(NULL, WA_Title, (IPTR)"Copper", WA_InnerWidth, frame.cf_Width,
                WA_InnerHeight, frame.cf_Height, WA_CloseGadget, TRUE, WA_DragBar, TRUE, WA_DepthGadget, TRUE,
                WA_Activate, TRUE, WA_IDCMP, IDCMP_CLOSEWINDOW, TAG_DONE);
            if (window == NULL) {
                puts("No window");
                goto out;
            }
        }
        show(window, &frame);
        struct IntuiMessage *message;
        while ((message = (struct IntuiMessage *)GetMsg(window->UserPort)) != NULL) {
            open = open && message->Class != IDCMP_CLOSEWINDOW;
            ReplyMsg(&message->ExecMessage);
        }
        Delay(1);                                       /* a fiftieth of a second, about */
    }
    result = 0;
out:
    if (window != NULL)
        CloseWindow(window);
    if (ChipsetBase != NULL)
        DeleteChipset(chipset);
    if (CyberGfxBase != NULL)
        CloseLibrary(CyberGfxBase);
    if (ChipsetBase != NULL)
        CloseLibrary(ChipsetBase);
    return result;
}
