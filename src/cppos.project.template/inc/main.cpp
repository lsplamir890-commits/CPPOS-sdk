#include "stdlib.hpp"
#include "boot.hpp"
#include "idt.hpp"
#include "usb.hpp"
extern "C" void kmain() {
    std::init();
    std::cout("Cppos sdk ");
    std::cout(std::version);
    std::cout(" booted successfully.\r\n[ HAL ] Initializing\r\n");
    idt::init();
    //std::cout("Prepared cppos successfully\r\n");
    UserSpace::BasicUserlandStubTest();    
    std::cout("[ OK ] Calling kernel::BeforeRun()\r\n");
    usb_bridge::init();
    idt::usb_pump_hook = usb_bridge::pump;
    kernel::BeforeRun();
    while (true) {
        //usb_bridge::pump();
        kernel::Run();
    }


}

