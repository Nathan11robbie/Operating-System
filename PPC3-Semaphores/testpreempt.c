/*
 * file: testpreempt.c
 */

#include <8051.h>
#include "preemptive.h"

/*
 * PPC3 bounded buffer:
 * 3-slot circular queue protected by semaphores.
 *
 * Known addresses are useful for testpreempt.map and EdSim51 screenshots.
 */
__data __at (0x30) char buffer[3];
__data __at (0x33) char head;
__data __at (0x34) char tail;
__data __at (0x35) char nextChar;

/*
 * Semaphores must be signed char.
 */
__data __at (0x36) signed char mutex;
__data __at (0x37) signed char full;
__data __at (0x38) signed char empty;

void Producer(void)
{
    nextChar = 'A';

    while (1)
    {
        SemaphoreWait(empty);
        SemaphoreWait(mutex);

        /*
         * Critical section:
         * Put one produced character into circular buffer.
         */
        buffer[tail] = nextChar;

        tail++;
        if (tail == 3)
        {
            tail = 0;
        }

        SemaphoreSignal(mutex);
        SemaphoreSignal(full);

        /*
         * Generate next character outside critical section.
         */
        nextChar++;

        if (nextChar > 'Z')
        {
            nextChar = 'A';
        }
    }
}

void Consumer(void)
{
    char c;

    /*
     * Timer0 is used for preemption.
     * Timer1 is used for UART.
     * Use |= so Timer0 configuration is preserved.
     */
    TMOD |= 0x20;
    TH1 = (char)-6;
    SCON = 0x50;
    TR1 = 1;
    TI = 1;

    while (1)
    {
        SemaphoreWait(full);
        SemaphoreWait(mutex);

        /*
         * Critical section:
         * Remove one character from circular buffer.
         */
        c = buffer[head];

        head++;
        if (head == 3)
        {
            head = 0;
        }

        SemaphoreSignal(mutex);
        SemaphoreSignal(empty);

        /*
         * Transmit outside critical section.
         */
        while (!TI)
        {
        }

        SBUF = c;
        TI = 0;
    }
}

void main(void)
{
    head = 0;
    tail = 0;
    nextChar = 'A';

    /*
     * Initial semaphore values:
     * mutex = 1: critical section is unlocked
     * full  = 0: buffer starts empty
     * empty = 3: all three slots are empty
     */
    SemaphoreCreate(mutex, 1);
    SemaphoreCreate(full, 0);
    SemaphoreCreate(empty, 3);

    /*
     * Create Producer as another thread.
     * Main thread becomes Consumer.
     */
    ThreadCreate(Producer);

    Consumer();
}

void _sdcc_gsinit_startup(void)
{
    __asm
        LJMP _Bootstrap
    __endasm;
}

void timer0_ISR(void) __interrupt(1)
{
    __asm
        LJMP _myTimer0Handler
    __endasm;
}

void _mcs51_genRAMCLEAR(void) {}
void _mcs51_genXINIT(void) {}
void _mcs51_genXRAMCLEAR(void) {}