/*
 * file: preemptive.h
 */

#ifndef __PREEMPTIVE_H__
#define __PREEMPTIVE_H__

#define MAXTHREADS 4

typedef char ThreadID;
typedef void (*FunctionPtr)(void);

ThreadID ThreadCreate(FunctionPtr);
void ThreadYield(void);
void ThreadExit(void);
void myTimer0Handler(void);

/*
 * Semaphore macros for busy-wait synchronization.
 * Semaphore variables should be signed char.
 */

#define CNAME(s) _ ## s

#define SemaphoreCreate(s, n) \
    s = n

/*
 * Signal is one atomic INC instruction on 8051.
 */
#define SemaphoreSignal(s) \
    { \
        __asm \
            INC CNAME(s) \
        __endasm; \
    }

/*
 * Wait keeps interrupts enabled while spinning,
 * but disables interrupts during test-and-decrement.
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