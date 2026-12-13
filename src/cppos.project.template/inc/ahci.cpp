#include <stdint.h>
#include <stddef.h>
#include "limine.h"
#include "stdlib.hpp"

extern "C" {
    #include "ahci.h"
    void *memset(void *s, int c, size_t n);
}

// Limine requests to get HHDM offset and Kernel physical/virtual base addresses
__attribute__((used, section(".limine_requests")))
static volatile struct limine_hhdm_request ahci_hhdm_req = {
    .id = LIMINE_HHDM_REQUEST_ID,
    .revision = 0
};

__attribute__((used, section(".limine_requests")))
static volatile struct limine_executable_address_request ahci_kaddr_req = {
    .id = LIMINE_EXECUTABLE_ADDRESS_REQUEST_ID,
    .revision = 0
};


// Global active SATA port & HHDM offset used by diskio.c, read.c, write.c
extern "C" HBA_PORT *active_sata_port = nullptr;
extern "C" uint64_t ahci_hhdm_offset = 0;

// 4KB-aligned static DMA structures
extern "C" {
    alignas(4096) uint8_t ahci_clb_buf[1024];
    alignas(4096) uint8_t ahci_fb_buf[256];
    alignas(4096) uint8_t ahci_ctba_buf[32][256];
}


// Static page tables for mapping BAR5 MMIO
alignas(4096) static uint64_t ahci_pdpt[512] = {};
alignas(4096) static uint64_t ahci_pd[512] = {};
alignas(4096) static uint64_t ahci_pt[512] = {};

extern "C" uint64_t ahci_virt_to_phys(void *ptr) {
    uint64_t virt = reinterpret_cast<uint64_t>(ptr);
    uint64_t k_virt = ahci_kaddr_req.response->virtual_base;
    uint64_t k_phys = ahci_kaddr_req.response->physical_base;

    if (virt >= k_virt) {
        return virt - k_virt + k_phys;
    }
    return virt - ahci_hhdm_offset;
}

static void map_mmio(uint64_t phys, size_t size) {
    uint64_t cr3;
    asm volatile("mov %%cr3, %0" : "=r"(cr3));
    uint64_t *pml4 = reinterpret_cast<uint64_t *>((cr3 & ~0xFFFULL) + ahci_hhdm_offset);

    uint64_t virt = (phys & ~0xFFFULL) + ahci_hhdm_offset;
    size_t pml4_i = (virt >> 39) & 0x1FF;
    size_t pdpt_i = (virt >> 30) & 0x1FF;
    size_t pd_i   = (virt >> 21) & 0x1FF;

    if (!(pml4[pml4_i] & 1)) pml4[pml4_i] = ahci_virt_to_phys(ahci_pdpt) | 3;
    uint64_t *p_pdpt = reinterpret_cast<uint64_t *>((pml4[pml4_i] & ~0xFFFULL) + ahci_hhdm_offset);

    if (!(p_pdpt[pdpt_i] & 1)) p_pdpt[pdpt_i] = ahci_virt_to_phys(ahci_pd) | 3;
    uint64_t *p_pd = reinterpret_cast<uint64_t *>((p_pdpt[pdpt_i] & ~0xFFFULL) + ahci_hhdm_offset);

    // If Limine already mapped this as a 2MB huge page, just set CacheDisable and return
    if (p_pd[pd_i] & (1ULL << 7)) {
        p_pd[pd_i] |= (1ULL << 4);
        asm volatile("invlpg (%0)" : : "r"(virt) : "memory");
        return;
    }

    if (!(p_pd[pd_i] & 1)) p_pd[pd_i] = ahci_virt_to_phys(ahci_pt) | 3;
    uint64_t *p_pt = reinterpret_cast<uint64_t *>((p_pd[pd_i] & ~0xFFFULL) + ahci_hhdm_offset);

    for (size_t off = 0; off < size; off += 4096) {
        uint64_t p = (phys + off) & ~0xFFFULL;
        uint64_t v = p + ahci_hhdm_offset;
        size_t pt_i = (v >> 12) & 0x1FF;
        p_pt[pt_i] = p | (1ULL << 0) | (1ULL << 1) | (1ULL << 4); // Present | RW | CacheDisable
        asm volatile("invlpg (%0)" : : "r"(v) : "memory");
    }
}


static inline void outl(uint16_t port, uint32_t val) {
    asm volatile("outl %0, %1" : : "a"(val), "Nd"(port));
}
static inline uint32_t inl(uint16_t port) {
    uint32_t ret;
    asm volatile("inl %1, %0" : "=a"(ret) : "Nd"(port));
    return ret;
}

static uint32_t pci_read32(uint8_t bus, uint8_t slot, uint8_t func, uint8_t offset) {
    uint32_t addr = (1U << 31) | ((uint32_t)bus << 16) | ((uint32_t)slot << 11)

                  | ((uint32_t)func << 8) | (offset & 0xFC);
    outl(0xCF8, addr);
    return inl(0xCFC);
}

static void pci_write32(uint8_t bus, uint8_t slot, uint8_t func, uint8_t offset, uint32_t val) {
    uint32_t addr = (1U << 31) | ((uint32_t)bus << 16) | ((uint32_t)slot << 11)

                  | ((uint32_t)func << 8) | (offset & 0xFC);
    outl(0xCF8, addr);
    outl(0xCFC, val);
}

static void stop_cmd(HBA_PORT *port) {
    port->cmd &= ~(1U << 0); // Clear ST
    port->cmd &= ~(1U << 4); // Clear FRE
    while (true) {
        if (port->cmd & (1U << 14)) continue; // FR
        if (port->cmd & (1U << 15)) continue; // CR
        break;
    }
}

static void start_cmd(HBA_PORT *port) {
    while (port->cmd & (1U << 15)); // Wait until CR is cleared
    port->cmd |= (1U << 4); // Set FRE
    port->cmd |= (1U << 0); // Set ST
}

extern "C" int ahci_init(void) {
    if (!ahci_hhdm_req.response || !ahci_kaddr_req.response) {
        KernelConsole::Panic("unknown");
        return 0;
    }

    ahci_hhdm_offset = ahci_hhdm_req.response->offset;
    uint32_t abar_phys = 0;

    std::cout("Scanning PCI bus...\r\n");

    // 1. Scan PCI bus for AHCI controller (Class 0x01, Subclass 0x06, ProgIF 0x01)
    for (uint16_t bus = 0; bus < 256 && !abar_phys; bus++) {
        for (uint8_t slot = 0; slot < 32 && !abar_phys; slot++) {
            for (uint8_t func = 0; func < 8; func++) {
                uint32_t vendor = pci_read32(bus, slot, func, 0x00);
                if ((vendor & 0xFFFF) == 0xFFFF) continue;

                uint32_t class_reg = pci_read32(bus, slot, func, 0x08);
                uint8_t base_class = (class_reg >> 24) & 0xFF;
                uint8_t sub_class  = (class_reg >> 16) & 0xFF;
                uint8_t prog_if    = (class_reg >> 8)  & 0xFF;

                if (base_class == 0x01 && sub_class == 0x06 && prog_if == 0x01) {
                    uint32_t cmd = pci_read32(bus, slot, func, 0x04);
                    cmd |= (1 << 1) | (1 << 2); // Enable Memory Space + Bus Master
                    pci_write32(bus, slot, func, 0x04, cmd);

                    abar_phys = pci_read32(bus, slot, func, 0x24) & ~0xFFFU; // BAR5
                    std::cout("Found SATA controller on PCI bus\r\n");
                    break;
                }
            }
        }
    }

    if (!abar_phys) {
        KernelConsole::Panic("NO SATA DRIVE FOUND");
        return 0;
    }

    // 2. Map BAR5 MMIO & enable AHCI mode
    map_mmio(abar_phys, 0x2000);
    HBA_MEM *abar = reinterpret_cast<HBA_MEM *>(static_cast<uintptr_t>(abar_phys + ahci_hhdm_offset));
    abar->ghc |= (1U << 31); // AE (AHCI Enable)

    // 3. Find first implemented SATA drive (signature 0x00000101)
    uint32_t pi = abar->pi;
    for (int i = 0; i < 32; i++) {
        if (pi & (1U << i)) {
            HBA_PORT *port = &abar->ports[i];
            uint32_t ssts = port->ssts;
            uint8_t det = ssts & 0x0F;
            uint8_t ipm = (ssts >> 8) & 0x0F;

            if (det == 3 && ipm == 1 && port->sig == 0x00000101) {
                char msg[] = "Starting sata driver in port 00...\r\n";
                msg[29] = '0' + (i / 10);
                msg[30] = '0' + (i % 10);
                std::cout(static_cast<const char *>(msg));

                stop_cmd(port);

                memset(ahci_clb_buf, 0, sizeof(ahci_clb_buf));
                memset(ahci_fb_buf, 0, sizeof(ahci_fb_buf));
                memset(ahci_ctba_buf, 0, sizeof(ahci_ctba_buf));

                uint64_t clb_phys = ahci_virt_to_phys(ahci_clb_buf);
                uint64_t fb_phys  = ahci_virt_to_phys(ahci_fb_buf);

                port->clb  = static_cast<uint32_t>(clb_phys & 0xFFFFFFFF);
                port->clbu = static_cast<uint32_t>(clb_phys >> 32);
                port->fb   = static_cast<uint32_t>(fb_phys & 0xFFFFFFFF);
                port->fbu  = static_cast<uint32_t>(fb_phys >> 32);

                HBA_CMD_HEADER *cmdheader = reinterpret_cast<HBA_CMD_HEADER *>(ahci_clb_buf);
                for (int slot = 0; slot < 32; slot++) {
                    cmdheader[slot].prdtl = 8;
                    uint64_t ctba_phys = ahci_virt_to_phys(ahci_ctba_buf[slot]);
                    cmdheader[slot].ctba  = static_cast<uint32_t>(ctba_phys & 0xFFFFFFFF);
                    cmdheader[slot].ctbau = static_cast<uint32_t>(ctba_phys >> 32);
                }

                start_cmd(port);
                active_sata_port = port;
                std::cout("Ready!\r\n");
                return 1;
            }
        }
    }

    KernelConsole::Panic("Controller found but no drive attached");
    return 0;
}
