#define __SFR_OFFSET 0
#include <avr/io.h>

.global main

.section .text

lightmap:
	.byte 0x00, 0x01, 0x00, 0x01, 0x00, 0x01, 0x00, 0xFF

main:
	;   Set PB5 (Digital Pin 2 ) as output
	sbi DDRB, 0
	sbi DDRB, 1

	sbi DDRD, 2
	sbi DDRD, 3
	sbi DDRD, 4
	sbi DDRD, 5
	sbi DDRD, 6
	sbi DDRD, 7

decode_start:
	ldi r29, 9; counter init
	ldi r21, 0
	mov r2, r21; constant 0 = r2
	ldi r21, 1
	mov r3, r21; constant 1 = r3
	clr r21

loop:

	;    decrement counter and jump to start if not zero
	dec  r29
	breq decode_start

	;   load the lightmap into z register add the shift to last one in the lightmap and put the value in r16
	ldi r30, lo8(lightmap)
	ldi r31, hi8(lightmap)

	add r30, r29
	adc r31, r21

	sub r30, r3
	sbc r31, r2

	lpm r16, Z

	;    copy the recoded byte to two seperate bytes mask them for portb and portd and out them
	mov  r17, r16
	andi r17, 0b00000011
	out  PORTB, r17
	andi r16, 0b11111100
	out  PORTD, r16

	;   ~0.5s Delay loop at 16MHz
	ldi r18, 41
	ldi r19, 150
	ldi r20, 128

delay:
	dec  r20
	brne delay
	dec  r19
	brne delay
	dec  r18
	brne delay

	rjmp loop

end:
	nop
