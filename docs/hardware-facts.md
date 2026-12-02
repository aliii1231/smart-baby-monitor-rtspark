Schematic-confirmed; user confirms silkscreen revision HW V1.1 (matching schematic HW1.1) and physical presence of the onboard microphone, LED matrix, LCD, and Wi-Fi module. Wi-Fi module model remains unconfirmed.

# RT-Spark (Spark-1) Hardware Facts

Source: `SCH_Spark-1_V1_0.pdf` (KiCad, **HW1.1**, dated 2023-06-10). Keep that PDF in `docs/`.

**Status legend:** `OK` = read clearly from the schematic and consistent with STM32F407 alternate-function tables.
`OK (schematic)` = mapping read clearly from the HW1.1 schematic; not yet confirmed on the physical board.
`VERIFY` = unresolved detail; confirm before writing a driver.
**Always check the silkscreen of the physical board for its revision.**

## 1. MCU and clocks
- STM32F407ZGT6 (LQFP144), 1 MB flash, 192 KB RAM (128 KB SRAM + 64 KB CCM, CCM is not DMA-accessible).
- HSE 8 MHz crystal (X2), LSE 32.768 kHz crystal (X1). Target SYSCLK 168 MHz.
- CR1220 coin-cell holder on VBAT, so the RTC can keep time when USB power is removed.
- Power: USB-C (ST-Link port) 5 V, then 3V3 regulators. All I/O is 3.3 V.

## 2. Debug and serial
| Function | Pin | Status |
|---|---|---|
| ST-Link V2.1 (onboard STM32F103CB, USB-C CN9) | SWD: PA13 (SWDIO), PA14 (SWCLK), NRST | OK |
| Virtual COM port (serial log) | USART1: PA9 = TX, PA10 = RX | OK |

**Warning:** PA15, PB3, PB4 are used by I2S3 (see section 5). Use **SWD only**. JTAG and SWO trace are not available.

## 3. I2C buses
| Bus | Pins | Pull-ups | Devices |
|---|---|---|---|
| Hardware I2C2 | SDA = PF0, SCL = PF1 (AF4) | 5.1k to 3V3 (R1, R2) | AP3216C @ 0x1E, ICM-20608-G @ 0x68, ES8388 codec @ 0x10 |
| Software (bit-banged) I2C | SCL = PE0, SDA = PE1 (OK (schematic)) | 5.1k to 3V3 (R6, R7) | **AHT21** @ 0x38 |

## 4. Onboard sensors (note the differences from the assignment text)
| Part | Notes |
|---|---|
| **AHT21** (not AHT10) | Temp/humidity at 0x38 on the software I2C bus. Similar protocol to AHT10 but check the AHT21 datasheet for init and status bits. |
| AP3216C | ALS + proximity + IR at 0x1E, interrupt pin = APS_INT (PG13, OK (schematic)). |
| ICM-20608-G | 6-axis at 0x68 (AD0 grounded), CS tied to 3V3 so I2C mode. Interrupt = ICM_INT (PG12, OK (schematic)). |

## 5. Microphone (important)
The schematic shows an **onboard electret microphone** (M1, B4012AP422-003) wired to an **ES8388 audio codec** (U11). Mic present (physically confirmed); codec init and I2S3ext capture not yet tested.
- Mic goes to ES8388 LINPUT1/RINPUT1 (MIC_P / MIC_N, biased with 2k resistors).
- Codec control: I2C2 @ 0x10 (CSB tied to GND). Register init is required before any audio flows.
- Codec audio: I2S3 (full duplex using I2S3ext):

| Signal | Pin | Status |
|---|---|---|
| MCLK | PC7 | OK |
| BCLK (SCK) | PB3 | OK |
| LRC (WS) | PA15 | OK |
| DACDAT (SD, MCU to codec) | PB5 | OK |
| ADCDAT (ext_SD, codec to MCU, **the mic data**) | PB4 | OK |

- Recording requires the **I2S3ext** receive path (HAL: I2S + `HAL_I2SEx_TransmitReceive_DMA`, or equivalent configuration). MCLK must be 256 x Fs.
- 3.5 mm output jack CN3 is also on the codec (not needed).

## 6. Wi-Fi: assumed RW007 over SPI (not SDIO or a UART AT module)
| Signal | Pin | Status |
|---|---|---|
| SPI2_SCK | PB13 | OK |
| SPI2_MISO | PC2 | OK |
| SPI2_MOSI | PC3 | OK |
| RW007 CS (SPI2_CS1) | PF10 | OK (schematic) |
| WIFI_INT (INT/BUSY) | PG11 | OK (schematic) |
| WIFI_RST | PG15 | OK (schematic) |

- The Wi-Fi module is physically present; assumed RW007 per schematic; to be confirmed by the Wi-Fi proof of concept. The visible label codes are not a confirmed model number.
- The RW007 shares SPI2 with the W25Q128 flash (flash CS0 = PB12). **Use one mutex for the SPI2 bus.**
- RW007 uses a vendor SPI transport protocol and expects a host TCP/IP stack (lwIP). The RT-Thread `rw007` driver may be read as a reference only, with attribution, and must be ported to HAL + FreeRTOS. Confirm the firmware version on the module and what transport it speaks.

## 7. Storage
| Resource | Pins | Status |
|---|---|---|
| W25Q128 SPI flash (16 MB) | SPI2 bus, CS0 = PB12 | OK (schematic) |
| microSD, SDIO 4-bit | D0 = PC8, D1 = PC9, D2 = PC10, D3 = PC11, CLK = PC12, CMD = PD2, card-detect = PF3 | OK (schematic) |

Good candidates for retaining events during Wi-Fi outages.

## 8. LCD
- Physical LCD presence confirmed by user.
- 1.3" 240x240 **ST7789V3**, 8-bit 8080 parallel interface through **FSMC**.
- Chip select = FSMC_NE3 (PG10), so base address 0x68000000.
- DC/RS = FSMC_A18 (PD13). With an 8-bit bus, command at 0x68000000 and data at 0x68040000 (computed, verify with display test).
- NOE = PD4, NWE = PD5.
- Data D0..D7 = PD14, PD15, PD0, PD1, PE7, PE8, PE9, PE10.
- Backlight: GPIO PF9 (OK (schematic)) through an NPN transistor (active high). LCD_RST = PD3 and LCD_TE = PD6 (OK (schematic)).

## 9. User I/O
| Function | Pin | Notes | Status |
|---|---|---|---|
| Button UP | PC5 | switch to GND, enable internal pull-up, active low | OK |
| Button DOWN | PC1 | same | OK |
| Button LEFT | PC0 | same | OK |
| Button RIGHT | PC4 | same | OK |
| Reset button | NRST | hardware reset | OK |
| Buzzer | PB0 | NPN driver, active buzzer, drive high for on | OK |
| Status LED | PF12 = LED_R, PF11 = LED_B | Red + blue only, common-anode (tied to 3V3), **active low**. The schematic has no green LED signal. | OK (schematic) |
| LED matrix (19x SK6805, WS2812-style) | DATA = PA8, EN = PF2 (through 74LVC1G125) | optional status display; physical presence confirmed by user | OK |
| IR TX / IR RX | PB1 / PF8 | not needed for this project | OK |

## 10. Present but unused (record in the component inventory table as "excluded, no project function")
CAN (TJA1042), RS485 (SP3485, USART6 PG9/PG14), USB OTG FS device port (PA11/PA12), PMOD connectors, Raspberry-style 40-pin header, serial-addressed LED connector, IR TX/RX.

## 11. Pin conflicts to remember
- PA15 / PB3 / PB4 are JTAG-alternate pins but are used for I2S3, so SWD only.
- SPI2 is shared by Wi-Fi and flash, so use a mutex.
- I2C2 is shared by two sensors and the codec control, so use a mutex.
- FSMC pins (PD0/1/4/5/13/14/15, PE7-10, PG10) are taken by the LCD.
- CCM RAM (64 KB) cannot be used for DMA buffers.
