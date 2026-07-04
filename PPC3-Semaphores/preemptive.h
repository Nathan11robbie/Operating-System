/*
 * file: preemptive.h
 */

#ifndef __PREEMPTIVE_H__
#define __PREEMPTIVE_H__

#include <8051.h>

#define MAXTHREADS 4

typedef char ThreadID;
typedef void (*FunctionPtr)(void);

ThreadID ThreadCreate(FunctionPtr);
void ThreadYield(void);
void ThreadExit(void);
void myTimer0Handler(void);

/*
 * Busy-wait semaphore macros.
 * Semaphore variables should be signed char.
 */

#define CNAME(s) _ ## s

#define SemaphoreCreate(s, n) \
    s = n

/*
 * SemaphoreSignal:
 * INC is a single 8051 instruction, so it is atomic.
 */
#define SemaphoreSignal(s) \
    { \
        __asm \
            INC CNAME(s) \
        __endasm; \
    }

/*
 * SemaphoreWait:
 * Keep interrupts enabled while spinning.
 * Disable interrupts only during test-and-decrement.
 * This prevents two threads from seeing s > 0 at the same time.
 */
#define SemaphoreWait(s) \
    { \
        while (1) \
        { \
            EA = 0; \
            if ((s) > 0) \
            { \
                break; \
            } \
            EA = 1; \
        } \
        (s)--; \
        EA = 1; \
    }

#endif