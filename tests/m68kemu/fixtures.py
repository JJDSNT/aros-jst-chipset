#!/usr/bin/env python3
"""Original 68000 HUNK fixtures; no ROM, game data or m68k toolchain required."""
from pathlib import Path
import struct
import sys


class Code:
    def __init__(self):
        self.data = bytearray()
        self.labels = {}
        self.fixups = []

    def words(self, *values):
        for value in values:
            self.data.extend(struct.pack(">H", value & 0xffff))

    def long(self, value):
        self.data.extend(struct.pack(">I", value & 0xffffffff))

    def label(self, name):
        self.labels[name] = len(self.data)

    def relative(self, opcode, label):
        self.words(opcode)
        self.fixups.append((len(self.data), label))
        self.words(0)

    def custom(self, offset, value):
        self.words(0x33fc, value)  # MOVE.W #value,absolute.L
        self.long(0x00dff000 + offset)

    def finish(self):
        for offset, label in self.fixups:
            struct.pack_into(">h", self.data, offset, self.labels[label] - offset)
        if len(self.data) % 4:
            self.words(0x4e71)  # NOP padding
        size = len(self.data) // 4
        header = struct.pack(">8I", 0x3f3, 0, 1, 0, 0, size, 0x3e9, size)
        return header + self.data + struct.pack(">I", 0x3f2)


def allocate(code):
    code.words(0x2c78, 4)  # MOVEA.L AbsExecBase.W,A6
    code.words(0x7020, 0x223c)  # MOVEQ #32,D0; MOVE.L #MEMF_CHIP|CLEAR,D1
    code.long(0x10002)
    code.words(0x4eae, -198, 0x4a80)  # JSR AllocMem(A6); TST.L D0
    code.relative(0x6700, "allocation_failed")
    code.words(0x2440)  # MOVEA.L D0,A2 (kept across native calls)


def cleanup(code):
    code.label("cleanup")
    code.words(0x224a, 0x7020, 0x4eae, -210)  # MOVEA.L A2,A1; size; FreeMem
    code.words(0x2007, 0x4e75)  # MOVE.L D7,D0; RTS
    code.label("allocation_failed")
    code.words(0x707e, 0x4e75)  # return 126


def plain():
    code = Code()
    code.words(0x702a, 0x4e75)  # return 42
    return code.finish()


def identity():
    code = Code()
    code.words(0x7000, 0x3039)  # MOVEQ #0,D0; MOVE.W DENISEID.L,D0
    code.long(0x00dff07c)
    code.words(0x4e75)
    return code.finish()


def blitter():
    code = Code()
    allocate(code)
    code.words(0x24bc)
    code.long(0x1234abcd)  # CPU writes two source words into allocated Chip RAM
    code.custom(0x040, 0x09f0)  # A -> D, two-word copy
    code.custom(0x042, 0)
    code.custom(0x044, 0xffff)
    code.custom(0x046, 0xffff)
    code.words(0x23ca)
    code.long(0x00dff050)  # MOVE.L A2,BLTAPTH.L
    code.words(0x47ea, 16, 0x23cb)
    code.long(0x00dff054)  # LEA 16(A2),A3; MOVE.L A3,BLTDPTH.L
    code.custom(0x096, 0x8240)
    code.custom(0x058, 0x0042)
    code.words(0x7c7f)  # bounded busy poll, D6=127
    code.label("poll")
    code.words(0x3039)
    code.long(0x00dff002)
    code.words(0x0240, 0x4000)  # ANDI.W #BBUSY,D0
    code.relative(0x6700, "finished")
    code.relative(0x51ce, "poll")  # DBRA D6,poll
    code.relative(0x6000, "failed")
    code.label("finished")
    code.words(0x0caa)
    code.long(0x1234abcd)
    code.words(16)  # CMPI.L #expected,16(A2)
    code.relative(0x6600, "failed")
    code.words(0x7e2b)  # result 43
    code.relative(0x6000, "cleanup")
    code.label("failed")
    code.words(0x7e7f)
    cleanup(code)
    return code.finish()


def copper():
    code = Code()
    allocate(code)
    code.words(0x24bc)
    code.long(0x009c8004)  # Copper MOVE INTREQ,SET|SOFT
    code.words(0x257c)
    code.long(0xfffffffe)  # terminal WAIT
    code.words(4)
    code.custom(0x09c, 0x7fff)
    code.words(0x23ca)
    code.long(0x00dff080)  # MOVE.L A2,COP1LC
    code.custom(0x096, 0x8280)
    code.custom(0x088, 0)
    code.words(0x7c7f)
    code.label("poll")
    code.words(0x3039)
    code.long(0x00dff01e)
    code.words(0x0240, 4)
    code.relative(0x6600, "finished")
    code.relative(0x51ce, "poll")
    code.words(0x7e7f)
    code.relative(0x6000, "disable")
    code.label("finished")
    code.words(0x7e2c)  # result 44
    code.label("disable")
    code.custom(0x096, 0x0080)  # stop DMA before returning its memory
    cleanup(code)
    return code.finish()


def irq():
    code = Code()
    allocate(code)
    code.words(0x40c4, 0x007c, 0x0700)  # save SR in D4; mask interrupts
    code.words(0x2a78, 0x006c)  # save autovector 3 in D5
    code.relative(0x41fa, "handler")  # LEA handler(PC),A0
    code.words(0x21c8, 0x006c)  # MOVE.L A0,$6c.W
    code.custom(0x09c, 0x7fff)
    code.custom(0x09a, 0xc040)
    code.custom(0x09c, 0x8040)
    code.words(0x027c, 0xf8ff, 0x7c7f)  # unmask; bounded poll
    code.label("poll")
    code.words(0x4aaa, 28)  # TST.L 28(A2), written only by the handler
    code.relative(0x6600, "finished")
    code.relative(0x51ce, "poll")
    code.words(0x7e7f)
    code.relative(0x6000, "restore")
    code.label("finished")
    code.words(0x7e2d)  # result 45
    code.label("restore")
    code.words(0x007c, 0x0700, 0x21c5, 0x006c)
    code.custom(0x09a, 0x0040)
    code.words(0x46c4)  # restore SR
    cleanup(code)
    code.label("handler")
    code.words(0x52aa, 28)  # ADDQ.L #1,28(A2)
    code.custom(0x09c, 0x0040)  # acknowledge provider's BLIT source
    code.words(0x4e73)  # RTE
    return code.finish()


def readargs():
    code = Code()
    code.words(0x2c78, 4, 0x7000)  # SysBase; version=0
    code.relative(0x43fa, "dos")  # LEA dos(PC),A1
    code.words(0x4eae, -552, 0x4a80)  # OpenLibrary
    code.relative(0x6700, "failed")
    code.words(0x2c40)  # DosBase -> A6
    code.relative(0x41fa, "template")
    code.words(0x2208)  # template -> D1
    code.relative(0x43fa, "array")
    code.words(0x2409, 0x7600, 0x4eae, -798, 0x4a80)  # array -> D2; rdargs=0; ReadArgs
    code.relative(0x6700, "failed")
    code.words(0x2a00)  # save RDArgs in D5
    code.relative(0x43fa, "array")
    code.words(0x4aa9, 256)  # field 65, last switch
    code.relative(0x6700, "failed")
    code.words(0x2051, 0x0c10, ord("p"))  # array[0] is the guest string "payload"
    code.relative(0x6600, "failed")
    code.words(0x2205, 0x4eae, -858, 0x702e, 0x4e75)  # FreeArgs; return 46
    code.label("failed")
    code.words(0x707f, 0x4e75)
    code.label("dos")
    code.data.extend(b"dos.library\0")
    code.label("template")
    code.data.extend(("VALUE/A," + ",".join(f"K{i}/S" for i in range(64))).encode() + b"\0")
    if len(code.data) & 1:
        code.data.append(0)
    code.label("array")
    code.data.extend(bytes(65 * 4))
    return code.finish()


def lowmemory():
    """$100-$1BF belongs to the program, while calls, traps and interrupts work."""
    code = Code()

    def verify(label):
        code.words(0x41f8, 0x0100, 0x702f)  # 48 longs, 47..0
        code.label(label)
        code.words(0xb098)
        code.relative(0x6600, "failed")
        code.relative(0x51c8, label)

    code.words(0x2c78, 4, 0x7e65)  # SysBase; step 101: what is written is read back
    code.words(0x41f8, 0x0100, 0x702f)
    code.label("fill")
    code.words(0x20c0)
    code.relative(0x51c8, "fill")
    verify("verify")

    code.words(0x7e66, 0x93c9, 0x4eae, -294, 0x4a80)  # 102: a library call, FindTask(NULL)
    code.relative(0x6700, "failed")

    code.words(0x7e67, 0x7a00, 0x2838, 0x0084)  # 103: TRAP #1 with the program's handler
    code.relative(0x41fa, "trap")
    code.words(0x21c8, 0x0084, 0x4e41, 0x21c4, 0x0084, 0x4a85)
    code.relative(0x6700, "failed")

    code.words(0x7e68)  # 104: a BLIT interrupt through SetIntVector()
    code.relative(0x43fa, "interrupt")
    code.relative(0x41fa, "count")
    code.words(0x2348, 14)
    code.relative(0x41fa, "server")
    code.words(0x2348, 18, 0x7006, 0x4eae, -162, 0x2800)
    code.custom(0x09c, 0x0040)
    code.custom(0x09a, 0xc040)
    code.custom(0x09c, 0x8040)
    code.words(0x7c7f)
    code.relative(0x47fa, "count")
    code.label("poll")
    code.words(0x4a93)
    code.relative(0x6600, "served")
    code.relative(0x51ce, "poll")
    code.label("served")
    code.custom(0x09a, 0x0040)
    code.words(0x2244, 0x7006, 0x4eae, -162, 0x4a93)  # put the old vector back
    code.relative(0x6700, "failed")

    code.words(0x7e69)  # 105: none of that touched the program's data
    verify("again")
    code.words(0x7e32)  # result 50
    code.label("failed")
    code.words(0x2007, 0x4e75)
    code.label("trap")
    code.words(0x5285, 0x4e73)  # ADDQ.L #1,D5; RTE
    code.label("server")
    code.words(0x5291)  # ADDQ.L #1,(A1)
    code.custom(0x09c, 0x0040)
    code.words(0x7000, 0x4e75)
    code.label("interrupt")
    code.data.extend(bytes(22))
    code.label("count")
    code.data.extend(bytes(4))
    return code.finish()


def cacheflush():
    """Cache instructions in supervisor mode, with a Line-F handler installed."""
    code = Code()
    code.words(0x2c78, 4, 0x7a00)  # SysBase; D5 counts the handler's calls
    code.relative(0x4bfa, "supervisor")
    code.words(0x4eae, -30, 0x2007, 0x4e75)  # Supervisor(A5); return D7
    code.label("supervisor")
    code.words(0x2c38, 0x002c)  # save the Line-F vector in D6
    code.relative(0x41fa, "handler")
    code.words(0x21c8, 0x002c)
    code.words(0x7e65)  # 101: the handler must not see these
    code.words(0xf4f8, 0xf4d8, 0xf468)  # CPUSHA BC; CINVA BC; CPUSHL DC,(A0)
    code.words(0x4a85)
    code.relative(0x6600, "done")
    code.words(0x7e66)  # 102: but it must see any other Line-F instruction, once
    code.words(0xfe00, 0x5385)
    code.relative(0x6600, "done")
    code.words(0x7e31)  # result 49
    code.label("done")
    code.words(0x21c6, 0x002c, 0x4e73)  # restore the vector; RTE
    code.label("handler")
    code.words(0x5285, 0x54af, 2, 0x4e73)  # count; skip the instruction; RTE
    return code.finish()


def open_library(code, name, target):
    code.words(0x2c78, 4, 0x7000)  # SysBase; any version
    code.relative(0x43fa, name)
    code.words(0x4eae, -552, target, 0x4a80)  # OpenLibrary; MOVEA.L D0,An; TST.L D0


def view():
    """ActiView follows LoadView(). A failure returns the step number in D7."""
    code = Code()
    # A2 screen, A3 GfxBase, A4 IntuitionBase, D4 the View found in ActiView
    actiview, load_view, wait_tof = 34, -222, -270

    def step(number):
        code.words(0x7e00 | number)

    def expect_null():
        code.words(0x4aab, actiview)  # TST.L ActiView(A3)
        code.relative(0x6600, "failed")

    def expect_saved():
        code.words(0xb8ab, actiview)  # CMP.L ActiView(A3),D4
        code.relative(0x6600, "failed")

    def expect_screen_viewport():
        code.words(0x2044, 0x43ea, 44, 0xb3d0)  # View(D4)->ViewPort == &Screen(A2)->ViewPort
        code.relative(0x6600, "failed")

    def load_null():
        code.words(0x93c9, 0x4eae, load_view)

    step(100)
    open_library(code, "graphics", 0x2640)
    code.relative(0x6700, "no_graphics")
    open_library(code, "intuition", 0x2840)
    code.relative(0x6700, "no_intuition")
    code.words(0x2c4c)
    code.relative(0x41fa, "newscreen")
    code.words(0x4eae, -198, 0x2440, 0x4a80)  # OpenScreen
    code.relative(0x6700, "no_screen")
    code.words(0x2c4b)  # A6 = GfxBase from here on

    step(101)  # before: a View that shows the program's screen
    code.words(0x282b, actiview)
    code.relative(0x6700, "failed")
    step(102)
    expect_screen_viewport()

    step(103)  # LoadView(NULL), also after the vertical blanks and when repeated
    load_null()
    expect_null()
    code.words(0x4eae, wait_tof, 0x4eae, wait_tof)
    expect_null()
    load_null()
    expect_null()

    step(104)  # restore the saved View
    code.words(0x2244, 0x4eae, load_view)
    expect_saved()
    step(105)
    expect_screen_viewport()

    step(106)  # a View of the program's own
    code.relative(0x41fa, "own_view")
    code.words(0x43ea, 44, 0x2089)  # own_view.ViewPort = &Screen->ViewPort
    code.relative(0x43fa, "own_view")
    code.words(0x4eae, load_view)
    code.relative(0x41fa, "own_view")
    code.words(0xb1eb, actiview)  # CMPA.L ActiView(A3),A0
    code.relative(0x6600, "failed")

    step(107)  # RethinkDisplay() shows Intuition's View again
    load_null()
    code.words(0x2c4c, 0x4eae, -390, 0x2c4b)
    expect_saved()
    expect_screen_viewport()

    step(108)  # closing the screen must not bring a View back or leave its ViewPort
    load_null()
    code.words(0x2c4c, 0x204a, 0x4eae, -66)  # CloseScreen(A2)
    code.words(0x2044, 0x4a90)  # TST.L View(D4)->ViewPort
    code.relative(0x6600, "no_screen")
    code.words(0x4aab, actiview)
    code.relative(0x6600, "no_screen")
    step(47)
    code.relative(0x6000, "no_screen")

    code.label("failed")
    code.words(0x2c4c, 0x204a, 0x4eae, -66)
    code.label("no_screen")
    code.words(0x2c78, 4, 0x224c, 0x4eae, -414)  # CloseLibrary(A4)
    code.label("no_intuition")
    code.words(0x2c78, 4, 0x224b, 0x4eae, -414)  # CloseLibrary(A3)
    code.label("no_graphics")
    code.words(0x2007, 0x4e75)
    code.label("graphics")
    code.data.extend(b"graphics.library\0\0")
    code.label("intuition")
    code.data.extend(b"intuition.library\0")
    code.label("newscreen")
    code.words(0, 0, 320, 200, 2, 0x0001, 0, 0x000f)  # CUSTOMSCREEN
    code.data.extend(bytes(16))
    code.label("own_view")
    code.data.extend(bytes(18))
    return code.finish()


def takeover():
    """LoadView(NULL) and nothing else: the caller looks at the native display."""
    code = Code()
    open_library(code, "graphics", 0x2c40)
    code.relative(0x6700, "failed")
    code.words(0x93c9, 0x4eae, -222)
    code.words(0x224e, 0x2c78, 4, 0x4eae, -414, 0x7030, 0x4e75)  # CloseLibrary; return 48
    code.label("failed")
    code.words(0x707f, 0x4e75)
    code.label("graphics")
    code.data.extend(b"graphics.library\0\0")
    return code.finish()


def paula(words, period, blocks, result, yields=False):
    """A square wave on channel 0, for a number of AUD0 interrupts. Waits by
    polling, or with WaitTOF() so that native tasks below it can run."""
    code = Code()
    if yields:
        open_library(code, "graphics", 0x2640)  # A3 = GfxBase
        code.relative(0x6700, "allocation_failed")
    size = words * 2
    code.words(0x2c78, 4, 0x203c)  # SysBase; MOVE.L #size,D0
    code.long(size)
    code.words(0x223c)
    code.long(0x10002)
    code.words(0x4eae, -198, 0x4a80)  # AllocMem(size, MEMF_CHIP|MEMF_CLEAR)
    code.relative(0x6700, "allocation_failed")
    code.words(0x2440, 0x204a, 0x303c, words // 2 - 1)  # A2, A0; D0 = pairs of words - 1
    code.label("fill")
    code.words(0x20fc, 0x4040, 0xc0c0)  # MOVE.L #$4040C0C0,(A0)+
    code.relative(0x51c8, "fill")
    code.custom(0x096, 0x0001)
    code.custom(0x09a, 0x0080)
    code.custom(0x09c, 0x0080)
    code.words(0x23ca)
    code.long(0x00dff0a0)  # MOVE.L A2,AUD0LC
    code.custom(0x0a4, words)
    code.custom(0x0a6, period)
    code.custom(0x0a8, 64)
    code.custom(0x096, 0x8201)
    code.words(0x7e00 | 0x7f, 0x3a3c, blocks - 1)  # D7 = 127; D5 = blocks - 1
    code.label("block")
    code.words(0x3c3c, 500 if yields else 20)  # D6, D4: a bounded wait
    code.label("outer")
    if yields:
        code.words(0x2c4b, 0x4eae, -270)  # WaitTOF
    code.words(0x383c, 0 if yields else 0xffff)
    code.label("poll")
    code.words(0x3039)
    code.long(0x00dff01e)
    code.words(0x0240, 0x0080)  # INTREQR & AUD0
    code.relative(0x6600, "played")
    code.relative(0x51cc, "poll")
    code.relative(0x51ce, "outer")
    code.relative(0x6000, "silence")
    code.label("played")
    code.custom(0x09c, 0x0080)
    code.relative(0x51cd, "block")
    code.words(0x7e00 | result)
    code.label("silence")
    code.custom(0x096, 0x0001)
    code.custom(0x0a8, 0)
    code.words(0x2c78, 4, 0x224a, 0x203c)
    code.long(size)
    code.words(0x4eae, -210, 0x2007, 0x4e75)  # FreeMem; return D7
    code.label("allocation_failed")
    code.words(0x707e, 0x4e75)
    code.label("graphics")
    code.data.extend(b"graphics.library\0\0")
    return code.finish()


def keyboard():
    """Forty key codes through the level 2 autovector, each acknowledged by hand:
    0x20 down, 0x20 up, 0x21 down... Returns 53 when all came in that order."""
    code = Code()
    ciaa = 0x00bfe001
    code.words(0x2c78, 4, 0x4eae, -132, 0x40c4, 0x007c, 0x0700)  # Forbid; SR in D4
    code.words(0x2a38, 0x0068)  # save autovector 2 in D5
    code.relative(0x41fa, "handler")
    code.words(0x21c8, 0x0068, 0x7e00, 0x7600)  # D7 = codes received, D3 = wrong ones
    code.words(0x13fc, 0x0088)
    code.long(ciaa + 0xd00)  # ICR: enable SP
    code.custom(0x09c, 0x0008)
    code.custom(0x09a, 0xc008)
    code.words(0x027c, 0xf8ff)
    code.label("wait")
    code.words(0x0c47, 40)  # the receiver of the frames ends a wait without end
    code.relative(0x6500, "wait")
    code.words(0x007c, 0x0700, 0x21c5, 0x0068, 0x46c4, 0x4eae, -138)  # Permit
    code.words(0x7035, 0x4a43)  # 53, TST.W D3
    code.relative(0x6700, "done")
    code.words(0x707f)
    code.label("done")
    code.words(0x4e75)
    code.label("handler")
    code.words(0x1039)
    code.long(ciaa + 0xd00)  # reading ICR clears it
    code.words(0x0800, 3)  # BTST #3,D0
    code.relative(0x6700, "leave")
    code.words(0x1239)
    code.long(ciaa + 0xc00)
    code.words(0x4601, 0xe219)  # NOT.B D1; ROR.B #1,D1
    code.words(0x3007, 0xe248, 0x0600, 0x0020)  # D0 = D7 / 2 + 0x20
    code.words(0x0807, 0)  # odd: a release
    code.relative(0x6700, "compare")
    code.words(0x0000, 0x0080)
    code.label("compare")
    code.words(0xb200)  # CMP.B D0,D1
    code.relative(0x6700, "right")
    code.words(0x5243)
    code.label("right")
    code.words(0x5247, 0x08f9, 6)  # count; BSET #6,CRA
    code.long(ciaa + 0xe00)
    code.words(0x343c, 200)  # over 85 microseconds
    code.label("pulse")
    code.relative(0x51ca, "pulse")
    code.words(0x08b9, 6)
    code.long(ciaa + 0xe00)
    code.label("leave")
    code.custom(0x09c, 0x0008)
    code.words(0x4e73)
    return code.finish()


def midi():
    """MIDI at 31250 baud through SERDAT: a SysEx message of 300 bytes, then 64 notes
    in running status with a clock after each. Returns 54."""
    stream = bytes([0xf0, *(i & 0x7f for i in range(1, 299)), 0xf7, 0x90])
    for i in range(64):
        stream += bytes([0x20 + i, 0x40, 0xf8])
    code = Code()
    code.custom(0x032, 112)
    code.custom(0x09a, 0x0001)
    code.relative(0x41fa, "stream")
    code.words(0x3e3c, len(stream) - 1)  # D7
    code.label("next")
    code.words(0x3039)
    code.long(0x00dff018)
    code.words(0x0800, 13)  # BTST #13,D0: TBE
    code.relative(0x6700, "next")
    code.words(0x303c, 0x0100, 0x1018, 0x33c0)  # stop bit; MOVE.B (A0)+,D0; to SERDAT
    code.long(0x00dff030)
    code.relative(0x51cf, "next")
    code.label("last")
    code.words(0x3039)
    code.long(0x00dff018)
    code.words(0x0800, 12)  # TSRE
    code.relative(0x6700, "last")
    code.words(0x3e3c, 2)  # two more video frames, which hand over the last bytes
    code.label("frame")
    code.custom(0x09c, 0x0020)
    code.label("wait")
    code.words(0x3039)
    code.long(0x00dff01e)
    code.words(0x0240, 0x0020)
    code.relative(0x6700, "wait")
    code.relative(0x51cf, "frame")
    code.words(0x7036, 0x4e75)
    code.label("stream")
    code.data.extend(stream + bytes(len(stream) & 1))
    return code.finish()


def general_midi():
    """A General MIDI player: what each video frame sends, and Paula's volume. First
    A4 on a flute, A5 on a trumpet and A2 on a bass; then 24 wood blocks, each together
    with a beep of Paula's on the left and a yellow screen; then a short tune. Returns 55.
    scripts/check-synth.py listens."""
    frames = {}

    def at(frame, *message, volume=None):
        entry = frames.setdefault(frame, [None, b""])
        entry[0] = volume if volume is not None else entry[0]
        entry[1] += bytes(message)

    def note(frame, length, channel, key, velocity=70):
        at(frame, 0x90 | channel, key, velocity)
        at(frame + length, 0x80 | channel, key, 0)

    at(0, 0xf0, 0x7e, 0x7f, 0x09, 0x01, 0xf7)  # General MIDI on
    for channel, program in enumerate((73, 56, 32, 0)):
        at(5, 0xc0 | channel, program)
    for i, key in enumerate((69, 81, 45)):
        note(50 + 60 * i, 50, i, key)
    for i in range(24):  # 23 frames apart: not a multiple of the synthesizer's blocks
        start = 250 + 23 * i
        note(start, 5, 9, 76, 50)
        at(start, volume=32)
        at(start + 3, volume=0)
    start = 850
    for bar, chord in enumerate(((60, 64, 67), (57, 60, 64), (53, 57, 60), (55, 59, 62))):
        note(start + 48 * bar, 44, 2, chord[0] - 24)
        for i in range(8):
            note(start + 48 * bar + 6 * i, 5, 3, chord[i % 3] + 12 * (i // 3 % 2), 55)
            note(start + 48 * bar + 6 * i, 2, 9, 36 if i % 4 == 0 else 42, 55)
    note(start + 192, 60, 3, 72)
    return player(frames, 127, paula=True)  # volume 32 is yellow, 0 is black


def player(frames, colour, paula):
    """A program that sends, in each video frame, the bytes of frames[number] = [level,
    message]. The level, if there is one, times `colour` is shown on the screen, and is also
    Paula's volume if `paula`. Returns 55."""
    last = max(frames) + 50
    data = bytearray()
    for frame in range(last + 1):
        level, message = frames.get(frame, (None, b""))
        data += bytes([0xff if level is None else level, len(message)]) + message
    data += b"\xfe\0"

    code = Code()
    allocate(code)
    code.words(0x24bc, 0x4040, 0xc0c0)
    code.custom(0x09a, 0x7fff)
    code.custom(0x096, 0x000f)
    code.words(0x23ca)
    code.long(0x00dff0a0)
    code.custom(0x0a4, 2)
    code.custom(0x0a6, 887)  # 1000 Hz
    code.custom(0x0a8, 0)
    code.custom(0x032, 112)
    code.custom(0x08e, 0x2c81)
    code.custom(0x090, 0x2cc1)
    code.custom(0x100, 0x0200)
    code.custom(0x180, 0)
    code.custom(0x096, 0x8201)
    code.relative(0x47fa, "music")  # A3
    code.label("frame")
    code.custom(0x09c, 0x0020)
    code.label("wait")
    code.words(0x3039)
    code.long(0x00dff01e)
    code.words(0x0240, 0x0020)
    code.relative(0x6700, "wait")
    code.words(0x7000, 0x101b, 0x0c00, 0x00fe)  # MOVEQ #0,D0; MOVE.B (A3)+,D0; CMPI.B #$FE,D0
    code.relative(0x6700, "end")
    code.words(0x0c00, 0x00ff)
    code.relative(0x6700, "same")
    if paula:
        code.words(0x33c0)
        code.long(0x00dff0a8)
    code.words(0xc0fc, colour, 0x33c0)  # MULU #colour,D0
    code.long(0x00dff180)
    code.label("same")
    code.words(0x7e00, 0x1e1b)  # D7 = bytes to send
    code.relative(0x6700, "frame")
    code.words(0x5347)  # SUBQ.W #1,D7
    code.label("send")
    code.words(0x3039)
    code.long(0x00dff018)
    code.words(0x0800, 13)
    code.relative(0x6700, "send")
    code.words(0x303c, 0x0100, 0x101b, 0x33c0)
    code.long(0x00dff030)
    code.relative(0x51cf, "send")
    code.relative(0x6000, "frame")
    code.label("end")
    code.custom(0x096, 0x000f)
    code.words(0x7e37)
    cleanup(code)
    code.label("music")
    code.data.extend(data + bytes(len(data) & 1))
    return code.finish()


def beacon():
    """A white screen and a tone together, a tenth of every second. Runs until
    stopped. The right side has a steady tone, where any gap can be heard.
    scripts/measure-playback.py looks and listens."""
    code = Code()
    allocate(code)
    code.words(0x24bc, 0x4040, 0xc0c0)
    code.custom(0x09a, 0x7fff)
    code.custom(0x096, 0x000f)
    code.words(0x23ca)
    code.long(0x00dff0a0)
    code.words(0x23ca)
    code.long(0x00dff0b0)
    for base in (0x0a0, 0x0b0):  # both sides, 1000 Hz
        code.custom(base + 4, 2)
        code.custom(base + 6, 887)
        code.custom(base + 8, 0 if base == 0x0a0 else 32)
    code.custom(0x08e, 0x2c81)
    code.custom(0x090, 0x2cc1)
    code.custom(0x100, 0x0200)
    code.custom(0x096, 0x8203)
    code.label("loop")
    for volume, colour, frames in ((64, 0x0fff, 5), (0, 0x0000, 45)):
        code.words(0x3a3c, frames - 1)
        code.custom(0x180, colour)
        code.custom(0x0a8, volume)
        code.label(f"frame{frames}")
        code.custom(0x09c, 0x0020)
        code.label(f"wait{frames}")
        code.words(0x3039)
        code.long(0x00dff01e)
        code.words(0x0240, 0x0020)
        code.relative(0x6700, f"wait{frames}")
        code.relative(0x51cd, f"frame{frames}")
    code.relative(0x6000, "loop")
    code.words(0x7e00)
    cleanup(code)
    return code.finish()


def main(output):
    output.mkdir(parents=True, exist_ok=True)
    for name, fixture in (("plain", plain), ("identity", identity),
                          ("blitter", blitter), ("copper", copper), ("irq", irq),
                          ("readargs", readargs), ("view", view), ("takeover", takeover),
                          ("cacheflush", cacheflush), ("lowmemory", lowmemory),
                          # 1000 Hz for a second; and three blocks of 0.35 seconds
                          ("sound", lambda: paula(2, 887, 1000, 51)),
                          ("beacon", beacon), ("keyboard", keyboard), ("midi", midi), ("general-midi", general_midi),
                          ("paula", lambda: paula(2048, 300, 3, 52, True))):
        (output / name).write_bytes(fixture())


if __name__ == "__main__":
    main(Path(sys.argv[1]))
