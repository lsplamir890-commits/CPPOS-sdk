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

#include "string.h"
#include <stdint.h>
alignas(8) __attribute__((used))
static volatile struct limine_framebuffer_request framebuffer_request = {
    .id = LIMINE_FRAMEBUFFER_REQUEST_ID,
    .revision = 0
};

namespace std {
    struct flanterm_context *ft_ctx = nullptr;
volatile char key_buf[64];
volatile int  key_head = 0, key_tail = 0;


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
        while (key_head == key_tail) asm volatile("hlt");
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


}
namespace Canvas {
    static uint32_t backbuffer[1920 * 1080];

    

    void Init() {
        struct limine_framebuffer *fb = framebuffer_request.response->framebuffers[0];
        MouseManager::ScreenWidth  = fb->width;
        MouseManager::ScreenHeight = fb->height;
        KernelConsole::SetBackgroundColor(ConsoleColor::Black);
        std::cls();
        KernelConsole::DisableCursor();
    }

    void DrawPixel(uint64_t x, uint64_t y, ConsoleColor color) {
        struct limine_framebuffer *fb = framebuffer_request.response->framebuffers[0];
        if (x >= fb->width || y >= fb->height) return;

        backbuffer[y * (fb->pitch / 4) + x] = console_rgb[color];
    }

    void DrawRect(uint64_t x, uint64_t y, uint64_t width, uint64_t height, ConsoleColor color) {
        for (uint64_t dy = 0; dy < height; dy++) {
            for (uint64_t dx = 0; dx < width; dx++) {
                DrawPixel(x + dx, y + dy, color);
            }
        }
    }

    void Clear(ConsoleColor color) {
        struct limine_framebuffer *fb = framebuffer_request.response->framebuffers[0];
        uint32_t rgb = console_rgb[color];
        uint64_t rgb64 = ((uint64_t)rgb << 32) | rgb;
        uint64_t* buf64 = (uint64_t*)backbuffer;
        uint64_t qwords = ((fb->pitch / 4) * fb->height) / 2;

        for (uint64_t i = 0; i < qwords; i++) {
            buf64[i] = rgb64;
        }
    }

    void Display() {
        struct limine_framebuffer *fb = framebuffer_request.response->framebuffers[0];
        uint64_t* dst = (uint64_t*)fb->address;
        uint64_t* src = (uint64_t*)backbuffer;
        uint64_t qwords = (fb->pitch * fb->height) / 8;

        for (uint64_t i = 0; i < qwords; i++) {
            dst[i] = src[i];
        }
    }

}

namespace File
{
    FATFS fs;
    void InitVFS(string mount)
    {
        ahci_init();
        FRESULT res = f_mount(&fs, mount, 1);
        if(res == FR_NO_FILESYSTEM)
        {
            static BYTE work[4096];
            res = f_mkfs(mount, 0, work, sizeof(work));
            if (res != FR_OK) {
                KernelConsole::Panic("Failed to format drive!");
                return;
            }
            res = f_mount(&fs,mount, 1);
        }
            if (res != FR_OK) {
                
                KernelConsole::Panic("FAILED_INIT_VFS");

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
        UINT br;

        if (f_open(&fp, path, FA_READ) != FR_OK) return nullptr;
        f_read(&fp, buf, sizeof(buf) - 1, &br);
        buf[br] = '\0';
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
    FRESULT Write(string path, string data)
    {
        FIL fil;
        UINT bytesWritten;
        UINT len = 0;
        while (data[len]) len++;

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

    void Panic(const char* reason)
    {
        KernelConsole::SetBackgroundColor(ConsoleColor::Blue);
        KernelConsole::DisableCursor();
        std::cls();
        
        std::cout("\r\n :(\r\n");
        std::cout("         Something has caused your computer to crash.\r\n");
        std::cout("         Your computer will now Halt. You can try to investigate the issue.\r\n\r\n\r\n");
        std::cout(" CRASH_TYPE: ");
        std::cout(reason);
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
                KernelConsole::Panic("NORMAL_HALT");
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
    namespace Power
    {
        //TODO: REBOOT AND SHUTDOWN
        void Halt()
        {
            for(;;)
                asm("hlt");
        }
    }
}
