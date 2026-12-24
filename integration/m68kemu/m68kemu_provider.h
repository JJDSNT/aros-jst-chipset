#ifndef M68KEMU_PROVIDER_H
#define M68KEMU_PROVIDER_H

#include <exec/types.h>

#define M68KEMU_PROVIDER_CHIP_RAM 0x100000u

struct M68KEmuContext;
struct M68KChipsetProvider;

#ifdef __cplusplus
extern "C" {
#endif

LONG m68k_provider_select(struct M68KEmuContext *ctx);
void m68k_provider_start(struct M68KEmuContext *ctx);
void m68k_provider_close(struct M68KEmuContext *ctx);
void m68k_provider_cycles(struct M68KEmuContext *ctx, UQUAD cpu_cycles);
/* Brings the chipset to the CPU's time. Call it before native code writes Chip RAM. */
void m68k_provider_catch_up(struct M68KEmuContext *ctx);
void m68k_provider_refresh(struct M68KEmuContext *ctx);
void m68k_provider_ack(struct M68KEmuContext *ctx, UWORD mask);
BOOL m68k_provider_read(struct M68KEmuContext *ctx, ULONG addr, UBYTE size, ULONG *value);
BOOL m68k_provider_write(struct M68KEmuContext *ctx, ULONG addr, UBYTE size, ULONG value);

#ifdef __cplusplus
}
#endif

#endif
