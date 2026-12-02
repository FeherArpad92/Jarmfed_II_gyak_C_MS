#ifndef CAN_H_
#define CAN_H_

#include <inttypes.h>

#define TRUE 1
#define FALSE 0

/* 8 MHz clkIO, 500 kbit/s. MOb0 receive interrupt is enabled. */
void can_init(void);
void CAN_ReceiveEnableMob(uint8_t page, uint32_t id, uint8_t extended, uint8_t dlc);
void CAN_SendMob(uint8_t page, uint32_t id, uint8_t extended, uint8_t dlc, uint8_t *data);

#endif
