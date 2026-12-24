REM Utility files can be downloaded from https://sourceforge.net/projects/dfu-util/files/latest/download
@echo Press any key for write BOOTLOADER section of FLASH
@pause
dfu-util-static --device 0xFFFF: --alt 1 --dfuse-address 0x30000000 --download "bootsector0.bin"
dfu-util-static --device 0xFFFF: --alt 1 --dfuse-address 0x30020000 --download "bootsector0.bin"
dfu-util-static --device 0xFFFF: --alt 0 --dfuse-address 0x30100000 --download "bootsector0.bin"
@pause

