
#include "inc/stdlib.hpp"
namespace kernel
{
    int currline = 0;
    extern "C" void BeforeRun()
    {
        //you could also init the Virtual file system doing:
        //File::InitVfs("0:"); - It automaticly creates an partition if there isnt any
        //Storage drivers currently supported:
        //ACHI SATA        
        
        KernelConsole::SetForegroundColor(ConsoleColor::Yellow);
        std::cout("\r\nCppos booted succesfully!\r\n");
        KernelConsole::SetForegroundColor(ConsoleColor::White);
    }



    extern "C" void Run()
    {
        currline++;
        KernelConsole::SetBackgroundColor(ConsoleColor::Blue);
        std::cout(Directory::GetCurrentDirectory()); //This doesnt print anything if the VFS isnt initialized
        std::cout("> ");
        
        KernelConsole::SetBackgroundColor(ConsoleColor::Black);
        string input = std::readline();
        if (input[0] == '\0')
        {
            return;
        }
        

        else if(std::strcmp(input, "help") == 0)
        {
            std::cout("Available commands:\r\n");
            std::cout("halt     - Halts the host\r\n");
            std::cout("about     -  Shows information\r\n");
            std::cout("clear     - Clears the main display\r\n");
            std::cout("nocurs     - Disables the cursor\r\n");
            std::cout("curs     - Enables the main cursor\r\n");
        }
        else if (std::strcmp(input, "halt") == 0)
        {
            Hal::Power::Halt();
        }
        else if(std::strcmp(input,"nocurs") == 0)
        {
        KernelConsole::DisableCursor();
        }
        else if(std::strcmp(input,"curs") == 0)
        {
            KernelConsole::EnableCursor();
        }
        else if (std::strcmp(input, "about") == 0)
        {
            std::cout("This os was made using Cppos sdk\r\n  | Version of Cppos is ");
            std::cout(std::version);
            std::cout("\r\n");
        }
        else if (std::strcmp(input, "clear") == 0)
        {
            std::cls();
        }
        else
        {
            KernelConsole::SetForegroundColor(ConsoleColor::Red);
            std::cout("Unknown command given to shell input '");
            std::cout(input);
            std::cout("' At line: ");
            std::cout(currline);
            std::cout("\r\n");
            KernelConsole::SetForegroundColor(ConsoleColor::White);
        }
    }
}
