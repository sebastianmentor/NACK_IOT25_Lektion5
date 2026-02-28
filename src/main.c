#include <avr/io.h>
#include <avr/interrupt.h>
#include "bitops.h"
#include "millis.h"
#include "adc.h"
#include "uart.h"

#define HEARTBEAT_MS 250
#define LED_HEARTBEAT PB5
#define LED_BUTTON PB4
#define LED_INTERRUPT PB0
#define LED_DIMMER PD6
#define BUTTON_LED PD2
#define BUTTON_INTERRUPT PD4

#define LED_RGB_RED PB1
#define LED_RGB_GREEN PB2
#define LED_RGB_BLUE PB3

#define ROTOR_CLK PD3
#define ROTOR_DT PD5
#define ROTOR_SW PD7

typedef enum 
{
    ROTOR_ST_OFF,
    ROTOR_ST_RED,
    ROTOR_ST_GREEN,
    ROTOR_ST_BLUE,
    ROTOR_ST_ALL
} ROTOR_STATE;

typedef enum 
{
    ROTATION_LEFT,
    ROTATION_RIGHT
} ROTOR_DIRECTION;


static volatile uint8_t  last_pd4_state = 1;    // för enkel flankdetektering (pull-up => 1 = ej tryckt)
static volatile uint16_t led8_pulse_ms = 0;     // hur länge PIN 8 ska vara tänd

static volatile uint8_t last_pd7_state = 1;
static volatile uint8_t rotor_enable = 1;

// #####################################
// --- Pin Change Interrupt för D4 (PD4 = PCINT20) ---
static void pcint_init_pd4(void)
{
    // Aktivera PCINT för port D-gruppen (PCIE2)
    PCICR |= (1 << PCIE2);

    // Aktivera mask för PCINT20 (PD4)
    PCMSK2 |= (1 << PCINT20);

    // Initiera last state från aktuell pin (pull-up => normalt 1)
    last_pd4_state = (PIND & (1 << BUTTON_INTERRUPT)) ? 1 : 0;
}

static void pcint_init_pd7(void)
{
    // Aktivera PCINT för port D-gruppen (PCIE2)
    PCICR |= (1 << PCIE2);

    // Aktivera mask för PCINT23 (PD7)
    PCMSK2 |= (1 << PCINT23);

    // Initiera last state från aktuell pin (pull-up => normalt 1)
    last_pd7_state = (PIND & (1 << ROTOR_SW)) ? 1 : 0;
}

ISR(PCINT2_vect)
{
    // Läs nuvarande nivå på PD4
    uint8_t now = PIND;

    // Vi vill trigga på "tryck" (fallande flank: 1 -> 0)
    if (last_pd4_state == 1 && ((now & (1 << BUTTON_INTERRUPT)) ? 1 : 0) == 0) 
    {
        // Starta en kort puls på D8, t.ex. 100 ms
        led8_pulse_ms = 100;
    }

    last_pd4_state = ((now & (1 << BUTTON_INTERRUPT)) ? 1 : 0);

    if (last_pd7_state == 1 && ((now & (1 << ROTOR_SW)) ? 1 : 0) == 0) 
    {
        rotor_enable = (rotor_enable ? 0: 1);
    }

    last_pd7_state = ((now & (1 << ROTOR_SW)) ? 1 : 0);
}

void pwm_init_pd6(void)
{
    // Fast PWM mode (WGM00=1, WGM01=1)
    TCCR0A |= (1 << WGM00) | (1 << WGM01);

    // Non-inverting mode på OC0A (PD6)
    TCCR0A |= (1 << COM0A1);

    // Prescaler = 64
    TCCR0B |= (1 << CS01) | (1 << CS00);

    // Start duty cycle (0%)
    OCR0A = 0;
}

// #####################################
// #####################################
void rotor_update(ROTOR_STATE rt_st)
{
    if (rotor_enable == 0)
    {
        return;
    }
    CLR_BIT(PORTB, LED_RGB_RED);
    CLR_BIT(PORTB, LED_RGB_GREEN);
    CLR_BIT(PORTB, LED_RGB_BLUE);

    switch (rt_st)
    {
    case ROTOR_ST_OFF:
        break;

    case ROTOR_ST_RED:
        SET_BIT(PORTB, LED_RGB_RED);
        break;

    case ROTOR_ST_GREEN:
        SET_BIT(PORTB, LED_RGB_GREEN);
        break;

    case ROTOR_ST_BLUE:
        SET_BIT(PORTB, LED_RGB_BLUE);
        break;

    case ROTOR_ST_ALL:
        SET_BIT(PORTB, LED_RGB_RED);
        SET_BIT(PORTB, LED_RGB_GREEN);
        SET_BIT(PORTB, LED_RGB_BLUE);
        break;
        
    default:
        break;
    }

}

ROTOR_STATE rotor_event(ROTOR_STATE rt_st, ROTOR_DIRECTION rt_dir)
{
    ROTOR_STATE new_rotor_state;

    switch (rt_st)
    {
    case ROTOR_ST_OFF:
        if(rt_dir == ROTATION_LEFT)
        {
            new_rotor_state = ROTOR_ST_ALL;
        }
        else
        {
            new_rotor_state = ROTOR_ST_RED;
        }
        break;

    case ROTOR_ST_RED:
        if(rt_dir == ROTATION_LEFT)
        {
            new_rotor_state = ROTOR_ST_OFF;
        }
        else
        {
            new_rotor_state = ROTOR_ST_GREEN;
        }
        break;

    case ROTOR_ST_GREEN:
        if(rt_dir == ROTATION_LEFT)
        {
            new_rotor_state = ROTOR_ST_RED;
        }
        else
        {
            new_rotor_state = ROTOR_ST_BLUE;
        }
        break;

    case ROTOR_ST_BLUE:
        if(rt_dir == ROTATION_LEFT)
        {
            new_rotor_state = ROTOR_ST_GREEN;
        }
        else
        {
            new_rotor_state = ROTOR_ST_ALL;
        }
        break;

    case ROTOR_ST_ALL:
        if(rt_dir == ROTATION_LEFT)
        {
            new_rotor_state = ROTOR_ST_BLUE;
        }
        else
        {
            new_rotor_state = ROTOR_ST_OFF;
        }
        break;

    default:
            new_rotor_state = rt_st;
        break;

    }
    rotor_update(new_rotor_state);
    return new_rotor_state;
}

// #####################################

int main(void) 
{

    // Pin 13 (PB5) Output
    SET_BIT(DDRB, LED_HEARTBEAT);
    SET_BIT(PORTB, LED_HEARTBEAT);

    // Pin 12 (PB4) Output
    SET_BIT(DDRB, LED_BUTTON);
    CLR_BIT(PORTB, LED_BUTTON);

    // Pin 9 (PB1) Output
    SET_BIT(DDRB, LED_RGB_RED);
    CLR_BIT(PORTB, LED_RGB_RED);

    // Pin 10 (PB2) Output
    SET_BIT(DDRB, LED_RGB_GREEN);
    CLR_BIT(PORTB, LED_RGB_GREEN);

    // Pin 11 (PB3) Output
    SET_BIT(DDRB, LED_RGB_BLUE);
    CLR_BIT(PORTB, LED_RGB_BLUE);

    // Pin 6 (PD6) Output
    SET_BIT(DDRD, LED_DIMMER);

    // Pin 8 (PB0) Output
    SET_BIT(DDRB, LED_INTERRUPT);
    CLR_BIT(PORTB, LED_INTERRUPT);

    // D2 (PD2) input + pull-up
    CLR_BIT(DDRD, BUTTON_INTERRUPT);
    SET_BIT(PORTD, BUTTON_INTERRUPT);

    // D4 (PD4) input + pull-up
    CLR_BIT(DDRD, BUTTON_LED);
    SET_BIT(PORTD, BUTTON_LED);

    // D7 (PD7) input + pull-up
    CLR_BIT(DDRD, ROTOR_SW);
    SET_BIT(PORTD, ROTOR_SW);

    // D5 (PD5) input
    CLR_BIT(DDRD, ROTOR_DT);

    // D3 (PD3) input
    CLR_BIT(DDRD, ROTOR_CLK);


    pcint_init_pd4();
    pcint_init_pd7();

    pwm_init_pd6();

    millis_init();
    sei();

    adc_init(1, 128);

    //millis
    millis_t start = millis_get();
    millis_t last_ms = start;

    //uart
    uart_init(9600);

    // Debounce
    millis_t debounce_time = 20;
    millis_t prev_debounce = 0;
    uint8_t prev_button_state = 0; // Knappen hög --> 5V
    uint8_t true_button_state = 1;

    //Rotor
    uint8_t last_rotor_clk_state = 1;
    ROTOR_STATE rotor_state = ROTOR_ST_OFF;

    while (1)
    {   
        millis_t now = millis_get();
        
        // Heartbeat
        if ((millis_t)(now - start) >= HEARTBEAT_MS) 
        {
            start = now;
            TOG_BIT(PORTB, LED_HEARTBEAT);
        }
            
        // Togglar lysdioden om knappen är intryckt
        uint8_t current_button_state = READ_BIT(PIND, BUTTON_LED);

        if(prev_button_state != current_button_state)
        {
            prev_debounce = millis_get();
        }
        
        if(true_button_state != current_button_state)
        {   
            if (millis_get() - prev_debounce > debounce_time)
            {
                true_button_state = current_button_state;

                if (!true_button_state)
                {
                    TOG_BIT(PORTB, LED_BUTTON);
                }
            }
        }
        prev_button_state = current_button_state;

        // Count down utifall interrupt skett tidigare
        if ((now - last_ms) > 0){
            if(led8_pulse_ms > 0)
            {
                led8_pulse_ms--;
                SET_BIT(PORTB, LED_INTERRUPT);
            }
            else
            {
                CLR_BIT(PORTB, LED_INTERRUPT);
            }

            last_ms = now;


        }

        uint8_t rotor_clk_state = READ_BIT(PIND, ROTOR_CLK);

        if (rotor_clk_state != last_rotor_clk_state)
        {   
            
            last_rotor_clk_state = rotor_clk_state;
            uint8_t rotor_dt_state  = READ_BIT(PIND, ROTOR_DT);

            if (rotor_clk_state==0 && rotor_dt_state!=0)
            {   
                rotor_state = rotor_event(rotor_state, ROTATION_LEFT);
            }
            if (rotor_clk_state==0 && rotor_dt_state==0)
            {
                rotor_state = rotor_event(rotor_state, ROTATION_RIGHT);
            }

        }

        //Uppdaterar pwm-led

        if (now % 50 == 0)
        {   
            uint16_t adc_value = adc_read(0);
            OCR0A = (uint8_t)(adc_value >> 2);

        }
        

    }
    
}
