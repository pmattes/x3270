/*
 * Copyright (c) 2000-2026 Paul Mattes.
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions are met:
 *     * Redistributions of source code must retain the above copyright
 *       notice, this list of conditions and the following disclaimer.
 *     * Redistributions in binary form must reproduce the above copyright
 *       notice, this list of conditions and the following disclaimer in the
 *       documentation and/or other materials provided with the distribution.
 *     * Neither the names of Paul Mattes nor the names of his contributors
 *       may be used to endorse or promote products derived from this software
 *       without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY PAUL MATTES "AS IS" AND ANY EXPRESS OR IMPLIED
 * WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES OF
 * MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO
 * EVENT SHALL PAUL MATTES BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
 * SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
 * PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS;
 * OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY,
 * WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR
 * OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF
 * ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */

/*
 *	screen.c
 *		A curses-based 3270 Terminal Emulator
 *		Screen drawing
 */

#include "globals.h"

#include <assert.h>
#include <errno.h>
#include <signal.h>
#include <sys/ioctl.h>
#include "appres.h"
#include "3270ds.h"
#include "resources.h"
#include "ctlr.h"
#include "toggles.h"

#include "actions.h"
#include "codepage.h"
#include "ctlrc.h"
#include "cmenubar.h"
#include "cstatus.h"
#include "glue.h"
#include "host.h"
#include "keymap.h"
#include "kybd.h"
#include "names.h"
#include "popups.h"
#include "product.h"
#include "query.h"
#include "screen.h"
#include "see.h"
#include "status.h"
#include "stripdelay.h"
#include "task.h"
#include "telnet.h"
#include "toupper.h"
#include "trace.h"
#include "txa.h"
#include "unicodec.h"
#include "utf8.h"
#include "utils.h"
#include "xio.h"
#include "xscroll.h"

#include "cscreen.h"

/*
 * The usual x3270 COLS variable (current number of columns in the 3270
 * display) is called cCOLS in c3270, to avoid a conflict with curses COLS (the
 * number of columns on the physical termal). For c3270, globals.h #defines
 * COLS as cCOLS, so common code can use COLS transparently -- everywhere but
 * here. In this module, we #undef COLS, after #including globals.h but before
 * #including curses.h, and we use (curses) COLS and (c3270) cCOLS explicitly.
 */
#undef COLS

#if defined(CURSES_WIDE) /*[*/
# include <wchar.h>
# define NCURSES_WIDECHAR 1
#endif /*]*/

#if defined(HAVE_NCURSESW_NCURSES_H) /*[*/
# include <ncursesw/ncurses.h>
#elif defined(HAVE_NCURSES_NCURSES_H) /*][*/
# include <ncurses/ncurses.h>
#elif defined(HAVE_NCURSES_H) /*][*/
# include <ncurses.h>
#else /*][*/
# include <curses.h>
#endif /*]*/
#if defined(HAVE_NCURSESW_TERM_H) /*[*/
# include <ncursesw/term.h>
#elif defined(HAVE_NCURSES_TERM_H) /*][*/
# include <ncurses/term.h>
#elif defined(HAVE_TERM_H) /*][*/
# include <term.h>
#endif /*]*/

#if defined(HAVE_WCHAR) /*[*/
# define CURSES_WIDE 1
#endif /*]*/

/* Curses' 'COLS' becomes cursesCOLS, to remove any ambiguity. */
#define cursesCOLS	COLS
#define cursesLINES	LINES

#define STATUS_SCROLL_START_MS	1500
#define STATUS_SCROLL_MS	100
#define STATUS_PUSH_MS		5000

#define CM (60*10)	/* csec per minute */

/* Delay for meta-escape mode. */
#define ME_DELAY	25L

#if !defined(HAVE_TIPARM) /*[*/
#define tiparm		tparm
#endif /*]*/

#define WONT_FIT	"c3270 won't fit in a terminal with %d rows and %d columns.\nMinimum is %d rows and %d columns."

typedef int curses_color;
typedef int curses_attr;
typedef int host_color_ix;
typedef int color_pair;

static color_pair cp[256][256];

typedef struct {
    curses_attr attrs;
    color_pair pair;
} attr_pair_t;

static curses_color cmap8[16] = {
    COLOR_BLACK,	/* neutral black */
    COLOR_BLUE,		/* blue */
    COLOR_RED,		/* red */
    COLOR_MAGENTA,	/* pink */
    COLOR_GREEN,	/* green */
    COLOR_CYAN,		/* turquoise */
    COLOR_YELLOW,	/* yellow */
    COLOR_WHITE,	/* neutral white */

    COLOR_BLACK,	/* black */ /* alas, this may be gray */
    COLOR_BLUE,		/* deep blue */
    COLOR_YELLOW,	/* orange */
    COLOR_MAGENTA,	/* purple */
    COLOR_GREEN,	/* pale green */
    COLOR_CYAN,		/* pale turquoise */
    COLOR_BLACK,	/* gray */
    COLOR_WHITE		/* white */
};

static curses_color cmap8_rv[16] = {
    COLOR_WHITE,	/* neutral black (reversed) */
    COLOR_BLUE,		/* blue */
    COLOR_RED,		/* red */
    COLOR_MAGENTA,	/* pink */
    COLOR_GREEN,	/* green */
    COLOR_CYAN,		/* turquoise */
    COLOR_YELLOW,	/* yellow */
    COLOR_BLACK,	/* neutral white (reversed) */

    COLOR_BLACK,	/* black */ /* alas, this may be gray */
    COLOR_BLUE,		/* deep blue */
    COLOR_YELLOW,	/* orange */
    COLOR_MAGENTA,	/* purple */
    COLOR_GREEN,	/* pale green */
    COLOR_CYAN,		/* pale turquoise */
    COLOR_BLACK,	/* gray */
    COLOR_WHITE		/* white */
};

static curses_color cmap16[16] = {
    COLOR_BLACK,	/* neutral black */
    8 + COLOR_BLUE,	/* blue */
    COLOR_RED,		/* red */
    8 + COLOR_MAGENTA,	/* pink */
    8 + COLOR_GREEN,	/* green */
    8 + COLOR_CYAN,	/* turquoise */
    8 + COLOR_YELLOW,	/* yellow */
    8 + COLOR_WHITE,	/* neutral white */

    COLOR_BLACK,	/* black */ /* alas, this may be gray */
    COLOR_BLUE,		/* deep blue */
    8 + COLOR_RED,	/* orange */
    COLOR_MAGENTA,	/* purple */
    COLOR_GREEN,	/* pale green */
    COLOR_CYAN,		/* pale turquoise */
    COLOR_WHITE,	/* gray */
    8 + COLOR_WHITE	/* white */
};

static curses_color cmap16_rv[16] = {
    8 + COLOR_WHITE,	/* neutral black (reversed) */
    COLOR_BLUE,		/* blue */
    COLOR_RED,		/* red */
    8 + COLOR_MAGENTA,	/* pink */
    COLOR_GREEN,	/* green */
    COLOR_CYAN,		/* turquoise */
    COLOR_YELLOW,	/* yellow */
    COLOR_BLACK,	/* neutral white (reversed) */

    COLOR_BLACK,	/* black */ /* alas, this may be gray */
    COLOR_BLUE,		/* deep blue */
    8 + COLOR_RED,	/* orange */
    COLOR_MAGENTA,	/* purple */
    8 + COLOR_GREEN,	/* pale green */
    8 + COLOR_CYAN,	/* pale turquoise */
    8 + COLOR_WHITE,	/* gray */
    8 + COLOR_WHITE	/* white */
};

static curses_color *cmap = cmap8;
static curses_attr cattrmap[16] = {
    A_NORMAL, A_NORMAL, A_NORMAL, A_NORMAL,
    A_NORMAL, A_NORMAL, A_NORMAL, A_NORMAL,
    A_NORMAL, A_NORMAL, A_NORMAL, A_NORMAL,
    A_NORMAL, A_NORMAL, A_NORMAL, A_NORMAL
};
static int defcolor_offset = 0;

static host_color_ix field_color_map[4] = {
    HOST_COLOR_GREEN,	/* default */
    HOST_COLOR_RED,	/* intensified */
    HOST_COLOR_BLUE,	/* protected */
    HOST_COLOR_WHITE,	/* protected, intensified */
};

static curses_attr field_cattrmap[4] = {
    A_NORMAL, A_NORMAL, A_NORMAL, A_NORMAL
};

static curses_color bg_color = COLOR_BLACK;
static attr_pair_t defattr = { A_NORMAL, 0 };
static attr_pair_t xhattr = { A_NORMAL, 0 };
static int rgb_color_index = 16;

static ioid_t input_id = NULL_IOID;

static int rmargin;

int curs_set_state = -1;
bool cursor_enabled = true;

enum ts me_mode = TS_AUTO;
enum ts ab_mode = TS_AUTO;

#if defined(C3270_80_132) /*[*/
struct screen_spec {
    int rows, cols;
    char *mode_switch;
} screen_spec[2];
# define IS_80_132	(screen_spec[false].mode_switch != NULL || screen_spec[true].mode_switch != NULL)
static void parse_screen_spec(const char *str, struct screen_spec *spec);
static void swap_screens(bool alt);
#else /*][*/
# define IS_80_132	false
#endif /*]*/

static struct {
    char *name;
    curses_color index;
} cc_name[] = {
    { "black",			COLOR_BLACK },
    { "red",			COLOR_RED },
    { "green",			COLOR_GREEN },
    { "yellow",			COLOR_YELLOW },
    { "blue",			COLOR_BLUE },
    { "magenta",    		COLOR_MAGENTA },
    { "cyan",			COLOR_CYAN },
    { "white",			COLOR_WHITE },
    { "intensified-black",	8 + COLOR_BLACK },
    { "intensified-red",	8 + COLOR_RED },
    { "intensified-green",	8 + COLOR_GREEN },
    { "intensified-yellow",	8 + COLOR_YELLOW },
    { "intensified-blue",	8 + COLOR_BLUE },
    { "intensified-magenta",    8 + COLOR_MAGENTA },
    { "intensified-cyan",	8 + COLOR_CYAN },
    { "intensified-white",	8 + COLOR_WHITE },
    { NULL,			0 }
};

static host_color_ix crosshair_color = HOST_COLOR_PURPLE;
static bool curses_alt = false;
#if defined(HAVE_USE_DEFAULT_COLORS) /*[*/
static bool default_colors = false;
#endif /*]*/

static ioid_t disabled_done_id = NULL_IOID;

static bool init2_done;
#if defined(HAVE_RESIZETERM) /*[*/
static int sigwinch_pipe[2];
#endif /*]*/
static int pending_rows;
static int pending_cols;
static int minimum_rows;
static int minimum_cols;

static int orig_model_num;
static int orig_ov_rows;
static int orig_ov_cols;
static bool orig_ov_auto;

/* Layered OIA messages. */
static char *disabled_msg = NULL;	/* layer 0 (top) */
static char *scrolled_msg = NULL;	/* layer 1 */
static char *info_msg = NULL;		/* layer 2 */
static char *other_msg = NULL;		/* layer 3 */
static host_color_ix other_color;	/* layer 3 color */

static char *info_base_msg = NULL;	/* original info message (unscrolled) */

/* Terminfo state. */
static struct {
    int colors;		/* number of colors */
    char *op;		/* original pair (restore color) */
    char *setaf;	/* set foreground */
    char *sgr;		/* set graphic rendition */
    char *sgr0;		/* reset graphic rendition */
    bool bold;		/* use bold SGR for certain colors */
} ti;

static enum { MS_UNINITIALIZED, MS_PRESENT, MS_ABSENT } mouse_state = MS_UNINITIALIZED;
static const char *mouse_state_name[] = { "uninitialized", "true", "false" };
static enum { CM_NONE, CM_8COLOR, CM_RGB, CM_CUBE } color_mode = CM_NONE;
static const char *color_mode_name[] = { "none", "8-color", "rgb", "color-cube" };

static void kybd_input(iosrc_t fd, ioid_t id);
static void kybd_input2(int k, ucs4_t ucs4, int alt);
static void draw_oia(void);
static void status_connect(bool ignored);
static void status_3270_mode(bool ignored);
static void status_printer(bool on);
static color_pair get_color_pair(int fg, int bg);
static attr_pair_t color_from_fa(unsigned char);
static void display_linedraw(ucs4_t ucs);
static void display_ge(unsigned char ebc, attr_pair_t *attrs);
static void init_user_colors(void);
static void screen_init2(void);

static action_t Redraw_action;

static void
screen_fatal(const char *fmt, ...)
{
    va_list ap;
    char *buf;

    if (!isendwin()) {
	endwin();
    }
    fflush(stdout);
    fflush(stderr);
    va_start(ap, fmt);
    buf = Vasprintf(fmt, ap);
    va_end(ap);
    vtrace(TC_UI, "Fatal error: %s\n", buf);
    fprintf(stderr, "\nFatal error: %s\n", buf);
    x3270_exit(1);
}

/*
 * Crosshair color init.
 */
static void
crosshair_color_init(void)
{
    int c;

    if (appres.interactive.crosshair_color != NULL) {
	c = decode_host_color(appres.interactive.crosshair_color);
	if (c >= 0) {
	    crosshair_color = c;
	    return;
	} else {
	    xs_warning("Invalid %s: %s", ResCrosshairColor,
		    appres.interactive.crosshair_color);
	}
    }
    crosshair_color = HOST_COLOR_PURPLE;
}

#if defined(HAVE_RESIZETERM) /*[*/
/* Store new LINES/COLUMNS environment variables. */
static void
putenv_rows_cols(int rows, int cols)
{
    static char *last_rows = NULL;
    static char *last_cols = NULL;
    char *p_rows = Asprintf("LINES=%d", rows);
    char *p_cols = Asprintf("COLUMNS=%d", cols);

    putenv(p_rows);
    putenv(p_cols);
    if (last_rows != NULL) {
	Free(last_rows);
    }
    if (last_cols != NULL) {
	Free(last_cols);
    }
    last_rows = p_rows;
    last_cols = p_cols;
}

/* SIGWINCH signal handler. */
static void
sigwinch_handler(int ignored)
{
    /* Restore the handler. */
    signal(SIGWINCH, sigwinch_handler);

    /* Process it synchronously. */
    if (write(sigwinch_pipe[1], "s", 1) < 0) {
	vtrace(TC_UI, "sigwinch_handler: write: %s\n", strerror(errno));
    }
}

static bool
check_resize(int rows, int cols, const char *why)
{
    if (rows < minimum_rows || cols < minimum_cols) {
	popup_an_error(WONT_FIT, rows, cols, minimum_rows, minimum_cols);
	return false;
    }
    return true;
}

/*
 * Apply new screen dimensions.
 * Returns true for success, false for failure.
 */
static bool
screen_resize(int rows, int cols, const char *why)
{
    vtrace(TC_UI, "screen_resize(%s) %d rows %d cols\n", why, rows, cols);
    if (!check_resize(rows, cols, "screen_resize")) {
	return false;
    }
    putenv_rows_cols(rows, cols);
    if (resizeterm(rows, cols) == ERR) {
	screen_fatal("resizeterm failed");
    }
    set_status_row(rows, maxROWS);
    screen_disp(false);
    return true;
}

/* Synchronous SIGWINCH handler. */
static void
sigwinch_sync(iosrc_t fd _is_unused, ioid_t id _is_unused)
{
    char buf;
    struct winsize winsize;

    if (read(sigwinch_pipe[0], &buf, 1) < 0) {
	vtrace(TC_UI, "read(sigwinch_pipe): %s\n", strerror(errno));
	return;
    }

    if (ioctl(0, TIOCGWINSZ, &winsize) < 0) {
	vtrace(TC_UI, "ioctl(TIOCGWINSIZ) failed: %s\n", strerror(errno));
	return;
    }

    vtrace(TC_UI, "SIGWINCH %d rows %d cols", winsize.ws_row, winsize.ws_col);

    if (!IS_80_132) {
	if (!(init2_done && !isendwin() && screen_resize(winsize.ws_row, winsize.ws_col, "SIGWINCH"))) {
	    /* Not ready yet, not currently in window mode, or failed: Defer until later. */
	    vtrace(TC_UI, ", deferring");
	    pending_rows = winsize.ws_row;
	    pending_cols = winsize.ws_col;
	    putenv_rows_cols(pending_rows, pending_cols);
	}
	vtrace(TC_UI, "\n");
    } else {
	if (!isendwin()) {
	    vtrace(TC_UI, ", refreshing");
	    clearok(stdscr, TRUE);
	    refresh();
	}
	vtrace(TC_UI, "\n");
    }
}
#endif /*]*/

/* Do setup that has to happen before any other curses calls. */
void
screen_pre_init(void)
{
}

/* Initialize the screen. */
void
screen_init(void)
{
    setupterm(NULL, fileno(stdout), NULL);
#if !defined(NCURSES_VERSION) /*[*/
    if (cursesLINES == 0 || cursesCOLS == 0) {
	cursesLINES = lines;
	cursesCOLS = columns;
    }
#endif /*]*/

    menu_init();

#if defined(C3270_80_132) /*[*/
    /* Parse altscreen/defscreen. */
    if ((appres.c3270.altscreen != NULL) ^ (appres.c3270.defscreen != NULL)) {
	screen_fatal("Must specify both altscreen and defscreen");
    }
    if (appres.c3270.altscreen != NULL) {
	parse_screen_spec(appres.c3270.altscreen, &screen_spec[true]);
	if (screen_spec[true].rows < MODEL_5_ROWS || screen_spec[true].cols < MODEL_5_COLS) {
	    screen_fatal("Rows and/or cols too small on alternate screen (minimum %dx%d)",
		    MODEL_5_ROWS, MODEL_5_COLS);
	}
	parse_screen_spec(appres.c3270.defscreen, &screen_spec[false]);
	if (screen_spec[false].rows < MODEL_2_ROWS || screen_spec[false].cols < MODEL_2_COLS) {
	    screen_fatal("Rows and/or cols too small on default screen (minimum %dx%d)",
		    MODEL_2_ROWS, MODEL_2_COLS);
	}
    }
#endif /*]*/

    /*
     * See about keyboard Meta-key behavior.
     *
     * Note: Formerly, "auto" meant to use the terminfo 'km' capability (if
     * set, then disable metaEscape).  But popular terminals like the
     * Linux console and xterms are actually configurable, though they have
     * fixed terminfo capabilities.  It is harmless to enable metaEscape
     * when the terminal supports it, so the default is now 'on'.
     *
     * Setting the high bit for the Meta key is a pretty achaic idea, IMO,
     * so we no loger support it.
     */
    if (!ts_value(appres.c3270.meta_escape, &me_mode))
	popup_an_error("Invalid %s value: '%s', assuming 'auto'\n",
		ResMetaEscape, appres.c3270.meta_escape);
    if (me_mode == TS_AUTO) {
	me_mode = TS_ON;
    }

    /*
     * If they don't want ACS and they're not in a UTF-8 locale, switch
     * to ASCII-art mode for box drawing.
     */
    if (
#if defined(CURSES_WIDE) /*[*/
	!appres.c3270.acs &&
#endif /*]*/
			     !is_utf8) {
	appres.c3270.ascii_box_draw = true;
    }

    /* Initialize the controller. */
    ctlr_init(ALL_CHANGE);

#if defined(HAVE_RESIZETERM) /*[*/
    /* Listen to SIGWINCH. */
    if (pipe(sigwinch_pipe) >= 0) {
	AddInput(sigwinch_pipe[0], sigwinch_sync);
	signal(SIGWINCH, sigwinch_handler);
    } else {
	vtrace(TC_UI, "SIGWINCH pipe failed: %s", strerror(errno));
    }
#endif /*]*/

    /* Remember the original screen configuration, so we can restore it after we disconnect. */
    orig_model_num = model_num;
    orig_ov_rows = ov_rows;
    orig_ov_cols = ov_cols;
    orig_ov_auto = ov_auto;
}

/*
 * Find and save a terminfo string.
 */
static char *
ti_save(const char *name)
{
    char *str = tigetstr((char *)name);

    if (str != NULL && str != (char *)-1) {
	return stripdelay(str);
    }
    return NULL;
}

/*
 * Returns true if the screen supports ANSI color sequences.
 */
bool
screen_has_ansi_color(void)
{
    /* Check for disqualifying conditions. */
    if (appres.interactive.mono ||
        ((ti.colors = tigetnum("colors")) < 8) ||
        ((ti.setaf = ti_save("setaf")) == NULL) ||
        ((ti.op = ti_save("op")) == NULL)) {
	return false;
    }

    /* Save the other strings, which are optional. */
    ti.sgr = ti_save("sgr");
    ti.sgr0 = ti_save("sgr0");

    /* Figure out bold mode. */
    if (ti.sgr != NULL && ti.sgr0 != NULL) {
	if (appres.c3270.all_bold_on) {
	    ti.bold = true;
	} else {
	    enum ts ab;

	    if (!ts_value(appres.c3270.all_bold, &ab)) {
		ab = TS_AUTO;
	    }
	    if (ab == TS_AUTO) {
		ti.bold = ti.colors < 16;
	    } else {
		ti.bold = (ab == TS_ON);
	    }
	}
    }

    /* Recompute 'op'. */
    if (ti.op != NULL && ti.sgr0 != NULL) {
	char *s = Asprintf("%s%s", ti.op, ti.sgr0);

	Replace(ti.op, s);
    }

    return true;
}

/*
 * Returns the "op" (original pair) string.
 */
const char *
screen_op(void)
{
    return ti.op;
}

/*
 * Returns the sequence to set a foreground color.
 */
const char *
screen_setaf(acolor_t color)
{
    static int color_map8[] = { COLOR_BLUE, COLOR_RED, COLOR_YELLOW };
    static int color_map16[] = { 8 + COLOR_BLUE, COLOR_RED, 8 + COLOR_YELLOW };
    const char *setaf;

    setaf = tiparm(ti.setaf,
	    (ti.colors >= 16)? color_map16[color]: color_map8[color]);
    setaf = txdFree(NewString(setaf));
    if (ti.bold && color_map16[color] >= 8) {
	char *sgr = tiparm(ti.sgr, 0, 0, 0, 0, 0, 1, 0, 0, 0);

	return txAsprintf("%s%s", sgr, setaf);
    } else {
	return setaf;
    }
}

/*
 * Returns the absolute minimum number of rows needed for a given model -- the 'squeezed' format,
 * which can include removing the menubar and OIA altogether in some situations.
 */
int
model_min_xtra(int model)
{
    return ((model == 2 || (model == 5 && IS_80_132))? 0:
	    (appres.interactive.menubar + appres.c3270.oia));
}

/*
 * Finish screen initialization, when a host connects or when we go into
 * 'zombie' mode (no prompt, no connection).
 */
static void
finish_screen_init(void)
{
    char *cl;
    char *errmsg = NULL;

    /* Dummy global so Valgrind doesn't think the argument to putenv() is leaked. */
    static char *pe_escdelay = NULL;

    if (screen_initted) {
	return;
    }

    screen_initted = true;

    /* Clear the (original) screen first. */
#if defined(C3270_80_132) /*[*/
    if (appres.c3270.defscreen != NULL) {
	putenv_rows_cols(screen_spec[false].rows, screen_spec[false].cols);
    }
#endif /*]*/
    if ((cl = tigetstr("clear")) != NULL) {
	putp(cl);
    }

    if (getenv("ESCDELAY") == NULL) {
	putenv((pe_escdelay = Asprintf("ESCDELAY=%ld", ME_DELAY)));
    }

    /* Initialize curses. */
    if (initscr() == NULL) {
	screen_fatal("Can't initialize terminal.");
    }

#if defined(C3270_80_132) /*[*/
    /* Switch to the alternate screen. */
    if (IS_80_132) {
	swap_screens(true);
	set_cols_rows(5, screen_spec[true].cols, screen_spec[true].rows);
    }
#endif /*]*/

    /* Curses is initialized, no need to resize now. */
    pending_rows = 0;
    pending_cols = 0;

#if defined(NCURSES_MOUSE_VERSION) /*[*/
    /* Set up the mouse. */
    if (appres.c3270.mouse) {
	if (mousemask(BUTTON1_RELEASED, NULL) == 0) {
	    /* Mouse could not be inialized. */
	    appres.c3270.mouse = false;
	} else {
	    /* Mouse works. */
	    mouse_state = MS_PRESENT;
	}
    }
#else /*][*/
    /* No mouse support in curses. */
    appres.c3270.mouse = false;
#endif /*]*/

    /* No mouse, no menubar. */
    if (!appres.c3270.mouse) {
	appres.interactive.menubar = false;
	mouse_state = MS_ABSENT;
    }

    /*
     * Adapt the 3270 display to the curses terminal dimensions.
     * Failure here is fatal.
     */
    errmsg = screen_adapt(model_num, ov_auto, ov_rows, ov_cols, cursesLINES, cursesCOLS);
    if (errmsg != NULL) {
	screen_fatal("%s", errmsg);
    }

    /* Play with curses color. */
    if (!appres.interactive.mono) {
#if defined(HAVE_USE_DEFAULT_COLORS) /*[*/
	char *colorterm;
#endif /*]*/
	start_color();
	if (has_colors() && COLORS >= 16) {
	    cmap = appres.c3270.reverse_video? cmap16_rv: cmap16;
	    if (!appres.c3270.reverse_video) {
		defcolor_offset = 8;
	    }
	} else if (appres.c3270.reverse_video) {
	    cmap = cmap8_rv;
	}

	init_user_colors();
	crosshair_color_init();
	if (appres.c3270.reverse_video) {
	    /* Swap white to black for protected+intensified fields. */
	    field_color_map[3] = HOST_COLOR_BLACK;
	}

	/* See about all-bold behavior. */
	if (appres.c3270.all_bold_on) {
	    ab_mode = TS_ON;
	} else if (!ts_value(appres.c3270.all_bold, &ab_mode)) {
	    popup_an_error("Invalid %s value: '%s', assuming 'auto'\n",
		    ResAllBold, appres.c3270.all_bold);
	}
	if (ab_mode == TS_AUTO) {
	    ab_mode = (mode3279 && (COLORS < 16) &&
		    !appres.c3270.reverse_video)? TS_ON: TS_OFF;
	}
	if (ab_mode == TS_ON) {
	    int i;

	    defattr.attrs |= A_BOLD;
	    for (i = 0; i < 4; i++) {
		field_cattrmap[i] = A_BOLD;
	    }
	}

#if defined(HAVE_USE_DEFAULT_COLORS) /*[*/
	if ((appres.c3270.default_fgbg ||
	     (((colorterm = getenv("COLORTERM")) != NULL &&
	      !strcmp(colorterm, "gnome-terminal")) ||
	      getenv("VTE_VERSION") != NULL)) &&
	    use_default_colors() != ERR) {

	    default_colors = true;
	}
#endif /*]*/

	bg_color = cmap[HOST_COLOR_NEUTRAL_BLACK];
	if (has_colors() && COLORS >= 8) {
	    if (mode3279) {
		/* Use 'protected' attributes for the OIA. */
		defattr.attrs = field_cattrmap[2];
		defattr.pair = get_color_pair(cmap[field_color_map[2]], bg_color);

		xhattr.attrs = cattrmap[crosshair_color];
		xhattr.pair = get_color_pair(defcolor_offset + cmap[crosshair_color], bg_color);
	    } else {
		defattr.attrs = A_NORMAL;
		defattr.pair = get_color_pair(defcolor_offset + COLOR_GREEN, bg_color);

		xhattr.attrs = A_NORMAL;
		xhattr.pair = get_color_pair(defcolor_offset + COLOR_GREEN, bg_color);
	    }
	} else {
	    appres.interactive.mono = true;
	    mode3279 = false;
	}
    }

    /* Set up the scrollbar. */
    scroll_buf_init();

    screen_init2();
}

/* Configure the TTY settings for a curses screen. */
static void
setup_tty(void)
{
    extern void pause_for_errors(void);

    if (appres.c3270.cbreak_mode) {
	cbreak();
    } else {
	raw();
    }
    noecho();
    nonl();
    intrflush(stdscr,FALSE);
    if (appres.c3270.curses_keypad) {
	keypad(stdscr, TRUE);
    }
    meta(stdscr, TRUE);
    nodelay(stdscr, TRUE);
    refresh();
}

#if defined(C3270_80_132) /*[*/
/*
 * Write out the the appropriate escape sequence to swap 80/132 mode and update curses.
 * This does not include any 3270-specific actions.
 */
static void
swap_screens(bool alt)
{
    if (IS_80_132 && curses_alt != alt) {
	vtrace(TC_UI, "Switching to %s (%dx%d) curses terminal.\n", alt? "alternate": "default",
		screen_spec[alt].rows, screen_spec[alt].cols);
	if (write(1, screen_spec[alt].mode_switch, strlen(screen_spec[alt].mode_switch)) < 0) {
	    screen_fatal("Can't write terminal size switch string: %s", strerror(errno));
	}
	putenv_rows_cols(screen_spec[alt].rows, screen_spec[alt].cols);
	if (resizeterm(screen_spec[alt].rows, screen_spec[alt].cols) == ERR) {
	    screen_fatal("resizeterm failed");
	}
	curses_alt = alt;
    }
}
#endif /*]*/

/* Secondary screen initialization. */
static void
screen_init2(void)
{
    escaped = false;

    /*
     * Finish initializing ncurses.  This should be the first time that it
     * will send anything to the terminal.
     */

#if defined(C3270_80_132) /*[*/
    /* Switch to the alternate screen. */
    if (IS_80_132) {
	swap_screens(true);
    }
#endif /*]*/

    /* Set up the keyboard. */
    setup_tty();
    scrollok(stdscr, FALSE);

    /* Subscribe to input events. */
    if (input_id == NULL_IOID) {
	input_id = AddInput(0, kybd_input);
    }

    /* Ignore SIGINT and SIGTSTP. */
    signal(SIGINT, SIG_IGN);
    signal(SIGTSTP, SIG_IGN);

    init2_done = true;
}

/* Allocate a color pair. */
static color_pair
get_color_pair(curses_color fg, curses_color bg)
{
    static int next_pair = 1;
    color_pair pair;
    curses_color bg_arg = bg;
    curses_color fg_arg = fg;

    assert(screen_initted);
    assert(fg < 256);
    assert(bg < 256);
    if ((pair = cp[fg][bg])) {
	return pair;
    }
    if (next_pair >= COLOR_PAIRS) {
	vtrace(TC_UI, "get_color_pair(%d,%d): ran out of color pairs\n", fg, bg);
	return 0;
    }
#if defined(HAVE_USE_DEFAULT_COLORS) /*[*/
    /*
     * Assume that by default, the terminal displays some sort of 'white'
     * against some sort of 'black', and that looks better than the
     * explicit curses COLOR_WHITE over COLOR_BLACK.
     */
    if (default_colors) {
	if (bg == COLOR_BLACK) {
	    bg_arg = -1; /* use the default background, not black */
	}
	if (fg == COLOR_WHITE) {
	    fg_arg = -1; /* use the default foreground, not white */
	}
    }
#endif /*]*/
    if (init_pair(next_pair, fg_arg, bg_arg) != OK) {
	return 0;
    }
    pair = cp[fg][bg] = next_pair++;
    return pair;
}

/*
 * Map a field attribute to a curses color index.
 * Applies only to 3279 mode -- does not work for mono.
 */
#define DEFCOLOR_MAP(f) \
	((((f) & FA_PROTECT) >> 4) | (((f) & FA_INT_HIGH_SEL) >> 3))
static curses_color
default_color_from_fa(unsigned char fa)
{
    return cmap[field_color_map[DEFCOLOR_MAP(fa)]];
}

static int
attrmap_from_fa(unsigned char fa)
{
    return DEFCOLOR_MAP(fa);
}

static attr_pair_t
color_from_fa(unsigned char fa)
{
    attr_pair_t ret;

    if (mode3279) {
	int ai = attrmap_from_fa(fa);
	curses_color fg = default_color_from_fa(fa);

	ret.attrs = (((ab_mode == TS_ON) || FA_IS_HIGH(fa))? A_BOLD: A_NORMAL) | field_cattrmap[ai];
	ret.pair = get_color_pair(fg, bg_color);
    } else if (!appres.interactive.mono) {
	ret.attrs = (((ab_mode == TS_ON) || FA_IS_HIGH(fa))? A_BOLD: A_NORMAL);
	ret.pair = get_color_pair(defcolor_offset + COLOR_GREEN, bg_color);
    } else {
	/* No color at all. */
	ret.attrs = ((ab_mode == TS_ON) || FA_IS_HIGH(fa))? A_BOLD: A_NORMAL;
	ret.pair = 0;
    }
    return ret;
}

/* Add an RGB color. */
static void
add_rgb(host_color_ix ix, unsigned rgb)
{
    init_color(rgb_color_index,
	    ((((rgb & 0xff0000) >> 16) & 0xff) * 1000) / 255,
	    ((((rgb & 0x00ff00) >>  8) & 0xff) * 1000) / 255,
	    ((((rgb & 0x0000ff)      ) & 0xff) * 1000) / 255);
    cmap[ix] = rgb_color_index++;
}

/* Computes a cube index 0-5 for a single color index 0-255. */
static int
nearest_cube_level(int value)
{
    static const int cube_levels[6] = { 0, 95, 135, 175, 215, 255 };
    int best = 0;
    int best_dist = abs(value - cube_levels[0]);

    for (int i = 1; i < 6; i++) {
        int dist = abs(value - cube_levels[i]);

        if (dist < best_dist) {
            best = i;
            best_dist = dist;
        }
    }
    return best;
}

/* Computes an xterm 6x6x6 color-cube color index. */
static int
rgb_to_xterm256(int r, int g, int b)
{
    int ri = nearest_cube_level(r);
    int gi = nearest_cube_level(g);
    int bi = nearest_cube_level(b);

    return 16 + 36 * ri + 6 * gi + bi;
}

/* Add an xterm 6x6x6 color-cube color. */
static void
add_cube(host_color_ix ix, unsigned rgb)
{
    cmap[ix] = rgb_to_xterm256(
	    (((rgb & 0xff0000) >> 16) & 0xff),
	    (((rgb & 0x00ff00) >>  8) & 0xff),
	    (((rgb & 0x0000ff)      ) & 0xff));
}

/*
 * Set up the user-specified color mappings.
 */
static void
init_user_color(const char *name, host_color_ix ix)
{
    char *r;
    int i;
    unsigned long l;
    curses_color il;
    char *ptr;

    r = get_fresource("%s%s", ResCursesColorForHostColor, name);
    if (r == NULL) {
	r = get_fresource("%s%d", ResCursesColorForHostColor, ix);
    }
    if (r == NULL) {
	if (color_mode == CM_RGB) {
	    /* Use the default RGB color, redefining a color index. */
	    add_rgb(ix, appres.c3270.reverse_video ? rgbmap_rv[ix] : rgbmap[ix]);
	} else if (color_mode == CM_CUBE) {
	    /* Approximate the default using the 6x6x6 color cube. */
	    add_cube(ix, appres.c3270.reverse_video ? rgbmap_rv[ix] : rgbmap[ix]);
	}
	return;
    }

    if (r[0] == '#') {
	unsigned long rgb;
	char *end;

	rgb = strtoul(r + 1, &end, 16);
	if (end == r + 1 || *end != '\0' || (rgb & ~0xffffffUL) != 0) {
	    xs_warning("Invalid RGB color '%s'", r);
	    return;
	}
	if (color_mode == CM_RGB) {
	    /* Real RGB, by redefining a color index. */
	    add_rgb(ix, (unsigned)rgb);
	    return;
	}
	if (color_mode == CM_CUBE) {
	    /* Approximate RGB, with the 6x6x6 color cube. */
	    add_cube(ix, (unsigned)rgb);
	    return;
	}

	xs_warning("RGB colors require " ResUseRgb " to be set and a terminal with at least 32 redefinable colors, or a terminal with at least 256 colors -- ignorning RGB color specification");
	return;
    }

    for (i = 0; cc_name[i].name != NULL; i++) {
	if (!strcasecmp(r, cc_name[i].name)) {
	    cmap[ix] = cc_name[i].index;
	    if (COLORS < 16 && cmap[ix] > 8) {
		/*
		 * When there are only 8 colors, the intensified colors are
		 * mapped to bold.
		 */
		cmap[ix] -= 8;
		cattrmap[ix] = A_BOLD;
	    }
	    return;
	}
    }

    l = strtoul(r, &ptr, 0);
    if (ptr == r || *ptr == '\0') {
	xs_warning("Invalid %s value '%s'", ResCursesColorForHostColor, r);
	return;
    }
    il = (curses_color)l;
    if (COLORS < 16 && il > 8 && il <= 16) {
	/* Map 9..15 to 0..8 + bold as above. */
	cmap[ix] = il - 8;
	cattrmap[ix] = A_BOLD;
	return;
    }
    if (il < COLORS) {
	cmap[ix] = il;
	return;
    }

    xs_warning("Out of range %s value '%s'", ResCursesColorForHostColor, r);
}

static void
init_user_colors(void)
{
    if (appres.c3270.use_rgb && COLORS >= 32 && can_change_color() == TRUE) {
	color_mode = CM_RGB;
    } else if (COLORS >= 256) {
	color_mode = CM_CUBE;
    } else if (has_colors() && COLORS >= 8) {
	color_mode = CM_8COLOR;
    } else {
	color_mode = CM_NONE;
    }
    vtrace(TC_UI, "color mode set to %s\n", color_mode_name[color_mode]);

    for (int i = 0; host_color[i].name != NULL; i++) {
	init_user_color(host_color[i].name, host_color[i].index);
    }
}

/*
 * Find the display attributes for a baddr, fa_addr and fa.
 */
static attr_pair_t
calc_attrs(int baddr, int fa_addr, int fa)
{
    curses_color fg, bg;
    int gr;
    attr_pair_t a;

    if (FA_IS_ZERO(fa)) {
	return color_from_fa(fa);
    }

    /* Compute the color. */

    /*
     * Monochrome is easy, and so is color if nothing is
     * specified.
     */
    if (!mode3279 ||
	    (!ea_buf[baddr].fg &&
	     !ea_buf[fa_addr].fg &&
	     !ea_buf[baddr].bg &&
	     !ea_buf[fa_addr].bg)) {

	a = color_from_fa(fa);

    } else {
	host_color_ix ix;
	curses_attr attr;

	/* The current location or the fa specifies the fg or bg. */
	if (ea_buf[baddr].fg) {
	    ix = ea_buf[baddr].fg & 0x0f;
	    fg = cmap[ix];
	    attr = cattrmap[ix];
	} else if (ea_buf[fa_addr].fg) {
	    ix = ea_buf[fa_addr].fg & 0x0f;
	    fg = cmap[ix];
	    attr = cattrmap[ix];
	} else {
	    ix = attrmap_from_fa(fa);
	    fg = default_color_from_fa(fa);
	    attr = field_cattrmap[attrmap_from_fa(fa)];
	}

	if (ea_buf[baddr].bg) {
	    bg = cmap[ea_buf[baddr].bg & 0x0f];
	} else if (ea_buf[fa_addr].bg) {
	    bg = cmap[ea_buf[fa_addr].bg & 0x0f];
	} else {
	    bg = cmap[HOST_COLOR_NEUTRAL_BLACK];
	}

	a.attrs = attr;
	a.pair = get_color_pair(fg, bg);
    }

    /* Compute the display attributes. */
    if (ea_buf[baddr].gr) {
	gr = ea_buf[baddr].gr;
    } else if (ea_buf[fa_addr].gr) {
	gr = ea_buf[fa_addr].gr;
    } else {
	gr = 0;
    }

    if (gr & GR_BLINK) {
	a.attrs |= A_BLINK;
    }
    if (gr & GR_REVERSE) {
	a.attrs |= A_REVERSE;
    }
    if (gr & GR_UNDERLINE) {
	a.attrs |= A_UNDERLINE;
    }
    if ((gr & GR_INTENSIFY) || (ab_mode == TS_ON) || FA_IS_HIGH(fa)) {
	a.attrs |= A_BOLD;
    }

    return a;
}

/**
 * Return a space or a line-drawing character, depending on whether the
 * given buffer address has a crosshair cursor on it.
 *
 * @param[in] baddr		Buffer address
 * @param[out] acs		Returned true if the returned character is a
 * 				curses ACS code
 *
 * @return Blank if not a crosshair region, possibly an ACS code (if acs
 *         returned true), possibly an ASCII-art character (if asciiBoxDraw is
 *         set), possibly a Unicode line-drawing character.
 */
static ucs4_t
crosshair_blank(int baddr, unsigned char *acs)
{
    ucs4_t u = ' ';

    *acs = 0;
    if (cursor_enabled && toggled(CROSSHAIR)) {
	bool same_row = ((baddr / cCOLS) == (cursor_addr / cCOLS));
	bool same_col = ((baddr % cCOLS) == (cursor_addr % cCOLS));

	if (same_row && same_col) {
	    map_acs('n', &u, acs); /* cross */
	} else if (same_row) {
	    map_acs('q', &u, acs); /* horizontal */
	} else if (same_col) {
	    map_acs('x', &u, acs); /* vertical */
	}
    }
    return u;
}

/* Set attributes and color. */
static void
xattrset(attr_pair_t a)
{
    attr_set(a.attrs, a.pair, NULL);
}

/**
 * Draw a crosshair line-drawing character returned by crosshair_blank().
 *
 * @param[in] u		Line-drawing character
 * @param[in] acs	true if u is a curses ACS code
 */
static void
draw_crosshair(ucs4_t u, bool acs)
{
    char mb[16];

    xattrset(xhattr);
#if defined(CURSES_WIDE) /*[*/
    if (u < 0x100 || acs) {
	addch(u);
    } else if (unicode_to_multibyte(u, mb, sizeof(mb))) {
	addstr(mb);
    } else {
	addch(' ');
    }
#else /*][*/
    addch(u);
#endif /*]*/
}

/* Get a color pair for the menu. */
static color_pair
menu_pair(bool highlight)
{
    curses_color fg = cmap[HOST_COLOR_NEUTRAL_WHITE];

    return highlight?
	get_color_pair(bg_color, fg):
	get_color_pair(fg, bg_color);
}

/* Display what's in the buffer. */
void
screen_disp(bool erasing _is_unused)
{
    static bool in_screen_disp = false;
    int row, col;
    attr_pair_t field_attrs;
    unsigned char fa;
    enum dbcs_state d;
    int fa_addr;
    char mb[16];

    /* This may be called when it isn't time. */
    if (escaped) {
	return;
    }

    /* Check for recursion. */
    if (in_screen_disp) {
	return;
    }
    in_screen_disp = true;

#if defined(C3270_80_132) /*[*/
    /* See if they've switched screens on us. */
    if (IS_80_132 && screen_alt != curses_alt) {
	swap_screens(screen_alt);

	/* Figure out where the status line goes now, if it fits. */
	set_status_row(screen_spec[screen_alt].rows, ROWS);

	curses_alt = screen_alt;

	/* Tell curses to forget what may be on the screen already. */
	clear();
    }
#endif /*]*/

#if defined(HAVE_RESIZETERM) /*[*/
    /* Check for a pending screen resize. */
    if (pending_rows || pending_cols) {
	if (screen_resize(pending_rows, pending_cols, "screen_disp")) {
	    pending_rows = 0;
	    pending_cols = 0;
	} else {
	    goto done;
	}
    }
#endif /*]*/

    /* If the menubar is separate, draw it first. */
    if (screen_yoffset) {
	ucs4_t u = 0;
	bool highlight;
	unsigned char acs;
	attr_pair_t norm, high;

	if (menu_is_up) {
	    if (mode3279) {
		norm.attrs = A_NORMAL;
		norm.pair = menu_pair(false);
		high.attrs = A_NORMAL;
		high.pair = menu_pair(true);
	    } else {
		norm = defattr;
		norm.attrs &= ~A_BOLD;
		high = defattr;
		high.attrs |= A_BOLD;
	    }
	} else {
	    if (mode3279) {
		norm.attrs = A_NORMAL;
		norm.pair = menu_pair(false);
		high.attrs = A_NORMAL;
		high.pair = menu_pair(false);
	    } else {
		norm = defattr;
		norm.attrs &= ~A_BOLD;
		high = defattr;
		high.attrs &= ~A_BOLD;
	    }
	}

	for (row = 0; row < screen_yoffset; row++) {
	    move(row, 0);
	    for (col = 0; col < cursesCOLS; col++) {
		if (menu_char(row, col, true, &u, &highlight, &acs)) {
		    xattrset(highlight? high: norm);
#if defined(CURSES_WIDE) /*[*/
		    if (u < 0x100 || acs) {
			addch(u);
		    } else if (unicode_to_multibyte(u, mb, sizeof(mb))) {
			addstr(mb);
		    } else {
			addch(' ');
		    }
#else /*][*/
		    addch(u);
#endif /*]*/
		} else {
		    xattrset(norm);
		    addch(' ');
		}
	    }
	}
    }

    fa = get_field_attribute(0);
    fa_addr = find_field_attribute(0);
    field_attrs = calc_attrs(fa_addr, fa_addr, fa);
    for (row = 0; row < ROWS; row++) {
	int baddr;

	if (!flipped) {
	    move(row + screen_yoffset, 0);
	}
	for (col = 0; col < cCOLS; col++) {
	    bool underlined = false;
	    curses_attr attr_mask = toggled(UNDERSCORE)? (int)~A_UNDERLINE: -1;
	    bool is_menu = false;
	    ucs4_t u = 0;
	    bool highlight = false;
	    unsigned char acs = 0;

	    if (flipped) {
		move(row + screen_yoffset, cCOLS-1 - col);
	    }

	    is_menu = menu_char(row + screen_yoffset,
		    flipped? (cCOLS-1 - col): col,
		    false,
		    &u, &highlight, &acs);
	    if (is_menu) {

		if (!u) {
		    abort();
		}
		if (mode3279) {
		    attr_set(A_NORMAL, menu_pair(highlight), NULL);
		} else {
		    if (highlight) {
			attr_set(defattr.attrs | A_BOLD, defattr.pair, NULL);
		    } else {
			xattrset(defattr);
		    }
		}
#if defined(CURSES_WIDE) /*[*/
		if (u < 0x100 || acs) {
		    addch(u);
		} else if (unicode_to_multibyte(u, mb, sizeof(mb))) {
		    addstr(mb);
		} else {
		    addch(' ');
		}
#else /*][*/
		addch(u);
#endif /*]*/
	    }

	    baddr = row*cCOLS+col;
	    if (ea_buf[baddr].fa) {
		fa_addr = baddr;
		fa = ea_buf[baddr].fa;
		field_attrs = calc_attrs(baddr, baddr, fa);
		if (!is_menu) {
		    if (toggled(VISIBLE_CONTROL)) {
			attr_set(A_BOLD | A_UNDERLINE, get_color_pair(cmap[HOST_COLOR_YELLOW], bg_color), NULL);
			addch(visible_fa(fa));
		    } else {
			u = crosshair_blank(baddr, &acs);
			if (u == ' ') {
			    xattrset(defattr);
			    addch(' ');
			} else {
			    draw_crosshair(u, acs);
			}
		    }
		}
	    } else if (FA_IS_ZERO(fa)) {
		if (!is_menu) {
		    u = crosshair_blank(baddr, &acs);
		    if (u == ' ') {
			attr_set(field_attrs.attrs & attr_mask, field_attrs.pair, NULL);
			addch(' ');
		    } else {
			draw_crosshair(u, acs);
		    }
		    if (field_attrs.attrs & A_UNDERLINE) {
			underlined = true;
		    }
		}
	    } else {
		char mb[16];
		int len;
		attr_pair_t attrs;

		if (is_menu) {
		    continue;
		}

		if (!(ea_buf[baddr].gr ||
		      ea_buf[baddr].fg ||
		      ea_buf[baddr].bg)) {
		    attrs = field_attrs;
		    attrs.attrs &= attr_mask;
		    xattrset(attrs);
		    if (field_attrs.attrs & A_UNDERLINE) {
			underlined = true;
		    }

		} else {
		    attr_pair_t buf_attrs;

		    buf_attrs = calc_attrs(baddr, fa_addr, fa);
		    attrs = buf_attrs;
		    attrs.attrs &= attr_mask;
		    xattrset(attrs);
		    if (buf_attrs.attrs & A_UNDERLINE) {
			underlined = true;
		    }
		}
		d = ctlr_dbcs_state(baddr);
		if (IS_LEFT(d)) {
		    int xaddr = baddr;

		    INC_BA(xaddr);
		    if (d == DBCS_LEFT_WRAP) {
			addstr(".");
		    } else if (toggled(VISIBLE_CONTROL) &&
			    ea_buf[baddr].ec == EBC_null &&
			    ea_buf[xaddr].ec == EBC_null) {
			attr_set(attrs.attrs | A_UNDERLINE, attrs.pair, NULL);
			addstr("..");
		    } else {
			if (menu_char(row + screen_yoffset,
				    flipped? (cCOLS-1 - (col+1)): (col+1),
				    false,
				    &u, &highlight, &acs)) {
			    addstr(" ");
			} else {
			    if (ea_buf[baddr].ucs4 != 0) {
				len = unicode_to_multibyte(ea_buf[baddr].ucs4,
					mb, sizeof(mb));
			    } else {
				len = ebcdic_to_multibyte(
					(ea_buf[baddr].ec << 8) |
					 ea_buf[xaddr].ec,
					mb, sizeof(mb));
			    }
			    addstr(mb);
			}
		    }
		} else if (!IS_RIGHT(d)) {
		    int cs = ea_buf[baddr].cs? ea_buf[baddr].cs:
			(ea_buf[fa_addr].cs? ea_buf[fa_addr].cs: 0);

		    if (toggled(VISIBLE_CONTROL) &&
			    ea_buf[baddr].ucs4 == 0 &&
			    ea_buf[baddr].ec == EBC_null) {
			attr_set(attrs.attrs | A_UNDERLINE, attrs.pair, NULL);
			addstr(".");
		    } else if (toggled(VISIBLE_CONTROL) &&
			    ea_buf[baddr].ec == EBC_so) {
			attr_set(attrs.attrs | A_UNDERLINE, attrs.pair, NULL);
			addstr("<");
		    } else if (toggled(VISIBLE_CONTROL) &&
			    ea_buf[baddr].ec == EBC_si) {
			attr_set(attrs.attrs | A_UNDERLINE, attrs.pair, NULL);
			addstr(">");
		    } else if (ea_buf[baddr].cs == CS_LINEDRAW) {
			display_linedraw(ea_buf[baddr].ucs4);
		    } else if (cs == CS_APL || (cs & CS_GE)) {
			display_ge(ea_buf[baddr].ec, &attrs);
		    } else {
			bool done_sbcs = false;
			ucs4_t uu;

			if ((uu = ea_buf[baddr].ucs4) != 0) {
			    if (toggled(MONOCASE)) {
				uu = u_toupper(uu);
			    }
			    len = unicode_to_multibyte(uu, mb, sizeof(mb));
			} else {
			    unsigned flags = EUO_BLANK_UNDEF |
			       (appres.c3270.ascii_box_draw? EUO_ASCII_BOX: 0) |
			       (toggled(MONOCASE)? EUO_TOUPPER: 0);

			    len = ebcdic_to_multibyte_x(
					ea_buf[baddr].ec,
					CS_BASE, mb,
					sizeof(mb),
					flags,
					NULL);
			}
			if (len > 0) {
			    len--;
			}
			if ((len == 1) && (mb[0] == ' ')) {
			    u = crosshair_blank(baddr, &acs);
			    if (u != ' ') {
				draw_crosshair(u, acs);
				done_sbcs = true;
			    }
			}
			if (!done_sbcs) {
			    if (toggled(UNDERSCORE) && underlined &&
				    (len == 1) && mb[0] == ' ') {
				mb[0] = '_';
			    }
#if defined(CURSES_WIDE) /*[*/
			    addstr(mb);
#else /*][*/
			    if (len > 1) {
				addch(' ');
			    } else {
				addch(mb[0] & 0xff);
			    }
#endif /*]*/
			}
		    }
		} else if (d == DBCS_RIGHT_WRAP) {
		    addstr(".");
		}
	    }
	}
    }
    if (status_row) {
	draw_oia();
    }
    xattrset(defattr);
    if (menu_is_up) {
	menu_cursor(&row, &col);
	move(row, col);
    } else {
	if (flipped) {
	    move((cursor_addr / cCOLS + screen_yoffset),
		    cCOLS-1 - (cursor_addr % cCOLS));
	} else {
	    move((cursor_addr / cCOLS) + screen_yoffset,
		    cursor_addr % cCOLS);
	}
    }
    refresh();

#if defined(HAVE_RESIZETERM) /*[*/
done:
#endif /*]*/
    in_screen_disp = false;
}

/* ESC processing. */
static unsigned long eto = 0L;
static bool meta_escape = false;

static void
escape_timeout(ioid_t id _is_unused)
{
    vtrace(TC_UI, "Timeout waiting for key following Escape, processing separately\n");
    eto = 0L;
    meta_escape = false;
    kybd_input2(0, 0x1b, 0);
}

/* Keyboard input. */
static void
kybd_input(iosrc_t fd _is_unused, ioid_t id _is_unused)
{
    int k = 0;		/* KEY_XXX, or 0 */
    ucs4_t ucs4 = 0;	/* input character, or 0 */
    bool first = true;
    static bool failed_first = false;

    for (;;) {
	volatile int alt = 0;
#if defined(CURSES_WIDE) /*[*/
	wint_t wch;
	size_t sz;
#endif /*]*/

	if (!screen_initted || isendwin()) {
	    return;
	}
	ucs4 = 0;
#if defined(CURSES_WIDE) /*[*/
	vtrace(TC_UI, "kybd_input: calling wget_wch()\n");
	k = wget_wch(stdscr, &wch);
#else /*][*/
	vtrace(TC_UI, "kybd_input: calling wgetch()\n");
	k = wgetch(stdscr);
#endif /*]*/
# if defined(CURSES_WIDE) /*[*/
	vtrace(TC_UI, "kybd_input: k=%d wch=%lu\n", k, (unsigned long)wch);
# else /*][*/
	vtrace(TC_UI, "kybd_input: k=%d\n", k, (unsigned long)wch);
# endif /*]*/
	if (k == ERR) {
	    if (first) {
		if (failed_first) {
		    vtrace(TC_UI, "End of File, exiting.\n");
		    x3270_exit(1);
		}
		failed_first = true;
	    }
	    vtrace(TC_UI, "kybd_input: k == ERR, return\n");
	    return;
	} else {
	    failed_first = false;
	}
#if !defined(CURSES_WIDE) /*[*/
	/* Differentiate between KEY_XXX and regular input. */
	if (!(k & ~0xff)) {
	    char mb[2];
	    int consumed;
	    enum me_fail error;

	    /* Convert from local multi-byte to Unicode. */
	    mb[0] = k;
	    mb[1] = '\0';
	    ucs4 = multibyte_to_unicode(mb, 1, &consumed, &error);
	    if (ucs4 == 0) {
		vtrace(TC_UI, "Invalid input char 0x%x\n", k);
		return;
	    }
	    k = 0;
	}
#endif /*]*/
#if defined(CURSES_WIDE) /*[*/
	if (k == KEY_CODE_YES)
	    k = (int)wch;	/* KEY_XXX */
	else {
	    char mbs[16];
	    wchar_t wcs[2];

	    k = 0;
	    wcs[0] = wch;
	    wcs[1] = 0;
	    sz = wcstombs(mbs, wcs, sizeof(mbs));
	    if (sz == (size_t)-1) {
		vtrace(TC_UI, "Invalid input wchar 0x%lx\n", (unsigned long)wch);
		return;
	    }
	    if (sz == 1) {
		ucs4 = mbs[0] & 0xff;
	    } else {
		int consumed;
		enum me_fail error;

		ucs4 = multibyte_to_unicode(mbs, sz, &consumed, &error);
		if (ucs4 == 0) {
		    vtrace(TC_UI, "Unsupported input wchar 0x%lx\n",
			    (unsigned long)wch);
		    return;
		}
	    }
	}
#endif /*]*/

#if defined(NCURSES_MOUSE_VERSION) /*[*/
	if (k == KEY_MOUSE) {
	    MEVENT m;

	    if (menu_is_up) {
		menu_key(MK_MOUSE, 0);
		return;
	    }
	    if (getmouse(&m) != OK) {
		return;
	    }
	    if ((m.bstate & BUTTON1_RELEASED)) {
		vtrace(TC_UI, "Mouse BUTTON1_RELEASED (x=%d,y=%d)\n", m.x, m.y);
		if (screen_yoffset != 0 && m.y == 0) {
		    popup_menu(m.x, (screen_yoffset != 0));
		    screen_disp(false);
		} else if (status_row &&
		    m.x == rmargin - 28 &&
		    m.y == status_row) {
			run_action(AnShow, IA_DEFAULT, KwStatus, NULL);
		} else if (m.x < cCOLS &&
			   m.y - screen_yoffset >= 0 &&
			   m.y - screen_yoffset < ROWS) {
		    if (flipped) {
			cursor_move(((m.y - screen_yoffset) * cCOLS) +
				(cCOLS - m.x));
		    } else {
			cursor_move(((m.y - screen_yoffset) * cCOLS) + m.x);
		    }
		    move(m.y + screen_yoffset, m.x);
		    refresh();
		}
	    }
	    return;
	}
#endif /*]*/

#if defined(KEY_RESIZE) /*[*/
	/* Resize pseudo-key, which we handle separately. */
	if (k == KEY_RESIZE) {
	    vtrace(TC_UI, "kybd_input: Resize %d rows %d cols (ignored)\n", cursesLINES, cursesCOLS);
	    return;
	}
#endif

	/* Handle Meta-Escapes. */
	if (meta_escape) {
	    if (eto != 0L) {
		RemoveTimeOut(eto);
		eto = 0L;
	    }
	    meta_escape = false;
	    alt = KM_ALT;
	} else if (me_mode == TS_ON && ucs4 == 0x1b) {
	    vtrace(TC_UI, "Key '%s' (curses key 0x%x, char code 0x%x)\n",
		    decode_key(k, ucs4, alt), k, ucs4);
	    eto = AddTimeOut(ME_DELAY, escape_timeout);
	    vtrace(TC_UI, " waiting to see if Escape is followed by another key\n");
	    meta_escape = true;
	    continue;
	}
	vtrace(TC_KEYMAP, "Key '%s' (curses key 0x%x, char code 0x%x)\n",
		decode_key(k, ucs4, alt), k, ucs4);
	kybd_input2(k, ucs4, alt);
	first = false;
    }
}

/* Translate a curses key to a menubar abstract key. */
static menu_key_t
key_to_mkey(int k)
{
    switch (k) {
#if defined(NCURSES_MOUSE_VERSION) /*[*/
    case KEY_MOUSE:
	return MK_MOUSE;
#endif /*]*/
    case KEY_UP:
	return MK_UP;
    case KEY_DOWN:
	return MK_DOWN;
    case KEY_LEFT:
	return MK_LEFT;
    case KEY_RIGHT:
	return MK_RIGHT;
    case KEY_HOME:
	return MK_HOME;
    case KEY_END:
	return MK_END;
    case KEY_ENTER:
	return MK_ENTER;
    case 0:
	return MK_NONE;
    default:
	return MK_OTHER;
    }
}

static void
kybd_input2(int k, ucs4_t ucs4, int alt)
{
    char buf[16];
    char *action;
    int i;

    if (menu_is_up) {
	menu_key(key_to_mkey(k), ucs4);
	screen_disp(false);
	return;
    }

#if defined(__APPLE__) /*[*/
    if (k == 0 && ucs4 == 0x7f) {
	vtrace(TC_KEYMAP, "macOS hack: map U+0007f to BACKSPACE\n");
	k = KEY_BACKSPACE;
	ucs4 = 0;
    }
#endif /*]*/

    action = lookup_key(k, ucs4, alt);
    if (action != NULL) {
	if (strcmp(action, "[ignore]")) {
	    push_keymap_action(action);
	}
	return;
    }
    ia_cause = IA_DEFAULT;

    /* These first cases apply to both 3270 and NVT modes. */
    switch (k) {
    case KEY_UP:
	vtrace(TC_KEYMAP, " Default -> " AnUp "()\n");
	run_action(AnUp, IA_DEFAULT, NULL, NULL);
	return;
    case KEY_DOWN:
	vtrace(TC_KEYMAP, " Default -> " AnDown "()\n");
	run_action(AnDown, IA_DEFAULT, NULL, NULL);
	return;
    case KEY_LEFT:
	vtrace(TC_KEYMAP, " Default -> " AnLeft "()\n");
	run_action(AnLeft, IA_DEFAULT, NULL, NULL);
	return;
    case KEY_RIGHT:
	vtrace(TC_KEYMAP, " Default -> " AnRight "()\n");
	run_action(AnRight, IA_DEFAULT, NULL, NULL);
	return;
    case KEY_HOME:
	vtrace(TC_KEYMAP, " Default -> " AnHome "()\n");
	run_action(AnHome, IA_DEFAULT, NULL, NULL);
	return;
    default:
	break;
    }
    switch (ucs4) {
    case 0x1d:
	vtrace(TC_KEYMAP, " Default -> " AnEscape "()\n");
	run_action(AnEscape, IA_DEFAULT, NULL, NULL);
	return;
    }

    /* Then look for 3270-only cases. */
    if (IN_3270) {
	switch (k) {
	case KEY_DC:
	    vtrace(TC_KEYMAP, " Default -> " AnDelete "()\n");
	    run_action(AnDelete, IA_DEFAULT, NULL, NULL);
	    return;
	case KEY_BACKSPACE:
	    vtrace(TC_KEYMAP, " Default -> " AnBackSpace "()\n");
	    run_action(AnBackSpace, IA_DEFAULT, NULL, NULL);
	    return;
	case KEY_HOME:
	    vtrace(TC_KEYMAP, " Default -> " AnHome "()\n");
	    run_action(AnHome, IA_DEFAULT, NULL, NULL);
	    return;
	default:
	    break;
	}
	switch (ucs4) {
	case 0x03:
	    vtrace(TC_KEYMAP, " Default -> " AnClear "()\n");
	    run_action(AnClear, IA_DEFAULT, NULL, NULL);
	    return;
	case 0x12:
	    vtrace(TC_KEYMAP, " Default -> " AnReset "()\n");
	    run_action(AnReset, IA_DEFAULT, NULL, NULL);
	    return;
	case 'L' & 0x1f:
	    vtrace(TC_KEYMAP, " Default -> " AnRedraw "()\n");
	    run_action(AnRedraw, IA_DEFAULT, NULL, NULL);
	    return;
	case '\t':
	    vtrace(TC_KEYMAP, " Default -> " AnTab "()\n");
	    run_action(AnTab, IA_DEFAULT, NULL, NULL);
	    return;
	case 0177:
	    vtrace(TC_KEYMAP, " Default -> " AnDelete "()\n");
	    run_action(AnDelete, IA_DEFAULT, NULL, NULL);
	    return;
	case '\b':
	    vtrace(TC_KEYMAP, " Default -> " AnBackSpace "()\n");
	    run_action(AnBackSpace, IA_DEFAULT, NULL, NULL);
	    return;
	case '\r':
	    vtrace(TC_KEYMAP, " Default -> " AnEnter "()\n");
	    run_action(AnEnter, IA_DEFAULT, NULL, NULL);
	    return;
	case '\n':
	    vtrace(TC_KEYMAP, " Default -> " AnNewline "()\n");
	    run_action(AnNewline, IA_DEFAULT, NULL, NULL);
	    return;
	default:
	    break;
	}
    }

    /* Do some NVT-only translations. */
    if (IN_NVT) {
	switch (k) {
	case KEY_DC:
	    ucs4 = 0x7f;
	    k = 0;
	    break;
	case KEY_BACKSPACE:
	    ucs4 = '\b';
	    k = 0;
	    break;
	}
    }

    /* Catch PF keys. */
    for (i = 1; i <= 24; i++) {
	if (k == KEY_F(i)) {
	    sprintf(buf, "%d", i);
	    vtrace(TC_KEYMAP, " Default -> " AnPF "(%s)\n", buf);
	    run_action(AnPF, IA_DEFAULT, buf, NULL);
	    return;
	}
    }

    /* Then any other 8-bit ASCII character. */
    if (ucs4) {
	char ks[16];

	sprintf(ks, "U+%04x", ucs4);
	vtrace(TC_KEYMAP, " Default -> " AnKey "(%s)\n", ks);
	run_action(AnKey, IA_DEFAULT, ks, NULL);
	return;
    }

    vtrace(TC_KEYMAP, " dropped (no default)\n");
}

bool
screen_suspend(void)
{
    static bool need_to_scroll = false;
    bool needed = false;

    if (!screen_initted) {
	return false;
    }

    vtrace(TC_UI, "screen_suspend\n");

    if (!isendwin()) {
#if defined(C3270_80_132) /*[*/
	/* Back to default. */
	if (IS_80_132) {
	    swap_screens(false);
	}
#endif /*]*/
	curs_set_state = curs_set(1);
	endwin();
	needed = true;
    }

    if (!escaped) {
	escaped = true;

	if (need_to_scroll) {
	    printf("\n");
	} else {
	    need_to_scroll = true;
	}
#if defined(C3270_80_132) /*[*/
	if (IS_80_132) {
	    swap_screens(false);
	}
#endif /*]*/
	RemoveInput(input_id);
	input_id = NULL_IOID;
    }

    return needed;
}

/* Set the minimum number of rows and columns. */
void
screen_set_minimum_rows_cols(int rows, int cols)
{
    minimum_rows = rows;
#if defined(C3270_80_132) /*[*/
    if (IS_80_132) {
        minimum_cols = curses_alt? cols: MODEL_5_COLS;
    } else
#endif /*]*/
    {
        minimum_cols = cols;
    }
}

/* Possibly override the status row location. */
int
screen_map_rows(int hard_rows)
{
#if defined(C3270_80_132) /*[*/
    if (IS_80_132 && !curses_alt) {
        /* Start out in defscreen mode. */
	return screen_spec[false].rows;
    } else
#endif /*]*/
    {
        /* Start out in altscreen mode. */
        return hard_rows;
    }
}

/*
 * Display the emulator.
 * Returns true if successful, false otherwise.
 *
 * If it returns false, then nothing has changes, and we are still in escaped mode.
 */
bool
screen_resume(void)
{
    char *cl;

    if (!escaped) {
	return true;
    }

    vtrace(TC_UI, "screen_resume rows/cols curses %d/%d env %s/%s pending %d/%d\n",
	    cursesLINES, cursesCOLS,
	    getenv("LINES"), getenv("COLUMNS"),
	    pending_rows, pending_cols);

    /*
     * Clear the screen first, if possible, so future command output
     * starts at the bottom of the screen.
     */
    if ((cl = tigetstr("clear")) != NULL) {
	putp(cl);
    }

    /*
     * Re-evaluate the screen dimensions if there is a new connection and curses has been initialized.
     * If it doesn't fit, complain, but there is no need to abandon the connection.
     */
    if (!IS_80_132 && PCONNECTED && !CONNECTED && screen_initted) {
	char *errmsg = screen_adapt(model_num, ov_auto, ov_rows, ov_cols,
		pending_rows? pending_rows: cursesLINES,
		pending_cols? pending_cols: cursesCOLS);

	if (errmsg != NULL) {
	    popup_an_error("%s", errmsg);
	    Free(errmsg);
	    return false;
	}
    }

    /*
     * Check against the minimum screen size.
     * We do that separately here because finish_screen_init() will crash if
     * the screen is smaller than a model 2, and we want to be more polite
     * than that.
     */
    {
	int check_rows = pending_rows? pending_rows: cursesLINES;
	int check_cols = pending_cols? pending_cols: cursesCOLS;
	int min_rows = minimum_rows? minimum_rows: MODEL_2_ROWS;
	int min_cols = minimum_cols? minimum_cols: MODEL_2_COLS;

	if (!IS_80_132 && (check_rows < min_rows || check_cols < min_cols)) {
	    popup_an_error(WONT_FIT, check_rows, check_cols, min_rows, min_cols);
	    if (PCONNECTED && !screen_initted) {
		/*
		 * We are failing here because the terminal is too small, and we have
		 * not finished screen initialization. Because of that, the screen
		 * dimensions are not final, so we cannot proceed with the connection.
		 */
		appres.retry = false;
		run_action(AnDisconnect, IA_UI, NULL, NULL);
	    }
	    return false;
	}
    }

    /* Finish screen initialization. */
    if (!screen_initted) {
	finish_screen_init();
    }

#if defined(HAVE_RESIZETERM) /*[*/
    /* If there is a pending resize, run it. */
    if ((pending_rows || pending_cols)) {
	if (screen_resize(pending_rows, pending_cols, "screen_resume")) {
	    pending_rows = 0;
	    pending_cols = 0;
	} else {
	    return false;
	}
    }
#endif /*]*/

    escaped = false;

    /* Ignore signals we don't like. */
    signal(SIGINT, SIG_IGN);
    signal(SIGTSTP, SIG_IGN);

#if defined(C3270_80_132) /*[*/
    if (IS_80_132 && screen_alt != curses_alt) {
	swap_screens(screen_alt);
    }
#endif /*]*/
    screen_disp(false);
    refresh();
    if (curs_set_state != -1) {
	curs_set(curs_set_state);
	curs_set_state = -1;
    }
    if (input_id == NULL_IOID) {
	input_id = AddInput(0, kybd_input);
    }

    /* Success. */
    return true;
}

void
cursor_move(int baddr)
{
    cursor_addr = baddr;
}

static void
toggle_monocase(toggle_index_t ix _is_unused, enum toggle_type tt _is_unused)
{
    screen_disp(false);
}

static void
toggle_underscore(toggle_index_t ix _is_unused, enum toggle_type tt _is_unused)
{
    screen_disp(false);
}

static void
toggle_visibleControl(toggle_index_t ix _is_unused,
	enum toggle_type tt _is_unused)
{
    screen_disp(false);
}

/**
 * Toggle timing display.
 */
static void
toggle_showTiming(toggle_index_t ix _is_unused, enum toggle_type tt _is_unused)
{
    if (!toggled(SHOW_TIMING)) {
	status_untiming();
    }
}

/**
 * Toggle crosshair cursor.
 */
static void
toggle_crosshair(toggle_index_t ix _is_unused, enum toggle_type tt _is_unused)
{
    screen_disp(false);
}

/* Status line stuff. */

static bool status_ta = false;
static bool status_rm = false;
static bool status_im = false;
static enum {
    SS_INSECURE,
    SS_UNVERIFIED,
    SS_SECURE
} status_secure = SS_INSECURE;
static bool oia_boxsolid = false;
static bool oia_undera = true;
static bool oia_compose = false;
static bool oia_printer = false;
static ucs4_t oia_compose_char = 0;
static enum keytype oia_compose_keytype = KT_STD;
#define LUCNT	8
static char oia_lu[LUCNT+1];
static char oia_timing[32]; /* :ss.s*/
static char oia_screentrace = ' ';
static char oia_script = ' ';

static ioid_t info_done_timeout = NULL_IOID;
static ioid_t info_scroll_timeout = NULL_IOID;

void
status_ctlr_done(void)
{
    oia_undera = true;
}

void
status_insert_mode(bool on)
{
    status_im = on;
}

/* Remove the info message. */
static void
info_done(ioid_t id _is_unused)
{
    Replace(info_base_msg, NULL);
    info_msg = NULL;
    info_done_timeout = NULL_IOID;
}

/* Scroll the info message. */
static void
info_scroll(ioid_t id _is_unused)
{
    ++info_msg;
    if (strlen(info_msg) > 35) {
	info_scroll_timeout = AddTimeOut(STATUS_SCROLL_MS, info_scroll);
    } else {
	info_done_timeout = AddTimeOut(STATUS_PUSH_MS, info_done);
	info_scroll_timeout = NULL_IOID;
    }
}

/* Pop up an info message. */
void
status_push(char *msg)
{
    char *new_msg = msg? NewString(msg): NULL;

    Replace(info_base_msg, new_msg);
    info_msg = info_base_msg;

    if (info_scroll_timeout != NULL_IOID) {
	RemoveTimeOut(info_scroll_timeout);
	info_scroll_timeout = NULL_IOID;
    }
    if (info_done_timeout != NULL_IOID) {
	RemoveTimeOut(info_done_timeout);
	info_done_timeout = NULL_IOID;
    }
}

/*
 * Reset the info message, so when it is revealed, it starts at the beginning.
 */
static void
reset_info(void)
{
    if (info_base_msg != NULL) {
	info_msg = info_base_msg;
    }

    /* Stop any timers. */
    if (info_scroll_timeout != NULL_IOID) {
	RemoveTimeOut(info_scroll_timeout);
	info_scroll_timeout = NULL_IOID;
    }
    if (info_done_timeout != NULL_IOID) {
	RemoveTimeOut(info_done_timeout);
	info_done_timeout = NULL_IOID;
    }
}

/*
 * The info message has been displayed. Set the timer to scroll or erase it.
 */
static void
set_info_timer(void)
{
    if (info_scroll_timeout != NULL_IOID || info_done_timeout != NULL_IOID) {
	return;

    }
    if (strlen(info_msg) > 35) {
	info_scroll_timeout = AddTimeOut(STATUS_SCROLL_START_MS, info_scroll);
    } else {
	info_done_timeout = AddTimeOut(STATUS_PUSH_MS, info_done);
    }
}

/* Compute the color pair for an OIA field. */
static attr_pair_t
status_colors(host_color_ix hfg)
{
    if (mode3279) {
	attr_pair_t ret;

	ret.attrs = A_NORMAL;
	ret.pair = get_color_pair(cmap[hfg], bg_color);
	return ret;
    }
    return defattr;
}

void
status_minus(void)
{
    other_msg = "X -f";
    other_color = HOST_COLOR_RED;
}

void
status_oerr(int error_type)
{
    switch (error_type) {
    case KL_OERR_PROTECTED:
	other_msg = "X Protected";
	break;
    case KL_OERR_NUMERIC:
	other_msg = "X NUM";
	break;
    case KL_OERR_OVERFLOW:
	other_msg = "X Overflow";
	break;
    case KL_OERR_DBCS:
	other_msg = "X DBCS";
	break;
    }
    other_color = HOST_COLOR_RED;
}

void
status_reset(void)
{
    status_connect(PCONNECTED);
}

void
status_reverse_mode(bool on)
{
    status_rm = on;
}

void
status_syswait(void)
{
    other_msg = "X SYSTEM";
    other_color = HOST_COLOR_NEUTRAL_WHITE;
}

void
status_twait(void)
{
    oia_undera = false;
    other_msg = "X Wait";
    other_color = HOST_COLOR_NEUTRAL_WHITE;
}

void
status_typeahead(bool on)
{
    status_ta = on;
}

void
status_compose(bool on, ucs4_t ucs4, enum keytype keytype)
{
    oia_compose = on;
    oia_compose_char = ucs4;
    oia_compose_keytype = keytype;
}

void
status_lu(const char *lu)
{
    if (lu != NULL) {
	strncpy(oia_lu, lu, LUCNT);
	oia_lu[LUCNT] = '\0';
    } else {
	memset(oia_lu, '\0', sizeof(oia_lu));
    }
}

static void
status_connect(bool connected)
{
    if (connected) {
	oia_boxsolid = IN_3270 && !IN_SSCP;
	if (cstate == RECONNECTING) {
	    other_msg = "X Reconnecting";
	} else if (cstate == RESOLVING) {
	    other_msg = "X [DNS]";
	} else if (cstate == TCP_PENDING) {
	    other_msg = "X [TCP]";
	    oia_boxsolid = false;
	    status_secure = SS_INSECURE;
	} else if (cstate == TLS_PENDING) {
	    other_msg = "X [TLS]";
	    oia_boxsolid = false;
	    status_secure = SS_INSECURE;
	} else if (cstate == PROXY_PENDING) {
	    other_msg = "X [Proxy]";
	    oia_boxsolid = false;
	    status_secure = SS_INSECURE;
	} else if (cstate == TELNET_PENDING) {
	    other_msg = "X [TELNET]";
	    oia_boxsolid = false;
	    status_secure = SS_INSECURE;
	} else if (cstate == CONNECTED_UNBOUND) {
	    other_msg = "X [TN3270E]";
	} else if (kybdlock & KL_AWAITING_FIRST) {
	    other_msg = "X [Field]";
	} else if (kybdlock & (KL_ENTER_INHIBIT | KL_BID)) {
	    other_msg = "X Wait";
	} else if (kybdlock & KL_FT) {
	    other_msg = "X File Transfer";
	} else if (kybdlock & KL_DEFERRED_UNLOCK) {
	    other_msg = "X";
	} else {
	    other_msg = NULL;
	}
	if (net_secure_connection()) {
	    if (net_secure_unverified()) {
		status_secure = SS_UNVERIFIED;
	    } else {
		status_secure = SS_SECURE;
	    }
	} else {
	    status_secure = SS_INSECURE;
	}
    } else {
	oia_boxsolid = false;
	other_msg = "X Not Connected";
	status_secure = SS_INSECURE;
    }
    other_color = HOST_COLOR_NEUTRAL_WHITE;
    status_untiming();
}

static void
status_3270_mode(bool ignored _is_unused)
{
    oia_boxsolid = IN_3270 && !IN_SSCP;
    if (oia_boxsolid) {
	oia_undera = true;
    }
    status_connect(CONNECTED);
}

static void
status_printer(bool on)
{
    oia_printer = on;
}

void
status_timing(struct timeval *t0, struct timeval *t1)
{
    static char no_time[] = ":??.?";

    if (t1->tv_sec - t0->tv_sec > (99*60)) {
	strcpy(oia_timing, no_time);
    } else {
	unsigned long cs;	/* centiseconds */

	cs = (t1->tv_sec - t0->tv_sec) * 10 +
	     (t1->tv_usec - t0->tv_usec + 50000) / 100000;
	if (cs < CM) {
	    snprintf(oia_timing, sizeof(oia_timing),
		    ":%02ld.%ld", cs / 10, cs % 10);
	} else {
	    snprintf(oia_timing, sizeof(oia_timing),
		    "%02ld:%02ld", cs / CM, (cs % CM) / 10);
	}
    }
}

void
status_untiming(void)
{
    oia_timing[0] = '\0';
}

void
status_scrolled(int n)
{
    if (n) {
	Replace(scrolled_msg, Asprintf("X Scrolled %d", n));
    } else {
	Replace(scrolled_msg, NULL);
    }
}

/* Remove 'X Disabled'. */
static void
disabled_done(ioid_t id _is_unused)
{
    disabled_msg = NULL;
    disabled_done_id = NULL_IOID;
}

/* Flash 'X Disabled' in the OIA. */
void
status_keyboard_disable_flash(void)
{
    if (disabled_done_id == NULL_IOID) {
	disabled_msg = "X Disabled";
    } else {
	RemoveTimeOut(disabled_done_id);
	disabled_done_id = NULL_IOID;
    }
    disabled_done_id = AddTimeOut(1000L, disabled_done);
}

void
status_screentrace(int n)
{
    if (n < 0) {
	oia_screentrace = ' ';
    } else if (n < 9) {
	oia_screentrace = "123456789"[n];
    } else {
	oia_screentrace = '+';
    }
}

void
status_script(bool on)
{
    oia_script = on? 's': ' ';
}

static void
draw_oia(void)
{
    static bool filled_extra[2] = { false, false };
    int i, j;
    int cursor_row = cursor_addr / cCOLS;
    int cursor_col = cursor_addr % cCOLS;
    int fl_cursor_col = flipped? (cursesCOLS - 1 - cursor_col): cursor_col;
    char *status_msg_now;
    attr_pair_t msg_attr;
    static struct {
	ucs4_t u;
	unsigned char acs;
    } vbar, hbar;
    static bool bars_done = false;

    /* Prepare the line-drawing characters for the crosshair. */
    if (toggled(CROSSHAIR) && !bars_done) {
	map_acs('x', &vbar.u, &vbar.acs);
	map_acs('q', &hbar.u, &hbar.acs);
	bars_done = true;
    }

#if defined(C3270_80_132) /*[*/
    if (IS_80_132) {
	rmargin = screen_spec[curses_alt].cols - 1;
    } else
#endif /*]*/
    {
	rmargin = maxCOLS - 1;
    }

    /* Black out the parts of the screen we aren't using. */
    if (!appres.interactive.mono && !filled_extra[!!curses_alt]) {
	int r, c;

	xattrset(defattr);
	for (r = 0; r <= status_row; r++) {
	    int c0;

	    if (r >= maxROWS && r != status_row) {
		c0 = 0;
	    } else {
		c0 = maxCOLS;
	    }
	    move(r + screen_yoffset, c0);
	    for (c = c0; c < cursesCOLS; c++) {
		printw(" ");
	    }
	}
    }

    /* Make sure the status line region is filled in properly. */
    if (!appres.interactive.mono) {
	int i;

	xattrset(defattr);
	if (status_skip) {
	    move(status_skip + screen_yoffset, 0);
	    for (i = 0; i < rmargin; i++) {
		printw(" ");
	    }
	}
	move(status_row + screen_yoffset, 0);
	for (i = 0; i < rmargin; i++) {
	    printw(" ");
	}
    }

    /* Draw or undraw the crosshair cursor outside the primary display. */
    xattrset(xhattr);

    /* Draw the crosshair over the menubar line. */
    if (screen_yoffset && cursor_enabled && toggled(CROSSHAIR) && !menu_is_up &&
	    (mvinch(0, fl_cursor_col) & A_CHARTEXT) == ' ') {
	draw_crosshair(vbar.u, vbar.acs);
    }

    /* Draw the crosshair between the menubar and display. */
    if (!menu_is_up && screen_yoffset > 1) {
	for (j = 0; j < cursesCOLS; j++) {
	    move(1, j);
	    if (cursor_enabled && toggled(CROSSHAIR) && j == fl_cursor_col) {
		draw_crosshair(vbar.u, vbar.acs);
	    } else {
		addch(' ');
	    }
	}
    }

    /* Draw the crosshair to the right of the display. */
    for (i = 0; i < ROWS; i++) {
	for (j = cCOLS; j < cursesCOLS; j++) {
	    move(i + screen_yoffset, j);
	    if (cursor_enabled && toggled(CROSSHAIR) && i == cursor_row) {
		draw_crosshair(hbar.u, hbar.acs);
	    } else {
		addch(' ');
	    }
	}
    }

    /*
     * Draw the crosshair between the bottom of the display and the
     * OIA.
     */
    for (i = screen_yoffset + ROWS; i < status_row; i++) {
	for (j = 0; j < cursesCOLS; j++) {
	    move(i, j);
	    if (cursor_enabled && toggled(CROSSHAIR) && j == fl_cursor_col) {
		draw_crosshair(vbar.u, vbar.acs);
	    } else {
		addch(' ');
	    }
	}
    }

/* The OIA looks like this (in Model 2/3/4 mode):

          1         2         3         4         5         6         7
01234567890123456789012345678901234567890123456789012345678901234567890123456789
4AN    Status-Message--------------------- Cn TRIPS+s LU-Name-   :ss.s  000/000
         7         6         5         4         3         2         1
98765432109876543210987654321098765432109876543210987654321098765432109876543210
                                                                        ^-7
                                                                 ^-14
                                                      ^-25
				           ^-36

   On wider displays, there is a bigger gap between the Status Message and Cn.

*/

    /*
     * If there is at least one black line between the 3270 display and the
     * OIA, draw a row of underlined blanks above the OIA. This is
     * something c3270 can do that wc3270 cannot, since Windows consoles
     * can't do underlining.
     */
    if (status_row > screen_yoffset + maxROWS) {
	int i;
	attr_set(defattr.attrs | A_UNDERLINE, defattr.pair, NULL);
	move(status_row - 1, 0);
	for (i = 0; i < rmargin; i++) {
	    if (cursor_enabled && toggled(CROSSHAIR) && i == fl_cursor_col) {
		move(status_row - 1, i + 1);
	    } else {
		printw(" ");
	    }
	}
    }

    /* Clean up the OIA first, from a possible previous crosshair cursor. */
    {
	int i;

	move(status_row, 0);
	xattrset(defattr);
	for (i = 0; i < cursesCOLS - 1; i++) {
	    printw(" ");
	}
    }

    attr_set(defattr.attrs | A_REVERSE, defattr.pair, NULL);
    mvprintw(status_row, 0, "4");
    attr_set(defattr.attrs | A_UNDERLINE, defattr.pair, NULL);
    if (oia_undera) {
	printw("%c", IN_E? 'B': 'A');
    } else {
	printw(" ");
    }
    attr_set(defattr.attrs | A_REVERSE, defattr.pair, NULL);
    if (IN_NVT) {
	printw("N");
    } else if (oia_boxsolid) {
	printw(" ");
    } else if (IN_SSCP) {
	printw("S");
    } else {
	printw("?");
    }

    /* Figure out the status message. */
    msg_attr = defattr;
    if (disabled_msg != NULL) {
	msg_attr = status_colors(HOST_COLOR_RED);
	msg_attr.attrs |= A_BOLD;
	status_msg_now = disabled_msg;
	reset_info();
    } else if (scrolled_msg != NULL) {
	msg_attr = status_colors(HOST_COLOR_NEUTRAL_WHITE);
	msg_attr.attrs |= A_BOLD;
	status_msg_now = scrolled_msg;
	reset_info();
    } else if (info_msg != NULL) {
	msg_attr = status_colors(HOST_COLOR_NEUTRAL_WHITE);
	msg_attr.attrs |= A_BOLD;
	status_msg_now = info_msg;
	set_info_timer();
    } else if (other_msg != NULL) {
	status_msg_now = other_msg;
	msg_attr = status_colors(other_color);
	msg_attr.attrs |= A_BOLD;
    } else {
	status_msg_now = "";
    }

    xattrset(msg_attr);
    mvprintw(status_row, 7, "%-35.35s", status_msg_now);
    xattrset(defattr);
    mvprintw(status_row, rmargin-36,
	"%c%c %c%c%c%c",
	oia_compose? 'C': ' ',
	oia_compose? oia_compose_char: ' ',
	status_ta? 'T': ' ',
	status_rm? 'R': ' ',
	status_im? 'I': ' ',
	oia_printer? 'P': ' ');
    if (status_secure != SS_INSECURE) {
	attr_pair_t a = status_colors(((status_secure == SS_SECURE)? HOST_COLOR_GREEN: HOST_COLOR_YELLOW));

	attr_set(a.attrs | A_BOLD, a.pair, NULL);
	printw("S");
	xattrset(defattr);
    } else {
	printw(" ");
    }
    printw("%c%c", oia_screentrace, oia_script);

    mvprintw(status_row, rmargin-25, "%s", oia_lu);

    mvprintw(status_row, rmargin-14, "%s", oia_timing);

    mvprintw(status_row, rmargin-7, "%03d/%03d ", cursor_addr/cCOLS + 1,
	    cursor_addr%cCOLS + 1);

    /* Draw the crosshair in the OIA. */
    if (cursor_enabled &&
	    toggled(CROSSHAIR) &&
	    cursor_col > 2 &&
	    (mvinch(status_row, fl_cursor_col) & A_CHARTEXT) == ' ') {
	draw_crosshair(vbar.u, vbar.acs);
    }
}

bool
Redraw_action(ia_t ia, unsigned argc, const char **argv)
{
    action_debug(AnRedraw, ia, argc, argv);
    if (check_argc(AnRedraw, argc, 0, 0) < 0) {
	return false;
    }

    if (!escaped) {
	clearok(stdscr, TRUE);
	refresh();
    }
    return true;
}

void
ring_bell(void)
{
    beep();
}

void
screen_flip(void)
{
    flipped = !flipped;
    screen_disp(false);
}

bool
screen_flipped(void)
{
    return flipped;
}

#if defined(C3270_80_132) /*[*/
/* Alt/default screen spec parsing. */
static void
parse_screen_spec(const char *str, struct screen_spec *spec)
{
    char msbuf[3];
    const char *s;
    char *t, c;
    bool escaped = false;
    int n_hex = -1;
    int n_octal = -1;
    unsigned accum;
    static const char *octal_digits = "01234567";
    static const char *hex_digits = "0123456789abcdef";

    if (sscanf(str, "%dx%d=%2s", &spec->rows, &spec->cols, msbuf) != 3) {
	screen_fatal("Invalid screen spec '%s', must be '<rows>x<cols>=<init_string>'", str);
    }
    s = strchr(str, '=') + 1;
    spec->mode_switch = Malloc(strlen(s) + 1);
    t = spec->mode_switch;
    while ((c = *s++)) {
	const char *ix;

	if (escaped) {
	    switch (c) {
	    case 'E':
	    case 'e':
		*t++ = 0x1b;
		break;
	    case 'n':
		*t++ = '\n';
		break;
	    case 'r':
		*t++ = '\r';
		break;
	    case 'b':
		*t++ = '\b';
		break;
	    case 't':
		*t++ = '\t';
		break;
	    case 'f':
		*t++ = '\f';
		break;
	    case 'x':
		n_hex = 0;
		accum = 0;
		break;
	    default:
		if ((ix = strchr(octal_digits, c)) != NULL) {
		    accum = (unsigned)(ix - octal_digits);
		    n_octal = 1;
		} else {
		    *t++ = c;
		}
		break;
	    }
	    escaped = false;
	} else if (n_hex >= 0) {
	    if ((ix = strchr(hex_digits, (char)(tolower((int)c)))) == NULL) {
		screen_fatal("Invalid hex string in screen spec '%s'", str);
	    }
	    accum = (accum * 16) + (unsigned)(ix - hex_digits);
	    if (++n_hex >= 2) {
		*t++ = (char)accum;
		n_hex = -1;
	    }
	} else if (n_octal >= 0) {
	    if ((ix = strchr(octal_digits, c)) == NULL) {
		screen_fatal("Invalid octal string in screen spec '%s'", str);
	    }
	    accum = (accum * 8) + (unsigned)(ix - octal_digits);
	    if (++n_octal >= 3) {
		*t++ = (char)accum;
		n_octal = -1;
	    }
	} else if (c == '\\') {
	    escaped = true;
	} else {
	    *t++ = c;
	}
    }
    *t = '\0';

    if (escaped) {
	screen_fatal("Incomplete backslash sequence in screen spec '%s'", str);
    }
    if (n_hex >= 0 || n_octal >= 0) {
	screen_fatal("Incomplete hex or octal string in screen spec '%s'", str);
    }
}
#endif /*]*/

void
screen_132(void)
{
#if defined(C3270_80_132) /*[*/
    if (IS_80_132 && !curses_alt) {
	swap_screens(true);
	ctlr_erase(true);
	screen_disp(true);
    }
#endif /*]*/
}

void
screen_80(void)
{
#if defined(C3270_80_132) /*[*/
    if (IS_80_132 && curses_alt) {
	swap_screens(false);
	ctlr_erase(false);
	screen_disp(true);
    }
#endif /*]*/
}

/*
 * Translate an x3270 font line-drawing character (the first two rows of a
 * standard X11 fixed-width font) to a curses ACS character.
 *
 * Returns -1 if there is no translation.
 */
static int
linedraw_to_acs(unsigned char c)
{
    switch (c) {
#if defined(ACS_BLOCK) /*[*/
    case 0x0:
	return ACS_BLOCK;
#endif /*]*/
#if defined(ACS_DIAMOND) /*[*/
    case 0x1:
	return ACS_DIAMOND;
#endif /*]*/
#if defined(ACS_CKBOARD) /*[*/
    case 0x2:
	return ACS_CKBOARD;
#endif /*]*/
#if defined(ACS_DEGREE) /*[*/
    case 0x7:
	return ACS_DEGREE;
#endif /*]*/
#if defined(ACS_PLMINUS) /*[*/
    case 0x8:
	return ACS_PLMINUS;
#endif /*]*/
#if defined(ACS_BOARD) /*[*/
    case 0x9:
	return ACS_BOARD;
#endif /*]*/
#if defined(ACS_LANTERN) /*[*/
    case 0xa:
	return ACS_LANTERN;
#endif /*]*/
#if defined(ACS_LRCORNER) /*[*/
    case 0xb:
	return ACS_LRCORNER;
#endif /*]*/
#if defined(ACS_URCORNER) /*[*/
    case 0xc:
	return ACS_URCORNER;
#endif /*]*/
#if defined(ACS_ULCORNER) /*[*/
    case 0xd:
	return ACS_ULCORNER;
#endif /*]*/
#if defined(ACS_LLCORNER) /*[*/
    case 0xe:
	return ACS_LLCORNER;
#endif /*]*/
#if defined(ACS_PLUS) /*[*/
    case 0xf:
	return ACS_PLUS;
#endif /*]*/
#if defined(ACS_S1) /*[*/
    case 0x10:
	return ACS_S1;
#endif /*]*/
#if defined(ACS_S3) /*[*/
    case 0x11:
	return ACS_S3;
#endif /*]*/
#if defined(ACS_HLINE) /*[*/
    case 0x12:
	return ACS_HLINE;
#endif /*]*/
#if defined(ACS_S7) /*[*/
    case 0x13:
	return ACS_S7;
#endif /*]*/
#if defined(ACS_S9) /*[*/
    case 0x14:
	return ACS_S9;
#endif /*]*/
#if defined(ACS_LTEE) /*[*/
    case 0x15:
	return ACS_LTEE;
#endif /*]*/
#if defined(ACS_RTEE) /*[*/
    case 0x16:
	return ACS_RTEE;
#endif /*]*/
#if defined(ACS_BTEE) /*[*/
    case 0x17:
	return ACS_BTEE;
#endif /*]*/
#if defined(ACS_TTEE) /*[*/
    case 0x18:
	return ACS_TTEE;
#endif /*]*/
#if defined(ACS_VLINE) /*[*/
    case 0x19:
	return ACS_VLINE;
#endif /*]*/
#if defined(ACS_LEQUAL) /*[*/
    case 0x1a:
	return ACS_LEQUAL;
#endif /*]*/
#if defined(ACS_GEQUAL) /*[*/
    case 0x1b:
	return ACS_GEQUAL;
#endif /*]*/
#if defined(ACS_PI) /*[*/
    case 0x1c:
	return ACS_PI;
#endif /*]*/
#if defined(ACS_NEQUAL) /*[*/
    case 0x1d:
	return ACS_NEQUAL;
#endif /*]*/
#if defined(ACS_STERLING) /*[*/
    case 0x1e:
	return ACS_STERLING;
#endif /*]*/
#if defined(ACS_BULLET) /*[*/
    case 0x1f:
	return ACS_BULLET;
#endif /*]*/
    default:
	return -1;
    }
}

static void
display_linedraw(ucs4_t u)
{
    char mb[16];
    int len;

#if defined(CURSES_WIDE) /*[*/
    if (appres.c3270.acs)
#endif /*]*/
    {
	/* Try ACS first. */
	int c = linedraw_to_acs(u);

	if (c != -1) {
	    addch(c);
	    return;
	}
    }

    /* Then try Unicode. */
    len = unicode_to_multibyte(
	    linedraw_to_unicode(u, appres.c3270.ascii_box_draw),
	    mb, sizeof(mb));
    if (len > 0) {
	len--;
    }
#if defined(CURSES_WIDE) /*[*/
    addstr(mb);
#else /*][*/
    if (len > 1) {
	addch(mb[0] & 0xff);
    } else {
	addch(' ');
    }
#endif /*]*/
}

static int
apl_to_acs(unsigned char c)
{
    switch (c) {
#if defined(ACS_DEGREE) /*[*/
    case 0xaf: /* CG 0xd1 */
	return ACS_DEGREE;
#endif /*]*/
#if defined(ACS_LRCORNER) /*[*/
    case 0xd4: /* CG 0xac */
	return ACS_LRCORNER;
#endif /*]*/
#if defined(ACS_URCORNER) /*[*/
    case 0xd5: /* CG 0xad */
	return ACS_URCORNER;
#endif /*]*/
#if defined(ACS_ULCORNER) /*[*/
    case 0xc5: /* CG 0xa4 */
	return ACS_ULCORNER;
#endif /*]*/
#if defined(ACS_LLCORNER) /*[*/
    case 0xc4: /* CG 0xa3 */
	return ACS_LLCORNER;
#endif /*]*/
#if defined(ACS_PLUS) /*[*/
    case 0xd3: /* CG 0xab */
	return ACS_PLUS;
#endif /*]*/
#if defined(ACS_HLINE) /*[*/
    case 0xa2: /* CG 0x92 */
	return ACS_HLINE;
#endif /*]*/
#if defined(ACS_LTEE) /*[*/
    case 0xc6: /* CG 0xa5 */
	return ACS_LTEE;
#endif /*]*/
#if defined(ACS_RTEE) /*[*/
    case 0xd6: /* CG 0xae */
	return ACS_RTEE;
#endif /*]*/
#if defined(ACS_BTEE) /*[*/
    case 0xc7: /* CG 0xa6 */
	return ACS_BTEE;
#endif /*]*/
#if defined(ACS_TTEE) /*[*/
    case 0xd7: /* CG 0xaf */
	return ACS_TTEE;
#endif /*]*/
#if defined(ACS_VLINE) /*[*/
    case 0x85: /* CG 0xa84? */
	return ACS_VLINE;
#endif /*]*/
#if defined(ACS_LEQUAL) /*[*/
    case 0x8c: /* CG 0xf7 */
	return ACS_LEQUAL;
#endif /*]*/
#if defined(ACS_GEQUAL) /*[*/
    case 0xae: /* CG 0xd9 */
	return ACS_GEQUAL;
#endif /*]*/
#if defined(ACS_NEQUAL) /*[*/
    case 0xbe: /* CG 0x3e */
	return ACS_NEQUAL;
#endif /*]*/
#if defined(ACS_BULLET) /*[*/
    case 0xa3: /* CG 0x93 */
	return ACS_BULLET;
#endif /*]*/
    case 0xad:
	return '[';
    case 0xbd:
	return ']';
    default:
	return -1;
    }
}

static void
display_ge(unsigned char ebc, attr_pair_t *attrs)
{
    int c;
    char mb[16];
    int len;

#if defined(CURSES_WIDE) /*[*/
    if (appres.c3270.acs)
#endif /*]*/
    {
	/* Try UCS first. */
	c = apl_to_acs(ebc);
	if (c != -1) {
	    addch(c);
	    return;
	}
    }

    /* See if it's an underlined alphabetic. */
    c = apl_to_unicode(ebc, EUO_APL_CIRCLED);
    if (unicode_is_apl_circled(c)) {
	attr_set(attrs->attrs | A_UNDERLINE, attrs->pair, NULL);
	addch(unicode_uncircle(c));
	attr_set(attrs->attrs, attrs->pair, NULL);
	return;
    }

    /* Then try Unicode. */
    len = ebcdic_to_multibyte_x(ebc, CS_GE, mb, sizeof(mb),
	    EUO_BLANK_UNDEF | (appres.c3270.ascii_box_draw? EUO_ASCII_BOX: 0),
	    NULL);
    if (len > 0) {
	len--;
    }
#if defined(CURSES_WIDE) /*[*/
    addstr(mb);
#else /*][*/
    if (len > 1) {
	addch(mb[0] & 0xff);
    } else {
	addch(' ');
    }
#endif /*]*/
}

void
screen_final(void)
{
    char *cl;

    if ((cl = tigetstr("clear")) != NULL) {
	putp(cl);
    }
}

/**
 * Check if an area of the screen is selected.
 *
 * @param[in] baddr	Buffer address.
 *
 * @return true if cell is selected
 */
bool
screen_selected(int baddr _is_unused)
{
    return false;
}

/**
 * Set the scrollbar thumb.
 *
 * @param[in] top	Where the top of the scrollbar should be (percentage)
 * @param[in] shown	How much of the scrollbar to show (percentage)
 * @param[in] saved	Number of lines saved
 * @param[in] screen	Size of a screen
 * @param[in] back	Number of lines scrolled back
 */
void
screen_set_thumb(float top _is_unused, float shown _is_unused,
	int saved _is_unused, int screen _is_unused, int back _is_unused)
{
}

/**
 * Change the model number, from a script.
 *
 * @param[in] mn	Model number
 * @param[in] ovc	Oversize columns
 * @param[in] ovr	Oversize rowa.
 */
void
screen_change_model(int mn, int ovc, int ovr)
{
    assert(false);
}

/**
 * Enable or disable the cursor.
 *
 * @param[in] on	Enable (true) or disable (false) the cursor display.
 */
void
enable_cursor(bool on)
{
    cursor_enabled = on;

    if (screen_initted && !isendwin()) {
	curs_set(on? 1: 0);
    }
}

/**
 * Report curses info.
 *
 * @returns Curses info
 */
const char *
query_curses(void)
{
    return txAsprintf("Provider: %s\nTerminal: rows %d columns %d colors %s mouse %s wchar %s color-mode %s",
#if defined(NCURSES_VERSION) /*[*/
	    txAsprintf("ncurses %s %d", NCURSES_VERSION, NCURSES_VERSION_PATCH),
#else /*][*/
	    "curses",
#endif /*]*/
	    pending_rows? pending_rows: cursesLINES,
	    pending_cols? pending_cols: cursesCOLS,
	    screen_initted? txAsprintf("%d", COLORS): "uninitialized",
	    mouse_state_name[mouse_state],
#if defined(CURSES_WIDE) /*[*/
	    "true",
#else /*][*/
	    "false",
#endif /*]*/
	    color_mode_name[color_mode]);
}

/* Report if screen color support is unknown. */
bool
product_has_known_color(void)
{
    return screen_initted;
}

/* Connection state change handler. */
static void
screen_connect(bool ignored)
{
    if (!PCONNECTED) {
	/* Put back the original screen dimensions. */
	set_cols_rows(orig_model_num, orig_ov_auto? -1: orig_ov_cols, orig_ov_auto? -1: orig_ov_rows);
    }

    /* Update the OIA. */
    status_connect(ignored);
}

/**
 * Screen module registration.
 */
void
screen_register(void)
{
    static query_t queries[] = {
	{ KwCurses, query_curses, NULL, QF_MULTILINE | QF_TRACEHDR }
    };
    static toggle_register_t toggles[] = {
	{ MONOCASE,	toggle_monocase,	0 },
	{ SHOW_TIMING,	toggle_showTiming,	0 },
	{ UNDERSCORE,	toggle_underscore,	0 },
	{ VISIBLE_CONTROL, toggle_visibleControl, 0 },
	{ CROSSHAIR,	toggle_crosshair,	0 },
	{ TYPEAHEAD,	NULL,			0 }
    };
    static action_table_t screen_actions[] = {
	{ AnRedraw,	Redraw_action,	ACTION_KE }
    };

    /* Register the toggles. */
    register_toggles(toggles, array_count(toggles));

    /* Register the queries. */
    register_queries(queries, array_count(queries));

    /* Register for state changes. */
    register_schange(ST_NEGOTIATING, status_connect);
    register_schange(ST_CONNECT, screen_connect);
    register_schange(ST_3270_MODE, status_3270_mode);
    register_schange(ST_PRINTER, status_printer);

    /* Register the actions. */
    register_actions(screen_actions, array_count(screen_actions));
}
