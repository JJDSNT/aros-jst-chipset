/* Negative control using the same vector layout, refusing this private ABI. */
#include <exec/types.h>

APTR ChipsetGetInterface(ULONG abi, ULONG size)
{
    (void)abi;
    (void)size;
    return NULL;
}
