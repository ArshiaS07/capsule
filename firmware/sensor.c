/**
 * @file  sensor.c
 * @brief See sensor.h. The core decides, this does it: SPI2 with DMA, the pin INT1 and the beat.
 */
#include "sensor.h"

#include "clock.h"
#include "main.h"
#include "spi.h"

#define PL_LOG_MODULE "sensor"
#include "pl_log.h"

/* The longest blocking transfer takes 40 us. */
enum { TIMEOUT_MS = 2 };

/* A transfer goes both ways at once: an address and zeros to the sensor, a byte without meaning and the
 * registers from it. */
static const uint8_t READ_HEADER[1 + sizeof(lsm_header_t)] = {LSM_READ | LSM_HEADER};
static const uint8_t READ_BURST[1 + sizeof(lsm_burst_t)] = {LSM_READ | LSM_QUEUE};

static struct {
    uint8_t      none;
    lsm_header_t data;
} header;

static struct {
    uint8_t     none;
    lsm_burst_t data;
} bursts[ACQ_BUFFERS];

_Static_assert(sizeof header == sizeof READ_HEADER, "no gap");
_Static_assert(sizeof bursts[0] == sizeof READ_BURST, "no gap");

/* Belongs to the interrupts of the sensor: the one of its pin and those of the two DMA streams, which
 * have the same priority. The main loop keeps them out with lock() while it uses it. */
static acq_t acq;
static bool  header_runs; /* the transfer is one of the header, in these interrupts only */

/* Of the main loop only. */
static integrator_t integrator;
static uint32_t     starts;

static void chip_select(bool on)
{
    HAL_GPIO_WritePin(IMU_CS_GPIO_Port, IMU_CS_Pin, on ? GPIO_PIN_RESET : GPIO_PIN_SET);
}

/* ------------------------------------------------------------------------ in the interrupts */

/* After every event. */
static void go_on(void)
{
    const bool         ready = HAL_GPIO_ReadPin(IMU_INT_GPIO_Port, IMU_INT_Pin) == GPIO_PIN_SET;
    const acq_action_t action = acq_next(&acq, ready);

    if (action == ACQ_WAIT) {
        return;
    }
    header_runs = action == ACQ_READ_HEADER;
    chip_select(true);
    const HAL_StatusTypeDef begun =
        header_runs ? HAL_SPI_TransmitReceive_DMA(&hspi2, READ_HEADER, &header.none, sizeof header)
                    : HAL_SPI_TransmitReceive_DMA(&hspi2, READ_BURST, &bursts[acq.filling].none,
                                                  sizeof bursts[0]);
    if (begun != HAL_OK) {
        acq_stop(&acq, ACQ_FAILURE);
    }
}

void HAL_GPIO_EXTI_Callback(uint16_t pin)
{
    (void)pin; /* there is no other one */
    go_on();
}

void HAL_SPI_TxRxCpltCallback(SPI_HandleTypeDef *spi)
{
    const uint64_t now_ns = clock_now_ns();

    chip_select(false);

    /* The stream that sends ends first, but its interrupt can still be waiting, and HAL begins no
     * transfer before it has seen that end. */
    HAL_DMA_IRQHandler(spi->hdmatx);

    if (header_runs) {
        const lsm_status_t status = lsm_status(&header.data);
        acq_header_read(&acq, &status, now_ns);
    } else {
        acq_burst_read(&acq);
    }
    go_on();
}

void HAL_SPI_ErrorCallback(SPI_HandleTypeDef *spi)
{
    (void)spi;
    acq_stop(&acq, ACQ_FAILURE);
}

/* ------------------------------------------------------------------------- in the main loop */

/* Keeps out the interrupts of the sensor, and all that are less urgent. The clock goes on. */
static void lock(void)
{
    __set_BASEPRI(NVIC_GetPriority(EXTI1_IRQn) << (8u - __NVIC_PRIO_BITS));
}

static void unlock(void)
{
    __set_BASEPRI(0u);
}

/* Makes the interrupt of the pin look again, as if the pin had just risen. */
static void look_again(void)
{
    __HAL_GPIO_EXTI_GENERATE_SWIT(IMU_INT_Pin);
}

static void write_registers(const uint8_t *bytes, size_t size)
{
    chip_select(true);
    (void)HAL_SPI_Transmit(&hspi2, bytes, (uint16_t)size, TIMEOUT_MS);
    chip_select(false);
}

static bool read_header(void)
{
    chip_select(true);
    const HAL_StatusTypeDef read =
        HAL_SPI_TransmitReceive(&hspi2, READ_HEADER, &header.none, sizeof header, TIMEOUT_MS);
    chip_select(false);
    return read == HAL_OK;
}

/* For the log: the first register that is not as it was written. If the sensor does not answer at all,
 * they are all 00h or all FFh. */
static void tell_wrong_setting(void)
{
    for (unsigned i = 0; i < LSM_SETTINGS_COUNT; ++i) {
        const unsigned value = header.data.settings[i];
        if (value != LSM_SETTINGS[i]) {
            PL_LOG_ERROR("register %02xh is %02xh instead of %02xh", LSM_HEADER + i, value,
                         LSM_SETTINGS[i]);
            return;
        }
    }
}

/* Whatever has happened before: the bus and the sensor begin as after power-up. The reading is stopped,
 * so no interrupt uses the bus meanwhile. */
static void start(void)
{
    static bool told; /* a sensor that is not there would fill the log */

    ++starts;

    lock();
    chip_select(false);
    __HAL_RCC_SPI2_FORCE_RESET();
    __HAL_RCC_SPI2_RELEASE_RESET();
    __HAL_SPI_RESET_HANDLE_STATE(&hspi2);
    MX_SPI2_Init(); /* also stops the DMA */
    unlock();
    __HAL_SPI_ENABLE(&hspi2); /* so that the clock line is high before the sensor is selected */

    uint8_t settings[1 + LSM_SETTINGS_COUNT];
    lsm_prepare(settings);

    clock_stop_beat();
    write_registers(LSM_RESET, sizeof LSM_RESET);
    HAL_Delay(LSM_RESET_MS);
    write_registers(LSM_PINS, sizeof LSM_PINS);
    write_registers(settings, sizeof settings);
    clock_start_beat();
    write_registers(LSM_SWITCH_ON, sizeof LSM_SWITCH_ON);
    (void)read_header(); /* it ends with zeros, so the data line rests low (docs/hardware.md) */
    HAL_Delay(LSM_SWITCH_ON_MS);
    write_registers(LSM_OPEN_QUEUE, sizeof LSM_OPEN_QUEUE);

    if (!read_header() || !lsm_status(&header.data).settings_kept) {
        if (!told) {
            tell_wrong_setting();
        }
        told = true;
        return; /* and the next call of sensor_next() tries again */
    }
    told = false;
    PL_LOG_INFO("start %lu", (unsigned long)starts);
    lock();
    acq_start(&acq, clock_now_ns());
    unlock();
    look_again();
}

bool sensor_next(increment_t *out)
{
    lock();
    const bool              runs = acq_watch(&acq, clock_now_ns());
    const acq_full_t *const full = acq_full(&acq);
    unlock();

    if (!runs) {
        start();
        return false;
    }
    if (full == NULL) {
        return false;
    }

    lsm_samples_t       samples;
    integrator_result_t result = INTEGRATOR_SEARCHES;
    const bool          valid = lsm_samples(&bursts[full->buffer].data, &samples);
    if (valid) {
        result = integrator_add(&integrator, full, &samples, out);
    }

    lock();
    if (!valid) {
        acq_stop(&acq, ACQ_REFUSED);
    }
    if (result == INTEGRATOR_OUT_OF_STEP) {
        acq_stop(&acq, ACQ_OUT_OF_STEP);
    }
    acq_release(&acq, clock_now_ns());
    unlock();
    look_again();
    return result == INTEGRATOR_DONE;
}

acq_counts_t sensor_take_counts(void)
{
    lock();
    const acq_counts_t counts = acq_take_counts(&acq);
    unlock();
    return counts;
}

uint32_t sensor_starts(void)
{
    return starts;
}
