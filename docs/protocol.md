# Protocol

The capsule sends two messages over its USB serial port, without being asked. It does not listen to anything yet.

| Message | Id | Size | When |
|---|---|---|---|
| INCREMENT | 10h | 44 bytes | 400 a second, while the sensor works |
| STATUS | 01h | 56 bytes | once a second, and before anything else when the port is opened |

Each message is the payload of a frame of [pl-link](../external/pl-link/docs/format.md), which is 9 bytes larger. The
frame has the id, a number that counts up, which shows frames that were lost on the way, and a CRC-32.

Numbers are little-endian, with no gaps between them. Times are in ns since the start of the chip. Axes are those of the
sensor (DS13510, figure 5).

## INCREMENT

How far the sensor turned and how hard it was pushed in one interval.

| Byte | Type | | Unit | Example |
|---|---|---|---|---|
| 0 | u64 | end: when the last sample of the interval was taken | ns | 734,117,591,000 |
| 8 | u32 | duration | ns | 2,500,000 |
| 12 | u32 | clipped: axes that reached the end of their range at any time in the interval. Bits 0 to 2 gyroscope x, y, z, bits 3 to 5 accelerometer x, y, z | | 0Ah |
| 16 | 3 × f32 | angle: the turn, as a rotation vector x, y, z | rad | 0.001, -0.002, 0.003 |
| 28 | 3 × f32 | velocity: the integral of the specific force x, y, z, in the axes at the start of the interval. At rest it is gravity, 0.0245 m/s upwards | m/s | 0.01, -0.02, 0.0245 |
| 40 | f32 | temperature of the sensor | °C | 24.25 |

An increment starts at its end minus its duration. If that is exactly the end of the one before, nothing is missing
between them, and both can be joined without loss: the turns as rotations, and the second velocity after it was turned
by the first angle. If it is not, STATUS tells why.

## STATUS

What the capsule is and how it is doing. The counts begin at 0 with the start of the chip.

| Byte | Type | | Normal | Example |
|---|---|---|---|---|
| 0 | u64 | time of this report, ns | | 735,000,000,000 |
| 8 | u32 | build: the first 8 digits of the firmware's commit, or 0 if a file was changed after it | | 264d1e69 |
| 12 | u8 | version of the messages, now 1 | | 1 |
| 13 | u8 | why the chip has started: 1 power, 2 button, 3 watchdog, 4 fault of the program, 5 software, which only a debug probe does | 1 | 3 |
| 14 | u16 | samples per second | 3200 | 3200 |
| 16 | u16 | samples per increment | 8 | 8 |
| 18 | u16 | range of the gyroscope, °/s | 1000 | 1000 |
| 20 | u16 | range of the accelerometer, g | 8 | 8 |
| 22 | u16 | most words that waited in the queue of the sensor since the last report. It holds 256 | 16 | 38 |
| 24 | u32 | bursts of 8 samples that were read | +400 a second | 292,117 |
| 28 | u32 | overflows: the queue was full, because the program was busy for more than 40 ms | 0 | 2 |
| 32 | u32 | failures of a transfer from the sensor | 0 | 3 |
| 36 | u32 | refused bursts, whose contents made no sense | 0 | 4 |
| 40 | u32 | wrong settings: the sensor had lost some | 0 | 5 |
| 44 | u32 | out of step: samples were missing, or did not come at their times | 0 | 6 |
| 48 | u32 | starts of the sensor | 1 | 21 |
| 52 | u32 | not sent: frames that the PC did not take. The capsule holds them for 3 s | grows only while the port is closed | 70,000 |

Each of the five causes from byte 28 to 47 ends in the same way: the sensor is started again, and increments are missing
for as long as the fault lasted and 0.27 s more. The same happens when the sensor says nothing for 100 ms. That has no
count of its own, but shows in the starts of the sensor.

These faults were caused on the bench on 24 December 2026, with a debug probe or a changed program:

| Fault | Counted as | Missing |
|---|---|---|
| the program stands still for 30 ms | nothing. 180 of the 256 words waited | nothing |
| for 45, 60, 100 and 200 ms | overflow, or out of step | 0.32, 0.33, 0.37 and 0.47 s |
| for 500 ms | the chip starts again, for reason 3 | until the port is opened again |
| the sensor gets another range, or its gyroscope is switched off | wrong settings | 0.28 s |
| its queue is switched off | out of step, or only a start | 0.37 to 0.42 s |
| a transfer stops half-way | refused | 0.28 s |
| the SPI has no clock | only a start | 0.37 s |
| the beat stops | out of step | 0.27 s |
| the select wire is loose for 0.3 s, for 1 s | out of step or wrong settings, and a start every 35 ms | 0.60 s, 1.26 s |
| the PC takes nothing for 2.5 s, for 5 s | nothing, not sent | nothing, 1.69 s |
| the program reads where no memory is, or finds itself wrong | the chip starts again, for reason 4 | until the port is opened again |
| it hangs | the chip starts again, for reason 3 | until the port is opened again |

## Rate

An increment tells the whole turn and push of its interval, however long that is, because the chip adds up all samples.
It does not tell the way in between. This is how far the place and the turn are off in between, if rate and force are
taken as constant, in 99.9 % of the intervals. It was measured on a capsule that a robot arm moved with up to 10 °/s and
5 m/s², by joining its increments:

| Increments per second | Place | Turn |
|---|---|---|
| 200 | 13 µm | 0.004° |
| 100 | 53 µm | 0.006° |
| 50 | 134 µm | 0.011° |

There are 400 a second, because increments can be joined later but not divided, and because the arm also vibrated at 123
to 135 Hz, which 200 a second cannot show. They need 2 % of what the USB can carry. The number of samples in an
increment must divide the 128 samples between two edges of the beat, and must be a multiple of 4, up to which the sensor
counts. Each increment has one reading of the sensor, since a reading disturbs the gyroscope
([hardware.md](hardware.md)).

## Changes

Every change of a message raises the version. A reader knows one version. It takes a message only if it has exactly its
size, and no increments after a STATUS of another version. The ids from 80h on are kept for messages to the capsule.

## Examples

The payloads for the values in the tables. The tests read them from here.

```
INCREMENT = d877d1ecaa000000a02526000a0000006f12833a6f1203bba69b443b0ad7233c0ad7a3bc39b4c83c0000c241
STATUS = 00f66921ab000000691e4d260103800c0800e803080026001575040002000000030000000400000005000000060000001500000070110100
```
