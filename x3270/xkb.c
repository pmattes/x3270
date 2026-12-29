/*
 * Copyright (c) 2026 Paul Mattes.
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 *     * Redistributions of source code must retain the above copyright
 *       notice, this list of conditions and the following disclaimer.
 *     * Redistributions in binary form must reproduce the above copyright
 *       notice, this list of conditions and the following disclaimer in the
 *       documentation and/or other materials provided with the distribution.
 *     * Neither the name of Paul Mattes nor his contributors may be used
 *       to endorse or promote products derived from this software without
 *       specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY PAUL MATTES "AS IS" AND ANY EXPRESS
 * OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
 * WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
 * DISCLAIMED. IN NO EVENT SHALL PAUL MATTES BE LIABLE FOR ANY DIRECT,
 * INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
 * (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
 * SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT,
 * STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING
 * IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 * POSSIBILITY OF SUCH DAMAGE.
 */

/*
 *	xkb.c
 *		XKB event processing.
 */

#include "globals.h"

#include <X11/XKBlib.h>

#include "trace.h"
#include "xglobals.h"
#include "xkb.h"
#include "xkybd.h"
#include "xscreen.h"

static bool xkb_working = false;
static int ev_base, err_base;
static XkbStateRec xkb_state;

/**
 * @brief Translate modifier state to x3270 shift state and send it to the screen logic.
 *
 * @param[in] state	XKB shift state
 */
static void
xkb_send(unsigned state)
{
    unsigned shift = 0;
    if (state & LockMask) {
        shift |= CapsLock;
    }
    if (state & ShiftMask) {
        shift |= ShiftKeyDown;
    }

    /* If Meta and Alt are both defined but are the same modifier, only report Alt. */
    unsigned int meta = xkybd_meta_mask();
    unsigned int alt = xkybd_alt_mask();
    if (meta && (meta != alt) && (state & meta)) {
        shift |= MetaKeyDown;
    }
    if (alt && (state & alt)) {
        shift |= AltKeyDown;
    }

    vtrace(TC_KYBD, "XKB state 0x%x\n", shift);
    shift_event(shift, false);
}

/**
 * @brief Process an incoming X event, which may be an XKB event.
 *
 * @param[in] event	X event
 *
 * @returns True if the event was consumed.
 */
static Boolean
xkb_process(XEvent *event)
{
    if (!xkb_working || !(event->type == ev_base + XkbEventCode)) {
	return False;
    }

    XkbEvent *ev = (XkbEvent *)event;
    if (ev->any.xkb_type == XkbStateNotify) {
	if (ev->state.changed & XkbModifierStateMask) {
	    xkb_send(ev->state.mods);
	}
    }

    /* It's an XKB event; we consumed it. */
    return True;
}

/**
 * @brief Subscribe to XKB events and send the initial state to the screen logic.
 */
void
xkb_init(void)
{

    int mj = XkbMajorVersion;
    int mn = XkbMinorVersion;
    int i1;
    if (!XkbQueryExtension(display, &i1, &ev_base, &err_base, &mj, &mn)) {
	Warning("Server doesn't support a compatible XKB");
	return;
    }

    if (!XkbSelectEvents(display, XkbUseCoreKbd, XkbStateNotifyMask, XkbStateNotifyMask)) {
	Warning("XkbSelectEvents failed");
	return;
    }

    if (XkbGetState(display, XkbUseCoreKbd, &xkb_state) != 0) {
	Warning("XkbGetState failed");
	return;
    }

    xkb_send(xkb_state.mods);

    XtSetEventDispatcher(display, ev_base + XkbEventCode, xkb_process);

    xkb_working = true;
}
