#include <avr/interrupt.h>
#include <avr/io.h>
#include <stdbool.h>
#include <stdio.h>
#include <util/atomic.h>

#include "can.h"
#include "lcd.h"

#define CAN_TX_MOB 2u
#define CAN_RX_MOB 0u
#define ADC_TX_ID 0x7FFu
#define CAN_RX_ID 0x011u
#define CAN_RX_EXPECTED_DLC 8u
#define LCD_COLUMNS 16u
#define BYTES_PER_VIEW 4u

typedef struct {
    uint8_t length;
    uint8_t data[8];
    bool length_warning;
} can_rx_frame_t;

static volatile can_rx_frame_t rx_frame;
static volatile bool rx_ready;
static volatile bool task_100ms;
static volatile uint16_t adc_sample;

ISR(TIMER0_COMP_vect)
{
    static uint8_t ticks;
    if (++ticks == 10u) {
        ticks = 0;
        task_100ms = true;
    }
}

ISR(ADC_vect)
{
    adc_sample = ADC;
}

ISR(CANIT_vect)
{
    const uint8_t saved_page = CANPAGE;
    CANPAGE = CAN_RX_MOB << 4;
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
        CAN_ReceiveEnableMob(CAN_RX_MOB, CAN_RX_ID, FALSE, CAN_RX_EXPECTED_DLC);
    }

    CANPAGE = saved_page;
}

static bool can_take_rx(can_rx_frame_t *frame)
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

static void lcd_show_first_row(const char *text)
{
    lcd_set_cursor_position(0);
    for (uint8_t col = 0; col < LCD_COLUMNS; ++col) {
        lcd_write_char(*text ? *text++ : ' ');
    }
}

static void lcd_show_summary(uint16_t sample, const can_rx_frame_t *frame)
{
    char line[LCD_COLUMNS + 1u];
    if (frame) {
        snprintf(line, sizeof line, "A%4u RX%03X/%u%c",
                 (unsigned)sample, CAN_RX_ID, (unsigned)frame->length,
                 frame->length_warning ? '!' : ' ');
    } else {
        snprintf(line, sizeof line, "ADC: %4u", (unsigned)sample);
    }
    lcd_show_first_row(line);
}

static void lcd_show_bytes(const can_rx_frame_t *frame, uint8_t offset)
{
    char line[LCD_COLUMNS + 1u];
    const char hex[] = "0123456789ABCDEF";
    uint8_t pos = 0;
    line[pos++] = 'R';
    line[pos++] = 'X';
    line[pos++] = '0' + offset;
    for (uint8_t i = 0; i < BYTES_PER_VIEW && offset + i < frame->length; ++i) {
        const uint8_t byte = frame->data[offset + i];
        line[pos++] = ' ';
        line[pos++] = hex[byte >> 4];
        line[pos++] = hex[byte & 0x0Fu];
    }
    line[pos] = '\0';
    lcd_show_first_row(line);
}

int main(void)
{
    lcd_init();
    lcd_show_summary(0, NULL);
    can_init();
    CAN_ReceiveEnableMob(CAN_RX_MOB, CAN_RX_ID, FALSE, CAN_RX_EXPECTED_DLC);

    /* PF0/ADC0, external AREF, ADC clock 8 MHz / 128. */
    DDRF &= ~_BV(DDF0);
    PORTF &= ~_BV(PF0);
    ADMUX = 0;
    ADCSRA = _BV(ADEN) | _BV(ADIE) | _BV(ADPS2) | _BV(ADPS1) | _BV(ADPS0);
    ADCSRA |= _BV(ADSC);

    /* Timer0 CTC: 78 counts at 8 MHz / 1024, about 10 ms per tick. */
    OCR0A = 77;
    TCCR0A = _BV(WGM01) | _BV(CS02) | _BV(CS00);
    TIMSK0 = _BV(OCIE0A);
    sei();

    can_rx_frame_t latest_frame = {0};
    can_rx_frame_t shown_frame = {0};
    bool has_frame = false;
    uint8_t display_ticks = 0;
    uint8_t view = 0;

    for (;;) {
        if (can_take_rx(&latest_frame)) {
            has_frame = true;
        }

        bool run_task;
        uint16_t sample;
        ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
            run_task = task_100ms;
            task_100ms = false;
            sample = adc_sample;
        }
        if (!run_task) {
            continue;
        }

        ADCSRA |= _BV(ADSC);
        uint8_t data[] = {(uint8_t)sample, (uint8_t)(sample >> 8)};
        CAN_SendMob(CAN_TX_MOB, ADC_TX_ID, FALSE, sizeof data, data);

        if (++display_ticks < 10u) {
            continue;
        }
        display_ticks = 0;

        if (view == 0u) {
            /* Keep one frame for the whole display cycle. */
            shown_frame = latest_frame;
            lcd_show_summary(sample, has_frame ? &shown_frame : NULL);
            view = shown_frame.length > 0u ? 1u : 0u;
        } else {
            const uint8_t offset = (view - 1u) * BYTES_PER_VIEW;
            lcd_show_bytes(&shown_frame, offset);
            view = shown_frame.length > offset + BYTES_PER_VIEW ? 2u : 0u;
        }
    }
}
