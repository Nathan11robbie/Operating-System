#include <8051.h>

#include "cooperative.h"

/*
 * [TODO]
 * declare the static globals here using
 *        __data __at (address) type name; syntax
 * manually allocate the addresses of these variables, for
 * - saved stack pointers (MAXTHREADS)
 * - current thread ID
 * - a bitmap for which thread ID is a valid thread;
 *   maybe also a count, but strictly peaking not necessary
 * - plus any temporaries that you need.
 */
__data __at (0x20) unsigned char savedSP[MAXTHREADS];
__data __at (0x24) ThreadID currentThread;
__data __at (0x25) unsigned char threadBitmap;
__data __at (0x26) unsigned char tempSP;
__data __at (0x27) ThreadID newThread;
__data __at (0x28) unsigned char fpLow;
__data __at (0x29) unsigned char fpHigh;
__data __at (0x2A) unsigned char pswInit;

/*
 * [TODO]
 * define a macro for saving the context of the current thread by
 * 1) push ACC, B register, Data pointer registers (DPL, DPH), PSW
 * 2) save SP into the saved Stack Pointers array
 *   as indexed by the current thread ID.
 * Note that 1) should be written in assembly,
 *     while 2) can be written in either assembly or C
 */
#define SAVESTATE               \
    {                           \
        __asm                   \
            PUSH ACC            \
            PUSH B              \
            PUSH DPL            \
            PUSH DPH            \
            PUSH PSW            \
        __endasm;               \
        savedSP[currentThread] = SP; \
    }

/*
 * [TODO]
 * define a macro for restoring the context of the current thread by
 * essentially doing the reverse of SAVESTATE:
 * 1) assign SP to the saved SP from the saved stack pointer array
 * 2) pop the registers PSW, data pointer registers, B reg, and ACC
 * Again, popping must be done in assembly but restoring SP can be
 * done in either C or assembly.
 */
#define RESTORESTATE            \
    {                           \
        SP = savedSP[currentThread]; \
        __asm                   \
            POP PSW             \
            POP DPH             \
            POP DPL             \
            POP B               \
            POP ACC             \
        __endasm;               \
    }

/*
 * we declare main() as an extern so we can reference its symbol
 * when creating a thread for it.
 */

extern void main(void);

/*
 * Bootstrap is jumped to by the startup code to make the thread for
 * main, and restore its context so the thread can run.
 */

void Bootstrap(void)
{
    /*
     * [TODO]
     * initialize data structures for threads (e.g., mask)
     *
     * optional: move the stack pointer to some known location
     * only during bootstrapping. by default, SP is 0x07.
     *
     * [TODO]
     *     create a thread for main; be sure current thread is
     *     set to this thread ID, and restore its context,
     *     so that it starts running main().
     */
    threadBitmap = 0x00;
    currentThread = ThreadCreate(main);
    RESTORESTATE;
}

/*
 * ThreadCreate() creates a thread data structure so it is ready
 * to be restored (context switched in).
 * The function pointer itself should take no argument and should
 * return no argument.
 */
ThreadID ThreadCreate(FunctionPtr fp)
{
    /*
     * [TODO]
     * check to see we have not reached the max #threads.
     * if so, return -1, which is not a valid thread ID.
     */

    /*
     * SDCC passes the function pointer in DPTR.
     * Save DPL and DPH immediately before other C code changes DPTR.
     */
    __asm
        MOV 0x28, DPL
        MOV 0x29, DPH
    __endasm;

    if ((threadBitmap & 0x0F) == 0x0F)
    {
        return -1;
    }

    /*
     * [TODO]
     *     otherwise, find a thread ID that is not in use,
     *     and grab it. (can check the bit mask for threads),
     *
     * [TODO] below
     * a. update the bit mask
         (and increment thread count, if you use a thread count,
          but it is optional)
       b. calculate the starting stack location for new thread
       c. save the current SP in a temporary
          set SP to the starting location for the new thread
       d. push the return address fp (2-byte parameter to
          ThreadCreate) onto stack so it can be the return
          address to resume the thread. Note that in SDCC
          convention, 2-byte ptr is passed in DPTR.  but
          push instruction can only push it as two separate
          registers, DPL and DPH.
       e. we want to initialize the registers to 0, so we
          assign a register to 0 and push it four times
          for ACC, B, DPL, DPH.  Note: push #0 will not work
          because push takes only direct address as its operand,
          but it does not take an immediate (literal) operand.
       f. finally, we need to push PSW (processor status word)
          register, which consist of bits
           CY AC F0 RS1 RS0 OV UD P
          all bits can be initialized to zero, except <RS1:RS0>
          which selects the register bank.
          Thread 0 uses bank 0, Thread 1 uses bank 1, etc.
          Setting the bits to 00B, 01B, 10B, 11B will select
          the register bank so no need to push/pop registers
          R0-R7.  So, set PSW to
          00000000B for thread 0, 00001000B for thread 1,
          00010000B for thread 2, 00011000B for thread 3.
       g. write the current stack pointer to the saved stack
          pointer array for this newly created thread ID
       h. set SP to the saved SP in step c.
       i. finally, return the newly created thread ID.
     */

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
     * All initialized to 0.
     */
    __asm
        CLR A
        PUSH ACC
        PUSH ACC
        PUSH ACC
        PUSH ACC
    __endasm;

    /*
     * Push initial PSW.
     * This selects the register bank for the new thread.
     */
    __asm
        PUSH 0x2A
    __endasm;

    savedSP[newThread] = SP;

    SP = tempSP;

    return newThread;
}

/*
 * this is called by a running thread to yield control to another
 * thread.  ThreadYield() saves the context of the current
 * running thread, picks another thread (and set the current thread
 * ID to it), if any, and then restores its state.
 */

void ThreadYield(void)
{
    SAVESTATE;
    do
    {
        /*
         * [TODO]
         * do round-robin policy for now.
         * find the next thread that can run and
         * set the current thread ID to it,
         * so that it can be restored (by the last line of
         * this function).
         * there should be at least one thread, so this loop
         * will always terminate.
         */
        currentThread++;

        if (currentThread >= MAXTHREADS)
        {
            currentThread = 0;
        }

        if (threadBitmap & (1 << currentThread))
        {
            break;
        }

    } while (1);

    RESTORESTATE;
}

/*
 * ThreadExit() is called by the thread's own code to terminate
 * itself.  It will never return; instead, it switches context
 * to another thread.
 */
void ThreadExit(void)
{
    /*
     * clear the bit for the current thread from the
     * bit mask, decrement thread count (if any),
     * and set current thread to another valid ID.
     * Q: What happens if there are no more valid threads?
     */
    threadBitmap &= ~(1 << currentThread);

    if ((threadBitmap & 0x0F) == 0x00)
    {
        while (1)
        {
        }
    }

    do
    {
        currentThread++;

        if (currentThread >= MAXTHREADS)
        {
            currentThread = 0;
        }

        if (threadBitmap & (1 << currentThread))
        {
            break;
        }

    } while (1);

    RESTORESTATE;
}