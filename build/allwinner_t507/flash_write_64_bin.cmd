REM Utility files can be downloaded from https://sourceforge.net/projects/dfu-util/files/latest/download
@echo Press any key for write APPLICATION section of FLASH
@pause
dfu-util-static --device 0xFFFF: --alt 0 --dfuse-address 0x30040000 --download "tc1_awt507_64_app.alw32"
@pause

