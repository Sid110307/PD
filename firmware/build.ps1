# Build the ATtiny1616 firmware to build\pd_display.hex.
# Uses the Arduino AVR toolchain (avr-gcc 7.3.0, includes ATtiny1616 support).
$ErrorActionPreference = 'Stop'
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$avr = Join-Path $env:LOCALAPPDATA 'Arduino15\packages\arduino\tools\avr-gcc\7.3.0-atmel3.6.1-arduino7\bin'
$out = Join-Path $here 'build'
$elf = Join-Path $env:TEMP 'pd_display.elf'
New-Item -ItemType Directory -Force -Path $out | Out-Null

$flags = @('-mmcu=attiny1616', '-DF_CPU=5000000UL', '-Os', '-std=gnu11', '-Wall', '-Wextra', '-Werror',
           '-ffunction-sections', '-fdata-sections', '-Wl,--gc-sections')
& "$avr\avr-gcc.exe" @flags -o $elf "$here\main.c" "$here\display_logic.c"
if ($LASTEXITCODE) { throw 'avr-gcc failed' }
& "$avr\avr-objcopy.exe" -O ihex -R .eeprom -R .fuse -R .lock -R .signature $elf "$out\pd_display.hex"
if ($LASTEXITCODE) { throw 'objcopy failed' }
& "$avr\avr-size.exe" $elf
Remove-Item $elf
Write-Host "Built $out\pd_display.hex"
