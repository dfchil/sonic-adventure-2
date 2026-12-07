/* the PC test's stand-in for Shinobi's interrupt chains, and for the level 4
 * mask register the layer writes */
#ifndef FAKE_SG_CHAIN_H
#define FAKE_SG_CHAIN_H
#include "sg_xpt.h"

#define SYD_CHAIN_EVENT_IML4_EXT 0x0b00
typedef Uint32 SYCHAIN;

SYCHAIN syChainAddHandler(Sint16 event, void (*isr)(void *), Uint32 priority,
                          void *arg);
void syChainDeleteHandler(SYCHAIN chain);

void fake_source(int on);
#define AFX_SHINOBI_SOURCE(on) fake_source(on)

#endif
