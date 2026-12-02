#ifndef CAN_H
#define CAN_H

#include <stdbool.h>
#include <stdint.h>

#define CAN_RX_ID 0x011u
#define CAN_RX_EXPECTED_DLC 5u

typedef struct {
    uint8_t length;
    uint8_t data[8];
    bool length_warning;
} can_rx_frame_t;

/* 8 MHz clkIO, 500 kbit/s. Call before sei(). */
void can_init(void);

/* Queue a data frame. Returns false if parameters are invalid or TX is unavailable. */
bool can_try_send(uint32_t id, bool extended, const uint8_t *data, uint8_t length);

/* Copy the latest unread standard data frame with ID CAN_RX_ID. */
bool can_take_rx(can_rx_frame_t *frame);

#endif
