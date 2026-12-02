#include "can.h"

#include <avr/io.h>

void can_init(void)
{
    CANGCON = (1 << SWRES);
    CANBT1 = 0x02;  /* 500 kbit/s at 8 MHz, datasheet Table 19-2. */
    CANBT2 = 0x04;
    CANBT3 = 0x13;

    for (uint8_t page = 0; page < 15u; ++page) {
        CANPAGE = page << 4;
        CANCDMOB = 0;
        CANSTMOB = 0;
    }

    CANPAGE = 0;
    CANIE1 = 0;
    CANIE2 = (1 << IEMOB0);
    CANGIE = (1 << ENIT) | (1 << ENRX);
    CANGCON = (1 << ENASTB);
}

void CAN_ReceiveEnableMob(uint8_t page, uint32_t id, uint8_t extended, uint8_t dlc)
{
    if (page >= 15u || extended > 1u || dlc > 8u ||
        id > (extended ? 0x1FFFFFFFUL : 0x7FFUL)) {
        return;
    }

    const uint8_t saved_page = CANPAGE;
    CANPAGE = page << 4;
    CANCDMOB = 0;
    CANSTMOB = 0;

    /* Compare all ID bits, plus the frame format and RTR bit. */
    CANIDM1 = 0xFF;
    CANIDM2 = extended ? 0xFF : 0xE0;
    CANIDM3 = extended ? 0xFF : 0x00;
    CANIDM4 = (extended ? 0xF8u : 0u) | (1 << RTRMSK) | (1 << IDEMSK);

    if (extended) {
        CANIDT4 = (uint8_t)(id << 3);
        CANIDT3 = (uint8_t)(id >> 5);
        CANIDT2 = (uint8_t)(id >> 13);
        CANIDT1 = (uint8_t)(id >> 21);
    } else {
        CANIDT4 = 0;
        CANIDT3 = 0;
        CANIDT2 = (uint8_t)(id << 5);
        CANIDT1 = (uint8_t)(id >> 3);
    }

    CANCDMOB = (1 << CONMOB1) | (extended << IDE) | dlc;
    CANPAGE = saved_page;
}

void CAN_SendMob(uint8_t page, uint32_t id, uint8_t extended, uint8_t dlc, uint8_t *data)
{
    if (page >= 15u || extended > 1u || dlc > 8u ||
        id > (extended ? 0x1FFFFFFFUL : 0x7FFUL) || (dlc != 0u && !data)) {
        return;
    }

    const uint8_t enabled = page < 8u ? CANEN2 : CANEN1;
    if (!(CANGSTA & (1 << ENFG)) || (enabled & (1 << (page & 7u)))) {
        return;
    }

    const uint8_t saved_page = CANPAGE;
    CANPAGE = page << 4;
    CANSTMOB = 0;

    if (extended) {
        CANIDT4 = (uint8_t)(id << 3);
        CANIDT3 = (uint8_t)(id >> 5);
        CANIDT2 = (uint8_t)(id >> 13);
        CANIDT1 = (uint8_t)(id >> 21);
    } else {
        CANIDT4 = 0;
        CANIDT3 = 0;
        CANIDT2 = (uint8_t)(id << 5);
        CANIDT1 = (uint8_t)(id >> 3);
    }

    for (uint8_t i = 0; i < dlc; ++i) {
        CANMSG = data[i];
    }

    /* Arm transmission with IDE and DLC in the same write. */
    CANCDMOB = (1 << CONMOB0) | (extended << IDE) | dlc;
    CANPAGE = saved_page;
}
