# PD board voltage display firmware (ATtiny1616, U2)

Shows the negotiated output voltage (VDC at J2) on the three 7-segment displays.

| VDC | Display |
| --- | --- |
| below 10 V | `X.XX` (e.g. `5.00`) |
| 10 V and above | `XX.X` (e.g. `20.0`); switches back below 9.90 V (hysteresis, no flicker) |
| above ~27.4 V (ADC full scale) | `OL` |
| power-up | `8.8.8.` lamp test for 0.5 s |

## Hardware mapping (from the PD schematic)

| Function | MCU pin | Through |
| --- | --- | --- |
| Segments A–G (active low) | PA1–PA7 | R16–R22, 330 Ω |
| Decimal point (active low) | PB5 | R23, 330 Ω |
| Digit left / middle / right (active low) | PC0 / PC1 / PC2 | R25/R27/R29 → Q3/Q4/Q5 BSS84 → U3/U4/U5 anodes |
| VDC sense | PB1 (AIN10) | R14 47 k / R15 4.7 k (÷11), C14 100 nF |
| UPDI | PA0 | J3 pin 2 |
| Unused (pulled up) | PB0, PB2, PB3, PB4, PC3 | |

## Operation

- **Clock:** 20 MHz internal oscillator ÷ 4 = 5 MHz, well inside the ATtiny1616's 10 MHz limit at 3.3 V.
- **Display:** TCA0 overflow interrupt at 1.5 kHz. Each digit is lit 1/3 of the time and refreshed at 500 Hz. All digits are switched off before the segments change, so there's no ghosting.
- **Measurement:** ADC0 with the 2.5 V internal reference. Each reading is a hardware sum of 64 conversions, taken every 50 ms and smoothed with an 8-reading moving average (0.4 s). The display updates 4 times per second. Resolution at VDC is about 27 mV per ADC count before averaging.
- **Watchdog:** about 1 s. The CPU idles in sleep between interrupts.

## Build

```powershell
.\build.ps1
```

This builds `build\pd_display.hex` with the Arduino AVR toolchain (`avr-gcc 7.3.0`, which includes ATtiny1616 support), using `-Wall -Wextra -Werror`. Current size: 1468 bytes flash, 6 bytes RAM.

## Flash (UPDI on J3)

J3 pinout: **1 = +3V3, 2 = UPDI, 3 = GND**.

Use any SerialUPDI adapter: a USB-serial adapter with a 4.7 kΩ resistor from TX to UPDI and RX tied to UPDI. Also any UPDI programmer supported by `pymcuprog` or `avrdude`.

Either power the board from USB-C, or supply 3.3 V on J3 pin 1. Do not supply 5 V on J3 pin 1: it is the 3.3 V rail shared with the PD controller and the buck output.

```powershell
pip install pymcuprog
pymcuprog write -t uart -u COM5 -d attiny1616 -f build\pd_display.hex --erase --verify
```

The code assumes the factory oscillator fuse (OSCCFG FREQSEL = 20 MHz, value 0x02). If a part was previously set to 16 MHz, restore it:

```powershell
pymcuprog write -t uart -u COM5 -d attiny1616 -m fuses -o 2 -l 0x02
```

## Calibration (optional)

The divider ratio is exactly 1/11 in nominal values. The remaining error comes from resistor tolerance (1 %) and the internal 2.5 V reference (a few percent worst case). To trim it:

1. Apply a known voltage, e.g. a 20.00 V PD contract measured with a good meter at J2.
2. Read the display, e.g. `19.6`.
3. Compute `gain = 10000 × true / displayed`, e.g. 10000 × 20.00 / 19.6 = 10204 = 0x27DC.
4. Write it little-endian to EEPROM address 0:

```powershell
pymcuprog write -t uart -u COM5 -d attiny1616 -m eeprom -o 0 -l 0xDC 0x27
```

Accepted range: 9000–11000 (±10 %). Anything else, including erased EEPROM (0xFFFF), means a gain of 1.0000. A full chip erase also clears EEPROM unless the EESAVE fuse is set, so re-write the calibration after `--erase`, or set EESAVE.
