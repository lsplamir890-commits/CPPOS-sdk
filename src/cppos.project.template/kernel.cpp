#include "inc/boot.hpp"
#include "inc/stdlib.hpp"

#include "inc/userland.hpp"
using namespace Hal;
namespace kernel
{
    int linecounter = 0;
    extern "C" void BeforeRun()
    {
        //You can initialize the VFS here:
        File::InitVFS("0:"); //IT MUST BE 0: OR IT WONT WORK
        //the storage drivers currently are: ACHI (SATA)
        std::cout("CPPOS sdk booted succesfully (RING 0)\r\n");
        
    }
    extern "C" void Run()
    {
        linecounter++;
        std::cout(Directory::GetCurrentDirectory()); // this doesnt print anything if there isnt any drives connected
        std::cout("> ");
        
        string input = std::readline();
        if(std::is_null_or_empty(input))
            return;
        else if (std::strcmp(input, "run") == 0)
        {
            const char* filename = std::get_arg(input);
            if(filename)
            {
                char* file = File::Read(filename);
                UserSpace::ExecuteElf(file, sizeof(file));
            }
            else
            {
                std::cout("Usage is run <elf program name>");
            }
        }
        else if(std::strcmp(input, "dir") == 0)
        {
            std::cout("Folders:\r\n");
            std::cout(Directory::GetAllDirectories());
            std::cout("Files:\r\n");
            std::cout(File::GetAllFiles());

        }
        else if(std::strcmp(input, "cd") == 0)
        {
            const char* foldername = std::get_arg(input);
            if(foldername)
            {
                Directory::SetDirectory(foldername);
            }
            else
            {
                std::cout("Usage is cd <Directory>");
            }
        }
        else if(std::strcmp(input, "mkfl") == 0)
        {
            const char* foldername = std::get_arg(input);
            if(foldername)
            {
                Directory::MakeDirectory(foldername);
            }
            else
            {
                std::cout("Usage is mkfl <Directory>");
            }
        }
        else if(std::strcmp(input, "rmfl") == 0)
        {
            const char* foldername = std::get_arg(input);
            if(foldername)
            {
                Directory::Delete(foldername);
            }
            else
            {
                std::cout("Usage is rmfl <Directory>");
            }
        }
        else if(std::strcmp(input, "type") == 0)
        {
            const char* filename = std::get_arg(input);
            if(filename)
            {
                std::cout(File::Read(filename));

            }
            else
            {
                std::cout("Usage is type <File>");
            }
        }
        else if(std::strcmp(input, "help") == 0)
        {
            string help[] = 
            {
                "   help - displays this text   info    - shows information\r\n",
                "   cls  - Clears the screen    quit    - shutdowns the kernel\r\n",
                "   exep - divides 10/0         reboot  - reboots the kernel\r\n",
                "   run  - Runs an elf program  dir     - Shows all files and dir's\r\n",
                "   mkfl - Makes an directory   rmfl    - Removes a folder\r\n",
                "   type - file to console      cd      - Changes to a directory\r\n"
            };
            std::cout("Avaible commands:\r\n");
            for(string cmd : help)
            {
                std::cout(cmd);
            }
        }
        else if(std::strcmp(input, "reboot") == 0)
        {
            Power::Reboot();
        }
        else if(std::strcmp(input, "exep") == 0)
        {
            int num1 = 0;
            int num2 = 10;
            std::cout(num2 / num1);
        }
        else if(std::strcmp(input, "info") == 0)
        {

            std::cout("This kernel was made in cppos sdk version ");
            std::cout(std::version);
            std::cout("!\r\n");
        }
        else if(std::strcmp(input, "cls") == 0)
        {
            std::cls();
        }
        else if(std::strcmp(input, "quit") == 0)
        {
            std::cls();
            std::cout("quitting...");
            Power::Shutdown();
        }
        else
        {
            std::cout("Unknown command\r\n");
        }
    }
}
