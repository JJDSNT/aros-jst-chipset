#include "chipset_native.h"

#include <proto/exec.h>
#include <proto/chipset.h>

enum ChipsetConnectResult chipset_native_connect(struct ChipsetConnection *connection,
    enum ChipsetProfile requested_profile)
{
    if (connection == NULL || connection->library != NULL ||
        connection->provider != NULL) {
        return CHIPSET_CONNECT_INVALID;
    }
    if (requested_profile == CHIPSET_PROFILE_EXISTING) {
        return CHIPSET_CONNECT_DISABLED;
    }
    if (requested_profile != CHIPSET_PROFILE_RIGEL) {
        return CHIPSET_CONNECT_INVALID;
    }
    /* Local base: no autoinit or process-global provider selection. */
    struct Library *ChipsetBase = OpenLibrary((CONST_STRPTR)"chipset.library", 1);
    if (ChipsetBase == NULL) {
        return CHIPSET_CONNECT_UNAVAILABLE;
    }
    const struct ChipsetProvider *provider =
        ChipsetGetInterface(CHIPSET_PROVIDER_ABI, sizeof(struct ChipsetProvider));
    if (provider == NULL || provider->abi != CHIPSET_PROVIDER_ABI ||
        provider->size != sizeof(*provider) || provider->open == NULL ||
        provider->close == NULL || provider->reset == NULL || provider->state == NULL ||
        provider->sync == NULL || provider->read == NULL || provider->write == NULL ||
        provider->frame == NULL || provider->sound_rate == NULL || provider->sound_read == NULL) {
        CloseLibrary(ChipsetBase);
        return CHIPSET_CONNECT_INCOMPATIBLE;
    }
    connection->library = ChipsetBase;
    connection->provider = provider;
    return CHIPSET_CONNECT_ACTIVE;
}

void chipset_native_disconnect(struct ChipsetConnection *connection)
{
    if (connection != NULL) {
        if (connection->library != NULL) {
            CloseLibrary(connection->library);
        }
        connection->library = NULL;
        connection->provider = NULL;
    }
}
