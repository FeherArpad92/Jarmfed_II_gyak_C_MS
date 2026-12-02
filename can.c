#include "can.h"

#include <avr/io.h>

#define TX_PAGE 0x20u

static void can_write_id(uint32_t id, bool extended)
{
    /* Align the ID with the tag registers. The RTR and reserved bits are zero. */
    uint32_t tag = id << (extended ? 3u : 21u);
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

    CANPAGE = TX_PAGE;
    CANIE1 = 0;
    CANIE2 = 0;
    CANGIE = 0;
    CANGCON = _BV(ENASTB);
}

bool can_try_send(uint32_t id, bool extended, const uint8_t *data, uint8_t length)
{
    const uint32_t max_id = extended ? 0x1FFFFFFFUL : 0x7FFUL;
    if (id > max_id || length > 8u || (length != 0u && !data)) {
        return false;
    }
    if (!(CANGSTA & _BV(ENFG)) || (CANEN2 & _BV(ENMOB2))) {
        return false;
    }

    CANPAGE = TX_PAGE;
    CANSTMOB = 0;
    can_write_id(id, extended);
    for (uint8_t i = 0; i < length; ++i) {
        CANMSG = data[i];
    }
    CANCDMOB = _BV(CONMOB0) | (extended ? _BV(IDE) : 0u) | length;
    return true;
}
