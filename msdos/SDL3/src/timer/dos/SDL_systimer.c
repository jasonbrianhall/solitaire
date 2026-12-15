/*
  Simple DirectMedia Layer
  Copyright (C) 1997-2026 Sam Lantinga <slouken@libsdl.org>

  This software is provided 'as-is', without any express or implied
  warranty.  In no event will the authors be held liable for any damages
  arising from the use of this software.

  Permission is granted to anyone to use this software for any purpose,
  including commercial applications, and to alter it and redistribute it
  freely, subject to the following restrictions:

  1. The origin of this software must not be misrepresented; you must not
     claim that you wrote the original software. If you use this software
     in a product, an acknowledgment in the product documentation would be
     appreciated but is not required.
  2. Altered source versions must be plainly marked as such, and must not be
     misrepresented as being the original software.
  3. This notice may not be removed or altered from any source distribution.
*/
#include "SDL_internal.h"

#ifdef SDL_TIMER_DOS

#include <dos.h>  /* delay */
#include <time.h> /* uclock, uclock_t, UCLOCKS_PER_SEC */

#include "../../core/dos/SDL_dos_scheduler.h"

/* DJGPP's uclock() reprograms PIT channel 0 for a higher tick rate on first
   call, giving ~1.19 MHz resolution (UCLOCKS_PER_SEC == 1193180).  This is
   the same approach SDL2-dos used and gives sub-microsecond precision without
   any extra setup. */

/* WarpNES-DOS: a clock that keeps running under a hypervisor.

   uclock() adds the PIT counter to the BIOS tick count at 0040:006C, which
   only the real-mode IRQ0 handler advances. Under a hypervisor such as
   vmdos on real hardware, IRQ0 may not reach real mode while a protected-
   mode program runs without calling DOS, so uclock() stays inside one 55 ms
   tick: SDL_GetTicks() stops, SDL_Delay() never returns, and a program that
   waits for time to pass shows a blank screen (writing a log line, which is
   a trip to real mode, made it work).

   On a CPU with a time-stamp counter (Pentium and later) the counter is the
   clock instead: RDTSC needs no interrupts and no traps. It is calibrated
   once against the BIOS tick read with INT 1Ah, whose real-mode trips let
   the tick advance. Without a usable TSC, uclock() as before. */

#include <dpmi.h>

static int timer_mode = 0;   /* 0 = not chosen yet, 1 = TSC, 2 = uclock() */
static Uint64 tsc_hz;
static Uint64 tsc_start;

static Uint64 read_tsc(void)
{
    Uint32 lo, hi;
    __asm__ __volatile__("rdtsc" : "=a"(lo), "=d"(hi));
    return ((Uint64)hi << 32) | lo;
}

static bool cpu_has_tsc(void)
{
    /* CPUID exists if the ID flag (EFLAGS bit 21) can be toggled */
    Uint32 f1, f2;
    __asm__ __volatile__(
        "pushfl\n\t"
        "pushfl\n\t"
        "popl %0\n\t"
        "movl %0, %1\n\t"
        "xorl $0x200000, %0\n\t"
        "pushl %0\n\t"
        "popfl\n\t"
        "pushfl\n\t"
        "popl %0\n\t"
        "popfl\n\t"
        : "=&r"(f1), "=&r"(f2));
    if (((f1 ^ f2) & 0x200000) == 0) {
        return false;
    }
    Uint32 a, b, c, d;
    __asm__ __volatile__("cpuid" : "=a"(a), "=b"(b), "=c"(c), "=d"(d) : "a"(1));
    return (d & (1u << 4)) != 0;
}

static Uint32 bios_ticks(void)
{
    __dpmi_regs r;
    SDL_zero(r);
    r.h.ah = 0x00; /* INT 1Ah: read system timer tick count */
    __dpmi_int(0x1A, &r);
    return ((Uint32)r.x.cx << 16) | r.x.dx;
}

static void choose_timer(void)
{
    timer_mode = 2;
    if (!cpu_has_tsc()) {
        return;
    }
    /* Line up with a tick edge, then time three ticks (about 165 ms). Give
       up (and use uclock()) if the tick never moves. */
    const int TICKS = 3;
    Uint32 t0 = bios_ticks(), t;
    Uint64 guard = read_tsc();
    while ((t = bios_ticks()) == t0) {
        if (read_tsc() - guard > 10000000000ULL) { /* a few seconds */
            return;
        }
    }
    Uint64 a = read_tsc();
    Uint32 ta = t;
    while ((t = bios_ticks()) - ta < (Uint32)TICKS) {
        if (t < ta) {
            return; /* midnight rollover: keep uclock() */
        }
    }
    Uint64 b = read_tsc();
    double seconds = (double)(t - ta) * 65536.0 / 1193182.0;
    double hz = (double)(b - a) / seconds;
    if (hz < 20e6 || hz > 20e9) {
        return; /* implausible: keep uclock() */
    }
    tsc_hz = (Uint64)hz;
    tsc_start = b;
    timer_mode = 1;
}

Uint64 SDL_GetPerformanceCounter(void)
{
    if (timer_mode == 0) {
        choose_timer();
    }
    if (timer_mode == 1) {
        return read_tsc() - tsc_start;
    }
    /* SDLPoP-DOS: uclock() combines the BIOS tick count with the PIT counter;
       when the two are read across a tick (virtualized timers especially, as
       under vmdos), it can step back a little. SDL and games subtract counter
       values, so never let it go backwards. */
    static Uint64 last;
    Uint64 now = (Uint64)uclock();
    if (now < last) {
        return last;
    }
    last = now;
    return now;
}

Uint64 SDL_GetPerformanceFrequency(void)
{
    if (timer_mode == 0) {
        choose_timer();
    }
    return timer_mode == 1 ? tsc_hz : (Uint64)UCLOCKS_PER_SEC;
}

void SDL_SYS_DelayNS(Uint64 ns)
{
    if (ns == 0) {
        DOS_Yield();
        return;
    }
    /* WarpNES-DOS: wait on the same clock as SDL_GetTicks(), and idle with
       the DPMI "yield" call (INT 2Fh/1680h), which hands the time slice to
       the host (or hypervisor) instead of polling the timer hardware. */
    const Uint64 freq = SDL_GetPerformanceFrequency();
    const Uint64 start = SDL_GetPerformanceCounter();
    const Uint64 target = (Uint64)(((double)ns * (double)freq) / (double)SDL_NS_PER_SECOND);
    while (SDL_GetPerformanceCounter() - start < target) {
        /* Always yield first so cooperative threads can run. */
        DOS_Yield();
        Uint64 elapsed = SDL_GetPerformanceCounter() - start;
        if (elapsed < target && target - elapsed > freq / 1000) {
            __dpmi_yield();
        }
    }
}

#endif /* SDL_TIMER_DOS */
