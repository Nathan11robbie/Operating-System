#
# Makefile for PPC4: preemptive multithreading with 2 producers and 1 consumer
#

CC = sdcc
CFLAGS = -c
LDFLAGS =

C_OBJECTS = test3threads.rel preemptive.rel

all: test3threads.hex

test3threads.hex: $(C_OBJECTS)
	$(CC) $(LDFLAGS) -o test3threads.hex $(C_OBJECTS)

clean:
	rm -f *.hex *.asm *.lk *.lst *.map *.mem *.rel *.rst *.sym

%.rel: %.c preemptive.h Makefile
	$(CC) $(CFLAGS) $<