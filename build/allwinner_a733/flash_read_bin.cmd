REM Utility files can be downloaded from https://sourceforge.net/projects/dfu-util/files/latest/download
del tc1_awt507_app_old.alw32
dfu-util-static --device 0xFFFF: --alt 0 --dfuse-address 0x30100000 --upload "tc1_awa733_64_app_old.alw32"
@pause


