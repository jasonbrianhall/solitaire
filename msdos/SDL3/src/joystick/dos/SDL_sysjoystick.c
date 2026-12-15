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

#ifdef SDL_JOYSTICK_DOS

#include <limits.h>
#include <pc.h> /* for inportb */
#include <time.h>

#include "../SDL_joystick_c.h"
#include "../SDL_sysjoystick.h"

#define GAMEPORT 0x201

/* Gameport status byte axis bits */
#define GAMEPORT_AXIS_X 0x01 /* bit 0 */
#define GAMEPORT_AXIS_Y 0x02 /* bit 1 */

/* Gameport status byte button bits (active low) */
#define GAMEPORT_BUTTON1 0x10 /* bit 4 */
#define GAMEPORT_BUTTON2 0x20 /* bit 5 */
#define GAMEPORT_BUTTON3 0x40 /* bit 6 */
#define GAMEPORT_BUTTON4 0x80 /* bit 7 */

static Uint64 dos_joystick_next_poll_ns = 0;
/* WarpNES-DOS: at most one read per frame, but never skip a frame. This
   was 16 ms, as long as a 60 Hz frame: the main loop paces frames in whole
   milliseconds (16 or 17 ms apart, give or take the timer), so any frame a
   little early found the last read under 16 ms old and kept the stale
   state. A sixth to a quarter of frames went without a read, and up to
   34 ms between reads: the pad felt sluggish and short taps got lost.
   Half a frame lets every frame read it, and still stops SDL's repeated
   event pumps within one frame from reading it again. */
#define DOS_JOYSTICK_POLL_INTERVAL_NS SDL_MS_TO_NS(8)

/* WarpNES-DOS: steadier axis readings, especially under a hypervisor.

   The axes were timed with uclock(), which steps when the BIOS tick and
   the PIT counter are read across a tick (it does under vmdos), and every
   reading went straight into the calibration: one bad reading set the
   centre or stretched the range for good, and the stick went haywire.
   Now: timed with SDL's performance counter (the CPU's TSC where there is
   one; see timer/dos), in microseconds; each axis reports the median of its
   last three readings; the centre is the median of the first five; the
   range starts at a standard stick's (about 24 us to 1124 us, a 100 kOhm
   pot) and only widens when a new extreme is seen twice running. */

#define AXIS_TIMEOUT_US 2000
#define AXIS_STD_MIN_US 24
#define AXIS_STD_MAX_US 1124
#define CENTER_SAMPLES 5

/* WarpNES-DOS: Gravis GamePad Pro in GrIP mode.

   A GamePad Pro with its switch on GrIP (or vmdos with gravis=A / VMJOY's G)
   sends a 24-bit packet over and over on its two button lines: joystick A's
   on port bits 4 (clock) and 5 (data), joystick B's on bits 6 and 7. A bit
   is taken when the clock falls, as Gravis's own drivers, ZSNES and Linux's
   grip.c do. The packet, once aligned on its framing (bits 18-22 set, bits
   4, 9, 14, 17 and 23 clear), bit 0 first, 1 = pressed:
     0 Select  1 Start  2 R2  3 blue  5 L2  6 green  7 yellow  8 red  10 L1  11 R1
     12 up  13 down  15 right  16 left
   SDL buttons 0-9 are yellow green red blue (bottom, right, left, top, as
   ZSNES's defaults place them) L1 R1 L2 R2 Select Start, as vmdos sends a
   USB pad's buttons 1-10, so they keep a USB pad's numbers; the D-pad is axes 0 and 1 (full or centre).
   Select is bit 0 and Start bit 1, as on a real pad (ZSNES and GRiP-duino
   agree; Linux's grip.c has the two names the other way round).
   Edges are waited for read by read with no fixed rate: under vmdos the
   stream moves on with each read of the port, not with time. */

#define GRIP_BITS 24
#define GRIP_FRAME_MASK 0xFE4210
#define GRIP_FRAME 0x7C0000
#define GRIP_BUTTONS 10

static const Uint8 grip_button_bit[GRIP_BUTTONS] = { 7, 6, 8, 3, 10, 11, 5, 2, 0, 1 };

/* Reads one packet from the pad whose clock is port bit `shift` (4: A, 6: B).
   Gives up when no clock edge comes for 1 ms and 500 reads (no pad), or
   after 20 ms in all. */
static bool ReadGripPacket(int shift, Uint32 *packet)
{
    const Uint64 freq = SDL_GetPerformanceFrequency();
    const Uint64 idle = freq / 1000, limit = freq / 50;
    const Uint64 start = SDL_GetPerformanceCounter();
    Uint64 last = start, now;
    Uint32 data = 0;
    int bits = 0, reads = 0;
    Uint8 u, v;

    u = (inportb(GAMEPORT) >> shift) & 3;
    while (bits < GRIP_BITS) {
        v = (inportb(GAMEPORT) >> shift) & 3;
        now = SDL_GetPerformanceCounter();
        if ((u & 1) && !(v & 1)) {            /* clock fell: a data bit */
            data |= (Uint32)(v >> 1) << bits++;
            last = now;
            reads = 0;
        } else if (++reads > 500 && now - last > idle) {
            return false;
        }
        if (now - start > limit) {
            return false;
        }
        u = v;
    }

    /* the packet started anywhere: turn it until the framing lines up */
    for (int i = 0; i < GRIP_BITS; i++) {
        if ((data & GRIP_FRAME_MASK) == GRIP_FRAME) {
            *packet = data;
            return true;
        }
        data = (data >> 1) | ((data & 1) << (GRIP_BITS - 1));
    }
    return false;
}

/* A GrIP pad on joystick A (shift 4) or B (shift 6): two good packets running. */
static bool ProbeGrip(int shift)
{
    Uint32 packet;
    return ReadGripPacket(shift, &packet) && ReadGripPacket(shift, &packet);
}

struct joystick_hwdata
{
    int grip_shift;       /* 4 or 6 for a GrIP pad, 0 for the analog stick */
    Uint64 next_poll_ns;
    int hist[2][3];       /* last three raw readings per axis */
    int nhist[2];
    int center_samples[2][CENTER_SAMPLES];
    int ncenter[2];
    int axis_center[2];   /* -1 until known */
    int axis_min[2];
    int axis_max[2];
    int pending_min[2];   /* candidate new extremes, seen once */
    int pending_max[2];
};

/*
 * Read joystick axes directly from the gameport, timing how long each axis
 * bit stays high, in microseconds. An axis that hasn't fired by the timeout
 * is reported as -1.
 */
static void ReadGameportAxes(int *axis_x, int *axis_y)
{
    Uint8 pending = GAMEPORT_AXIS_X | GAMEPORT_AXIS_Y;
    const Uint64 freq = SDL_GetPerformanceFrequency();
    const Uint64 timeout = freq * AXIS_TIMEOUT_US / 1000000;
    Uint64 start, elapsed;
    Uint8 val;

    *axis_x = -1;
    *axis_y = -1;

    outportb(GAMEPORT, 0xFF);
    start = SDL_GetPerformanceCounter();
    do {
        val = inportb(GAMEPORT);
        elapsed = SDL_GetPerformanceCounter() - start;
        if ((pending & GAMEPORT_AXIS_X) && !(val & GAMEPORT_AXIS_X)) {
            *axis_x = (int)(elapsed * 1000000 / freq);
            pending &= ~GAMEPORT_AXIS_X;
        }
        if ((pending & GAMEPORT_AXIS_Y) && !(val & GAMEPORT_AXIS_Y)) {
            *axis_y = (int)(elapsed * 1000000 / freq);
            pending &= ~GAMEPORT_AXIS_Y;
        }
    } while (pending && elapsed < timeout);
}

/*
 * Probe for joystick presence by reading the axes. With no stick the inputs are
 * open, and with no gameport the bus floats high, so both time out.
 * Returns true if the read doesn't timeout.
 */
static bool ProbeGameport(void)
{
    int axis_x, axis_y;
    ReadGameportAxes(&axis_x, &axis_y);
    return (axis_x >= 0) || (axis_y >= 0);
}

static int Median3(int a, int b, int c)
{
    if (a > b) { int t = a; a = b; b = t; }
    if (b > c) { b = c; }
    return a > b ? a : b;
}

/* Feeds one raw reading; returns false while there's nothing to report yet. */
static bool CalibrateAxis(int raw, struct joystick_hwdata *hw, int axis, Sint16 *out)
{
    if (raw < 0 || raw > AXIS_TIMEOUT_US) {
        return false; /* no reading this time */
    }

    /* median of the last three readings */
    int *h = hw->hist[axis];
    h[0] = h[1];
    h[1] = h[2];
    h[2] = raw;
    if (hw->nhist[axis] < 3) {
        hw->nhist[axis]++;
    }
    int v = hw->nhist[axis] < 3 ? raw : Median3(h[0], h[1], h[2]);

    /* centre: the median of the first few readings, taken as the stick rests */
    if (hw->axis_center[axis] < 0) {
        hw->center_samples[axis][hw->ncenter[axis]++] = raw;
        if (hw->ncenter[axis] < CENTER_SAMPLES) {
            return false;
        }
        int sorted[CENTER_SAMPLES];
        SDL_memcpy(sorted, hw->center_samples[axis], sizeof(sorted));
        for (int i = 1; i < CENTER_SAMPLES; i++)
            for (int j = i; j > 0 && sorted[j - 1] > sorted[j]; j--) {
                int t = sorted[j]; sorted[j] = sorted[j - 1]; sorted[j - 1] = t;
            }
        hw->axis_center[axis] = sorted[CENTER_SAMPLES / 2];
    }
    int c = hw->axis_center[axis];

    /* widen the range only for an extreme seen twice running */
    if (v < hw->axis_min[axis]) {
        if (hw->pending_min[axis] >= 0 && SDL_abs(v - hw->pending_min[axis]) <= 30) {
            hw->axis_min[axis] = SDL_max(v, 0);
        }
        hw->pending_min[axis] = v;
    } else {
        hw->pending_min[axis] = -1;
    }
    if (v > hw->axis_max[axis]) {
        if (hw->pending_max[axis] >= 0 && SDL_abs(v - hw->pending_max[axis]) <= 30) {
            hw->axis_max[axis] = v;
        }
        hw->pending_max[axis] = v;
    } else {
        hw->pending_max[axis] = -1;
    }

    /* each side of the centre scaled on its own, so an off-centre stick
       still reaches both ends */
    Sint64 value;
    if (v < c) {
        int span = SDL_max(c - hw->axis_min[axis], 10);
        value = -((Sint64)(c - v) * 32768) / span;
    } else {
        int span = SDL_max(hw->axis_max[axis] - c, 10);
        value = ((Sint64)(v - c) * 32767) / span;
    }
    *out = (Sint16)SDL_clamp(value, -32768, 32767);
    return true;
}

static bool AddDevice(const char *name, const char *path, Uint16 product)
{
    SDL_JoystickDevice *device = SDL_CreateJoystickDevice(&SDL_DOS_JoystickDriver, 0);
    if (!device) {
        return false;
    }
    device->name = SDL_strdup(name);
    device->path = SDL_strdup(path);
    device->guid = SDL_CreateJoystickGUID(
        SDL_HARDWARE_BUS_UNKNOWN, /* bus */
        0x0000,                   /* vendor */
        product,                  /* product */
        0x0001,                   /* version */
        NULL,                     /* vendor_name */
        name,                     /* product_name */
        0,                        /* driver_signature */
        0                         /* driver_data */
    );

    SDL_AddJoystickDevice(device);
    return true;
}

static bool DOS_JoystickInit(void)
{
    /* WarpNES-DOS: Gravis GamePad Pros (GrIP) first, on A then B; the
       analog stick on A if A isn't one. WARPNES_GRIP=0 skips the GrIP probe. */
    const char *env = SDL_getenv("WARPNES_GRIP");
    bool grip_a = false;

    if (!env || *env != '0') {
        grip_a = ProbeGrip(4);
        if (grip_a && !AddDevice("Gravis GamePad Pro (A)", "grip:A", 0x6701)) {
            return false;
        }
        if (ProbeGrip(6) && !AddDevice("Gravis GamePad Pro (B)", "grip:B", 0x6702)) {
            return false;
        }
    }

    if (!grip_a && ProbeGameport()) {
        return AddDevice("DOS Gameport Joystick", "gameport:0x201", 0x0201);
    }
    return true;
}

static bool DOS_JoystickOpen(SDL_Joystick *joystick, SDL_JoystickDevice *device)
{
    struct joystick_hwdata *hwdata;

    hwdata = (struct joystick_hwdata *)SDL_calloc(1, sizeof(*hwdata));
    if (!hwdata) {
        return false;
    }

    for (int axis = 0; axis < 2; axis++) {
        hwdata->axis_center[axis] = -1;
        hwdata->axis_min[axis] = AXIS_STD_MIN_US;
        hwdata->axis_max[axis] = AXIS_STD_MAX_US;
        hwdata->pending_min[axis] = -1;
        hwdata->pending_max[axis] = -1;
    }

    joystick->hwdata = hwdata;
    joystick->naxes = 2;
    joystick->nbuttons = 4;
    if (device->path && SDL_strncmp(device->path, "grip:", 5) == 0) {
        hwdata->grip_shift = device->path[5] == 'B' ? 6 : 4;
        joystick->nbuttons = GRIP_BUTTONS;
    }
    joystick->nhats = 0;
    joystick->nballs = 0;

    return true;
}

static void DOS_JoystickUpdate(SDL_Joystick *joystick)
{
    struct joystick_hwdata *hwdata = joystick->hwdata;
    int axis_x, axis_y;
    Uint8 val;
    Uint64 now;

    if (!hwdata) {
        return;
    }

    if (hwdata->grip_shift) {
        /* a packet takes a few ms on a real pad: once a frame (see above) */
        Uint32 packet;
        now = SDL_GetTicksNS();
        if (now < hwdata->next_poll_ns) {
            return;
        }
        hwdata->next_poll_ns = now + DOS_JOYSTICK_POLL_INTERVAL_NS;
        if (!ReadGripPacket(hwdata->grip_shift, &packet)) {
            return; /* keep the last state */
        }
        for (int i = 0; i < GRIP_BUTTONS; i++) {
            SDL_SendJoystickButton(0, joystick, (Uint8)i, (packet >> grip_button_bit[i]) & 1);
        }
        int x = (int)((packet >> 15) & 1) - (int)((packet >> 16) & 1);
        int y = (int)((packet >> 13) & 1) - (int)((packet >> 12) & 1);
        SDL_SendJoystickAxis(0, joystick, 0, x < 0 ? -32768 : x > 0 ? 32767 : 0);
        SDL_SendJoystickAxis(0, joystick, 1, y < 0 ? -32768 : y > 0 ? 32767 : 0);
        return;
    }

    /* Buttons are a passive port read (no timing loop), always safe to poll */
    val = inportb(GAMEPORT);
    SDL_SendJoystickButton(0, joystick, 0, !(val & GAMEPORT_BUTTON1));
    SDL_SendJoystickButton(0, joystick, 1, !(val & GAMEPORT_BUTTON2));
    SDL_SendJoystickButton(0, joystick, 2, !(val & GAMEPORT_BUTTON3));
    SDL_SendJoystickButton(0, joystick, 3, !(val & GAMEPORT_BUTTON4));

    /* Polling the joystick axis will hang for up to 2ms if disconnected. */
    now = SDL_GetTicksNS();
    if (now < dos_joystick_next_poll_ns) {
        return;
    }
    dos_joystick_next_poll_ns = now + DOS_JOYSTICK_POLL_INTERVAL_NS;

    ReadGameportAxes(&axis_x, &axis_y);

    Sint16 value;
    if (CalibrateAxis(axis_x, hwdata, 0, &value)) {
        SDL_SendJoystickAxis(0, joystick, 0, value);
    }
    if (CalibrateAxis(axis_y, hwdata, 1, &value)) {
        SDL_SendJoystickAxis(0, joystick, 1, value);
    }
}

static void DOS_JoystickClose(SDL_Joystick *joystick)
{
    if (joystick->hwdata) {
        SDL_free(joystick->hwdata);
        joystick->hwdata = NULL;
    }
}

SDL_JoystickDriver SDL_DOS_JoystickDriver = {
    .Init = DOS_JoystickInit,
    .Open = DOS_JoystickOpen,
    .Update = DOS_JoystickUpdate,
    .Close = DOS_JoystickClose
};

#endif /* SDL_JOYSTICK_DOS */
