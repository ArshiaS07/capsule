# The table of capsule-decode

Text with commas, in SI units. The first line has the names of the columns, every other line is one increment:

```
sent [ns],received [ns],duration [ns],angle_x [rad],...,velocity_x [m/s],...,clipped,temperature [K]
151580665000,28897159930198,2500000,1.33626545e-05,...,-0.024530543,...,0,298.26
```

| Column | |
|---|---|
| `sent` | the end of the increment, by the clock of the capsule's chip, which begins at 0 when the chip starts |
| `received` | when it had arrived, by the steady clock of the PC. It has no fixed relation to the time of day |
| `duration` | `sent - duration` is the beginning of the increment |
| `angle_x` … `angle_z` | how far the sensor turned, as a rotation vector, along the sensor's own axes |
| `velocity_x` … `velocity_z` | the integral of the specific force, in the axes that the sensor had at the beginning |
| `clipped` | the axes that reached the end of their range: gyroscope x, y, z are 1, 2, 4, accelerometer x, y, z are 8, 16, 32, or their sum |
| `temperature` | of the sensor |

- An increment begins where the one before ended, to the nanosecond. If not, increments are missing in between.
- **On a clipped axis the sensor moved more than the number says.**
- The numbers are as the sensor gives them, without a calibration.
- A start of the chip ends the recording, because its USB port disappears. So `sent` only goes up.

## What is missing

A name and a value in each line go to the screen:

| | |
|---|---|
| `started` | when the recording began, by the clock of the PC |
| `rows` | increments in the table |
| `gaps`, `missing [s]` | how often increments are missing, and for how long together |
| `clipped` | rows with a clipped axis |
| `damaged frames`, `lost frames` | what the line has spoilt. A lost frame can also be a report |
| `gyroscope range [rad/s]`, `accelerometer range [m/s^2]` | as they were set |

`capsule-info` tells why something is missing.
