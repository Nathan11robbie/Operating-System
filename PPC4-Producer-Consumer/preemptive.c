/*
 * file: preemptive.c
 */

#include <8051.h>
#include "preemptive.h"

/*
 * Scheduler variables.
 */
__data __at (0x20) unsigned char savedSP[MAXTHREADS];
__data __at (0x24) ThreadID currentThread;
__data __at (0x25) unsigned char threadBitmap;
__data __at (0x26) unsigned char tempSP;
__data __at (0x27) ThreadID newThread;
__data __at (0x28) unsigned char fpLow;
__data __at (0x29) unsigned char fpHigh;
__data __at (0x2A) unsigned char pswInit;
__data __at (0x2B) unsigned char tempR0;

#define SAVESTATE                       \
    {                                   \
        __asm                           \
            PUSH ACC                    \
            PUSH B                      \
            PUSH DPL                    \
            PUSH DPH                    \
            PUSH PSW                    \
                                        \
            MOV A, R0                   \
            MOV 0x2B, A                 \
                                        \
            MOV A, 0x24                 \
            ADD A, #0x20                \
            MOV R0, A                   \
            MOV @R0, SP                 \
                                        \
            MOV A, 0x2B                 \
            MOV R0, A                   \
        __endasm;                       \
    }

#define RESTORESTATE                    \
    {                                   \
        __asm                           \
            MOV A, R0                   \
            MOV 0x2B, A                 \
                                        \
            MOV A, 0x24                 \
            ADD A, #0x20                \
            MOV R0, A                   \
            MOV SP, @R0                 \
                                        \
            MOV A, 0x2B                 \
            MOV R0, A                   \
                                        \
            POP PSW                     \
            POP DPH                     \
            POP DPL                     \
            POP B                       \
            POP ACC                     \
        __endasm;                       \
    }

extern void main(void);

/*
 * Round-robin scheduler.
 */
void SelectNextThread(void) __naked
{
    __asm
PPC4_SELECT_LOOP:
        INC 0x24

        MOV A, 0x24
        CJNE A, #0x04, PPC4_SELECT_NO_WRAP
        MOV 0x24, #0x00

PPC4_SELECT_NO_WRAP:
        MOV A, 0x24
        JZ PPC4_CHECK_THREAD0

        CJNE A, #0x01, PPC4_CHECK_THREAD2
        MOV A, 0x25
        ANL A, #0x02
        JNZ PPC4_SELECT_DONE
        SJMP PPC4_SELECT_LOOP

PPC4_CHECK_THREAD0:
        MOV A, 0x25
        ANL A, #0x01
        JNZ PPC4_SELECT_DONE
        SJMP PPC4_SELECT_LOOP

PPC4_CHECK_THREAD2:
        CJNE A, #0x02, PPC4_CHECK_THREAD3
        MOV A, 0x25
        ANL A, #0x04
        JNZ PPC4_SELECT_DONE
        SJMP PPC4_SELECT_LOOP

PPC4_CHECK_THREAD3:
        MOV A, 0x25
        ANL A, #0x08
        JZ PPC4_SELECT_LOOP

PPC4_SELECT_DONE:
        RET
    __endasm;
}

/*
 * Bootstrap creates main thread and enables Timer0 preemption.
 */
void Bootstrap(void)
{
    EA = 0;

    threadBitmap = 0x00;
    currentThread = ThreadCreate(main);

    /*
     * Timer0 for preemptive scheduling.
     * Timer1 is preserved for UART.
     */
    TMOD = 0x00;
    IE = 0x82;
    TR0 = 1;

    RESTORESTATE;
}

/*
 * Create a new thread.
 */
ThreadID ThreadCreate(FunctionPtr fp)
{
    /*
     * SDCC passes function pointer in DPTR.
     * Save it immediately before C code can overwrite DPTR.
     */
    __asm
        MOV 0x28, DPL
        MOV 0x29, DPH
    __endasm;

    EA = 0;

    if ((threadBitmap & 0x0F) == 0x0F)
    {
        EA = 1;
        return -1;
    }

    if ((threadBitmap & 0x01) == 0x00)
    {
        newThread = 0;
        threadBitmap |= 0x01;
        pswInit = 0x00;
    }
    else if ((threadBitmap & 0x02) == 0x00)
    {
        newThread = 1;
        threadBitmap |= 0x02;
        pswInit = 0x08;
    }
    else if ((threadBitmap & 0x04) == 0x00)
    {
        newThread = 2;
        threadBitmap |= 0x04;
        pswInit = 0x10;
    }
    else
    {
        newThread = 3;
        threadBitmap |= 0x08;
        pswInit = 0x18;
    }

    tempSP = SP;

    if (newThread == 0)
    {
        SP = 0x3F;
    }
    else if (newThread == 1)
    {
        SP = 0x4F;
    }
    else if (newThread == 2)
    {
        SP = 0x5F;
    }
    else
    {
        SP = 0x6F;
    }

    /*
     * Fake return address.
     */
    __asm
        PUSH 0x28
        PUSH 0x29
    __endasm;

    /*
     * Initial ACC, B, DPL, DPH = 0.
     */
    __asm
        CLR A
        PUSH ACC
        PUSH ACC
        PUSH ACC
        PUSH ACC
    __endasm;

    /*
     * Initial PSW chooses register bank.
     */
    __asm
        PUSH 0x2A
    __endasm;

    savedSP[newThread] = SP;

    SP = tempSP;

    EA = 1;

    return newThread;
}

/*
 * Voluntary yield is still available.
 */
void ThreadYield(void)
{
    EA = 0;

    SAVESTATE;
    SelectNextThread();
    RESTORESTATE;

    EA = 1;
}

/*
 * Timer0 interrupt handler.
 */
void myTimer0Handler(void) __naked
{
    SAVESTATE;

    __asm
        LCALL _SelectNextThread
    __endasm;

    RESTORESTATE;

    __asm
        RETI
    __endasm;
}

/*
 * Terminate current thread and switch to another thread.
 */
void ThreadExit(void)
{
    EA = 0;

    if (currentThread == 0)
    {
        threadBitmap &= 0xFE;
    }
    else if (currentThread == 1)
    {
        threadBitmap &= 0xFD;
    }
    else if (currentThread == 2)
    {
        threadBitmap &= 0xFB;
    }
    else
    {
        threadBitmap &= 0xF7;
    }

    if ((threadBitmap & 0x0F) == 0x00)
    {
        while (1)
        {
        }
    }

    SelectNextThread();

    RESTORESTATE;

    EA = 1;
}