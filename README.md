# CPPOS SDK
Cosmos but for C++. Cppos sdk is an powerfull tool that can help you make an os so
easily like cosmos you only have to type 3 commands!
<img width="1546" height="937" alt="image" src="https://github.com/user-attachments/assets/0ef76d07-7e1b-4557-8292-52a8dfc3b543" />

It can even run in libernt!
# Version And Highlights
Userkit 20261224 1.0.40
It added:
- Userland
- Elf loading
- Better innosetup
- Nested elf loading
- Extended Canvas colouring
# Requirements to run the userkit
You only need:
- QEMU x86_x64 Because it doesnt bundle it in.

# How to build
To build the .NET 10 cli you have to do this (Only windows support yet Would be nice if someone added for linux):
- Make an directory to store all the files
- dotnet publish -c Release -r win-x64 --self-contained true -p:PublishAot=false -p:PublishSingleFile=true
- Make cppos.zig and another cppos.zig inside cppos.zig to unexctract zig into cppos.zig
- Paste the rest of the files with the .exe file
- You have cppos sdk!

# What does cppos sdk bundle?
- Zig
- Zig's clang
- Zig's ld.lld
- Xorriso


# Drivers included:
- PS/2 Mouse
- PS/2 Keyboard
- Double buffered Display in the canvas subsystem
- Userland
- 13 syscall's
- ACHI
- FAT12 to FAT32





Please contribute!
