/*
 * Copyright (c) 1996-2026 Paul Mattes.
 * Copyright (c) 1995, Dick Altenbern.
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
 *     * Neither the names of Paul Mattes, Dick Altenbern nor their
 *       contributors may be used to endorse or promote products derived
 *       from this software without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY PAUL MATTES AND DICK ALTENBERN "AS IS"
 * AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO,
 * THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
 * PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL PAUL MATTES OR DICK ALTENBERN
 * BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY,
 * OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT
 * OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR
 * BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY,
 * WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE
 * OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE,
 * EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */

/*
 *	dialog.c
 *		Common code for nontrival dialog boxes.
 */

#include "globals.h"

#include <X11/StringDefs.h>
#include <X11/Xaw/Toggle.h>
#include <X11/Xaw/Command.h>
#include <X11/Xaw/Form.h>
#include <X11/Shell.h>
#include <X11/Xatom.h>
#include <X11/IntrinsicP.h>
#include <X11/Xaw/AsciiText.h>
#include <X11/Xaw/TextSrc.h>
#include <X11/Xaw/TextSink.h>
#include <X11/Xaw/AsciiSrc.h>
#include <X11/Xaw/AsciiSink.h>
#include <assert.h>
#include <errno.h>

#include "appres.h"
#include "dialog.h"
#include "ft_cut.h"
#include "ft_dft.h"
#include "ft.h"
#include "host.h"
#include "kybd.h"
#include "objects.h"
#include "popups.h"
#include "telnet.h"
#include "task.h"
#include "trace.h"
#include "utils.h"
#include "xglobals.h"
#include "xmenubar.h"
#include "xscreen.h"
#include "xselect.h"

/* Sensitivity record. */
typedef struct sr {
    llist_t link;
    Widget w;
    bool *bvar1;
    bool bval1;
    bool *bvar2;
    bool bval2;
    bool *bvar3;
    bool bval3;
    bool is_value;
    bool has_focus;
} sr_t;

/* Dialog context. */
struct dctx {
    struct dctx *next;		/* linkage */
    Widget shell;		/* client shell */
    llist_t srp_list;		/* sr_t list */
    Widget focus_widget;	/* widget to give focus to */
};

/* Globals. */
text_t t_numeric = T_NUMERIC;
text_t t_hostfile = T_HOSTFILE;
text_t t_unixfile = T_UNIXFILE;
text_t t_command = T_COMMAND;

bool s_true = true;
bool s_false = false;

/* Statics. */
static dctx_t dctx_list = NULL;
static void focus_next_prev(dctx_t dctx, sr_t *s, wl_t direction);

#define NS 5
static struct {
    Atom atom;
    char *buffer;
    Time time;
} own_sel[NS];

/* Support functions for dialogs. */

/**
 * @brief Destroy the dialog context for a dialog.
 *
 * @param[in] w			Shell widget being destroyed
 * @param[in,out] client_data	Head of sr_t list, cleared on return
 * @param[in] call_data		Unused
 */
static void
dialog_destroy_callback(Widget w, XtPointer client_data, XtPointer call_data _is_unused)
{
    dctx_t *dctxp = (dctx_t *)client_data;

    if (*dctxp == NULL) {
	return;
    }

    /* Free the sensitivity records. */
    while (!llist_isempty(&(*dctxp)->srp_list)) {
	sr_t *s = (sr_t *)(*dctxp)->srp_list.next;
	llist_unlink(&s->link);
	XtFree((XtPointer)s);
    }

    /* Take the dctx out of the list and free it. */
    dctx_t prev = NULL;
    for (dctx_t dctx = dctx_list; dctx != NULL; dctx = dctx->next) {
	if (dctx == *dctxp) {
	    if (prev != NULL) {
		prev->next = dctx->next;
	    } else {
		dctx_list = dctx->next;
	    }
	    XtFree((XtPointer)dctx);
	    *dctxp = NULL;
	    break;
	}
    }
}

/**
 * @brief Allocate dialog context.
 *
 * @param[in] shell	Widget to trigger cleanup when destroyed
 * @param[in] focus	Subtree widget to receive keyboard focus
 * @param[out] dctxp	Returned context
 */
void
dialog_alloc(Widget shell, Widget focus, dctx_t *dctxp)
{
    *dctxp = (dctx_t)XtCalloc(1, sizeof(struct dctx));
    (*dctxp)->shell = shell;
    llist_init(&(*dctxp)->srp_list);
    (*dctxp)->focus_widget = focus;
    (*dctxp)->next = dctx_list;
    dctx_list = *dctxp;

    XtAddCallback(shell, XtNdestroyCallback, dialog_destroy_callback, dctxp);
}

/* Match one dimension of two widgets. */
void
dialog_match_dimension(Widget w1, Widget w2, const char *n)
{
    Dimension h1, h2;
    Dimension b1, b2;

    XtVaGetValues(w1, n, &h1, XtNborderWidth, &b1, NULL);
    XtVaGetValues(w2, n, &h2, XtNborderWidth, &b2, NULL);
    h1 += 2 * b1;
    h2 += 2 * b2;
    if (h1 > h2) {
	XtVaSetValues(w2, n, h1 - (2 * b2), NULL);
    } else if (h2 > h1) {
	XtVaSetValues(w1, n, h2 - (2 * b1), NULL);
    }
}

/* Apply a bitmap to a widget. */
void
dialog_apply_bitmap(Widget w, Pixmap p)
{
    Dimension d1;

    XtVaGetValues(w, XtNheight, &d1, NULL);
    if (d1 < rescale(10)) {
	XtVaSetValues(w, XtNheight, rescale(10), NULL);
    }
    XtVaSetValues(w, XtNleftBitmap, p, NULL);
}

/* Flip a multi-valued toggle. */
void
dialog_flip_toggles(struct toggle_list *toggle_list, Widget w)
{
    int i;

    /* Flip the widget w to on, and the rest to off. */
    for (i = 0; toggle_list->widgets[i] != NULL; i++) {
	/* Process each widget in the list */
	dialog_mark_toggle(*(toggle_list->widgets+i),
		(*(toggle_list->widgets+i) == w) ? diamond : no_diamond);
    }
}

/*
 * Callback for text source changes.  Edits the text to ensure it meets the
 * specified criteria.
 */
void
dialog_text_callback(Widget w, XtPointer client_data,
	XtPointer call_data _is_unused)
{
    XawTextBlock b;		/* firstPos, length, ptr, format */
    static XawTextBlock nullb = { 0, 0, NULL };
    XawTextPosition pos = 0;
    int i;
    text_t t = *(text_t *)client_data;
    static bool called_back = false;

    if (called_back) {
	return;
    }

    called_back = true;

    while (1) {
	bool replaced = false;

	XawTextSourceRead(w, pos, &b, 1024);
	if (b.length <= 0) {
	    break;
	}
	nullb.format = b.format;
	for (i = 0; i < b.length; i++) {
	    bool bad = false;
	    char c = *(b.ptr + i);

	    switch (t) {
	    case T_NUMERIC:
		/* Only numbers. */
		bad = !isdigit((unsigned char)c);
		break;
	    case T_HOSTFILE:
		/*
		 * Only printing characters and spaces; no
		 * leading or trailing blanks.
		 */
		bad = !isprint((unsigned char)c) || (!pos && !i && c == ' ');
		break;
	    case T_UNIXFILE:
		/* Only printing characters. */
		bad = !isprint((unsigned char)c);
		break;
	    case T_COMMAND:
		/* Only printing characters. */
		bad = !isprint((unsigned char)c);
		break;
	    default:
		/* Only printing characters, no spaces. */
		bad = !isgraph((unsigned char)c);
		break;
	    }
	    if (bad) {
		XawTextSourceReplace(w, pos + i, pos + i + 1, &nullb);
		pos = 0;
		replaced = true;
		break;
	    }
	}
	if (replaced) {
	    continue; /* rescan the same block */
	}
	pos += b.length;
	if (b.length < 1024) {
	    break;
	}
    }
    called_back = false;
}

/* Register widget sensitivity, based on zero to three bools. */
void
dialog_register_sensitivity(dctx_t dctx, Widget w,
	bool *bvar1, bool bval1, bool *bvar2,
	bool bval2, bool *bvar3, bool bval3)
{
    sr_t *s;
    bool f;

    /* Allocate a record. */
    s = (sr_t *)XtMalloc(sizeof(sr_t));
    s->w = w;
    s->bvar1 = bvar1;
    s->bval1 = bval1;
    s->bvar2 = bvar2;
    s->bval2 = bval2;
    s->bvar3 = bvar3;
    s->bval3 = bval3;
    s->is_value = !strcmp(XtName(w), "value");
    s->has_focus = false;

    /* Append it to the chain. */
    llist_init(&s->link);
    LLIST_APPEND(&s->link, dctx->srp_list);

    /* Set up the initial widget sensitivity. */
    if (bvar1 == NULL) {
	f = true;
    } else {
	f = (*bvar1 == bval1);
	if (bvar2 != NULL) {
	    f &= (*bvar2 == bval2);
	}
	if (bvar3 != NULL) {
	    f &= (*bvar3 == bval3);
	}
    }
    XtVaSetValues(w, XtNsensitive, f, NULL);
}

/* Scan the list of registered widgets for a sensitivity change. */
void
dialog_check_sensitivity(dctx_t dctx, bool *bvar)
{
    sr_t *s;

    FOREACH_LLIST(&dctx->srp_list, s, sr_t *) {
	if (s->bvar1 == bvar || s->bvar2 == bvar || s->bvar3 == bvar) {
	    bool f;

	    f = (s->bvar1 != NULL && (*s->bvar1 == s->bval1));
	    if (s->bvar2 != NULL) {
		f &= (*s->bvar2 == s->bval2);
	    }
	    if (s->bvar3 != NULL) {
		f &= (*s->bvar3 == s->bval3);
	    }
	    XtVaSetValues(s->w, XtNsensitive, f, NULL);

	    /* If it is now insensitive, move the focus. */
	    if (!f && s->is_value && s->has_focus) {
		focus_next_prev(dctx, s, WL_FORWARD);
	    }
	}
    } FOREACH_LLIST_END(&dctx->srp_list, s, sr_t *);
}

/**
 * @brief Move the input focus to the next or previous sensitive value field.
 *
 * @param[in] dctx	Dialog context
 * @param[in] s		Sensitivity record
 * @param[in] direction	Search direction
 */
static void
focus_next_prev(dctx_t dctx, sr_t *s, wl_t direction)
{
    /* Defocus this widget. */
    s->has_focus = false;
    XawTextDisplayCaret(s->w, False);

    /* Search forward or backward, wrapping. */
    sr_t *t;
    bool found = false;
    WALK_LLIST_FROM(&dctx->srp_list, s, t, sr_t *, direction) {
	if (t->is_value) {
	    bool sen;

	    XtVaGetValues(t->w, XtNsensitive, &sen, NULL);
	    if (sen) {
		found = true;
		break;
	    }
	}
    } WALK_LLIST_FROM_END(&dctx->srp_list, s, t, sr_t *, direction);

    /* Move the focus. */
    if (found) {
	t->has_focus = true;
	XawTextDisplayCaret(t->w, true);
	if (dctx->focus_widget) {
	    XtSetKeyboardFocus(dctx->focus_widget, t->w);
	}
    }
}

/* Mark a toggle. */
void
dialog_mark_toggle(Widget w, Pixmap p)
{
    XtVaSetValues(w, XtNleftBitmap, p, NULL);
}

/* Dialog action procedures. */

/* Selection loss callback. */
static void
dialog_lose_sel(Widget w, Atom *selection)
{
    char *a;
    int i;

    a = XGetAtomName(display, *selection);
    vctrace(TC_UI, "dialog lose_sel %s\n", a);
    XFree(a);
    for (i = 0; i < NS; i++) {
	if (own_sel[i].atom != None && own_sel[i].atom == *selection) {
	    own_sel[i].atom = None;
	    XtFree(own_sel[i].buffer);
	    own_sel[i].buffer = NULL;
	    break;
	}
    }
}

/* Selection conversion callback. */
static Boolean
dialog_convert_sel(Widget w, Atom *selection, Atom *target, Atom *type,
	XtPointer *value, unsigned long *length, int *format)
{
    int i;

    /* Find the right selection. */
    for (i = 0; i < NS; i++) {
	if (own_sel[i].atom == *selection) {
	    break;
	}
    }
    if (i >= NS) {      /* not my selection */
	return False;
    }

    return common_convert_sel(w, selection, target, type, value, length,
	    format, own_sel[i].buffer, own_sel[i].time);
}

static void
dialog_own_sels(Widget w, Time t, String *parms, Cardinal *num_parms,
	XawTextBlock *block)
{
    Cardinal i;
    int j;
    char *a;

    for (i = 0; i < *num_parms; i++) {
	Atom sel;
	bool already_own = false;

	if ((sel = XInternAtom(display, parms[i], false)) == None) {
	    continue;
	}

	/* Check if we already own it. */
	for (j = 0; j < NS; j++) {
	    if (own_sel[j].atom == sel) {
		already_own = true;
		break;
	    }
	}

	/* Find a slot for it. */
	if (!already_own) {
	    for (j = 0; j < NS; j++) {
		if (own_sel[j].atom == None) {
		    break;
		}
	    }
	    if (j >= NS) {
		continue;
	    }
	}

	if (XtOwnSelection(w, sel, t, dialog_convert_sel, dialog_lose_sel,
		    NULL)) {
	    if (!already_own) {
		own_sel[j].atom = sel;
	    }
	    Replace(own_sel[j].buffer, XtMalloc(block->length + 1));
	    memcpy(own_sel[j].buffer, block->ptr, block->length);
	    own_sel[j].buffer[block->length] = '\0';
	    own_sel[j].time = t;
	    a = XGetAtomName(display, sel);
	    vctrace(TC_UI, "dialog own_sel %s %lu\n", a, (unsigned long)t);
	    XFree(a);
	} else {
	    a = XGetAtomName(display, sel);
	    vctrace(TC_UI, "Could not get selection %s\n", a);
	    XFree(a);
	    if (already_own) {
		XtFree(own_sel[j].buffer);
		own_sel[j].buffer = NULL;
		own_sel[j].atom = None;
	    }
	}
    }
}

/* Copy the selected text to the specified selections. */
void
PA_dialog_copy_xaction(Widget w, XEvent *event, String *parms,
	Cardinal *num_parms)
{
    XawTextPosition begin = -1, end = -1;
    Widget textSource;
    XawTextBlock block;

    if (*num_parms == 0) {
	/* No selections specified. */
	return;
    }

    XawTextGetSelectionPos(w, &begin, &end);
    if (begin == end) {
	return;
    }
    textSource = XawTextGetSource(w);
    XawTextSourceRead(textSource, begin, &block, (int)(end - begin));
    dialog_own_sels(w, event->xbutton.time, parms, num_parms, &block);
}

/**
 * @brief Find the dctx for a given widget.
 *
 * @param[in] w	Widget
 *
 * @returns dctx or NULL
 */
static dctx_t
find_dctx_for_widget(Widget w)
{
    /* Find the shell Widget. */
    while (XtClass(w) != transientShellWidgetClass) {
	w = XtParent(w);
	if (w == NULL) {
	    xs_warning("Can't find shell for widget");
	    return NULL;
	}
    }

    /* Find the dctx. */
    dctx_t dctx;
    for (dctx = dctx_list; dctx != NULL; dctx = dctx->next) {
	if (dctx->shell == w) {
	    break;
	}
    }
    if (dctx == NULL) {
	xs_warning("Can't find dctx for shell");
    }

    return dctx;
}

/**
 * @brief Common logic for PA_dialog_{next,prev}().
 *
 * @param[in] w		Widget in question
 * @param[in] direction	Search direction
 */
static void
dialog_next_prev(Widget w, wl_t direction)
{
    dctx_t dctx = find_dctx_for_widget(w);
    if (dctx == NULL) {
	return;
    }

    /* Go to the next or previous widget. */
    sr_t *s;
    FOREACH_LLIST(&dctx->srp_list, s, sr_t *) {
	if (s->w == w) {
	    focus_next_prev(dctx, s, direction);
	    return;
	}
    } FOREACH_LLIST_END(&dctx->srp_list, s, sr_t *);
}

/* Proceed to the next input field. */
void
PA_dialog_next_xaction(Widget w, XEvent *event _is_unused,
	String *parms _is_unused, Cardinal *num_parms _is_unused)
{
    dialog_next_prev(w, WL_FORWARD);
}

/**
 * @brief Move to the previous input field.
 *
 * @param[in] w		Widget that received the event
 * @param[in] event	Unused
 * @param[in] parms	Unused
 * @param[in] num_parms	Unused
 */
void
PA_dialog_previous_xaction(Widget w, XEvent *event _is_unused,
	String *parms _is_unused, Cardinal *num_parms _is_unused)
{
    dialog_next_prev(w, WL_BACKWARD);
}

/* Set keyboard focus to an input field. */
void
PA_dialog_focus_xaction(Widget w, XEvent *event _is_unused,
	String *parms _is_unused, Cardinal *num_parms _is_unused)
{
    dctx_t dctx = find_dctx_for_widget(w);
    if (dctx == NULL) {
	return;
    }

    /* Remove the focus from the widget that has it now. */
    sr_t *s;
    FOREACH_LLIST(&dctx->srp_list, s, sr_t *) {
	if (s->has_focus) {
	    if (s->w == w) {
		return;
	    }
	    s->has_focus = false;
	    XawTextDisplayCaret(s->w, False);
	    break;
	}
    } FOREACH_LLIST_END(&dctx->srp_list, s, sr_t *);

    /* Find this object. */
    bool found = false;
    FOREACH_LLIST(&dctx->srp_list, s, sr_t *) {
	if (s->w == w) {
	    found = true;
	    break;
	}
    } FOREACH_LLIST_END(&dctx->srp_list, s, sr_t *);
    if (!found) {
	return;
    }

    /* Give it the focus. */
    s->has_focus = true;
    XawTextDisplayCaret(w, True);
    if (dctx->focus_widget) {
	XtSetKeyboardFocus(dctx->focus_widget, w);
    }
}

/* Save/Restore. */

/* Change record for one widget. */
typedef struct {
    char *text;
    XawTextPosition insertion_point;
    bool has_focus;
} change_t;

/* Saved state. */
struct dstate {
    Cardinal num_children;
    change_t changes[];
};

/**
 * @brief Save the state of a dialog.
 *
 * @param[in] dctx	Dialog context
 *
 * @returns save/restore state.
 */
dstate_t
save_dstate(dctx_t dctx)
{
    if (dctx->focus_widget == NULL) {
	return NULL;
    }

    CompositeWidget cw = (CompositeWidget)dctx->focus_widget;
    dstate_t ret = (dstate_t)XtCalloc(1, sizeof(struct dstate) + (cw->composite.num_children * sizeof(change_t)));
    ret->num_children = cw->composite.num_children;
    change_t *first_value = NULL;
    bool found_focus = false;
    for (Cardinal i = 0; i < cw->composite.num_children; i++) {
        Widget child = cw->composite.children[i];
	change_t *change = &ret->changes[i];

	sr_t *s;
	FOREACH_LLIST(&dctx->srp_list, s, sr_t *) {
	    if (s->w == child) {
		if (s->is_value) {
		    if (first_value == NULL) {
			first_value = change;
		    }

		    String text = NULL;
		    XtVaGetValues(child, XtNstring, &text, NULL);
		    if (text != NULL) {
			change->text = XtNewString(text);
		    } else {
			change->text = XtNewString("");
		    }
		    change->insertion_point = XawTextGetInsertionPoint(child);
		}
		if ((change->has_focus = s->has_focus)) {
		    found_focus = true;
		}
		break;
	    }
	} FOREACH_LLIST_END(&dctx->srp_list, s, sr_t *);
    }

    /* If none of the values appear to have focus, set the first one. */
    if (first_value != NULL && !found_focus) {
	first_value->has_focus = true;
    }

    return ret;
}

/**
 * @brief Restore the state of a dialog.
 *
 * @param[in] dstate	Save/restore state
 * @param[in] dctx	Dialog context
 */
void
restore_dstate(dstate_t dstate, dctx_t dctx)
{
    if (dstate == NULL) {
	return;
    }

    /*
     * Paint the saved state onto the new widgets, which should be in the same
     * order as they were in the old widget.
     */
    CompositeWidget cw = (CompositeWidget)dctx->focus_widget;
    assert(dstate->num_children == cw->composite.num_children);
    for (Cardinal i = 0; i < cw->composite.num_children; i++) {
        Widget child = cw->composite.children[i];
	change_t *change = &dstate->changes[i];

	if (change->text != NULL) {
	    XtVaSetValues(child, XtNstring, change->text, NULL);
	    XawTextSetInsertionPoint(child, change->insertion_point);
	}
	if (change->has_focus) {
	    sr_t *s;
	    FOREACH_LLIST(&dctx->srp_list, s, sr_t *) {
		if (s->has_focus && s->w != child) {
		    XawTextDisplayCaret(s->w, False);
		    s->has_focus = false;
		}
		if (s->w == child) {
		    s->has_focus = True;
		}
	    } FOREACH_LLIST_END(&dctx->srp_list, s, sr_t *);
	    XawTextDisplayCaret(child, True);
	    XtSetKeyboardFocus(dctx->focus_widget, child);
	}
    }
}

/**
 * @brief Free dialog state.
 *
 * @param[in] dstate	Save/restore state
 */
void
free_dstate(dstate_t dstate)
{
    /* Free the text strings. */
    for (Cardinal i = 0; i < dstate->num_children; i++) {
	if (dstate->changes[i].text != NULL) {
	    XtFree(dstate->changes[i].text);
	}
    }

    /* Free the rest of the state. */
    XtFree((XtPointer)dstate);
}
