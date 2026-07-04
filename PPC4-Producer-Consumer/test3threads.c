/*
 * file: test3threads.c
 */

#include <8051.h>
#include "preemptive.h"

/*
 * PPC4:
 * 2 producers + 1 consumer using 3-slot bounded buffer.
 *
 * Producer1 produces letters 'A' to 'Z'.
 * Producer2 produces digits '0' to '9'.
 * Consumer sends data to UART.
 *
 * producerTurn is added as a fairness mechanism:
 * 0 = Producer1's turn
 * 1 = Producer2's turn
 */

__data __at (0x30) char buffer[3];
__data __at (0x33) char head;
__data __at (0x34) char tail;

__data __at (0x35) char nextLetter;
__data __at (0x36) signed char mutex;
__data __at (0x37) signed char full;
__data __at (0x38) signed char empty;
__data __at (0x39) char nextDigit;
__data __at (0x3A) char consumeChar;
__data __at (0x3B) volatile unsigned char producerTurn;

/*
 * Producer1 produces letters A-Z.
 */
void Producer1(void)
{
    nextLetter = 'A';

    while (1)
    {
        while (producerTurn != 0)
        {
        }

        SemaphoreWait(empty);
        SemaphoreWait(mutex);

        buffer[tail] = nextLetter;

        tail++;
        if (tail == 3)
        {
            tail = 0;
        }

        if (nextLetter == 'Z')
        {
            nextLetter = 'A';
        }
        else
        {
            nextLetter++;
        }

        producerTurn = 1;

        SemaphoreSignal(mutex);
        SemaphoreSignal(full);
    }
}

/*
 * Producer2 produces digits 0-9.
 */
void Producer2(void)
{
    nextDigit = '0';

    while (1)
    {
        while (producerTurn != 1)
        {
        }

        SemaphoreWait(empty);
        SemaphoreWait(mutex);

        buffer[tail] = nextDigit;

        tail++;
        if (tail == 3)
        {
            tail = 0;
        }

        if (nextDigit == '9')
        {
            nextDigit = '0';
        }
        else
        {
            nextDigit++;
        }

        producerTurn = 0;

        SemaphoreSignal(mutex);
        SemaphoreSignal(full);
    }
}

/*
 * Consumer removes one item from buffer and sends it to UART.
 */
void Consumer(void)
{
    TMOD |= 0x20;
    TH1 = (char)-6;
    SCON = 0x50;
    TR1 = 1;
    TI = 1;

    while (1)
    {
        SemaphoreWait(full);
        SemaphoreWait(mutex);

        consumeChar = buffer[head];

        head++;
        if (head == 3)
        {
            head = 0;
        }

        SemaphoreSignal(mutex);
        SemaphoreSignal(empty);

        while (!TI)
        {
        }

        SBUF = consumeChar;
        TI = 0;
    }
}

/*
 * main creates three worker threads:
 * Producer1, Producer2, and Consumer.
 * Then main exits.
 */
void main(void)
{
    head = 0;
    tail = 0;

    nextLetter = 'A';
    nextDigit = '0';

    SemaphoreCreate(mutex, 1);
    SemaphoreCreate(full, 0);
    SemaphoreCreate(empty, 3);

    producerTurn = 0;

    ThreadCreate(Producer1);
    ThreadCreate(Producer2);
    ThreadCreate(Consumer);

    ThreadExit();
}

/*
 * Startup code.
 */
void _sdcc_gsinit_startup(void)
{
    __asm
        LJMP _Bootstrap
    __endasm;
}

/*
 * Timer0 ISR.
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