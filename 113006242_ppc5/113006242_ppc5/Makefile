#
# makefile for Checkpoint 5
#   testlcd.hex  - Part 1: button + keypad producers, LCD consumer
#   dino.hex     - Part 2: the dinosaur game (3 threads)
#
# This assumes you have SDCC installed and this targets EdSim51.
# The generated .hex files can be loaded and run directly.
#
# Note: indentation in this Makefile must use tabs ('\t'), not spaces.
#
# CS 342300 Spring 2026
#

CC = sdcc
CFLAGS = -c --model-small
LDFLAGS =

LCD_OBJ  = testlcd.rel preemptive.rel lcdlib.rel buttonlib.rel keylib.rel
DINO_OBJ = dino.rel preemptive.rel lcdlib.rel keylib.rel

all: testlcd.hex dino.hex

testlcd.hex: $(LCD_OBJ)
	$(CC) $(LDFLAGS) -o testlcd.hex $(LCD_OBJ)

dino.hex: $(DINO_OBJ)
	$(CC) $(LDFLAGS) -o dino.hex $(DINO_OBJ)

clean:
	rm -f *.hex *.ihx *.lnk *.lst *.map *.mem *.rel *.rst *.sym *.asm *.lk

%.rel: %.c preemptive.h lcdlib.h keylib.h buttonlib.h Makefile
	$(CC) $(CFLAGS) $<
