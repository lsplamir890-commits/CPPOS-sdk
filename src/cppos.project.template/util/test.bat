@echo off
cd ..
set "currpath=%~1"
if not exist "bin\cppos\firmware.fd" (
    copy "%currpath%\cppos.testing\firm" "bin\cppos\firmware.fd" > nul
)

    
qemu-system-x86_64 -drive if=pflash,format=raw,readonly=on,file=bin\cppos\firmware.fd -drive format=raw,file=fat:rw:bin\cppos\isoroot -m 512M