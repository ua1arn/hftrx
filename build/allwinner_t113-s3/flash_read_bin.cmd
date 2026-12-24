REM Utility files can be downloaded from https://sourceforge.net/projects/dfu-util/files/latest/download
del tc1_t113s3_app_old.alw32
dfu-util-static --device 0xFFFF: --alt 0 --dfuse-address 0x30040000 --upload "tc1_t113s3_app_old.alw32"
@pause


