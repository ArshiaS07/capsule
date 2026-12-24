/**
 * @file  fault.h
 * @brief Why the chip has started, and what happens when the program cannot go on.
 *
 * A failed assertion and a fault of the processor end the program. The place is kept over the restart,
 * the LED stays on, and the watchdog starts the chip again. The next start logs the place, and
 *
 *   arm-none-eabi-addr2line -pfe build/firmware/firmware/capsule.elf ADDRESS
 *
 * tells which line of the program it is. The log also has CFSR, which says what kind of fault it was
 * (PM0214 4.4.10) and is 0 for an assertion, and BFAR, the address that could not be reached. That one
 * counts only if bit 15 of CFSR is set.
 */
#ifndef FAULT_H
#define FAULT_H

#include "message.h"

/** @brief Tells why the chip has started, and logs the fault if it was one. To be called once: it
 *         clears what it reads. Faults are recorded from then on. */
start_reason_t fault_start_reason(void);

#endif /* FAULT_H */
