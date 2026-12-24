#include "stdlib.hpp"
#include "boot.hpp"
#include "idt.hpp"
#include "userland.hpp"
extern "C" void kmain() {
    std::init();
    std::cout("Cppos sdk ");
    std::cout(std::version);
    std::cout(" booted successfully.\r\n[ HAL ] Initializing\r\n");
    idt::init();
    //std::cout("Prepared cppos successfully\r\n");
    UserSpace::BasicUserlandStubTest();    
    std::cout("[ OK ] Calling kernel::BeforeRun()\r\n");
    kernel::BeforeRun();
    while(true)
        kernel::Run();
}

