#include "chipset_native.h"

#include <proto/exec.h>
#include <proto/chipset.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void unused_dma_changed(void *opaque, uint32_t address, uint32_t size)
{
    (void)opaque;
    (void)address;
    (void)size;
}

static void unused_set_ipl(void *opaque, uint8_t level)
{
    (void)opaque;
    (void)level;
}

static BOOL loaded(void)
{
    Forbid();
    BOOL found = FindName(&SysBase->LibList, (CONST_STRPTR)"chipset.library") != NULL;
    Permit();
    return found;
}

int main(int argc, char **argv)
{
    if (argc != 2) {
        return 20;
    }
    struct ChipsetConnection connection = {0};
    const char *mode = argv[1];
    BOOL loaded_before = loaded();
    BOOL ok = FALSE;
    if (strcmp(mode, "disabled") == 0) {
        BOOL was_loaded = loaded();
        ok = chipset_native_connect(&connection, CHIPSET_PROFILE_EXISTING) == CHIPSET_CONNECT_DISABLED &&
            connection.library == NULL && connection.provider == NULL && loaded() == was_loaded;
    } else if (strcmp(mode, "missing") == 0) {
        ok = !loaded() &&
            chipset_native_connect(&connection, CHIPSET_PROFILE_RIGEL) == CHIPSET_CONNECT_UNAVAILABLE &&
            connection.library == NULL && connection.provider == NULL;
    } else if (strcmp(mode, "invalid") == 0) {
        BOOL was_loaded = loaded();
        ok = chipset_native_connect(&connection, (enum ChipsetProfile)99) == CHIPSET_CONNECT_INVALID &&
            connection.library == NULL && connection.provider == NULL && loaded() == was_loaded;
    } else if (strcmp(mode, "active") == 0) {
        ok = chipset_native_connect(&connection, CHIPSET_PROFILE_RIGEL) == CHIPSET_CONNECT_ACTIVE &&
            loaded() && connection.provider != NULL;
    } else if (strcmp(mode, "incompatible") == 0) {
        ok = chipset_native_connect(&connection, CHIPSET_PROFILE_RIGEL) == CHIPSET_CONNECT_INCOMPATIBLE &&
            connection.library == NULL && connection.provider == NULL;
    } else if (strcmp(mode, "negotiation") == 0) {
        if (chipset_native_connect(&connection, CHIPSET_PROFILE_RIGEL) == CHIPSET_CONNECT_ACTIVE) {
            struct Library *ChipsetBase = connection.library;
            ok = ChipsetGetInterface(CHIPSET_PROVIDER_ABI + 1u, sizeof(struct ChipsetProvider)) == NULL &&
                ChipsetGetInterface(CHIPSET_PROVIDER_ABI, sizeof(struct ChipsetProvider) - 1u) == NULL;
        }
    } else if (strcmp(mode, "mixed") == 0) {
        if (chipset_native_connect(&connection, CHIPSET_PROFILE_RIGEL) == CHIPSET_CONNECT_ACTIVE) {
            uint8_t *ram = calloc(1, 0x100000u);
            struct ChipsetConfig active_config = {
                .profile = CHIPSET_PROFILE_RIGEL, .chip_ram = ram,
                .chip_ram_size = 0x100000u, .dma_changed = unused_dma_changed,
                .set_ipl = unused_set_ipl
            };
            struct ChipsetConfig existing_config = {0};
            Chipset *active = connection.provider->open(&active_config);
            Chipset *existing = connection.provider->open(&existing_config);
            struct ChipsetConnection disabled = {0};
            UWORD opens = connection.library->lib_OpenCnt;
            uint32_t sentinel = 0xdeadbeefu;
            ok = active != NULL && existing != NULL &&
                chipset_native_connect(&disabled, CHIPSET_PROFILE_EXISTING) == CHIPSET_CONNECT_DISABLED &&
                disabled.library == NULL && disabled.provider == NULL &&
                connection.library->lib_OpenCnt == opens &&
                connection.provider->write(active, 0u, 0x00dff180u, 2u, 0x0123u) == CHIPSET_ACCESS_HANDLED &&
                connection.provider->read(existing, 0u, 0x00dff180u, 2u, &sentinel) == CHIPSET_ACCESS_UNMAPPED &&
                sentinel == 0xdeadbeefu;
            connection.provider->close(active);
            connection.provider->close(existing);
            free(ram);
        }
    } else if (strcmp(mode, "expunge") == 0) {
        if (chipset_native_connect(&connection, CHIPSET_PROFILE_RIGEL) == CHIPSET_CONNECT_ACTIVE) {
            Forbid();
            RemLibrary(connection.library);
            chipset_native_disconnect(&connection);
            ok = !loaded();
            Permit();
        }
    }
    chipset_native_disconnect(&connection);
    printf("ACTIVATION %s %s loaded_before=%d loaded_after=%d\n",
        mode, ok ? "PASS" : "FAIL", (int)loaded_before, (int)loaded());
    return ok ? 0 : 20;
}
