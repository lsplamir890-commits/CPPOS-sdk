#pragma once
#include <stdint.h>
#include "stdlib.hpp"
extern "C" void keyboard_handler_cpp();
    extern "C" void mouse_handler_cpp();
namespace idt {
    static bool shift = false;
    static bool capslock = false;
    struct __attribute__((packed)) IDTEntry {
        uint16_t low, sel;
        uint8_t  ist, flags;
        uint16_t mid;
        uint32_t high, zero;
    };

    struct __attribute__((packed)) IDTPtr {
        uint16_t limit;
        uint64_t base;
    };

    static IDTEntry idt_table[256];
    static IDTPtr   idtr = { sizeof(idt_table) - 1, (uint64_t)idt_table };

    static inline void outb(uint16_t port, uint8_t val) {
        asm volatile("outb %0, %1" : : "a"(val), "Nd"(port));
    }

    static inline uint8_t inb(uint16_t port) {
        uint8_t ret;
        asm volatile("inb %1, %0" : "=a"(ret) : "Nd"(port));
        return ret;
    }

    static void set_gate(uint8_t vec, void* fn) {
        uint64_t addr = (uint64_t)fn;
        uint16_t cs;
        asm volatile("mov %%cs, %0" : "=r"(cs));
        idt_table[vec] = { (uint16_t)addr, cs, 0, 0x8E, (uint16_t)(addr >> 16), (uint32_t)(addr >> 32), 0 };
        std::cout("[ IDT ] Gate initialized: ");
        std::cout((int)vec);
        std::cout("\r\n");
    }

    static const char kbd_map[84] = {
        0,  27, '1','2','3','4','5','6','7','8','9','0','-','=','\b',
        '\t','q','w','e','r','t','y','u','i','o','p','[',']','\n',
        0,  'a','s','d','f','g','h','j','k','l',';','\'','`', 0,
        '\\','z','x','c','v','b','n','m',',','.','/', 0, '*', 0, ' ',
        0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,
        '7','8','9','-','4','5','6','+','1','2','3','0','.'
    };

    static const char kbd_map_shift[84] = {
        0,  27, '!','@','#','$','%','^','&','*','(',')','_','+','\b',
        '\t','Q','W','E','R','T','Y','U','I','O','P','{','}','\n',
        0,  'A','S','D','F','G','H','J','K','L',':','"','~', 0,
        '|','Z','X','C','V','B','N','M','<','>','?', 0, '*', 0, ' ',
        0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,
        '7','8','9','-','4','5','6','+','1','2','3','0','.'
    };


    __attribute__((naked)) static void keyboard_irq_stub() {
        asm volatile(
            "push %%rax; push %%rcx; push %%rdx; push %%rsi; push %%rdi;"
            "push %%r8;  push %%r9;  push %%r10; push %%r11;"
            "call keyboard_handler_cpp;"
            "pop %%r11;  pop %%r10;  pop %%r9;   pop %%r8;"
            "pop %%rdi;  pop %%rsi;  pop %%rdx;  pop %%rcx; pop %%rax;"
            "iretq;"
            ::: "memory"
        );
    }


__attribute__((naked)) static void mouse_irq_stub() {
        asm volatile(
            "push %%rax; push %%rcx; push %%rdx; push %%rsi; push %%rdi;"
            "push %%r8;  push %%r9;  push %%r10; push %%r11;"
            "cld;"
            "call mouse_handler_cpp;"
            "pop %%r11;  pop %%r10;  pop %%r9;   pop %%r8;"
            "pop %%rdi;  pop %%rsi;  pop %%rdx;  pop %%rcx; pop %%rax;"
            "iretq;"
            ::: "memory"
        );
    }

    __attribute__((naked)) static void dummy_irq_stub() {
        asm volatile("iretq;");
    }
    static void default_panic() {
        KernelConsole::Panic("DEFAULT_PANIC() A GATE WAS CALLED THAT WASNT REGISTERED\r\nRING 0 PANIC TYPE");
    }static void panic_pf() {
    uint64_t cr2;
    asm volatile("mov %%cr2, %0" : "=r"(cr2));
    // Print cr2 in hex if you have a hex printer, or panic with specific label:
    KernelConsole::Panic("PAGE_FAULT\r\nNO DUMP AVAIBLE");
}
    

struct InterruptFrame {
    uint64_t error_code; // pushed by CPU for #GP (vector 13)
    uint64_t rip;
    uint64_t cs;
    uint64_t rflags;
    uint64_t rsp;
    uint64_t ss;
};

extern "C" __attribute__((used)) inline void panic_gpf_cpp(InterruptFrame* frame) {
    if (UserSpace::g_in_user && (frame->cs & 3) == 3) {
        std::cout("CPPOS_SDK USERLAND WILL NOW TERMINATE THE CURRENT APPLICATION AS IT PERFOMED AN GENERAL PROTECTION FAULT\r\n");
        UserSpace::TerminateCurrentApp();
    }

    KernelConsole::Panic("GENERAL_PROTECTION_FAULT\r\nNO DUMP AVAIBALE");
}

static void panic_ud()  { KernelConsole::Panic("INVALID_OPCODE"); }
static void panic_df()  { KernelConsole::Panic("DOUBLE_FAULT"); }

__attribute__((naked)) static void gpf_irq_stub() {
    asm volatile(
        "mov %%rsp, %%rcx;"
        "mov %%rsp, %%rdi;"
        "and $-16, %%rsp;"
        "sub $32, %%rsp;"
        "cld;"
        "call panic_gpf_cpp;"
        "hlt;"
        ::: "memory"
    );
}
    inline void (*usb_pump_hook)() = nullptr;
    inline bool usb_kbd_on         = false;
    inline bool usb_mouse_on       = false;


    extern "C" __attribute__((used)) inline void usb_timer_handler_cpp() {
        if (usb_pump_hook) usb_pump_hook();
        outb(0x20, 0x20);
    }


    __attribute__((naked)) static void timer_irq_stub() {
        asm volatile(
            "push %%rax; push %%rcx; push %%rdx; push %%rsi; push %%rdi;"
            "push %%r8;  push %%r9;  push %%r10; push %%r11;"
            "cld;"
            "call usb_timer_handler_cpp;"
            "pop %%r11;  pop %%r10;  pop %%r9;   pop %%r8;"
            "pop %%rdi;  pop %%rsi;  pop %%rdx;  pop %%rcx; pop %%rax;"
            "iretq;"
            ::: "memory"
        );
    }

    inline void init() {
        for (int i = 0; i < 32; i++) {
            set_gate(i, (void*)default_panic);
        }
        set_gate(6,  (void*)panic_ud);
set_gate(8,  (void*)panic_df);
set_gate(13, (void*)gpf_irq_stub);
set_gate(14, (void*)panic_pf);


        for (int i = 32; i < 256; i++) {
            set_gate(i, (void*)dummy_irq_stub);
        }
        
        // uint16_t cs;
        // asm volatile("mov %%cs, %0" : "=r"(cs));
        // uint64_t dummy = (uint64_t)dummy_irq_stub;
        // for (int i = 32; i < 256; i++) {
        //     idt_table[i] = { (uint16_t)dummy, cs, 0, 0x8E, (uint16_t)(dummy >> 16), (uint32_t)(dummy >> 32), 0 };
        // }
        outb(0x20, 0x11); outb(0xA0, 0x11);
        outb(0x21, 0x20); outb(0xA1, 0x28);
        outb(0x21, 0x04); outb(0xA1, 0x02);
        outb(0x21, 0x01); outb(0xA1, 0x01);

        
        // Enable PS/2 Auxiliary Mouse Port
        auto wait_w = []() { while (inb(0x64) & 2); };
        auto wait_r = []() { while (!(inb(0x64) & 1)); };

        wait_w(); outb(0x64, 0xA8);
        wait_w(); outb(0x64, 0x20);
        wait_r(); uint8_t cfg = inb(0x60) | 2;
        wait_w(); outb(0x64, 0x60);
        wait_w(); outb(0x60, cfg);

        wait_w(); outb(0x64, 0xD4);
        wait_w(); outb(0x60, 0xF4);
        wait_r(); inb(0x60);

        // // Unmask IRQ1 (keyboard) + IRQ2 (cascade) on Master, and IRQ12 (mouse) on Slave
        // outb(0x21, 0xF9);
        // outb(0xA1, 0xEF);
        // Disable PS/2 keyboard (IRQ1) + PS/2 mouse (IRQ12); keep IRQ0 timer enabled
        outb(0x21, 0xFE);
        outb(0xA1, 0xFF);

        set_gate(32, (void*)timer_irq_stub);

        set_gate(33, (void*)keyboard_irq_stub);
        set_gate(44, (void*)mouse_irq_stub);
        asm volatile("lidt %0" : : "m"(idtr));
        asm volatile("sti");
    }

} 
extern "C" void keyboard_handler_cpp() {
    uint8_t scancode = idt::inb(0x60);

    if (scancode == 0x2A || scancode == 0x36) idt::shift = true;
    else if (scancode == 0xAA || scancode == 0xB6) idt::shift = false;
    else if (scancode == 0x3A) idt::capslock = !idt::capslock;
    else if (scancode < 84 && idt::kbd_map[scancode] != 0) {
        char c = idt::shift ? idt::kbd_map_shift[scancode] : idt::kbd_map[scancode];
        if (idt::capslock && c >= 'a' && c <= 'z') c -= 32;
        else if (idt::capslock && c >= 'A' && c <= 'Z') c += 32;

        int next = (std::key_head + 1) % 64;
        if (next != std::key_tail) {
            std::key_buf[std::key_head] = c;
            std::key_head = next;
        }
    }

    idt::outb(0x20, 0x20); 
}
extern "C" void mouse_handler_cpp() {
    static uint8_t cycle = 0;
    static uint8_t pkt[3];

    uint8_t status = idt::inb(0x64);
    if ((status & 0x01) && (status & 0x20)) {
        uint8_t data = idt::inb(0x60);

        if (cycle == 0 && !(data & 0x08)) {
            idt::outb(0xA0, 0x20);
            idt::outb(0x20, 0x20);
            return;
        }

        pkt[cycle++] = data;
        if (cycle == 3) {
            cycle = 0;
            MouseManager::State = (MouseState)(pkt[0] & 0x07);

            int dx = pkt[1] - ((pkt[0] & 0x10) ? 256 : 0);
            int dy = pkt[2] - ((pkt[0] & 0x20) ? 256 : 0);

            MouseManager::X += dx;
            MouseManager::Y -= dy;

            if (MouseManager::X < 0) MouseManager::X = 0;
            if (MouseManager::Y < 0) MouseManager::Y = 0;
            if (MouseManager::X >= MouseManager::ScreenWidth)  MouseManager::X = MouseManager::ScreenWidth - 1;
            if (MouseManager::Y >= MouseManager::ScreenHeight) MouseManager::Y = MouseManager::ScreenHeight - 1;
        }
    }

    idt::outb(0xA0, 0x20);
    idt::outb(0x20, 0x20);
}
