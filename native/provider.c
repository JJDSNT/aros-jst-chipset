#include <exec/types.h>
#include "chipset_provider.h"

static const struct ChipsetProvider provider = {
    .abi = CHIPSET_PROVIDER_ABI,
    .size = sizeof(struct ChipsetProvider),
    .open = chipset_open,
    .close = chipset_close,
    .reset = chipset_reset,
    .state = chipset_state,
    .sync = chipset_sync,
    .read = chipset_read,
    .write = chipset_write,
    .frame = chipset_frame,
    .sound_rate = chipset_sound_rate,
    .sound_read = chipset_sound_read,
    .key = chipset_key
};

APTR ChipsetGetInterface(ULONG abi, ULONG size)
{
    if (abi != provider.abi || size != provider.size) {
        return NULL;
    }
    return (APTR)&provider;
}
