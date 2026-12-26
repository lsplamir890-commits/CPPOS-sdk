
#define LIMINE_API_REVISION 3
#include "limine.h"
typedef unsigned int uint32_t;
#include "flanterm.h"
#include "stdlib.hpp"
#include "flanterm_backends/fb.h"
#include "ff.h"     
#include "ahci.h"  
extern "C" {
    #include "flanterm_backends/fb.h"
}
//#include "idt.hpp"
#include "string.h"
#include <stdint.h>
#include "userland.hpp"

__attribute__((used, section(".limine_requests")))
static volatile struct limine_efi_system_table_request efi_sys_table_request = {
    .id = LIMINE_EFI_SYSTEM_TABLE_REQUEST_ID,
    .revision = 0
};
alignas(8) __attribute__((used))
static volatile struct limine_framebuffer_request framebuffer_request = {
    .id = LIMINE_FRAMEBUFFER_REQUEST_ID,
    .revision = 0
};
    namespace idt {
        extern void (*usb_pump_hook)();
    }
namespace std {
    struct flanterm_context *ft_ctx = nullptr;
volatile char key_buf[64];
volatile int  key_head = 0, key_tail = 0;

    bool is_null_or_empty(string s) {
        return s == NULL || s[0] == '\0';
    }
    void init() {
        struct limine_framebuffer *fb = framebuffer_request.response->framebuffers[0];
        
        ft_ctx = flanterm_fb_init(
            NULL,
            NULL,
            (uint32_t *)fb->address, fb->width, fb->height, fb->pitch,
            fb->red_mask_size, fb->red_mask_shift,
            fb->green_mask_size, fb->green_mask_shift,
            fb->blue_mask_size, fb->blue_mask_shift,
            NULL,
            NULL, NULL,
            NULL, NULL,
            NULL, NULL,
            NULL, 0, 0, 1,
            0, 0,
            0,
            0,
            true
        );
    }



    void cout(const char* text) {
        size_t len = 0;
        while (text[len] != '\0') len++;
        flanterm_write(ft_ctx, text, len);
        
    }
    void cout(uint64_t val) {
        char buf[19];
        const char* hex = "0123456789ABCDEF";
        buf[0] = '0';
        buf[1] = 'x';
        for (int i = 15; i >= 0; i--) {
            buf[2 + i] = hex[val & 0xF];
            val >>= 4;
        }
        buf[18] = '\0';
        cout(buf); 
    }
    void cout(int num) {
        if (num < 0) {
            cout("-");
            num = -num;
        }
        char buf[12];
        int idx = 0;
        if (num == 0) {
            buf[idx++] = '0';
        } else {
            while (num > 0) {
                buf[idx++] = '0' + (num % 10);
                num /= 10;
            }
        }
        while (idx > 0) {
            char out[2] = { buf[--idx], '\0' };
            cout(out);
        }
    }
    void cls()
    {
        flanterm_clear(ft_ctx, true);
    }
    



    char getchar() {
        while (key_head == key_tail) {
            if (idt::usb_pump_hook) {
                asm volatile("cli");
                idt::usb_pump_hook();
                asm volatile("sti");
            }
            asm volatile("pause");
        }

        char c = key_buf[key_tail];
        key_tail = (key_tail + 1) % 64;

        if (c == '\n') cout("\r\n");
        else if (c != '\b') {
            char str[2] = { c, '\0' };
            cout(str);
        }
        return c;
    }



    string readline() {
        string line;
        int len = 0;
        while (true) {
            char c = getchar();
            if (c == '\n') {
                line.data[len] = '\0';
                return line;
            }
            if (c == '\b') {
                if (len > 0) {
                    len--;          
                    cout("\b \b");   
                }
            } else if (len < 511) {
                line.data[len++] = c;
            }
        }
    }
    // int strcmp(const char* a, const char* b) {
    //     while (*a && (*a == *b)) {
    //         a++;
    //         b++;
    //     }
    //     return *(const unsigned char*)a - *(const unsigned char*)b;
    // }
    int strcmp(const char* a, const char* b, int arg) {
        while (arg && *a) {
            if (*a++ == ' ') arg--;
        }
        while (*a && *a != ' ' && (*a == *b)) {
            a++;
            b++;
        }
        if (*a == ' ') return -(const unsigned char)*b;
        return *(const unsigned char*)a - *(const unsigned char*)b;
    }
string get_arg(const char* a, int arg) {
    static char bufs[4][256];
    static int slot = 0;
    char* buf = bufs[slot++ & 3];

    while (arg && *a) {
        if (*a++ == ' ') arg--;
    }
    int i = 0;
    while (a[i] && a[i] != ' ' && i < 255) {
        buf[i] = a[i];
        i++;
    }
    buf[i] = '\0';
    return (string)buf;
}
    KernelResultForCppos DisableCanvas()
    {
        Canvas::Clear();
        Canvas::Display();
        KernelConsole::EnableCursor();
        std::cls();
        std::cout(std::version);
        std::cout("\r\n");
        return K_RES_OK;
    }

}
namespace Canvas {
    static uint32_t backbuffer[1920 * 1080];
    bool IsModified = false;
    

    void Init() {
        struct limine_framebuffer *fb = framebuffer_request.response->framebuffers[0];
        MouseManager::ScreenWidth  = fb->width;
        MouseManager::ScreenHeight = fb->height;
        KernelConsole::SetBackgroundColor(ConsoleColor::Black);
        std::cls();
        KernelConsole::DisableCursor();
         IsModified = true;
    }

    void DrawPixel(uint64_t x, uint64_t y, Colors color) {
        struct limine_framebuffer *fb = framebuffer_request.response->framebuffers[0];
        if (x >= fb->width || y >= fb->height) return;

        backbuffer[y * (fb->pitch / 4) + x] = static_cast<uint32_t>(color);

        IsModified = true;
    }
    void DrawRect(uint64_t x, uint64_t y, uint64_t width, uint64_t height, Colors color) {
        for (uint64_t dy = 0; dy < height; dy++) {
            for (uint64_t dx = 0; dx < width; dx++) {
                DrawPixel(x + dx, y + dy, color);
            }
        }
         IsModified = true;
    }
     bool IsMouseOn(int x, int y, int width, int height)
        {
            int mx = MouseManager::X;
            int my = MouseManager::Y;

            return (mx >= x && mx < (x + width) &&
                    my >= y && my < (y + height));
        }

    void Clear(Colors color) {
        struct limine_framebuffer *fb = framebuffer_request.response->framebuffers[0];
        uint32_t rgb = static_cast<uint32_t>(color);
        uint64_t rgb64 = ((uint64_t)rgb << 32) | rgb;
        uint64_t* buf64 = (uint64_t*)backbuffer;
        uint64_t qwords = ((fb->pitch / 4) * fb->height) / 2;

        for (uint64_t i = 0; i < qwords; i++) {
            buf64[i] = rgb64;
        }
        IsModified = true;
    }

    void Display() {
        if(IsModified)
        {
            struct limine_framebuffer *fb = framebuffer_request.response->framebuffers[0];
            uint64_t* dst = (uint64_t*)fb->address;
            uint64_t* src = (uint64_t*)backbuffer;
            uint64_t qwords = (fb->pitch * fb->height) / 8;

            for (uint64_t i = 0; i < qwords; i++) {
                dst[i] = src[i];
            }
            IsModified = false;
        }

    }
    void DrawBMP24(const char* bmp_raw, int dest_x, int dest_y, int dest_w, int dest_h) {
        const uint8_t* bmp = reinterpret_cast<const uint8_t*>(bmp_raw);
        if (bmp[0] != 'B' || bmp[1] != 'M') return;

        struct limine_framebuffer *fb = framebuffer_request.response->framebuffers[0];
        uint32_t pitch_pixels = fb->pitch / 4;

        uint32_t data_offset = *(const uint32_t*)(bmp + 10);
        int32_t  bmp_w       = *(const int32_t*)(bmp + 18);
        int32_t  bmp_h       = *(const int32_t*)(bmp + 22);

        int row_stride = (bmp_w * 3 + 3) & ~3;
        const uint8_t* pixels = bmp + data_offset;

        for (int y = 0; y < dest_h; y++) {
            uint64_t screen_y = dest_y + y;
            if (screen_y >= fb->height) continue;

            int src_y = (y * bmp_h) / dest_h;
            const uint8_t* row = pixels + (bmp_h - 1 - src_y) * row_stride;

            for (int x = 0; x < dest_w; x++) {
                uint64_t screen_x = dest_x + x;
                if (screen_x >= fb->width) continue;

                int src_x = (x * bmp_w) / dest_w;

                uint8_t b = row[src_x * 3 + 0];
                uint8_t g = row[src_x * 3 + 1];
                uint8_t r = row[src_x * 3 + 2];

                backbuffer[screen_y * pitch_pixels + screen_x] = (r << 16) | (g << 8) | b;
            }
        }
        IsModified = true;
    }
    void DrawBMP(const char* bmp_raw, int dest_x, int dest_y, int dest_w, int dest_h) {
        const uint8_t* bmp = reinterpret_cast<const uint8_t*>(bmp_raw);
        if (bmp[0] != 'B' || bmp[1] != 'M') return;

        struct limine_framebuffer *fb = framebuffer_request.response->framebuffers[0];
        uint32_t pitch_pixels = fb->pitch / 4;

        uint32_t data_offset = *(const uint32_t*)(bmp + 10);
        int32_t  bmp_w       = *(const int32_t*)(bmp + 18);
        int32_t  raw_h       = *(const int32_t*)(bmp + 22);
        uint16_t bpp         = *(const uint16_t*)(bmp + 28);

        if (bpp != 24 && bpp != 32) return;

        bool bottom_up = raw_h > 0;
        int32_t bmp_h = bottom_up ? raw_h : -raw_h;

        int bytes_per_px = bpp / 8;
        int row_stride = (bmp_w * bytes_per_px + 3) & ~3;
        const uint8_t* pixels = bmp + data_offset;

        for (int y = 0; y < dest_h; y++) {
            uint64_t screen_y = dest_y + y;
            if (screen_y >= fb->height) continue;

            int src_y = (y * bmp_h) / dest_h;
            int row_index = bottom_up ? (bmp_h - 1 - src_y) : src_y;
            const uint8_t* row = pixels + row_index * row_stride;

            for (int x = 0; x < dest_w; x++) {
                uint64_t screen_x = dest_x + x;
                if (screen_x >= fb->width) continue;

                int src_x = (x * bmp_w) / dest_w;
                const uint8_t* px = row + src_x * bytes_per_px;

                if (bpp == 32 && px[3] == 0) continue;

                uint8_t b = px[0];
                uint8_t g = px[1];
                uint8_t r = px[2];

                backbuffer[screen_y * pitch_pixels + screen_x] = (r << 16) | (g << 8) | b;
            }
        }
        IsModified = true;
    }

    void DrawBMP32(const char* bmp_raw, int dest_x, int dest_y, int dest_w, int dest_h) {
        const uint8_t* bmp = reinterpret_cast<const uint8_t*>(bmp_raw);
        if (bmp[0] != 'B' || bmp[1] != 'M') return;

        struct limine_framebuffer *fb = framebuffer_request.response->framebuffers[0];
        uint32_t pitch_pixels = fb->pitch / 4;

        uint32_t data_offset = *(const uint32_t*)(bmp + 10);
        int32_t  bmp_w       = *(const int32_t*)(bmp + 18);
        int32_t  bmp_h       = *(const int32_t*)(bmp + 22);

        const uint8_t* pixels = bmp + data_offset;

        for (int y = 0; y < dest_h; y++) {
            uint64_t screen_y = dest_y + y;
            if (screen_y >= fb->height) continue;

            int src_y = (y * bmp_h) / dest_h;
            const uint8_t* row = pixels + (bmp_h - 1 - src_y) * (bmp_w * 4);

            for (int x = 0; x < dest_w; x++) {
                uint64_t screen_x = dest_x + x;
                if (screen_x >= fb->width) continue;

                int src_x = (x * bmp_w) / dest_w;

                uint8_t b = row[src_x * 4 + 0];
                uint8_t g = row[src_x * 4 + 1];
                uint8_t r = row[src_x * 4 + 2];
                uint8_t a = row[src_x * 4 + 3];

                if (a == 0) continue;

                backbuffer[screen_y * pitch_pixels + screen_x] = (r << 16) | (g << 8) | b;
            }
        }
        IsModified = true;
    }

}

namespace File
{
    FATFS fs;
    bool Exists(string path)
    {
        FIL fil;
        if (f_open(&fil, path, FA_READ) == FR_OK) {
            f_close(&fil);
            return true;
        }
        return false;
    }
    void InitVFS(string mount)
    {
        ahci_init();
        FRESULT res = f_mount(&fs, mount, 1);
        if(res == FR_NO_FILESYSTEM)
        {
            static BYTE work[4096];
            res = f_mkfs(mount, 0, work, sizeof(work));
            if (res != FR_OK) {
                KernelConsole::Panic("FORMAT_FAIL\r\nTHE VFS FAILED WHILE TRYING TO FORMAT A PARTITION");
                return;
            }
            res = f_mount(&fs,mount, 1);
        }
            if (res != FR_OK) {
                
                KernelConsole::Panic("FAILED_INIT_VFS\r\n NO INFORMATION");

                return;
            }
                f_chdrive(mount);
    std::cout("[FS] Filesystem mounted sucessfully!\r\n");
    }
    char* GetAllFiles() {
        static char buf[4096];
        char* p = buf;
        DIR d; FILINFO f;
        f_opendir(&d, ".");
        while (f_readdir(&d, &f) == FR_OK && f.fname[0]) {
            if (!(f.fattrib & AM_DIR)) {
                for (char* s = f.fname; *s; *p++ = *s++);
                *p++ = '\r';
                *p++ = '\n';
            }
        }
        *p = 0;
        return buf;
    }
    

    char* Read(string path)
    {
        static char buf[4096];
        FIL fp;
        UINT br = 0;

        if (f_open(&fp, path, FA_READ) != FR_OK) {
            last_read_size = 0;
            return nullptr;
        }
        f_read(&fp, buf, sizeof(buf) - 1, &br);
        buf[br] = '\0';
        last_read_size = br;
        f_close(&fp);

        return buf;
    }


    FRESULT Delete(string path)
    {
        return f_unlink(path);
    }
    FRESULT SetDrive(string drive)
    {
        return f_chdrive(drive);
    }
        
    FRESULT Rename(string oldPath, string newPath)
    {
        return f_rename(oldPath, newPath);
    }
    FRESULT Write(string path, const void* data, UINT len)
    {
        FIL fil;
        UINT bytesWritten;

        FRESULT res = f_open(&fil, path, FA_CREATE_ALWAYS | FA_WRITE);
        if (res != FR_OK) return res;

        res = f_write(&fil, data, len, &bytesWritten);
        f_close(&fil);
        return res;
    }

    FRESULT Append(string path, string data)
    {
        FIL fil;
        UINT bytesWritten;
        UINT len = 0;
        while (data[len]) len++;

        FRESULT res = f_open(&fil, path, FA_OPEN_APPEND | FA_WRITE);
        if (res != FR_OK) return res;

        res = f_write(&fil, data, len, &bytesWritten);
        f_close(&fil);
        return res;
    }
}
namespace Directory
{
    string GetCurrentDirectory()
    {
        static char cwd[256];
        if (f_getcwd(cwd, sizeof(cwd)) == FR_OK) {
            return cwd;
        }
        cwd[0] = '\0';
        return cwd;
    }
    bool Exists(string path)
    {
        DIR dir;
        if (f_opendir(&dir, path) == FR_OK) {
            f_closedir(&dir);
            return true;
        }
        return false;
    }
    FRESULT SetDirectory(string path)
    {
        return f_chdir(path);
    }
    FRESULT MakeDirectory(string name)
    {
        return f_mkdir(name);
    }
    FRESULT Delete(string name)
    {
        return f_rmdir(name);
    }
    char* GetAllDirectories() {
        
        static char buf[4096];
        char* p = buf;
        DIR d; FILINFO f;
        f_opendir(&d, ".");
        while (f_readdir(&d, &f) == FR_OK && f.fname[0]) {
            if (f.fattrib & AM_DIR) {
                for (char* s = f.fname; *s; *p++ = *s++);
                *p++ = '\r';
                *p++ = '\n';
            }
        }
        *p = 0;
        return buf;
    }
}
namespace KernelConsole
{


     void SetForegroundColor(int color) {
        if (color == 0) std::cout("\033[30m");
        else if (color == 1) std::cout("\033[31m");
        else if (color == 2) std::cout("\033[32m");
        else if (color == 3) std::cout("\033[33m");
        else if (color == 4) std::cout("\033[34m");
        else if (color == 5) std::cout("\033[35m");
        else if (color == 6) std::cout("\033[36m");
        else if (color == 7) std::cout("\033[37m");
        else std::cout("\033[39m"); 
        
    }

 void SetBackgroundColor(int color) {
        if (color == 0) std::cout("\033[40m");
        else if (color == 1) std::cout("\033[41m");
        else if (color == 2) std::cout("\033[42m");
        else if (color == 3) std::cout("\033[43m");
        else if (color == 4) std::cout("\033[44m");
        else if (color == 5) std::cout("\033[45m");
        else if (color == 6) std::cout("\033[46m");
        else if (color == 7) std::cout("\033[47m");
        else std::cout("\033[49m"); 
    }

    inline void ResetColor() {
        std::cout("\033[0m");
    }

    void Panic(const char* dump)
    {
        KernelConsole::SetBackgroundColor(ConsoleColor::Blue);
        KernelConsole::DisableCursor();
        std::cls();
        
        std::cout("Cppos sdk version ");
        std::cout(std::version);
        std::cout(" Has crashed. The dump given by caller is:\r\n");
        std::cout(dump);
        std::cout("\r\n\r\nHALTING...");
        Hal::Power::Halt();
    }
    void EnableCursor()
    {
        std::cout("\033[?25h");

    }
    void DisableCursor()
    {
        std::cout("\033[?25l");
        
    }
    void debugSh(const char* prompt)
    {
        KernelConsole::SetBackgroundColor(ConsoleColor::Blue);
        std::cls();
        std::cout("Welcome to tinysh!\r\n");
        KernelConsole::EnableCursor();
        while(true)
        {
            KernelConsole::SetForegroundColor(ConsoleColor::White);
            std::cout(prompt);
            string input = std::readline();
 
            if(std::strcmp(input,"help") == 0)
            {
                std::cout("Available commands:\r\n");
                std::cout(" help    - Shows all the commands\r\n");
                std::cout(" halt    - Halts the current kernel\r\n");
                std::cout(" vers    - Shows CPPOS current version\r\n");
                std::cout(" cpuex   - launches an Cpu exepction doing 1/0 \r\n");
                std::cout(" A    - Shows all the commands\r\n");
            }
            else if(std::strcmp(input,"cpuex") == 0)
            {
                int nm1 = 0;
                int num2 = 10;
                std::cout(num2 / nm1);
            }
            else if(std::strcmp(input,"halt") == 0)
            {
                std::cls();
                KernelConsole::Panic("FORCED_CRASH");
            }
            else if(std::strcmp(input,"vers"))
            {
                std::cout(std::version);
                std::cout("\r\n");
            }
            else
            
            {
                KernelConsole::SetForegroundColor(ConsoleColor::Red);
                std::cout("Unknown command.\r\n");
                KernelConsole::SetForegroundColor(ConsoleColor::White);
            }
        }
        
    }
}
namespace Hal
{
    enum EFI_RESET_TYPE {
    EfiResetCold = 0,
    EfiResetWarm = 1,
    EfiResetShutdown = 2
    };
    struct EFI_GUID {
        uint32_t Data1;
        uint16_t Data2;
        uint16_t Data3;
        uint8_t  Data4[8];
    };

    struct EFI_RUNTIME_SERVICES {
        char _pad0[24 + 8 * 8];
        uint64_t (__attribute__((ms_abi)) *SetVariable)(
            const char16_t* VariableName,
            const EFI_GUID* VendorGuid,
            uint32_t        Attributes,
            size_t          DataSize,
            const void*     Data
        );
        char _pad1[8]; // skips GetNextHighMonotonicCount (slot 9)
        void (__attribute__((ms_abi)) *ResetSystem)(
            EFI_RESET_TYPE ResetType,
            uint64_t ResetStatus,
            size_t DataSize,
            void* ResetData
        );
    };

    struct EFI_SYSTEM_TABLE {
        char _pad[24 + 16 + 48];
        EFI_RUNTIME_SERVICES* RuntimeServices;
    };
    void uefi_reset(EFI_RESET_TYPE type) {
        if (efi_sys_table_request.response != nullptr) {
            auto* sys_table = (EFI_SYSTEM_TABLE*)efi_sys_table_request.response->address;

            if (sys_table && sys_table->RuntimeServices) {
                asm volatile("cli");
                sys_table->RuntimeServices->ResetSystem(type, 0, 0, nullptr);
            }
        }

        while (1) asm volatile("hlt");
    }



    namespace Power
    {
        void Reboot()
        {
            uefi_reset(EfiResetCold);
        }
        void Shutdown()
        {
            uefi_reset(EfiResetShutdown);
        }
        void Halt()
        {
            for(;;)
                asm("hlt");
        }
    }
}
namespace UserSpace
{
    bool RegSysCall(uint64_t num, syscall_fn_t handler)
    {
        return register_syscall(num,handler);
    }
    __attribute__((noinline))
    void EnterToUserCode(void (*entry)(void))
    {
        alignas(16) void* prev_jmp[5];
        for (int i = 0; i < 5; ++i) prev_jmp[i] = g_fault_jmp[i];
        bool prev_in_user = g_in_user;

        g_in_user = true;
        if (__builtin_setjmp(g_fault_jmp) == 0) {
            userland_init_with(entry);
        } else {
            asm volatile("sti");
        }

        for (int i = 0; i < 5; ++i) g_fault_jmp[i] = prev_jmp[i];
        g_in_user = prev_in_user;
    }

    void BasicUserlandStubTest()
    {
        userland_init();
    }
    void ExecuteElf(const char* file, uint64_t file_size) {
        if (auto entry = load_elf64_pie(reinterpret_cast<const uint8_t*>(file), file_size)) {

            EnterToUserCode(entry);
        }
    }
    [[noreturn]] void TerminateCurrentApp()
    {
        g_in_user = false;
        __builtin_longjmp(g_fault_jmp, 1);
    }
}