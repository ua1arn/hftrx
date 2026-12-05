
REM @echo off

for %%f in (*.ttf) do (
    ..\..\..\tools\bin2c "%%f"
)
