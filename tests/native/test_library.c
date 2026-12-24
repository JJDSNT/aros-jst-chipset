/* The public functions of chipset.library, used as any native program would. */
#include <exec/memory.h>
#include <libraries/chipset.h>
#include <proto/chipset.h>
#include <proto/exec.h>
#include <stdio.h>
#include <string.h>
#include <utility/hooks.h>
#include <aros/asmcall.h>

struct Library *ChipsetBase;
static int failures;
#define CHECK(expr) do { if (!(expr)) { printf("FAIL %s:%d: %s\n", __func__, __LINE__, #expr); failures++; } } while (0)

static UQUAD attribute(struct Chipset *chipset, ULONG which)
{
    UQUAD value = 0;
    CHECK(GetChipsetAttr(chipset, which, &value));
    return value;
}

static void refused(ULONG expected, ULONG tag, IPTR value)
{
    struct TagItem tags[] = {{tag, value}, {TAG_DONE, 0}};
    ULONG error = 99;
    CHECK(CreateChipsetA(&error, tags) == NULL && error == expected);
}

static void test_creation(void)
{
    ULONG error = 99;
    struct TagItem unrelated[] = {{TAG_USER + 5, 1}, {TAG_DONE, 0}};
    struct Chipset *chipset = CreateChipsetA(&error, unrelated);

    CHECK(chipset != NULL && error == CHIPSETERR_None);
    CHECK(attribute(chipset, CHIPSETA_ChipRAMSize) == 0x80000 && attribute(chipset, CHIPSETA_Time) == 0);
    CHECK(attribute(chipset, CHIPSETA_ClockRate) == 3546895);
    UBYTE *ram = (UBYTE *)(IPTR)attribute(chipset, CHIPSETA_ChipRAM);
    CHECK(ram != NULL && ram[0] == 0 && ram[0x7ffff] == 0);
    refused(CHIPSETERR_InUse, CHIPSETA_ChipRAM, (IPTR)ram + 0x40000);
    refused(CHIPSETERR_Unsupported, CHIPSETA_Model, CHIPSET_OCS);
    refused(CHIPSETERR_BadValue, CHIPSETA_Model, 7);
    refused(CHIPSETERR_Unsupported, CHIPSETA_Video, CHIPSET_NTSC);
    refused(CHIPSETERR_BadValue, CHIPSETA_ChipRAMSize, 0x40000);
    refused(CHIPSETERR_BadValue, CHIPSETA_SoundRate, 100);
    refused(CHIPSETERR_Unsupported, CHIPSETA_Dummy + 900, 0);
    UQUAD value = 42;
    CHECK(!GetChipsetAttr(chipset, CHIPSETA_InterruptHook, &value) && value == 42);
    CHECK(!WriteChipsetReg(chipset, 0x201, 0) && !WriteChipsetReg(chipset, 0x200, 0));
    CHECK(RunChipset(chipset, 0, CHIPSET_FOREVER) == 0 && attribute(chipset, CHIPSETA_Time) == 0);
    DeleteChipset(chipset);
    DeleteChipset(NULL);
}

static ULONG levels, last_level;
AROS_UFH3S(IPTR, level_hook, AROS_UFHA(struct Hook *, hook, A0), AROS_UFHA(APTR, object, A2),
    AROS_UFHA(struct ChipsetInterruptMsg *, message, A1))
{
    AROS_USERFUNC_INIT
    (void)hook; (void)object;
    levels++;
    last_level = message->cim_Level;
    return 0;
    AROS_USERFUNC_EXIT
}

/* A colour changed by the Copper in line 100, an interrupt with it, and the picture. */
static void test_picture(void)
{
    struct Hook hook = {.h_Entry = (HOOKFUNC)level_hook};
    struct TagItem tags[] = {{CHIPSETA_InterruptHook, (IPTR)&hook}, {TAG_DONE, 0}};
    struct Chipset *chipset = CreateChipsetA(NULL, tags);
    struct ChipsetFrame frame = {.cf_Size = sizeof(frame)};

    CHECK(chipset != NULL);
    if (chipset == NULL)
        return;
    UBYTE *ram = (UBYTE *)(IPTR)attribute(chipset, CHIPSETA_ChipRAM);
    ChipPutLong(ram, 0x1000, CHIPCOP_MOVE(CREG_COLOR(0), 0x0f00));
    ChipPutLong(ram, 0x1004, CHIPCOP_WAIT(0, 100));
    ChipPutLong(ram, 0x1008, CHIPCOP_MOVE(CREG_COLOR(0), 0x000f));
    ChipPutLong(ram, 0x100c, CHIPCOP_MOVE(CREG_INTREQ, 0x8010));
    ChipPutLong(ram, 0x1010, CHIPCOP_END);
    CHECK(ChipGetWord(ram, 0x1000) == 0x0180 && ChipGetWord(ram, 0x1002) == 0x0f00);
    WriteChipsetReg(chipset, CREG_COP1LC, 0);
    WriteChipsetReg(chipset, CREG_COP1LC + 2, 0x1000);
    WriteChipsetReg(chipset, CREG_COPJMP1, 0);
    WriteChipsetReg(chipset, CREG_DIWSTRT, 0x2c81);
    WriteChipsetReg(chipset, CREG_DIWSTOP, 0x2cc1);
    WriteChipsetReg(chipset, CREG_INTENA, 0xc010);
    WriteChipsetReg(chipset, CREG_DMACON, 0x8280);
    CHECK(RunChipset(chipset, CHIPSETEV_FRAME | CHIPSETEV_INTERRUPT, CHIPSET_FOREVER) == CHIPSETEV_INTERRUPT);
    CHECK(attribute(chipset, CHIPSETA_Time) / 227 == 100 && levels == 1 && last_level == 3);
    CHECK(attribute(chipset, CHIPSETA_InterruptLevel) == 3 && (ReadChipsetReg(chipset, CREG_INTREQR) & 0x10));
    WriteChipsetReg(chipset, CREG_INTREQ, 0x0010);
    CHECK(levels == 2 && last_level == 0);
    CHECK(RunChipset(chipset, CHIPSETEV_FRAME, CHIPSET_FOREVER) == CHIPSETEV_FRAME);
    CHECK(RunChipset(chipset, CHIPSETEV_FRAME, CHIPSET_FOREVER) == CHIPSETEV_FRAME);
    CHECK(GetChipsetFrame(chipset, &frame));
    if (failures == 0) {
        const ULONG *last = (const ULONG *)((const UBYTE *)frame.cf_Pixels + (frame.cf_Height - 1) * frame.cf_BytesPerRow);
        printf("picture %lu x %lu, first pixel %06lx, last %06lx\n", (unsigned long)frame.cf_Width,
            (unsigned long)frame.cf_Height, (unsigned long)frame.cf_Pixels[0], (unsigned long)last[0]);
        CHECK(frame.cf_Pixels[0] == 0xff0000 && last[0] == 0x0000ff);
    }
    frame.cf_Size = 8;
    CHECK(!GetChipsetFrame(chipset, &frame));
    ResetChipset(chipset);
    CHECK(attribute(chipset, CHIPSETA_Time) == 0 && ChipGetWord(ram, 0x1000) == 0x0180);
    DeleteChipset(chipset);
}

/* Two chipsets with their own RAM, time and sound; one stands still while the other plays. */
static void test_sound_of_two(void)
{
    static WORD samples[2 * 2048];
    struct TagItem tags[] = {{CHIPSETA_SoundRate, 44100}, {TAG_DONE, 0}};
    struct Chipset *one = CreateChipsetA(NULL, tags), *two = CreateChipsetA(NULL, tags);

    CHECK(one != NULL && two != NULL);
    if (one != NULL && two != NULL) {
        UBYTE *ram = (UBYTE *)(IPTR)attribute(one, CHIPSETA_ChipRAM);
        ChipPutLong(ram, 0x2000, 0x7f7f8181);
        WriteChipsetReg(one, CREG_AUDLC(0), 0);
        WriteChipsetReg(one, CREG_AUDLC(0) + 2, 0x2000);
        WriteChipsetReg(one, CREG_AUDLEN(0), 2);
        WriteChipsetReg(one, CREG_AUDPER(0), 1000);
        WriteChipsetReg(one, CREG_AUDVOL(0), 64);
        WriteChipsetReg(one, CREG_DMACON, 0x8201);
        CHECK(RunChipset(one, CHIPSETEV_FRAME, CHIPSET_FOREVER) == CHIPSETEV_FRAME);
        ULONG count = ReadChipsetSound(one, samples, 2048);
        LONG low = 0, high = 0;
        for (ULONG i = 0; i < 2 * count; i++) {
            low = samples[i] < low ? samples[i] : low;
            high = samples[i] > high ? samples[i] : high;
        }
        printf("%lu pairs of samples from %ld to %ld\n", (unsigned long)count, (long)low, (long)high);
        CHECK(count >= 880 && count <= 886 && low < -5000 && high > 5000);
        CHECK(attribute(two, CHIPSETA_Time) == 0 && ReadChipsetSound(two, samples, 2048) == 0);
        CHECK(!SetChipsetSoundRate(one, 1) && attribute(one, CHIPSETA_SoundRate) == 44100);
        CHECK(ChipsetKey(one, 0x45, TRUE) && !ChipsetKey(one, 0x78, TRUE));
    }
    DeleteChipset(one);
    DeleteChipset(two);
}

int main(void)
{
    ChipsetBase = OpenLibrary((CONST_STRPTR)CHIPSETNAME, 1);
    if (ChipsetBase == NULL) {
        puts("FAIL chipset.library");
        return 20;
    }
    test_creation();
    test_picture();
    test_sound_of_two();
    CloseLibrary(ChipsetBase);
    puts(failures ? "LIBRARY FAIL" : "LIBRARY PASS");
    return failures ? 20 : 0;
}
