/*
 * file: testpreempt.c
 */

#include <8051.h>
#include "preemptive.h"

/*
 * Shared variables between Producer and Consumer.
 * Use char, not int, to avoid overlapping with the thread stack area.
 */
__data __at (0x3D) char nextChar;
__data __at (0x3E) char buffer;
__data __at (0x3F) char bufferFull;

/*
 * Producer:
 * Generates characters from 'A' to 'Z' repeatedly.
 * It does NOT call ThreadYield().
 * Context switching is done by Timer0 interrupt.
 */
void Producer(void)
{
    nextChar = 'A';

    while (1)
    {
        while (bufferFull)
        {
            /* Busy wait. Preemption happens by Timer0 interrupt. */
        }

        EA = 0;

        if (!bufferFull)
        {
            buffer = nextChar;
            bufferFull = 1;

            nextChar++;

            if (nextChar > 'Z')
            {
                nextChar = 'A';
            }
        }

        EA = 1;
    }
}

/*
 * Consumer:
 * Reads one character from the shared buffer and sends it to UART.
 * It does NOT call ThreadYield().
 */
void Consumer(void)
{
    /*
     * Timer0 is used for preemption.
     * Timer1 is used for UART.
     * Use TMOD |= 0x20 so Timer0 settings are not destroyed.
     */
    TMOD |= 0x20;
    TH1 = (char)-6;      /* 4800 baud at 11.0592 MHz */
    SCON = 0x50;         /* 8-bit UART */
    TR1 = 1;
    TI = 1;              /* Ready for first transmission */

    while (1)
    {
        while (!bufferFull)
        {
            /* Busy wait. Preemption happens by Timer0 interrupt. */
        }

        while (!TI)
        {
            /* Wait until previous transmission finishes. */
        }

        EA = 0;

        if (bufferFull)
        {
            SBUF = buffer;
            TI = 0;
            bufferFull = 0;
        }

        EA = 1;
    }
}

/*
 * main:
 * Create Producer thread.
 * The main thread becomes Consumer.
 */
void main(void)
{
    bufferFull = 0;

    ThreadCreate(Producer);

    Consumer();
}

/*
 * Startup code jumps to Bootstrap in preemptive.c.
 */
void _sdcc_gsinit_startup(void)
{
    __asm
        LJMP _Bootstrap
    __endasm;
}

/*
 * Timer0 ISR must be defined in the same file as main().
 * It jumps to myTimer0Handler in preemptive.c.
 */
void timer0_ISR(void) __interrupt(1)
{
    __asm
        LJMP _myTimer0Handler
    __endasm;
}

void _mcs51_genRAMCLEAR(void) {}
void _mcs51_genXINIT(void) {}
void _mcs51_genXRAMCLEAR(void) {}