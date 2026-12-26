#pragma once
#include <stdint.h>
#include <stddef.h>
#include "limine.h"
#include "stdlib.hpp"
#include "idt.hpp"

extern volatile struct limine_hhdm_request ahci_hhdm_req;
extern "C" uint64_t ahci_virt_to_phys(void *ptr);
extern "C" uint64_t ahci_hhdm_offset;

namespace usb_common {

struct __attribute__((packed)) SetupPkt {
    uint8_t  bmRequestType;
    uint8_t  bRequest;
    uint16_t wValue;
    uint16_t wIndex;
    uint16_t wLength;
};

inline uint8_t  repeat_usage   = 0u;
inline uint64_t repeat_next_ts = 0ULL;

inline uint64_t read_tsc() {
    uint32_t lo = 0u, hi = 0u;
    asm volatile("rdtsc" : "=a"(lo), "=d"(hi));
    return ((uint64_t)hi << 32) | lo;
}

inline void outl(uint16_t port, uint32_t val) {
    asm volatile("outl %0, %1" : : "a"(val), "Nd"(port));
}

inline uint32_t inl(uint16_t port) {
    uint32_t val = 0;
    asm volatile("inl %1, %0" : "=a"(val) : "Nd"(port));
    return val;
}

inline uint32_t pci_r(uint8_t bus, uint8_t dev, uint8_t fn, uint8_t off) {
    uint32_t a = 0x80000000u
               | ((uint32_t)bus << 16)
               | ((uint32_t)dev << 11)
               | ((uint32_t)fn << 8)
               | (off & 0xFCu);
    outl(0xCF8u, a);
    return inl(0xCFCu);
}

inline void pci_w(uint8_t bus, uint8_t dev, uint8_t fn, uint8_t off, uint32_t val) {
    uint32_t a = 0x80000000u
               | ((uint32_t)bus << 16)
               | ((uint32_t)dev << 11)
               | ((uint32_t)fn << 8)
               | (off & 0xFCu);
    outl(0xCF8u, a);
    outl(0xCFCu, val);
}

inline void spin_delay(uint32_t n) {
    for (uint32_t i = 0; i < n; i = i + 1u) {
        asm volatile("pause" : : : "memory");
    }
}

inline void zero_bytes(uint8_t *dst, size_t n) {
    for (size_t i = 0; i < n; i = i + 1u) {
        dst[i] = 0u;
    }
}

inline uint8_t usage_to_scancode(uint8_t u) {
    static constexpr uint8_t tbl[57] = {
        0x00, 0x00, 0x00, 0x00,
        0x1E, 0x30, 0x2E, 0x20, 0x12, 0x21, 0x22, 0x23, 0x17, 0x24, 0x25, 0x26,
        0x32, 0x31, 0x18, 0x19, 0x10, 0x13, 0x1F, 0x14, 0x16, 0x2F, 0x11, 0x2D, 0x15, 0x2C,
        0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0A, 0x0B,
        0x1C, 0x01, 0x0E, 0x0F, 0x39, 0x0C, 0x0D, 0x1A, 0x1B, 0x2B, 0x2B, 0x27, 0x28, 0x29,
        0x33, 0x34, 0x35
    };
    return (u < 57u) ? tbl[u] : 0u;
}

inline void emit_hid_key(uint8_t u) {
    uint8_t sc = usage_to_scancode(u);
    if (sc != 0u && sc < 84u && idt::kbd_map[sc] != 0) {
        char c = idt::shift ? idt::kbd_map_shift[sc] : idt::kbd_map[sc];
        if (idt::capslock && c >= 'a' && c <= 'z') c = (char)(c - 32);
        else if (idt::capslock && c >= 'A' && c <= 'Z') c = (char)(c + 32);
        int next = (std::key_head + 1) % 64;
        if (next != std::key_tail) {
            std::key_buf[std::key_head] = c;
            std::key_head = next;
        }
    }
}

inline void tick_key_repeat() {
    constexpr uint64_t REPEAT_RATE_TSC = 100000000ULL;
    if (repeat_usage == 0u) return;
    uint64_t now = read_tsc();
    if (now >= repeat_next_ts) {
        repeat_next_ts = now + REPEAT_RATE_TSC;
        emit_hid_key(repeat_usage);
    }
}

inline void push_kbd_report(volatile uint8_t *kp, uint8_t prev_keys[6]) {
    constexpr uint64_t REPEAT_DELAY_TSC = 900000000ULL;
    idt::shift = (kp[0] & 0x22u) != 0u;
    uint8_t cur[6] = { kp[2], kp[3], kp[4], kp[5], kp[6], kp[7] };

    bool repeat_still_down = false;
    for (int i = 0; i < 6; i = i + 1) {
        uint8_t u = cur[i];
        if (u == repeat_usage && u != 0u) repeat_still_down = true;

        bool seen = false;
        for (int j = 0; j < 6; j = j + 1) {
            if (prev_keys[j] == u) seen = true;
        }
        if (u == 0x39u && !seen) {
            idt::capslock = !idt::capslock;
        } else if (u != 0u && !seen) {
            emit_hid_key(u);
            repeat_usage      = u;
            repeat_next_ts    = read_tsc() + REPEAT_DELAY_TSC;
            repeat_still_down = true;
        }
        prev_keys[i] = u;
    }

    if (!repeat_still_down) {
        repeat_usage   = 0u;
        repeat_next_ts = 0ULL;
    }
}

inline void push_mouse_report(volatile uint8_t *mp) {
    MouseManager::State = (MouseState)(mp[0] & 0x07u);
    MouseManager::X += (int8_t)mp[1];
    MouseManager::Y += (int8_t)mp[2];
    if (MouseManager::X < 0) MouseManager::X = 0;
    if (MouseManager::Y < 0) MouseManager::Y = 0;
    if (MouseManager::X >= MouseManager::ScreenWidth)  MouseManager::X = MouseManager::ScreenWidth - 1;
    if (MouseManager::Y >= MouseManager::ScreenHeight) MouseManager::Y = MouseManager::ScreenHeight - 1;
}

}

namespace xhci_drv {

using namespace usb_common;

struct alignas(16) XhciTrb { uint64_t param; uint32_t status; uint32_t control; };
struct alignas(16) ErstEntry { uint64_t base; uint32_t size; uint32_t reserved; };
struct HidDev {
    bool     active;
    bool     use_int;
    uint8_t  slot_id;
    uint8_t  iface;
    uint8_t  dci;
    uint16_t mps;
    uint8_t  ep0_cycle;
    uint8_t  int_cycle;
    size_t   ep0_idx;
    size_t   int_idx;
    uint8_t  prev_keys[6];
};

static constexpr size_t RING_CAP = 64;

alignas(4096) inline uint64_t  dcbaa[256]{};
alignas(4096) inline XhciTrb   cmd_ring[RING_CAP]{};
alignas(4096) inline XhciTrb   evt_ring[RING_CAP]{};
alignas(4096) inline ErstEntry erst[16]{};
alignas(4096) inline XhciTrb   ep0_ring[2][RING_CAP]{};
alignas(4096) inline XhciTrb   int_ring[2][RING_CAP]{};
alignas(4096) inline uint8_t   in_ctx[2112]{};
alignas(4096) inline uint8_t   out_ctx[2][2048]{};
alignas(4096) inline uint8_t   buf_desc[256]{};
alignas(64)   inline uint8_t   buf_kbd[16]{};
alignas(64)   inline uint8_t   buf_mouse[16]{};
alignas(4096) inline uint64_t  mmio_pdpt[512]{};
alignas(4096) inline uint64_t  mmio_pd[512]{};
alignas(4096) inline uint64_t  mmio_pt[512]{};

inline volatile uint8_t  *op_regs = nullptr;
inline volatile uint8_t  *rt_regs = nullptr;
inline volatile uint32_t *db_regs = nullptr;
inline uint64_t kv = 0, kp = 0, cmd_phys = 0, evt_phys = 0;
inline uint32_t ctx_size = 32;
inline size_t   cmd_idx = 0, evt_idx = 0;
inline uint8_t  cmd_cycle = 1, evt_cycle = 1;
inline HidDev   kbd{}, mouse{};
inline uint64_t p64(const void *ptr) { return ((uint64_t)ptr - kv) + kp; }
inline uint32_t rd32(volatile uint8_t *b, uint32_t o) { return *(volatile uint32_t *)(b + o); }
inline void wr32(volatile uint8_t *b, uint32_t o, uint32_t v) { *(volatile uint32_t *)(b + o) = v; }
inline void wr64(volatile uint8_t *b, uint32_t o, uint64_t v) { wr32(b, o, (uint32_t)v); wr32(b, o + 4u, (uint32_t)(v >> 32)); }

inline void map_bar_uncached(uint64_t phys, size_t size, uint64_t hhdm) {
    uint64_t cr3 = 0;
    asm volatile("mov %%cr3, %0" : "=r"(cr3));
    uint64_t *pml4 = (uint64_t *)((cr3 & ~0xFFFULL) + hhdm);
    uint64_t v0 = (phys & ~0xFFFULL) + hhdm;
    size_t i4 = (v0 >> 39) & 0x1FFu, i3 = (v0 >> 30) & 0x1FFu, i2 = (v0 >> 21) & 0x1FFu;
    if (!(pml4[i4] & 1ULL)) pml4[i4] = p64(mmio_pdpt) | 3ULL;
    uint64_t *pdpt = (uint64_t *)((pml4[i4] & ~0xFFFULL) + hhdm);
    if (!(pdpt[i3] & 1ULL)) pdpt[i3] = p64(mmio_pd) | 3ULL;
    uint64_t *pd = (uint64_t *)((pdpt[i3] & ~0xFFFULL) + hhdm);
    if (pd[i2] & (1ULL << 7)) {
        pd[i2] |= (1ULL << 4);
        asm volatile("invlpg (%0)" : : "r"(v0) : "memory");
        return;
    }
    if (!(pd[i2] & 1ULL)) pd[i2] = p64(mmio_pt) | 3ULL;
    uint64_t *pt = (uint64_t *)((pd[i2] & ~0xFFFULL) + hhdm);
    for (size_t off = 0; off < size; off = off + 4096u) {
        uint64_t p = (phys + off) & ~0xFFFULL, v = p + hhdm;
        pt[(v >> 12) & 0x1FFu] = p | 0x13ULL;
        asm volatile("invlpg (%0)" : : "r"(v) : "memory");
    }
}

inline bool wait_evt(uint32_t want_type, uint8_t want_slot, XhciTrb &out, uint32_t limit) {
    volatile XhciTrb *vevt = evt_ring;
    for (uint32_t i = 0; i < limit; i = i + 1u) {
        uint32_t c = vevt[evt_idx].control;
        if ((c & 1u) == evt_cycle) {
            out = { vevt[evt_idx].param, vevt[evt_idx].status, c };
            evt_idx = evt_idx + 1u;
            if (evt_idx == RING_CAP) { evt_idx = 0u; evt_cycle ^= 1u; }
            wr64(rt_regs + 0x20u, 0x18u, (evt_phys + evt_idx * sizeof(XhciTrb)) | 8ULL);
            uint32_t t = (out.control >> 10) & 0x3Fu;
            uint8_t  s = (uint8_t)((out.control >> 24) & 0xFFu);
            if (t == want_type && (want_slot == 0u || s == want_slot)) {
                uint32_t cc = (out.status >> 24) & 0xFFu;
                return cc == 1u || cc == 13u;
            }
        }
        asm volatile("pause" : : : "memory");
    }
    return false;
}

inline bool send_cmd(uint64_t param, uint32_t ctrl, XhciTrb &comp) {
    cmd_ring[cmd_idx] = { param, 0u, ctrl | cmd_cycle };
    cmd_idx = cmd_idx + 1u;
    if (cmd_idx == RING_CAP - 1u) {
        cmd_ring[RING_CAP - 1u] = { cmd_phys, 0u, (6u << 10) | 2u | cmd_cycle };
        cmd_idx = 0u;
        cmd_cycle ^= 1u;
    }
    asm volatile("sfence" : : : "memory");
    db_regs[0] = 0u;
    return wait_evt(33u, 0u, comp, 2000000u);
}

inline bool ctrl_xfer(size_t ring_idx, HidDev &dev, SetupPkt sp, void *data, bool dir_in, uint32_t limit) {
    XhciTrb *ring = ep0_ring[ring_idx];
    uint64_t rphys = p64(ring);
    auto push = [&](uint64_t p, uint32_t s, uint32_t c) {
        ring[dev.ep0_idx] = { p, s, c | dev.ep0_cycle };
        dev.ep0_idx = dev.ep0_idx + 1u;
        if (dev.ep0_idx == RING_CAP - 1u) {
            ring[RING_CAP - 1u] = { rphys, 0u, (6u << 10) | 2u | dev.ep0_cycle };
            dev.ep0_idx = 0u;
            dev.ep0_cycle ^= 1u;
        }
    };
    uint64_t imm = 0ULL;
    const uint8_t *raw = (const uint8_t *)&sp;
    for (int i = 0; i < 8; i = i + 1) imm |= ((uint64_t)raw[i]) << (i * 8);
    uint32_t trt = (sp.wLength == 0u) ? 0u : (dir_in ? 3u : 2u);
    push(imm, 8u, (2u << 10) | (1u << 6) | (trt << 16));
    if (sp.wLength > 0u) push(p64(data), sp.wLength, (3u << 10) | (dir_in ? (1u << 16) : 0u));
    uint32_t sdir = (sp.wLength > 0u && dir_in) ? 0u : (1u << 16);
    push(0ULL, 0u, (4u << 10) | (1u << 5) | sdir);
    asm volatile("sfence" : : : "memory");
    db_regs[dev.slot_id] = 1u;
    XhciTrb ev{};
    return wait_evt(32u, dev.slot_id, ev, limit);
}

inline void arm_int(size_t idx, HidDev &dev, uint8_t *buf) {
    XhciTrb *ring = int_ring[idx];
    uint64_t rphys = p64(ring);
    ring[dev.int_idx] = {
        p64(buf),
        (uint32_t)dev.mps,
        (1u << 10) | (1u << 5) | (1u << 2) | dev.int_cycle
    };
    dev.int_idx = dev.int_idx + 1u;
    if (dev.int_idx == RING_CAP - 1u) {
        ring[RING_CAP - 1u] = { rphys, 0u, (6u << 10) | 2u | dev.int_cycle };
        dev.int_idx = 0u;
        dev.int_cycle ^= 1u;
    }
    asm volatile("sfence" : : : "memory");
    db_regs[dev.slot_id] = dev.dci;
}

inline bool init(uint64_t k_virt, uint64_t k_phys) {
    kv = k_virt;
    kp = k_phys;
    uint64_t hhdm = ahci_hhdm_offset
        ? ahci_hhdm_offset
        : (ahci_hhdm_req.response ? ahci_hhdm_req.response->offset : 0ULL);
    if (!hhdm) return false;

    uint64_t bar = 0ULL;
    for (uint16_t b = 0u; b < 256u && !bar; b = b + 1u) {
        for (uint8_t d = 0u; d < 32u && !bar; d = d + 1u) {
            for (uint8_t f = 0u; f < 8u; f = f + 1u) {
                if ((pci_r((uint8_t)b, d, f, 0x00u) & 0xFFFFu) == 0xFFFFu) {
                    if (f == 0u) break;
                    continue;
                }
                if ((pci_r((uint8_t)b, d, f, 0x08u) >> 8) == 0x0C0330u) {
                    uint32_t cmd = pci_r((uint8_t)b, d, f, 0x04u);
                    pci_w((uint8_t)b, d, f, 0x04u, cmd | 0x06u);
                    uint32_t b0 = pci_r((uint8_t)b, d, f, 0x10u);
                    bar = b0 & ~0xFULL;
                    if ((b0 & 6u) == 4u) bar |= ((uint64_t)pci_r((uint8_t)b, d, f, 0x14u)) << 32;
                    break;
                }
            }
        }
    }
    if (!bar) return false;

    map_bar_uncached(bar, 0x10000u, hhdm);
    volatile uint8_t *cap = (volatile uint8_t *)(hhdm + bar);
    op_regs  = cap + cap[0];
    rt_regs  = cap + (rd32(cap, 0x18u) & ~0x1Fu);
    db_regs  = (volatile uint32_t *)(cap + (rd32(cap, 0x14u) & ~3u));
    ctx_size = (rd32(cap, 0x10u) & 4u) ? 64u : 32u;

    wr32(op_regs, 0x00u, rd32(op_regs, 0x00u) & ~1u);
    for (uint32_t i = 0u; i < 1000000u && !(rd32(op_regs, 0x04u) & 1u); i = i + 1u) asm volatile("pause" : : : "memory");
    wr32(op_regs, 0x00u, 2u);
    for (uint32_t i = 0u; i < 2000000u && ((rd32(op_regs, 0x00u) & 2u) || (rd32(op_regs, 0x04u) & (1u << 11))); i = i + 1u) asm volatile("pause" : : : "memory");

    uint32_t hcs1 = rd32(cap, 0x04u);
    wr32(op_regs, 0x38u, hcs1 & 0xFFu);
    wr64(op_regs, 0x30u, p64(dcbaa));
    cmd_phys = p64(cmd_ring);
    cmd_ring[RING_CAP - 1u] = { cmd_phys, 0u, (6u << 10) | 3u };
    wr64(op_regs, 0x18u, cmd_phys | 1ULL);
    evt_phys = p64(evt_ring);
    erst[0] = { evt_phys, (uint32_t)RING_CAP, 0u };
    wr32(rt_regs + 0x20u, 0x08u, 1u);
    wr64(rt_regs + 0x20u, 0x18u, evt_phys);
    wr64(rt_regs + 0x20u, 0x10u, p64(erst));
    wr32(rt_regs + 0x20u, 0x00u, 3u);
    wr32(op_regs, 0x00u, 5u);
    spin_delay(200000u);

    uint8_t ports = (uint8_t)(hcs1 >> 24);
    for (uint8_t p = 0u; p < ports && (!kbd.active || !mouse.active); p = p + 1u) {
        uint32_t off = 0x400u + (uint32_t)p * 0x10u, sc = rd32(op_regs, off);
        if (!(sc & 1u)) continue;
        wr32(op_regs, off, (sc & ~(0x7Fu << 17)) | (0x7Fu << 17) | 16u);
        spin_delay(500000u);
        uint32_t st = rd32(op_regs, off);
        if (!(st & 2u)) continue;
        uint32_t spd = (st >> 10) & 0xFu;

        XhciTrb ev{};
        if (!send_cmd(0ULL, 9u << 10, ev)) continue;
        uint8_t sid = (uint8_t)(ev.control >> 24);
        if (sid == 0u) continue;

        size_t tmp = !kbd.active ? 0u : 1u;
        HidDev probe = { false, false, sid, 0u, 0u, 8u, 1u, 1u, 0u, 0u, {} };
        zero_bytes(in_ctx, sizeof(in_ctx));
        zero_bytes(out_ctx[tmp], sizeof(out_ctx[tmp]));
        zero_bytes((uint8_t *)ep0_ring[tmp], sizeof(ep0_ring[tmp]));
        uint64_t rphys = p64(ep0_ring[tmp]);
        ep0_ring[tmp][RING_CAP - 1u] = { rphys, 0u, (6u << 10) | 3u };
        dcbaa[sid] = p64(out_ctx[tmp]);

        uint32_t *ic = (uint32_t *)in_ctx;
        uint32_t *sl = (uint32_t *)(in_ctx + ctx_size);
        uint32_t *e0 = (uint32_t *)(in_ctx + 2u * ctx_size);
        uint32_t mps = (spd == 4u) ? 512u : ((spd == 2u) ? 8u : 64u);
        ic[1] = 3u;
        sl[0] = (1u << 27) | (spd << 20);
        sl[1] = (uint32_t)(p + 1u) << 16;
        e0[1] = (3u << 1) | (4u << 3) | (mps << 16);
        e0[2] = (uint32_t)rphys | 1u;
        e0[3] = (uint32_t)(rphys >> 32);
        e0[4] = 8u;
        if (!send_cmd(p64(in_ctx), (11u << 10) | ((uint32_t)sid << 24), ev)) continue;
        if (!ctrl_xfer(tmp, probe, { 0x80u, 6u, 0x0200u, 0u, 9u }, buf_desc, true, 500000u)) continue;
        uint16_t total = (uint16_t)buf_desc[2] | ((uint16_t)buf_desc[3] << 8);
        if (total > 255u) total = 255u;
        if (!ctrl_xfer(tmp, probe, { 0x80u, 6u, 0x0200u, 0u, total }, buf_desc, true, 500000u)) continue;

        uint8_t cfg_val = 1u, if_num = 0u, proto = 0u, ep_num = 0u;
        uint16_t ep_mps = 8u;
        for (size_t i = 0u; i + 2u <= total && buf_desc[i] >= 2u; i = i + buf_desc[i]) {
            if (buf_desc[i + 1u] == 2u && buf_desc[i] >= 9u) {
                cfg_val = buf_desc[i + 5u];
            } else if (buf_desc[i + 1u] == 4u && buf_desc[i] >= 9u) {
                if (buf_desc[i + 5u] == 3u && buf_desc[i + 6u] == 1u &&
                    (buf_desc[i + 7u] == 1u || buf_desc[i + 7u] == 2u)) {
                    if_num = buf_desc[i + 2u];
                    proto  = buf_desc[i + 7u];
                } else {
                    proto = 0u;
                }
            } else if (buf_desc[i + 1u] == 5u && buf_desc[i] >= 7u && proto != 0u &&
                       (buf_desc[i + 2u] & 0x80u) && (buf_desc[i + 3u] & 3u) == 3u) {
                ep_num = buf_desc[i + 2u] & 0x0Fu;
                ep_mps = (uint16_t)buf_desc[i + 4u] | ((uint16_t)buf_desc[i + 5u] << 8);
                if (ep_mps == 0u || ep_mps > 16u) ep_mps = 8u;
                break;
            }
        }
        if (proto == 0u || (proto == 1u && kbd.active) || (proto == 2u && mouse.active)) continue;
        size_t dst = (proto == 1u) ? 0u : 1u;
        if (dst != tmp) {
            for (size_t i = 0u; i < RING_CAP; i = i + 1u) ep0_ring[dst][i] = ep0_ring[tmp][i];
            for (size_t i = 0u; i < sizeof(out_ctx[0]); i = i + 1u) out_ctx[dst][i] = out_ctx[tmp][i];
            dcbaa[sid] = p64(out_ctx[dst]);
        }
        if (!ctrl_xfer(dst, probe, { 0x00u, 9u, cfg_val, 0u, 0u }, nullptr, false, 500000u)) continue;
        ctrl_xfer(dst, probe, { 0x21u, 11u, 0u, if_num, 0u }, nullptr, false, 500000u);
        ctrl_xfer(dst, probe, { 0x21u, 10u, 0u, if_num, 0u }, nullptr, false, 500000u);

        probe.iface  = if_num;
        probe.active = true;
        if (ep_num != 0u) {
            uint8_t dci = (uint8_t)(ep_num * 2u + 1u);
            zero_bytes(in_ctx, sizeof(in_ctx));
            zero_bytes((uint8_t *)int_ring[dst], sizeof(int_ring[dst]));
            for (size_t i = 0u; i < ctx_size; i = i + 1u) in_ctx[ctx_size + i] = out_ctx[dst][i];
            uint64_t ir_phys = p64(int_ring[dst]);
            int_ring[dst][RING_CAP - 1u] = { ir_phys, 0u, (6u << 10) | 3u };

            uint32_t *ei = (uint32_t *)(in_ctx + (1u + dci) * ctx_size);
            ic[1] = 1u | (1u << dci);
            sl[0] = (sl[0] & ~(0x1Fu << 27)) | ((uint32_t)dci << 27);
            ei[0] = 6u << 16;
            ei[1] = (3u << 1) | (7u << 3) | ((uint32_t)ep_mps << 16);
            ei[2] = (uint32_t)ir_phys | 1u;
            ei[3] = (uint32_t)(ir_phys >> 32);
            ei[4] = (uint32_t)ep_mps | ((uint32_t)ep_mps << 16);

            if (send_cmd(p64(in_ctx), (12u << 10) | ((uint32_t)sid << 24), ev)) {
                probe.use_int   = true;
                probe.dci       = dci;
                probe.mps       = ep_mps;
                probe.int_cycle = 1u;
                probe.int_idx   = 0u;
                arm_int(dst, probe, (dst == 0u) ? buf_kbd : buf_mouse);
            }
        }
        if (dst == 0u) kbd = probe;
        else mouse = probe;
    }
    std::cout(kbd.active ? (kbd.use_int ? "[XHCI] kbd INT OK\r\n" : "[XHCI] kbd EP0 OK\r\n") : "[XHCI] kbd PS/2 fallback\r\n");
    std::cout(mouse.active ? (mouse.use_int ? "[XHCI] mouse INT OK\r\n" : "[XHCI] mouse EP0 OK\r\n") : "[XHCI] mouse PS/2 fallback\r\n");
    return kbd.active || mouse.active;
}

inline void pump() {
    volatile XhciTrb *vevt = evt_ring;
    while ((vevt[evt_idx].control & 1u) == evt_cycle) {
        XhciTrb ev = { vevt[evt_idx].param, vevt[evt_idx].status, vevt[evt_idx].control };
        evt_idx = evt_idx + 1u;
        if (evt_idx == RING_CAP) { evt_idx = 0u; evt_cycle ^= 1u; }
        wr64(rt_regs + 0x20u, 0x18u, (evt_phys + evt_idx * sizeof(XhciTrb)) | 8ULL);

        if (((ev.control >> 10) & 0x3Fu) != 32u) continue;
        uint8_t sid = (uint8_t)(ev.control >> 24);
        if (kbd.active && kbd.use_int && sid == kbd.slot_id) {
            push_kbd_report(buf_kbd, kbd.prev_keys);
            arm_int(0u, kbd, buf_kbd);
        } else if (mouse.active && mouse.use_int && sid == mouse.slot_id) {
            push_mouse_report(buf_mouse);
            arm_int(1u, mouse, buf_mouse);
        }
    }

    if (kbd.active && !kbd.use_int) {
        zero_bytes(buf_kbd, 8u);
        SetupPkt req = { 0xA1u, 0x01u, 0x0100u, (uint16_t)kbd.iface, 8u };
        if (ctrl_xfer(0u, kbd, req, buf_kbd, true, 50000u)) {
            push_kbd_report(buf_kbd, kbd.prev_keys);
        }
    }
    if (mouse.active && !mouse.use_int) {
        zero_bytes(buf_mouse, 4u);
        SetupPkt req = { 0xA1u, 0x01u, 0x0100u, (uint16_t)mouse.iface, 4u };
        if (ctrl_xfer(1u, mouse, req, buf_mouse, true, 50000u)) {
            push_mouse_report(buf_mouse);
        }
    }
    tick_key_repeat();
}

}

namespace usb_bridge {

inline bool in_isr = false;

inline void pump() {
    if (in_isr || (!xhci_drv::kbd.active && !xhci_drv::mouse.active)) return;
    in_isr = true;
    xhci_drv::pump();
    in_isr = false;
}

inline bool init() {
    static uint8_t tag = 0u;
    uint64_t kv = (uint64_t)&tag;
    uint64_t kp = ahci_virt_to_phys(&tag);

    xhci_drv::init(kv, kp);

    uint8_t master_mask = 0xF8u;
    uint8_t slave_mask  = 0xEFu;
    if (xhci_drv::kbd.active)   master_mask = (uint8_t)(master_mask | 0x02u);
    if (xhci_drv::mouse.active) slave_mask  = (uint8_t)(slave_mask  | 0x10u);
    idt::outb(0x21u, master_mask);
    idt::outb(0xA1u, slave_mask);

    idt::usb_pump_hook = (xhci_drv::kbd.active || xhci_drv::mouse.active) ? pump : nullptr;
    return xhci_drv::kbd.active || xhci_drv::mouse.active;
}

}
