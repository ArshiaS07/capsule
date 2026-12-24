/**
 * @file  main.c
 * @brief Set-up of the chip, and the main loop.
 */
#include "main.h"

#include "clock.h"
#include "dma.h"
#include "fault.h"
#include "gpio.h"
#include "iwdg.h"
#include "led.h"
#include "tim.h"
#include "usb.h"

#define PL_LOG_MODULE "main"
#include "pl_log.h"
#include "pl_rtt.h"

#include <stdbool.h>

/* Generated beside Error_Handler(), but not declared in a header. */
void SystemClock_Config(void);

/* The flash of the LED that says that the main loop runs. */
enum { LED_PERIOD_MS = 1000, LED_ON_MS = 50 };

static bool log_output(void *ctx, const char *line, size_t len)
{
    (void)ctx;
    return pl_rtt_write_all(line, len);
}

static uint64_t log_time_us(void *ctx)
{
    (void)ctx;
    return clock_now_ns() / 1000u;
}

static void log_init(void)
{
    static uint8_t buffer[1024];

    pl_rtt_init(buffer, sizeof buffer);
    pl_log_init(&(pl_log_config_t){.output = log_output, .time_us = log_time_us});
}

static void set_up(void)
{
    /* No write buffer: with it, the return from an interrupt can start the wrong one (ES0287 2.1.3). */
    SCnSCB->ACTLR |= SCnSCB_ACTLR_DISDEFWBUF_Msk;
    HAL_Init();

    /* First of all, so that it also starts the chip again if the crystal does not start. A debugger that
     * stops the processor stops the watchdog, too. */
    __HAL_DBGMCU_FREEZE_IWDG();
    MX_IWDG_Init();

    SystemClock_Config();
    MX_TIM2_Init();
    clock_start();
    MX_GPIO_Init();

    /* The clock of the DMA controller also keeps the memory awake while the processor sleeps. Without
     * it the probe reads zeros there, and finds no log. */
    MX_DMA_Init();

    log_init();
    const start_reason_t reason = fault_start_reason();
    PL_LOG_INFO("start reason %d", reason);

    usb_start();
}

int main(void)
{
    set_up();
    for (;;) {
        HAL_IWDG_Refresh(&hiwdg);
        led_set(HAL_GetTick() % LED_PERIOD_MS < LED_ON_MS);
        __WFI();
    }
}
