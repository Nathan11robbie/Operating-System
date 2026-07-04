/*
 * file: preemptive.h
 *
 * This is the include file for the preemptive multithreading
 * package.  It is to be compiled by SDCC and targets the EdSim51 as
 * the target architecture.
 *
 * CS 342300 Spring 2026
 */

#ifndef __PREEMPTIVE_H__
#define __PREEMPTIVE_H__

#define MAXTHREADS 4

typedef char ThreadID;
typedef void (*FunctionPtr)(void);

ThreadID ThreadCreate(FunctionPtr);
void ThreadYield(void);
void ThreadExit(void);

// CNAME(s): convert C identifier to SDCC assembly symbol (_s)
#define CNAME(s) _##s

// SemaphoreCreate(s, n): initialize semaphore to n (must be signed char)
#define SemaphoreCreate(s, n) ((s) = (n))

// SemaphoreSignal(s): V() / up() / post() - atomic INC on 8051
#define SemaphoreSignal(s) \
    { __asm INC CNAME(s) __endasm; }

// SemaphoreWait(s): P() / down() / wait() - busy-wait with preemption safety
//
// Masks interrupts only for the test+decrement step (not during the spin).
// This prevents race conditions where two threads could both observe s > 0
// and decrement it, violating mutual exclusion.
#define SemaphoreWait(s)         \
    {                            \
        while (1) {              \
            EA = 0;              \
            if ((s) > 0) break;  \
            EA = 1;              \
        }                        \
        (s)--;                   \
        EA = 1;                  \
    }

#endif // __PREEMPTIVE_H__
