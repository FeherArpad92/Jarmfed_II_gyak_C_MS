#include "can.h"

#include <avr/interrupt.h>
#include <avr/io.h>
#include <util/atomic.h>

#define RX_PAGE 0x00u
#define TX_PAGE 0x20u

static volatile can_rx_frame_t rx_frame;
static volatile bool rx_ready;

static void can_write_id(uint32_t id, bool extended)
{
    /* Align the ID with the tag registers. The RTR and reserved bits are zero. */
    uint32_t tag = id << (extended ? 3u : 21u);
    CANIDT1 = (uint8_t)(tag >> 24);
    CANIDT2 = (uint8_t)(tag >> 16);
    CANIDT3 = (uint8_t)(tag >> 8);
    CANIDT4 = (uint8_t)tag;
}

static void can_arm_rx(void)
{
    CANPAGE = RX_PAGE;
    CANSTMOB = 0;
    can_write_id(CAN_RX_ID, false);
    CANIDM1 = 0xFF;
    CANIDM2 = 0xE0;
    CANIDM3 = 0;
    CANIDM4 = _BV(RTRMSK) | _BV(IDEMSK);
    CANCDMOB = _BV(CONMOB1) | CAN_RX_EXPECTED_DLC;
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

    rx_ready = false;
    can_arm_rx();

    CANIE1 = 0;
    CANIE2 = _BV(IEMOB0);
    CANGIE = _BV(ENIT) | _BV(ENRX);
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

    uint8_t saved_page = CANPAGE;
    CANPAGE = TX_PAGE;
    CANSTMOB = 0;
    can_write_id(id, extended);
    for (uint8_t i = 0; i < length; ++i) {
        CANMSG = data[i];
    }
    CANCDMOB = _BV(CONMOB0) | (extended ? _BV(IDE) : 0u) | length;
    CANPAGE = saved_page;
    return true;
}

ISR(CANIT_vect)
{
    uint8_t saved_page = CANPAGE;
    CANPAGE = RX_PAGE;
    const uint8_t status = CANSTMOB;

    if (status & _BV(RXOK)) {
        const uint8_t dlc = CANCDMOB & 0x0Fu;
        const uint8_t length = dlc > 8u ? 8u : dlc;
        for (uint8_t i = 0; i < length; ++i) {
            rx_frame.data[i] = CANMSG;
        }
        rx_frame.length = length;
        rx_frame.length_warning = (status & _BV(DLCW)) != 0;
        rx_ready = true;
        can_arm_rx();
    }

    CANPAGE = saved_page;
}

bool can_take_rx(can_rx_frame_t *frame)
{
    bool ready = false;
    ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
        if (rx_ready) {
            *frame = rx_frame;
            rx_ready = false;
            ready = true;
        }
    }
    return ready;
}
