@echo off
cd ..
set "currpath=%~1"
if not exist "bin\cppos\firmware.fd" (
    copy "%currpath%\cppos.testing\firm" "bin\cppos\firmware.fd" > nul
)

if not exist "util\disk.img" (
    qemu-img create -f qcow2 util\disk.img 1G
)    
qemu-system-x86_64 -device qemu-xhci,id=xhci -device usb-kbd,bus=xhci.0 -device usb-mouse,bus=xhci.0 -drive if=pflash,format=raw,readonly=on,file=bin\cppos\firmware.fd -drive format=raw,file=fat:rw:bin\cppos\isoroot -drive id=disk,file=util\disk.img,format=raw,if=none -device ahci,id=ahci -device ide-hd,drive=disk,bus=ahci.0 -m 512M