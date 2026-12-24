/* Bytes into messages, and messages back into the same bytes. */
#include "chipset_midi_stream.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;

#define CHECK(expr) do { \
    if (!(expr)) { \
        printf("FAIL %s:%d: %s\n", __func__, __LINE__, #expr); \
        failures++; \
    } \
} while (0)

static uint8_t sysex[MIDI_SYSEX_MOST];
static struct MidiStream stream;

/* The messages as text, for example "90 40 7f | f8 | ". */
static const char *feed(const uint8_t *bytes, size_t count)
{
    static char text[1024];
    struct MidiMessage message;
    char *end = text;

    *end = 0;
    for (size_t i = 0; i < count; i++) {
        if (!midi_stream_byte(&stream, bytes[i], &message))
            continue;
        const uint8_t *data = message.length != 0 ? message.bytes : message.sysex;
        uint32_t length = message.length != 0 ? message.length : message.sysex_length;
        for (uint32_t k = 0; k < length; k++)
            end += sprintf(end, "%02x ", data[k]);
        end += sprintf(end, "| ");
    }
    return text;
}

#define EXPECT(text, ...) do { \
    static const uint8_t bytes[] = {__VA_ARGS__}; \
    const char *got = feed(bytes, sizeof(bytes)); \
    if (strcmp(got, text) != 0) { \
        printf("FAIL line %d: %s\n", __LINE__, got); \
        failures++; \
    } \
} while (0)

static void test_messages(void)
{
    midi_stream_reset(&stream, sysex);
    EXPECT("90 40 7f | 80 40 00 | c1 05 | d2 10 | e3 00 40 | ",
        0x90, 0x40, 0x7f, 0x80, 0x40, 0, 0xc1, 5, 0xd2, 0x10, 0xe3, 0, 0x40);
    /* Running status, and across two pieces */
    EXPECT("90 40 7f | 90 41 7f | 90 42 00 | ", 0x90, 0x40, 0x7f, 0x41, 0x7f, 0x42, 0, 0x43);
    EXPECT("90 43 11 | c0 01 | c0 02 | ", 0x11, 0xc0, 1, 2);
    /* A clock between the bytes of a message, and inside SysEx */
    EXPECT("f8 | 91 40 01 | fe | f8 | f0 41 10 f7 | ", 0x91, 0xf8, 0x40, 1, 0xf0, 0xfe, 0x41, 0xf8, 0x10, 0xf7);
    EXPECT("f1 20 | f2 01 02 | f3 03 | f6 | ", 0xf1, 0x20, 0xf2, 1, 2, 0xf3, 3, 0xf6);
    CHECK(stream.stray == 0 && stream.cut == 0);
    /* System messages end running status. */
    EXPECT("90 40 01 | f6 | ", 0x90, 0x40, 1, 0xf6, 0x40, 1);
    CHECK(stream.stray == 2);
    /* SysEx without an end is not passed on; what follows is. */
    EXPECT("90 40 02 | ", 0xf0, 1, 2, 0x90, 0x40, 2, 0xf7);
    CHECK(stream.cut == 1 && stream.stray == 3);
}

static void test_long_sysex(void)
{
    struct MidiMessage message;

    midi_stream_reset(&stream, sysex);
    for (uint32_t length = MIDI_SYSEX_MOST - 1u; length <= MIDI_SYSEX_MOST + 5u; length++) {
        bool passed = false;
        midi_stream_byte(&stream, 0xf0, &message);
        for (uint32_t i = 0; i < length - 2u; i++)
            CHECK(!midi_stream_byte(&stream, i & 0x7f, &message));
        passed = midi_stream_byte(&stream, 0xf7, &message);
        CHECK(passed == (length <= MIDI_SYSEX_MOST));
        CHECK(!passed || (message.sysex_length == length && message.sysex[length - 1u] == 0xf7));
    }
    CHECK(stream.cut == 5);
}

/* Any bytes at all: messages always have the right form. */
static void test_noise(void)
{
    struct MidiMessage message;

    srand(1);
    midi_stream_reset(&stream, sysex);
    for (int i = 0; i < 2000000; i++) {
        if (!midi_stream_byte(&stream, rand() >> 7, &message))
            continue;
        if (message.length != 0) {
            CHECK(message.bytes[0] >= 0x80 && message.bytes[0] != 0xf0 && message.bytes[0] != 0xf7);
            CHECK(message.length <= 3 && (message.bytes[1] | message.bytes[2]) < 0x80);
        } else {
            CHECK(message.sysex_length >= 2 && message.sysex[0] == 0xf0 &&
                message.sysex[message.sysex_length - 1u] == 0xf7);
            for (uint32_t k = 1; k + 1 < message.sysex_length; k++)
                CHECK(message.sysex[k] < 0x80);
        }
    }
}

int main(void)
{
    test_messages();
    test_long_sysex();
    test_noise();
    if (failures == 0)
        printf("PASS MIDI stream\n");
    return failures != 0;
}
