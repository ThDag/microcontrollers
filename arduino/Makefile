# Microcontroller and Serial Programmer
MCU        = atmega328p
PROGRAMMER = arduino
PORT       = /dev/tty.usbserial-110
BAUD       = 115200

# Default source assembly file
FILE      ?= main.S

# Output filenames
NAME       = $(basename $(FILE))
OBJ        = $(NAME).o
ELF        = $(NAME).elf
HEX        = $(NAME).hex

all: upload

$(OBJ): $(FILE)
	avr-gcc -mmcu=$(MCU) -c $(FILE) -o $(OBJ)

$(ELF): $(OBJ)
	avr-gcc -mmcu=$(MCU) $(OBJ) -o $(ELF)

$(HEX): $(ELF)
	avr-objcopy -O ihex -R .eeprom $(ELF) $(HEX)

upload: $(HEX)
	avrdude -c $(PROGRAMMER) -p $(MCU) -P $(PORT) -b $(BAUD) -U flash:w:$(HEX):i

clean:
	rm -f *.o *.elf *.hex
