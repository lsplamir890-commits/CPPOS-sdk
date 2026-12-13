#include <stdint.h>
#include <stddef.h>
#include "ahci.h"
#include "fis.h"
#include "utils.h"

#define ATA_DEV_BUSY 0x80
#define ATA_DEV_DRQ  0x08

extern void *memset(void *s, int c, size_t n);
extern void *memcpy(void *dest, const void *src, size_t n);
extern uint64_t ahci_virt_to_phys(void *ptr);
extern uint8_t ahci_clb_buf[1024];
extern uint8_t ahci_ctba_buf[32][256];

__attribute__((aligned(4096))) static uint8_t write_dma_bounce[4096];


int sata_write(HBA_PORT *port, uint32_t startl, uint32_t starth, uint32_t count, uint16_t *buf)
{
    uint64_t lba = ((uint64_t)starth << 32) | startl;
    const uint8_t *src = (const uint8_t *)buf;

    while (count > 0) {
        uint32_t chunk = (count > 8) ? 8 : count;


        memcpy(write_dma_bounce, src, chunk * 512);

        port->is = (uint32_t)-1;
        int slot = find_cmdslot(port);
        if (slot == -1) return 0;

        HBA_CMD_HEADER *cmdheader = (HBA_CMD_HEADER *)ahci_clb_buf;
        cmdheader += slot;
        cmdheader->cfl = sizeof(FIS_REG_H2D) / sizeof(uint32_t);
        cmdheader->w = 1; // Write to device
        cmdheader->c = 0;
        cmdheader->p = 0;
        cmdheader->prdtl = 1;


        HBA_CMD_TBL *cmdtbl = (HBA_CMD_TBL *)ahci_ctba_buf[slot];
        memset(cmdtbl, 0, sizeof(HBA_CMD_TBL));

        uint64_t bounce_phys = ahci_virt_to_phys(write_dma_bounce);
        cmdtbl->prdt_entry[0].dba  = (uint32_t)(bounce_phys & 0xFFFFFFFF);
        cmdtbl->prdt_entry[0].dbau = (uint32_t)(bounce_phys >> 32);
        cmdtbl->prdt_entry[0].dbc  = (chunk * 512) - 1;
        cmdtbl->prdt_entry[0].i    = 1;

        FIS_REG_H2D *cmdfis = (FIS_REG_H2D *)(&cmdtbl->cfis);
        cmdfis->fis_type = FIS_TYPE_REG_H2D;
        cmdfis->c = 1;
        cmdfis->command = ATA_CMD_WRITE_DMA_EX;

        cmdfis->lba0 = (uint8_t)(lba & 0xFF);
        cmdfis->lba1 = (uint8_t)((lba >> 8) & 0xFF);
        cmdfis->lba2 = (uint8_t)((lba >> 16) & 0xFF);
        cmdfis->device = 1 << 6; // LBA mode

        cmdfis->lba3 = (uint8_t)((lba >> 24) & 0xFF);
        cmdfis->lba4 = (uint8_t)((lba >> 32) & 0xFF);
        cmdfis->lba5 = (uint8_t)((lba >> 40) & 0xFF);

        cmdfis->countl = chunk & 0xFF;
        cmdfis->counth = (chunk >> 8) & 0xFF;

        int spin = 0;
        while ((port->tfd & (ATA_DEV_BUSY | ATA_DEV_DRQ)) && spin < 1000000) {
            spin++;
        }
        if (spin == 1000000) return 0;

        port->ci = (1U << slot);

        while (1) {
            if ((port->ci & (1U << slot)) == 0) break;
            if (port->is & HBA_PxIS_TFES) return 0;
        }
        if (port->is & HBA_PxIS_TFES) return 0;

        src   += chunk * 512;
        lba   += chunk;
        count -= chunk;
    }

    return 1;
}
