/*
 * Copyright (c) 1993-2026 Paul Mattes.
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
 *	menubar.c
 *		This module handles the menu bar.
 */

#include "globals.h"
#include "xglobals.h"

#include <assert.h>
#include <X11/StringDefs.h>
#include <X11/Xaw/Command.h>
#include <X11/Xaw/MenuButton.h>
#include <X11/Xaw/Dialog.h>
#include "Husk.h"
#include "CmplxMenu.h"
#include "CmeBSB.h"
#include "CmeLine.h"

#include "appres.h"
#include "objects.h"
#include "resources.h"

#include "actions.h"
#include "about.h"
#include "codepage.h"
#include "ctlrc.h"
#include "ft_private.h"
#include "ft_gui.h"
#include "host.h"
#include "idle_gui.h"
#include "keymap.h"
#include "kybd.h"
#include "menubar.h"
#include "model.h"
#include "names.h"
#include "popups.h"
#include "print_screen.h"
#include "print_window.h"
#include "pr3287_session.h"
#include "printer_gui.h"
#include "scale.h"
#include "stmenu.h"
#include "task.h"
#include "telnet.h"
#include "toggles.h"
#include "txa.h"
#include "unicodec.h"
#include "utils.h"
#include "xaa.h"
#include "xappres.h"
#include "xactions.h"
#include "xkeypad.h"
#include "xkybd.h"
#include "xft_gui.h"
#include "xio.h"
#include "xmenubar.h"
#include "xpopups.h"
#include "xsave.h"
#include "xscreen.h"

/* Menu names. */
#define WCP(a, b)	a "." b

#define nMENUBAR	"menuBarContainer"

#define mFILE		"fileMenu"
#define nABOUT		"aboutOption"
#define mABOUT		"aboutMenu"
#define nHELP		"helpOption"
#define nFT		"ftOption"
#define pFT		WCP(mFILE, nFT)
#define nPRINTER	"printerOption"
#define pPRINTER	WCP(mFILE, nPRINTER)
#define mPRINTER	"printerMenu"
#define nASSOC		"assocButton"
#define pASSOC		WCP(mPRINTER, nASSOC)
#define nLU		"luButton"
#define pLU		WCP(mPRINTER, nLU)
#define nPRINTER_OFF	"printerOffButton"
#define pPRINTER_OFF	WCP(mPRINTER, nPRINTER_OFF)
#define nSAVE_INPUT	"saveInputOption"
#define pSAVE_INPUT	WCP(mFILE, nSAVE_INPUT)
#define nRESTORE_INPUT	"restoreInputOption"
#define pRESTORE_INPUT	WCP(mFILE, nRESTORE_INPUT)
#define nREENABLE	"reenableKeyboardOption"
#define pREENABLE	WCP(mFILE, nREENABLE)
#define nSCRIPT_ABORT	"abortScriptOption"
#define pSCRIPT_ABORT	WCP(mFILE, nSCRIPT_ABORT)
#define nDISCONNECT	"disconnectOption"
#define pDISCONNECT	WCP(mFILE, nDISCONNECT)
#define nEXIT		"exitOption"
#define pEXIT		WCP(mFILE, nEXIT)
#define mEXIT		"exitMenu"

#define mOPTIONS	"optionsMenu"
#define mTOGGLES	"togglesMenu"
#define nTOGGLES	"togglesOption"
#define nKEYPAD_TOGGLE	"keypadOption"
#define pKEYPAD_TOGGLE	WCP(mTOGGLES, nKEYPAD_TOGGLE)
#define nM3278		"m3278Option"
#define pM3278		WCP(mTOGGLES, nM3278)
#define nM3279		"m3279Option"
#define pM3279		WCP(mTOGGLES, nM3279)
#define nMODELS		"modelsOption"
#define pMODELS		WCP(mOPTIONS, nMODELS)
#define mMODELS		"modelsMenu"
#define nMODEL2		"model2Option"
#define pMODEL2		WCP(mMODELS, nMODEL2)
#define nMODEL3		"model3Option"
#define pMODEL3		WCP(mMODELS, nMODEL3)
#define nMODEL4		"model4Option"
#define pMODEL4		WCP(mMODELS, nMODEL4)
#define nMODEL5		"model5Option"
#define pMODEL5		WCP(mMODELS, nMODEL5)
#define nOVERSIZE	"oversizeOption"
#define pOVERSIZE	WCP(mMODELS, nOVERSIZE)
#define nSNAP		"snapOption"
#define pSNAP		WCP(mOPTIONS, nSNAP)
#define nSCALE		"scaleOption"
#define mSCALE		"scaleMenu"
#define nSCALE100	"scale100Option"
#define pSCALE100	WCP(mSCALE, nSCALE100)
#define nSCALE125	"scale125Option"
#define pSCALE125	WCP(mSCALE, nSCALE125)
#define nSCALE150	"scale150Option"
#define pSCALE150	WCP(mSCALE, nSCALE150)
#define nSCALE200	"scale200Option"
#define pSCALE200	WCP(mSCALE, nSCALE200)
#define nSCALE250	"scale250Option"
#define pSCALE250	WCP(mSCALE, nSCALE250)
#define nSCALE_OTHER	"scaleOtherOption"
#define nSCHEME		"colorsOption"
#define pSCHEME		WCP(mOPTIONS, nSCHEME)
#define mSCHEME		"colorsMenu"
#define mCODEPAGE	"codepageMenu"
#define nCODEPAGE	"codepageOption"
#define pCODEPAGE	WCP(mOPTIONS, nCODEPAGE)
#define nRETRY		"retryOption"
#define pRETRY		WCP(mTOGGLES, nRETRY)
#define nRECONNECT	"reconnectOption"
#define pRECONNECT	WCP(mTOGGLES, nRECONNECT)
#define nFULLSCREEN	"fullscreenOption"
#define pFULLSCREEN	WCP(mTOGGLES, nFULLSCREEN)
#define nLINEMODE	"lineModeOption"
#define pLINEMODE	WCP(mTOGGLES, nLINEMODE)
#define nCHARMODE	"characterModeOption"
#define pCHARMODE	WCP(mTOGGLES, nCHARMODE)
#define nEXTENDED	"extendedDsOption"
#define pEXTENDED	WCP(mTOGGLES, nEXTENDED)
#define mFONTS		"fontsMenu"
#define nFONTS		"fontsOption"
#define pFONTS		WCP(mOPTIONS, nFONTS)
#define nIDLE		"idleCommandOption"
#define pIDLE		WCP(mOPTIONS, nIDLE)

#define nCONNECT	"connectMenuButton"
#define mHOST		"hostMenu"
#define mRECENT		"recentMenu"

#define mMACROS		"macrosMenu"
#define nMACROS		"macrosMenuButton"

#define nSPACE		"space"
#define nTITLESPACE	"titleSspace"

#define nLOCKED		"lockedIcon"
#define nUNLOCKED	"unlockedIcon"
#define nUNVERIFIED	"unverifiedIcon"

#define nKEYPAD		"keypadButton"

#define dSAVE		"SaveOptions"
#define dCONNECT	"Connect"
#define dOVERSIZE	"Oversize"
#define dSCALE		"Scale"
#define dFONT		"Font"
#define dKEYMAP		"Keymap"

/* Menu names. */
static const char *menu_names[] = {
    mFILE, mABOUT, mPRINTER, mEXIT, mOPTIONS, mTOGGLES, mMODELS, mSCALE,
    mSCHEME, mCODEPAGE, mFONTS, mHOST, mRECENT, mMACROS
};

/* Dialogs. */
static void do_save_options(Widget w _is_unused, XtPointer client_data _is_unused, XtPointer call_data _is_unused);
static void do_connect_popup(Widget w _is_unused, XtPointer client_data _is_unused, XtPointer call_data _is_unused);
static void do_oversize_popup(Widget w _is_unused, XtPointer client_data _is_unused, XtPointer call_data _is_unused);
static void do_ascale_popup(Widget w _is_unused, XtPointer client_data _is_unused, XtPointer call_data _is_unused);
static void do_otherfont(Widget w _is_unused, XtPointer userdata _is_unused, XtPointer calldata _is_unused);
static void do_keymap(Widget w _is_unused, XtPointer userdata _is_unused, XtPointer calldata _is_unused);
struct {
    const char *name;
    XtCallbackProc invoke;
    fctx_t fctx;
} dialogs[] = {
    { dSAVE, do_save_options },
    { dCONNECT, do_connect_popup },
    { dOVERSIZE, do_oversize_popup },
    { dSCALE, do_ascale_popup },
    { dFONT, do_otherfont },
    { dKEYMAP, do_keymap },
};

/* Menu widgets associated with toggles. */
toggle_widget_t toggle_widget[N_TOGGLES];

static struct scheme {
    char *label;
    char **parents;
    char *scheme;
    struct scheme *next;
} *schemes, *last_scheme;
static int scheme_count;
static Widget *scheme_widgets;
static Pixel fm_background = 0;
static Dimension fm_borderWidth;
static Pixel fm_borderColor;
static Dimension fm_leftMargin;
static Dimension fm_rightMargin;
static bool snap_enabled = true;
static bool keypad_sensitive = true;
static struct codepage {
    char **parents;
    char *label;
    char *codepage;
    struct codepage *next;
} *codepages, *last_codepage;
static int codepage_count;
static Widget *codepage_widgets;
static struct host_list {
    char *name;
    struct host_list *next;
} *host_list;
static bool menu_popup_from_ctrl_click = false;

static char *last_ascale_value = NULL;

static void scheme_init(void);
static void codepages_init(void);
static void options_menu_init(bool regen, Position x, Position y);
static void keypad_button_init(Position x, Position y);
static void tls_icon_init(Position x, Position y);
static void connect_menu_init(bool regen, Position x, Position y);
static void macros_menu_init(bool regen, Position x, Position y);
static void file_menu_init(bool regen, Dimension x, Dimension y);
static void Bye(Widget w, XtPointer client_data, XtPointer call_data);
static void menubar_in3270(bool in3270);
static void menubar_linemode(bool in_linemode);
static void menubar_connect(bool ignored);
static void menubar_printer(bool printer_on);
static void menubar_remodel(bool ignored _is_unused);
static void menubar_codepage(bool ignored _is_unused);
static void menubar_keyboard_disable(bool ignored _is_unused);
static void screensave_option(Widget w, XtPointer client_data, XtPointer call_data);

#define NO_BANG(s)	(((s)[0] == '!')? (s) + 1: (s))

#include "dot.bm"
#include "dot15.bm"
#include "dot20.bm"

#include "no_dot.bm"
#include "no_dot15.bm"
#include "no_dot20.bm"

#include "arrow.bm"
#include "arrow15.bm"
#include "arrow20.bm"

#include "diamond.bm"
#include "diamond15.bm"
#include "diamond20.bm"

#include "no_diamond.bm"
#include "no_diamond15.bm"
#include "no_diamond20.bm"

#include "ky.bm"
#include "ky15.bm"
#include "ky20.bm"

#include "locked.bm"
#include "locked15.bm"
#include "locked20.bm"

#include "unlocked.bm"
#include "unlocked15.bm"
#include "unlocked20.bm"

#include "null.bm"

/*
 * Menu Bar
 */

static Widget	menu_parent;
static bool  	menubar_buttons;

static struct menu_hier *font_menu_root = NULL;

static int scaled_locked_width;
static int scaled_locked_height;
static int scaled_unlocked_width;
static int scaled_unlocked_height;
static unsigned char *scaled_locked_bits;
static unsigned char *scaled_unlocked_bits;

static int scaled_dot_width;
static int scaled_dot_height;
static int scaled_no_dot_width;
static int scaled_no_dot_height;
static unsigned char *scaled_dot_bits;
static unsigned char *scaled_no_dot_bits;

static int scaled_diamond_width;
static int scaled_diamond_height;
static int scaled_no_diamond_width;
static int scaled_no_diamond_height;
static unsigned char *scaled_diamond_bits;
static unsigned char *scaled_no_diamond_bits;

static int scaled_ky_width;
static int scaled_ky_height;
static unsigned char *scaled_ky_bits;

static int scaled_arrow_width;
static int scaled_arrow_height;
static unsigned char *scaled_arrow_bits;

static Pixmap   arrow;
Pixmap	dot;
Pixmap	no_dot;
Pixmap	diamond;
Pixmap	no_diamond;
Pixmap	null;

static int	n_bye;

static bool	toggle_init(Widget, int, const char *, const char *, bool *);

#define TOP_MARGIN	rescale(3)
#define BOTTOM_MARGIN	rescale(3)
#define LEFT_MARGIN	rescale(3)
#define KEY_HEIGHT	rescale(18)
#define KEY_WIDTH	rescale(70)
#define BORDER		rescale(1)
#define SPACING		rescale(3)

#define BUTTON_X(n)	(LEFT_MARGIN + (n)*(KEY_WIDTH + 2 * BORDER + SPACING))

#define MENU_BORDER	rescale(2)

#define KY_WIDTH	(scaled_ky_width + rescale(8))

#define	MENU_MIN_WIDTH	(LEFT_MARGIN + 3 * (KEY_WIDTH + 2 * BORDER + SPACING) + \
			 LEFT_MARGIN + KY_WIDTH + 2 * BORDER + SPACING + \
			 2 * MENU_BORDER)

/* Menu hierarchy structure. */
struct menu_hier {
    Widget menu_shell;		/* complexMenu widget */
    char *name;			/* my name (root name is NULL) */
    char *menu_name;		/* menu name */
    struct menu_hier *parent;	/* parent menu */
    struct menu_hier *child;	/* child menu */
    struct menu_hier *sibling;	/* sibling menu */
};

/*
 * Add an entry to a menu hierarchy.
 * Adds intermediate nodes as need, and returns the menu shell widget to
 * add the leaf entry to.
 */
static Widget
add_menu_hier(struct menu_hier *root, char **parents, ArgList args,
	Cardinal num_args)
{
    struct menu_hier *h = root;
    static int menu_num = 0;

    /* Search for a parent match, creating levels as needed. */
    while (parents && *parents) {
	struct menu_hier *child, *last_child = NULL;

	if (h->name != NULL && !strcmp(h->name, *parents)) {
	    break;
	}
	last_child = h->child;
	for (child = h->child; child != NULL; child = child->sibling) {
	    if (!strcmp(child->name, *parents)) {
		break;
	    }
	    last_child = child;
	}
	if (child != NULL) {
	    h = child;
	} else {
	    struct menu_hier *new_child;
	    char namebuf[64];
	    char *menu_name;
	    char *m;
	    int i;
	    Arg my_arglist[2];
	    ArgList merged_args;

	    new_child = (struct menu_hier *)XtCalloc(1,
		    sizeof(struct menu_hier));
	    new_child->name = *parents;
	    new_child->parent = h;
	    if (last_child != NULL) {
		last_child->sibling = new_child;
	    } else {
		h->child = new_child;
	    }
	    h = new_child;

	    /*
	     * Create a menu for the children of this new
	     * intermediate node.
	     */
	    sprintf(namebuf, "csMenu%d", menu_num++);
	    for (i = 0, m = namebuf + strlen(namebuf);
		 (*parents)[i] && ((size_t)(m - namebuf) < sizeof(namebuf));
		 i++) {
		if (isalnum((unsigned char)(*parents)[i])) {
		    *m++ = (*parents)[i];
		}
	    }
	    *m = '\0';
	    menu_name = XtNewString(namebuf);
	    h->menu_shell = XtVaCreatePopupShell(
		    menu_name, complexMenuWidgetClass,
		    h->parent->menu_shell,
		    NULL);

	    /*
	     * Add this item to its parent's menu, as a pullright.
	     */
	    XtSetArg(my_arglist[0], XtNrightBitmap, arrow);
	    XtSetArg(my_arglist[1], XtNmenuName, menu_name);
	    h->menu_name = menu_name;
	    merged_args = XtMergeArgLists(my_arglist, 2, args, num_args);
	    XtCreateManagedWidget(
		    h->name, cmeBSBObjectClass, h->parent->menu_shell,
		    merged_args, 2 + num_args);
	    XtFree((XtPointer)merged_args);
	}

	/* Go on to the next level. */
	parents++;
    }

    /* Add here. */
    return h->menu_shell;
}

static void
free_menu_hier(struct menu_hier *root)
{
    if (root->sibling) {
	free_menu_hier(root->sibling);
    }
    if (root->child) {
	free_menu_hier(root->child);
    }
    XtFree(root->menu_name);
    XtFree((char *)root);
}

/*
 * Compute the potential height of the menu bar.
 */
Dimension
menubar_qheight(Dimension container_width)
{
    if (!appres.interactive.menubar ||
	    (container_width < (unsigned) MENU_MIN_WIDTH)) {
	return 0;
    } else {
	return TOP_MARGIN + KEY_HEIGHT + 2 * BORDER + BOTTOM_MARGIN +
	    2 * MENU_BORDER;
    }
}

/**
 * @brief Compute the pathname of a widget.
 *
 * @param[in] w		Widget to interrogate
 * @returns Pathname
 */
const char *
widget_path(Widget w)
{
    Widget parent = XtParent(w);
    if (parent == NULL) {
	return XtName(w);
    } else {
	return txAsprintf("%s.%s", widget_path(parent), XtName(w));
    }
}

/**
 * @brief Find a widget by name under menu_parent.
 *
 * @param[in] path	Path relative to menu_parent
 * @returns Found widget or NULL
 */
static Widget
find_widget(const char *path)
{
    return menu_parent? XtNameToWidget(menu_parent, path): NULL;
}

/*
 * Initialize the menu bar.
 */
void
menubar_init(bool force_regen, Widget container, Dimension overall_width, Dimension current_width)
{
    static bool ever = false;
    bool mb_old;
    Dimension height;
    static int last_scale = -1;
    bool rescaling = false;

    if (!ever) {
	scheme_init();
	codepages_init();
	XtRegisterGrabAction(HandleMenu_xaction, True,
		(ButtonPressMask|ButtonReleaseMask),
		GrabModeAsync, GrabModeAsync);
    }

    rescaling = (last_scale > 0 && last_scale != rescale(100));
    last_scale = rescale(100);

    /* Set up the margins. */
    char *margin_resources = scale_margins(last_scale);
    XrmDatabase dd = XrmGetStringDatabase(margin_resources);
    XrmMergeDatabases(dd, &rdb);
    Free(margin_resources);

    /* Figure out which bitmaps to use. */
    if (rescale(locked_width) >= locked20_width) {
	scaled_locked_width = locked20_width;
	scaled_locked_height = locked20_height;
	scaled_locked_bits = locked20_bits;
	scaled_unlocked_width = unlocked20_width;
	scaled_unlocked_height = unlocked20_height;
	scaled_unlocked_bits = unlocked20_bits;
    } else if (rescale(locked_width) >= locked15_width) {
	scaled_locked_width = locked15_width;
	scaled_locked_height = locked15_height;
	scaled_locked_bits = locked15_bits;
	scaled_unlocked_width = unlocked15_width;
	scaled_unlocked_height = unlocked15_height;
	scaled_unlocked_bits = unlocked15_bits;
    } else {
	scaled_locked_width = locked_width;
	scaled_locked_height = locked_height;
	scaled_locked_bits = locked_bits;
	scaled_unlocked_width = unlocked_width;
	scaled_unlocked_height = unlocked_height;
	scaled_unlocked_bits = unlocked_bits;
    }

    if (rescale(dot_width) >= dot20_width) {
	scaled_dot_width = dot20_width;
	scaled_dot_height = dot20_height;
	scaled_dot_bits = dot20_bits;
	scaled_no_dot_width = no_dot20_width;
	scaled_no_dot_height = no_dot20_height;
	scaled_no_dot_bits = no_dot20_bits;
    } else if (rescale(dot_width) >= dot15_width) {
	scaled_dot_width = dot15_width;
	scaled_dot_height = dot15_height;
	scaled_dot_bits = dot15_bits;
	scaled_no_dot_width = no_dot15_width;
	scaled_no_dot_height = no_dot15_height;
	scaled_no_dot_bits = no_dot15_bits;
    } else {
	scaled_dot_width = dot_width;
	scaled_dot_height = dot_height;
	scaled_dot_bits = dot_bits;
	scaled_no_dot_width = no_dot_width;
	scaled_no_dot_height = no_dot_height;
	scaled_no_dot_bits = no_dot_bits;
    }

    if (rescale(diamond_width) >= diamond20_width) {
	scaled_diamond_width = diamond20_width;
	scaled_diamond_height = diamond20_height;
	scaled_diamond_bits = diamond20_bits;
	scaled_no_diamond_width = no_diamond20_width;
	scaled_no_diamond_height = no_diamond20_height;
	scaled_no_diamond_bits = no_diamond20_bits;
    } else if (rescale(diamond_width) >= diamond15_width) {
	scaled_diamond_width = diamond15_width;
	scaled_diamond_height = diamond15_height;
	scaled_diamond_bits = diamond15_bits;
	scaled_no_diamond_width = no_diamond15_width;
	scaled_no_diamond_height = no_diamond15_height;
	scaled_no_diamond_bits = no_diamond15_bits;
    } else {
	scaled_diamond_width = diamond_width;
	scaled_diamond_height = diamond_height;
	scaled_diamond_bits = diamond_bits;
	scaled_no_diamond_width = no_diamond_width;
	scaled_no_diamond_height = no_diamond_height;
	scaled_no_diamond_bits = no_diamond_bits;
    }

    if (rescale(ky_width) >= ky20_width) {
	scaled_ky_width = ky20_width;
	scaled_ky_height = ky20_height;
	scaled_ky_bits = ky20_bits;
    } else if (rescale(ky_width) >= ky15_width) {
	scaled_ky_width = ky15_width;
	scaled_ky_height = ky15_height;
	scaled_ky_bits = ky15_bits;
    } else {
	scaled_ky_width = ky_width;
	scaled_ky_height = ky_height;
	scaled_ky_bits = ky_bits;
    }

    if (rescale(arrow_width) >= arrow20_width) {
	scaled_arrow_width = arrow20_width;
	scaled_arrow_height = arrow20_height;
	scaled_arrow_bits = arrow20_bits;
    } else if (rescale(arrow_width) >= arrow15_width) {
	scaled_arrow_width = arrow15_width;
	scaled_arrow_height = arrow15_height;
	scaled_arrow_bits = arrow15_bits;
    } else {
	scaled_arrow_width = arrow_width;
	scaled_arrow_height = arrow_height;
	scaled_arrow_bits = arrow_bits;
    }

    if (rescaling) {
	XFreePixmap(display, dot);
	XFreePixmap(display, no_dot);
	XFreePixmap(display, arrow);
	XFreePixmap(display, diamond);
	XFreePixmap(display, no_diamond);
	XFreePixmap(display, null);
    }

    /* Create bitmaps. */
    if (rescaling || !ever) {
	dot = XCreateBitmapFromData(display, root_window,
		(char *)scaled_dot_bits, scaled_dot_width, scaled_dot_height);
	no_dot = XCreateBitmapFromData(display, root_window,
		(char *)scaled_no_dot_bits, scaled_no_dot_width,
		scaled_no_dot_height);
	arrow = XCreateBitmapFromData(display, root_window,
		(char *)scaled_arrow_bits, scaled_arrow_width,
		scaled_arrow_height);
	diamond = XCreateBitmapFromData(display, root_window,
		(char *)scaled_diamond_bits, scaled_diamond_width,
		scaled_diamond_height);
	no_diamond = XCreateBitmapFromData(display, root_window,
		(char *)scaled_no_diamond_bits, scaled_no_diamond_width,
		scaled_no_diamond_height);
	null = XCreateBitmapFromData(display, root_window,
		(char *)null_bits, null_width, null_height);
    }

    ever = true;

    height = menubar_qheight(current_width);
    mb_old = menubar_buttons;
    menubar_buttons = (height != 0);
    bool regen = force_regen || (mb_old != menubar_buttons);
    Widget menu_bar = XtNameToWidget(container, nMENUBAR);
    if (force_regen) {
	if (menu_bar != NULL) {
	    XtDestroyWidget(menu_bar);
	    if (menu_parent == menu_bar) {
		menu_parent = NULL;
	    }
	    menu_bar = NULL;
	}
	if (font_menu_root != NULL) {
	    font_menu_root->menu_shell = NULL;
	}
	for (unsigned int i = 0; i < array_count(menu_names); i++) {
	    Widget w = find_widget(menu_names[i]);
	    if (w != NULL) {
		XtDestroyWidget(w);
	    }
	}
	for (unsigned int i = 0; i < array_count(dialogs); i++) {
	    Widget w = find_dialog(dialogs[i].name);
	    if (w != NULL) {
		dstate_t dstate = NULL;
		bool popped_up = false;

		if (dialogs[i].fctx != NULL) {
		    if ((popped_up = form_popped_up(dialogs[i].fctx))) {
			/* Save the text and location of the form. */
			dstate = save_dstate(form_dctx(dialogs[i].fctx));
		    }
		}

		/* Destroy the form. */
		XtDestroyWidget(w);

		if (popped_up) {
		    /* Re-create the form. */
		    (*dialogs[i].invoke)(NULL, NULL, NULL);
		    w = find_dialog(dialogs[i].name);
		    if (w != NULL) {
			restore_dstate(dstate, form_dctx(dialogs[i].fctx));
		    }
		    free_dstate(dstate);
		}
	    }
	}
	memset(toggle_widget, 0, sizeof(toggle_widget));
	st_changed(ST_RESCALE, true);
	menu_parent = NULL;
    }

    if (menubar_buttons) {
	if (menu_bar == NULL) {
	    /* Create the menu bar. */
	    menu_bar = XtVaCreateManagedWidget(
		    nMENUBAR, huskWidgetClass, container,
		    XtNborderWidth, MENU_BORDER,
		    XtNwidth, overall_width - 2 * MENU_BORDER,
		    XtNheight, height - 2 * MENU_BORDER,
		    NULL);
	} else {
	    /* Resize and map the menu bar. */
	    XtVaSetValues(menu_bar,
		    XtNborderWidth, MENU_BORDER,
		    XtNwidth, overall_width - 2 * MENU_BORDER,
		    NULL);
	    XtMapWidget(menu_bar);
	}
	menu_parent = menu_bar;
    } else if (menu_bar != NULL) {
	/* Hide the menu bar. */
	XtUnmapWidget(menu_bar);
	menu_parent = container;
    } else {
	menu_parent = container;
    }

    /* "File..." menu */

    file_menu_init(regen, LEFT_MARGIN, TOP_MARGIN);

    /* "Options..." menu */

    bool file_menu_exists = (find_widget(mFILE) != NULL);
    options_menu_init(regen,
	    BUTTON_X(file_menu_exists),
	    TOP_MARGIN);

    /* "Connect..." menu */

    bool options_menu_exists = find_widget(mOPTIONS) != NULL;
    if (!appres.reconnect)
	connect_menu_init(regen,
		BUTTON_X(file_menu_exists + options_menu_exists),
		TOP_MARGIN);

    /* "Macros..." menu */

    macros_menu_init(regen,
	    BUTTON_X(file_menu_exists + options_menu_exists),
	    TOP_MARGIN);

    /* TLS icon */

    tls_icon_init(
	    (Position) (current_width - LEFT_MARGIN -
			(scaled_ky_width + rescale(8)) -
			4 * BORDER - 2 * MENU_BORDER - (scaled_locked_width + rescale(8))),
	    TOP_MARGIN);

    /* Keypad button */

    keypad_button_init(
	    (Position) (current_width - LEFT_MARGIN - (scaled_ky_width + rescale(8)) -
			    2 * BORDER - 2 * MENU_BORDER),
	    TOP_MARGIN);
}

/*
 * TLS status changed.
 */
static void
menubar_secure(bool ignored _is_unused)
{
    Widget locked_icon = find_widget(nLOCKED);
    Widget unlocked_icon = find_widget(nUNLOCKED);
    Widget unverified_icon = find_widget(nUNVERIFIED);
    if (locked_icon != NULL) {
	if (CONNECTED) {
	    if (net_secure_connection()) {
		XtUnmapWidget(unlocked_icon);
		if (net_secure_unverified()) {
		    XtMapWidget(unverified_icon);
		} else {
		    XtMapWidget(locked_icon);
		}
	    } else {
		XtUnmapWidget(locked_icon);
		XtUnmapWidget(unverified_icon);
		XtMapWidget(unlocked_icon);
	    }
	} else {
	    XtUnmapWidget(locked_icon);
	    XtUnmapWidget(unverified_icon);
	    XtUnmapWidget(unlocked_icon);
	}
    }
}

static void
menubar_fullscreen(bool ignored _is_unused)
{
    Widget b;
    if ((b = find_widget(pFULLSCREEN)) != NULL) {
	XtVaSetValues(b, XtNleftBitmap, fullscreen? dot: (Pixmap)NULL, NULL);
    }
}

/*
 * External entry points
 */

/*
 * Called when connected to or disconnected from a host.
 */
static void
menubar_connect(bool ignored _is_unused)
{
    /* Set the disconnect button sensitivity. */
    Widget b = find_widget(pDISCONNECT);
    if (b != NULL) {
	XtVaSetValues(b, XtNsensitive, PCONNECTED, NULL);
    }

    /* Set up the exit button, either with a pullright or a callback. */
    if ((b = find_widget(pEXIT)) != NULL) {
	if (PCONNECTED) {
	    /* Remove the immediate callback. */
	    if (n_bye) {
		XtRemoveCallback(b, XtNcallback, Bye, NULL);
		n_bye--;
	    }

	    /* Set pullright for extra confirmation. */
	    XtVaSetValues(b,
		    XtNrightBitmap, arrow,
		    XtNmenuName, mEXIT,
		    NULL);
	} else {
	    /* Install the immediate callback. */
	    if (!n_bye) {
		XtAddCallback(b, XtNcallback, Bye, NULL);
		n_bye++;
	    }

	    /* Remove the pullright. */
	    XtVaSetValues(b,
		    XtNrightBitmap, NULL,
		    XtNmenuName, NULL,
		    NULL);
	}
    }

    /* Set up the connect menu. */
    bool file_menu_exists = (find_widget(mFILE) != NULL);
    bool options_menu_exists = find_widget(mOPTIONS) != NULL;
    if (!appres.reconnect && find_widget(mHOST) != NULL) {
	Widget b;
	if (PCONNECTED && (b = find_widget(nCONNECT)) != NULL) {
	    XtUnmapWidget(b);
	} else {
	    connect_menu_init(true,
		    BUTTON_X(file_menu_exists + options_menu_exists),
		    TOP_MARGIN);
	    if (menubar_buttons) {
		XtMapWidget(find_widget(nCONNECT));
	    }
	}
    }

    /* Set up the macros menu. */
    macros_menu_init(true,
	    BUTTON_X(file_menu_exists + options_menu_exists),
	    TOP_MARGIN);

    /* Set up the various option buttons. */
    if ((b = find_widget(pFT)) != NULL) {
	XtVaSetValues(b, XtNsensitive, IN_3270, NULL);
    }
    if ((b = find_widget(pPRINTER)) != NULL) {
	XtVaSetValues(b, XtNsensitive, IN_3270, NULL);
    }
    if ((b = find_widget(pASSOC)) != NULL) {
	XtVaSetValues(b, XtNsensitive,
		!pr3287_session_running() && IN_3270 && IN_TN3270E,
		NULL);
    }
    if ((b = find_widget(pLU)) != NULL) {
	XtVaSetValues(b, XtNsensitive,
	    !pr3287_session_running() && IN_3270,
	    NULL);
    }
    if ((b = find_widget(pSAVE_INPUT)) != NULL) {
	XtVaSetValues(b, XtNsensitive, IN_3270, NULL);
    }
    if ((b = find_widget(pRESTORE_INPUT)) != NULL) {
	XtVaSetValues(b, XtNsensitive, IN_3270, NULL);
    }
    if ((b = find_widget(pLINEMODE)) != NULL) {
	XtVaSetValues(b, XtNsensitive, IN_NVT, NULL);
    }
    if ((b = find_widget(pCHARMODE)) != NULL) {
	XtVaSetValues(b, XtNsensitive, IN_NVT, NULL);
    }
    if ((b = find_widget(pIDLE)) != NULL) {
	XtVaSetValues(b, XtNsensitive, IN_3270, NULL);
    }
    if (toggle_widget[LINE_WRAP].w[0] != NULL) {
	XtVaSetValues(toggle_widget[LINE_WRAP].w[0],
		XtNsensitive, IN_NVT,
		NULL);
    }
    if (toggle_widget[RECTANGLE_SELECT].w[0] != NULL) {
	XtVaSetValues(toggle_widget[RECTANGLE_SELECT].w[0],
		XtNsensitive, IN_NVT,
		NULL);
    }
    if ((b = find_widget(pMODELS)) != NULL) {
	XtVaSetValues(b, XtNsensitive, !PCONNECTED && screen_safe_to_reconfigure(), NULL);
    }
    if ((b = find_widget(pEXTENDED)) != NULL) {
	XtVaSetValues(b, XtNsensitive, !PCONNECTED && screen_safe_to_reconfigure(), NULL);
    }
    if ((b = find_widget(pM3278)) != NULL) {
	XtVaSetValues(b, XtNsensitive, !PCONNECTED, NULL);
    }
    if ((b = find_widget(pM3279)) != NULL) {
	XtVaSetValues(b, XtNsensitive, !PCONNECTED, NULL);
    }

    menubar_secure(false);
}

/* Called when the printer starts or stops. */
static void
menubar_printer(bool printer_on)
{
    Widget b;
    if ((b = find_widget(pASSOC)) != NULL) {
	XtVaSetValues(b, XtNsensitive, !printer_on && IN_3270 && IN_TN3270E, NULL);
    }
    if ((b = find_widget(pLU)) != NULL) {
	XtVaSetValues(b, XtNsensitive, !printer_on && IN_3270, NULL);
    }
    if ((b = find_widget(pPRINTER_OFF)) != NULL) {
	XtVaSetValues(b, XtNsensitive, printer_on, NULL);
    }
}

void
menubar_keypad_changed(void)
{
    Widget b = find_widget(pKEYPAD_TOGGLE);
    if (b != NULL) {
	XtVaSetValues(b, XtNleftBitmap, xappres.keypad_on || keypad_popped ? dot : None, NULL);
    }
}

/* Called when we switch between NVT and 3270 modes. */
static void
menubar_in3270(bool in3270)
{
    Widget b;
    if ((b = find_widget(pFT)) != NULL) {
	XtVaSetValues(b, XtNsensitive, IN_3270, NULL);
    }
    if ((b = find_widget(pPRINTER)) != NULL) {
	XtVaSetValues(b, XtNsensitive, IN_3270, NULL);
    }
    if ((b = find_widget(pASSOC)) != NULL) {
	XtVaSetValues(b,
		XtNsensitive, !pr3287_session_running() && IN_3270 && IN_TN3270E, NULL);
    }
    if ((b = find_widget(pLU)) != NULL) {
	XtVaSetValues(b, XtNsensitive, !pr3287_session_running() && IN_3270, NULL);
    }
    if ((b = find_widget(pLINEMODE)) != NULL) {
	XtVaSetValues(b,
		XtNsensitive, !in3270,
		XtNleftBitmap, in3270? no_diamond: (linemode? diamond: no_diamond),
		NULL);
    }
    if ((b = find_widget(pCHARMODE)) != NULL) {
	XtVaSetValues(b,
		XtNsensitive, !in3270,
		XtNleftBitmap, in3270? no_diamond: (linemode? no_diamond: diamond),
		NULL);
    }
    if (toggle_widget[LINE_WRAP].w[0] != NULL) {
	XtVaSetValues(toggle_widget[LINE_WRAP].w[0],
		XtNsensitive, !in3270,
		NULL);
    }
    if (toggle_widget[RECTANGLE_SELECT].w[0] != NULL) {
	XtVaSetValues(toggle_widget[RECTANGLE_SELECT].w[0],
		XtNsensitive, !in3270,
		NULL);
    }
    if ((b = find_widget(pIDLE)) != NULL) {
	XtVaSetValues(b, XtNsensitive, in3270, NULL);
    }
    if ((b = find_widget(pSAVE_INPUT)) != NULL) {
	XtVaSetValues(b, XtNsensitive, in3270, NULL);
    }
    if ((b = find_widget(pRESTORE_INPUT)) != NULL) {
	XtVaSetValues(b, XtNsensitive, in3270, NULL);
    }
}

/* Called when we switch between NVT line and character modes. */
static void
menubar_linemode(bool in_linemode)
{
    Widget b;
    if ((b = find_widget(pLINEMODE)) != NULL) {
	XtVaSetValues(b,
		XtNleftBitmap, in_linemode ? diamond : no_diamond,
		NULL);
    }
    if ((b = find_widget(pCHARMODE)) != NULL) {
	XtVaSetValues(b,
		XtNleftBitmap, in_linemode ? no_diamond : diamond,
		NULL);
    }
}

/* Called to change the sensitivity of the "Abort Script" button. */
void
menubar_as_set(bool sensitive)
{
    Widget b;
    if ((b = find_widget(pSCRIPT_ABORT)) != NULL) {
	XtVaSetValues(b, XtNsensitive, sensitive, NULL);
    }
}

/*
 * "File..." menu
 */

/* Called from "Exit x3270" button on "File..." menu */
static void
Bye(Widget w _is_unused, XtPointer client_data _is_unused,
	XtPointer call_data _is_unused)
{
    x3270_exit(0);
}

/* Called from the "Disconnect" button on the "File..." menu */
static void
disconnect(Widget w _is_unused, XtPointer client_data _is_unused,
	XtPointer call_data _is_unused)
{
    host_disconnect(false);
}

/* Called from the "Re-enble Keyboard" button on the "File..." menu */
static void
reenable_keyboard_option(Widget w _is_unused, XtPointer client_data _is_unused,
	XtPointer call_data _is_unused)
{
    push_macro(AnKeyboardDisable "(" KwForceEnable ")");
}

/* Called from the "Abort Script" button on the "File..." menu */
static void
script_abort_callback(Widget w _is_unused, XtPointer client_data _is_unused,
	XtPointer call_data _is_unused)
{
    abort_script();
}

/* "About x3270" popups */
static void
show_about_copyright(Widget w _is_unused, XtPointer userdata _is_unused,
	XtPointer calldata _is_unused)
{
    popup_about_copyright();
}

static void
show_about_config(Widget w _is_unused, XtPointer userdata _is_unused,
	XtPointer calldata _is_unused)
{
    popup_about_config();
}

static void
show_about_status(Widget w _is_unused, XtPointer userdata _is_unused,
    XtPointer calldata _is_unused)
{
    popup_about_status();
}

/* Called from the "Save" button on the save options dialog */
static void
save_button_callback(Widget w _is_unused, XtPointer client_data,
	XtPointer call_data _is_unused)
{
    char *s = XawDialogGetValueString((Widget)client_data);
    if (!s || !*s) {
	return;
    }

    char *error = save_options(s);
    Widget d = find_dialog(dSAVE);
    assert(d != NULL);

    if (error == NULL) {
	XtPopdown(d);
    } else {
	popup_a_transient_error(error, d);
	Free(error);
    }
}

#if defined(HAVE_START) /*[*/
/* Called from the "Help" button on the "File..." menu. */
static void
do_help(Widget w _is_unused, XtPointer client_data _is_unused,
	XtPointer call_data _is_unused)
{
    start_help();
}
#endif /*]*/

/**
 * @brief Find the fctx for a dialog, given its name.
 *
 * @param[in] name	Name of the dialog
 * 
 * @returns address of its fctx
 */
static fctx_t *
find_fctx(const char *name)
{
    for (unsigned i = 0; i < array_count(dialogs); i++) {
	if (!strcmp(name, dialogs[i].name)) {
	    return &dialogs[i].fctx;
	}
    }
    assert(false);
    return NULL;
}

/* Called from the "Save Options in File" button on the "File..." menu */
static void
do_save_options(Widget w _is_unused, XtPointer client_data _is_unused,
	XtPointer call_data _is_unused)
{
    Widget d = find_dialog(dSAVE);
    if (d == NULL) {
	d = create_form_popup(dSAVE, save_button_callback, NULL, FORM_NO_WHITE, find_fctx(dSAVE));
    }
    XtVaSetValues(XtNameToWidget(d, ObjDialog), XtNvalue, profile_name, NULL);
    popup_popup(d, XtGrabExclusive);
}

/**
 * @brief Save the changed options.
 *
 * @param[in] ia	Action origin
 * @param[in] argc	Argument count
 * @param[in] argv	Arguments
 *
 * @return True for success, false for failure
 */
static bool
Save_action(ia_t ia, unsigned argc, const char **argv)
{
    char *error;

    action_debug(AnSave, ia, argc, argv);
    if (check_argc(AnSave, argc, 0, 1) < 0) {
	return false;
    }
    error = save_options((argc > 0)? argv[0]: NULL);
    if (error != NULL) {
	popup_an_error(AnSave "(): %s", error);
	Free(error);
	return false;
    }
    return true;
}

/* Called from the "Save Input" button on the "File..." menu */
static void
do_save_input(Widget w _is_unused, XtPointer client_data _is_unused,
	XtPointer call_data _is_unused)
{
    run_action(AnSaveInput, IA_UI, NULL, NULL);
}

/* Called from the "Restore Input" button on the "File..." menu */
static void
do_restore_input(Widget w _is_unused, XtPointer client_data _is_unused,
	XtPointer call_data _is_unused)
{
    run_action(AnRestoreInput, IA_UI, NULL, NULL);
}

/* Callback for printer session options. */
static void
do_printer(Widget w _is_unused, XtPointer client_data, XtPointer call_data _is_unused)
{
    if (client_data == NULL) {
	pr3287_session_start(NULL);
    } else if (!strcmp(client_data, "lu")) {
	printer_lu_dialog();
    } else {
	pr3287_session_stop();
    }
}

/* Figure out if a Widget is suppressed. */
static bool
item_suppressed(Widget parent, const char *name)
{
	char *suppress;

	suppress = get_fresource("%s.%s.%s", XtName(parent), name,
		ResSuppress);
#if defined(DEBUG_SUPPRESS) /*[*/
	printf("suppress: %s.%s.%s -> %s\n",
		XtName(parent), name, ResSuppress,
		suppress? suppress: "(null)");
#endif /*]*/
	return suppress != NULL &&
	       !strncasecmp(suppress, ResTrue, strlen(suppress));
}

/*
 * Create a dividing line, if *spaced isn't true.
 */
static void
cond_space(Widget menu, bool *spaced)
{
    if (spaced != NULL && !*spaced) {
	XtVaCreateManagedWidget(
		nSPACE, cmeLineObjectClass, menu,
		NULL);
	*spaced = true;
    }
}

/*
 * Add a menu item to a menu, but only if it is not suppressed.
 */
static Widget
add_menu_itemv(char *name, Widget menu, XtCallbackProc callback, XtPointer arg,
		bool *spaced, ...)
{

    if (!item_suppressed(menu, name)) {
	Widget w;
	static Arg *args = NULL;
	Cardinal num_args = 0;
	static Cardinal max_num_args = 0;
	va_list a;
	String argname;
	XtArgVal value;

	cond_space(menu, spaced);
	va_start(a, spaced);
	while ((argname = va_arg(a, String)) != NULL) {
	    value = va_arg(a, XtArgVal);
	    while (num_args >= max_num_args) {
		max_num_args++;
		args = (Arg *)Realloc(args, max_num_args * sizeof(Arg));
	    }
	    XtSetArg(args[num_args], argname, value);
	    num_args++;
	}
	va_end(a);
	w = XtCreateManagedWidget(name,
		cmeBSBObjectClass, menu,
		args, num_args);
	XtAddCallback(w, XtNcallback, callback, arg);
	return w;
    } else {
	return NULL;
    }
}

static void
popup_ft(Widget w _is_unused, XtPointer call_parms _is_unused,
	XtPointer call_data _is_unused)
{
    ft_gui_popup_ft();
}

/**
 * @brief One of the main menus popped up, remove its label if this is from a button.
 *
 * @param[in,out] w		Menu that popped up
 * @param[in] call_parms	Unused
 * @param[in] call_data		Unused
 */
static void
mm_popup(Widget w, XtPointer call_parms _is_unused, XtPointer call_data _is_unused)
{
    if (!menu_popup_from_ctrl_click) {
	/* From a menu button, remove the menu label and the line under it. */
	Widget label = XtNameToWidget(w, "menuLabel");
	if (label != NULL) {
	    XtUnmanageChild(label);
	}
	Widget line = XtNameToWidget(w, nTITLESPACE);
	if (line != NULL) {
	    XtUnmanageChild(line);
	}
    }
}

/**
 * @brief One of the main menus popped down, reset the from-ctrl-click pop-up state.
 *
 * @param[in,out] w		Unused
 * @param[in] call_parms	Unused
 * @param[in] call_data		Unused
 */
static void
mm_popdown(Widget w _is_unused, XtPointer call_parms _is_unused,
        XtPointer call_data _is_unused)
{
    menu_popup_from_ctrl_click = false;
}

static void
file_menu_init(bool regen, Dimension x, Dimension y)
{
    Widget w;
    bool spaced = false;
    bool any = false;

    Widget file_menu = find_widget(mFILE);
    if (regen && (file_menu != NULL)) {
	XtDestroyWidget(file_menu);
	file_menu = NULL;
    }
    if (file_menu != NULL) {
	return;
    }

    file_menu = XtVaCreatePopupShell(mFILE, complexMenuWidgetClass, menu_parent, NULL);
    XtVaCreateManagedWidget(nTITLESPACE, cmeLineObjectClass, file_menu, NULL);
    XtAddCallback(file_menu, XtNpopupCallback, mm_popup, NULL);
    XtAddCallback(file_menu, XtNpopdownCallback, mm_popdown, NULL);

    /* Online help */
#if defined(HAVE_START) /*[*/
    if (!item_suppressed(file_menu, nHELP)) {
	w = add_menu_itemv(nHELP, file_menu,
		do_help, NULL, NULL,
		NULL);
	any |= (w != NULL);
    }
#endif /*]*/

    /* About x3270... */
    if (!item_suppressed(file_menu, nABOUT)) {
	bool any_about = false;

	w = XtVaCreatePopupShell(mABOUT, complexMenuWidgetClass, file_menu, NULL);
	any_about |= add_menu_itemv("aboutCopyright", w,
		show_about_copyright, NULL, NULL, NULL) != NULL;
	any_about |= add_menu_itemv("aboutConfig", w,
		show_about_config, NULL, NULL, NULL) != NULL;
	any_about |= add_menu_itemv("aboutStatus", w,
		show_about_status, NULL, NULL, NULL) != NULL;
	if (any_about) {
	    XtVaCreateManagedWidget(
		    nABOUT, cmeBSBObjectClass, file_menu,
		    XtNrightBitmap, arrow,
		    XtNmenuName, mABOUT,
		    NULL);
	    any = true;
	} else {
	    XtDestroyWidget(w);
	}
    }

    /* File Transfer */
    if (!appres.secure) {
	spaced = false;
	w = add_menu_itemv(nFT, file_menu,
		popup_ft, NULL, &spaced,
		XtNsensitive, IN_3270,
		NULL);
	any |= (w != NULL);
    }

    /* Printer start/stop */
    if (!item_suppressed(file_menu, nPRINTER)) {
	w = XtVaCreatePopupShell(
		mPRINTER, complexMenuWidgetClass, menu_parent,
		NULL);
	Widget assoc_button = add_menu_itemv(nASSOC, w,
		do_printer, NULL, NULL,
		XtNsensitive, IN_3270 && IN_TN3270E,
		NULL);
	Widget lu_button = add_menu_itemv(nLU, w,
		do_printer, "lu", NULL,
		NULL);
	Widget printer_off_button = add_menu_itemv(nPRINTER_OFF, w,
		do_printer, "off", NULL,
		XtNsensitive, pr3287_session_running(),
		NULL);

	if (assoc_button != NULL || lu_button != NULL ||
		printer_off_button != NULL) {
	    XtCreateManagedWidget(
		    nSPACE, cmeLineObjectClass, file_menu,
		    NULL, 0);
	    (void) XtVaCreateManagedWidget(
		    nPRINTER, cmeBSBObjectClass, file_menu,
		    XtNsensitive, IN_3270,
		    XtNrightBitmap, arrow,
		    XtNmenuName, mPRINTER,
		    NULL);
	    any = true;
	} else {
	    XtDestroyWidget(w);
	}
    }

    /* Trace Data Stream
       Trace X Events
       Save Screen(s) in File */
    spaced = false;
    if (!appres.secure && appres.debug_tracing) {
	any |= toggle_init(file_menu, TRACING, "traceOption", NULL, &spaced);
    }
    if (!appres.secure) {
	w = add_menu_itemv("screenTraceOption", file_menu,
		screensave_option, NULL, &spaced,
		NULL);
	if (w != NULL) {
	    any = true;
	    toggle_widget[SCREEN_TRACE].w[0] = w;
	    XtVaSetValues(w, XtNleftBitmap,
		    toggled(SCREEN_TRACE)? dot: None,
		    NULL);
	}
    }

    /* Print Window Bitmap */
    spaced = false;
    w =  add_menu_itemv("printWindowOption", file_menu,
	    print_window_option, NULL, &spaced,
	    NULL);
    any |= (w != NULL);

    if (!appres.secure) {

	/* Save Options */
	spaced = false;
	w = add_menu_itemv("saveOption", file_menu,
		do_save_options, NULL, &spaced,
		NULL);
	any |= (w != NULL);

	/* x3270> prompt. */
	spaced = false;
	w = add_menu_itemv("promptOption", file_menu,
		prompt_option, NULL, &spaced,
		NULL);
	any |= (w != NULL);
    }

    /* Save/restore input. */
    spaced = false;
    if (!appres.secure) {
	Widget save_input_button = add_menu_itemv(nSAVE_INPUT, file_menu,
		do_save_input, NULL, &spaced,
		XtNsensitive, IN_3270,
		NULL);
	any |= (save_input_button != NULL);
	Widget restore_input_button = add_menu_itemv(nRESTORE_INPUT, file_menu,
		do_restore_input, NULL, &spaced,
		XtNsensitive, IN_3270,
		NULL);
	any |= (restore_input_button != NULL);
    }

    /* Re-enable keyboard. */
    spaced = false;
    any |= add_menu_itemv(nREENABLE, file_menu,
	    reenable_keyboard_option, NULL, &spaced,
	    XtNsensitive, keyboard_disabled(),
	    NULL) != NULL;

    /* Abort script */
    spaced = false;
    any |= add_menu_itemv(nSCRIPT_ABORT, file_menu,
	    script_abort_callback, NULL, &spaced,
	    XtNsensitive, task_active(),
	    NULL) != NULL;

    /* Disconnect */
    spaced = false;
    any |= add_menu_itemv(nDISCONNECT, file_menu,
	    disconnect, NULL, &spaced,
	    XtNsensitive, PCONNECTED,
	    NULL) != NULL;

    /* Exit x3270 */
    Widget exit_menu;
    if ((exit_menu = find_widget(mEXIT)) != NULL) {
	XtDestroyWidget(exit_menu);
    }
    exit_menu = XtVaCreatePopupShell(
	    mEXIT, complexMenuWidgetClass, menu_parent,
	    NULL);
    /* exitReallyOption cannot be disabled */
    w = XtVaCreateManagedWidget(
	    "exitReallyOption", cmeBSBObjectClass, exit_menu,
	    NULL);
    XtAddCallback(w, XtNcallback, Bye, NULL);
    w = add_menu_itemv(nEXIT, file_menu,
	    Bye, NULL, &spaced,
	    NULL);
    if (w != NULL) {
	n_bye = 1;
	any = true;
    }

    /* File... */
    if (any) {
	if (menubar_buttons) {
	    w = XtVaCreateManagedWidget(
		    "fileMenuButton", menuButtonWidgetClass, menu_parent,
		    XtNx, x,
		    XtNy, y,
		    XtNwidth, KEY_WIDTH,
		    XtNheight, KEY_HEIGHT,
		    XtNmenuName, mFILE,
		    NULL);
	    }
    } else {
	XtDestroyWidget(file_menu);
	file_menu = NULL;
    }
}

/*
 * "Connect..." menu
 */

/* Called from each button on the "Connect..." menu */
static void
host_connect_callback(Widget w _is_unused, XtPointer client_data,
    XtPointer call_data _is_unused)
{
	host_connect(client_data, IA_UI);
}

/* Called from the lone "Connect" button on the connect dialog */
static void
connect_button_callback(Widget w _is_unused, XtPointer client_data,
	XtPointer call_data _is_unused)
{
    char *s = XawDialogGetValueString((Widget)client_data);
    if (!s || !*s) {
	return;
    }

    Widget d = find_dialog(dCONNECT);
    assert(d != NULL);
    if (host_connect(s, IA_UI)) {
	XtPopdown(d);
    } else {
	/*
	 * The error message already popped up. Make it a transient of the connect dialog.
	 * This is an unfortunate kludge. We should get an error string back from host_connect()
	 * and call popup_a_transient_error() instead, but there are too many popup_an_error() calls
	 * in that path to make that easy.
	 */
	XSetTransientForHint(display, XtWindow(error_shell()), XtWindow(d));
    }
}

/* Called from the "Other..." button on the "Connect..." menu */
static void
do_connect_popup(Widget w _is_unused, XtPointer client_data _is_unused,
    XtPointer call_data _is_unused)
{
    Widget d = find_dialog(dCONNECT);
    if (d == NULL) {
	d = create_form_popup(dCONNECT, connect_button_callback, NULL, FORM_NO_CC, find_fctx(dCONNECT));
    }
    popup_popup(d, XtGrabExclusive);
}

/*
 * Initialize the "Connect..." menu
 */
static void
connect_menu_init(bool regen, Position x, Position y)
{
    Widget w;
    int n_hosts = 0;
    bool any_hosts = false;
    struct host *h;
    struct host_list *hl;
    bool need_line = false;
    int n_primary = 0;
    int n_recent = 0;
    static struct menu_hier *root = NULL;
    Widget recent_menu = NULL;

    Widget connect_menu = find_widget(mHOST);
    if (regen && (connect_menu != NULL)) {
	XtDestroyWidget(connect_menu);
	connect_menu = NULL;
	Widget b;
	if ((b = find_widget(nCONNECT)) != NULL) {
	    XtDestroyWidget(b);
	}
	free_menu_hier(root);
	root = NULL;
    }
    if (connect_menu != NULL) {
	return;
    }

    /* Create the menu */
    Replace(root, (struct menu_hier *)Calloc(1, sizeof(struct menu_hier)));
    root->menu_shell = connect_menu = XtVaCreatePopupShell(
	    mHOST, complexMenuWidgetClass, menu_parent,
	    XtNtransientFor, toplevel,
	    NULL);
    need_line = true;
    const char *line_name = nTITLESPACE;
    XtAddCallback(connect_menu, XtNpopupCallback, mm_popup, NULL);
    XtAddCallback(connect_menu, XtNpopdownCallback, mm_popdown, NULL);

    /* Walk the host list from the file to produce the host menu */

    while (host_list != NULL) {
	hl = host_list->next;
	free(host_list->name);
	free(host_list);
	host_list = hl;
    }
    for (h = hosts; h; h = h->next) {
	switch (h->entry_type) {
	case ALIAS:
	    continue;
	case PRIMARY:
	    n_primary++;
	    break;
	case RECENT:
	    n_recent++;
	    if (n_recent == 1 && n_primary) {
		recent_menu = XtVaCreatePopupShell(
			mRECENT, complexMenuWidgetClass,
			connect_menu, NULL);
	    }
	    break;
	}
	if ((need_line && !any_hosts) ||
	    (n_primary > 0 && n_recent == 1)) {
	    XtVaCreateManagedWidget(line_name, cmeLineObjectClass, connect_menu, NULL);
	    line_name = nSPACE;
	}
	any_hosts = true;
	w = XtVaCreateManagedWidget(
		h->name, cmeBSBObjectClass,
		(h->entry_type == PRIMARY || recent_menu == NULL)?
		    add_menu_hier(root, h->parents, NULL, 0):
		recent_menu,
		NULL);
	hl = (struct host_list *)XtCalloc(1, sizeof(struct host_list));
	hl->name = XtNewString(h->name);
	hl->next = host_list;
	host_list = hl;
	XtAddCallback(w, XtNcallback, host_connect_callback, hl->name);
	n_hosts++;
    }
    if (recent_menu) {
	XtVaCreateManagedWidget(
		"recentOption", cmeBSBObjectClass, connect_menu,
		XtNrightBitmap, arrow,
		XtNmenuName, mRECENT,
		NULL);
    }
    if (any_hosts) {
	need_line = true;
    }

    /* Add an "Other..." button at the bottom */

    if (!any_hosts || !xappres.no_other) {
	if (need_line) {
	    XtVaCreateManagedWidget(line_name, cmeLineObjectClass, connect_menu, NULL);
	    line_name = nSPACE;
	}
	w = XtVaCreateManagedWidget(
		"otherHostOption", cmeBSBObjectClass, connect_menu,
		NULL);
	XtAddCallback(w, XtNcallback, do_connect_popup, NULL);
    }

    /* Add the "Connect..." button itself to the menu_parent. */

    if (menubar_buttons) {
	if (n_hosts) {
	    /* Connect button pops up a menu. */
	    (void) XtVaCreateManagedWidget(
		    nCONNECT, menuButtonWidgetClass,
		    menu_parent,
		    XtNx, x,
		    XtNy, y,
		    XtNwidth, KEY_WIDTH,
		    XtNheight, KEY_HEIGHT,
		    XtNmenuName, mHOST,
		    XtNmappedWhenManaged, !PCONNECTED,
		    NULL);
	} else {
	    /* Connect button pops up a dialog. */
	    w = XtVaCreateManagedWidget(
		    nCONNECT, commandWidgetClass,
		    menu_parent,
		    XtNx, x,
		    XtNy, y,
		    XtNwidth, KEY_WIDTH,
		    XtNheight, KEY_HEIGHT,
		    XtNmappedWhenManaged, !PCONNECTED,
		    NULL);
	    XtAddCallback(w, XtNcallback, do_connect_popup, NULL);
	}
    }
}

/*
 * Callback for macros
 */
static void
do_macro(Widget w _is_unused, XtPointer client_data, XtPointer call_data _is_unused)
{
    macro_command((struct macro_def *)client_data);
}

/*
 * Initialize the "Macros..." menu
 */
static void
macros_menu_init(bool regen, Position x, Position y)
{
    Widget w;
    struct macro_def *m;
    bool any = false;
    static struct menu_hier *root = NULL;

    Widget macros_menu = find_widget(mMACROS);
    if (regen && (macros_menu != NULL)) {
	XtDestroyWidget(macros_menu);
	macros_menu = NULL;
	Widget b;
	if ((b = find_widget(nMACROS)) != NULL) {
	    XtDestroyWidget(b);
	}
    }
    if (regen && root != NULL) {
	free_menu_hier(root);
	root = NULL;
    }
    if (macros_menu != NULL || !PCONNECTED) {
	return;
    }

    /* Walk the list */

    root = (struct menu_hier *)XtCalloc(1, sizeof(struct menu_hier));
    for (m = macro_defs; m; m = m->next) {
	if (!any) {
	    /* Create the menu */
	    root->menu_shell = macros_menu = XtVaCreatePopupShell(
		    mMACROS, complexMenuWidgetClass, menu_parent,
		    NULL);
	    XtVaCreateManagedWidget(nTITLESPACE, cmeLineObjectClass, macros_menu, NULL);
	    XtAddCallback(macros_menu, XtNpopupCallback, mm_popup, NULL);
	    XtAddCallback(macros_menu, XtNpopdownCallback, mm_popdown, NULL);
	}
	w = XtVaCreateManagedWidget(
		m->name, cmeBSBObjectClass,
		add_menu_hier(root, m->parents, NULL, 0),
		NULL);
	XtAddCallback(w, XtNcallback, do_macro, (XtPointer)m);
	any = true;
    }

    /* Add the "Macros..." button itself to the menu_parent */

    if (any && menubar_buttons) {
	(void) XtVaCreateManagedWidget(
		nMACROS, menuButtonWidgetClass,
		menu_parent,
		XtNx, x,
		XtNy, y,
		XtNwidth, KEY_WIDTH,
		XtNheight, KEY_HEIGHT,
		XtNmenuName, mMACROS,
		NULL);
    }
}

/* Called to toggle the keypad */
static void
toggle_keypad(Widget w _is_unused, XtPointer client_data _is_unused,
    XtPointer call_data _is_unused)
{
    switch (kp_placement) {
    case kp_integral:
	xappres.keypad_on = !xappres.keypad_on;
	screen_showikeypad(xappres.keypad_on);
	break;
    case kp_left:
    case kp_right:
    case kp_bottom:
    case kp_inside_right:
	keypad_popup_init();
	if (keypad_popped)  {
	    XtPopdown(keypad_shell);
	} else {
	    popup_popup(keypad_shell, XtGrabNone);
	}
	break;
    }
    menubar_keypad_changed();
    keypad_changed = true;
}

static void
keypad_button_init(Position x, Position y)
{
    if (!menubar_buttons) {
	return;
    }
    Widget keypad_button = find_widget(nKEYPAD);
    if (keypad_button == NULL) {
	Pixmap pixmap;

	pixmap = XCreateBitmapFromData(display, root_window,
		(char *)scaled_ky_bits, scaled_ky_width, scaled_ky_height);
	keypad_button = XtVaCreateManagedWidget(
		nKEYPAD, commandWidgetClass, menu_parent,
		XtNbitmap, pixmap,
		XtNx, x,
		XtNy, y,
		XtNwidth, scaled_ky_width + rescale(8),
		XtNheight, KEY_HEIGHT,
		XtNsensitive, keypad_sensitive,
		NULL);
	XtAddCallback(keypad_button, XtNcallback,
		toggle_keypad, NULL);
    } else {
	XtVaSetValues(keypad_button, XtNx, x, NULL);
    }
}

static void
tls_icon_init(Position x, Position y)
{
    if (!menubar_buttons) {
	return;
    }

    Widget locked_icon = find_widget(nLOCKED);
    Widget unlocked_icon = find_widget(nUNLOCKED);
    Widget unverified_icon = find_widget(nUNVERIFIED);
    if (locked_icon == NULL) {
	Pixmap pixmap = XCreateBitmapFromData(display, root_window,
		(char *)scaled_locked_bits, scaled_locked_width,
		scaled_locked_height);
	locked_icon = XtVaCreateManagedWidget(
		nLOCKED, commandWidgetClass, menu_parent,
		XtNbitmap, pixmap,
		XtNx, x,
		XtNy, y,
		XtNwidth, scaled_locked_width + rescale(8),
		XtNheight, KEY_HEIGHT,
		XtNmappedWhenManaged,
		    CONNECTED && net_secure_connection() &&
			!net_secure_unverified(),
		NULL);
	XtAddCallback(locked_icon, XtNcallback, show_about_status, NULL);
	unverified_icon = XtVaCreateManagedWidget(
		"unverifiedIcon", commandWidgetClass, menu_parent,
		XtNbitmap, pixmap,
		XtNx, x,
		XtNy, y,
		XtNwidth, scaled_locked_width + rescale(8),
		XtNheight, KEY_HEIGHT,
		XtNmappedWhenManaged,
		    CONNECTED && net_secure_connection() &&
			net_secure_unverified(),
		NULL);
	XtAddCallback(unverified_icon, XtNcallback,
		show_about_status, NULL);
	pixmap = XCreateBitmapFromData(display, root_window,
		(char *)scaled_unlocked_bits, scaled_unlocked_width,
		scaled_unlocked_height);
	unlocked_icon = XtVaCreateManagedWidget(
		"unlockedIcon", commandWidgetClass, menu_parent,
		XtNbitmap, pixmap,
		XtNx, x,
		XtNy, y,
		XtNwidth, scaled_unlocked_width + rescale(8),
		XtNheight, KEY_HEIGHT,
		XtNmappedWhenManaged, CONNECTED && !net_secure_connection(),
		NULL);
	XtAddCallback(unlocked_icon, XtNcallback, show_about_status, NULL);
    } else {
	XtVaSetValues(locked_icon, XtNx, x, NULL);
	XtVaSetValues(unverified_icon, XtNx, x, NULL);
	XtVaSetValues(unlocked_icon, XtNx, x, NULL);
    }
}

void
menubar_resize(Dimension width)
{
    tls_icon_init(
	    (Position) (width - LEFT_MARGIN -
			    (scaled_ky_width + rescale(8)) -
			    4 * BORDER - 2 * MENU_BORDER - (scaled_locked_width + rescale(8))),
	    TOP_MARGIN);
    keypad_button_init(
	    (Position) (width - LEFT_MARGIN - (scaled_ky_width + rescale(8)) - 2 * BORDER),
	    TOP_MARGIN);
}

/*
 * "Options..." menu
 */

static void
toggle_callback(Widget w, XtPointer userdata, XtPointer calldata _is_unused)
{
    toggle_widget_t *wx = (toggle_widget_t *)userdata;
    toggle_index_t ix = wx - toggle_widget;

    /*
     * If this is a two-button radio group, rather than a simple toggle,
     * there is nothing to do if they are clicking on the current value.
     *
     * toggle_widget[ix][0] is the "toggle true" button; toggle_widget[ix][1]
     * is "toggle false".
     */
    if (wx->w[1] != NULL && w == wx->w[!toggled(ix)]) {
	return;
    }

    do_menu_toggle(ix);
}

/* Called from the "Change" button on the oversize dialog */
static void
oversize_button_callback(Widget w _is_unused, XtPointer client_data,
	XtPointer call_data _is_unused)
{
    Widget d = find_dialog(dOVERSIZE);
    assert(d != NULL);
    char *s = XawDialogGetValueString((Widget)client_data);
    if (!s || !*s) {
	XtPopdown(d);
	screen_remodel(model_num, 0, 0);
	return;
    }

    int ovc, ovr;
    const char *canon = canonical_oversize_x(s, (unsigned *)&ovc, (unsigned *)&ovr);
    if (canon != NULL) {
	const char *err = NULL;
	if (check_cols_rows(model_num, ovc, ovr, false, &err)) {
	    XtPopdown(d);
	    screen_remodel(model_num, ovc, ovr);
	} else {
	    /* We want the error pop-up to be a transient of this dialog, not the main window. */
	    popup_a_transient_error(err, d);
	}
    } else {
	/* We want the error pop-up to be a transient of this dialog, not the main window. */
	popup_a_transient_error("Invalid oversize syntax", d);
    }
}

/* Called from the "Oversize..." button on the "Models..." menu */
static void
do_oversize_popup(Widget w _is_unused, XtPointer client_data _is_unused,
	XtPointer call_data _is_unused)
{
    Widget d = find_dialog(dOVERSIZE);
    if (d == NULL) {
	d = create_form_popup(dOVERSIZE, oversize_button_callback, NULL, FORM_NO_WHITE, find_fctx(dOVERSIZE));
    }
    XtVaSetValues(XtNameToWidget(d, ObjDialog),
        XtNvalue, (ov_cols && ov_rows)? txAsprintf("%dx%d", ov_cols, ov_rows): "",
	NULL);
    popup_popup(d, XtGrabExclusive);
}

/**
 * @brief Do the actual rescale.
 * @param[in] scale	Scale percentage
 * @param[in] cause	Trigger for change
 */
static void
do_rescale(unsigned scale, sr_cause_t cause)
{
    /* Perform the rescale. */
    scale_reinit(scale, cause);

    /* Destroy the individual menus. */
    static struct {
	const char *name;
	unsigned scale;
    } scales[] = {
	{ pSCALE100, 100 },
	{ pSCALE125, 125 },
	{ pSCALE150, 150 },
	{ pSCALE200, 200 },
	{ pSCALE250, 250 },
	{ NULL, 0 }
    };
    for (unsigned i = 0; scales[i].name != NULL; i++) {
	Widget w = find_widget(scales[i].name);

	if (w != NULL) {
	    XtVaSetValues(w, XtNleftBitmap, (scale == scales[i].scale)? diamond: no_diamond, NULL);
	}
    }
    Replace(last_ascale_value, Asprintf("%u%%", scale));
}

/**
 * @brief Called from the "OK" button on the arbitrary scale dialog
 * @param[in] w			Unused
 * @param[in] client_data	Text widget with data to read
 * @param[in] call_datga	Unused
 */
static void
ascale_button_callback(Widget w _is_unused, XtPointer client_data,
	XtPointer call_data _is_unused)
{
    char *s = XawDialogGetValueString((Widget)client_data);
    if (!s || !*s) {
	return;
    }

    Widget d = find_dialog(dSCALE);
    assert(d != NULL);

    unsigned percent, dpi;
    bool clamped = false;
    enum sc_result rv = scale_to_percent(s, &percent, &dpi, &clamped);
    if (rv >= 0 && !clamped) {
	Replace(last_ascale_value, NewString(s));
	XtPopdown(d);
	do_rescale(percent, SR_MENU);
    } else {
	/* We want the error pop-up to be a transient of this dialog, not the main window. */
	popup_a_transient_error("Invalid scale", d);
    }
}

/* Called from the "Specific..." button on the "Scale..." menu */
static void
do_ascale_popup(Widget w _is_unused, XtPointer client_data _is_unused,
	XtPointer call_data _is_unused)
{
    Widget d = find_dialog(dSCALE);
    if (d == NULL) {
	d = create_form_popup(dSCALE, ascale_button_callback, NULL, FORM_NO_WHITE, find_fctx(dSCALE));
    }
    if (last_ascale_value == NULL) {
	last_ascale_value = (appres.interactive.scale != NULL)? NewString(appres.interactive.scale): NewString("");
    }
    XtVaSetValues(XtNameToWidget(d, ObjDialog), XtNvalue, last_ascale_value, NULL);
    popup_popup(d, XtGrabExclusive);
}

/* Init a toggle, menu-wise */
static bool
toggle_init(Widget menu, int ix, const char *name1, const char *name2,
	bool *spaced)
{
    toggle_widget_t *wx = &toggle_widget[ix];

    if (!item_suppressed(menu, name1) &&
	    (name2 == NULL || !item_suppressed(menu, name2))) {
	if (spaced != NULL) {
	    cond_space(menu, spaced);
	}
	wx->w[0] = XtVaCreateManagedWidget(
		name1, cmeBSBObjectClass, menu,
		XtNleftBitmap,
		 toggled(ix)? (name2? diamond: dot):
			      (name2? no_diamond: None),
		NULL);
	XtAddCallback(wx->w[0], XtNcallback, toggle_callback, (XtPointer)wx);
	if (name2 != NULL) {
	    wx->w[1] = XtVaCreateManagedWidget(
		    name2, cmeBSBObjectClass, menu,
		    XtNleftBitmap, toggled(ix)? no_diamond: diamond,
		    NULL);
	    XtAddCallback(wx->w[1], XtNcallback, toggle_callback,
		    (XtPointer)wx);
	} else {
	    wx->w[1] = NULL;
	}
	return true;
    } else {
	return false;
    }
}

static Widget *font_widgets = NULL;
static Widget other_font;

static void
do_newfont(Widget w _is_unused, XtPointer userdata, XtPointer
	calldata _is_unused)
{
    screen_newfont((char *)userdata, true, false);
}

/**
 * @brief Make the current font bigger or smaller.
 *
 * @param[in] w		Widget
 * @param[in] userdata	"Bigger" or "Smaller"
 * @param[in] calldata	Unused
 */
static void
do_bigger_smaller(Widget w, XtPointer userdata, XtPointer calldata _is_unused)
{
    String p = (String)userdata;
    Cardinal n = 1;

    StepEfont_xaction(w, NULL, &p, &n);
}

/* Called from the "Select Font" button on the font dialog */
static void
font_button_callback(Widget w, XtPointer client_data,
	XtPointer call_data _is_unused)
{
    char *s = XawDialogGetValueString((Widget)client_data);
    if (!s || !*s) {
	return;
    }

    Widget d = find_dialog(dFONT);
    assert(d != NULL);
    XtPopdown(d);
    do_newfont(w, s, NULL);
}

static void
do_otherfont(Widget w _is_unused, XtPointer userdata _is_unused,
	XtPointer calldata _is_unused)
{
    Widget d = find_dialog(dFONT);
    if (d == NULL) {
	d = create_form_popup(dFONT, font_button_callback, NULL, FORM_NO_CC, find_fctx(dFONT));
    }
    popup_popup(d, XtGrabExclusive);
}

/* Initialze the color scheme list. */
static void
scheme_init(void)
{
    char *cm;
    char *label;
    char *scheme;
    struct scheme *s;
    size_t offset = 0;

    cm = get_resource(ResSchemeList);
    if (cm == NULL) {
	return;
    }

    scheme_count = 0;
    while (s_split_dresource(cm, &offset, &label, &scheme) == 1) {
	s = (struct scheme *)XtMalloc(sizeof(struct scheme));
	if (!split_hier(label, &s->label, &s->parents)) {
	    XtFree((XtPointer)s);
	    continue;
	}
	XtFree(label);
	s->scheme = scheme;
	s->next = NULL;
	if (last_scheme != NULL) {
	    last_scheme->next = s;
	} else {
	    schemes = s;
	}
	last_scheme = s;
	scheme_count++;
    }
}

static void
do_newscheme(Widget w _is_unused, XtPointer userdata,
	XtPointer calldata _is_unused)
{
    screen_newscheme((char *)userdata);
}

/* Initialze the code page list. */
static void
codepages_init(void)
{
    char *cm, *cm0;
    char *label;
    char *codepage;
    struct codepage *s;

    cm = get_resource(ResCharsetList);
    if (cm == NULL) {
	return;
    }
    cm = cm0 = XtNewString(cm);

    codepage_count = 0;
    while (split_dresource(&cm, &label, &codepage) == 1) {
	s = (struct codepage *)XtMalloc(sizeof(struct codepage));
	if (!split_hier(label, &s->label, &s->parents)) {
	    XtFree((XtPointer)s);
	    continue;
	}
	s->codepage = XtNewString(codepage);
	s->next = NULL;
	if (last_codepage != NULL) {
	    last_codepage->next = s;
	} else {
	    codepages = s;
	}
	last_codepage = s;
	codepage_count++;
    }
    XtFree(cm0);
}

static void
do_newcodepage(Widget w, XtPointer userdata, XtPointer calldata _is_unused)
{
    /* Change the code page. */
    screen_newcodepage((char *)userdata);
}

/* Called from the "Set Keymap" button on the keymap dialog */
static void
keymap_button_callback(Widget w _is_unused, XtPointer client_data,
	XtPointer call_data _is_unused)
{
    char *s;

    s = XawDialogGetValueString((Widget)client_data);
    if (s != NULL && !*s) {
	s = NULL;
    }

    Widget d = find_dialog(dKEYMAP);
    assert(d != NULL);
    XtPopdown(d);
    keymap_init(s, true);
}

/* Callback from the "Keymap" menu option */
static void
do_keymap(Widget w _is_unused, XtPointer userdata _is_unused,
	XtPointer calldata _is_unused)
{
    Widget d = find_dialog(dKEYMAP);
    if (d == NULL) {
	d = create_form_popup(dKEYMAP, keymap_button_callback, NULL, FORM_NO_WHITE, find_fctx(dKEYMAP));
    }
    popup_popup(d, XtGrabExclusive);
}

/* Callback from the "Idle Command" menu option */
static void
do_idle_command(Widget w _is_unused, XtPointer userdata _is_unused,
	XtPointer calldata _is_unused)
{
    popup_idle();
}

/* Callback from the "Snap" menu option */
static void
do_snap(Widget w _is_unused, XtPointer userdata _is_unused,
	XtPointer calldata _is_unused)
{
    screen_snap_size();
}

/* Called to change telnet modes */
static void
linemode_callback(Widget w _is_unused, XtPointer client_data _is_unused,
	XtPointer call_data _is_unused)
{
    net_linemode();
}

static void
charmode_callback(Widget w _is_unused, XtPointer client_data _is_unused,
	XtPointer call_data _is_unused)
{
    net_charmode();
}

static void
toggle_retry(Widget w _is_unused, XtPointer client_data _is_unused,
	XtPointer call_data _is_unused)
{
    push_macro(AnToggle "(" ResRetry ")");
}

static void
toggle_reconnect(Widget w _is_unused, XtPointer client_data _is_unused,
	XtPointer call_data _is_unused)
{
    push_macro(AnToggle "(" ResReconnect ")");
}

static void
toggle_fullscreen(Widget w _is_unused, XtPointer client_data _is_unused,
	XtPointer call_data _is_unused)
{
    push_macro(AnWindowState "(" KwToggle "," KwFullScreen ")");
}

/* Called to change models */
static void
change_model_callback(Widget w, XtPointer client_data,
	XtPointer call_data _is_unused)
{
    int m = atoi(client_data);
    Widget b;

    screen_remodel(m, 0, 0);
    if (model_num != m) {
	/* It wasn't safe. */
	return;
    }

    switch (model_num) {
    case 2:
	if ((b = find_widget(pMODEL2)) != NULL) {
	    XtVaSetValues(b, XtNleftBitmap, no_diamond, NULL);
	}
	break;
    case 3:
	if ((b = find_widget(pMODEL3)) != NULL) {
	    XtVaSetValues(b, XtNleftBitmap, no_diamond, NULL);
	}
	break;
    case 4:
	if ((b = find_widget(pMODEL4)) != NULL) {
	    XtVaSetValues(b, XtNleftBitmap, no_diamond, NULL);
	}
	break;
    case 5:
	if ((b = find_widget(pMODEL5)) != NULL) {
	    XtVaSetValues(b, XtNleftBitmap, no_diamond, NULL);
	}
	break;
    }
    XtVaSetValues(w, XtNleftBitmap, diamond, NULL);
}

/**
 * @brief Perform a rescale operation, delayed so we don't destroy the menu while we are
 *        executing one of its callbacks.
 * @param[in] closure	How much to scale
 * @param[in] id	Unused
 */
static void
delayed_rescale(XtPointer closure, XtIntervalId *id _is_unused)
{
    do_rescale(atoi(closure), SR_MENU);
}

/**
 * @brief Called to change scale from a menu item
 * @param[in] w			Menu item widget
 * @param[in] client_data	How much to scale
 * @param[in] call_data		Unused
 */
static void
change_scale_callback(Widget w, XtPointer client_data, XtPointer call_data _is_unused)
{
    XtAppAddTimeOut(appcontext, 10L, delayed_rescale, client_data);
}

/* Called to when model changes outside our control. */
static void
menubar_remodel(bool ignored _is_unused)
{
    if (menu_parent == NULL) {
	return;
    }

    /* Set the model buttons. */
    Widget b;
    if ((b = find_widget(pMODEL2)) != NULL) {
	XtVaSetValues(b, XtNleftBitmap,
		(model_num == 2)? diamond: no_diamond, NULL);
    }
    if ((b = find_widget(pMODEL3)) != NULL) {
	XtVaSetValues(b, XtNleftBitmap,
		(model_num == 3)? diamond: no_diamond, NULL);
    }
    if ((b = find_widget(pMODEL4)) != NULL) {
	XtVaSetValues(b, XtNleftBitmap,
		(model_num == 4)? diamond: no_diamond, NULL);
    }
    if ((b = find_widget(pMODEL5)) != NULL) {
	XtVaSetValues(b, XtNleftBitmap,
		(model_num == 5)? diamond: no_diamond, NULL);
    }

    /* Enable/disable the oversize option. */
    if ((b = find_widget(pOVERSIZE)) != NULL) {
	XtVaSetValues(b,
		XtNsensitive, appres.extended_data_stream,
		NULL);
    }

    /* Set the toggle on the extended mode button. */
    if ((b = find_widget(pEXTENDED)) != NULL) {
	XtVaSetValues(b, XtNleftBitmap, appres.extended_data_stream? dot: (Pixmap)NULL, NULL);
    }

    /* Set the 3278/3279 toggles. */
    Widget x;
    if ((x = find_widget(pM3278)) != NULL) {
	XtVaSetValues(x, XtNleftBitmap,
		mode3279 ? no_diamond : diamond,
		NULL);
    }
    if ((x = find_widget(pM3279)) != NULL) {
	XtVaSetValues(x, XtNleftBitmap,
		mode3279 ? diamond : no_diamond,
		NULL);
    }
}

/* Compare a font name to the current emulator font name. */
static bool
is_efont(const char *font_name)
{
    return !strcmp(NO_BANG(font_name), NO_BANG(efontname)) ||
	   !strcmp(NO_BANG(font_name), NO_BANG(full_efontname));
}

/**
 * @brief Add the font-family pullright to the Font menu.
 *
 * @param root Font menu hierarchy.
 */
static void
add_font_family_menu(struct menu_hier *root)
{
    struct font_family *family;
    char *parents[] = { "fontByFamilyOption", NULL };

    for (family = font_families; family != NULL; family = family->next) {
	Widget family_item = XtVaCreateManagedWidget(
		family->name, cmeBSBObjectClass,
		add_menu_hier(root, parents, NULL, 0),
		XtNbackground, fm_background,
		NULL);
	XtAddCallback(family_item, XtNcallback, do_newfont, family->name);
    }
}

/* Create, or re-create the font menu. */
static void
create_font_menu(bool regen, bool even_if_unknown)
{
    Widget t;
    struct font_list *f;
    int ix;
    int count;
    bool families_added = false;

    if (font_menu_root != NULL) {
	if (font_menu_root->menu_shell != NULL) {
	    XtDestroyWidget(font_menu_root->menu_shell);
	}
	free_menu_hier(font_menu_root);
	font_menu_root = NULL;
    }
    Free(font_widgets);

    font_menu_root = (struct menu_hier *)XtCalloc(1, sizeof(struct menu_hier));
    font_menu_root->menu_shell = t = XtVaCreatePopupShell(
	    mFONTS, complexMenuWidgetClass, menu_parent,
	    XtNborderWidth, fm_borderWidth,
	    XtNborderColor, fm_borderColor,
	    XtNbackground, fm_background,
	    NULL);
    count = font_count + 2;
    if (count) {
	font_widgets = (Widget *)XtCalloc(count, sizeof(Widget));
    } else {
	font_widgets = NULL;
    }
    for (f = font_list, ix = 0; f; f = f->next, ix++) {
	Arg args[3];

	if (!families_added && ix == resource_font_count + 1) {
	    add_font_family_menu(font_menu_root);
	    families_added = true;
	}
	XtSetArg(args[0], XtNleftMargin, fm_leftMargin);
	XtSetArg(args[1], XtNrightMargin, fm_rightMargin);
	XtSetArg(args[2], XtNbackground, fm_background);
	font_widgets[ix] = XtVaCreateManagedWidget(
		f->label, cmeBSBObjectClass,
		add_menu_hier(font_menu_root, f->parents, args, 3),
		XtNleftBitmap,
		    is_efont(f->font)? diamond: no_diamond,
		XtNleftMargin, fm_leftMargin,
		XtNrightMargin, fm_rightMargin,
		XtNbackground, fm_background,
		NULL);
	XtAddCallback(font_widgets[ix], XtNcallback, do_newfont, f->font);
    }
    if (!families_added) {
	add_font_family_menu(font_menu_root);
    }

    if (xappres.allow_resize) {
	XtVaCreateManagedWidget(nSPACE, cmeLineObjectClass, t, NULL);
	Widget updown = XtVaCreateManagedWidget(
		"biggerFontOption", cmeBSBObjectClass, t,
		XtNleftMargin, fm_leftMargin,
		XtNrightMargin, fm_rightMargin,
		XtNbackground, fm_background,
		NULL);
	XtAddCallback(updown, XtNcallback, do_bigger_smaller, KwBigger);
	updown = XtVaCreateManagedWidget(
		"smallerFontOption", cmeBSBObjectClass, t,
		XtNleftMargin, fm_leftMargin,
		XtNrightMargin, fm_rightMargin,
		XtNbackground, fm_background,
		NULL);
	XtAddCallback(updown, XtNcallback, do_bigger_smaller, KwSmaller);
    }

    if (!xappres.no_other) {
	if (xappres.allow_resize) {
	    XtVaCreateManagedWidget(nSPACE, cmeLineObjectClass, t, NULL);
	}
	other_font = XtVaCreateManagedWidget(
		"otherFontOption", cmeBSBObjectClass, t,
		NULL);
	XtAddCallback(other_font, XtNcallback, do_otherfont, NULL);
    }

    Widget fonts_option = find_widget(pFONTS);
    if (fonts_option != NULL) {
	XtVaSetValues(fonts_option, XtNmenuName, mFONTS, NULL);
    }
}

/* Called when the host code page changes. */
static void
menubar_codepage(bool ignored _is_unused)
{
    int i;
    struct codepage *s;
    const char *cpname;

    if (!xappres.suppress_font_menu) {
	create_font_menu(false, false);
    }

    /* Update the code page menu. */
    cpname = get_codepage_name();
    for (i = 0, s = codepages; i < codepage_count; i++, s = s->next) {
	XtVaSetValues(codepage_widgets[i],
		XtNleftBitmap,
		(!strcmp(cpname, s->codepage) ||
		 codepage_matches_alias(s->codepage, cpname))?
		    diamond: no_diamond,
		NULL);
    }
}

/* Called when keyboard enable/disable changes. */
static void
menubar_keyboard_disable(bool ignored _is_unused)
{
    Widget b;
    if ((b = find_widget(pREENABLE)) != NULL) {
	XtVaSetValues(b, XtNsensitive, keyboard_disabled(), NULL);
    }
}

/* Called to change emulation modes */
static void
toggle_extended(Widget w _is_unused, XtPointer client_data _is_unused,
	XtPointer call_data _is_unused)
{
    Widget b;
    appres.extended_data_stream = !appres.extended_data_stream;
    if ((b = find_widget(pEXTENDED)) != NULL) {
	XtVaSetValues(b, XtNleftBitmap, appres.extended_data_stream? dot: (Pixmap)NULL, NULL);
    }
    if ((b = find_widget(pOVERSIZE)) != NULL) {
	XtVaSetValues(b,
		XtNsensitive, appres.extended_data_stream,
		NULL);
    }
    if (!appres.extended_data_stream) {
	screen_remodel(model_num, 0, 0);
    }
    screen_extended(appres.extended_data_stream);
}

static void
toggle_m3279(Widget w, XtPointer client_data _is_unused, XtPointer
	call_data _is_unused)
{
    Widget w8 = find_widget(pM3278);
    Widget w9 = find_widget(pM3279);
    if (w8 == NULL || w9 == NULL) {
	return;
    }
    if (w == w8) {
	mode3279 = false;
    } else if (w == w9) {
	mode3279 = true;
    } else {
	return;
    }
    XtVaSetValues(w8, XtNleftBitmap,
	    mode3279 ? no_diamond : diamond,
	    NULL);
    XtVaSetValues(w9, XtNleftBitmap,
	    mode3279 ? diamond : no_diamond,
	    NULL);
    Widget b;
    if ((b = find_widget(pSCHEME)) != NULL) {
	XtVaSetValues(b, XtNsensitive, mode3279, NULL);
    }
    Replace(appres.model, create_model(model_num, mode3279));
    screen_m3279(mode3279);
}

static void
options_menu_init(bool regen, Position x, Position y)
{
    Widget t;
    struct font_list *f;
    struct scheme *s;
    int ix;
    static Widget options_menu_button = NULL;
    Widget dummy_font_menu, dummy_font_element;
    static struct menu_hier *scheme_root = NULL;
    static struct menu_hier *codepage_root = NULL;
    bool any = false;
    Widget w;

    Widget options_menu = find_widget(mOPTIONS);
    if (regen && (options_menu != NULL)) {
	XtDestroyWidget(options_menu);
	options_menu = NULL;
	if (options_menu_button != NULL) {
	    XtDestroyWidget(options_menu_button);
	    options_menu_button = NULL;
	}
    }
    if (options_menu != NULL) {
	if (font_widgets != NULL) {
	    /* Set the current font. */
	    for (f = font_list, ix = 0; f; f = f->next, ix++) {
		XtVaSetValues(font_widgets[ix], XtNleftBitmap,
			is_efont(f->font)? diamond: no_diamond,
			NULL);
	    }
	}
	/* Set the current color scheme. */
	s = schemes;
	for (ix = 0, s = schemes; ix < scheme_count; ix++, s = s->next) {
	    XtVaSetValues(scheme_widgets[ix], XtNleftBitmap,
		    !strcmp(xappres.color_scheme, s->scheme)?
			diamond: no_diamond,
		    NULL);
	}
	return;
    }

    /* Create the shell */
    options_menu = XtVaCreatePopupShell(mOPTIONS, complexMenuWidgetClass, menu_parent, NULL);
    XtVaCreateManagedWidget(nTITLESPACE, cmeLineObjectClass, options_menu, NULL);
    XtAddCallback(options_menu, XtNpopupCallback, mm_popup, NULL);
    XtAddCallback(options_menu, XtNpopdownCallback, mm_popdown, NULL);

    /* Create the "toggles" pullright */
    if (!item_suppressed(options_menu, nTOGGLES)) {
	bool spaced = false;
	Widget keypad_option_button = NULL;
	Widget m3278_button = NULL;
	Widget m3279_button = NULL;
	t = XtVaCreatePopupShell(
		mTOGGLES, complexMenuWidgetClass, menu_parent,
		NULL);
	if (!menubar_buttons) {
	    keypad_option_button = add_menu_itemv(nKEYPAD_TOGGLE, t,
		    toggle_keypad, NULL,
		    NULL,
		    XtNleftBitmap, (xappres.keypad_on || keypad_popped)?
			dot: None,
		    NULL);
	    if (keypad_option_button != NULL) {
		spaced = false;
	    } else {
		spaced = true;
	    }
	}
	toggle_init(t, MONOCASE, "monocaseOption", NULL, &spaced);
	toggle_init(t, CURSOR_BLINK, "cursorBlinkOption", NULL, &spaced);
	toggle_init(t, BLANK_FILL, "blankFillOption", NULL, &spaced);
	toggle_init(t, UNDERSCORE_BLANK_FILL, "underscoreBlankFillOption", NULL, &spaced);
	toggle_init(t, SHOW_TIMING, "showTimingOption", NULL, &spaced);
	toggle_init(t, SCROLL_BAR, "scrollBarOption", NULL, &spaced);
	toggle_init(t, LINE_WRAP, "lineWrapOption", NULL, &spaced);
	toggle_init(t, MARGINED_PASTE, "marginedPasteOption", NULL, &spaced);
	toggle_init(t, OVERLAY_PASTE, "overlayPasteOption", NULL, &spaced);
	toggle_init(t, RECTANGLE_SELECT, "rectangleSelectOption", NULL, &spaced);
	toggle_init(t, CROSSHAIR, "crosshairOption", NULL, &spaced);
	toggle_init(t, VISIBLE_CONTROL, "visibleControlOption", NULL, &spaced);
	toggle_init(t, TYPEAHEAD, "typeaheadOption", NULL, &spaced);
	toggle_init(t, ALWAYS_INSERT, "alwaysInsertOption", NULL, &spaced);
	toggle_init(t, SELECT_URL, "selectUrlOption", NULL, &spaced);
	(void) add_menu_itemv(nRETRY, t,
		    toggle_retry, NULL,
		    &spaced,
		    XtNleftBitmap, appres.retry? dot: (Pixmap)NULL,
		    XtNsensitive, True,
		    NULL);
	(void) add_menu_itemv(nRECONNECT, t,
		    toggle_reconnect, NULL,
		    &spaced,
		    XtNleftBitmap, appres.reconnect? dot: (Pixmap)NULL,
		    XtNsensitive, True,
		    NULL);
	if (!appres.secure) {
	    Widget fullscreen_button = add_menu_itemv(nFULLSCREEN, t,
			toggle_fullscreen, NULL,
			&spaced,
			XtNleftBitmap, fullscreen? dot: (Pixmap)NULL,
			XtNsensitive, True,
			NULL);
	    char *label;
	    XtVaGetValues(fullscreen_button, XtNlabel, &label, NULL);
	    char *sub;
#	    define FULLSCREEN_SUB "%FULLSCREEN%"
	    if ((sub = strstr(label, FULLSCREEN_SUB)) != NULL) {
		unsigned int meta = xkybd_meta_mask();
		unsigned int alt = xkybd_alt_mask();
		const char *mod_name = ((meta != alt) && !alt)? "Meta": "Alt";
		XtVaSetValues(fullscreen_button, XtNlabel,
			txAsprintf("%.*s(%s-F11)%s",
			    (int)(sub - label), label,
			    mod_name,
			    sub + strlen(FULLSCREEN_SUB)),
			NULL);
	    }
	}
	spaced = false;
	toggle_init(t, ALT_CURSOR, "underlineCursorOption",
		"blockCursorOption", &spaced);
	spaced = false;
	Widget linemode_button = add_menu_itemv(nLINEMODE, t,
		linemode_callback, NULL,
		&spaced,
		XtNleftBitmap, linemode? diamond: no_diamond,
		XtNsensitive, IN_NVT,
		NULL);
	Widget charmode_button = add_menu_itemv(nCHARMODE, t,
		charmode_callback, NULL,
		&spaced,
		XtNleftBitmap, linemode? no_diamond: diamond,
		XtNsensitive, IN_NVT,
		NULL);
	if (!appres.interactive.mono) {
	    spaced = false;
	    m3278_button = add_menu_itemv(nM3278, t,
		    toggle_m3279, NULL,
		    &spaced,
		    XtNleftBitmap, mode3279? no_diamond: diamond,
		    XtNsensitive, !PCONNECTED,
		    NULL);
	    m3279_button = add_menu_itemv("m3279Option", t,
		    toggle_m3279, NULL,
		    &spaced,
		    XtNleftBitmap, mode3279? diamond: no_diamond,
		    XtNsensitive, !PCONNECTED,
		    NULL);
	}
	spaced = false;
	Widget extended_button = add_menu_itemv(nEXTENDED, t,
		    toggle_extended, NULL,
		    &spaced,
		    XtNleftBitmap, appres.extended_data_stream? dot: (Pixmap)NULL,
		    XtNsensitive, !PCONNECTED,
		    NULL);
	if (keypad_option_button != NULL ||
	    toggle_widget[MONOCASE].w[0] != NULL ||
	    toggle_widget[CURSOR_BLINK].w[0] != NULL ||
	    toggle_widget[BLANK_FILL].w[0] != NULL ||
	    toggle_widget[SHOW_TIMING].w[0] != NULL ||
	    toggle_widget[SCROLL_BAR].w[0] != NULL ||
	    toggle_widget[LINE_WRAP].w[0] != NULL ||
	    toggle_widget[MARGINED_PASTE].w[0] != NULL ||
	    toggle_widget[RECTANGLE_SELECT].w[0] != NULL ||
	    toggle_widget[CROSSHAIR].w[0] != NULL ||
	    toggle_widget[VISIBLE_CONTROL].w[0] != NULL ||
	    toggle_widget[ALT_CURSOR].w[0] != NULL ||
	    toggle_widget[ALWAYS_INSERT].w[0] != NULL ||
	    toggle_widget[UNDERSCORE_BLANK_FILL].w[0] != NULL ||
	    linemode_button != NULL ||
	    charmode_button != NULL ||
	    m3278_button != NULL ||
	    m3279_button != NULL ||
	    extended_button != NULL) {

	    XtVaCreateManagedWidget(
		    nTOGGLES, cmeBSBObjectClass, options_menu,
		    XtNrightBitmap, arrow,
		    XtNmenuName, mTOGGLES,
		    NULL);
	    any = true;
	} else {
	    XtDestroyWidget(t);
	}
    }

    if (!xappres.suppress_font_menu &&
	    !item_suppressed(options_menu, nFONTS)) {
	/* Create the "fonts" pullright */

	/*
	 * Create a dummy menu with the well-known name, so we can get
	 * the values of background, borderWidth, borderColor and
	 * leftMargin from its resources.
	 */
	dummy_font_menu = XtVaCreatePopupShell(
		mFONTS, complexMenuWidgetClass, menu_parent,
		NULL);
	dummy_font_element =  XtVaCreateManagedWidget(
		"entry", cmeBSBObjectClass, dummy_font_menu,
		XtNleftBitmap, no_diamond,
		NULL);
	XtRealizeWidget(dummy_font_menu);
	XtVaGetValues(dummy_font_menu,
		XtNborderWidth, &fm_borderWidth,
		XtNborderColor, &fm_borderColor,
		XtNbackground, &fm_background,
		NULL);
	XtVaGetValues(dummy_font_element,
		XtNleftMargin, &fm_leftMargin,
		XtNrightMargin, &fm_rightMargin,
		NULL);
	XtDestroyWidget(dummy_font_menu);

	(void) XtVaCreateManagedWidget(
		nFONTS, cmeBSBObjectClass, options_menu,
		XtNrightBitmap, arrow,
		NULL);
	create_font_menu(regen, true);
	any = true;
    }

    /* Create the "Snap" option. */
    if (!item_suppressed(options_menu, nSNAP)) {
	any |= add_menu_itemv(nSNAP, options_menu,
		do_snap, NULL,
		NULL,
		XtNsensitive, snap_enabled,
		NULL) != NULL;
    }

    /* Create the "models" pullright */
    if (!item_suppressed(options_menu, nMODELS)) {
	t = XtVaCreatePopupShell(
		mMODELS, complexMenuWidgetClass, menu_parent,
		NULL);
	Widget model_2_button = add_menu_itemv(nMODEL2, t,
		change_model_callback, "2",
		NULL,
		XtNleftBitmap, (model_num == 2)? diamond: no_diamond,
		NULL);
	Widget model_3_button = add_menu_itemv(nMODEL3, t,
		change_model_callback, "3",
		NULL,
		XtNleftBitmap, (model_num == 3)? diamond: no_diamond,
		NULL);
	Widget model_4_button = add_menu_itemv(nMODEL4, t,
		change_model_callback, "4",
		NULL,
		XtNleftBitmap, (model_num == 4)? diamond: no_diamond,
		NULL);
	Widget model_5_button = add_menu_itemv(nMODEL5, t,
		change_model_callback, "5",
		NULL,
		XtNleftBitmap, (model_num == 5)? diamond: no_diamond,
		NULL);
	Widget oversize_button = add_menu_itemv("oversizeOption", t,
		do_oversize_popup, NULL,
		NULL,
		XtNsensitive, appres.extended_data_stream,
		NULL);
	if (model_2_button != NULL ||
	    model_3_button != NULL ||
	    model_4_button != NULL ||
	    model_5_button != NULL ||
	    oversize_button != NULL) {
	    (void) XtVaCreateManagedWidget(
		    nMODELS, cmeBSBObjectClass, options_menu,
		    XtNrightBitmap, arrow,
		    XtNmenuName, mMODELS,
		    XtNsensitive, !PCONNECTED,
		    NULL);
	    any = true;
	} else {
	    XtDestroyWidget(t);
	}
    }

    if (!item_suppressed(options_menu, nSCALE)) {
	t = XtVaCreatePopupShell(
		mSCALE, complexMenuWidgetClass, menu_parent,
		NULL);
	int s = rescale(100);
	if ((int)(add_menu_itemv(nSCALE100, t, change_scale_callback, "100", NULL,
			XtNleftBitmap, (s == 100)? diamond: no_diamond,
			NULL) != NULL) |
		(int)(add_menu_itemv(nSCALE125, t, change_scale_callback, "125", NULL,
				XtNleftBitmap, (s == 125)? diamond: no_diamond,
				NULL) != NULL) |
		(int)(add_menu_itemv(nSCALE150, t, change_scale_callback, "150", NULL,
				XtNleftBitmap, (s == 150)? diamond: no_diamond,
				NULL) != NULL) |
		(int)(add_menu_itemv(nSCALE200, t, change_scale_callback, "200", NULL,
				XtNleftBitmap, (s == 200)? diamond: no_diamond,
				NULL) != NULL) |
		(int)(add_menu_itemv(nSCALE250, t, change_scale_callback, "250", NULL,
				XtNleftBitmap, (s == 250)? diamond: no_diamond,
				NULL) != NULL) |
		(int)(add_menu_itemv(nSCALE_OTHER, t, do_ascale_popup, NULL, NULL, NULL) != NULL)) {
	    (void) XtVaCreateManagedWidget(
		    nSCALE, cmeBSBObjectClass, options_menu,
		    XtNrightBitmap, arrow,
		    XtNmenuName, mSCALE,
		    NULL);
	    any = true;
	} else {
	    XtDestroyWidget(t);
	}
    }

    /* Create the "colors" pullright */
    if (scheme_count && !item_suppressed(options_menu, nSCHEME)) {

	Replace(scheme_widgets, (Widget *)XtCalloc(scheme_count, sizeof(Widget)));
	if (scheme_root != NULL) {
	    free_menu_hier(scheme_root);
	}
	scheme_root = (struct menu_hier *)XtCalloc(1,
		sizeof(struct menu_hier));
	scheme_root->menu_shell = XtVaCreatePopupShell(
		mSCHEME, complexMenuWidgetClass, menu_parent,
		NULL);
	s = schemes;
	for (ix = 0, s = schemes; ix < scheme_count; ix++, s = s->next) {
	    scheme_widgets[ix] = XtVaCreateManagedWidget(
		    s->label, cmeBSBObjectClass,
		    add_menu_hier(scheme_root, s->parents, NULL, 0),
		    XtNleftBitmap,
			!strcmp(xappres.color_scheme, s->scheme)?
			    diamond: no_diamond,
		    NULL);
		XtAddCallback(scheme_widgets[ix], XtNcallback, do_newscheme,
			s->scheme);
	}
	(void) XtVaCreateManagedWidget(
		nSCHEME, cmeBSBObjectClass, options_menu,
		XtNrightBitmap, arrow,
		XtNmenuName, mSCHEME,
		XtNsensitive, mode3279,
		NULL);
	any = true;
    }

    /* Create the "code page" pullright */
    if (codepage_count && !item_suppressed(options_menu, nCODEPAGE)) {
	struct codepage *cs;
	const char *cpname;

	if (codepage_root != NULL) {
	    free_menu_hier(codepage_root);
	}
	codepage_root = (struct menu_hier *)XtCalloc(1,
		sizeof(struct menu_hier));
	codepage_root->menu_shell = XtVaCreatePopupShell(
		mCODEPAGE, complexMenuWidgetClass, menu_parent,
		NULL);

	cpname = get_codepage_name();
	Replace(codepage_widgets, (Widget *)XtCalloc(codepage_count, sizeof(Widget)));
	for (ix = 0, cs = codepages; ix < codepage_count; ix++, cs = cs->next) {
	    t = add_menu_hier(codepage_root, cs->parents, NULL, 0);
	    codepage_widgets[ix] = XtVaCreateManagedWidget(
		    cs->label, cmeBSBObjectClass, t,
		    XtNleftBitmap,
		    (!strcmp(cpname, cs->codepage) ||
		     codepage_matches_alias(cs->codepage, cpname))?
			diamond: no_diamond,
		    NULL);
	    XtAddCallback(codepage_widgets[ix], XtNcallback, do_newcodepage,
		    cs->codepage);
	}

	XtVaCreateManagedWidget(
		nCODEPAGE, cmeBSBObjectClass, options_menu,
		XtNrightBitmap, arrow,
		XtNmenuName, mCODEPAGE,
		NULL);
	any = true;
    }

    /* Create the "keymap" option */
    if (!xappres.no_other) {
	w = add_menu_itemv("keymapOption", options_menu,
		do_keymap, NULL,
		NULL,
		NULL);
	any |= (w != NULL);
    }

    /* Create the "display keymap" option */
    w = add_menu_itemv("keymapDisplayOption", options_menu,
	    do_keymap_display, NULL,
	    NULL,
	    NULL);
    any |= (w != NULL);

    /* Create the "Idle Command" option */
    if (!appres.secure) {
	any |= add_menu_itemv(nIDLE, options_menu,
		do_idle_command, NULL,
		NULL,
		XtNsensitive, IN_3270,
		NULL) != NULL;
    }

    if (any) {
	if (menubar_buttons) {
	    options_menu_button = XtVaCreateManagedWidget(
		    "optionsMenuButton", menuButtonWidgetClass, menu_parent,
		    XtNx, x,
		    XtNy, y,
		    XtNwidth, KEY_WIDTH,
		    XtNheight, KEY_HEIGHT,
		    XtNmenuName, mOPTIONS,
		    NULL);
	}
    } else {
	XtDestroyWidget(options_menu);
	options_menu = NULL;
    }
}

/*
 * Change a menu checkmark
 */
void
menubar_retoggle(toggle_index_t ix)
{
    if (toggle_widget[ix].w[0] != NULL) {
	XtVaSetValues(toggle_widget[ix].w[0],
		XtNleftBitmap, toggled(ix)? (toggle_widget[ix].w[1]? diamond:
		                                                     dot):
		                            None,
		NULL);
    }
    if (toggle_widget[ix].w[1] != NULL) {
	XtVaSetValues(toggle_widget[ix].w[1],
		XtNleftBitmap, toggled(ix)? no_diamond: diamond,
		NULL);
    }
}

/**
 * Enable or disable the Snap option.
 */
void
menubar_snap_enable(bool enable)
{
    snap_enabled = enable;
    Widget b;
    if ((b = find_widget(pSNAP)) != NULL) {
	XtVaSetValues(b, XtNsensitive, enable, NULL);
    }
}

/**
 * Enable or disable the keypad button.
 *
 * @param[in] sensitive		true if enabled
 */
void
menubar_keypad_sensitive(bool sensitive)
{
    keypad_sensitive = sensitive;
    Widget b = find_widget(nKEYPAD);
    if (b != NULL) {
	XtVaSetValues(b, XtNsensitive, sensitive, NULL);
    }
}

void
HandleMenu_xaction(Widget w _is_unused, XEvent *event, String *params,
    Cardinal *num_params)
{
    String p;

    xaction_debug(HandleMenu_xaction, event, params, num_params);
    if (xcheck_usage(HandleMenu_xaction, *num_params, 1, 2) < 0) {
	return;
    }
    if (!CONNECTED || *num_params == 1) {
	p = params[0];
    } else {
	p = params[1];
    }
    Widget m;
    if ((m = find_widget(p)) == NULL) {
	return;
    }

    /* Manage the menu label and the line under it. */
    Widget label = XtNameToWidget(m, "menuLabel");
    if (label != NULL) {
	XtManageChild(label);
    }
    Widget line = XtNameToWidget(m, nTITLESPACE);
    if (line != NULL) {
	XtManageChild(line);
    }

    /* Make sure they don't get removed when the menu pops up. */
    menu_popup_from_ctrl_click = true;

    XtCallActionProc(menu_parent, "XawPositionComplexMenu", event, &p, 1);
    XtCallActionProc(menu_parent, "MenuPopup", event, &p, 1);
}

static void
screensave_option(Widget w _is_unused, XtPointer client_data _is_unused,
	XtPointer call_data _is_unused)
{
    stmenu_popup(STMP_AS_IS);
}

/* Extended toggle notification. */
static void
menubar_toggle_notify(const char *name, enum resource_type type, void **value, ia_t ia, unsigned flags)
{
    if (!strcasecmp(name, ResRetry)) {
	Widget b;
	if ((b = find_widget(pRETRY)) != NULL) {
	    XtVaSetValues(b, XtNleftBitmap, *(bool *)value ? dot : None, NULL);
	}
    } else if (!strcasecmp(name, ResReconnect)) {
	Widget b;
	if ((b = find_widget(pRECONNECT)) != NULL) {
	    XtVaSetValues(b, XtNleftBitmap, *(bool *)value ? dot : None, NULL);
	}
    }
}

/**
 * @brief Change the value of the window scale.
 *
 * @param[in] name	Name of resource (ignored)
 * @param[in] value	New value
 * @param[in] flags	Flags
 * @param[in] ia	Trigger for action
 *
 * @returns toggle_upcall_ret_t
 */
static toggle_upcall_ret_t
toggle_scale(const char *name _is_unused, const char *value, unsigned flags, ia_t ia)
{
    unsigned percent = 100;

    if (value != NULL && *value) {
	unsigned dpi;
	bool clamped = false;
	enum sc_result rv = scale_to_percent(value, &percent, &dpi, &clamped);
	if (rv < 0 || clamped) {
	    popup_an_error((rv < 0)? "Invalid scale syntax": "Scale value out of range");
	    return TU_FAILURE;
	}
    }
    if (!screen_safe_to_reconfigure()) {
	popup_an_error("%s(%s): Screen reconfiguration already pending", AnSet, ResScale);
	return TU_FAILURE;
    }

    do_rescale(percent, SR_TOGGLE);
    return TU_SUCCESS;
}

/**
 * @brief Canonical representation of the window scale, for toggle operations.
 *
 * @param[in] res	Current resource value (ignored)
 *
 * @returns Canonical representation
 */
static const char *
canonical_scale(const char *res)
{
    return txAsprintf("%u%%", screen_get_scale());
}

/**
 * @brief The screen is now unsafe (or safe again) for reconfiguration.
 *
 * @param[in] is_unsafe	True if screen reconfiguration is unsafe.
 */
static void
menubar_unsafe(bool is_unsafe)
{
    Widget b = find_widget(pFONTS);
    if (b != NULL) {
	XtVaSetValues(b, XtNsensitive, !is_unsafe, NULL);
    }
    if ((b = find_widget(pMODELS)) != NULL) {
	XtVaSetValues(b, XtNsensitive, !PCONNECTED && !is_unsafe, NULL);
    }
    if ((b = find_widget(pCODEPAGE)) != NULL) {
	XtVaSetValues(b, XtNsensitive, !is_unsafe, NULL);
    }
    if ((b = find_widget(pEXTENDED)) != NULL) {
	XtVaSetValues(b, XtNsensitive, !PCONNECTED && !is_unsafe, NULL);
    }
}

/**
 * @brief The main window is moving. Move the dialogs.
 *
 * @param[in] moving	Ignored
 */
static void
menubar_moving(bool moving _is_unused)
{
    for (unsigned int i = 0; i < array_count(dialogs); i++) {
	Widget w = find_dialog(dialogs[i].name);
	if (w != NULL && form_popped_up(dialogs[i].fctx)) {
	    XtPopdown(w);
	    popup_popup(w, XtGrabExclusive);
	}
    }
}

/**
 * Menu module registration.
 */
void
menubar_register(void)
{
    static action_table_t actions[] = {
	{ AnSave, Save_action, ACTION_KE }
    };

    register_actions(actions, array_count(actions));

    /* Register interest in state transtions. */
    register_schange(ST_3270_MODE, menubar_in3270);
    register_schange(ST_LINE_MODE, menubar_linemode);
    register_schange_ordered(ST_CONNECT, menubar_connect, ORDER_LAST);
    register_schange(ST_PRINTER, menubar_printer);
    register_schange(ST_REMODEL, menubar_remodel);
    register_schange(ST_CODEPAGE, menubar_codepage);
    register_schange(ST_KBD_DISABLE, menubar_keyboard_disable);
    register_schange(ST_SECURE, menubar_secure);
    register_schange(ST_FULLSCREEN, menubar_fullscreen);
    register_schange(ST_UNSAFE, menubar_unsafe);
    register_schange(ST_MOVING, menubar_moving);

    /* Register our togles. */
    register_extended_toggle(ResScale, toggle_scale, NULL, canonical_scale, (void **)&appres.interactive.scale, XRM_STRING);

    /* Register for extended toggle notifications. */
    register_extended_toggle_notify(menubar_toggle_notify);
}
