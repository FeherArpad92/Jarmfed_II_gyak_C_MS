#ifndef CAN_H
#define CAN_H

#include <stdbool.h>
#include <stdint.h>

/* 8 MHz clkIO, 500 kbit/s. */
void can_init(void);

/* Queue a data frame. Returns false if parameters are invalid or TX is unavailable. */
bool can_try_send(uint32_t id, bool extended, const uint8_t *data, uint8_t length);

#endif
