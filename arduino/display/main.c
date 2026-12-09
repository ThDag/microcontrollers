#define F_CPU 16000000UL

#include <avr/io.h>
#include <util/delay.h>

int main(void) {
  /* Set PB5 (Arduino Uno digital pin 13) as output */
  DDRB |= (1 << DDB5);

  while (1) {
    PORTB ^= (1 << PORTB5); /* Toggle PB5 */
    _delay_ms(500);
  }

  return 0;
}
