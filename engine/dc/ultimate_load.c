/* the Ultimate area's loader (ultimate_load.h) */
#include <shinobi.h>
#include <sg_xpt.h>
#include <string.h>

#include "engine/dc/ultimate_load.h"
#include "system/areas.h"
#include "system/sbinit.h"

#define TRIES 3
#define SECTOR 2048

/* the area's parts, from config/1st_read/image.ld */
extern Uint8 ultimate_start[], ultimate_end[];
extern Uint8 ultimate_bss_start[], ultimate_bss_end[];

void ultimate_load(void)
{
    GDFS file = NULL;
    Sint32 size = 0;
    Sint32 sectors;
    int tries;

    for (tries = TRIES; tries > 0 && file == NULL; tries--) {
        file = gdFsOpen("ULTIMATE.BIN", NULL);
    }
    if (file != NULL) {
        gdFsGetFileSize(file, &size);
    }
    sectors = (size + SECTOR - 1) / SECTOR;
    /* whole sectors land in the area: they may run into its BSS, which is
     * cleared after, but not past the area */
    if (file == NULL || size != ultimate_end - ultimate_start ||
        ultimate_start + sectors * SECTOR > ULTIMATE_AREA_END) {
        if (file != NULL) {
            gdFsClose(file);
        }
        sbExitSystem();
        syBtExit();
    }
    for (tries = TRIES; tries > 0; tries--) {
        if (gdFsRead(file, sectors, ultimate_start) == GDD_ERR_OK) {
            break;
        }
    }
    gdFsClose(file);
    if (tries == 0) {
        sbExitSystem();
        syBtExit();
    }
    memset(ultimate_bss_start, 0,
           (Uint32)(ultimate_bss_end - ultimate_bss_start));
}
