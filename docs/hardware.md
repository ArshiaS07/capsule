# Hardware

| Part | |
|---|---|
| Black Pill | WeAct STM32F411CEU6 board V2.0, with a crystal of 25 MHz |
| Sensor module | "IM-9XX" with an ST LSM6DSV16X, a gyroscope and an accelerometer. It makes its 3.3 V from 5 V itself |
| Debug probe | SEGGER J-Link, or another one for SWD. It puts the firmware on the chip and shows its log. The capsule works without it |

The documents that are cited here are listed in [vendor/README.md](vendor/README.md).

## Wiring

| Sensor module | Black Pill | |
|---|---|---|
| VIN | 5V | supply, which comes from the USB socket |
| GND | G | |
| CS | B12 | SPI2, chip select |
| SCL | B13 | SPI2, clock |
| SDO | B14 | SPI2, from the sensor |
| SDA | B15 | SPI2, to the sensor |
| INT | A1 | INT1: samples are waiting |
| FS | A15, best through 1 kΩ | INT2: the beat that the sensor follows |
| ACS, ADO, AC, AD | open | |

- The sensor holds INT2 low after a reset, until it is set up to listen there (DS13510 table 23). If the chip drives it
  high in this time, a resistor limits the current. The firmware starts the beat only when the sensor listens, and stops
  it before it resets the sensor, so without a resistor this can happen only if the sensor resets itself.
- AC and AD must not be connected to ground: the module has a place for resistors between them and the SPI lines
  (IM-9XX, R5 to R8).
- The schematic of the module shows an oscillator of 32.768 kHz, Y1, on the line of FS. It is not fitted, and must not
  be, since it would drive against A15.

| Probe, 20 pins | Black Pill |
|---|---|
| 1, VTref | 3.3V |
| 7, SWDIO | SWDIO, which is A13 |
| 9, SWCLK | SWCLK, which is A14 |
| 13, SWO | B3. Set up, but nothing uses it yet |
| 4, GND | GND |

The USB socket is the only supply. No other one may be connected to 5V at the same time, because this pin and the
socket are one line (Black Pill).

## Set-up of the chip

[`firmware/cubemx/capsule.ioc`](../firmware/cubemx/capsule.ioc) holds the set-up, and STM32CubeMX makes everything
else in that folder from it. Nothing there is changed by hand.

| | |
|---|---|
| Clocks | crystal of 25 MHz ÷ 25 × 192 = 192 MHz. Half of it for the processor, 96 MHz, and a quarter for USB, 48 MHz. The chip's limit of 100 MHz would need 200 or 400 MHz, from which USB cannot get its 48 |
| SPI2 | 6 MHz of 10 that the sensor permits (DS13510 table 7), mode 3, with the DMA1 streams 3 and 4 |
| TIM2 | counts microseconds. One period is 40 ms, half of it high, and goes out at A15 |
| Watchdog | 500 ms, if its oscillator has the 32 kHz that it should have. It can have 17 to 47 kHz (DS10314 table 40), so it is 340 to 940 ms |
| USB | full speed, a serial port. Linux shows it as `/dev/serial/by-id/usb-capsule_imu_…-if00`. Unlike ST's library it does not call itself a modem, so programs that look for modems leave it alone |
| LED | C13, lights when the pin is low |
| Button KEY | A0, low while it is pressed. Not used |
| Crystal of 32.768 kHz | its pins are set up, but it does not run: ES0287 2.2.10 |

Priorities of the interrupts, the most urgent first: TIM2 1, the sensor 2, USB 3, SysTick 15. The sensor's pin and its
two DMA streams have the same one, so that none of them interrupts another.

### Free for a radio

USART2 (A2, A3), or SPI1 (A5, A6, A7) with B0, B1 and B10 and the DMA2 streams 0 and 3. Avoid B2, which is BOOT1 with a
resistor to ground, and more than 3.3 V at B5 (ES0287 2.2.13).

## How the sensor behaves

The reading of the sensor rests on these answers, which its documents leave open. They were measured on 24 December 2026
with transfers at 6 MHz, the settings of the firmware and the beat of 25 Hz.

| | |
|---|---|
| Can the registers 06h to 21h be read in one transfer? | Yes. In 100 rounds the settings were the same as read one by one, with the sensor off and on. 58,872 such transfers in 5 s, between the bursts, changed none of them. 1Fh is not documented, and always read 30h |
| Is the mark of an overflow (FIFO_OVR_LATCHED) gone after the queue was emptied? | Yes, 200 times of 200, whether it had been read before or not. While the queue is full, every reading finds it set again |
| Which word comes first after the queue was emptied? | The one of the gyroscope, with the count 0, 3000 times of 3000 |
| And when the sensors are switched on? | If the queue is open already, a single one of the accelerometer, 123 times of 123, after 0.64 ms. The gyroscope begins one sample later. If the queue is opened 2 ms after the sensors, the one of the gyroscope, 640 times of 640, in every phase between two samples |
| Does it matter how the lines rest while nothing is sent? | With the module that was tested, yes. During a pause with SDA high the sensor can lose its settings. Most likely the ground of the chip has no contact inside the module, and its current leaves through the lines that are low. SDA keeps the level of the last bit, and that is low after a reading |
| Where do the samples lie in the beat? | INT1 rises 623 µs after an edge of the beat, and every 2500 µs from there. Five starts gave 621 to 625 µs |
| How even are they in between? | The sensor runs 0.05 % too fast by itself, and every edge puts it back by about 20 µs. So a sample can lie up to 23 µs off its place, and over a whole beat nothing adds up (`testdata/sensor-at-rest.txt`, 6 beats) |
| Does a reading disturb the gyroscope? | A little. The eight samples from one reading to the next go from -0.11 to +0.12 °/s around their mean, always in the same way. With one reading for every two increments, every second increment is higher, by 0.09, 0.07 and 0.17 °/s in x, y and z. With one reading for each, they differ by less than 0.005 °/s, and the disturbance is a part of the zero error |

## Errata of the chip

ES0287 lists what does not work as documented. What it means here:

| | | |
|---|---|---|
| 2.1.3 | The return from an interrupt can start the wrong one | the write buffer is off |
| 2.2.3 | With a debugger, the processor can go wrong when it wakes up | the clock of DMA1 is always on. This also lets the probe read the memory while the processor sleeps. Without it, it reads zeros and shows no log |
| 2.2.7 | A peripheral needs a moment after its clock was switched on | the HAL waits |
| 2.2.9 | The registers that survive a restart open late | one reading of PWR_CR in between |
| 2.2.10 | A change at C13, the LED, disturbs the crystal of 32.768 kHz | nothing uses this crystal |
| 2.2.12 | After a short loss of power these registers can hold anything | they are cleared after every loss of power |
| 2.12.1 | Data for USB is spoilt if other code uses the USB registers meanwhile | the main loop masks the interrupt of the USB while it sends |
