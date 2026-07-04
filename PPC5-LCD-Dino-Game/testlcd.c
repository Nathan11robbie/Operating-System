/*
 * file: testlcd.c
 *
 * Checkpoint 5, Part 1.  Two producers + one consumer on the preemptive
 * multithreading package, wired to real peripherals:
 *
 *   ButtonProducer  reads the button bank (ButtonToChar) and enqueues one
 *                   ASCII code per press.
 *   KeypadProducer  reads the numeric keypad (KeyToChar) and enqueues one
 *                   ASCII code per press.
 *   LCDConsumer     dequeues each character and shows it via LCD_write_char.
 *
 * Like dino.c, the threads run COOPERATIVELY: main masks Timer-0 preemption
 * (ET0 = 0) and every thread calls ThreadYield at the shallow top of its loop.
 * The 16-byte per-thread stacks cannot hold a 15-byte preemption frame taken
 * mid library-call, so switching only at depth 0 is what keeps it safe.
 *
 * A 3-slot bounded buffer is guarded by a binary-semaphore mutex.  Because we
 * never yield while holding the mutex, it is always free when a thread asks
 * for it (SemaphoreWait never actually spins); producers simply skip when the
 * buffer is full and the consumer skips when it is empty, yielding each pass.
 *
 * Compiled with SDCC, target EdSim51.  Enable the keypad AND gate.
 *
 * CS 342300 Spring 2026
 *
 * IRAM address map
 * ----------------
 * 0x00-0x1F  Register banks 0-3
 * 0x20       lcd_ready  (declared in lcdlib.c)
 * 0x21       bmutex     binary mutex protecting the buffer
 * 0x22       count      number of items currently in the buffer
 * 0x23       head       dequeue index
 * 0x24       tail       enqueue index
 * 0x25-0x27  buffer[3]  the bounded buffer
 * 0x28       buttonHeld button-bank edge state (private to ButtonProducer)
 * 0x29       keyHeld    keypad edge state (private to KeypadProducer)
 * 0x30-0x38  preemptive.c globals
 * 0x40+      thread stacks (16 bytes per slot: 0x40/0x50/0x60/0x70)
 */

#include <8051.h>
#include "preemptive.h"
#include "buttonlib.h"
#include "keylib.h"
#include "lcdlib.h"

#define BUFFERSIZE 3

// ---- shared state (producers + consumer) ----
__data __at (0x21) volatile signed char   bmutex;
__data __at (0x22) volatile unsigned char count;
__data __at (0x23) volatile unsigned char head;
__data __at (0x24) volatile unsigned char tail;
__data __at (0x25) volatile char          buffer[BUFFERSIZE];

// ---- thread-private edge state ----
__data __at (0x28) unsigned char buttonHeld;
__data __at (0x29) unsigned char keyHeld;

// Enqueue one character if there is room.  Cooperative: the mutex is always
// free at the (shallow) points where threads yield, so SemaphoreWait never
// actually spins -- it just enforces mutual exclusion of the buffer update.
static void enqueue(char ch)
{
    SemaphoreWait(bmutex);
    if (count < BUFFERSIZE) {
        buffer[tail] = ch;
        tail++;
        if (tail == BUFFERSIZE) tail = 0;
        count++;
    }
    SemaphoreSignal(bmutex);
}

// ButtonProducer: one enqueue per press (edge-detected); highest button wins.
void ButtonProducer(void)
{
    char c;
    buttonHeld = 0;
    while (1) {
        if (AnyButtonPressed()) {
            if (!buttonHeld) {           // rising edge
                buttonHeld = 1;
                c = ButtonToChar();
                if (c) enqueue(c);
            }
        } else {
            buttonHeld = 0;              // all buttons released
        }
        ThreadYield();
    }
}

// KeypadProducer: one enqueue per press (edge-detected); highest key wins.
void KeypadProducer(void)
{
    char c;
    keyHeld = 0;
    while (1) {
        if (AnyKeyPressed()) {
            if (!keyHeld) {              // rising edge
                keyHeld = 1;
                c = KeyToChar();
                if (c) enqueue(c);
            }
        } else {
            keyHeld = 0;                 // all keys released
        }
        ThreadYield();
    }
}

// LCDConsumer: if a character is waiting and the LCD is ready, display it.
void LCDConsumer(void)
{
    char c;
    while (1) {
        c = 0;
        SemaphoreWait(bmutex);
        if (count > 0) {
            c = buffer[head];
            head++;
            if (head == BUFFERSIZE) head = 0;
            count--;
        }
        SemaphoreSignal(bmutex);

        // Cannot issue another LCD write until the module reports ready.
        if (c && LCD_ready()) {
            LCD_write_char(c);
        }
        ThreadYield();
    }
}

void main(void)
{
    // Cooperative scheduling (see file header): mask Timer-0 preemption.
    ET0 = 0;

    Init_Keypad();
    P2 = 0xFF;        // button bank as inputs (pull-ups); a press reads 0
    LCD_Init();

    SemaphoreCreate(bmutex, 1);
    count = 0;
    head  = 0;
    tail  = 0;

    ThreadCreate(ButtonProducer);
    ThreadCreate(KeypadProducer);
    ThreadCreate(LCDConsumer);

    ThreadExit();
}

void _sdcc_gsinit_startup(void)
{
    __asm
        LJMP _Bootstrap
    __endasm;
}

void _mcs51_genRAMCLEAR(void)  {}
void _mcs51_genXINIT(void)     {}
void _mcs51_genXRAMCLEAR(void) {}

void timer0_ISR(void) __interrupt(1)
{
    __asm
        LJMP _myTimer0Handler
    __endasm;
}
