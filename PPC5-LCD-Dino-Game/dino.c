/*
 * file: dino.c
 *
 * Dinosaur dodging game using preemptive multithreading:
 *   - keypad_ctrl: read keypad, post key to game_ctrl
 *   - render_task: repaint LCD from game state
 *   - game_ctrl: game logic, collision, scoring
 *
 * Gameplay: choose difficulty 0-9 then '#', use [2] up and [8] down
 * to dodge the cactus. Each dodged cactus scores 1 point.
 *
 * Compiled with SDCC, target EdSim51. Enable keypad AND gate in EdSim51.
 *
 * CS 342300 Spring 2026
 *
 * IRAM address map
 * ----------------
 * 0x00-0x1F  Register banks 0-3
 * 0x20       lcd_ready  (declared in lcdlib.c)
 * 0x21       gmutex     semaphore protecting the game state
 * 0x22       keymutex   semaphore protecting the key mailbox
 * 0x23       phase      SETUP / PLAYING / OVER
 * 0x24       level      difficulty 0-9
 * 0x25       dinoRow    dinosaur row (0 or 1)
 * 0x26       keyChar    key mailbox (keypad_ctrl -> game_ctrl)
 * 0x27       keyReady   mailbox-full flag
 * 0x28       keyHeld    keypad edge state (private to keypad_ctrl)
 * 0x29       genTick    cactus-generation counter (private to game_ctrl)
 * 0x2A       lfsr       pseudo-random row picker (private to game_ctrl)
 * 0x2B-0x2C  pace       frame-delay counter (private to game_ctrl)
 * 0x30-0x38  preemptive.c globals
 * 0x3A-0x3B  score      unsigned int
 * 0x3C-0x3D  mapRow0    16-bit cactus map for row 0 (bit c = column c)
 * 0x3E-0x3F  mapRow1    16-bit cactus map for row 1
 * 0x40+      thread stacks (16 bytes per thread slot: 0x40/0x50/0x60/0x70)
 */

#include <8051.h>
#include "preemptive.h"
#include "keylib.h"
#include "lcdlib.h"

// Game phases
#define PHASE_SETUP   0
#define PHASE_PLAYING 1
#define PHASE_OVER    2

// Glyph codes (programmed to CG RAM at init)
#define GLYPH_DINO   1
#define GLYPH_CACTUS 2

// Cactus injection rate (GEN_PERIOD frames between spawns)
#define GEN_PERIOD 3

// Frame pacing: delay = (10 - level) * DELAY_SCALE yields
// level 0 = slowest, level 9 = fastest
#define DELAY_SCALE 10

// Shared state (volatile, protected by mutexes)
__data __at (0x21) volatile signed char   gmutex;
__data __at (0x22) volatile signed char   keymutex;
__data __at (0x23) volatile unsigned char phase;
__data __at (0x24) volatile unsigned char level;
__data __at (0x25) volatile unsigned char dinoRow;
__data __at (0x26) volatile char          keyChar;
__data __at (0x27) volatile unsigned char keyReady;
__data __at (0x3A) volatile unsigned int  score;
__data __at (0x3C) volatile unsigned int  mapRow0;
__data __at (0x3E) volatile unsigned int  mapRow1;

// Thread-private state
__data __at (0x28) unsigned char keyHeld;
__data __at (0x29) unsigned char genTick;
__data __at (0x2A) unsigned char lfsr;
// Pace counter: must be global, not auto-local (small stack constraint)
__data __at (0x2B) volatile unsigned int pace;

// Custom character bitmaps (code memory)
__code const char dinosaur[] = {0x07, 0x05, 0x06, 0x07, 0x14, 0x17, 0x0E, 0x0A};
__code const char cactus[]   = {0x04, 0x05, 0x15, 0x15, 0x16, 0x0C, 0x04, 0x04};

// Helper functions
// Print unsigned integer in decimal on LCD.
// This avoids a local digit array to reduce stack usage.
static void LCD_write_dec(unsigned int v)
{
    unsigned int div;
    unsigned char started;

    if (v == 0) {
        LCD_write_char('0');
        return;
    }

    started = 0;
    div = 10000;
    while (div > 0) {
        unsigned char d;
        d = 0;
        while (v >= div) {
            v -= div;
            d++;
        }
        if (d || started) {
            LCD_write_char('0' + d);
            started = 1;
        }
        div = div / 10;
    }
}

// Read and clear key mailbox; return 0 if no key waiting
static char getKey(void)
{
    char c = 0;
    SemaphoreWait(keymutex);
    if (keyReady) {
        c = keyChar;
        keyReady = 0;
    }
    SemaphoreSignal(keymutex);
    return c;
}

// Threads

// Thread: track keypad edges, post one key per press
void keypad_ctrl(void)
{
    char c;
    keyHeld = 0;

    while (1)
    {
        if (AnyKeyPressed())
        {
            if (!keyHeld)            // rising edge
            {
                keyHeld = 1;
                c = KeyToChar();
                if (c) {
                    SemaphoreWait(keymutex);
                    keyChar  = c;
                    keyReady = 1;
                    SemaphoreSignal(keymutex);
                }
            }
        }
        else
        {
            keyHeld = 0;             // all keys released
        }
        ThreadYield();
    }
}

// Thread: repaint LCD from snapshot of game state
void render_task(void)
{
    unsigned char c, dr, ph;
    unsigned int  m0, m1, sc;

    // render_task is the ONLY thread that touches the LCD
    LCD_Init();
    LCD_set_symbol('\10', dinosaur);  // CG RAM glyph 1 = dinosaur
    LCD_set_symbol('\20', cactus);    // CG RAM glyph 2 = cactus
    LCD_clearScreen();

    while (1)
    {
        // Take a consistent snapshot of the shared state.
        SemaphoreWait(gmutex);
        ph = phase;
        dr = dinoRow;
        m0 = mapRow0;
        m1 = mapRow1;
        sc = score;
        SemaphoreSignal(gmutex);

        if (ph == PHASE_OVER)
        {
            LCD_cursorGoTo(0, 0);
            LCD_write_string("Game over       ");
            LCD_cursorGoTo(1, 0);
            LCD_write_string("Score: ");
            LCD_write_dec(sc);
            LCD_write_string("       ");
        }
        else if (ph == PHASE_SETUP)
        {
            LCD_cursorGoTo(0, 0);
            LCD_write_string("Level 0-9 then #");
            LCD_cursorGoTo(1, 0);
            LCD_write_string("Level: ");
            LCD_write_char('0' + level);
            LCD_write_string("        ");
        }
        else // PHASE_PLAYING
        {
            LCD_cursorGoTo(0, 0);
            for (c = 0; c < 16; c++) {
                if (c == 0 && dr == 0)   LCD_write_char(GLYPH_DINO);
                else if ((m0 >> c) & 1)  LCD_write_char(GLYPH_CACTUS);
                else                     LCD_write_char(' ');
            }
            LCD_cursorGoTo(1, 0);
            for (c = 0; c < 16; c++) {
                if (c == 0 && dr == 1)   LCD_write_char(GLYPH_DINO);
                else if ((m1 >> c) & 1)  LCD_write_char(GLYPH_CACTUS);
                else                     LCD_write_char(' ');
            }
        }
        ThreadYield();
    }
}

// Thread: game logic, difficulty select, main game loop
void game_ctrl(void)
{
    char c;
    unsigned char row, hit;

    // ----- difficulty setup -----
    SemaphoreWait(gmutex);
    phase = PHASE_SETUP;
    level = 0;
    SemaphoreSignal(gmutex);

    // Wait for difficulty selection (0-9 then #)
    while (1) {
        c = getKey();
        if (c >= '0' && c <= '9') {
            SemaphoreWait(gmutex);
            level = c - '0';
            SemaphoreSignal(gmutex);
        }
        else if (c == '#') break;
        ThreadYield();
    }

    // ----- initialize game -----
    SemaphoreWait(gmutex);
    mapRow0 = 0;
    mapRow1 = 0;
    dinoRow = 0;
    score   = 0;
    phase   = PHASE_PLAYING;
    SemaphoreSignal(gmutex);

    genTick = 0;
    lfsr    = 0xA5;

    // ----- main game loop -----
    while (1)
    {
        // 1) apply latest movement key and check collision
        c = getKey();
        SemaphoreWait(gmutex);
        if      (c == '2') dinoRow = 0;   // up
        else if (c == '8') dinoRow = 1;   // down

        // 2) collision check: cactus in dino's cell is fatal
        hit = (dinoRow == 0) ? (mapRow0 & 1) : (mapRow1 & 1);
        SemaphoreSignal(gmutex);
        if (hit) break;

        // 3) pace frame by difficulty (ThreadYield, not spin loop, to let render/keypad run)
        // Pace is global (not local) to avoid overflowing the small stack
        pace = (unsigned int)(10 - level) * DELAY_SCALE;
        while (pace) {
            ThreadYield();
            pace--;
        }

        // 4-5) score dodged cactus, then shift all cacti left
        SemaphoreWait(gmutex);
        if (dinoRow == 0) { if (mapRow1 & 1) score++; }
        else              { if (mapRow0 & 1) score++; }
        mapRow0 >>= 1;
        mapRow1 >>= 1;
        SemaphoreSignal(gmutex);

        // 6) periodically inject new cactus at far column
        genTick++;
        if (genTick >= GEN_PERIOD) {
            genTick = 0;
            // Pseudo-random row choice via 8-bit LFSR
            lfsr = (lfsr & 1) ? ((lfsr >> 1) ^ 0xB8) : (lfsr >> 1);

            SemaphoreWait(gmutex);
            // No flat walls (both rows same column) or diagonal walls
            if      (mapRow0 & 0x4000) row = 0;
            else if (mapRow1 & 0x4000) row = 1;
            else                       row = lfsr & 1;

            if (row == 0) mapRow0 |= 0x8000;
            else          mapRow1 |= 0x8000;
            SemaphoreSignal(gmutex);
        }
    }

    // ----- game over -----
    SemaphoreWait(gmutex);
    phase = PHASE_OVER;
    SemaphoreSignal(gmutex);
    ThreadExit();
}

// main: disable preemption, initialize hardware and spawn threads
void main(void)
{
    // Disable preemption (small 16-byte stacks prohibit mid-call interrupts)
    ET0 = 0;

    Init_Keypad();

    SemaphoreCreate(gmutex,   1);   // binary mutex for game state
    SemaphoreCreate(keymutex, 1);   // binary mutex for key mailbox
    keyReady = 0;
    phase    = PHASE_SETUP;

    ThreadCreate(keypad_ctrl);
    ThreadCreate(render_task);
    ThreadCreate(game_ctrl);

    ThreadExit();   // free main's slot for workers
}

// Redirect SDCC startup to Bootstrap before main
void _sdcc_gsinit_startup(void)
{
    __asm LJMP _Bootstrap __endasm;
}

// Suppress SDCC memory-init stubs
void _mcs51_genRAMCLEAR(void)  {}
void _mcs51_genXINIT(void)     {}
void _mcs51_genXRAMCLEAR(void) {}

// Timer 0 ISR: jump to preemption handler
void timer0_ISR(void) __interrupt(1)
{
    __asm LJMP _myTimer0Handler __endasm;
}
