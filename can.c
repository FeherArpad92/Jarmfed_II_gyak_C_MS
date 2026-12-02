#include "can.h"

#include <avr/io.h>
#include <stdbool.h>

static bool can_valid_frame(uint8_t page, uint32_t id, uint8_t extended, uint8_t dlc)
{
    const uint32_t max_id = extended ? 0x1FFFFFFFUL : 0x7FFUL;
    return page < 15u && id <= max_id && dlc <= 8u;
}

static void can_write_id(uint32_t id, uint8_t extended)
{
    /* Align the ID with the tag registers. The RTR and reserved bits are zero. */
    const uint32_t tag = id << (extended ? 3u : 21u);
    CANIDT1 = (uint8_t)(tag >> 24);
    CANIDT2 = (uint8_t)(tag >> 16);
    CANIDT3 = (uint8_t)(tag >> 8);
    CANIDT4 = (uint8_t)tag;
}

void can_init(void)
{
    CANGCON = _BV(SWRES);
    CANBT1 = 0x02;
    CANBT2 = 0x04;
    CANBT3 = 0x13;

    for (uint8_t mob = 0; mob < 15u; ++mob) {
        CANPAGE = mob << 4;
        CANCDMOB = 0;
        CANSTMOB = 0;
    }

    CANPAGE = 0;
    CANIE1 = 0;
    CANIE2 = _BV(IEMOB0);
    CANGIE = _BV(ENIT) | _BV(ENRX);
    CANGCON = _BV(ENASTB);
}

void CAN_ReceiveEnableMob(uint8_t page, uint32_t id, uint8_t extended, uint8_t dlc)
{
    if (!can_valid_frame(page, id, extended, dlc)) {
        return;
    }

    const uint8_t saved_page = CANPAGE;
    CANPAGE = page << 4;
    CANCDMOB = 0;
    CANSTMOB = 0;
    can_write_id(id, extended);
    CANIDM1 = 0xFF;
    CANIDM2 = extended ? 0xFF : 0xE0;
    CANIDM3 = extended ? 0xFF : 0x00;
    CANIDM4 = (extended ? 0xF8u : 0u) | _BV(RTRMSK) | _BV(IDEMSK);
    CANCDMOB = _BV(CONMOB1) | (extended ? _BV(IDE) : 0u) | dlc;
    CANPAGE = saved_page;
}

void CAN_SendMob(uint8_t page, uint32_t id, uint8_t extended, uint8_t dlc, uint8_t *data)
{
    if (!can_valid_frame(page, id, extended, dlc) || (dlc != 0u && !data)) {
        return;
    }

    const uint8_t enabled = page < 8u ? CANEN2 : CANEN1;
    if (!(CANGSTA & _BV(ENFG)) || (enabled & _BV(page & 7u))) {
        return;
    }

    const uint8_t saved_page = CANPAGE;
    CANPAGE = page << 4;
    CANSTMOB = 0;
    can_write_id(id, extended);
    for (uint8_t i = 0; i < dlc; ++i) {
        CANMSG = data[i];
    }
    CANCDMOB = _BV(CONMOB0) | (extended ? _BV(IDE) : 0u) | dlc;
    CANPAGE = saved_page;
}
