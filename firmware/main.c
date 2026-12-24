/**
 * @file  main.c
 * @brief Set-up of the chip, and the main loop.
 */
#include "main.h"

#include "build_id.h"
#include "clock.h"
#include "dma.h"
#include "fault.h"
#include "gpio.h"
#include "iwdg.h"
#include "led.h"
#include "message.h"
#include "sensor.h"
#include "tim.h"
#include "usb.h"

#define PL_LOG_MODULE "main"
#include "pl_link.h"
#include "pl_log.h"
#include "pl_rtt.h"

#include <stdbool.h>

/* Generated beside Error_Handler(), but not declared in a header. */
void SystemClock_Config(void);

#define STATUS_PERIOD_NS 1000000000u /* docs/protocol.md */

static start_reason_t    start_reason;
static pl_link_encoder_t encoder;
static uint32_t          not_sent; /* frames that the port has refused */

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

static void send(uint8_t id, const uint8_t *payload, size_t size)
{
    uint8_t frame[PL_LINK_FRAME_SIZE(MESSAGE_STATUS_BYTES)]; /* the larger one of the messages */
    const size_t frame_size = pl_link_encode(&encoder, frame, sizeof frame, id, payload, size);

    if (!usb_write(frame, frame_size)) {
        ++not_sent;
    }
}

static void send_increment(const increment_t *increment)
{
    uint8_t payload[MESSAGE_INCREMENT_BYTES];

    message_put_increment(payload, increment);
    send(MESSAGE_INCREMENT, payload, sizeof payload);
}

static void send_status(uint64_t now_ns)
{
    const status_t status = {
        .time_ns = now_ns,
        .build = BUILD_ID,
        .start_reason = start_reason,
        .counts = sensor_take_counts(),
        .sensor_starts = sensor_starts(),
        .not_sent = not_sent,
    };
    uint8_t payload[MESSAGE_STATUS_BYTES];

    message_put_status(payload, &status);
    send(MESSAGE_STATUS, payload, sizeof payload);
}

/* What the LED says is in README.md. */
static void show_state(uint32_t last_increment_ms, bool started_again)
{
    const uint32_t now_ms = HAL_GetTick();

    if (now_ms - last_increment_ms > 500u) {
        led_set(now_ms % 200u < 100u);
    } else {
        led_set(now_ms % 1000u < (started_again ? 500u : 50u));
    }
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
    start_reason = fault_start_reason();
    PL_LOG_INFO("start reason %d, build %08lx", start_reason, (unsigned long)BUILD_ID);

    pl_link_encoder_init(&encoder);
    usb_start();
}

int main(void)
{
    uint64_t next_status_ns = 0u;
    uint32_t last_increment_ms = 0u;
    uint32_t starts = 1u; /* of the sensor, when the port was opened. The first one is normal */

    set_up();
    for (;;) {
        HAL_IWDG_Refresh(&hiwdg);

        const uint64_t now_ns = clock_now_ns();
        const bool     opened = usb_opened();

        if (opened) {
            /* An empty frame. It ends the one that the PC may have begun to receive before. */
            (void)usb_write(&(const uint8_t){0}, 1);
            starts = sensor_starts();
        }
        if (opened || now_ns >= next_status_ns) {
            send_status(now_ns);
            next_status_ns = now_ns + STATUS_PERIOD_NS;
        }

        increment_t increment;
        while (sensor_next(&increment)) {
            send_increment(&increment);
            last_increment_ms = HAL_GetTick();
        }

        show_state(last_increment_ms, sensor_starts() != starts);
        __WFI();
    }
}
