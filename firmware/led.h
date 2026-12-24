/**
 * @file  led.h
 * @brief The blue LED of the board.
 */
#ifndef LED_H
#define LED_H

#include "main.h"

#include <stdbool.h>

/* It lies between the supply and the pin, so it lights when the pin is low. */
static inline void led_set(bool on)
{
    HAL_GPIO_WritePin(LED_GPIO_Port, LED_Pin, on ? GPIO_PIN_RESET : GPIO_PIN_SET);
}

#endif /* LED_H */
