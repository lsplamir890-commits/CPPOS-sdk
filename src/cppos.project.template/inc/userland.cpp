#include "userland.hpp"
#include "limine.h"
#include "stdlib.hpp"

// Reuse the single Limine HHDM request defined in inc/ahci.cpp
// (Limine panics if two requests with LIMINE_HHDM_REQUEST_ID exist).
extern volatile struct limine_hhdm_request ahci_hhdm_req;

namespace {

    // ---- GDT / TSS structures ----
    struct __attribute__((packed)) DescriptorPtr {
        uint16_t limit;
        uint64_t base;
    };

    struct __attribute__((packed, aligned(16))) TSS64 {
        uint32_t reserved0;
        uint64_t rsp0;
        uint64_t rsp1;
        uint64_t rsp2;
        uint64_t reserved1;
        uint64_t ist[7];
        uint64_t reserved2;
        uint16_t reserved3;
        uint16_t iopb_offset;
    };

    // Frame pushed by syscall_entry_stub
    struct SyscallFrame {
        uint64_t r15, r14, r13, r12, r11, r10, r9, r8;
        uint64_t rbp, rdi, rsi, rdx, rcx, rbx, rax;
        uint64_t rip, cs, rflags, rsp, ss;
    };

    constexpr uint64_t MAX_SYSCALLS = 64;
    constexpr uint64_t PTE_PRESENT  = 1ULL << 0;
    constexpr uint64_t PTE_USER     = 1ULL << 2;
    constexpr uint64_t PTE_PS       = 1ULL << 7;
    constexpr uint64_t PTE_ADDR     = 0x000FFFFFFFFFF000ULL;

    constexpr uint32_t MSR_EFER     = 0xC0000080u;
    constexpr uint32_t MSR_STAR     = 0xC0000081u;
    constexpr uint32_t MSR_LSTAR    = 0xC0000082u;
    constexpr uint32_t MSR_FMASK    = 0xC0000084u;

    // Room for Limine's existing GDT + optional KCode/KData + UCode32/UData/UCode64 + TSS
    alignas(16) uint8_t g_gdt_buf[256];
    TSS64               g_tss = {};
        constexpr uint64_t MAX_NEST   = 4;
    constexpr uint64_t ARENA_SIZE = 65536;
    bool               g_hw_initialized = false;

    alignas(16) uint8_t g_kernel_int_stacks[MAX_NEST][16384];
    alignas(16) uint8_t g_user_stacks[MAX_NEST][16384];
    alignas(16) uint8_t g_elf_arenas[MAX_NEST][ARENA_SIZE];

    alignas(16) uint8_t g_user_heap[65536];
    uint64_t            g_user_heap_off = 0;

    uint16_t g_kernel_cs     = 0;
    uint16_t g_kernel_ss     = 0;
    uint16_t g_user_base_sel = 0;
    uint16_t g_user_code_sel = 0;
    uint16_t g_user_data_sel = 0;
    uint16_t g_tss_sel       = 0;

    uint64_t          g_active_depth      = 0;
    volatile uint64_t g_ret_rsp[MAX_NEST] = {};
    volatile uint64_t g_ret_rip[MAX_NEST] = {};

    extern "C" volatile uint64_t g_user_rsp_scratch = 0;
    extern "C" uint64_t          g_syscall_rsp0     = 0;
    extern "C" uint64_t          g_user_cs64        = 0;
    extern "C" uint64_t          g_user_ss64        = 0;

    syscall_fn_t g_syscalls[MAX_SYSCALLS] = {};

    inline uint64_t rdmsr(uint32_t msr) {
        uint32_t lo, hi;
        asm volatile("rdmsr" : "=a"(lo), "=d"(hi) : "c"(msr));
        return (static_cast<uint64_t>(hi) << 32) | lo;
    }

    inline void wrmsr(uint32_t msr, uint64_t val) {
        uint32_t lo = static_cast<uint32_t>(val & 0xFFFFFFFFu);
        uint32_t hi = static_cast<uint32_t>(val >> 32);
        asm volatile("wrmsr" : : "c"(msr), "a"(lo), "d"(hi));
    }

    // ---- Helper: copy Limine's GDT and append SYSRET-ordered user descriptors + TSS ----
    void setup_gdt_from_limine() {
        DescriptorPtr old_gdtr = {};
        asm volatile("sgdt %0" : "=m"(old_gdtr));
        asm volatile("mov %%cs, %0" : "=r"(g_kernel_cs));
        asm volatile("mov %%ss, %0" : "=r"(g_kernel_ss));

        uint16_t old_bytes = old_gdtr.limit + 1;
        if (old_bytes > sizeof(g_gdt_buf) - 48) {
            old_bytes = sizeof(g_gdt_buf) - 48;
        }

        const uint8_t* src = reinterpret_cast<const uint8_t*>(old_gdtr.base);
        for (uint16_t i = 0; i < old_bytes; i++) {
            g_gdt_buf[i] = src[i];
        }

        uint16_t off = (old_bytes + 7) & ~7;

        // SYSRET requires:
        //   STAR[63:48] + 0  = 32-bit compat user code
        //   STAR[63:48] + 8  = user data  (SS = +8 | 3)
        //   STAR[63:48] + 16 = 64-bit user code (CS = +16 | 3)
        g_user_base_sel = off;

        uint64_t* ucode32 = reinterpret_cast<uint64_t*>(&g_gdt_buf[off]);
        *ucode32 = 0x00CFFA000000FFFFULL;
        off += 8;

        uint64_t* udata = reinterpret_cast<uint64_t*>(&g_gdt_buf[off]);
        *udata = 0x00CFF2000000FFFFULL;
        g_user_data_sel = off | 3;
        g_user_ss64 = g_user_data_sel;
        off += 8;

        uint64_t* ucode64 = reinterpret_cast<uint64_t*>(&g_gdt_buf[off]);
        *ucode64 = 0x00AFFA000000FFFFULL;
        g_user_code_sel = off | 3;
        g_user_cs64 = g_user_code_sel;
        off += 8;

        // 64-bit TSS (16 bytes)
        for (uint32_t i = 0; i < sizeof(g_tss); i++) {
            reinterpret_cast<uint8_t*>(&g_tss)[i] = 0;
        }
        g_syscall_rsp0 = reinterpret_cast<uint64_t>(g_kernel_int_stacks[0] + sizeof(g_kernel_int_stacks[0]));

        g_tss.rsp0 = g_syscall_rsp0;
        g_tss.iopb_offset = sizeof(g_tss);

        uint64_t tss_base  = reinterpret_cast<uint64_t>(&g_tss);
        uint32_t tss_limit = sizeof(g_tss) - 1;

        uint64_t* tss_desc = reinterpret_cast<uint64_t*>(&g_gdt_buf[off]);
        tss_desc[0] = (static_cast<uint64_t>(tss_limit & 0xFFFFu))
                    | ((tss_base & 0xFFFFFFULL) << 16)
                    | (0x89ULL << 40)
                    | (static_cast<uint64_t>((tss_limit >> 16) & 0xFu) << 48)
                    | (((tss_base >> 24) & 0xFFULL) << 56);
        tss_desc[1] = (tss_base >> 32) & 0xFFFFFFFFULL;

        g_tss_sel = off;
        off += 16;

        DescriptorPtr new_gdtr = { static_cast<uint16_t>(off - 1), reinterpret_cast<uint64_t>(g_gdt_buf) };
        asm volatile("lgdt %0" : : "m"(new_gdtr) : "memory");
        asm volatile("ltr %w0" : : "r"(g_tss_sel) : "memory");
    }

    // ---- Helper: mark a virtual page user-accessible in Limine's page tables ----
void allow_user_page(uint64_t virt) {
    if (!ahci_hhdm_req.response) return;
    uint64_t hhdm = ahci_hhdm_req.response->offset;

    uint64_t cr3 = 0;
    asm volatile("mov %%cr3, %0" : "=r"(cr3));

    // bit 1 = writable, bit 2 = user, bit 63 = no-execute (clear it)
    constexpr uint64_t FLAGS = (1ULL << 1) | (1ULL << 2);
    constexpr uint64_t NX    = (1ULL << 63);

    uint64_t* pml4 = reinterpret_cast<uint64_t*>((cr3 & PTE_ADDR) + hhdm);
    uint64_t pml4_i = (virt >> 39) & 0x1FF;
    if (!(pml4[pml4_i] & PTE_PRESENT)) return;
    pml4[pml4_i] = (pml4[pml4_i] | FLAGS) & ~NX;

    uint64_t* pdpt = reinterpret_cast<uint64_t*>((pml4[pml4_i] & PTE_ADDR) + hhdm);
    uint64_t pdpt_i = (virt >> 30) & 0x1FF;
    if (!(pdpt[pdpt_i] & PTE_PRESENT)) return;
    pdpt[pdpt_i] = (pdpt[pdpt_i] | FLAGS) & ~NX;
    if (pdpt[pdpt_i] & PTE_PS) return;

    uint64_t* pd = reinterpret_cast<uint64_t*>((pdpt[pdpt_i] & PTE_ADDR) + hhdm);
    uint64_t pd_i = (virt >> 21) & 0x1FF;
    if (!(pd[pd_i] & PTE_PRESENT)) return;
    pd[pd_i] = (pd[pd_i] | FLAGS) & ~NX;
    if (pd[pd_i] & PTE_PS) return;

    uint64_t* pt = reinterpret_cast<uint64_t*>((pd[pd_i] & PTE_ADDR) + hhdm);
    uint64_t pt_i = (virt >> 12) & 0x1FF;
    if (pt[pt_i] & PTE_PRESENT) {
        pt[pt_i] = (pt[pt_i] | FLAGS) & ~NX;
    }
}

    

    void allow_user_range(const void* ptr, uint64_t bytes) {
        uint64_t start = reinterpret_cast<uint64_t>(ptr) & ~0xFFFULL;
        uint64_t end   = (reinterpret_cast<uint64_t>(ptr) + bytes + 0xFFFULL) & ~0xFFFULL;
        for (uint64_t a = start; a < end; a += 4096ULL) {
            allow_user_page(a);
        }
        uint64_t cr3 = 0;
        asm volatile("mov %%cr3, %0" : "=r"(cr3));
        asm volatile("mov %0, %%cr3" : : "r"(cr3) : "memory");
    }
    template <uint64_t N>
    void allow_user_string(const char (&s)[N]) {
        allow_user_range(s, N);
    }

    // ---- SYSCALL (0x0F 0x05) entry & dispatcher ----
    extern "C" void userland_syscall_dispatch(SyscallFrame* f) {
        uint64_t num = f->rax;
        
        if (num == SYS_EXIT && g_active_depth > 0) {
            uint64_t slot = g_active_depth - 1;
            if (g_ret_rip[slot] != 0) {
                f->rip    = g_ret_rip[slot];
                f->rsp    = g_ret_rsp[slot];
                f->cs     = g_kernel_cs;
                f->ss     = g_kernel_ss;
                f->rflags = 0x202;
                return;
            }
        }


        if (num < MAX_SYSCALLS && g_syscalls[num] != nullptr) {
            f->rax = g_syscalls[num](f->rdi, f->rsi, f->rdx);
        } else {
            f->rax = static_cast<uint64_t>(-1);
        }
    }

    __attribute__((naked)) void syscall_entry_stub() {
        asm volatile(
            "movq %%rsp, g_user_rsp_scratch(%%rip)\n"
            "movq g_syscall_rsp0(%%rip), %%rsp\n"
            "pushq g_user_ss64(%%rip)\n"        // SS (user data)
            "pushq g_user_rsp_scratch(%%rip)\n" // RSP
            "pushq %%r11\n"                     // RFLAGS saved by SYSCALL
            "pushq g_user_cs64(%%rip)\n"        // CS (user code)
            "pushq %%rcx\n"          // RIP saved by SYSCALL
            "pushq %%rax\n"
            "pushq %%rbx\n"
            "pushq %%rcx\n"
            "pushq %%rdx\n"
            "pushq %%rsi\n"
            "pushq %%rdi\n"
            "pushq %%rbp\n"
            "pushq %%r8\n"
            "pushq %%r9\n"
            "pushq %%r10\n"
            "pushq %%r11\n"
            "pushq %%r12\n"
            "pushq %%r13\n"
            "pushq %%r14\n"
            "pushq %%r15\n"
            "movq  %%rsp, %%rdi\n"
            "cld\n"
            "call  userland_syscall_dispatch\n"
            "popq  %%r15\n"
            "popq  %%r14\n"
            "popq  %%r13\n"
            "popq  %%r12\n"
            "popq  %%r11\n"
            "popq  %%r10\n"
            "popq  %%r9\n"
            "popq  %%r8\n"
            "popq  %%rbp\n"
            "popq  %%rdi\n"
            "popq  %%rsi\n"
            "popq  %%rdx\n"
            "popq  %%rcx\n"
            "popq  %%rbx\n"
            "popq  %%rax\n"
            "iretq\n"
            ::: "memory"
        );
    }

    void setup_syscall_msrs() {
        // Enable EFER.SCE (bit 0)
        uint64_t efer = rdmsr(MSR_EFER);
        wrmsr(MSR_EFER, efer | 1ULL);

        // STAR: [47:32] = kernel CS, [63:48] = user base selector
        uint64_t star = (static_cast<uint64_t>(g_user_base_sel) << 48)
                      | (static_cast<uint64_t>(g_kernel_cs) << 32);
        wrmsr(MSR_STAR, star);

        // LSTAR: kernel entry point for `syscall`
        wrmsr(MSR_LSTAR, reinterpret_cast<uint64_t>(syscall_entry_stub));

        // FMASK: clear IF (bit 9) on `syscall` entry
        wrmsr(MSR_FMASK, 0x200ULL);
    }

    // ---- Built-in basic syscalls ----
    uint64_t builtin_ping(uint64_t, uint64_t, uint64_t) {
        return 0x4F4B; // "OK"
    }
    uint64_t builtin_write(uint64_t fd, uint64_t buf_addr, uint64_t len) {
        if (fd != 1 && fd != 2) return static_cast<uint64_t>(-1);
        const char* buf = reinterpret_cast<const char*>(buf_addr);
        if (!buf) return static_cast<uint64_t>(-1);
        if (len > 4096) len = 4096;

        char tmp[256];
        uint64_t done = 0;
        while (done < len) {
            uint64_t chunk = len - done;
            if (chunk > sizeof(tmp) - 1) chunk = sizeof(tmp) - 1;
            for (uint64_t i = 0; i < chunk; i++) {
                tmp[i] = buf[done + i];
            }
            tmp[chunk] = '\0';
            std::cout(tmp);
            done += chunk;
        }
        return len;
    }


    uint64_t builtin_print(uint64_t str_addr, uint64_t, uint64_t) {
        const char* s = reinterpret_cast<const char*>(str_addr);
        if (!s) return static_cast<uint64_t>(-1);
        std::cout(s);
        return 0;
    }
    uint64_t builtin_execute_elf(uint64_t str_addr, uint64_t, uint64_t) {
        if (g_active_depth >= MAX_NEST) return static_cast<uint64_t>(-1);
        const char* s = reinterpret_cast<const char*>(str_addr);
        if (!s) return static_cast<uint64_t>(-1);

        const char* f = File::Read(s);
        if (!f || File::last_read_size == 0) return static_cast<uint64_t>(-1);

        UserSpace::ExecuteElf(f, File::last_read_size);
        return 0;
    }



    uint64_t builtin_print_int(uint64_t val, uint64_t, uint64_t) {
        std::cout(static_cast<int>(val));
        return 0;
    }

    uint64_t builtin_putchar(uint64_t ch, uint64_t, uint64_t) {
        char out[2] = { static_cast<char>(ch), '\0' };
        std::cout(out);
        return 0;
    }

    uint64_t builtin_getchar(uint64_t, uint64_t, uint64_t) {
        asm volatile("sti");
        char c = std::getchar();
        asm volatile("cli");
        return static_cast<uint64_t>(static_cast<unsigned char>(c));
    }

    uint64_t builtin_readline(uint64_t buf_addr, uint64_t max_len, uint64_t) {
        char* dst = reinterpret_cast<char*>(buf_addr);
        if (!dst || max_len == 0) return 0;
        asm volatile("sti");
        string line = std::readline();
        asm volatile("cli");
        if (!line) {
            dst[0] = '\0';
            return 0;
        }
        uint64_t i = 0;
        while (i + 1 < max_len && line[i] != '\0') {
            dst[i] = line[i];
            i++;
        }
        dst[i] = '\0';
        return i;
    }

    uint64_t builtin_cls(uint64_t, uint64_t, uint64_t) {
        std::cls();
        return 0;
    }

    uint64_t builtin_alloc(uint64_t bytes, uint64_t, uint64_t) {
        if (bytes == 0) return 0;
        uint64_t aligned = (bytes + 15ULL) & ~15ULL;
        if (g_user_heap_off + aligned > sizeof(g_user_heap)) return 0;
        uint64_t ptr = reinterpret_cast<uint64_t>(&g_user_heap[g_user_heap_off]);
        g_user_heap_off += aligned;
        return ptr;
    }

    uint64_t builtin_reboot(uint64_t, uint64_t, uint64_t) {
        Hal::Power::Reboot();
        return 0;
    }

    uint64_t builtin_shutdown(uint64_t, uint64_t, uint64_t) {
        Hal::Power::Shutdown();
        return 0;
    }

    void register_default_syscalls() {
        auto set_if_empty = [](uint64_t num, syscall_fn_t fn) {
            if (num < MAX_SYSCALLS - 1 && g_syscalls[num] == nullptr) {
                g_syscalls[num] = fn;
            }
        };
        set_if_empty(SYS_PING,      builtin_ping);
        set_if_empty(SYS_WRITE,     builtin_write);
        set_if_empty(SYS_PRINT,     builtin_print);
        set_if_empty(SYS_PRINT_INT, builtin_print_int);
        set_if_empty(SYS_PUTCHAR,   builtin_putchar);
        set_if_empty(SYS_GETCHAR,   builtin_getchar);
        set_if_empty(SYS_READLINE,  builtin_readline);
        set_if_empty(SYS_CLS,       builtin_cls);
        set_if_empty(SYS_ALLOC,     builtin_alloc);
        set_if_empty(SYS_REBOOT,    builtin_reboot);
        set_if_empty(SYS_SHUTDOWN,  builtin_shutdown);
        set_if_empty(SYS_ELF_EXEC,  builtin_execute_elf);
    }

    // Default ring-3 entry if userland_init() is called with no custom entry:
void default_user_entry() {
    asm volatile(
        "mov $1, %%rax\n"        // SYS_WRITE
        "mov $1, %%rdi\n"        // fd = 1 (stdout)
        "lea 2f(%%rip), %%rsi\n" // pointer to inline string
        "mov $3f - 2f, %%rdx\n"  // exact byte length computed by assembler
        "syscall\n"
        "jmp 4f\n"
        "2: .ascii \"CPPOS_SDK USERLAND INITIALIZED!\\r\\n\"\n"
        "3:\n"
        "4:\n"
        "mov $63, %%rax\n"       // SYS_EXIT
        "xor %%rdi, %%rdi\n"
        "syscall\n"
        "1:\n"
        "pause\n"
        "jmp 1b\n"
        ::: "rax", "rdi", "rsi", "rdx", "rcx", "r11", "memory"
    );
}

    extern "C" [[noreturn]] void enter_ring3(void (*entry)(void), void* user_stack_top) {
        uint64_t ucode = g_user_code_sel;
        uint64_t udata = g_user_data_sel;
        uint64_t rip   = reinterpret_cast<uint64_t>(entry);
        uint64_t rsp   = reinterpret_cast<uint64_t>(user_stack_top);

        asm volatile(
            "mov %0, %%ds\n"
            "mov %0, %%es\n"
            "mov %0, %%fs\n"
            "mov %0, %%gs\n"
            "push %0\n"          // SS
            "push %1\n"          // RSP
            "pushfq\n"
            "orq $0x200, (%%rsp)\n" // IF = 1
            "push %2\n"          // CS
            "push %3\n"          // RIP
            "iretq\n"
            :
            : "r"(udata), "r"(rsp), "r"(ucode), "r"(rip)
            : "memory"
        );
        __builtin_unreachable();
    }

    __attribute__((noinline)) void run_ring3(void (*entry)(void), void* user_stack_top, uint64_t slot) {
        uint64_t prev_rsp0 = g_syscall_rsp0;
        g_syscall_rsp0 = reinterpret_cast<uint64_t>(
            g_kernel_int_stacks[slot] + sizeof(g_kernel_int_stacks[slot])
        );
        g_tss.rsp0 = g_syscall_rsp0;
        g_active_depth = slot + 1;

        asm volatile(
            "pushq %%rbx\n"
            "pushq %%rbp\n"
            "pushq %%r12\n"
            "pushq %%r13\n"
            "pushq %%r14\n"
            "pushq %%r15\n"
            "movq  %%rsp, %0\n"
            "leaq  1f(%%rip), %%rax\n"
            "movq  %%rax, %1\n"
            "movq  %2, %%rdi\n"
            "movq  %3, %%rsi\n"
            "call  enter_ring3\n"
            "1:\n"
            "popq  %%r15\n"
            "popq  %%r14\n"
            "popq  %%r13\n"
            "popq  %%r12\n"
            "popq  %%rbp\n"
            "popq  %%rbx\n"
            : "=m"(g_ret_rsp[slot]), "=m"(g_ret_rip[slot])
            : "r"(reinterpret_cast<uint64_t>(entry)),
              "r"(reinterpret_cast<uint64_t>(user_stack_top))
            : "rax", "rcx", "rdx", "rsi", "rdi", "r8", "r9", "r10", "r11", "memory"
        );

        g_ret_rip[slot] = 0;
        g_ret_rsp[slot] = 0;
        g_active_depth  = slot;
        g_syscall_rsp0  = prev_rsp0;
        g_tss.rsp0      = prev_rsp0;
    }

} // namespace

bool register_syscall(uint64_t num, syscall_fn_t handler) {
    if (num >= MAX_SYSCALLS - 1) return false; // reserve 63 for SYS_EXIT
    g_syscalls[num] = handler;
    return true;
}

void userland_init_with(void (*entry)(void)) {
    if (g_active_depth >= MAX_NEST) return;
    if (!entry) entry = default_user_entry;

    if (!g_hw_initialized) {
        setup_gdt_from_limine();
        setup_syscall_msrs();
        register_default_syscalls();
        allow_user_range(g_user_heap, sizeof(g_user_heap));
        g_hw_initialized = true;
    }

    uint64_t slot = g_active_depth;
    allow_user_range(reinterpret_cast<const void*>(entry), 4096);
    allow_user_range(g_user_stacks[slot], sizeof(g_user_stacks[slot]));

    run_ring3(entry, g_user_stacks[slot] + sizeof(g_user_stacks[slot]), slot);
}

extern "C" void userland_init(void) {
    userland_init_with(default_user_entry);
}
namespace {

    struct Elf64_Ehdr {
        uint8_t  e_ident[16];
        uint16_t e_type;
        uint16_t e_machine;
        uint32_t e_version;
        uint64_t e_entry;
        uint64_t e_phoff;
        uint64_t e_shoff;
        uint32_t e_flags;
        uint16_t e_ehsize;
        uint16_t e_phentsize;
        uint16_t e_phnum;
        uint16_t e_shentsize;
        uint16_t e_shnum;
        uint16_t e_shstrndx;
    };

    struct Elf64_Phdr {
        uint32_t p_type;
        uint32_t p_flags;
        uint64_t p_offset;
        uint64_t p_vaddr;
        uint64_t p_paddr;
        uint64_t p_filesz;
        uint64_t p_memsz;
        uint64_t p_align;
    };

    constexpr uint32_t PT_LOAD    = 1;
    constexpr uint16_t ET_EXEC    = 2;
    constexpr uint16_t ET_DYN     = 3;
    constexpr uint16_t EM_X86_64  = 62;


} 

void (*load_elf64_pie(const uint8_t* file, uint64_t file_size))(void) {
    if (!file || file_size < sizeof(Elf64_Ehdr)) return nullptr;

    const auto* eh = reinterpret_cast<const Elf64_Ehdr*>(file);

    if (eh->e_ident[0] != 0x7F || eh->e_ident[1] != 'E' ||
        eh->e_ident[2] != 'L'  || eh->e_ident[3] != 'F' ||
        eh->e_ident[4] != 2    || eh->e_ident[5] != 1   ||
        eh->e_machine  != EM_X86_64 ||
        (eh->e_type != ET_DYN && eh->e_type != ET_EXEC)) {
        return nullptr;
    }

    if (eh->e_phentsize < sizeof(Elf64_Phdr)) return nullptr;
    uint64_t ph_end = eh->e_phoff + static_cast<uint64_t>(eh->e_phnum) * eh->e_phentsize;
    if (ph_end < eh->e_phoff || ph_end > file_size) return nullptr;

    uint64_t slot = g_active_depth < MAX_NEST ? g_active_depth : (MAX_NEST - 1);
    uint8_t* arena = g_elf_arenas[slot];

    for (uint64_t i = 0; i < ARENA_SIZE; ++i) {
        arena[i] = 0;
    }


    uint64_t min_vaddr = ~0ULL;
    for (uint16_t i = 0; i < eh->e_phnum; ++i) {
        const auto* ph = reinterpret_cast<const Elf64_Phdr*>(
            file + eh->e_phoff + static_cast<uint64_t>(i) * eh->e_phentsize
        );
        if (ph->p_type == PT_LOAD && ph->p_vaddr < min_vaddr) {
            min_vaddr = ph->p_vaddr;
        }
    }
    if (min_vaddr == ~0ULL) return nullptr;

    uint64_t max_end = 0;
    for (uint16_t i = 0; i < eh->e_phnum; ++i) {
        const auto* ph = reinterpret_cast<const Elf64_Phdr*>(
            file + eh->e_phoff + static_cast<uint64_t>(i) * eh->e_phentsize
        );
        if (ph->p_type != PT_LOAD) continue;
        if (ph->p_memsz < ph->p_filesz) return nullptr;
        if (ph->p_offset + ph->p_filesz > file_size) return nullptr;

              uint64_t rel = ph->p_vaddr - min_vaddr;
        if (rel + ph->p_memsz > ARENA_SIZE) return nullptr;

        for (uint64_t b = 0; b < ph->p_filesz; ++b) {
            arena[rel + b] = file[ph->p_offset + b];
        }
        if (rel + ph->p_memsz > max_end) {
            max_end = rel + ph->p_memsz;
        }
    }

    if (eh->e_entry < min_vaddr || (eh->e_entry - min_vaddr) >= max_end) {
        return nullptr;
    }

    allow_user_range(arena, max_end);
    return reinterpret_cast<void (*)(void)>(arena + (eh->e_entry - min_vaddr));
}
