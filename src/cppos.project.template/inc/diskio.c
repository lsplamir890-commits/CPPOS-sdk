#include <stdint.h>
#include "ff.h"
#include "diskio.h"
#include "ahci.h"
#include "read.h"
#include "write.h"

// Set this to your detected SATA port during AHCI initialization
extern HBA_PORT *active_sata_port;

DSTATUS disk_status (
    BYTE pdrv
)
{
    if (pdrv == 0 && active_sata_port != 0) {
        return 0;
    }
    return STA_NOINIT;
}

DSTATUS disk_initialize (
    BYTE pdrv
)
{
    if (pdrv == 0 && active_sata_port != 0) {
        return 0;
    }
    return STA_NOINIT;
}

DRESULT disk_read (
    BYTE pdrv,
    BYTE *buff,
    LBA_t sector,
    UINT count
)
{
    if (pdrv != 0 || active_sata_port == 0) {
        return RES_PARERR;
    }

    uint32_t startl = (uint32_t)(sector & 0xFFFFFFFF);
    uint32_t starth = (uint32_t)((uint64_t)sector >> 32);

    int ok = sata_read(active_sata_port, startl, starth, (uint32_t)count, (uint16_t *)buff);
    return ok ? RES_OK : RES_ERROR;
}

#if FF_FS_READONLY == 0

DRESULT disk_write (
    BYTE pdrv,
    const BYTE *buff,
    LBA_t sector,
    UINT count
)
{
    if (pdrv != 0 || active_sata_port == 0) {
        return RES_PARERR;
    }

    uint32_t startl = (uint32_t)(sector & 0xFFFFFFFF);
    uint32_t starth = (uint32_t)((uint64_t)sector >> 32);

    int ok = sata_write(active_sata_port, startl, starth, (uint32_t)count, (uint16_t *)buff);
    return ok ? RES_OK : RES_ERROR;
}

#endif

DRESULT disk_ioctl (
    BYTE pdrv,
    BYTE cmd,
    void *buff
)
{
    if (pdrv != 0) {
        return RES_PARERR;
    }

    switch (cmd) {
        case GET_SECTOR_COUNT:
            *(LBA_t*)buff = 131072; 
            return RES_OK;

        case CTRL_SYNC:
            return RES_OK;

        case GET_SECTOR_SIZE:
            *(WORD*)buff = 512;
            return RES_OK;

        case GET_BLOCK_SIZE:
            *(DWORD*)buff = 1;
            return RES_OK;
    }

    return RES_PARERR;
}
