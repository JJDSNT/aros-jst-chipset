#ifndef M68KEMU_PROVIDER_H
#define M68KEMU_PROVIDER_H

#include <exec/types.h>

struct M68KEmuContext;
struct M68KChipsetProvider;

#ifdef __cplusplus
extern "C" {
#endif

LONG m68k_provider_select(struct M68KEmuContext *ctx);
void m68k_provider_start(struct M68KEmuContext *ctx);
void m68k_provider_close(struct M68KEmuContext *ctx);
void m68k_provider_cycles(struct M68KEmuContext *ctx, UQUAD cpu_cycles);
void m68k_provider_refresh(struct M68KEmuContext *ctx);
void m68k_provider_ack(struct M68KEmuContext *ctx, UWORD mask);
BOOL m68k_provider_read(struct M68KEmuContext *ctx, ULONG addr, UBYTE size, ULONG *value);
BOOL m68k_provider_write(struct M68KEmuContext *ctx, ULONG addr, UBYTE size, ULONG value);

#ifdef __cplusplus
}
#endif

#endif
