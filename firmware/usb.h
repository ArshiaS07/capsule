/**
 * @file  usb.h
 * @brief The USB serial port, from the capsule to the PC. What the PC sends is thrown away.
 *
 * The data waits in a queue until the PC takes it. The queue holds 3 s of it, because a PC that is
 * short of memory pauses: for 0.9 s, seen once. The port knows that a program has opened it by the
 * line DTR, which Linux raises then. A program that is killed can leave DTR up, so a port that looks
 * open may be read by nobody.
 *
 * All functions are for the main loop.
 */
#ifndef USB_H
#define USB_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/** @brief Starts the port. From now on the PC sees it. */
void usb_start(void);

/**
 * @brief True once after a program has opened the port. The queue is empty then, so what is written
 *        next is the first that this program gets.
 */
bool usb_opened(void);

/** @brief Sends all of the data or nothing: false if the port is closed or the queue is too full. */
bool usb_write(const uint8_t *data, size_t size);

#endif /* USB_H */
