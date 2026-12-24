/**
 * @file  clock.c
 * @brief See clock.h.
 */
#include "clock.h"

#include "lsm6dsv16x.h"
#include "tim.h"

#include <assert.h>
#include <stdatomic.h>
#include <stdbool.h>

/* One period of the timer is one of the beat. */
enum { PERIOD_US = 1000 * LSM_REFERENCE_MS, NS_PER_US = 1000 };

/* Periods that have ended. Written in the interrupt of TIM2 only, read everywhere. */
static _Atomic uint32_t periods;

void clock_start(void)
{
    assert(htim2.Init.Period == PERIOD_US - 1u);

    __HAL_DBGMCU_FREEZE_TIM2(); /* the time stands still while a debugger stops the processor */
    clock_stop_beat();
    (void)HAL_TIM_PWM_Start(&htim2, TIM_CHANNEL_1); /* A15 is an output from now on */
    (void)HAL_TIM_Base_Start_IT(&htim2);
}

/* In the interrupt of TIM2. */
void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *timer)
{
    (void)timer;
    ++periods;
}

/* From here on the output changes only when the count passes the middle or begins again (RM0383 13.4.7,
 * note on OC1M). So the first edge is one of the beat, no matter when this is called. */
void clock_start_beat(void)
{
    MODIFY_REG(TIM2->CCMR1, TIM_CCMR1_OC1M, TIM_OCMODE_PWM1);
}

void clock_stop_beat(void)
{
    MODIFY_REG(TIM2->CCMR1, TIM_CCMR1_OC1M, TIM_OCMODE_FORCED_INACTIVE);
}

uint64_t clock_now_ns(void)
{
    uint32_t ended, count;
    bool     another;

    do {
        ended = periods;
        count = TIM2->CNT;
        another = (TIM2->SR & TIM_SR_UIF) != 0u;
    } while (ended != periods);

    /* The end of a period is seen here before its interrupt was: in the cycles until that begins, or
     * where it can not begin. The count is from after this end if it is small, and from just before
     * it otherwise. */
    if (another && count < PERIOD_US / 2u) {
        ++ended;
    }
    return ((uint64_t)ended * PERIOD_US + count) * NS_PER_US;
}
