/* the PC test's stand-in for Shinobi's G2 library */
#ifndef FAKE_SG_SYG2_H
#define FAKE_SG_SYG2_H
#include "sg_xpt.h"

typedef enum {
    SYE_G2_ERR_NOTHING,
    SYE_G2_ERR_DMA_ALREADY_OPEN,
    SYE_G2_ERR_DMA_BUSY
} SYE_G2_ERR;
typedef enum { SYE_G2_DATA_WIDTH_32BIT = 4 } SYE_G2_DATA_WIDTH;
typedef enum { SYE_G2_ADR_MODE_FIX, SYE_G2_ADR_MODE_ADD } SYE_G2_ADR_MODE;
typedef enum { SYE_G2_DMA_TYPE_AICA } SYE_G2_DMA_TYPE;
typedef enum { SYE_G2_DMA_DIR_ROOT_TO_G2 } SYE_G2_DMA_DIR;
typedef enum { SYE_G2_DMA_TRIGGER_CPU } SYE_G2_DMA_TRIGGER;
typedef void *SYG2DMA;
typedef void (*SYE_G2_CALLBACK_FUNC)(void *arg);

SYE_G2_ERR syG2Read(void *g2_adr, void *buf_ptr, SYE_G2_DATA_WIDTH width,
                    Sint32 num, SYE_G2_ADR_MODE src_mode,
                    SYE_G2_ADR_MODE dst_mode);
SYE_G2_ERR syG2Write(void *buf_ptr, void *g2_adr, SYE_G2_DATA_WIDTH width,
                     Sint32 num, SYE_G2_ADR_MODE src_mode,
                     SYE_G2_ADR_MODE dst_mode);
SYE_G2_ERR syG2DmaOpen(SYG2DMA *handle, SYE_G2_DMA_TYPE type);
SYE_G2_ERR syG2DmaClose(SYG2DMA handle);
SYE_G2_ERR syG2DmaSetPrm(SYG2DMA handle, void *g2_adr, void *root_bus_adr,
                         Sint32 sz, SYE_G2_DMA_DIR dir, Bool transfer_ctl,
                         Bool suspend_mode, SYE_G2_CALLBACK_FUNC callback,
                         void *arg);
SYE_G2_ERR syG2DmaTrigger(SYG2DMA handle, SYE_G2_DMA_TRIGGER trigger);

#endif
