/**
 * @file  fault.c
 * @brief See fault.h.
 */
#include "fault.h"

#include "led.h"
#include "main.h"

#define PL_LOG_MODULE "fault"
#include "pl_log.h"

#include <assert.h>

/* A fault, as fault.h describes it. It lies in the backup registers of the RTC, which a restart does not
 * clear (RM0383 17.6.20). */
typedef struct {
    uint32_t mark; /* MARK, if there is one */
    uint32_t pc;
    uint32_t lr;
    uint32_t cfsr;
    uint32_t bfar;
} record_t;

#define MARK   0xFA017EDu
#define RECORD ((volatile record_t *)&RTC->BKP0R)

static _Noreturn void fail(record_t record)
{
    __disable_irq();
    *RECORD = record;
    led_set(true);
    for (;;) {
        /* until the watchdog bites */
    }
}

/* assert() of newlib ends here. */
void __assert_func(const char *file, int line, const char *function, const char *expression)
{
    (void)file;
    (void)line;
    (void)function;
    (void)expression;
    fail((record_t){.mark = MARK, .pc = (uint32_t)__builtin_return_address(0)});
}

/* All faults of the processor end here, since the handlers of the single kinds are not enabled. It has
 * put r0 to r3, r12, lr, pc and xpsr on the stack (PM0214 2.3.7). */
void                        HardFault_Handler(void);
__attribute__((naked)) void HardFault_Handler(void)
{
    __asm volatile("mrs r0, msp\n"
                   "b   processor_fault\n");
}

static __attribute__((used)) void processor_fault(const uint32_t *stacked)
{
    fail((record_t){
        .mark = MARK, .pc = stacked[6], .lr = stacked[5], .cfsr = SCB->CFSR, .bfar = SCB->BFAR});
}

/* Lets the program use the backup registers (RM0383 5.1.2). They need the clock of the RTC, which is the
 * one of the watchdog here, since that always runs. */
static void open_backup(void)
{
    HAL_PWR_EnableBkUpAccess();
    (void)PWR->CR; /* it takes a moment (ES0287 2.2.9) */
    __HAL_RCC_RTC_CONFIG(RCC_RTCCLKSOURCE_LSI);
    __HAL_RCC_RTC_ENABLE();
}

start_reason_t fault_start_reason(void)
{
    const uint32_t flags = RCC->CSR;

    __HAL_RCC_CLEAR_RESET_FLAGS();
    SCB->CCR |= SCB_CCR_DIV_0_TRP_Msk; /* a division by 0 is a fault, too */

    open_backup();
    if ((flags & RCC_CSR_BORRSTF) != 0u) { /* also after a short drop of the supply */
        /* Anything can be in the registers then (ES0287 2.2.12). */
        __HAL_RCC_BACKUPRESET_FORCE();
        __HAL_RCC_BACKUPRESET_RELEASE();
        open_backup();
        return START_POWER;
    }

    const record_t record = *RECORD;
    if (record.mark == MARK) {
        RECORD->mark = 0u;
        PL_LOG_ERROR(
            "the program has failed at 0x%08lx, called from 0x%08lx, CFSR 0x%08lx, BFAR 0x%08lx",
            record.pc, record.lr, record.cfsr, record.bfar);
        return START_FAULT;
    }
    if ((flags & RCC_CSR_IWDGRSTF) != 0u) {
        return START_WATCHDOG;
    }
    if ((flags & RCC_CSR_SFTRSTF) != 0u) {
        return START_SOFTWARE;
    }
    return START_BUTTON;
}
