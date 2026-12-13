#pragma once
#include "limine.h"
#include "ff.h"
#include "flanterm.h"
#include "flanterm_backends/fb.h"
struct string {
    char data[512];
    
    operator const char*() const { return data; }
    char operator[](int i) const { return data[i]; }
    string& operator=(const char* s) {
        int i = 0;
        while (s[i] != '\0' && i < 63) { 
            data[i] = s[i];              
            i++;
        }
        data[i] = '\0';
        return *this;
    }
    string() = default;
    string(const char* s) { *this = s; }



};
static const uint32_t console_rgb[8] = {
    0x00000000, // Black (0)
    0x00FF0000, // Red (1)
    0x0000FF00, // Green (2)
    0x00FFFF00, // Yellow (3)
    0x000000FF, // Blue (4)
    0x00FF00FF, // Magenta (5)
    0x0000FFFF, // Cyan (6)
    0x00FFFFFF  // White (7)
};


    enum ConsoleColor {
    Black = 0,
    Red = 1,
    Green = 2,
    Yellow = 3,
    Blue = 4,
    Magenta = 5,
    Cyan = 6,
    White = 7
};
namespace Canvas
{

    void Init();
    void DrawPixel(uint64_t x, uint64_t y, uint32_t color);
    void DrawRect(uint64_t x, uint64_t y, uint64_t width, uint64_t height, ConsoleColor color);
    void Clear(ConsoleColor color = ConsoleColor::Black);
    void Display();
}

enum class MouseState {
    None = 0,
    Left = 1,
    Right = 2,
    Middle = 4
};

namespace MouseManager {
    inline int X = 400;
    inline int Y = 300;
    inline int ScreenWidth = 1024;
    inline int ScreenHeight = 768;
    inline MouseState State = MouseState::None;

    inline bool IsLeftPressed()   { return ((int)State & (int)MouseState::Left) != 0; }
    inline bool IsRightPressed()  { return ((int)State & (int)MouseState::Right) != 0; }
    inline bool IsMiddlePressed() { return ((int)State & (int)MouseState::Middle) != 0; }
}

namespace File
{
    void InitVFS(string mntpath);
    char* GetAllFiles();
    char* Read(string path);
    FRESULT Write(string path, string data);
    FRESULT Append(string path, string data);
    FRESULT Rename(string oldPath, string newPath);
    FRESULT Delete(string path);
    FRESULT SetDrive(string drive);
}
namespace Directory
{
    string GetCurrentDirectory();
    char* GetAllDirectories();
    FRESULT SetDirectory(string path);
    FRESULT MakeDirectory(string name);
    FRESULT Delete(string name);
}
namespace std {
    inline const char* version = "1.0.38";
    
    void init();
   
    void cout(const char* text) ;
     void cout(int num) ;
    void cls() ;
    extern volatile char key_buf[64];
    extern volatile int  key_head, key_tail;

     char getchar();

     string readline();
    //int strcmp(const char* a, const char* b);
    int strcmp(const char* a, const char* b, int arg = 0 );
    string get_arg(const char* a, int arg = 1 );

}
namespace KernelConsole
{
    void Panic(const char* reason);
    void debugSh(const char* prompt);
    void EnableCursor();
    void DisableCursor();
     void SetForegroundColor(int color);
     void SetBackgroundColor(int color) ;
}
namespace Hal
{
    namespace Power
    {
        void Halt();
    }
}
