/*
 * file: preemptive.c
 *
 * Preemptive multithreading package for SDCC / EdSim51.
 * Based on cooperative.c; adds Timer 0 ISR-driven preemption.
 *
 * CS 342300 Spring 2026
 */

#include <8051.h>
#include "preemptive.h"

__data __at (0x30) unsigned char saved_sp0;
__data __at (0x31) unsigned char saved_sp1;
__data __at (0x32) unsigned char saved_sp2;
__data __at (0x33) unsigned char saved_sp3;

__data __at (0x34) unsigned char thread_mask;
__data __at (0x35) ThreadID      current_id;
__data __at (0x36) unsigned char temp_id;
__data __at (0x37) unsigned char temp_sp;
__data __at (0x38) unsigned char psw_val;

// Save all registers and SP (needed because threads can be preempted mid-expression)
#define SAVESTATE              \
    {                          \
        __asm                  \
            PUSH 0             \
            PUSH 1             \
            PUSH 2             \
            PUSH 3             \
            PUSH 4             \
            PUSH 5             \
            PUSH 6             \
            PUSH 7             \
            PUSH ACC           \
            PUSH B             \
            PUSH DPL           \
            PUSH DPH           \
            PUSH PSW           \
        __endasm;              \
        if      (current_id == 0) { __asm MOV _saved_sp0, SP __endasm; }  \
        else if (current_id == 1) { __asm MOV _saved_sp1, SP __endasm; }  \
        else if (current_id == 2) { __asm MOV _saved_sp2, SP __endasm; }  \
        else                      { __asm MOV _saved_sp3, SP __endasm; }  \
    }

// Restore SP and all registers for the current thread
#define RESTORESTATE                                                      \
    {                                                                     \
        if      (current_id == 0) { __asm MOV SP, _saved_sp0 __endasm; }  \
        else if (current_id == 1) { __asm MOV SP, _saved_sp1 __endasm; }  \
        else if (current_id == 2) { __asm MOV SP, _saved_sp2 __endasm; }  \
        else                      { __asm MOV SP, _saved_sp3 __endasm; }  \
        __asm                 \
            POP PSW           \
            POP DPH           \
            POP DPL           \
            POP B             \
            POP ACC           \
            POP 7             \
            POP 6             \
            POP 5             \
            POP 4             \
            POP 3             \
            POP 2             \
            POP 1             \
            POP 0             \
        __endasm;             \
    }

// Round-robin select the next live thread.
#define ADVANCE_AND_FIND_NEXT                             \
    do {                                                  \
        if (current_id < 3) current_id++;                 \
        else current_id = 0;                              \
        if (                                              \
            (current_id == 0 && (thread_mask & 0x01)) ||  \
            (current_id == 1 && (thread_mask & 0x02)) ||  \
            (current_id == 2 && (thread_mask & 0x04)) ||  \
            (current_id == 3 && (thread_mask & 0x08))     \
        ) break;                                          \
    } while (1)

extern void main(void);

// Initialize scheduler, timer preemption, and start main thread.
void Bootstrap(void)
{
    thread_mask = 0x00;

    TMOD = 0;
    IE   = 0x82;
    TR0  = 1;

    current_id = ThreadCreate(main);
    if (current_id == (ThreadID)-1) while (1);

    // Keep timer interrupt masked during first restore (ThreadCreate re-enabled EA)
    EA = 0;
    RESTORESTATE;
}

// Set up a new thread stack so RET/RETI resumes at fp.
ThreadID ThreadCreate(FunctionPtr fp)
{
    EA = 0; // disable interrupts while modifying shared structures

    for (temp_id = 0; temp_id < MAXTHREADS; temp_id++) {
        if (!(thread_mask & (1 << temp_id))) break;
    }
    if (temp_id == MAXTHREADS) {
        EA = 1;
        return (ThreadID)-1;
    }

    // Mark slot as occupied
    thread_mask |= (1 << temp_id);

    temp_sp = SP;
    // 16 bytes per thread stack (0x40-0x7F is the only stride that fits in 128-byte IRAM)
    SP = 0x40 + (temp_id * 0x10);

    // Push return address for new thread entry
    __asm
        PUSH DPL
        PUSH DPH
    __endasm;

    // Push zeroed register placeholders (must match SAVESTATE order)
    __asm
        CLR  A
        PUSH ACC    /* r0  */
        PUSH ACC    /* r1  */
        PUSH ACC    /* r2  */
        PUSH ACC    /* r3  */
        PUSH ACC    /* r4  */
        PUSH ACC    /* r5  */
        PUSH ACC    /* r6  */
        PUSH ACC    /* r7  */
        PUSH ACC    /* ACC */
        PUSH ACC    /* B   */
        PUSH ACC    /* DPL */
        PUSH ACC    /* DPH */
    __endasm;

    // Push PSW (register bank 0 for all threads to prevent register corruption)
    psw_val = 0x00;
    __asm
        MOV  A, _psw_val
        PUSH ACC
    __endasm;

    // Save the new thread's SP.
    if      (temp_id == 0) { __asm MOV _saved_sp0, SP __endasm; }
    else if (temp_id == 1) { __asm MOV _saved_sp1, SP __endasm; }
    else if (temp_id == 2) { __asm MOV _saved_sp2, SP __endasm; }
    else                   { __asm MOV _saved_sp3, SP __endasm; }

    SP = temp_sp;

    EA = 1;
    return (ThreadID)temp_id;
}

// Voluntarily switch to next thread
void ThreadYield(void)
{
    EA = 0;
    SAVESTATE;
    ADVANCE_AND_FIND_NEXT;
    RESTORESTATE;
    EA = 1;
}

// Terminate current thread and switch to next (never returns)
void ThreadExit(void)
{
    EA = 0;
    thread_mask &= ~(1 << current_id);
    if (thread_mask == 0) while (1); // halt if no threads remain

    ADVANCE_AND_FIND_NEXT;
    RESTORESTATE;
    EA = 1;
}

// Timer 0 ISR: save state, switch thread, restore state
void myTimer0Handler(void)
{
    SAVESTATE;
    ADVANCE_AND_FIND_NEXT;
    RESTORESTATE;
    __asm RETI __endasm;
}
