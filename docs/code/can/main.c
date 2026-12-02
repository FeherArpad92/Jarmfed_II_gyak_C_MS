#include <avr/interrupt.h>
#include <avr/io.h>
#include <stdio.h>
#include <util/atomic.h>

#include "can.h"
#include "lcd.h"

#define ADC_TX_ID 0x7FFu
#define LCD_COLUMNS 16u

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

static void lcd_show_adc(uint16_t sample)
{
    char line[LCD_COLUMNS + 1u];
    snprintf(line, sizeof line, "ADC: %4u       ", (unsigned)sample);
    lcd_set_cursor_position(0);
    lcd_write_string(line);
}

int main(void)
{
    lcd_init();
    lcd_show_adc(0);
    can_init();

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

    for (;;) {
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
        const uint8_t data[] = {(uint8_t)sample, (uint8_t)(sample >> 8)};
        can_try_send(ADC_TX_ID, false, data, sizeof data);
        lcd_show_adc(sample);
    }
}
