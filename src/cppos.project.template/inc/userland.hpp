#pragma once
#include <stdint.h>

// Built-in basic syscalls (auto-registered in userland_init() unless overridden).
constexpr uint64_t SYS_PING      = 0;
constexpr uint64_t SYS_WRITE     = 1;  // (fd, buf, len)
constexpr uint64_t SYS_PRINT     = 2;  // (const char* str)
constexpr uint64_t SYS_PRINT_INT = 3;  // (int val)
constexpr uint64_t SYS_PUTCHAR   = 4;  // (char ch)
constexpr uint64_t SYS_GETCHAR   = 5;  // () -> char
constexpr uint64_t SYS_READLINE  = 6;  // (char* buf, uint64_t max_len) -> len
constexpr uint64_t SYS_CLS       = 7;  // ()
constexpr uint64_t SYS_ALLOC     = 8;  // (uint64_t bytes) -> user ptr or 0
constexpr uint64_t SYS_REBOOT    = 9;  // ()
constexpr uint64_t SYS_SHUTDOWN  = 10; // ()
constexpr uint64_t SYS_ELF_EXEC  = 11; // (char* file)
constexpr uint64_t SYS_EXIT      = 63; // (code) -> returns to ring 0

// Signature for a custom syscall handler:
//   rax = syscall number, rdi = arg1, rsi = arg2, rdx = arg3
//   return value goes back to userland in rax.
using syscall_fn_t = uint64_t (*)(uint64_t arg1, uint64_t arg2, uint64_t arg3);

// Register a custom handler for `syscall` (0x0F 0x05) number `num` (0..62).
bool register_syscall(uint64_t num, syscall_fn_t handler);

// Copies Limine's GDT, appends ring-3 segments + TSS, configures SYSCALL/SYSRET
// MSRs, auto-registers basic syscalls, runs ring 3, and returns on SYS_EXIT.
extern "C" void userland_init(void);

// Same as userland_init(), but jumps to your own ring-3 entry function.
void userland_init_with(void (*entry)(void));
void (*load_elf64_pie(const uint8_t* file, uint64_t file_size))(void);