@echo off
set projname=%cd%
set zig=%1
cd ..
cd obj
for %%f in (..\*.cpp) do %zig% c++ -std=c++26 -Wno-c23-extensions -target x86_64-freestanding-none -ffreestanding -fno-exceptions -fno-rtti -mno-red-zone -mcmodel=kernel -fno-sanitize=undefined -I../inc -c "%%f"
for %%f in (..\inc\*.cpp) do %zig% c++ -std=c++26 -Wno-c23-extensions -target x86_64-freestanding-none -ffreestanding -fno-exceptions -fno-rtti -mno-red-zone -fno-sanitize=undefined -I../inc -c "%%f"
for %%f in (..\inc\*.c) do %zig% cc  -Wno-c23-extensions -target x86_64-freestanding-none -ffreestanding -mno-red-zone -fno-sanitize=undefined -I../inc -c "%%f"
for %%f in (..\inc\flanterm_backends\*.c) do %zig% cc -Wno-c23-extensions -target x86_64-freestanding-none -ffreestanding -mno-red-zone -fno-sanitize=undefined -I../inc -c "%%f"
cd ..
setlocal enabledelayedexpansion
for %%f in (obj\*.o) do set "OBJS=!OBJS! "%%f""
%zig% ld.lld -m elf_x86_64 -nostdlib -static -z max-page-size=0x1000 -T inc/link.ld !OBJS! -o bin/cppos/kernel.elf
cd bin/cppos
del isoroot\boot\kernel.elf
copy kernel.elf isoroot\boot\kernel.elf > nul
del isoroot\boot\limine\limine.conf > nul
cd ../..
copy bootloader\limine.conf bin\cppos\isoroot\boot\limine\limine.conf > nul