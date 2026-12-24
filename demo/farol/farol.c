/* Farol: a demonstration for chipset.library. See README.md.
 *
 *   Farol                      in a window, with sound
 *   Farol FROM 20              begins later
 *   Farol FROM 20 SHOT file    one picture as a PPM file, without window or sound
 *   Farol FROM 0 LIMIT 5 QUIET for tests
 */
#include "farol.h"
#include "chipset_sound.h"

#include <cybergraphx/cybergraphics.h>
#include <exec/memory.h>
#include <intuition/intuition.h>
#include <proto/chipset.h>
#include <proto/cybergraphics.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <proto/graphics.h>
#include <proto/intuition.h>
#include <stdio.h>
#include <string.h>

/* Chip RAM: two sets of bitplanes and Copper lists, one shown while the other is made */
#define BITMAP(n)  (0x10000 + (n) * 0x10000)
#define COPPER(n)  (0x30000 + (n) * 0x8000)
#define RAIN(n) (COPPER(n) + 0x5000)
#define SPRITE     (4 * (HEIGHT + 2))      /* bytes: position, lines, end */
#define NO_RAIN  0x2f000
#define ROW        (WIDTH / 8)

struct Library *ChipsetBase, *CyberGfxBase;
static ULONG canvas[2 * 288][2 * 400];

/* The native processor's bytes become the bitplanes of an Amiga. */
static void write_planes(UBYTE *ram, ULONG at, UBYTE pixels[HEIGHT][WIDTH])
{
    for (int y = 0; y < HEIGHT; y++)
        for (int x = 0; x < WIDTH; x += 8) {
            UBYTE bits[PLANES] = {0};
            for (int i = 0; i < 8; i++)
                for (int plane = 0; plane < PLANES; plane++)
                    bits[plane] = (UBYTE)(bits[plane] << 1 | (pixels[y][x + i] >> plane & 1));
            for (int plane = 0; plane < PLANES; plane++)
                ram[at + (y * PLANES + plane) * ROW + x / 8] = bits[plane];
        }
}

/* Sixteen new colours in the dark at the end of each line: 4096 changes in a picture. */
static void write_copper(UBYTE *ram, ULONG at, ULONG bitmap, ULONG sprites, const struct Picture *picture)
{
    for (int i = 0; i < 8; i++) {
        ULONG address = picture->raining ? sprites + i * SPRITE : NO_RAIN;
        ChipPutLong(ram, at, CHIPCOP_MOVE(CREG_SPRPT(i), address >> 16));
        ChipPutLong(ram, at + 4, CHIPCOP_MOVE(CREG_SPRPT(i) + 2, address & 0xffff));
        at += 8;
    }
    for (int i = 17; i < 32; i += 4, at += 4)
        ChipPutLong(ram, at, CHIPCOP_MOVE(CREG_COLOR(i), picture->rain_colour));
    for (int plane = 0; plane < PLANES; plane++) {
        ULONG address = bitmap + plane * ROW;
        ChipPutLong(ram, at, CHIPCOP_MOVE(CREG_BPLPT(plane), address >> 16));
        ChipPutLong(ram, at + 4, CHIPCOP_MOVE(CREG_BPLPT(plane) + 2, address & 0xffff));
        at += 8;
    }
    for (int y = 0; y < HEIGHT; y++) {
        ChipPutLong(ram, at, CHIPCOP_WAIT(0xde, 44 + y - 1));
        at += 4;
        for (int i = 0; i < 16; i++, at += 4)
            ChipPutLong(ram, at, CHIPCOP_MOVE(CREG_COLOR(i), picture->colours[y][i]));
    }
    ChipPutLong(ram, at, CHIPCOP_WAIT(0xde, 44 + HEIGHT - 1));
    ChipPutLong(ram, at + 4, CHIPCOP_MOVE(CREG_COLOR(0), 0));
    ChipPutLong(ram, at + 8, CHIPCOP_END);
}

/* Rain: eight sprites as tall as the picture. */
static void write_sprites(UBYTE *ram, ULONG at, const struct Picture *picture)
{
    for (int i = 0; i < 8; i++, at += SPRITE) {
        ULONG left = 0x80 + picture->rain_x[i], stop = 44 + HEIGHT;
        ChipPutLong(ram, at, 44u << 24 | (left >> 1) << 16 | (stop & 255) << 8 | (stop >> 8) << 1 | (left & 1));
        for (int y = 0; y < HEIGHT; y++)
            ChipPutLong(ram, at + 4 + 4 * y, (ULONG)picture->rain[i][y] << 16);
        ChipPutLong(ram, at + 4 + 4 * HEIGHT, 0);
    }
}

static void set_up(struct Chipset *chipset)
{
    WriteChipsetReg(chipset, CREG_BPLCON0, PLANES << 12 | 0x0200);
    WriteChipsetReg(chipset, CREG_BPLCON1, 0);
    WriteChipsetReg(chipset, CREG_BPLCON2, 0x0020);     /* sprites before the only playfield */
    WriteChipsetReg(chipset, CREG_BPL1MOD, (PLANES - 1) * ROW);
    WriteChipsetReg(chipset, CREG_BPL2MOD, (PLANES - 1) * ROW);
    WriteChipsetReg(chipset, CREG_DIWSTRT, 0x2c81);
    WriteChipsetReg(chipset, CREG_DIWSTOP, 0x2cc1);
    WriteChipsetReg(chipset, CREG_DDFSTRT, 0x0038);
    WriteChipsetReg(chipset, CREG_DDFSTOP, 0x00d0);
    WriteChipsetReg(chipset, CREG_DMACON, 0x83a0);
}

static BOOL save(const struct ChipsetFrame *frame, CONST_STRPTR name)
{
    static UBYTE row[3 * 1024];
    BPTR file = Open(name, MODE_NEWFILE);

    if (file == BNULL)
        return FALSE;
    FPrintf(file, (CONST_STRPTR)"P6\n%ld %ld\n255\n", (IPTR)frame->cf_Width, (IPTR)frame->cf_Height);
    Flush(file);
    for (ULONG y = 0; y < frame->cf_Height; y++) {
        const ULONG *from = (const ULONG *)((const UBYTE *)frame->cf_Pixels + y * frame->cf_BytesPerRow);
        for (ULONG x = 0; x < frame->cf_Width; x++) {
            row[3 * x] = from[x] >> 16;
            row[3 * x + 1] = from[x] >> 8;
            row[3 * x + 2] = from[x];
        }
        Write(file, row, 3 * frame->cf_Width);
    }
    return Close(file);
}

/* The chipset also shows the border. What is left of the bitplanes is not part of the work. */
static void crop(struct ChipsetFrame *frame)
{
    if (frame->cf_Width > WIDTH) {
        frame->cf_Pixels += frame->cf_Width - WIDTH;
        frame->cf_Width = WIDTH;
    }
}

static void show(struct Window *window, const struct ChipsetFrame *frame)
{
    ULONG width = frame->cf_Width > 400 ? 400 : frame->cf_Width, height = frame->cf_Height > 288 ? 288 : frame->cf_Height;

    for (ULONG y = 0; y < height; y++) {
        const ULONG *from = (const ULONG *)((const UBYTE *)frame->cf_Pixels + y * frame->cf_BytesPerRow);
        for (ULONG x = 0; x < width; x++)
            canvas[2 * y][2 * x] = canvas[2 * y][2 * x + 1] = from[x];
        memcpy(canvas[2 * y + 1], canvas[2 * y], 2 * width * 4);
    }
    WritePixelArray(canvas, 0, 0, sizeof(canvas[0]), window->RPort, window->BorderLeft, window->BorderTop,
        2 * width, 2 * height, RECTFMT_0RGB32);
}

static LONG ticks(void)
{
    struct DateStamp now;
    DateStamp(&now);
    return now.ds_Minute * 3000 + now.ds_Tick;
}

int main(void)
{
    static struct Picture picture;
    static WORD samples[2 * 2048];
    SIPTR values[4] = {0};
    struct RDArgs *args = ReadArgs((CONST_STRPTR)"FROM/K/N,LIMIT/K/N,SHOT/K,QUIET/S", values, NULL);
    struct Chipset *chipset = NULL;
    struct ChipsetSound *sound = NULL;
    struct ChipsetSoundTotals totals = {0};
    struct Window *window = NULL;
    struct ChipsetFrame frame = {.cf_Size = sizeof(frame)};
    ULONG error = 0, number = 0, rate = CHIPSET_SOUND_RATE, limit;
    UQUAD address, clocks = 1, now = 0;
    BOOL open = TRUE;
    int result = 20;

    if (args == NULL) {
        PrintFault(IoErr(), (CONST_STRPTR)"Farol");
        return 20;
    }
    float from = values[0] ? *(const LONG *)values[0] : 0;
    BOOL quiet = values[2] || values[3];
    limit = values[2] ? 3 : values[1] ? *(const LONG *)values[1] * 50 : 0;
    ChipsetBase = OpenLibrary((CONST_STRPTR)CHIPSETNAME, 1);
    CyberGfxBase = OpenLibrary((CONST_STRPTR)"cybergraphics.library", 41);
    if (ChipsetBase == NULL || CyberGfxBase == NULL) {
        puts("Farol needs chipset.library and cybergraphics.library");
        goto out;
    }
    struct TagItem tags[] = {{CHIPSETA_SoundRate, rate}, {TAG_DONE, 0}};
    chipset = CreateChipsetA(&error, tags);
    if (chipset == NULL) {
        printf("Farol: no chipset, error %lu\n", (unsigned long)error);
        goto out;
    }
    GetChipsetAttr(chipset, CHIPSETA_ChipRAM, &address);
    GetChipsetAttr(chipset, CHIPSETA_ClockRate, &clocks);
    UBYTE *ram = (UBYTE *)(IPTR)address;
    script_prepare();
    tune_prepare(chipset, ram);
    set_up(chipset);
    if (!quiet) {
        const char *reason;
        sound = chipset_sound_open(FALSE, &reason);
        if (sound == NULL)
            printf("Farol plays without sound: %s\n", reason);
    }
    LONG start = ticks(), busy = 0;
    for (; open && (limit == 0 || number < limit); number++) {
        ULONG half = number & 1;
        float time = from + (float)((double)now / clocks);
        LONG began = ticks();

        if (time >= END_AT * BAR)
            break;
        script_picture(time, &picture);
        write_planes(ram, BITMAP(half), picture.pixels);
        if (picture.raining)
            write_sprites(ram, RAIN(half), &picture);
        write_copper(ram, COPPER(half), BITMAP(half), RAIN(half), &picture);
        WriteChipsetReg(chipset, CREG_COP1LC, COPPER(half) >> 16);
        WriteChipsetReg(chipset, CREG_COP1LC + 2, COPPER(half) & 0xffff);
        tune_frame(chipset, time);
        if (RunChipset(chipset, CHIPSETEV_FRAME, CHIPSET_FOREVER) != CHIPSETEV_FRAME) {
            puts("Farol: the chipset stopped");
            goto out;
        }
        GetChipsetAttr(chipset, CHIPSETA_Time, &now);
        ULONG count = ReadChipsetSound(chipset, samples, 2048);
        if (sound != NULL)
            SetChipsetSoundRate(chipset, chipset_sound_write(sound, samples, count));
        if (!GetChipsetFrame(chipset, &frame))
            continue;
        crop(&frame);
        if (!quiet) {
            if (window == NULL)
                window = OpenWindowTags(NULL, WA_Title, (IPTR)"Farol", WA_InnerWidth, 2 * frame.cf_Width,
                    WA_InnerHeight, 2 * frame.cf_Height, WA_CloseGadget, TRUE, WA_DragBar, TRUE, WA_DepthGadget, TRUE,
                    WA_Activate, TRUE, WA_RMBTrap, TRUE, WA_IDCMP, IDCMP_CLOSEWINDOW | IDCMP_VANILLAKEY, TAG_DONE);
            if (window == NULL) {
                puts("Farol: no window");
                goto out;
            }
            show(window, &frame);
            struct IntuiMessage *message;
            while ((message = (struct IntuiMessage *)GetMsg(window->UserPort)) != NULL) {
                open = open && message->Class != IDCMP_CLOSEWINDOW &&
                    !(message->Class == IDCMP_VANILLAKEY && message->Code == 27);
                ReplyMsg(&message->ExecMessage);
            }
        }
        busy += ticks() - began;
        LONG ahead = start + (LONG)(now * 50 / clocks) - ticks();
        if (!quiet && ahead > 0)
            Delay(ahead);
        else if (ahead < -5)
            start -= ahead;                         /* too slow: go on from here */
    }
    if (values[2] && !save(&frame, (CONST_STRPTR)values[2])) {
        PrintFault(IoErr(), (CONST_STRPTR)"Farol");
        goto out;
    }
    result = 0;
out:
    if (window != NULL)
        CloseWindow(window);
    if (sound != NULL)
        chipset_sound_close(sound, &totals);
    if (number != 0)
        printf("Farol: %lu pictures, %ld ms each; sound: %lu gaps\n%s\n", (unsigned long)number,
            (long)(busy * 20 / (LONG)number), (unsigned long)totals.gaps, result ? "FAROL FAIL" : "FAROL PASS");
    if (ChipsetBase != NULL)
        DeleteChipset(chipset);
    if (CyberGfxBase != NULL)
        CloseLibrary(CyberGfxBase);
    if (ChipsetBase != NULL)
        CloseLibrary(ChipsetBase);
    FreeArgs(args);
    return result;
}
