/**
 * @file  usb.c
 * @brief See usb.h. ST's library with callbacks of its own.
 *
 * Everything here belongs to the interrupt of the USB. The main loop masks it to do its part. This also
 * keeps a rule of the chip: nothing else may touch the registers of the USB while a packet is written
 * to it (ES0287 2.12.1).
 */
#include "usb.h"

#include "main.h"
#include "pl_ringbuf.h"
#include "usbd_cdc.h"
#include "usbd_core.h"
#include "usbd_desc.h"

typedef enum {
    CLOSED,
    OPENED, /* and usb_opened() has not told it yet */
    OPEN,
} state_t;

static USBD_HandleTypeDef device;
static pl_ringbuf_t       queue;
static state_t            state;

static void enter(state_t next)
{
    static uint8_t storage[65536]; /* 21 kB come in a second */

    pl_ringbuf_init(&queue, storage, sizeof storage);
    state = next;
}

/* Gives the PC the next packet, unless it still has to take the one before. */
static void send_packet(void)
{
    static uint8_t                packet[CDC_DATA_FS_MAX_PACKET_SIZE];
    const USBD_CDC_HandleTypeDef *cdc = device.pClassData;

    if (cdc == NULL || cdc->TxState != 0u) {
        return;
    }
    const size_t size = pl_ringbuf_read(&queue, packet, sizeof packet);
    if (size != 0u) {
        (void)USBD_CDC_SetTxBuffer(&device, packet, size);
        (void)USBD_CDC_TransmitPacket(&device);
    }
}

/* The PC has chosen the configuration of the device. */
static int8_t on_configured(void)
{
    static uint8_t received[CDC_DATA_FS_MAX_PACKET_SIZE];

    return (int8_t)USBD_CDC_SetRxBuffer(&device, received);
}

/* The bus was reset, or the cable was pulled. */
static int8_t on_disconnected(void)
{
    enter(CLOSED);
    return USBD_OK;
}

static int8_t on_request(uint8_t request, uint8_t *data, uint16_t size)
{
    (void)size;
    if (request == CDC_SET_CONTROL_LINE_STATE) {
        const USBD_SetupReqTypedef *setup = (const void *)data;
        const bool                  dtr = (setup->wValue & 1u) != 0u;

        enter(dtr ? OPENED : CLOSED);
    }
    return USBD_OK;
}

static int8_t on_received(uint8_t *data, uint32_t *size)
{
    (void)data;
    (void)size;
    return (int8_t)USBD_CDC_ReceivePacket(&device);
}

static int8_t on_sent(uint8_t *data, uint32_t *size, uint8_t endpoint)
{
    (void)data;
    (void)size;
    (void)endpoint;
    send_packet();
    return USBD_OK;
}

/* ST describes the port as a modem for AT commands, and programs that look for modems would open it and
 * write to it. This is the same description with the protocol "none" (USB CDC 1.1, tables 17 and 21). */
static uint8_t *description(uint16_t *size)
{
    enum { INTERFACE = 9, PROTOCOL = INTERFACE + 7 }; /* behind the 9 bytes of the configuration */
    uint8_t *bytes = USBD_CDC.GetFSConfigDescriptor(size);

    bytes[PROTOCOL] = 0u;
    return bytes;
}

void usb_start(void)
{
    static USBD_ClassTypeDef   port;
    static USBD_CDC_ItfTypeDef callbacks = {
        .Init = on_configured,
        .DeInit = on_disconnected,
        .Control = on_request,
        .Receive = on_received,
        .TransmitCplt = on_sent,
    };

    port = USBD_CDC;
    port.GetFSConfigDescriptor = description;

    enter(CLOSED);
    (void)USBD_Init(&device, &FS_Desc, DEVICE_FS);
    (void)USBD_RegisterClass(&device, &port);
    (void)USBD_CDC_RegisterInterface(&device, &callbacks);
    (void)USBD_Start(&device);
}

bool usb_opened(void)
{
    HAL_NVIC_DisableIRQ(OTG_FS_IRQn);
    const bool opened = state == OPENED;
    if (opened) {
        state = OPEN;
    }
    HAL_NVIC_EnableIRQ(OTG_FS_IRQn);
    return opened;
}

bool usb_write(const uint8_t *data, size_t size)
{
    HAL_NVIC_DisableIRQ(OTG_FS_IRQn);
    const bool taken = state == OPEN && pl_ringbuf_write_all(&queue, data, size);
    send_packet();
    HAL_NVIC_EnableIRQ(OTG_FS_IRQn);
    return taken;
}
