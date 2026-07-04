#
# Makefile for PPC3 preemptive multithreading with semaphores
#

CC = sdcc
CFLAGS = -c
LDFLAGS =

C_OBJECTS = testpreempt.rel preemptive.rel

all: testpreempt.hex

testpreempt.hex: $(C_OBJECTS)
	$(CC) $(LDFLAGS) -o testpreempt.hex $(C_OBJECTS)

clean:
	rm -f *.hex *.asm *.lk *.lst *.map *.mem *.rel *.rst *.sym

%.rel: %.c preemptive.h Makefile
	$(CC) $(CFLAGS) $<