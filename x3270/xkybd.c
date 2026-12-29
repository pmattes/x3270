/*
 * Copyright (c) 1993-2026 Paul Mattes.
 * Copyright (c) 1990, Jeff Sparkes.
 * Copyright (c) 1989, Georgia Tech Research Corporation (GTRC), Atlanta, GA
 *  30332.
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions are met:
 *     * Redistributions of source code must retain the above copyright
 *       notice, this list of conditions and the following disclaimer.
 *     * Redistributions in binary form must reproduce the above copyright
 *       notice, this list of conditions and the following disclaimer in the
 *       documentation and/or other materials provided with the distribution.
 *     * Neither the names of Paul Mattes, Jeff Sparkes, GTRC nor the names of
 *       their contributors may be used to endorse or promote products derived
 *       from this software without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY PAUL MATTES, JEFF SPARKES AND GTRC "AS IS" AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED. IN NO EVENT SHALL PAUL MATTES, JEFF SPARKES OR GTRC BE
 * LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
 * CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
 * SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
 * INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
 * CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
 * ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 * POSSIBILITY OF SUCH DAMAGE.
 */

/*
 *	xkybd.c
 *		Xt-specific keyboard functions.
 */

#include "globals.h"
#include "xglobals.h"

#include <X11/Xatom.h>

#define XK_3270
#define XK_APL
#include <X11/keysym.h>

#include "resources.h"

#include "actions.h"
#include "apl.h"
#include "idle.h"
#include "keymap.h"
#include "keysym2ucs.h"
#include "kybd.h"
#include "names.h"
#include "popups.h"
#include "screen.h"
#include "selectc.h"
#include "task.h"
#include "toggles.h"
#include "trace.h"
#include "unicodec.h"
#include "xactions.h"
#include "xscreen.h"
#include "xselectc.h"

enum save_ix { IX_ALT, IX_META };
static unsigned int save_mask[2];

/*
 * Handle an ordinary character key, given its NULL-terminated multibyte
 * representation.
 */
static void
key_ACharacter(const char *mb, enum keytype keytype, enum iaction cause)
{
    ucs4_t ucs4;
    int consumed;
    enum me_fail error;

    reset_idle_timer();

    /* Convert the multibyte string to UCS4. */
    ucs4 = multibyte_to_unicode(mb, strlen(mb), &consumed, &error);
    if (ucs4 == 0) {
	vtrace(TC_UI, " %s -> Key(?)\n", ia_name[(int) cause]);
	vtrace(TC_UI, "  dropped (invalid multibyte sequence)\n");
	return;
    }

    key_UCharacter(ucs4, keytype, cause, false);
}

static bool
AltCursor_action(ia_t ia, unsigned argc, const char **argv)
{
    action_debug(AnAltCursor, ia, argc, argv);
    if (check_argc(AnAltCursor, argc, 0, 0) < 0) {
	return false;
    }
    reset_idle_timer();
    do_toggle(ALT_CURSOR);
    return true;
}

/*
 * Cursor Select mouse action (light pen simulator).
 */
void
MouseSelect_xaction(Widget w, XEvent *event, String *params,
	Cardinal *num_params)
{
    xaction_debug(MouseSelect_xaction, event, params, num_params);
    if (xcheck_usage(MouseSelect_xaction, *num_params, 0, 0) < 0) {
	return;
    }
    if (w != *screen) {
	return;
    }
    reset_idle_timer();
    if (kybdlock) {
	return;
    }
    if (IN_NVT) {
	return;
    }
    lightpen_select(mouse_baddr(w, event));
}

/*
 * MoveCursor/MoveCursor1 Xt action.  Depending on arguments, this is either a move to the
 * mouse cursor position, or to an absolute location.
 */
static void
MoveCursor_xcommon(char *name, Widget w, XEvent *event, String *params, Cardinal *num_params)
{
    /* With arguments, this isn't a mouse call. */
    if (*num_params != 0) {
	if (*num_params > 2) {
	    popup_an_error("%s() takes 0, 1 or 2 arguments", name);
	    return;
	}
	run_action(name, IA_KEYMAP, params[0], params[1]);
	return;
    }

    /* If it is a mouse call, it only applies to the screen. */
    if (w != *screen) {
	return;
    }

    /* If the screen is locked, do nothing. */
    if (kybdlock) {
	return;
    }

    if (IN_NVT) {
	popup_an_error("%s() is not valid in NVT mode", name);
	return;
    }

    /* Move the cursor to where the mouse is. */
    reset_idle_timer();
    cursor_move(mouse_baddr(w, event));
}

/* MoveCursor Xt action. */
void
MoveCursor_xaction(Widget w, XEvent *event, String *params, Cardinal *num_params)
{
    xaction_debug(MoveCursor_xaction, event, params, num_params);
    MoveCursor_xcommon(AnMoveCursor, w, event, params, num_params);
}

/* MoveCursor1 Xt action. */
void
MoveCursor1_xaction(Widget w, XEvent *event, String *params, Cardinal *num_params)
{
    xaction_debug(MoveCursor1_xaction, event, params, num_params);
    MoveCursor_xcommon(AnMoveCursor1, w, event, params, num_params);
}

/*
 * Run a KeyPress through XIM.
 * Returns true if there is further processing to do, false otherwise.
 */
static bool
xim_lookup(XKeyEvent *event)
{
    static char *buf = NULL;
    static int buf_len = 0, rlen;
    KeySym k;
    Status status;
    int i;
    bool rv = false;
#define BASE_BUFSIZE 50

    if (ic == NULL) {
	return true;
    }

    if (buf == NULL) {
	buf_len = BASE_BUFSIZE;
	buf = Malloc(buf_len);
    }

    for (;;) {
	memset(buf, '\0', buf_len);
	rlen = XmbLookupString(ic, event, buf, buf_len - 1, &k, &status);
	if (status != XBufferOverflow) {
	    break;
	}
	buf_len += BASE_BUFSIZE;
	buf = Realloc(buf, buf_len);
    }

    switch (status) {
    case XLookupNone:
	rv = false;
	break;
    case XLookupKeySym:
	rv = true;
	break;
    case XLookupChars:
	vtrace(TC_UI, "%d XIM char%s:", rlen, (rlen != 1)? "s": "");
	for (i = 0; i < rlen; i++) {
	    vtrace(TC_UI, " %02x", buf[i] & 0xff);
	}
	vtrace(TC_UI, "\n");
	buf[rlen] = '\0';
	key_ACharacter(buf, KT_STD, ia_cause);
	rv = false;
	break;
    case XLookupBoth:
	rv = true;
	break;
    }
    return rv;
}

/*
 * X-dependent code starts here.
 */

/**
 * Initialilze the mapping from virtual modifiers (Alt, Meta) to real modifiers
 * (Mod1, Mod2, etc.).
 */
void
mod_init(void)
{
    XModifierKeymap *mm;
    int mod, key;

    mm = XGetModifierMapping(display);
    if (mm == NULL) {
        Error("Cannot retrieve the X modifier map");
        return;
    }

    for (mod = 0; mod < 8; mod++) {
        unsigned int mask = 1U << mod;

        for (key = 0; key < mm->max_keypermod; key++) {
            KeyCode keycode;
            KeySym *keysyms;
            int keysyms_per_keycode;
            int i;

            keycode = mm->modifiermap[mod * mm->max_keypermod + key];
            if (keycode == 0) {
                continue;
            }

            keysyms = XGetKeyboardMapping(display, keycode, 1,
                    &keysyms_per_keycode);
            if (keysyms == NULL) {
                continue;
            }

            for (i = 0; i < keysyms_per_keycode; i++) {
                switch (keysyms[i]) {
                case XK_Alt_L:
                case XK_Alt_R:
                    save_mask[IX_ALT] |= mask;
                    break;
                case XK_Meta_L:
                case XK_Meta_R:
                    save_mask[IX_META] |= mask;
                    break;
                default:
                    break;
                }
            }
            XFree(keysyms);
        }
    }

    XFreeModifiermap(mm);
}

/**
 * Fetch the modifier mask for Alt.
 * @returns Alt mask, or 0.
 */
unsigned int
xkybd_alt_mask(void)
{
    return save_mask[IX_ALT];
}

/**
 * Fetch the modifier mask for Meta.
 * @returns Meta mask, or 0.
 */
unsigned int
xkybd_meta_mask(void)
{
    return save_mask[IX_META];
}

/**
 * @brief Run an action with extra tracing for keymap-only mode.
 *
 * @param[in] action_name	Action name
 * @param[in] ia		Cause
 * @param[in] param1		First parameter, or NULL
 * @param[in] param2		Second parameter, or NULL
 */
static void
run_default_action(const char *action_name, ia_t ia, const char *param1, const char *param2)
{
    if (trace_enabled(TC_KEYMAP) && !trace_enabled(TC_INFRA)) {
	vtrace(TC_KEYMAP, " Default() -> %s(%s%s%s)\n", action_name,
		(param1 != NULL)? param1: "",
		(param2 != NULL)? ",": "",
		(param2 != NULL)? param2: "");
    }
    run_action(action_name, ia, param1, param2);
}

/**
 * @brief Run a key action with extra tracing for keymap-only mode.
 *
 * @param[in] buf	Buffer containing the key
 * @param[in] kt	Key type
 * @param[in] ia	Cause
 */
static void
default_key_ACharacter(const char *buf, enum keytype kt, ia_t ia)
{
    if (trace_enabled(TC_KEYMAP) && !trace_enabled(TC_INFRA)) {
	/* Convert the multibyte string to UCS4. */
	int consumed;
	enum me_fail error;
	ucs4_t ucs4 = multibyte_to_unicode(buf, strlen(buf), &consumed, &error);
	if (ucs4 != 0) {
	    vtrace(TC_KEYMAP, " Default() -> Key(U+%04x)\n", ucs4);
	}
    }

    key_ACharacter(buf, KT_STD, IA_DEFAULT);
}

/**
 * @brief Run a key action with extra tracing for keymap-only mode.
 *
 * @param[in] ucs4	Unicode value
 * @param[in] kt	Key type
 * @param[in] ia	Cause
 * @param[in] oerr_fail	true to provoke operator error failures
 */
static void
default_key_UCharacter(ucs4_t ucs4, enum keytype kt, ia_t ia, bool oerr_fail)
{
    if (trace_enabled(TC_KEYMAP) && !trace_enabled(TC_INFRA)) {
	vtrace(TC_KEYMAP, " Default() -> Key(U+%04x)\n", ucs4);
    }
    key_UCharacter(ucs4, kt, ia, oerr_fail);
}

/*
 * Called by the toolkit for any key without special actions.
 */
void
Default_xaction(Widget w _is_unused, XEvent *event, String *params,
	Cardinal *num_params)
{
    XKeyEvent	*kevent = (XKeyEvent *)event;
    char	buf[32];
    KeySym	ks;
    int		ll;

    xaction_debug(Default_xaction, event, params, num_params);
    if (xcheck_usage(Default_xaction, *num_params, 0, 0) < 0) {
	return;
    }
    switch (event->type) {
    case KeyPress:
	if (!xim_lookup((XKeyEvent *)event)) {
	    return;
	}
	ll = XLookupString(kevent, buf, 32, &ks, NULL);
	buf[ll] = '\0';
	if (ll > 1) {
	    default_key_ACharacter(buf, KT_STD, IA_DEFAULT);
	    return;
	}
	if (ll == 1) {
	    /* Remap certain control characters. */
	    if (!IN_NVT) switch (buf[0]) {
		case '\t':
		    run_default_action(AnTab, IA_DEFAULT, NULL, NULL);
		    break;
	       case '\177':
		    run_default_action(AnDelete, IA_DEFAULT, NULL, NULL);
		    break;
		case '\b':
		    run_default_action(AnErase, IA_DEFAULT, NULL, NULL);
		    break;
		case '\r':
		    run_default_action(AnEnter, IA_DEFAULT, NULL, NULL);
		    break;
		case '\n':
		    run_default_action(AnNewline, IA_DEFAULT, NULL, NULL);
		    break;
		default:
		    default_key_ACharacter(buf, KT_STD, IA_DEFAULT);
		    break;
	    } else {
		default_key_ACharacter(buf, KT_STD, IA_DEFAULT);
	    }
	    return;
	}

	/* Pick some other reasonable defaults. */
	switch (ks) {
	case XK_Up:
	    run_default_action(AnUp, IA_DEFAULT, NULL, NULL);
	    break;
	case XK_Down:
	    run_default_action(AnDown, IA_DEFAULT, NULL, NULL);
	    break;
	case XK_Left:
	    run_default_action(AnLeft, IA_DEFAULT, NULL, NULL);
	    break;
	case XK_Right:
	    run_default_action(AnRight, IA_DEFAULT, NULL, NULL);
	    break;
	case XK_Insert:
#if defined(XK_KP_Insert) /*[*/
	case XK_KP_Insert:
#endif /*]*/
	    run_default_action(AnInsert, IA_DEFAULT, NULL, NULL);
	    break;
	case XK_Delete:
	    run_default_action(AnDelete, IA_DEFAULT, NULL, NULL);
	    break;
	case XK_Home:
	    run_default_action(AnHome, IA_DEFAULT, NULL, NULL);
	    break;
	case XK_End:
	    run_default_action(AnFieldEnd, IA_DEFAULT, NULL, NULL);
	    break;
	case XK_Tab:
	    run_default_action(AnTab, IA_DEFAULT, NULL, NULL);
	    break;
#if defined(XK_ISO_Left_Tab) /*[*/
	case XK_ISO_Left_Tab:
	    run_default_action(AnBackTab, IA_DEFAULT, NULL, NULL);
	    break;
#endif /*]*/
	case XK_Clear:
	    run_default_action(AnClear, IA_DEFAULT, NULL, NULL);
	    break;
	case XK_Sys_Req:
	    run_default_action(AnSysReq, IA_DEFAULT, NULL, NULL);
	    break;
#if defined(XK_EuroSign) /*[*/
	case XK_EuroSign:
	    run_default_action(AnKey, IA_DEFAULT, "euro", NULL);
	    break;
#endif /*]*/

#if defined(XK_3270_Duplicate) /*[*/
	/* Funky 3270 keysyms. */
	case XK_3270_Duplicate:
	    run_default_action(AnDup, IA_DEFAULT, NULL, NULL);
	    break;
	case XK_3270_FieldMark:
	    run_default_action(AnFieldMark, IA_DEFAULT, NULL, NULL);
	    break;
	case XK_3270_Right2:
	    run_default_action(AnRight2, IA_DEFAULT, NULL, NULL);
	    break;
	case XK_3270_Left2:
	    run_default_action(AnLeft2, IA_DEFAULT, NULL, NULL);
	    break;
	case XK_3270_BackTab:
	    run_default_action(AnBackTab, IA_DEFAULT, NULL, NULL);
	    break;
	case XK_3270_EraseEOF:
	    run_default_action(AnEraseEOF, IA_DEFAULT, NULL, NULL);
	    break;
	case XK_3270_EraseInput:
	    run_default_action(AnEraseInput, IA_DEFAULT, NULL, NULL);
	    break;
	case XK_3270_Reset:
	    run_default_action(AnReset, IA_DEFAULT, NULL, NULL);
	    break;
	case XK_3270_PA1:
	    run_default_action(AnPA, IA_DEFAULT, "1", NULL);
	    break;
	case XK_3270_PA2:
	    run_default_action(AnPA, IA_DEFAULT, "2", NULL);
	    break;
	case XK_3270_PA3:
	    run_default_action(AnPA, IA_DEFAULT, "3", NULL);
	    break;
	case XK_3270_Attn:
	    run_default_action(AnAttn, IA_DEFAULT, NULL, NULL);
	    break;
	case XK_3270_AltCursor:
	    run_default_action(AnToggle, IA_DEFAULT, ResAltCursor, NULL);
	    break;
	case XK_3270_CursorSelect:
	    run_default_action(AnCursorSelect, IA_DEFAULT, NULL, NULL);
	    break;
	case XK_3270_Enter:
	    run_default_action(AnEnter, IA_DEFAULT, NULL, NULL);
	    break;
#endif /*]*/

	/* Funky APL keysyms. */
	case XK_downcaret:
	    run_default_action(AnKey, IA_DEFAULT, "apl_downcaret", NULL);
	    break;
	case XK_upcaret:
	    run_default_action(AnKey, IA_DEFAULT, "apl_upcaret", NULL);
	    break;
	case XK_overbar:
	    run_default_action(AnKey, IA_DEFAULT, "apl_overbar", NULL);
	    break;
	case XK_downtack:
	    run_default_action(AnKey, IA_DEFAULT, "apl_downtack", NULL);
	    break;
	case XK_upshoe:
	    run_default_action(AnKey, IA_DEFAULT, "apl_upshoe", NULL);
	    break;
	case XK_downstile:
	    run_default_action(AnKey, IA_DEFAULT, "apl_downstile", NULL);
	    break;
	case XK_underbar:
	    run_default_action(AnKey, IA_DEFAULT, "apl_underbar", NULL);
	    break;
	case XK_jot:
	    run_default_action(AnKey, IA_DEFAULT, "apl_jot", NULL);
	    break;
	case XK_quad:
	    run_default_action(AnKey, IA_DEFAULT, "apl_quad", NULL);
	    break;
	case XK_uptack:
	    run_default_action(AnKey, IA_DEFAULT, "apl_uptack", NULL);
	    break;
	case XK_circle:
	    run_default_action(AnKey, IA_DEFAULT, "apl_circle", NULL);
	    break;
	case XK_upstile:
	    run_default_action(AnKey, IA_DEFAULT, "apl_upstile", NULL);
	    break;
	case XK_downshoe:
	    run_default_action(AnKey, IA_DEFAULT, "apl_downshoe", NULL);
	    break;
	case XK_rightshoe:
	    run_default_action(AnKey, IA_DEFAULT, "apl_rightshoe", NULL);
	    break;
	case XK_leftshoe:
	    run_default_action(AnKey, IA_DEFAULT, "apl_leftshoe", NULL);
	    break;
	case XK_lefttack:
	    run_default_action(AnKey, IA_DEFAULT, "apl_lefttack", NULL);
	    break;
	case XK_righttack:
	    run_default_action(AnKey, IA_DEFAULT, "apl_righttack", NULL);
	    break;

	default:
	    if (ks >= XK_F1 && ks <= XK_F24) {
		snprintf(buf, sizeof(buf), "%ld", ks - XK_F1 + 1);
		run_default_action(AnPF, IA_DEFAULT, buf, NULL);
	    } else {
		ucs4_t ucs4;

		ucs4 = keysym2ucs(ks);
		if (ucs4 != (ucs4_t)-1) {
		    default_key_UCharacter(ucs4, KT_STD, IA_DEFAULT, false);
		} else {
		    vtrace(TC_KEYMAP, " Default(): dropped (no mapping)\n");
		}
	    }
	    break;
	}
	break;

    case ButtonPress:
    case ButtonRelease:
	vtrace(TC_KEYMAP, " Default(): dropped (no action configured)\n");
	break;
    default:
	vtrace(TC_KEYMAP, " Default(): dropped (unknown event type)\n");
	break;
    }
}

/*
 * Set or clear a temporary keymap.
 *
 *   TemporaryKeymap(x)		toggle keymap "x" (add "x" to the keymap, or if
 *				"x" was already added, remove it)
 *   TemporaryKeymap()		removes the previous keymap, if any
 *   TemporaryKeymap(None)	removes the previous keymap, if any
 */
static bool
Keymap_action(ia_t ia, unsigned argc, const char **argv)
{
    action_debug(AnKeymap, ia, argc, argv);
    if (check_argc(AnKeymap, argc, 0, 1) < 0) {
	return false;
    }

    reset_idle_timer();

    if (argc == 0 || !strcmp(argv[0], KwNone)) {
	temporary_keymap(NULL);
	return true;
    }

    if (!temporary_keymap(argv[0])) {
	popup_an_error(AnKeymap "(): Can't find %s %s", ResKeymap, argv[0]);
	return false;
    }
    return true;
}

/**
 * X keyboard module registration.
 */
void
xkybd_register(void)
{
    static action_table_t xkybd_actions[] = {
	{ AnAltCursor,		AltCursor_action,	ACTION_KE },
	{ AnKeymap,		Keymap_action,		ACTION_KE },
	{ AnTemporaryKeymap,	Keymap_action,		ACTION_KE }
    };

    /* Register the actions. */
    register_actions(xkybd_actions, array_count(xkybd_actions));
}
