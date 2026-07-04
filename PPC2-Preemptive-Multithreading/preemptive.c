/*
 * file: preemptive.c
 */

#include <8051.h>
#include "preemptive.h"

/*
 * Manually allocated scheduler variables.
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

/*
 * Save context:
 * Push ACC, B, DPL, DPH, PSW.
 * Then save SP into savedSP[currentThread].
 *
 * R0 is used temporarily for indirect addressing, so it is saved
 * and restored inside the macro.
 */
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

/*
 * Restore context:
 * Restore SP from savedSP[currentThread].
 * Then pop PSW, DPH, DPL, B, ACC.
 */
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
 * Written in assembly to avoid SDCC temporary register problems.
 */
void SelectNextThread(void) __naked
{
    __asm
PPC2_SELECT_LOOP:
        INC 0x24

        MOV A, 0x24
        CJNE A, #0x04, PPC2_SELECT_NO_WRAP
        MOV 0x24, #0x00

PPC2_SELECT_NO_WRAP:
        MOV A, 0x24
        JZ PPC2_CHECK_THREAD0

        CJNE A, #0x01, PPC2_CHECK_THREAD2
        MOV A, 0x25
        ANL A, #0x02
        JNZ PPC2_SELECT_DONE
        SJMP PPC2_SELECT_LOOP

PPC2_CHECK_THREAD0:
        MOV A, 0x25
        ANL A, #0x01
        JNZ PPC2_SELECT_DONE
        SJMP PPC2_SELECT_LOOP

PPC2_CHECK_THREAD2:
        CJNE A, #0x02, PPC2_CHECK_THREAD3
        MOV A, 0x25
        ANL A, #0x04
        JNZ PPC2_SELECT_DONE
        SJMP PPC2_SELECT_LOOP

PPC2_CHECK_THREAD3:
        MOV A, 0x25
        ANL A, #0x08
        JZ PPC2_SELECT_LOOP

PPC2_SELECT_DONE:
        RET
    __endasm;
}

/*
 * Bootstrap:
 * Creates the initial main thread and enables Timer0 preemption.
 */
void Bootstrap(void)
{
    EA = 0;

    threadBitmap = 0x00;

    currentThread = ThreadCreate(main);

    /*
     * Timer0 for preemptive scheduling.
     * Timer1 is reserved for UART.
     */
    TMOD = 0x00;
    IE = 0x82;       /* EA = 1, ET0 = 1 */
    TR0 = 1;         /* Start Timer0 */

    RESTORESTATE;
}

/*
 * ThreadCreate:
 * Creates a new thread context.
 */
ThreadID ThreadCreate(FunctionPtr fp)
{
    /*
     * SDCC passes the function pointer through DPTR.
     * Save DPL and DPH immediately.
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
     * Push fake return address.
     * DPL = low byte, DPH = high byte.
     */
    __asm
        PUSH 0x28
        PUSH 0x29
    __endasm;

    /*
     * Push initial ACC, B, DPL, DPH.
     */
    __asm
        CLR A
        PUSH ACC
        PUSH ACC
        PUSH ACC
        PUSH ACC
    __endasm;

    /*
     * Push initial PSW for register bank selection.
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
 * Voluntary yield is still available in preemptive threading.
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
 * Timer0 handler for preemptive scheduling.
 * Must return using RETI because this is reached from an interrupt.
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
 * ThreadExit:
 * Remove the current thread from the bitmap and switch to another thread.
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