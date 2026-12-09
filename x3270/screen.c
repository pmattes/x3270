/*
 * Copyright (c) 1993-2026 Paul Mattes.
 * Copyright (c) 1990, Jeff Sparkes.
 * Copyright (c) 1989, Georgia Tech Research Corporation (GTRC), Atlanta,
 *  GA 30332.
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
 *     * Neither the names of Paul Mattes, Jeff Sparkes, GTRC nor their
 *       contributors may be used to endorse or promote products derived
 *       from this software without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY PAUL MATTES, JEFF SPARKES AND GTRC "AS IS"
 * AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO,
 * THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
 * PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL PAUL MATTES, JEFF SPARKES OR
 * GTRC BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY,
 * OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT
 * OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR
 * BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY,
 * WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE
 * OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE,
 * EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */

/*
 *	screen.c
 *		This module handles the X display.  It has been extensively
 *		optimized to minimize X drawing operations.
 */

#include "globals.h"
#include "xglobals.h"

#include <X11/IntrinsicP.h>
#include <X11/StringDefs.h>
#include <X11/Xatom.h>
#include <X11/Shell.h>
#include <X11/Composite.h>
#include <X11/Xaw/Dialog.h>
#include <X11/Xaw/Scrollbar.h>
#include <X11/Xaw/Form.h>
#include <X11/Xaw/Label.h>
#include "Husk.h"
#include <X11/cursorfont.h>
#include <X11/keysym.h>
#include <assert.h>
#include <errno.h>
#include <locale.h>
#include "3270ds.h"
#include "font_family.h"
#include "appres.h"
#include "screen.h"
#include "ctlr.h"
#include "cg.h"
#include "resources.h"
#include "toggles.h"

#include "actions.h"
#include "codepage.h"
#include "ctlrc.h"
#include "display8.h"
#include "display_charsets.h"
#include "display_charsets_dbcs.h"
#include "host.h"
#include "keymap.h"
#include "kybd.h"
#include "names.h"
#include "nvt.h"
#include "nvt_gui.h"
#include "popups.h"
#include "query.h"
#include "save.h"
#include "scale.h"
#include "screen.h"
#include "scroll.h"
#include "see.h"
#include "status.h"
#include "tables.h"
#include "telnet.h"
#include "toupper.h"
#include "trace.h"
#include "txa.h"
#include "unicodec.h"
#include "unicode_dbcs.h"
#include "utils.h"
#include "varbuf.h"
#include "vstatus.h"
#include "xactions.h"
#include "xappres.h"
#include "xio.h"
#include "xkeypad.h"
#include "xlfd.h"
#include "xmenubar.h"
#include "xsave.h"
#include "xscreen.h"
#include "xscroll.h"
#include "xstatus.h"
#include "xpopups.h"
#include "xtables.h"

#if defined(HAVE_SYS_SELECT_H) /*[*/
#include <sys/select.h>		/* fd_set declaration */
#endif /*]*/

#include "x3270.bm"
#include "wait.bm"

#define SCROLLBAR_WIDTH	15

#define NO_BANG(s)	(((s)[0] == '!')? (s)+1: (s))

#if !defined(NBBY) /*[*/
#define NBBY 8
#endif /*]*/
#define BPW	(NBBY * sizeof(unsigned long))

#define MAX_FONTS	50000

#define SELECTED(baddr)		(selected[(baddr)/8] & (1 << ((baddr)%8)))
#define SET_SELECT(baddr)	(selected[(baddr)/8] |= (1 << ((baddr)%8)))

#define COVER_PENDING		((xappres.fullscreen || xappres.maximize) && !fullmax_done)
#define COVER_TRIGGERED		((xappres.fullscreen || xappres.maximize) && fullmax_done)

#define DEFAULT_SCALE		100
#define MIN_SCALE_MULT		1.0
#define MAX_SCALE_MULT		2.5
#define SCALE_MIDDLE_MULT	25.0
#define MIN_SCALE_PERCENT	100
#define MAX_SCALE_PERCENT	250
#define DEFAULT_DPI		96
#define MIN_DPI			96
#define MAX_DPI			(int)(DEFAULT_DPI * MAX_SCALE_MULT)
#define DEFAULT_FONT_HEIGHT	14

/* Globals */
Dimension       main_width;		/* desired toplevel width */
bool            scrollbar_changed = false;
bool            model_changed = false;
bool		efont_changed = false;
bool		oversize_changed = false;
bool		scheme_changed = false;
bool		scale_changed = false;
Pixel           keypadbg_pixel;
bool            flipped = false;
Pixmap          x3270_icon;
bool		shifted = false;
struct font_list *font_list = (struct font_list *) NULL;
int             font_count = 0;
int             resource_font_count = 0;
struct font_family *font_families = (struct font_family *) NULL;
int             font_family_count = 0;
char	       *efontname;
char           *efont_charset;
char           *efont_charset_dbcs;
bool		efont_matches = true;
unsigned long	efont_scale_size = 0UL;
bool		efont_is_scalable = false;
bool		efont_has_variants = false;
char	       *full_efontname;
char	       *full_efontname_dbcs;
bool		visible_control = false;
unsigned	fixed_width, fixed_height;
bool		user_resize_allowed = true;
int		hhalo, vhalo;
bool     	maximized = false;
bool     	iconic = false;
bool		fullscreen = false;

#define gray_width 2
#define gray_height 2
static char gray_bits[] = { 0x01, 0x02 };

/* Statics */
static struct {
    unsigned dpi;	/* display DPI */
    unsigned percent;	/* scale percent */
    bool clamped;	/* true if dpi/scale clamped to min/max */
    const char *via;	/* how scale was learned */
    char *efontname;	/* emulator fontname */
    Dimension font_height; /* target font height */
    bool switching;	/* true if switch in progress (force efontname to be used) */
} scale = {
    DEFAULT_DPI,
    DEFAULT_SCALE,
    false,
    "default",
    NULL,
    DEFAULT_FONT_HEIGHT,
    false
};
static unsigned char  *selected;	/* selection bitmap */
static bool	allow_resize;
static Dimension main_height;		/* desired toplevel width */
static struct sp *temp_image;		/* temporary for X display */
static Pixel	colorbg_pixel;
static bool	crosshair_enabled = true;
static bool     cursor_displayed = false;
static bool	lower_crosshair_displayed = false;
static bool     cursor_enabled = false;
static bool     cursor_blink_pending = false;
static XtIntervalId cursor_blink_id;
static int	field_fg[4];
static bool     in_focus = false;
static bool     line_changed = false;
static bool     cursor_changed = false;
static Widget   container;
static Widget   scrollbar;
static Widget	container_cover;
static Dimension menubar_height;
static Dimension container_width;
static Dimension cwidth_nkp;		/* container width, without integral keypad */
static Dimension container_height;
static Dimension scrollbar_width;
static char    *aicon_text = NULL;
static XFontStruct *ailabel_font;
static Dimension aicon_label_height = 0;
static GC       ailabel_gc;
static Pixel    cpx[16];
static bool     cpx_done[16];
static Pixel    normal_pixel;
static Pixel    select_pixel;
static Pixel    bold_pixel;
static Pixel    selbg_pixel;
static Pixel    cursor_pixel;
static bool     text_blinking_on = true;
static bool     text_blinkers_exist = false;
static bool     text_blink_scheduled = false;
static XtIntervalId text_blink_id;
static XtTranslations screen_t00 = NULL;
static XtTranslations screen_t0 = NULL;
static XtTranslations container_t00 = NULL;
static XtTranslations container_t0 = NULL;
static XChar2b *rt_buf = (XChar2b *) NULL;
static char    *color_name[16] = {
    NULL, NULL, NULL, NULL,
    NULL, NULL, NULL, NULL,
    NULL, NULL, NULL, NULL,
    NULL, NULL, NULL, NULL
};
static bool	initial_popup_ticking = false;
static bool	need_keypad_first_up = false;
static bool	highlight_bold = false;
static bool	fullmax_done = false;

static int	current_shift_mask;
struct {
    bool valid;
    unsigned mask;
} suppressed_shift = { false, 0 };

static Pixmap   inv_icon;
static Pixmap   wait_icon;
static Pixmap   inv_wait_icon;
static bool     icon_inverted = false;
static Widget	icon_shell;

static struct font_list *font_last = (struct font_list *) NULL;

static struct {
    Font font;
    XFontStruct *font_struct;
    bool unicode;
    int char_height;
    int char_width;
    int ascent;
    int descent;
    int xtra_width;
    int d16_ix;
} dbcs_font;
static void xim_init(void);
XIM im;
XIC ic;
bool xim_error = false;
char *locale_name = NULL;
int ovs_offset = 1;
typedef struct {
    XIMStyle style;
    char *description;
} im_style_t;
static XIMStyle style;
char ic_focus;
static void send_spot_loc(void);

static const char *resize_font_for_scale(void);

static unsigned char blank_map[32];
#define BKM_SET(n)	blank_map[(n)/8] |= 1 << ((n)%8)
#define BKM_ISSET(n)	((blank_map[(n)/8] & (1 << ((n)%8))) != 0)

enum fallback_color { FB_WHITE, FB_BLACK };
static enum fallback_color ibm_fb = FB_WHITE;

static char *default_display_charset = "3270cg-1a,3270cg-1,iso10646-1,iso8859-1";
static char *required_display_charsets;

static int crosshair_fg = HOST_COLOR_PURPLE;

#define CROSSABLE	(toggled(CROSSHAIR) && cursor_enabled && \
			 crosshair_enabled && in_focus)
#define CROSSED(b)	((BA_TO_COL(b) == cursor_col) || \
			 (BA_TO_ROW(b) == cursor_row))

#define CROSS_FG	(mode3279? (GC_NONDEFAULT | crosshair_fg) : FA_INT_NORM_NSEL)

static bool keypad_was_up = false;

/*
 * The screen state structure.  This structure is swapped whenever we switch
 * between normal and active-iconic states.
 */
#define NGCS	16
struct sstate {
    Widget          widget;	/* the widget */
    Window          window;	/* the window */
    struct sp       *image;	/* what's on the X display */
    int             cursor_daddr;	/* displayed cursor address */
    bool	    xh_alt;	/* crosshair was drawn in alt area */
    bool            exposed_yet;	/* have we been exposed yet? */
    bool            overstrike;	/* are we overstriking? */
    Dimension       screen_width;	/* screen dimensions in pixels */
    Dimension       screen_height;
    GC              gc[NGCS * 2],	/* standard, inverted GCs */
		    selgc[NGCS],	/* color selected text GCs */
		    mcgc,		/* monochrome block cursor GC */
		    ucgc,		/* unique-cursor-color cursor GC */
		    invucgc,	/* inverse ucgc */
		    clrselgc;	/* selected clearing GC */
    int             char_height;
    int             char_width;
    Font		fid;
    XFontStruct   *font;
    int		   ascent;
    int		   descent;
    int		   xtra_width;
    bool           standard_font;
    bool	   extended_3270font;
    bool	   full_apl_font;
    bool           font_8bit;
    bool	   font_16bit;
    bool	   funky_font;
    bool           obscured;
    bool           copied;
    bool	   unicode_font;
    int		   d8_ix;
    unsigned long  odd_width[256 / BPW];
    unsigned long  odd_lbearing[256 / BPW];
    XChar2b       *hx_text;
    int            nhx_text;
};
static struct sstate nss;
static struct sstate iss;
static struct sstate *ss = &nss;
static char *pending_title;

#define	INIT_ODD(odd)	memset(odd, '\0', sizeof(odd))
#define SET_ODD(odd, n)	(odd)[(n) / BPW] |= 1 << ((n) % BPW)
#define IS_ODD(odd, n)	((odd)[(n) / BPW] & 1 << ((n) % BPW))

#define DEFAULT_CHAR(f) (((f)->default_char >= (f)->min_char_or_byte2 && \
			  (f)->default_char <= (f)->max_char_or_byte2)? \
			    (f)->default_char: 32)
#define WHICH_CHAR(f, n) (((n) < (f)->min_char_or_byte2 || \
			   (n) > (f)->max_char_or_byte2)? \
			    DEFAULT_CHAR(f) : (n))
#define PER_CHAR(f, n)	((f)->per_char[WHICH_CHAR(f, n) - (f)->min_char_or_byte2])

/* Globals based on nss, used mostly by status and select routines. */
Widget         *screen = &nss.widget;
Window         *screen_window = &nss.window;
int            *char_width = &nss.char_width;
int            *char_height = &nss.char_height;
int            *ascent = &nss.ascent;
int            *descent = &nss.descent;
bool           *standard_font = &nss.standard_font;
bool           *font_8bit = &nss.font_8bit;
bool           *font_16bit = &nss.font_16bit;
bool           *extended_3270font = &nss.extended_3270font;
bool           *full_apl_font = &nss.full_apl_font;
bool           *funky_font = &nss.funky_font;
int            *xtra_width = &nss.xtra_width;
Font           *fid = &nss.fid;
Dimension      *screen_height = &nss.screen_height;

/* Mouse-cursor state */
enum mcursor_state { LOCKED, NORMAL, WAIT };
static enum mcursor_state mcursor_state = LOCKED;
static enum mcursor_state icon_cstate = NORMAL;

/* Dumb font cache. */
typedef char split_t[XLFD_NUM_FIELDS][256];
typedef struct dfc {
    struct dfc *next;
    char *name;
    char *weight;
    int points;
    char *spacing;
    char *charset;
    bool good;
    int split_count;
    split_t split;
} dfc_t;
static dfc_t *dfc = NULL, *dfc_last = NULL;
static bool have_3270_fonts;

static void aicon_init(void);
static void aicon_reinit(unsigned cmask);
static void screen_focus(bool in);
static void make_gc_set(struct sstate *s, int i, Pixel fg, Pixel bg);
static void make_gcs(struct sstate *s);
static void put_cursor(int baddr, bool on);
static void resync_display(struct sp *buffer, int first, int last);
static void draw_fields(struct sp *buffer, int first, int last);
static void render_text(struct sp *buffer, int baddr, int len, bool block_cursor, struct sp *attrs);
static void cursor_on(const char *why);
static void schedule_cursor_blink(void);
static void schedule_text_blink(void);
static void inflate_screen(void);
static int fa_fg(unsigned char fa);
static void redraw_lower_crosshair(void);
static bool cursor_off(const char *why, bool including_lower_crosshair, bool *xwo);
static void draw_aicon_label(void);
static void set_mcursor(void);
static void scrollbar_init(bool is_reset);
static void init_fonts_from_resources(char *charset_name);
static void allocate_pixels(void);
static int fl_baddr(int baddr);
static GC get_gc(struct sstate *s, int color);
static GC get_selgc(struct sstate *s, int color);
static void default_color_scheme(void);
static bool xfer_color_scheme(char *cs, bool do_popup);
static void set_font_globals(XFontStruct *f, const char *ef, const char *fef, Font ff, bool is_dbcs);
static void screen_connect(bool ignored);
static void cancel_blink(void);
static void render_blanks(int baddr, int height, struct sp *buffer);
static void resync_text(int baddr, int len, struct sp *buffer);
static void screen_reinit(unsigned cmask);
static void aicon_font_init(void);
static void aicon_size(Dimension *iw, Dimension *ih);
static void invert_icon(bool inverted);
static char *lff_single(const char *name, const char *reqd_display_charset, bool is_dbcs);
static const char *find_partial_efont(const char *selector, const char *reqd_display_charset);
static char *load_fixed_font(const char *names, const char *reqd_charsets);
static void lock_icon(enum mcursor_state state);
static char *expand_cslist(const char *s);
static void hollow_cursor(int baddr);
static void xlate_dbcs(unsigned char, unsigned char, XChar2b *);
static void xlate_dbcs_unicode(ucs4_t, XChar2b *);
static void dfc_init(void);
static const char *dfc_search_family(const char *charset, dfc_t **dfc, void **cookie);
static void check_scalable_and_variants(const char *font_name, bool *scalable, bool *variants);
static char *find_variant(const char *font_name, bool bigger);

static action_t SetFont_action;
static action_t Title_action;
static action_t WindowState_action;

static XChar2b apl_to_udisplay(int d8_ix, unsigned char c);
static XChar2b apl_to_ldisplay(unsigned char c);

static void scale_init(void);

/* Resize font description. */
struct rsfont_desc {
    char *name;
    int width;
    int height;
    int descent;
    int pixelsize;
    int total_width;	/* transient */
    int total_height;	/* transient */
    int area;		/* transient */
};

/* Resize font list. */
struct rsfont {
    struct rsfont *next;
    struct rsfont_desc desc;
};

/* Resource-defined resize fonts. */
static struct rsfont *resource_rsfonts;

/* Dynamic resize font cache. */
typedef struct drc {
    struct drc *next;
    char *key;		/* first 7 properties */
    bool scalable;	/* true if font is scalable */
    union {
	struct rsfont_desc **rsfont_descs; /* Array of rsfont_desc, if scalable */
	struct rsfont *rsfonts; /* Linked list of struct rsfont, if not scalable */
    } u;
} drc_t;
static struct drc *drc;

#define BASE_MASK		0x0f	/* mask for 16 actual colors */
#define INVERT_MASK		0x10	/* toggle for inverted colors */
#define GC_NONDEFAULT		0x20	/* distinguishes "color 0" from zeroed
					    memory */

#define COLOR_MASK		(GC_NONDEFAULT | BASE_MASK)
#define INVERT_COLOR(c)		((c) ^ INVERT_MASK)
#define NO_INVERT(c)		((c) & ~INVERT_MASK)

#define DEFAULT_PIXEL		(mode3279 ? HOST_COLOR_BLUE : FA_INT_NORM_NSEL)
#define PIXEL_INDEX(c)		((c) & BASE_MASK)

/* Convert a host color (0 or 0xfx) to a sp color. */
#define HCOLOR_TO_SPCOLOR(c)	((c)? (GC_NONDEFAULT | ((c) & COLOR_MASK)): 0)

/* Smallest and largest font sizes searched for scalable fonts. */
#define F_MIN	2
#define F_MAX	100

static struct {
    bool ticking;
    Dimension width, height;
    Position x, y;
    XtIntervalId id;

    bool move_ticking;
    XtIntervalId move_id;
} cn;
static Position main_x = 0, main_y = 0;
static void do_resize(void);

static int split_name(const char *name, split_t res);

/*
 * Rescale a dimension according to the DPI settings.
 */
Dimension
rescale(Dimension d)
{
    return (d * scale.percent) / 100;
}

/*
 * Save 00 event translations.
 */
void
save_00translations(Widget w, XtTranslations *t00)
{
    *t00 = w->core.tm.translations;
}

/*
 * Define our event translations
 */
void
set_translations(Widget w, XtTranslations *t00, XtTranslations *t0)
{
    struct trans_list *t;

    if (t00 != NULL) {
	XtOverrideTranslations(w, *t00);
    }

    for (t = trans_list; t != NULL; t = t->next) {
	    XtOverrideTranslations(w, lookup_tt(t->name, NULL));
    }

    *t0 = w->core.tm.translations;
}

/*
 * Add or clear a temporary keymap.
 */
void
screen_set_temp_keymap(XtTranslations trans)
{
    if (trans != NULL) {
	XtOverrideTranslations(nss.widget, trans);
	XtOverrideTranslations(container, trans);
    } else {
	XtUninstallTranslations(nss.widget);
	XtOverrideTranslations(nss.widget, screen_t0);
	XtUninstallTranslations(container);
	XtOverrideTranslations(container, container_t0);
    }
}

/*
 * Change the baselevel keymap.
 */
void
screen_set_keymap(void)
{
    XtUninstallTranslations(nss.widget);
    set_translations(nss.widget, &screen_t00, &screen_t0);
    XtUninstallTranslations(container);
    set_translations(container, &container_t00, &container_t0);
}

/*
 * Crosshair color init.
 */
static void
crosshair_fg_init(void)
{
    int c = decode_host_color(appres.interactive.crosshair_color);

    if (c >= 0) {
	crosshair_fg = c;
    } else {
	xs_warning("Invalid %s: %s", ResCrosshairColor, appres.interactive.crosshair_color);
	crosshair_fg = HOST_COLOR_PURPLE;
    }
}

/*
 * Screen pre-initialization (before charset init).
 */
void
screen_preinit(void)
{
    dfc_init();
    scale_init();
}

/*
 * Clear fixed_width and fixed_height.
 */
static void
clear_fixed(void)
{
    if (!(maximized | fullscreen) && user_resize_allowed && (fixed_width || fixed_height)) {
	vctrace(TC_UI, "clearing fixed_width and fixed_height\n");
	fixed_width = 0;
	fixed_height = 0;
    }
}

/**
 * @brief Implement the selected scale.
 */
static void
do_scale(bool force)
{
    vctrace(TC_UI, "do_scale(%s): scale %d%% dpi %d via %s%s\n",
	    force? "force": "no force",
	    scale.percent, scale.dpi, scale.via,
	    scale.clamped? ", clamped": "");

    hhalo = HHALO;
    vhalo = VHALO;

    if (force || scale.percent >= 100) {
	scale_t scaled;
	XrmDatabase dd;

	scale_fonts((unsigned)scale.percent, &scaled);
	dd = XrmGetStringDatabase(scaled.resources);
	XrmMergeDatabases(dd, &rdb);

	/* If rescaling (force is true), find our own scaled font, too. */
	const char *scaled_efont = NULL;
	if (force) {
	    scaled_efont = resize_font_for_scale();
	}

	/* Remember the scaled font. */
	Replace(scale.efontname, scaled_efont? NewString(scaled_efont): NewString(scaled.efont));

	vctrace(TC_UI, "do_scale: scale_fonts(%u) -> efontname %s\ndo_scale: resources:\n", scale.percent, scale.efontname);
	const char *nl;
	const char *resp = scaled.resources;
	while ((nl = strchr(resp, '\n')) != NULL) {
	    vctrace(TC_UI, " %.*s", (int)(nl - resp + 1), resp);
	    resp = nl + 1;
	}
	if (*resp) {
	    vctrace(TC_UI, " %s\n", resp);
	}

	scale_free(&scaled);
    }
}

/**
 * @brief Translate a scale resource value to a percentage.
 *
 * @param[in] s		Text to evaluate
 * @param[out] percent	Translated percentage
 * @param[out] dpi	Translated dpi
 * @param[out] clamped	True if value was clamped
 * @returns sc_result
 */
enum sc_result
scale_to_percent(const char *s, unsigned *percent, unsigned *dpi, bool *clamped)
{
    *percent = 100;
    *dpi = DEFAULT_DPI;
    *clamped = false;
    enum sc_result ret = SC_PERCENT;

    bool force_multiplier = false;
    bool force_percentage = false;
    size_t sl = strlen(s);
    if (sl > 1) {
	if (s[sl - 1] == 'x') {
	    force_multiplier = true;
	    sl--;
	} else if (s[sl - 1] == '%') {
	    force_percentage = true;
	    sl--;
	}
    }
    char *end;
    float f = strtof(s, &end);
    if (end != &s[sl]) {
	return SC_INVALID;
    }

    /*
     * This is a bit involved.
     *
     * When neither a '%' or 'x' suffix is supplied, 'small' numbers are guessed to
     * be scale, and 'big' numbers are guessed to be percentages. The tricky bit is
     * the cut-off between the two, because we want to interpret a reasonable scale
     * like 3 or 4 as 'the biggest we can go', and we want to interpret a small
     * percentage like 75 as 'the smallest we can go'. So I arbitrarily picked 25
     * as the cut-off: less than 25 is a scale, and 25 and up is a percentage.
     *
     * If you don't like it, use the suffix.
     */
    if (force_multiplier || (!force_percentage && f < SCALE_MIDDLE_MULT)) {
	if (f < MIN_SCALE_MULT) {
	    f = MIN_SCALE_MULT;
	    *clamped = true;
	} else if (f > MAX_SCALE_MULT) {
	    f = MAX_SCALE_MULT;
	    *clamped = true;
	}
	*percent = (unsigned)(100 * f);
	*dpi = (unsigned)(DEFAULT_DPI * f);
	ret = SC_MULTIPLIER;
    } else {
	if (f < (float)MIN_SCALE_PERCENT) {
	    f = MIN_SCALE_PERCENT;
	    *clamped = true;
	} else if (f > (float)MAX_SCALE_PERCENT) {
	    f = MAX_SCALE_PERCENT;
	    *clamped = true;
	}
	*dpi = (DEFAULT_DPI * f) / 100;
	*percent = (int)f;
	ret = SC_PERCENT;
    }
    return ret;
}

/*
 * Get the DPI of the display.
 */
static void
scale_init(void)
{
    char *type;
    XrmValue value;
    bool dpi_override = false;

    if (appres.interactive.scale != NULL && appres.interactive.scale[0]) {
	unsigned percent = 100, dpi = DEFAULT_DPI;
	bool clamped = false;
	enum sc_result rv = scale_to_percent(appres.interactive.scale, &percent, &dpi, &clamped);
	if (rv < 0) {
	    popup_an_error("Invalid %s syntax: '%s'\n", ResScale, scatv(appres.interactive.scale));
	} else {
	    scale.percent = percent;
	    scale.dpi = dpi;
	    scale.clamped = clamped;
	    scale.via = (rv == SC_PERCENT)? "res:scale:percent": "res:scale:multiplier";
	    dpi_override = true;
	}
    } else {
	unsigned long rdpi = 0;

	char *res_dpi = xappres.dpi;

	if (res_dpi != NULL && res_dpi[0]) {
	    size_t sl = strlen(res_dpi);
	    char *end;
	    unsigned long xdpi = strtoul(res_dpi, &end, 10);
	    if (end != &res_dpi[sl]) {
		popup_an_error("Invalid %s syntax: '%s'\n", ResDpi, scatv(xappres.dpi));
	    } else {
		rdpi = xdpi;
		scale.via = "res:dpi";
	    }
	} else if (XrmGetResource(rdb, "Xft.dpi", "Xft.dpi", &type, &value) == True && !strcmp(type, "String")) {
	    /* Don't whine about syntax errors. */
	    rdpi = strtoul(value.addr, NULL, 10);
	    scale.via = "Xft";
	}

	if (rdpi > 0) {
	    if (rdpi < MIN_DPI) {
		rdpi = MIN_DPI;
		scale.clamped = true;
	    } else if (rdpi > MAX_DPI) {
		rdpi = MAX_DPI;
		scale.clamped = true;
	    }
	    scale.dpi = rdpi;
	    scale.percent = (scale.dpi * 100) / DEFAULT_DPI;
	    dpi_override = true;
	}
    }
    if (!dpi_override) {
	scale.via = "default";
    }
    scale.font_height = rescale(DEFAULT_FONT_HEIGHT);

    do_scale(false);
}

/*
 * @brief Re-scale at runtime.
 *
 * @param[in] scale_percent	New scale percentage
 * @param[in] cause		Trigger for change
 */
void
scale_reinit(unsigned scale_percent, sr_cause_t cause)
{
    if (scale.percent != scale_percent) {
	scale.percent = scale_percent;
	scale.dpi = (DEFAULT_DPI * scale_percent) / 100;
	scale.clamped = false;
	scale.font_height = rescale(DEFAULT_FONT_HEIGHT);
	switch (cause) {
	case SR_DEFAULT:
	    /* does not happen in practice */
	    scale.via = "default";
	    break;
	case SR_RESOURCE:
	    /* does not happen in practice */
	    break;
	case SR_MENU:
	    scale.via = "menu";
	    break;
	case SR_TOGGLE:
	    scale.via = "toggle";
	    break;
	}

	/* Force a new font to be selected and loaded in the codepage-switch logic... */
	scale.switching = true;

	do_scale(true);
	screen_newcodepage(txdFree(NewString(get_codepage_name())));

	/* Update the screen. */
	screen_reinit(FONT_CHANGE | SCALE_CHANGE);

	/* Update the keypad. */

	/* ...and turn it back off. */
	scale.switching = false;

	scale_changed = true;
    }
}

/*
 * @brief Gets the current scale percentage.
 *
 * @returns Scale percentage.
 */
unsigned
screen_get_scale(void)
{
    return scale.percent;
}

/**
 * @brief Dump the emulator font information.
 */
static const char *
efont_dump(void)
{
    varbuf_t r;

    vb_init(&r);
    vb_appendf(&r, "sbcs font %s\n", full_efontname);
    vb_appendf(&r, "sbcs type %s encoding %s width %d height %d",
	    *standard_font? "standard-X11": "3270cg", efont_charset, nss.char_width, nss.char_height);
    if (dbcs) {
	vb_appendf(&r, "\ndbcs font %s\n", full_efontname_dbcs);
	vb_appendf(&r, "dbcs type standard-X11 encoding %s width %d height %d",
		efont_charset_dbcs, dbcs_font.char_width, dbcs_font.char_height);
    }
    return txdFree(vb_consume(&r));
}

/**
 * @brief Dump the window ID.
 */
static const char *
windowid_dump(void)
{
    return txAsprintf("0x%lx", XtWindow(toplevel));
}

/**
 * @brief Dump the screen scaling information.
 */
static const char *
scale_dump(void)
{
    return txAsprintf("scale %d%% dpi %d via %s clamped %s", scale.percent, scale.dpi, scale.via, TrueFalse(scale.clamped));
}

/**
 * @brief qsort comparison function for unsigned integers.
 *
 * @param[in] a		First value
 * @param[in] b		Second value
 *
 * @returns -1 if a < b, 0 if a == b, >0 if a > b
 */
static int
ucmp(const void *a, const void *b)
{
    unsigned ua = *(unsigned *)a;
    unsigned ub = *(unsigned *)b;
    return (int)ua - (int)ub;
}

/**
 * @brief Initialize the readable font size database.
 */
static void
init_readable(void)
{
    const char **names = scaled_font_names();
    for (int n = 0; names[n] != NULL; n++) {
	const char *name = names[n];
        const char *xxx = strstr(name, HEIGHT_PLACEHOLDER);
	bool scalable = false;

	if (xxx == NULL) {
	    vctrace(TC_UI, "init_readable: %s has no %s\n", name, HEIGHT_PLACEHOLDER);
	    continue;
	}
	const char *scalable_name = txAsprintf("%.*s0%s", (int)(xxx - name), name, xxx + strlen(HEIGHT_PLACEHOLDER));
	int count;
	char **matches = XListFonts(display, scalable_name, 1, &count);
	if (matches != NULL) {
	    XFreeFontNames(matches);
	    scalable = true;
	}
	const char *any_name = txAsprintf("%.*s*%s", (int)(xxx - name), name, xxx + strlen(HEIGHT_PLACEHOLDER));
	matches = XListFonts(display, any_name, MAX_FONTS, &count);
	if (matches == NULL) {
	    vctrace(TC_UI, "init_readable: %s does not exist\n", name);
	    continue;
	}

	/* Walk the list. */
	unsigned *sizes = NULL;
	unsigned sizes_count = 0;
	sizes = (unsigned *)XtMalloc(count);
	int last_pixelsize = -1;
	for (int i = 0; i < count; i++) {
	    split_t res;
	    split_name(matches[i], res);
	    unsigned pixelsize = atoi(res[XLFD_PIXELSIZE]);

	    if (pixelsize > 0 && (int)pixelsize != last_pixelsize) {
		bool unique = true;
		for (unsigned j = 0; j < sizes_count; j++) {
		    if (sizes[j] == pixelsize) {
			unique = false;
			break;
		    }
		}
		if (unique) {
		    sizes = (unsigned *)XtRealloc((XtPointer)sizes, sizeof(unsigned) * ++sizes_count);
		    sizes[sizes_count - 1] = pixelsize;
		    last_pixelsize = pixelsize;
		}
	    }
	}

	/* Sort. */
	qsort(sizes, sizes_count, sizeof(unsigned), ucmp);

	XFreeFontNames(matches);
	vctrace(TC_UI, "init_readable: %s%s", name, scalable? " scalable": "");
	if (sizes_count > 0) {
	    for (unsigned i = 0; i < sizes_count; i++) {
		vctrace(TC_UI, " %u", sizes[i]);
	    }
	    scale_set_sizes(n, sizes, sizes_count);
	}
	vctrace(TC_UI, "\n");
    }
}

/*
 * Initialize the screen.
 */
void
screen_init(void)
{
    int i;

    visible_control = toggled(VISIBLE_CONTROL);

    /* Parse the fixed window size, if there is any. */
    if (xappres.fixed_size) {
	char c;

	if (sscanf(xappres.fixed_size, "%ux%u%c", &fixed_width,
				&fixed_height, &c) != 2 ||
			!fixed_width ||
			!fixed_height) {
	    popup_an_error("Invalid fixed size");
	    clear_fixed();
	} else {
	    /* Success. Don't allow user resize operations. */
	    user_resize_allowed = false;
	}
    }
    menubar_snap_enable(user_resize_allowed);

    /* Initialize ss. */
    nss.cursor_daddr = 0;
    nss.xh_alt = false;
    nss.exposed_yet = false;

    /* Initialize "gray" bitmap. */
    if (appres.interactive.mono) {
	gray = XCreatePixmapFromBitmapData(display,
		root_window, (char *)gray_bits,
		gray_width, gray_height,
		xappres.foreground, xappres.background, screen_depth);
    }

    /* Initialize the blank map. */
    memset((char *)blank_map, '\0', sizeof(blank_map));
    for (i = 0; i < 256; i++) {
	if (ebc2asc0[i] == 0x20 || ebc2asc0[i] == 0xa0) {
	    BKM_SET(i);
	}
    }

    /* Initialize the readable resize state. */
    init_readable();

    /* Initialize the emulated 3270 controller hardware. */
    ctlr_init(ALL_CHANGE);

    /* Initialize the actve icon. */
    aicon_init();

    /* Initialize the status line. */
    status_init();

    /* Initialize the placement of the pop-up keypad. */
    keypad_placement_init();

    /* Initialize the crosshair color. */
    crosshair_fg_init();

    /* Now call the "reinitialize" function to set everything else up. */
    screen_reinit(ALL_CHANGE);
}

/*
 * Re-initialize the screen.
 */
static void
screen_reinit(unsigned cmask)
{
    Dimension cwidth_curr;

    /* Allocate colors. */
    if (cmask & COLOR_CHANGE) {
	if (mode3279) {
	    default_color_scheme();
	    xfer_color_scheme(xappres.color_scheme, false);
	}
	allocate_pixels();

	/*
	 * In color mode, set highlight_bold from the resource.
	 * In monochrome, set it unconditionally.
	 */
	if (mode3279) {
	    highlight_bold = appres.highlight_bold;
	} else {
	    highlight_bold = true;
	}
    }

    /* Define graphics contexts. */
    if (cmask & (FONT_CHANGE | COLOR_CHANGE)) {
	make_gcs(&nss);
    }

    /* Undo the horizonal crosshair buffers. */
    if (cmask & FONT_CHANGE) {
	if (nss.hx_text != NULL) {
	    Replace(nss.hx_text, NULL);
	    nss.nhx_text = 0;
	}
    }

    /* Reinitialize the controller. */
    ctlr_reinit(cmask);

    /* Allocate buffers. */
    if (cmask & MODEL_CHANGE) {
	/* Selection bitmap */
	Replace(selected,
	    (unsigned char *)XtCalloc(sizeof(unsigned char),
				      (maxROWS * maxCOLS + 7) / 8));

	/* X display image */
	Replace(nss.image, (struct sp *)XtCalloc(sizeof(struct sp),
						maxROWS * maxCOLS));
	Replace(temp_image, (struct sp *)XtCalloc(sizeof(struct sp),
						 maxROWS*maxCOLS));

	/* render_text buffers */
	Replace(rt_buf,
	    (XChar2b *)XtMalloc(maxCOLS * sizeof(XChar2b)));
    } else {
	memset((char *) nss.image, 0,
		      sizeof(struct sp) * maxROWS * maxCOLS);
    }

    /* Compute SBCS/DBCS size differences. */
    if ((cmask & FONT_CHANGE) && dbcs) {
	int wdiff, adiff, ddiff;
	char *xs;
	int xx;

#if defined(_ST) /*[*/
	printf("nss ascent %d descent %d\n"
	       "dbcs ascent %d descent %d\n",
	       nss.ascent, nss.descent,
	       dbcs_font.ascent, dbcs_font.descent);
#endif /*]*/

	/* Compute width difference. */
	wdiff = (2 * nss.char_width) - dbcs_font.char_width;
	if (wdiff > 0) {
	    /* SBCS font is too wide */
	    dbcs_font.xtra_width = wdiff;
#if defined(_ST) /*[*/
	    printf("SBCS wider %d\n", wdiff);
#endif /*]*/
	} else if (wdiff < 0) {
	    /* SBCS font is too narrow */
	    if (wdiff % 2) {
		nss.xtra_width = (-wdiff)/2 + 1;
		dbcs_font.xtra_width = 1;
#if defined(_ST) /*[*/
		printf("SBCS odd\n");
#endif /*]*/
	    } else {
		nss.xtra_width = (-wdiff)/2;
	    }
#if defined(_ST) /*[*/
	    printf("DBCS wider %d\n", -wdiff);
#endif /*]*/
	} else {
	    dbcs_font.xtra_width = nss.xtra_width = 0;
#if defined(_ST) /*[*/
	    printf("Width matches.\n");
#endif /*]*/
	}
	/* Add some extra on top of that. */
	if ((xs = getenv("X3270_XWIDTH")) != NULL) {
	    xx = atoi(xs);
	    if (xx && xx < 10) {
		nss.xtra_width += xx;
		dbcs_font.xtra_width += 2*xx;
	    }
	}
	nss.char_width += nss.xtra_width;
	dbcs_font.char_width += dbcs_font.xtra_width;

	/*
	 * Compute height difference, doing ascent and descent
	 * separately.
	 */
	adiff = nss.ascent - dbcs_font.ascent;
	if (adiff > 0) {
#if defined(_ST) /*[*/
	    printf("SBCS higher by %d\n", adiff);
#endif /*]*/
	    dbcs_font.ascent += adiff;
	    dbcs_font.char_height += adiff;
	} else if (adiff < 0) {
#if defined(_ST) /*[*/
	    printf("DBCS higher by %d\n", -adiff);
#endif /*]*/
	    nss.ascent += -adiff;
	    nss.char_height += -adiff;
	} else {
#if defined(_ST) /*[*/
	    printf("Ascent matches\n");
#endif /*]*/
	}
	ddiff = nss.descent - dbcs_font.descent;
	if (ddiff > 0) {
#if defined(_ST) /*[*/
	    printf("SBCS lower by %d\n", ddiff);
#endif /*]*/
	    dbcs_font.descent += ddiff;
	    dbcs_font.char_height += ddiff;
	} else if (ddiff < 0) {
#if defined(_ST) /*[*/
	    printf("DBCS lower by %d\n", -ddiff);
#endif /*]*/
	    nss.descent += -ddiff;
	    nss.char_height += -ddiff;
	} else {
#if defined(_ST) /*[*/
	    printf("Descent matches\n");
#endif /*]*/
	}
	
	/* Add a constant to the height. */
	if ((xs = getenv("X3270_XHEIGHT")) != NULL) {
	    xx = atoi(xs);
	    if (xx && xx < 10) {
		dbcs_font.descent += xx;
		nss.descent += xx;
		nss.char_height += xx;
	    }
	}
    }

    /* Set up a container for the menubar, screen and keypad */

    if (toggled(SCROLL_BAR)) {
	scrollbar_width = rescale(SCROLLBAR_WIDTH);
    } else {
	scrollbar_width = 0;
    }

    if (cmask & (FONT_CHANGE | MODEL_CHANGE | SCROLL_CHANGE)) {
	Dimension sw;
	bool h_clip = false;

	if (fixed_width) {
	    Dimension w, h;

	    /* Compute the horizontal halo. */
	    w = SCREEN_WIDTH(ss->char_width, 0)+2 + scrollbar_width;
	    if (w > fixed_width) {
		vctrace(TC_UI, "Screen is too wide for fixed width, will clip\n");
		hhalo = HHALO;
		h_clip = true;
	    } else {
		/* Set the horizontal halo to center the screen. */
		hhalo = (fixed_width - w) / 2;
	    }

	    /* Compute the vertical halo. */
	    h = menubar_qheight(fixed_width) +
		SCREEN_HEIGHT(ss->char_height, ss->descent, 0)+2;
	    if (kp_placement == kp_integral && xappres.keypad_on) {
		/*
		 * If the integral keypad is on, the fixed height includes it.
		 */
		h += keypad_qheight();
	    }
	    if (h > fixed_height) {
		vctrace(TC_UI, "Screen is too tall for fixed height, will clip\n");
		vhalo = VHALO;
	    } else {
		/*
		 * Center the screen, sort of.
		 * '3' is a magic number here -- the vertical halo is used once
		 * above the screen and twice below. That should change.
		 */
		vhalo = (fixed_height - h) / 3;
	    }
	} else {
	    vhalo = VHALO;
	    hhalo = HHALO;
	}

	/* Increase the horizontal halo to hold the integral keypad. */
	sw = SCREEN_WIDTH(ss->char_width, hhalo)+2 + scrollbar_width;
	if (!h_clip &&
		(!fixed_width || (min_keypad_width() < fixed_width)) &&
		user_resize_allowed &&
		kp_placement == kp_integral &&
		xappres.keypad_on &&
		min_keypad_width() > sw) {
	    hhalo = (min_keypad_width() - (SCREEN_WIDTH(ss->char_width, 0)+2 + scrollbar_width)) / 2;
	}

	nss.screen_width = SCREEN_WIDTH(ss->char_width, hhalo);
	nss.screen_height = SCREEN_HEIGHT(ss->char_height, ss->descent, vhalo);
    }

    if (fixed_width) {
	container_width = fixed_width;
    } else {
	container_width = nss.screen_width+2 + scrollbar_width;
    }
    cwidth_nkp = container_width;

    if (container == NULL) {
	container = XtVaCreateManagedWidget(
		"container", huskWidgetClass, toplevel,
		XtNborderWidth, 0,
		XtNwidth, container_width,
		XtNheight, 10, /* XXX -- a temporary lie to make Xt happy */
		XtNbackground, appres.interactive.mono? xappres.background: colorbg_pixel,
		NULL);
	save_00translations(container, &container_t00);
	set_translations(container, NULL, &container_t0);
	if (appres.interactive.mono) {
	    XtVaSetValues(container, XtNbackgroundPixmap, gray, NULL);
	}
    } else if (!appres.interactive.mono) {
	XtVaSetValues(container, XtNbackground, colorbg_pixel, NULL);
    }

    /* Initialize the menu bar and integral keypad */

    cwidth_curr = xappres.keypad_on? container_width: cwidth_nkp;
    menubar_height = menubar_qheight(cwidth_curr);
    menubar_init((cmask & SCALE_CHANGE) != 0, container, container_width, cwidth_curr);

    if (fixed_height) {
	container_height = fixed_height;
    } else {
	container_height = menubar_height + nss.screen_height+2;
	if (kp_placement == kp_integral && xappres.keypad_on) {
	    container_height += keypad_qheight();
	}
    }
    if (kp_placement == kp_integral) {
	if (cmask & SCALE_CHANGE) {
	    ikeypad_destroy();
	}
	if (xappres.keypad_on) {
	    keypad_init(container,
		    menubar_height + nss.screen_height+2,
		    container_width,
		    false, false);
	} else {
	    ikeypad_destroy();
	}
    }

    /* Create screen and set container dimensions */
    inflate_screen();

    /* Create scrollbar */
    scrollbar_init((cmask & MODEL_CHANGE) != 0);

    XtRealizeWidget(toplevel);
    if (COVER_PENDING) {
	/* The menubar was created before the cover, so it ends up on top. We need to raise the cover over it. */
	XRaiseWindow(display, XtWindow(container_cover));
    }
    if (pending_title != NULL) {
        XChangeProperty(display, XtWindow(toplevel), a_net_wm_name, XInternAtom(display, "UTF8_STRING", False), 8,
                PropModeReplace, (unsigned char *)pending_title, (int)strlen(pending_title));
        Replace(pending_title, NULL);
    }
    nss.window = XtWindow(nss.widget);
    set_mcursor();

    /* Reinitialize the active icon. */
    aicon_reinit(cmask);

    /* Reinitialize the status line. */
    status_reinit(cmask);

    /* Initialize the input method. */
    if ((cmask & CODEPAGE_CHANGE) && dbcs) {
	xim_init();
    }

    cursor_changed = true;

    line_changed = true;

    /* Redraw the screen. */
    xaction_internal(PA_Expose_xaction, IA_REDRAW, NULL, NULL);

    /*
     * We're all done processing the user's request, so allow normal resizing
     * again.
     */
    clear_fixed();
}

/* The initial screen location is stable. Let pop-ups proceed. */
static void
popup_resume_timeout(XtPointer closure _is_unused,
	XtIntervalId *id _is_unused)
{
    initial_popup_ticking = false;

    /* Let the error pop-up pop up. */
    error_popup_resume();

    /* Let the keypad pop up. */
    if (need_keypad_first_up) {
	keypad_first_up();
	if (iconic) {
	    keypad_popdown(&keypad_was_up);
	}
    }
}

/*
 * Set the dimensions of 'toplevel'.
 */
static void
redo_toplevel_size(Dimension width, Dimension height)
{
    if (XtIsRealized(toplevel)) {
	XResizeWindow(display, XtWindow(toplevel), width, height);
    } else {
	XtVaSetValues(container,
		XtNwidth, width,
		XtNheight, height,
		NULL);
    }
}

static void
set_toplevel_sizes(const char *why)
{
    Dimension tw, th;

    tw = container_width;
    th = container_height;
    if (fixed_width) {
	if (!(maximized | fullscreen)) {
	    vctrace(TC_UI, "set_toplevel_sizes(%s), fixed: %dx%d\n", why, fixed_width, fixed_height);
	    redo_toplevel_size(fixed_width, fixed_height);
	    if (!user_resize_allowed) {
		XtVaSetValues(toplevel,
			XtNbaseWidth, fixed_width,
			XtNbaseHeight, fixed_height,
			XtNminWidth, fixed_width,
			XtNminHeight, fixed_height,
			XtNmaxWidth, fixed_width,
			XtNmaxHeight, fixed_height,
			NULL);
	    }
	    XtVaSetValues(container,
		    XtNwidth, fixed_width,
		    XtNheight, fixed_height,
		    NULL);
	}
	main_width = fixed_width;
	main_height = fixed_height;
    } else {
	if (!(maximized | fullscreen)) {
	    vctrace(TC_UI, "set_toplevel_sizes(%s), not fixed: container %hux%hu\n",
		    why, tw, th);
	    redo_toplevel_size(tw, th);
	    if (!allow_resize) {
		XtVaSetValues(toplevel,
			XtNbaseWidth, tw,
			XtNbaseHeight, th,
			XtNminWidth, tw,
			XtNminHeight, th,
			XtNmaxWidth, tw,
			XtNmaxHeight, th,
			NULL);
	    }
	    redo_toplevel_size(container_width, container_height);
	}
	main_width = tw;
	main_height = th;
    }

    keypad_move();
    {
	static bool first = true;
	if (first) {
	    first = false;
	    XtAppAddTimeOut(appcontext, 750, popup_resume_timeout, 0);
	    initial_popup_ticking = true;
	} else {
	    popups_move();
	}
    }
}

static void
inflate_screen(void)
{
    vctrace(TC_UI, "inflate_screen: nss.screen %dx%d container %dx%d\n",
	    nss.screen_width,
	    nss.screen_height,
	    container_width,
	    container_height);

    if (container_cover == NULL && COVER_PENDING) {
	/*
	 * Some strange stuff.
	 * I can't find a way to create the window as maximized or fullscreen. I need to
	 * create it in normal state, then change it to maximized or fullscreen via the window
	 * manager. Unfortunately, that is a visibly slow process, especially the first time.
	 * And what it on the screen during that time is the smaller window in the upper-left
	 * corner, and the container's background color in the rest. Ugly.
	 *
	 * To fix this, I create a temporary window, container_cover, which covers the
	 * normal-sized window with a rectangle of background color, so that window disappears
	 * while the maximized/fullscreen area is being populated. When we get the Expose event
	 * for the big window, I unmap the container cover.
	 */
	container_cover = XtVaCreateManagedWidget(
		"container_cover", widgetClass, container,
		XtNwidth, container_width,
		XtNheight, container_height,
		XtNx, 0,
		XtNy, 0,
		XtNbackground, appres.interactive.mono? xappres.background: colorbg_pixel,
		XtNborderWidth, 0,
		NULL);
	if (appres.interactive.mono) {
	    XtVaSetValues(container_cover, XtNbackgroundPixmap, gray, NULL);
	}
    } else if (container_cover != NULL && !appres.interactive.mono) {
	XtVaSetValues(container_cover, XtNbackground, colorbg_pixel, NULL);
    }

    /* Create the screen window */
    if (nss.widget == NULL) {
	nss.widget = XtVaCreateManagedWidget(
	    "screen", widgetClass, container,
	    XtNwidth, nss.screen_width,
	    XtNheight, nss.screen_height,
	    XtNx, 0,
	    XtNy, menubar_height,
	    XtNbackground,
		appres.interactive.mono? xappres.background: colorbg_pixel,
	    NULL);
	save_00translations(nss.widget, &screen_t00);
	set_translations(nss.widget, NULL,
	    &screen_t0);
    } else {
	XtVaSetValues(nss.widget,
	    XtNwidth, nss.screen_width,
	    XtNheight, nss.screen_height,
	    XtNx, 0,
	    XtNy, menubar_height,
	    XtNbackground,
		appres.interactive.mono? xappres.background: colorbg_pixel,
	    NULL);
    }

    /* Set the container and toplevel dimensions */
    XtVaSetValues(container,
	    XtNwidth, container_width,
	    XtNheight, container_height,
	    NULL);

    set_toplevel_sizes("inflate_screen");
}

/* Scrollbar support. */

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
screen_set_thumb(float top, float shown, int saved _is_unused,
	int screen _is_unused, int back _is_unused)
{
    if (toggled(SCROLL_BAR) && scrollbar != NULL) {
	XawScrollbarSetThumb(scrollbar, top, shown);
    }
}

static void
screen_scroll_proc(Widget w _is_unused, XtPointer client_data _is_unused,
    XtPointer position)
{
    scroll_proc((long)position, (int)nss.screen_height);
}

static void
screen_jump_proc(Widget w _is_unused, XtPointer client_data _is_unused,
    XtPointer percent_ptr)
{
    jump_proc(*(float *)percent_ptr);
}

/* Create, move, or reset the scrollbar. */
static void
scrollbar_init(bool is_reset)
{
    if (!scrollbar_width) {
	if (scrollbar != NULL) {
	    XtUnmapWidget(scrollbar);
	}
    } else {
	if (scrollbar == NULL) {
	    scrollbar = XtVaCreateManagedWidget(
		    "scrollbar", scrollbarWidgetClass,
		    container,
		    XtNx, nss.screen_width+1,
		    XtNy, menubar_height,
		    XtNwidth, scrollbar_width-1,
		    XtNheight, nss.screen_height,
		    NULL);
		XtAddCallback(scrollbar, XtNscrollProc,
		    screen_scroll_proc, NULL);
		XtAddCallback(scrollbar, XtNjumpProc,
		    screen_jump_proc, NULL);
	} else {
	    XtVaSetValues(scrollbar,
		    XtNx, nss.screen_width+1,
		    XtNy, menubar_height,
		    XtNwidth, scrollbar_width-1,
		    XtNheight, nss.screen_height,
		    NULL);
		XtMapWidget(scrollbar);
	}
	XawScrollbarSetThumb(scrollbar, 0.0, 1.0);
    }

    /*
     * If the screen dimensions have changed, reallocate the scroll
     * save area.
     */
    if (is_reset || !scroll_initted) {
	scroll_buf_init();
    } else {
	rethumb();
    }
}

/* Turn the scrollbar on or off */
static void
toggle_scrollBar(toggle_index_t ix _is_unused, enum toggle_type tt _is_unused)
{
    scrollbar_changed = true;

    if (toggled(SCROLL_BAR)) {
	scrollbar_width = rescale(SCROLLBAR_WIDTH);
    } else {
	scroll_to_bottom();
	scrollbar_width = 0;
    }

    screen_reinit(SCROLL_CHANGE);
    if (toggled(SCROLL_BAR)) {
	rethumb();
    }
}

/* Register an APL mode toggle. */
static void
toggle_aplMode(toggle_index_t ix _is_unused, enum toggle_type tt _is_unused)
{
    status_apl_mode(toggled(APL_MODE));
}

/*
 * Called when a host connects, disconnects or changes NVT/3270 modes.
 */
static void
screen_connect(bool ignored _is_unused)
{
    if (ea_buf == NULL) {
	return;		/* too soon */
    }

    if (CONNECTED) {
	ctlr_erase(true);
	cursor_enabled = true;
	cursor_on("connect");
	schedule_cursor_blink();
    } else {
	if (appres.disconnect_clear) {
	    ctlr_erase(true);
	}
	cursor_enabled = false;
	cursor_off("connect", true, NULL);
    }
    if (toggled(CROSSHAIR)) {
	screen_changed = true;
	first_changed = 0;
	last_changed = ROWS*COLS;
	screen_disp(false);
    }

    mcursor_normal();
}

/*
 * Mouse cursor changes
 */

static void
set_mcursor(void)
{
    switch (mcursor_state) {
    case LOCKED:
	XDefineCursor(display, nss.window, xappres.locked_mcursor);
	break;
    case NORMAL:
	XDefineCursor(display, nss.window, xappres.normal_mcursor);
	break;
    case WAIT:
	XDefineCursor(display, nss.window, xappres.wait_mcursor);
	break;
    }
    lock_icon(mcursor_state);
}

void
mcursor_normal(void)
{
    if (CONNECTED) {
	mcursor_state = NORMAL;
    } else if (HALF_CONNECTED) {
	mcursor_state = WAIT;
    } else {
	mcursor_state = LOCKED;
    }
    set_mcursor();
}

void
mcursor_waiting(void)
{
    mcursor_state = WAIT;
    set_mcursor();
}

void
mcursor_locked(void)
{
    mcursor_state = LOCKED;
    set_mcursor();
}

/*
 * Called from the keypad button to expose or hide the integral keypad.
 */
void
screen_showikeypad(bool on)
{
    inflate_screen(); /* redundant now? */
    screen_reinit(FONT_CHANGE);
}

/*
 * The host just wrote a blinking character; make sure it blinks
 */
void
blink_start(void)
{
    text_blinkers_exist = true;
    if (!text_blink_scheduled) {
	/* Start in "on" state and start first iteration */
	text_blinking_on = true;
	schedule_text_blink();
    }
}

/*
 * Restore blanked blinking text
 */
static void
text_blink_it(XtPointer closure _is_unused, XtIntervalId *id _is_unused)
{
    /* Flip the state. */
    text_blinking_on = !text_blinking_on;

    /* Force a screen redraw. */
    ctlr_changed(0, ROWS*COLS);

    /* If there is still blinking text, schedule the next iteration */
    if (text_blinkers_exist) {
	schedule_text_blink();
    } else {
	text_blink_scheduled = false;
    }
}

/*
 * Schedule an event to restore blanked blinking text
 */
static void
schedule_text_blink(void)
{
    text_blink_scheduled = true;
    text_blink_id = XtAppAddTimeOut(appcontext, 500, text_blink_it, 0);
}


/*
 * Fill in an XChar2b from an APL character.
 */
static void
apl_display_char(XChar2b *text, unsigned char apl)
{
    if (ss->extended_3270font) {
	text->byte1 = 1;
	text->byte2 = ebc2cg0[apl];
    } else {
	if (ss->font_16bit) {
	    *text = apl_to_udisplay(ss->d8_ix, apl);
	} else {
	    *text = apl_to_ldisplay(apl);
	}
    }
}

/*
 * Return the vertical crosshair character for the current font.
 */
XChar2b
screen_vcrosshair(void)
{
    XChar2b v;

    apl_display_char(&v, 0x85);
    return v;
}

/*
 * Return a GC for drawing the crosshair.
 */
GC
screen_crosshair_gc(void)
{
    return screen_gc(CROSS_FG);
}

/* Draw the line at the top of the OIA. */
static void
draw_oia_line(void)
{
    XDrawLine(display, ss->window,
	    get_gc(ss, GC_NONDEFAULT | DEFAULT_PIXEL),
	    0,
	    nss.screen_height - nss.char_height - 3,
	    ssCOL_TO_X(maxCOLS)+hhalo,
	    nss.screen_height - nss.char_height - 3);
}

/*
 * Draw or erase the crosshair in the margin between the primary and alternate
 * screens.
 */
static void
crosshair_margin(bool draw, const char *why)
{
    int column;
    int hhalo_chars = 0, vhalo_chars = 0;

#ifdef CROSSHAIR_DEBUG /*[*/
    vctrace(TC_UI, "crosshair_margin(%s, %s) cursor=%d", why,
	    draw? "draw": "undraw",
	    draw? cursor_addr: ss->cursor_daddr);
#endif /*]*/

    /* Compute the number of halo characters. */
    if (hhalo > HHALO) {
	hhalo_chars = (hhalo + (ss->char_width - 1)) / ss->char_width;
    }
    if (vhalo > VHALO) {
	vhalo_chars = (vhalo + (ss->char_height - 1)) / ss->char_height;
    }

    if (draw) {
	int nhx;
	XTextItem16 text1;
	int i;

	ss->xh_alt = false;

	/* Compute the cursor column. */
	column = BA_TO_COL(cursor_addr);
	if (flipped) {
	    column = (cCOLS - 1) - column;
	}

	/* Set up an array of characters for drawing horizonal lines. */
	nhx = maxCOLS - cCOLS;
	if (hhalo_chars > nhx) {
	    nhx = hhalo_chars;
	}
	if (nhx > 0 && (ss->hx_text == NULL || ss->nhx_text < nhx)) {
	    ss->nhx_text = nhx;
	    Replace(ss->hx_text, (XChar2b *)Malloc(nhx * sizeof(XChar2b)));
	    for (i = 0; i < nhx; i++) {
		apl_display_char(&ss->hx_text[i], 0xa2);
	    }
	}

	/* To the right. */
	if (maxCOLS > cCOLS) {
	    text1.chars = ss->hx_text;
	    text1.nchars = maxCOLS - cCOLS;
	    text1.delta = 0;
	    text1.font = ss->fid;
	    XDrawText16(display, ss->window, get_gc(ss, CROSS_FG),
		    ssCOL_TO_X(cCOLS),
		    ssROW_TO_Y(BA_TO_ROW(cursor_addr)),
		    &text1, 1);

	    /* Remember we need to erase later. */
	    ss->xh_alt = true;
	}

	/* Down the bottom. */
	if (maxROWS > ROWS) {
	    XChar2b text;

	    apl_display_char(&text, 0x85);
	    text1.chars = &text;
	    text1.nchars = 1;
	    text1.delta = 0;
	    text1.font = ss->fid;
	    for (i = ROWS; i < maxROWS; i++) {
		XDrawText16(display, ss->window, get_gc(ss, CROSS_FG),
			ssCOL_TO_X(column), ssROW_TO_Y(i), &text1, 1);
	    }

	    /* Remember we need to erase later. */
	    ss->xh_alt = true;
	}

	/* Inside the vertical halo. */
	if (vhalo_chars) {
	    XChar2b text;

	    apl_display_char(&text, 0x85);
	    text1.chars = &text;
	    text1.nchars = 1;
	    text1.delta = 0;
	    text1.font = ss->fid;

	    for (i = -vhalo_chars; i < 0; i++) {
		XDrawText16(display, ss->window, get_gc(ss, CROSS_FG),
			ssCOL_TO_X(column), ssROW_TO_Y(i), &text1, 1);
	    }
	    for (i = maxROWS;
		 i < maxROWS + (2 * vhalo_chars);
		 i++) {
		XDrawText16(display, ss->window, get_gc(ss, CROSS_FG),
			ssCOL_TO_X(column), ssROW_TO_Y(i), &text1, 1);
	    }
	}

	/* In the horizontal halo. */
	if (hhalo_chars) {
	    text1.chars = ss->hx_text;
	    text1.nchars = hhalo_chars;
	    text1.delta = 0;
	    text1.font = ss->fid;
	    XDrawText16(display, ss->window, get_gc(ss, CROSS_FG),
		    ssCOL_TO_X(-hhalo_chars),
		    ssROW_TO_Y(BA_TO_ROW(cursor_addr)),
		    &text1, 1);
	    XDrawText16(display, ss->window, get_gc(ss, CROSS_FG),
		    ssCOL_TO_X(maxCOLS),
		    ssROW_TO_Y(BA_TO_ROW(cursor_addr)),
		    &text1, 1);
	}

#ifdef CROSSHAIR_DEBUG /*[*/
	vctrace(TC_UI, " -> %s\n", ss->xh_alt? "draw": "nop");
#endif /*]*/
	goto fix_status;
    }

    /* Erasing. */

    /* Compute the column. */
    column = BA_TO_COL(ss->cursor_daddr);
    if (flipped) {
	column = (COLS - 1) - column;
    }

    if (vhalo_chars) {
	/* Vertical halo. */
	XFillRectangle(display, ss->window, get_gc(ss, INVERT_COLOR(0)),
		ssCOL_TO_X(column), /* x */
		ssROW_TO_Y(-vhalo_chars) - ss->ascent, /* y */
		ss->char_width + 1, /* width */
		ss->char_height * vhalo_chars /* height */);
	XFillRectangle(display, ss->window, get_gc(ss, INVERT_COLOR(0)),
		ssCOL_TO_X(column), /* x */
		ssROW_TO_Y(maxROWS) - ss->ascent, /* y */
		ss->char_width + 1, /* width */
		ss->char_height * (2 * vhalo_chars) /* height */);
    }
    if (hhalo_chars) {
	/* Horizontal halo. */
	XFillRectangle(display, ss->window, get_gc(ss, INVERT_COLOR(0)),
		ssCOL_TO_X(-hhalo_chars),
		ssROW_TO_Y(BA_TO_ROW(ss->cursor_daddr)) - ss->ascent,
		(ss->char_width * hhalo_chars) + 1, ss->char_height);
	XFillRectangle(display, ss->window, get_gc(ss, INVERT_COLOR(0)),
		ssCOL_TO_X(maxCOLS),
		ssROW_TO_Y(BA_TO_ROW(ss->cursor_daddr)) - ss->ascent,
		(ss->char_width * hhalo_chars) + 1, ss->char_height);
    }

    if (!ss->xh_alt) {
#ifdef CROSSHAIR_DEBUG /*[*/
	vctrace(TC_UI, " -> nop\n");
#endif /*]*/
	goto fix_status;
    }
#ifdef CROSSHAIR_DEBUG /*[*/
    vctrace(TC_UI, " -> erase\n");
#endif /*]*/

    /* To the right. */
    if (maxCOLS > defCOLS) {
	XFillRectangle(display, ss->window, get_gc(ss, INVERT_COLOR(0)),
		ssCOL_TO_X(defCOLS),
		ssROW_TO_Y(BA_TO_ROW(ss->cursor_daddr)) - ss->ascent,
		(ss->char_width * (maxCOLS - defCOLS)) + 1, ss->char_height);
    }

    /* Down the bottom. */
    if (maxROWS > defROWS) {
	XFillRectangle(display, ss->window, get_gc(ss, INVERT_COLOR(0)),
		ssCOL_TO_X(column), ssROW_TO_Y(defROWS) - ss->ascent,
		ss->char_width + 1, ss->char_height * (maxROWS - defROWS));
    }
    ss->xh_alt = false;

fix_status:
    status_touch(); /* could be more efficient */
    status_disp();
    draw_oia_line();
}

/* Redraw the lower crosshair. */
static void
redraw_lower_crosshair(void)
{
    if (!lower_crosshair_displayed && toggled(CROSSHAIR)) {
	int column;

	crosshair_margin(true, "redraw");
	column = cursor_addr % COLS;
	if (flipped) {
	    column = (COLS - 1) - column;
	}
	status_crosshair(column);
	lower_crosshair_displayed = true;

	/* Even though the cursor isn't visible, this is where it is. */
	ss->cursor_daddr = cursor_addr;
    }
}

/*
 * Make the (displayed) cursor disappear.  Returns a bool indiciating if
 * the cursor was on before the call.
 *
 * *xwo is returned true if the lower crosshair was displayed and would then
 * need to be restored, independently of the cursor.
 */
static bool
cursor_off(const char *why, bool including_lower_crosshair, bool *xwo)
{
    bool was_on = cursor_displayed;
    bool xwo_ret = false;

    if (cursor_displayed) {
	cursor_displayed = false;
	put_cursor(ss->cursor_daddr, false);
    }

    if (including_lower_crosshair && toggled(CROSSHAIR) &&
	    lower_crosshair_displayed) {
	/*
	 * Erase the crosshair in the empty region between the primary
	 * and alternate screens.
	 */
	crosshair_margin(false, why);
	status_crosshair_off();
	lower_crosshair_displayed = false;
	xwo_ret = true;
    }

    if (xwo != NULL) {
	*xwo = xwo_ret;
    }
    return was_on;
}

/*
 * Blink the cursor
 */
static void
cursor_blink_it(XtPointer closure _is_unused, XtIntervalId *id _is_unused)
{
    cursor_blink_pending = false;
    if (!CONNECTED || !toggled(CURSOR_BLINK)) {
	return;
    }
    if (cursor_displayed) {
	if (in_focus) {
	    cursor_off("blink", false, NULL);
	}
    } else {
	cursor_on("blink");
    }
    schedule_cursor_blink();
}

/*
 * Schedule a cursor blink
 */
static void
schedule_cursor_blink(void)
{
    if (!toggled(CURSOR_BLINK) || cursor_blink_pending) {
	return;
    }
    cursor_blink_pending = true;
    cursor_blink_id = XtAppAddTimeOut(appcontext, 500, cursor_blink_it, 0);
}

/*
 * Cancel a cursor blink
 */
static void
cancel_blink(void)
{
    if (cursor_blink_pending) {
	XtRemoveTimeOut(cursor_blink_id);
	cursor_blink_pending = false;
    }
}

/*
 * Toggle cursor blinking (called from menu)
 */
static void
toggle_cursorBlink(toggle_index_t ix _is_unused, enum toggle_type tt _is_unused)
{
    if (!CONNECTED) {
	return;
    }

    if (toggled(CURSOR_BLINK)) {
	schedule_cursor_blink();
    } else {
	cursor_on("toggleBlink");
    }
}

/*
 * Make the cursor visible at its (possibly new) location.
 */
static void
cursor_on(const char *why)
{
    if (cursor_enabled && !cursor_displayed) {
	cursor_displayed = true;
	put_cursor(cursor_addr, true);
	ss->cursor_daddr = cursor_addr;
	cursor_changed = false;

	/*
	 * Draw in the crosshair in the empty region between the primary
	 * and alternate screens.
	 */
	if (in_focus && toggled(CROSSHAIR)) {
	    int column;

	    crosshair_margin(true, why);
	    column = cursor_addr % COLS;
	    if (flipped) {
		column = (COLS - 1) - column;
	    }
	    status_crosshair(column);
	    lower_crosshair_displayed = true;
	}
    }
}

/*
 * Toggle the cursor (block/underline).
 */
static void
toggle_altCursor(toggle_index_t ix, enum toggle_type tt _is_unused)
{
    bool was_on;

    /* do_toggle already changed the value; temporarily change it back */
    toggle_toggle(ix);

    was_on = cursor_off("toggleAlt", false, NULL);

    /* Now change it back again */
    toggle_toggle(ix);

    if (was_on) {
	cursor_on("toggleAlt");
    }
}

/*
 * Move the cursor to the specified buffer address.
 */
void
cursor_move(int baddr)
{
    cursor_addr = baddr;
    if (CONNECTED) {
	status_cursor_pos(cursor_addr);
    }
}

/**
 * Enable or disable the cursor.
 *
 * @param[in] on	Enable (true) or disable (false) the cursor display.
 */
void
enable_cursor(bool on)
{
    if ((cursor_enabled = on) && CONNECTED) {
	cursor_on("enable");
	cursor_changed = true;
    } else {
	cursor_off("enable", true, NULL);
    }
}

/*
 * Toggle the crosshair cursor.
 */
static void
toggle_crosshair(toggle_index_t ix _is_unused, enum toggle_type tt _is_unused)
{
    bool turning_off = false;

    if (!toggled(CROSSHAIR)) {
	/*
	 * Turning it off. Turn it on momemtarily while we turn off the cursor,
	 * so it gets erased.
	 */
	turning_off = true;
	toggle_toggle(CROSSHAIR);
    } else if (!cursor_enabled) {
	/* Turning it on when the cursor is not enabled. */
	return;
    }

    /*
     * Flip the cursor, which will undraw or draw the crosshair in the margins.
     *
     * Don't forget to turn the toggle back off, if we temporarily turned it
     * on above.
     */
    if (cursor_off("toggleCrosshair", true, NULL)) {
	if (turning_off) {
	    toggle_toggle(CROSSHAIR);
	}
	cursor_on("toggleCrosshair");
    } else {
	if (turning_off) {
	    toggle_toggle(CROSSHAIR);
	}
    }

    /* Refresh the screen. */
    screen_changed = true;
    first_changed = 0;
    last_changed = ROWS*COLS;
    screen_disp(false);
}

/*
 * Toggle visible control characters.
 */
static void
toggle_visible_control(toggle_index_t ix _is_unused,
	enum toggle_type tt _is_unused)
{
    visible_control = toggled(VISIBLE_CONTROL);
    screen_changed = true;
    first_changed = 0;
    last_changed = ROWS*COLS;
    screen_disp(false);
}

/*
 * Redraw the screen.
 */
static void
do_redraw(Widget w, XEvent *event, String *params _is_unused,
	Cardinal *num_params _is_unused)
{
    int x, y, width, height;
    int startcol, ncols;
    int	startrow, endrow, row;
    int i;
    int c0;

    if (COVER_TRIGGERED) {
	/*
	 * There is a container cover (see the comment in the code where it is created), and
	 * we've been asked to redraw the screen, having been told the final dimensions of
	 * the window. Time to remove the cover.
	 */
	XtUnmapWidget(container_cover);
    }

    if (w == nss.widget) {
	if (initial_popup_ticking) {
	    need_keypad_first_up = true;
	} else {
	    keypad_first_up();
	}
	if (xappres.active_icon && iconic) {
	    ss = &nss;
	    iconic = false;
	}
    } else if (xappres.active_icon && w == iss.widget) {
	if (xappres.active_icon && !iconic) {
	    ss = &iss;
	    iconic = true;
	}
    } else if (event) {
	return;
    }

    /* Only redraw as necessary for an expose event */
    if (event && event->type == Expose) {
	ss->exposed_yet = true;
	x = event->xexpose.x;
	y = event->xexpose.y;
	width = event->xexpose.width;
	height = event->xexpose.height;
	startrow = ssY_TO_ROW(y);
	if (startrow < 0) {
	    startrow = 0;
	}
	if (startrow > 0) {
	    startrow--;
	}
	endrow = ssY_TO_ROW(y+height);
	endrow = endrow >= maxROWS ? maxROWS : endrow + 1;
	startcol = ssX_TO_COL(x);
	if (startcol < 0) {
	    startcol = 0;
	}
	if (startcol > 0) {
	    startcol--;
	}
	if (startcol >= maxCOLS) {
	    goto no_draw;
	}
	ncols = (width / ss->char_width) + 2;
	if (startcol + ncols > maxCOLS) {
	    ncols = maxCOLS - startcol;
	}
	while ((ROWCOL_TO_BA(startrow, startcol) % maxCOLS) + ncols > maxCOLS) {
	    ncols--;
	}
	for (row = startrow; row < endrow; row++) {
	    memset((char *) &ss->image[ROWCOL_TO_BA(row, startcol)],
		    0, ncols * sizeof(struct sp));
	    if (visible_control) {
		c0 = ROWCOL_TO_BA(row, startcol);

		for (i = 0; i < ncols; i++) {
		    ss->image[c0 + i].u.bits.ec = EBC_space;
		}
	    }
	}
    no_draw:
	;

    } else {
	XFillRectangle(display, ss->window, get_gc(ss, INVERT_COLOR(0)), 0, 0,
		ss->screen_width, ss->screen_height);
	memset((char *) ss->image, 0,
		(maxROWS*maxCOLS) * sizeof(struct sp));
	if (visible_control) {
	    for (i = 0; i < maxROWS*maxCOLS; i++) {
		ss->image[i].u.bits.ec = EBC_space;
	    }
	}
	ss->copied = false;
    }
    ctlr_changed(0, ROWS*COLS);
    cursor_changed = true;
    if (!xappres.active_icon || !iconic) {
	line_changed = true;
	status_touch();
    }
}

/*
 * Explicitly redraw the screen (invoked from the keyboard).
 */
void
Redraw_xaction(Widget w, XEvent *event, String *params, Cardinal *num_params)
{
    xaction_debug(Redraw_xaction, event, params, num_params);
    do_redraw(w, event, params, num_params);
}

/* Split a font name into parts. */
static int
split_name(const char *name, split_t res)
{
    int ns;
    const char *dash;
    const char *s;

    memset(res, 0, sizeof(split_t));
    ns = 0;
    s = name;
    while (ns < 14 && ((dash = strchr(s, '-')) != NULL)) {
	int nc = dash - s;

	if (nc >= 256) {
	    nc = 255;
	}
	strncpy(res[ns], s, nc);
	res[ns][nc] = '\0';
	ns++;
	s = dash + 1;
    }
    if (*s) {
	size_t nc = strlen(s);

	if (nc >= 256) {
	    nc = 255;
	}
	strncpy(res[ns], s, 255);
	res[ns][nc] = '\0';
	ns++;
    }

    return ns;
}

static void
query_window_state(void)
{
    Atom actual_type;
    int actual_format;
    unsigned long nitems;
    unsigned long leftover;
    unsigned char *data = NULL;
    bool maximized_horz = false;
    bool maximized_vert = false;
    bool was_iconic = iconic;
    bool was_maximized = maximized;
    bool was_fullscreen = fullscreen;
    bool now_fullscreen = false;

    /* Get WM_STATE to see if we're iconified. */
    if (XGetWindowProperty(display, XtWindow(toplevel), a_state, 0L,
		(long)BUFSIZ, false, AnyPropertyType, &actual_type,
		&actual_format, &nitems, &leftover, &data) == Success) {
	if (actual_type == a_state && actual_format == 32) {
	    if (*(unsigned long *)data == IconicState) {
		iconic = true;
		if (!initial_popup_ticking) {
		    keypad_popdown(&keypad_was_up);
		}
	    } else {
		iconic = false;
		invert_icon(false);
		if (initial_popup_ticking) {
		    need_keypad_first_up = true;
		} else {
		    keypad_first_up();
		}
		if (keypad_was_up) {
		    keypad_popup();
		    keypad_was_up = false;
		}
	    }
	}
	XFree(data);
    }
    if (iconic != was_iconic)
    {
	vctrace(TC_UI, "%s\n", iconic? "Iconified": "Not iconified");
    }

    /* Get _NET_WM_STATE to see if we're maximized or fullscreen. */
    data = NULL;
    if (XGetWindowProperty(display, XtWindow(toplevel), a_net_wm_state, 0L,
		(long)BUFSIZ, false, AnyPropertyType, &actual_type,
		&actual_format, &nitems, &leftover, &data) == Success) {
	if (actual_type == a_atom && actual_format == 32) {
	    unsigned long item;
	    Atom *prop = (Atom *)data;
	    for (item = 0; item < nitems; item++)
	    {
		if (prop[item] == a_net_wm_state_maximized_horz) {
		    maximized_horz = true;
		}
		if (prop[item] == a_net_wm_state_maximized_vert) {
		    maximized_vert = true;
		}
		if (prop[item] == a_net_wm_state_fullscreen) {
		    now_fullscreen = true;
		}
	    }
	}
	XFree(data);

	maximized = (maximized_horz && maximized_vert);
	fullscreen = now_fullscreen;
    }
    if (maximized != was_maximized || fullscreen != was_fullscreen) {
	if (maximized != was_maximized) {
	    vctrace(TC_UI, "%s\n", maximized? "Maximized": "Not maximized");
	}
	if (fullscreen != was_fullscreen) {
	    vctrace(TC_UI, "%s\n", fullscreen? "Full-screen": "Not full-screen");
	    st_changed(ST_FULLSCREEN, fullscreen);
	}
	menubar_snap_enable(!(maximized | fullscreen));

	/*
	 * If the integral keypad is on when we are maximized, then it is okay
	 * to toggle it on and off. Otherwise, no.
	 */
	menubar_keypad_sensitive(!(maximized | fullscreen) ||
		kp_placement != kp_integral ||
		xappres.keypad_on);
    }
}

/**
 * @brief Do a screen flash.
*/
static void
flash_screen(void)
{
    static XGCValues xgcv;
    static GC bgc;
    static int initted;

    /* If we're iconic, invert the icon and return. */
    if (!xappres.active_icon) {
	query_window_state();
	if (iconic) {
	    invert_icon(true);
	    return;
	}
    }

    if (!ss->exposed_yet) {
	return;
    }

    if (!initted) {
	xgcv.function = GXinvert;
	bgc = XtGetGC(toplevel, GCFunction, &xgcv);
	initted = 1;
    }
    screen_disp(false);
    XFillRectangle(display, ss->window, bgc,
	0, 0, ss->screen_width, ss->screen_height);
    XSync(display, 0);
    struct timeval tv;
    tv.tv_sec = 0;
    tv.tv_usec = 125000;
    select(0, NULL, NULL, NULL, &tv);
    XFillRectangle(display, ss->window, bgc,
	0, 0, ss->screen_width, ss->screen_height);
    XSync(display, 0);
}

/*
 * Make the emulator font bigger or smaller.
 */
void
StepEfont_xaction(Widget w, XEvent *event, String *params, Cardinal *num_params)
{
    bool bigger;
    int current_area;
    struct rsfont *r, *best_r = NULL;
    int best_area = -1;

    xaction_debug(StepEfont_xaction, event, params, num_params);
    if (*num_params != 1) {
	goto param_error;
    }
    if (!strcasecmp(params[0], KwBigger)) {
	bigger = true;
    } else if (!strcasecmp(params[0], KwSmaller)) {
	bigger = false;
    } else {
	goto param_error;
    }

    if (!allow_resize) {
	vctrace(TC_UI, AnStepEfont "(): resize not allowed\n");
	return;
    }
    if (!screen_safe_to_reconfigure()) {
	vctrace(TC_UI, AnStepEfont "(): not safe to reconfigure, suppressing\n");
	return;
    }

    /*
     * Check if this is possible at all.
     * Note that if we are running a 3270 font, we assume we have a set of 3270
     * resize fonts with at least one member in it.
     */
    if (nss.standard_font) {
	if (!efont_scale_size) {
	    vctrace(TC_UI, AnStepEfont ": font is not scalable\n");
	    return;
	}
	if (!bigger && efont_scale_size <= 2UL) {
	    vctrace(TC_UI, AnStepEfont ": scale limit reached\n");
	    return;
	}
    }

    if (dbcs || !nss.standard_font) {
	/* Use the 3270 fonts. */
	current_area = *char_width * *char_height;
	for (r = resource_rsfonts; r != NULL; r = r->next) {
	    int area = r->desc.width * r->desc.height;

	    if ((bigger && area <= current_area) ||
		(!bigger && area >= current_area)) {
		continue;
	    }

	    if (best_area < 0 ||
		    abs(area - current_area) < abs(best_area - current_area)) {
		best_area = area;
		best_r = r;
	    }
	}
	
	if (best_area < 0) {
	    /* No candidates left. */
	    vctrace(TC_UI, AnStepEfont ": No better candidate\n");
	    return;
	}

	/* Switch. */
	vctrace(TC_UI, AnStepEfont ": Switching to %s\n", best_r->desc.name);
	screen_newfont(best_r->desc.name, true, false);
    } else {
	/* Try rescaling the current font. */
	split_t res;
	varbuf_t r;
	char *dash = "";
	int i;
	const char *new_font_name;
	unsigned long new_font_size = bigger? efont_scale_size + 1UL:
	    efont_scale_size - 1UL;

	if (efont_is_scalable) {
	    split_name(full_efontname, res);
	    vb_init(&r);
	    for (i = 0; i < XLFD_NUM_FIELDS; i++) {
		switch (i) {
		case XLFD_PIXELSIZE:
		    vb_appendf(&r, "%s%lu", dash, new_font_size);
		    break;
		case XLFD_POINTSIZE:
		case XLFD_RESX:
		case XLFD_RESY:
		case XLFD_AVGWIDTH:
		    vb_appendf(&r, "%s*", dash);
		    break;
		default:
		    vb_appendf(&r, "%s%s", dash, res[i]);
		    break;
		}
		dash = "-";
	    }
	    new_font_name = txdFree(vb_consume(&r));
	} else {
	    /* Has variants. */
	    new_font_name = find_variant(full_efontname, bigger);
	    if (new_font_name == NULL) {
		vctrace(TC_UI, AnStepEfont ": no font to switch to\n");
		return;
	    }
	}
	vctrace(TC_UI, AnStepEfont ": Switching to %s\n", new_font_name);
	screen_newfont(new_font_name, true, false);
    }
    return;

param_error:
    popup_an_error("Usage: " AnStepEfont "(" KwBigger "|" KwSmaller ")");
}

/*
 * Implicitly redraw the screen (triggered by Expose events).
 */
void
PA_Expose_xaction(Widget w, XEvent *event, String *params, Cardinal *num_params)
{
    xaction_debug(PA_Expose_xaction, event, params, num_params);
    do_redraw(w, event, params, num_params);
}

/*
 * Redraw the changed parts of the screen.
 */

void
screen_disp(bool erasing)
{
    /* No point in doing anything if we aren't visible yet. */
    if (!ss->exposed_yet) {
	return;
    }

    /*
     * We don't set "cursor_changed" when the host moves the cursor,
     * 'cause he might just move it back later.  Set it here if the cursor
     * has moved since the last call to screen_disp.
     */
    if (cursor_addr != ss->cursor_daddr) {
	cursor_changed = true;
    }

    /* If the cursor has moved, tell the input method. */
    if (cursor_changed && ic != NULL &&
	    style == (XIMPreeditPosition|XIMStatusNothing)) {
#if defined(_ST) /*[*/
	printf("spot_loc%s\n", rcba(cursor_addr));
#endif /*]*/
	send_spot_loc();
    }

    /*
     * If the cursor moves while the crosshair is toggled, redraw the whole
     * screen.
     */
    if (cursor_changed && toggled(CROSSHAIR)) {
	screen_changed = true;
	first_changed = 0;
	last_changed = ROWS * COLS;
    }

    /*
     * If only the cursor has changed (and not the screen image), draw it.
     */
    if (cursor_changed && !screen_changed) {
	if (!toggled(CROSSHAIR)) {
	    if (cursor_off("disp", false, NULL)) {
		cursor_on("disp");
	    }
	} else {
	    screen_changed = true; /* repaint crosshair */
	}
    }

    /*
     * Redraw the parts of the screen that need refreshing, and redraw the
     * cursor if necessary.
     */
    if (screen_changed) {
	bool was_on = false;
	bool xwo = false;

	/* Draw the new screen image into "temp_image" */
	if (erasing) {
	    crosshair_enabled = false;
	}
	draw_fields(temp_image, first_changed, last_changed);
	if (erasing) {
	    crosshair_enabled = true;
	}

	/* Set "cursor_changed" if the text under it has changed. */
	if (ss->image[fl_baddr(cursor_addr)].u.word !=
		temp_image[fl_baddr(cursor_addr)].u.word) {
	    cursor_changed = true;
	}

	/* Undraw the cursor, if necessary. */
	if (cursor_changed) {
	    was_on = cursor_off("cursorChanged", true, &xwo);
	}

	/* Intelligently update the X display with the new text. */
	resync_display(temp_image, first_changed, last_changed);

	/* Redraw the cursor. */
	if (was_on) {
	    cursor_on("cursorChanged");
	}
	if (xwo && !erasing) {
	    redraw_lower_crosshair();
	}

	screen_changed = false;
	first_changed = -1;
	last_changed = -1;
    }

    if (!xappres.active_icon || !iconic) {
	/* Refresh the status line. */
	status_disp();

	/* Refresh the line across the bottom of the screen. */
	if (line_changed) {
	    draw_oia_line();
	    line_changed = false;
	}
    }
    draw_aicon_label();
}

/*
 * Render a blank rectangle on the X display.
 */
static void
render_blanks(int baddr, int height, struct sp *buffer)
{
    int x, y;

#if defined(_ST) /*[*/
    printf("render_blanks(baddr=%s, height=%d)\n", rcba(baddr), height);
#endif /*]*/

    x = ssCOL_TO_X(BA_TO_COL(baddr));
    y = ssROW_TO_Y(BA_TO_ROW(baddr));

    XFillRectangle(display, ss->window,
	get_gc(ss, INVERT_COLOR(0)),
	x, y - ss->ascent,
	(ss->char_width * COLS) + 1, (ss->char_height * height));

    memmove(&ss->image[baddr], &buffer[baddr],
	    COLS * height *sizeof(struct sp));
}

/*
 * Check if a character position is blank.
 */
static bool
bkm_isset(struct sp *buffer)
{
    if (buffer->u.bits.cs != CS_BASE) {
	return false;
    }
    if (buffer->ucs4 != 0) {
	return buffer->ucs4 == ' ' || buffer->ucs4 == 0xa0;
    }
    return BKM_ISSET(buffer->u.bits.ec);
}

/*
 * Check if a region of the screen is effectively empty: all blanks or nulls
 * with no extended highlighting attributes and not selected.
 *
 * Works _only_ with non-debug fonts.
 */
static bool
empty_space(register struct sp *buffer, int len)
{
    int i;

    for (i = 0; i < len; i++, buffer++) {
	if (buffer->u.bits.gr ||
	    buffer->u.bits.sel ||
	    (buffer->u.bits.fg & INVERT_MASK) ||
	    (buffer->u.bits.bg) ||
	    (buffer->u.bits.cs != CS_BASE) ||
	    !bkm_isset(buffer)) {
	    return false;
	}
    }
    return true;
}


/*
 * Reconcile the differences between a region of 'buffer' (what we want on
 * the X display) and ss->image[] (what is on the X display now).  The region
 * must not span lines.
 */
static void
resync_text(int baddr, int len, struct sp *buffer)
{
    static bool ever = false;
    static unsigned long cmask = 0L;

#if defined(_STRT) /*[*/
    printf("resync_text(baddr=%s len=%d)", rcba(baddr), len);
#endif /*]*/

    /*
     * If the region begins on the right half of a DBCS character, back
     * up one.
     */
    if (baddr % COLS) {
	enum dbcs_state d;

	d = ctlr_dbcs_state(baddr);
	if (IS_RIGHT(d)) {
	    baddr--;
	    len++;
	}
    }

    if (!ever) {
	struct sp b;

	/* Create a mask for the "important" fields in an sp. */
	b.u.word = 0L;
	b.u.bits.fg = COLOR_MASK | INVERT_MASK;
	b.u.bits.bg = COLOR_MASK;
	b.u.bits.sel = 1;
	b.u.bits.gr = GR_UNDERLINE | GR_INTENSIFY;
	cmask = b.u.word;

	ever = true;
    }

    if (!visible_control && len > 1 && empty_space(&buffer[baddr], len)) {
	int x, y;

	x = ssCOL_TO_X(BA_TO_COL(baddr));
	y = ssROW_TO_Y(BA_TO_ROW(baddr));

	/* All empty, fill a rectangle */
#if defined(_STRT) /*[*/
	printf(" FillRectangle(baddr=%s len=%d)\n", rcba(baddr), len);
#endif /*]*/
	XFillRectangle(display, ss->window, get_gc(ss, INVERT_COLOR(0)), x,
		y - ss->ascent, (ss->char_width * len) + 1, ss->char_height);
    } else {
	unsigned long attrs, attrs2;
	struct sp ra;
	int i;
	int i0 = 0;

	ra = buffer[baddr];

	/* Note the characteristics of the beginning of the region. */
	attrs = buffer[baddr].u.word & cmask;

	for (i = 0; i < len; i++) {
	    /* Note the characteristics of this character. */
	    attrs2 = buffer[baddr+i].u.word & cmask;

#if defined(_STRT) /*[*/
	    printf(" 0x%lx-0x%lx", attrs, attrs2);
#endif /*]*/

	    /* If this character has exactly the same attributes
	       as the current region, simply add it, noting that
	       the region might now not be empty. */
	    if (attrs2 == attrs) {
#if defined(_STRT) /*[*/
		printf(" c1");
#endif /*]*/
		continue;
	    }

	    /* Dump the region and start a new one with this character. */
#if defined(_STRT) /*[*/
	    printf(" %s+%d", rcba(baddr+i0), i-i0);
#endif /*]*/
	    render_text(&buffer[baddr+i0], baddr+i0, i - i0, false, &ra);
	    attrs = attrs2;
	    i0 = i;
	    ra = buffer[baddr+i];
	}

	/* Dump the remainder of the region. */
#if defined(_STRT) /*[*/
	printf(" %s+%d\n", rcba(baddr+i0), len-i0);
#endif /*]*/
	render_text(&buffer[baddr+i0], baddr+i0, len - i0, false, &ra);
    }

    /* The X display is now correct; update ss->image[]. */
    memmove(&ss->image[baddr], &buffer[baddr], len*sizeof(struct sp));
}

/*
 * Get a font index for an EBCDIC character.
 * Returns a blank if there is no mapping.
 *
 * Note that the EBCDIC character can be 16 bits (DBCS), and the output might
 * be 16 bits as well.
 */
static unsigned short
font_index(ebc_t ebc, int d8_ix, bool upper)
{
    ucs4_t ucs4;
    int d;

    ucs4 = ebcdic_base_to_unicode(ebc, EUO_BLANK_UNDEF | EUO_UPRIV);
    if (upper) {
	ucs4 = u_toupper(ucs4);
    }
    d = display8_lookup(d8_ix, ucs4);
    if (d < 0) {
	d = display8_lookup(d8_ix, ' ');
    }
    return d;
}

/*
 * Attempt to map an APL character to a DEC line-drawing character in the
 * first 32 bytes of an old 8-bit X11 font.
 */
static int
apl_to_linedraw(ebc_t c)
{
    switch (c) {
    case 0xaf:	/* degree */
	return 0x7;
    case 0xd4:	/* LR corner */
	return 0xb;
    case 0xd5:	/* UR corner */
	return 0xc;
    case 0xc5:	/* UL corner */
	return 0xd;
    case 0xc4:	/* LL corner */
	return 0xe;
    case 0xd3:	/* plus */
	return 0xf;
    case 0xa2:	/* middle horizontal */
	return 0x12;
    case 0xc6:	/* left tee */
	return 0x15;
    case 0xd6:	/* right tee */
	return 0x16;
    case 0xc7:	/* bottom tee */
	return 0x17;
    case 0xd7:	/* top tee */
	return 0x18;
    case 0xbf:	/* stile */
    case 0x85:	/* vertical line */
	return 0x19;
    case 0x8c:	/* less or equal */
	return 0x1a;
    case 0xae:	/* greater or equal */
	return 0x1b;
    case 0xbe:	/* not equal */
	return 0x1d;
    case 0xa3:	/* bullet */
	return 0x1f;
    case 0xad:
	return '[';
    case 0xbd:
	return ']';
    default:
	return -1;
    }
}

/* Map an APL character to the current display character set. */
static XChar2b
apl_to_udisplay(int d8_ix, unsigned char c)
{
    XChar2b x;
    int u = -1;
    int d = 0;

    /* Look it up. */
    u = apl_to_unicode(c, EUO_NONE |
	    xappres.apl_circled_alpha? EUO_APL_CIRCLED: 0);
    if (u != -1) {
	d = display8_lookup(d8_ix, u);
    }

    /* Default to a space. */
    if (d == 0) {
	d = display8_lookup(d8_ix, ' ');
    }

    /* Return it. */
    x.byte1 = (d >> 8) & 0xff;
    x.byte2 = d & 0xff;
    return x;
}

/* Map an APL character to the old first-32 8-bit X11 display character set. */
static XChar2b
apl_to_ldisplay(unsigned char c)
{
    XChar2b x;
    int u = -1;

    /* Look it up, defaulting to a space. */
    u = apl_to_linedraw(c);
    if (u == -1) {
	u = ' ';
    }

    /* Return it. */
    x.byte1 = 0;
    x.byte2 = u;
    return x;
}

/* Map a line-drawing character to the current display character set. */
static XChar2b
linedraw_to_udisplay(int d8_ix, unsigned char c)
{
    XChar2b x;
    int d;

    /* Look it up. */
    d = display8_lookup(d8_ix, linedraw_to_unicode(c, false));

    /* Default to a space. */
    if (d == 0) {
	d = display8_lookup(d8_ix, ' ');
    }

    /* Return it. */
    x.byte1 = (d >> 8) & 0xff;
    x.byte2 = d & 0xff;
    return x;
}

/*
 * Render text onto the X display. The region must not span lines.
 */
static void
render_text(struct sp *buffer, int baddr, int len, bool block_cursor,
	struct sp *attrs)
{
    int fg;
    int bg;
    int x, y;
    GC fg_dc = (GC)None;	/* drawing text */
    GC bg_dc = (GC)None;	/* clearing under undersized characters */
    int sel = attrs->u.bits.sel;
    register int i, j;
    bool one_at_a_time = false;
    int d8_ix = ss->d8_ix;
    XTextItem16 text[64]; /* fixed size is a hack */
    int n_texts = -1;
    bool in_dbcs = false;
    int clear_len = 0;
    int n_sbcs = 0;
    int n_dbcs = 0;

#if defined(_ST) /*[*/
    printf("render_text(baddr=%s, len=%d)\n", rcba(baddr), len);
#endif /*]*/

    /*
     * If the region starts with the right-hand side of a DBCS, back off
     * one column.
     */
    if (buffer[0].u.bits.db == DBCS_RIGHT) {
	/*
	 * Lots of assumptions -- the buffer really does go back one byte,
	 * and baddr is greater than zero.
	 */
#if defined(_ST) /*[*/
	printf("render_text: backing off\n");
#endif /*]*/
	buffer--;
	baddr--;
	len++;
    }

    for (i = 0, j = 0; i < len; i++) {
	if (buffer[i].u.bits.cs != CS_DBCS || !dbcs || iconic) {
	    if (n_texts < 0 || in_dbcs) {
		/* Switch from nothing or DBCS, to SBCS. */
#if defined(_ST) /*[*/
		fprintf(stderr, "SBCS starts at %s\n", rcba(baddr + i));
#endif /*]*/
		in_dbcs = false;
		n_texts++;
		text[n_texts].chars = &rt_buf[j];
		text[n_texts].nchars = 0;
		text[n_texts].delta = 0;
		text[n_texts].font = ss->fid;
		n_sbcs++;
	    }
	    /* In SBCS. */
	    clear_len += ss->char_width;
	} else {
	    if (n_texts < 0 || !in_dbcs) {
		/* Switch from nothing or SBCS, to DBCS. */
#if defined(_ST) /*[*/
		fprintf(stderr, "DBCS starts at %s\n", rcba(baddr + i));
#endif /*]*/
		in_dbcs = true;
		n_texts++;
		text[n_texts].chars = &rt_buf[j];
		text[n_texts].nchars = 0;
		text[n_texts].delta = 0;
		text[n_texts].font = dbcs_font.font;
		n_dbcs++;
	    }
	    /* In DBCS. */
	    clear_len += 2 * ss->char_width;
	}

	switch (buffer[i].u.bits.cs) {
	case CS_BASE:	/* latin-1 */
	    if (buffer[i].ucs4) {
		/*
		 * NVT-mode text. With a Unicode font, we can just display it
		 * as-is. Otherwise, we need to map to EBCDIC and display it
		 * only if there is a mapping.
		 */
		if (ss->unicode_font) {
		    ucs4_t u = buffer[i].ucs4;

		    if (toggled(MONOCASE)) {
			u = u_toupper(u);
		    }
		    rt_buf[j].byte1 = (u >> 8) & 0xff;
		    rt_buf[j].byte2 = u & 0xff;
		} else {
		    /* Only draw if there is an EBCDIC mapping. */
		    bool ge;
		    ebc_t e = unicode_to_ebcdic_ge(buffer[i].ucs4, &ge, toggled(APL_MODE));

		    if (ge) {
			if (ss->extended_3270font) {
			    rt_buf[j].byte1 = 1;
			    rt_buf[j].byte2 = ebc2cg0[e];
			} else {
			    if (ss->font_16bit) {
				rt_buf[j] = apl_to_udisplay(d8_ix, e);
			    } else {
				rt_buf[j] = apl_to_ldisplay(e);
			    }
			}
		    } else {
			rt_buf[j].byte1 = 0;
			if (e != 0) {
			    rt_buf[j].byte2 = font_index(e, d8_ix, !ge && toggled(MONOCASE));
			} else {
			    rt_buf[j].byte2 = font_index(EBC_space, d8_ix, false);
			}
		    }
		}
	    } else {
		rt_buf[j].byte1 = 0;
		if (toggled(MONOCASE)) {
		    rt_buf[j].byte2 = font_index(buffer[i].u.bits.ec, d8_ix, true);
		} else {
		    if (visible_control) {
			if (buffer[i].u.bits.ec == EBC_so) {
			    rt_buf[j].byte1 = 0;
			    rt_buf[j].byte2 = font_index(EBC_less, d8_ix, false);
			} else if (buffer[i].u.bits.ec == EBC_si) {
			    rt_buf[j].byte1 = 0;
			    rt_buf[j].byte2 = font_index(EBC_greater, d8_ix, false);
			} else {
			    unsigned short c = font_index(buffer[i].u.bits.ec, d8_ix, false);

			    rt_buf[j].byte1 = (c >> 8) & 0xff;
			    rt_buf[j].byte2 = c & 0xff;
			}
		    } else {
			unsigned short c = font_index(buffer[i].u.bits.ec, d8_ix, false);

			rt_buf[j].byte1 = (c >> 8) & 0xff;
			rt_buf[j].byte2 = c & 0xff;
		    }
		}
	    }
	    j++;
	    break;
	case CS_APL:	/* GE (apl) */
	case CS_BASE | CS_GE:
	    if (ss->extended_3270font) {
		rt_buf[j].byte1 = 1;
		rt_buf[j].byte2 = ebc2cg0[buffer[i].u.bits.ec];
	    } else {
		if (ss->font_16bit) {
		    rt_buf[j] = apl_to_udisplay(d8_ix, buffer[i].u.bits.ec);
		} else {
		    rt_buf[j] = apl_to_ldisplay(buffer[i].u.bits.ec);
		}
	    }
	    j++;
	    break;
	case CS_LINEDRAW:	/* DEC line drawing */
	    if (ss->standard_font) {
		if (ss->font_16bit) {
		    rt_buf[j] = linedraw_to_udisplay(d8_ix, buffer[i].ucs4);
		} else {
		    /* Assume the first 32 characters are line-drawing. */
		    rt_buf[j].byte1 = 0;
		    rt_buf[j].byte2 = buffer[i].u.bits.ec;
		}
	    } else {
		if (ss->extended_3270font) {
		    rt_buf[j].byte1 = 2;
		    rt_buf[j].byte2 = buffer[i].ucs4;
		} else {
		    rt_buf[j].byte1 = 0;
		    rt_buf[j].byte2 = 0;
		}
	    }
	    j++;
	    break;
	case CS_DBCS:	/* DBCS */
	    if (dbcs) {
		if (buffer[i].ucs4 /* && dbcs_font.unicode*/) {
		    xlate_dbcs_unicode(buffer[i].ucs4, &rt_buf[j]);
		} else {
		    xlate_dbcs(buffer[i].u.bits.ec, buffer[i+1].u.bits.ec, &rt_buf[j]);
		}
		/* Skip the next byte as well. */
		i++;
	    } else {
		rt_buf[j].byte1 = 0;
		rt_buf[j].byte2 = font_index(EBC_space, d8_ix, false);
	    }
	    j++;
	    break;
	}
	text[n_texts].nchars++;
    }
    n_texts++;

    /* Check for one-at-a-time mode. */
    if (ss->funky_font) {
	for (i = 0; i < len; i++) {
	    if (!rt_buf[i].byte1 &&
		(IS_ODD(ss->odd_width, rt_buf[i].byte2) ||
		 IS_ODD(ss->odd_lbearing, rt_buf[i].byte2))) {
		one_at_a_time = true;
		break;
	    }
	}
    }

    x = ssCOL_TO_X(BA_TO_COL(baddr));
    y = ssROW_TO_Y(BA_TO_ROW(baddr));
    fg = attrs->u.bits.fg;
    bg = attrs->u.bits.bg;

    /* Select the GCs. */
    if (sel && !block_cursor) {
	/* Selected, but not a block cursor. */
	if (!appres.interactive.mono) {
	    /* Color: Use the special select GCs. */
	    fg_dc = get_selgc(ss, fg);
	    bg_dc = ss->clrselgc;
	} else {
	    /* Mono: Invert the color. */
	    fg_dc = get_gc(ss, INVERT_COLOR(fg));
	    bg_dc = get_gc(ss, fg);
	}
    } else if (block_cursor && !(appres.interactive.mono && sel)) {
	/* Block cursor, but neither mono nor selected. */
	if (xappres.use_cursor_color) {
	    /* Use the specific-color inverted GC. */
	    fg_dc = ss->invucgc;
	    bg_dc = ss->ucgc;
	} else {
	    /* Just invert the specified color. */
	    fg_dc = get_gc(ss, INVERT_COLOR(fg));
	    bg_dc = get_gc(ss, fg);
	}
    } else {
	/* Ordinary text, or a selected block cursor. */
	fg_dc = get_gc(ss, fg);
	if (bg != 0) {
	    bg_dc = get_gc(ss, bg);
	} else {
	    bg_dc = get_gc(ss, INVERT_COLOR(fg));
	}
    }

    /* Draw the text */
    XFillRectangle(display, ss->window, bg_dc, x, y - ss->ascent, clear_len, ss->char_height);
    if (one_at_a_time || (n_sbcs && ss->xtra_width) || (n_dbcs && dbcs_font.xtra_width)) {
	int i, j;
	int xn = x;
	XTextItem16 text1;

	/* XXX: do overstrike */
	for (i = 0; i < n_texts; i++) {
	    if (one_at_a_time || text[i].font == ss->fid) {
		if (one_at_a_time || ss->xtra_width) {
		    for (j = 0; j < text[i].nchars; j++) {
			text1.chars = &text[i].chars[j];
			text1.nchars = 1;
			text1.delta = 0;
			text1.font = ss->fid;
			XDrawText16(display, ss->window, fg_dc, xn, y, &text1, 1);
			xn += ss->char_width;
		    }
		} else {
		    XDrawText16(display, ss->window, fg_dc, xn, y, &text[i], 1);
			xn += ss->char_width * text[i].nchars;
		}
	    } else {
		if (dbcs_font.xtra_width) {
		    for (j = 0; j < text[i].nchars; j++) {
			text1.chars = &text[i].chars[j];
			text1.nchars = 1;
			text1.delta = 0;
			text1.font = dbcs_font.font;
			XDrawText16(display, ss->window, fg_dc, xn, y, &text1, 1);
			xn += dbcs_font.char_width;
		    }
		} else {
		    XDrawText16(display, ss->window, fg_dc, xn, y, &text[i], 1);
		    xn += dbcs_font.char_width * text[i].nchars;
		}
	    }
	}
    } else {
	XDrawText16(display, ss->window, fg_dc, x, y, text, n_texts);
	if (ss->overstrike && ((attrs->u.bits.gr & GR_INTENSIFY) ||
		    ((appres.interactive.mono ||
		      (!mode3279 && highlight_bold)) &&
		     ((fg & BASE_MASK) == FA_INT_HIGH_SEL)))) {
	    XDrawText16(display, ss->window, fg_dc, x+1, y, text, n_texts);
	}
    }

    if (attrs->u.bits.gr & GR_UNDERLINE) {
	XDrawLine(display, ss->window, fg_dc, x,
		y - ss->ascent + ss->char_height - 1, x + clear_len,
		y - ss->ascent + ss->char_height - 1);
    }
}

bool
screen_obscured(void)
{
    return ss->obscured;
}

/*
 * Scroll the screen image one row.
 *
 * This is the optimized path from ctlr_scroll(); it assumes that ea_buf[] has
 * already been modified and that the screen can be brought into sync by
 * hammering ss->image and the bitmap.
 */
void
screen_scroll(unsigned char fg, unsigned char bg)
{
    bool was_on;
    bool xwo;

    if (!ss->exposed_yet) {
	return;
    }

    was_on = cursor_off("scroll", true, &xwo);
    memmove(&ss->image[0], &ss->image[COLS],
		       (ROWS - 1) * COLS * sizeof(struct sp));
    memmove(&temp_image[0], &temp_image[COLS],
		       (ROWS - 1) * COLS * sizeof(struct sp));
    memset((char *)&ss->image[(ROWS - 1) * COLS], 0,
		  COLS * sizeof(struct sp));
    memset((char *)&temp_image[(ROWS - 1) * COLS], 0,
		  COLS * sizeof(struct sp));
    XCopyArea(display, ss->window, ss->window, get_gc(ss, 0),
	ssCOL_TO_X(0),
	ssROW_TO_Y(1) - ss->ascent,
	ss->char_width * COLS,
	ss->char_height * (ROWS - 1),
	ssCOL_TO_X(0),
	ssROW_TO_Y(0) - ss->ascent);
    ss->copied = true;
    XFillRectangle(display, ss->window, get_gc(ss, INVERT_COLOR(0)),
	ssCOL_TO_X(0),
	ssROW_TO_Y(ROWS - 1) - ss->ascent,
	(ss->char_width * COLS) + 1,
	ss->char_height);
    if (was_on) {
	cursor_on("scroll");
    }
    if (xwo) {
	redraw_lower_crosshair();
    }
}

/*
 * Toggle mono-/dual-case mode.
 */
static void
toggle_monocase(toggle_index_t ix _is_unused, enum toggle_type tt _is_unused)
{
    memset((char *)ss->image, 0, (ROWS*COLS) * sizeof(struct sp));
    ctlr_changed(0, ROWS*COLS);
}

/**
 * Toggle timing display.
 */
static void
toggle_showTiming(toggle_index_t ix _is_unused, enum toggle_type tt _is_unused)
{
    if (!toggled(SHOW_TIMING)) {
	vstatus_untiming();
    }
}

/*
 * Toggle screen flip
 */
void
screen_flip(void)
{
    /* Flip mode is broken in the DBCS version. */
    if (!dbcs) {
	flipped = !flipped;

	xaction_internal(PA_Expose_xaction, IA_REDRAW, NULL, NULL);
    }
}

bool
screen_flipped(void)
{
    return flipped;
}

/*
 * Return a visible control character for a field attribute.
 */
static unsigned char
visible_ebcdic(unsigned char fa)
{
    static unsigned char varr[32] = {
	EBC_0, EBC_1, EBC_2, EBC_3, EBC_4, EBC_5, EBC_6, EBC_7,
	EBC_8, EBC_9, EBC_A, EBC_B, EBC_C, EBC_D, EBC_E, EBC_F,
	EBC_G, EBC_H, EBC_I, EBC_J, EBC_K, EBC_L, EBC_M, EBC_N,
	EBC_O, EBC_P, EBC_Q, EBC_R, EBC_S, EBC_T, EBC_U, EBC_V
    };

    unsigned ix;

    /*
     * This code knows that:
     *  FA_PROTECT is   0b100000, and we map it to 0b010000
     *  FA_NUMERIC is   0b010000, and we map it to 0b001000
     *  FA_INTENSITY is 0b001100, and we map it to 0b000110
     *  FA_MODIFY is    0b000001, and we copy to   0b000001
     */
    ix = ((fa & (FA_PROTECT | FA_NUMERIC | FA_INTENSITY)) >> 1) |
	(fa & FA_MODIFY);
    return varr[ix];
}

/*
 * Map a row and column to a crosshair character.
 */
static unsigned char
map_crosshair(int baddr)
{
    if (baddr == cursor_addr) {
	/* Cross. */
	return 0xd3;
    } else if (baddr / cCOLS == cursor_addr / cCOLS) {
	/* Horizontal. */
	return 0xa2;
    } else {
	/* Vertical. */
	return 0x85;
    }
}

/*
 * "Draw" ea_buf into a buffer.
 */
static void
draw_fields(struct sp *buffer, int first, int last)
{
    int	baddr = 0;
    int	faddr;
    unsigned char fa;
    struct ea *field_ea;
    struct ea *sbp = ea_buf;
    int	ffg, fbg;
    int	zero;
    bool any_blink = false;
    int	crossable = CROSSABLE;
    enum dbcs_state d;
    int	cursor_col = 0, cursor_row = 0;

    /* Set up cursor_col/cursor_row. */
    if (crossable) {
	cursor_col = BA_TO_COL(cursor_addr);
	cursor_row = BA_TO_ROW(cursor_addr);
    }

    /* If there is any blinking text, override the suggested boundaries. */
    if (text_blinkers_exist) {
	first = -1;
	last = -1;
    }

    /* Adjust pointers to start of region. */
    if (first > 0) {
	baddr += first;
	sbp += first;
	buffer += first;
    }
    faddr = find_field_attribute(baddr);
    fa = ea_buf[faddr].fa;
    field_ea = fa2ea(faddr);

    /* Adjust end of region. */
    if (last == -1 || last >= ROWS*COLS) {
	last = 0;
    }

    zero = FA_IS_ZERO(fa);
    if (field_ea->fg && (!appres.modified_sel || !FA_IS_MODIFIED(fa))) {
	ffg = HCOLOR_TO_SPCOLOR(field_ea->fg);
    } else {
	ffg = fa_fg(fa);
    }
    if (field_ea->bg && (!appres.modified_sel || !FA_IS_MODIFIED(fa))) {
	fbg = HCOLOR_TO_SPCOLOR(field_ea->bg);
    } else {
	fbg = 0;
    }

    do {
	unsigned char	c = sbp->ec;
	ucs4_t		u = sbp->ucs4;
	struct sp	b;
	bool		reverse = false;
	bool		is_selected = false;

	b.u.word = 0;	/* clear out all fields */
	b.ucs4 = 0;

	if (ea_buf[baddr].fa) {
	    fa = ea_buf[baddr].fa;
	    field_ea = sbp;
	    zero = FA_IS_ZERO(fa);
	    if (field_ea->fg && (!appres.modified_sel || !FA_IS_MODIFIED(fa))) {
		ffg = HCOLOR_TO_SPCOLOR(field_ea->fg);
	    } else {
		ffg = fa_fg(fa);
	    }
	    if (field_ea->bg && (!appres.modified_sel || !FA_IS_MODIFIED(fa))) {
		fbg = HCOLOR_TO_SPCOLOR(field_ea->bg);
	    } else {
		fbg = 0;
	    }
	    if (visible_control) {
		b.u.bits.ec = visible_ebcdic(fa);
		b.u.bits.gr = GR_UNDERLINE;
		b.u.bits.fg = mode3279? (GC_NONDEFAULT | HOST_COLOR_YELLOW): FA_INT_HIGH_SEL;
	    } else if (crossable && CROSSED(baddr)) {
		b.u.bits.cs = CS_APL;
		b.u.bits.ec = map_crosshair(baddr);
		b.u.bits.fg = CROSS_FG;
		b.u.bits.gr = 0;
	    }
	} else {
	    unsigned short gr;
	    int e_fg, x_fg, e_bg;
	    bool is_vc = false;

	    /* Find the right graphic rendition. */
	    if (zero) {
		gr = 0;
	    } else {
		gr = sbp->gr;
		if (!gr) {
		    gr = field_ea->gr;
		}
		if (gr & GR_BLINK) {
		    any_blink = true;
		}
		if (highlight_bold && FA_IS_HIGH(fa)) {
		    gr |= GR_INTENSIFY;
		}
	    }
	    if (gr & GR_REVERSE) {
		reverse = true;
	    }

	    if (zero) {
		e_fg = x_fg = fa_fg(FA_INT_HIGH_SEL);
		e_bg = 0;
	    } else {
		/* Foreground. */
		if (sbp->fg) {
		    /* Explicit color. Only happens on a 3279. */
		    x_fg = HCOLOR_TO_SPCOLOR(sbp->fg);
		} else if (appres.interactive.mono && (gr & GR_INTENSIFY)) {
		    /* Mono mode, intensified. */
		    x_fg = fa_fg(FA_INT_HIGH_SEL);
		} else {
		    /* Use the color from the field attribute. */
		    x_fg = ffg;
		}
		e_fg = x_fg;

		/* Background. */
		if (sbp->bg) {
		    e_bg = HCOLOR_TO_SPCOLOR(sbp->bg);
		} else if (fbg) {
		    e_bg = fbg;
		} else {
		    e_bg = 0;
		}
	    }

	    if (!zero && reverse) {
		/* Foreground. */
		if (mode3279 && e_bg) {
		    /* Swap fg and bg. */
		    e_fg = e_bg;
		} else {
		    /* Invert when rendering. */
		    e_fg = INVERT_COLOR(e_fg);
		}

		/* Background. */
		e_bg = x_fg;
	    }

	    if (!appres.interactive.mono) {
		b.u.bits.fg = e_fg;
		b.u.bits.bg = e_bg;
	    }

	    /* Find the right character and character set. */
	    d = ctlr_dbcs_state(baddr);
	    b.u.bits.db = d;
	    if (zero) {
		if (visible_control) {
		    b.u.bits.ec = EBC_space;
		} else if (crossable && CROSSED(baddr)) {
		    b.u.bits.cs = CS_APL;
		    b.u.bits.ec = map_crosshair(baddr);
		    b.u.bits.fg = CROSS_FG;
		    b.u.bits.gr = 0;
		}
	    } else if (((!visible_control || (u || c != EBC_null)) &&
			((!u && c != EBC_space) || (u && u != ' ') || d != DBCS_NONE)) ||
		       (gr & (GR_REVERSE | GR_UNDERLINE)) ||
		       visible_control) {

		b.u.bits.fg = e_fg;

		/*
		 * Replace blanked-out blinking text with
		 * spaces.
		 */
		if (!text_blinking_on && (gr & GR_BLINK)) {
		    if (!crossable || !CROSSED(baddr)) {
			b.u.bits.ec = EBC_space;
		    } else {
			b.u.bits.cs = CS_APL;
			b.u.bits.ec = map_crosshair(baddr);
			b.u.bits.fg = CROSS_FG;
			b.u.bits.gr = 0;
		    }
		} else {
		    if (visible_control && !u && c == EBC_null) {
			b.u.bits.ec = EBC_period;
			is_vc = true;
		    } else if (visible_control && (c == EBC_so || c == EBC_si)) {
			b.u.bits.ec = (c == EBC_so)? EBC_less: EBC_greater;
			is_vc = true;
		    } else if (d == DBCS_LEFT_WRAP || d == DBCS_RIGHT_WRAP) {
			b.u.bits.ec = EBC_period;
			b.ucs4 = '.';
		    } else {
			b.u.bits.ec = c;
			b.ucs4 = u;
		    }
		    if (is_vc || d == DBCS_LEFT_WRAP || d == DBCS_RIGHT_WRAP) {
			b.u.bits.cs = CS_BASE;
		    } else if (sbp->cs) {
			b.u.bits.cs = sbp->cs;
		    } else {
			b.u.bits.cs = field_ea->cs;
		    }
		    if (b.u.bits.cs & CS_GE) {
			b.u.bits.cs = CS_APL;
		    } else if ((b.u.bits.cs & CS_MASK) != CS_DBCS || d != DBCS_NONE) {
			b.u.bits.cs &= CS_MASK;
		    } else {
			b.u.bits.cs = CS_BASE;
		    }
		}

	    } /* otherwise, EBC_null */

	    if (visible_control) {
		if (is_vc) {
		    b.u.bits.gr = GR_UNDERLINE;
		}
	    } else {
		b.u.bits.gr = gr & (GR_UNDERLINE | GR_INTENSIFY);
	    }

	    /* Check for SI/SO. */
	    if (d == DBCS_LEFT || d == DBCS_RIGHT) {
		b.u.bits.cs = CS_DBCS;
	    }

	    /* Check for blanks. */
	    if (crossable && CROSSED(baddr) && b.u.bits.cs == CS_BASE && bkm_isset(&b)) {
		b.u.bits.cs = CS_APL;
		b.u.bits.ec = map_crosshair(baddr);
		b.u.bits.fg = CROSS_FG;
		b.u.bits.gr = 0;
	    }
	}

	/*
	 * Compute selection state.
	 *
	 * DBCS characters always act as a unit, with the state
	 * determined by the selection status and crosshair
	 * intersection of either half.
	 * - If either half is selected, both are considered selected.
	 * - If either half lies in the crosshair, neither is
	 *   considered selected.
	 */

	is_selected = (SELECTED(baddr) != 0);
	switch (ctlr_dbcs_state(baddr)) {
	case DBCS_NONE:
	case DBCS_DEAD:
	case DBCS_LEFT_WRAP:
	case DBCS_RIGHT_WRAP:
	    break;
	case DBCS_LEFT:
	case DBCS_SI:
	    if ((baddr % COLS) != (COLS - 1) && SELECTED(baddr + 1)) {
		is_selected = true;
	    }
	    break;
	case DBCS_RIGHT:
	case DBCS_SB: /* XXX */
	    if ((baddr % COLS) && SELECTED(baddr - 1)) {
		is_selected = true;
	    }
	    break;
	}

	if (crossable && !reverse) {
	    switch (ctlr_dbcs_state(baddr)) {
	    case DBCS_NONE:
	    case DBCS_DEAD:
	    case DBCS_LEFT_WRAP:
	    case DBCS_RIGHT_WRAP:
		break;
	    case DBCS_LEFT:
	    case DBCS_SI:
		break;
	    case DBCS_RIGHT:
	    case DBCS_SB: /* XXX */
		break;
	    }
	}

	/*
	 * XOR the crosshair cursor with selections.
	 */
	if (is_selected) {
	    b.u.bits.sel = 1;
	}

	if (!flipped) {
	    *buffer++ = b;
	} else {
	    *(buffer + fl_baddr(baddr)) = b;
	}
	sbp++;

	INC_BA(baddr);
    } while (baddr != last);

    /* Cancel blink timeouts if none were seen this pass. */
    if (!any_blink) {
	text_blinkers_exist = false;
    }
}


/*
 * Resync the X display with the contents of 'buffer'
 */
static void
resync_display(struct sp *buffer, int first, int last)
{
    int		i, j;
    int		b = 0;
    int		i0 = -1;
    bool	ccheck;
    int		fca = fl_baddr(cursor_addr);
    int		first_row, last_row;
#   define SPREAD	10

    if (first < 0) {
	first_row = 0;
	last_row = ROWS;
    } else {
	first_row = first / COLS;
	b = first_row * COLS;
	last_row = (last + (COLS-1)) / COLS;
    }

    for (i = first_row; i < last_row; b += COLS, i++) {
	int d0 = -1;
	int s0 = -1;

	/* Has the line changed? */
	if (!memcmp(&ss->image[b], &buffer[b], COLS * sizeof(struct sp))) {
	    if (i0 >= 0) {
		render_blanks(i0 * COLS, i - i0, buffer);
		i0 = -1;
	    }
	    continue;
	}

	/* Is the new value empty? */
	if (!visible_control && !(fca >= b && fca < (b+COLS)) &&
		empty_space(&buffer[b], COLS)) {
	    if (i0 < 0) {
		i0 = i;
	    }
	    continue;
	}

	/* Yes, it changed, and it isn't blank.
	   Dump any pending blank lines. */
	if (i0 >= 0) {
	    render_blanks(i0 * COLS, i - i0, buffer);
	    i0 = -1;
	}

	/* New text.  Scan it. */
	ccheck = cursor_displayed && fca >= b && fca < (b+COLS);
	for (j = 0; j < COLS; j++) {
	    if (ccheck && b+j == fca) {
		/* Don't repaint over the cursor. */

		/* Dump any pending "different" characters. */
		if (d0 >= 0) {
		    resync_text(b+d0, j-d0, buffer);
		}

		/* Start over. */
		d0 = -1;
		s0 = -1;
		continue;
	    }
	    if (ss->image[b+j].u.word == buffer[b+j].u.word
		    && ss->image[b+j].ucs4 == buffer[b+j].ucs4) {

		/* Character is the same. */

		if (d0 >= 0) {
		    /* Something is pending... */
		    if (s0 < 0) {
			/* Start of "same" area */
			s0 = j;
		    } else {
			/* nth matching character */
			if (j - s0 > SPREAD) {
			    /* too many */
			    resync_text(b+d0, s0-d0, buffer);
			    d0 = -1;
			    s0 = -1;
			}
		    }
		}
	    } else {

		/* Character is different. */

		/* Forget intermediate matches. */
		s0 = -1;

		if (d0 < 0) {
		    /* Mark the start. */
		    d0 = j;
		}
	    }
	}

	/* Dump any pending "different" characters. */
	if (d0 >= 0) {
	    resync_text(b+d0, COLS-d0, buffer);
	}
    }
    if (i0 >= 0) {
	render_blanks(i0 * COLS, last_row - i0, buffer);
    }
}

/*
 * Support code for cursor redraw.
 */

/*
 * Calculate a flipped baddr.
 */
static int
fl_baddr(int baddr)
{
    if (!flipped) {
	return baddr;
    }
    return ((baddr / COLS) * COLS) + (COLS - (baddr % COLS) - 1);
}

/*
 * Return the proper foreground color for a character position.
 */
static int
char_fg(int baddr)
{
    int faddr;
    unsigned char fa;
    int fg;

    faddr = find_field_attribute(baddr);
    fa = ea_buf[faddr].fa;

    /*
     * For non-display fields, we ignore gr and fg.
     */
    if (FA_IS_ZERO(fa)) {
	fg = fa_fg(fa);
	if (appres.interactive.mono && SELECTED(baddr)) {
	    fg = INVERT_COLOR(fg);
	}
	return fg;
    }

    /*
     * Find the foreground color of the character or the field.
     */
    if (ea_buf[baddr].fg) {
	fg = ea_buf[baddr].fg & COLOR_MASK;
    } else if (fa2ea(faddr)->fg && (!appres.modified_sel || !FA_IS_MODIFIED(fa))) {
	fg = fa2ea(faddr)->fg & COLOR_MASK;
    } else {
	fg = fa_fg(fa);
    }

    /*
     * Now apply reverse video.
     *
     * One bit of strangeness:
     *  If the buffer is a field attribute and we aren't using the
     *  debug font, it's displayed as a blank; don't invert.
     */
    if (!((ea_buf[baddr].fa && !visible_control)) &&
	((ea_buf[baddr].gr & GR_REVERSE) ||
	 (fa2ea(faddr)->gr & GR_REVERSE))) {
	fg = INVERT_COLOR(fg);
    }

    /*
     * In monochrome, apply selection status as well.
     */
    if (appres.interactive.mono && SELECTED(baddr)) {
	fg = INVERT_COLOR(fg);
    }

    return fg;
}


/*
 * Select a GC for drawing a hollow or underscore cursor.
 */
static GC
cursor_gc(int baddr)
{
    /*
     * If they say use a particular color, use it.
     */
    if (xappres.use_cursor_color) {
	return ss->ucgc;
    } else {
	return get_gc(ss, char_fg(baddr));
    }
}

/*
 * Redraw one character as an inverted cursor.
 *
 * Note:
 * baddr is guaranteed not to be the right-hand side of a DBCS character, and
 * d is guaranteed not to be DBCS_RIGHT.
 */
static void
redraw_char_inverted(int baddr, enum dbcs_state d)
{
    struct sp buffer[2];
    struct sp *b = buffer;
    int faddr;
    unsigned char fa;
    int gr;
    bool blank_it = false;
    bool bad_wrap = false;
    int cursor_col = BA_TO_COL(cursor_addr);
    int cursor_row = BA_TO_ROW(cursor_addr);

    switch (d) {
    case DBCS_LEFT_WRAP:
    case DBCS_RIGHT_WRAP:
	bad_wrap = true;
	break;
    case DBCS_DEAD:
	blank_it = true;
	break;
    default:
	break;
    }

    /*
     * Fabricate the right thing.
     */
    faddr = find_field_attribute(baddr);
    b->u.word = 0L;
    b->ucs4 = 0L;
    b->u.bits.ec = bad_wrap? EBC_period: ea_buf[baddr].ec;
    if (d == DBCS_LEFT) {
	b->u.bits.cs = CS_DBCS;
    } else if (bad_wrap) {
	b->u.bits.cs = CS_BASE;
    } else if (ea_buf[baddr].cs & CS_GE) {
	b->u.bits.cs = CS_APL;
    } else {
	unsigned char cs = ea_buf[baddr].cs & CS_MASK;

	b->u.bits.cs = cs? cs: ea_buf[faddr].cs;
    }
    b->ucs4 = ea_buf[baddr].ucs4;

    fa = ea_buf[faddr].fa;
    if (FA_IS_ZERO(fa)) {
	gr = 0;
    } else {
	gr = ea_buf[baddr].gr;
	if (!gr) {
	    gr = fa2ea(faddr)->gr;
	}
    }
    if (ea_buf[baddr].fa) {
	if (!visible_control) {
	    blank_it = true;
	}
    } else if (FA_IS_ZERO(fa)) {
	blank_it = true;
    } else if (text_blinkers_exist && !text_blinking_on) {
	if (gr & GR_BLINK) {
	    blank_it = true;
	}
    }
    blank_it |= b->u.bits.cs == CS_BASE && bkm_isset(b);
    if (blank_it) {
	if (CROSSABLE && CROSSED(baddr)) {
	    b->u.bits.cs = CS_APL;
	    b->u.bits.ec = map_crosshair(baddr);
	    b->u.bits.fg = CROSS_FG;
	    b->u.bits.gr = 0;
	} else {
	    b->u.bits.ec = EBC_space;
	    b->u.bits.cs = 0;
	}
    }
    b->u.bits.fg = char_fg(baddr);
    b->u.bits.gr |= (gr & GR_INTENSIFY);

    if (d == DBCS_LEFT) {
	int baddr2 = baddr;

	/* Get the other byte of DBCS data. */
	INC_BA(baddr2);
	buffer[1] = buffer[0]; /* struct copy */
	buffer[1].u.bits.ec = ea_buf[baddr2].ec;
    }

    render_text(buffer, fl_baddr(baddr), 1, true, buffer);
}

/*
 * Redraw one character.
 * If 'invert' is true, invert the foreground and background colors.
 */
static void
redraw_char(int baddr, bool invert)
{
    int baddr2;
    enum dbcs_state d;

    if (!invert) {
	int flb = fl_baddr(baddr);

	/* Put back what belongs there. */
#if defined(_ST) /*[*/
	printf("%s:%d: rt%s\n", "redraw_char", __LINE__, rcba(flb));
#endif /*]*/
	render_text(&ss->image[flb], flb, 1, false, &ss->image[flb]);
	if (dbcs) {
	    /*
	     * The cursor may have been covering a DBCS character, so re-draw
	     * the position to the right.
	     */
	    baddr2 = baddr;
	    INC_BA(baddr2);
	    flb = fl_baddr(baddr2);
	    render_text(&ss->image[flb], flb, 1, false, &ss->image[flb]);
	}
	return;
    }

    /* Handle DBCS special cases */
    d = ctlr_dbcs_state(baddr);
    switch (d) {
    case DBCS_RIGHT:
	/*
	 * When asked to draw the right side of a normal DBCS character, draw the
	 * left side (and the right side) at the correct location.
	 */
	DEC_BA(baddr);
	d = DBCS_LEFT;
	break;
    case DBCS_RIGHT_WRAP:
	/*
	 * When asked to draw the right side of a wrapped DBCS character, draw the
	 * left side, at the correct location, first.
	 */
	DEC_BA(baddr);
	d = DBCS_LEFT_WRAP;
	break;
    default:
	break;
    }

    /* Flip the character under the cursor. */
    redraw_char_inverted(baddr, d);

    /* More DBCS special cases. */
    baddr2 = baddr;
    INC_BA(baddr2);
    switch (d) {
    case DBCS_SI:
	/* Create a fake DBCS wide cursor after an SI. */
	redraw_char_inverted(baddr2, DBCS_NONE);
	break;
    case DBCS_LEFT_WRAP:
	/* Split the wide DBCS cursor when there is a wrap. */
	redraw_char_inverted(baddr2, DBCS_RIGHT_WRAP);
	break;
    default:
	break;
    }
}

/*
 * Draw a hollow cursor.
 */
static void
hollow_cursor(int baddr)
{
    Dimension cwidth;
    enum dbcs_state d;

    d = ctlr_dbcs_state(baddr);

    switch (d) {
    case DBCS_RIGHT:
	DEC_BA(baddr);
	/* fall through... */
    case DBCS_LEFT:
    case DBCS_SI:
	cwidth = (2 * ss->char_width) - 1;
	break;
    default:
	cwidth = ss->char_width - 1;
	break;
    }

    XDrawRectangle(display,
	    ss->window,
	    cursor_gc(baddr),
	    ssCOL_TO_X(BA_TO_COL(fl_baddr(baddr))),
	    ssROW_TO_Y(BA_TO_ROW(baddr)) - ss->ascent +
		(appres.interactive.mono ? 1 : 0),
	    cwidth,
	    ss->char_height - (appres.interactive.mono ? 2 : 1));
}

/*
 * Draw an underscore cursor.
 */
static void
underscore_cursor(int baddr)
{
    Dimension cwidth;
    enum dbcs_state d;

    d = ctlr_dbcs_state(baddr);

    switch (d) {
    case DBCS_RIGHT:
	DEC_BA(baddr);
	/* fall through... */
    case DBCS_LEFT:
    case DBCS_SI:
	cwidth = (2 * ss->char_width) - 1;
	break;
    default:
	cwidth = ss->char_width - 1;
	break;
    }

    XDrawRectangle(display,
	    ss->window,
	    cursor_gc(baddr),
	    ssCOL_TO_X(BA_TO_COL(fl_baddr(baddr))),
	    ssROW_TO_Y(BA_TO_ROW(baddr)) - ss->ascent +
		ss->char_height - 2,
	    cwidth,
	    1);
}

/*
 * Invert a square over a character.
 */
static void
small_inv_cursor(int baddr)
{
    /* XXX: DBCS? */

    XFillRectangle(display,
	    ss->window,
	    ss->mcgc,
	    ssCOL_TO_X(BA_TO_COL(fl_baddr(baddr))),
	    ssROW_TO_Y(BA_TO_ROW(baddr)) - ss->ascent + 1,
	    ss->char_width,
	    (ss->char_height > 2) ? (ss->char_height - 2) : 1);
}

/*
 * Draw or remove the cursor.
 */
static void
put_cursor(int baddr, bool on)
{
    /*
     * If the cursor is being turned off, simply redraw the text under it.
     */
    if (!on) {
	redraw_char(baddr, false);
	return;
    }

    /*
     * If underscore cursor, redraw the character and draw the underscore.
     */
    if (toggled(ALT_CURSOR)) {
	redraw_char(baddr, false);
	underscore_cursor(baddr);
	return;
    }

    /*
     * On, and not an underscore.
     *
     * If out of focus, either draw an empty box in its place (if block
     * cursor) or redraw the underscore (if underscore).
     */
    if (!in_focus) {
	hollow_cursor(baddr);
	return;
    }

    /*
     * If monochrome, invert a small square over the characters.
     */
    if (appres.interactive.mono) {
	small_inv_cursor(baddr);
	return;
    }

    /*
     * Color: redraw the character in reverse video.
     */
    redraw_char(baddr, true);
}

/* Allocate a named color. */
static bool
alloc_color(char *name, enum fallback_color fb_color, Pixel *pixel)
{
    XColor cell, db;
    Screen *s;

    s = XtScreen(toplevel);

    if (name[0] == '#') {
	unsigned long rgb;
	char *endptr;

	rgb = strtoul(name + 1, &endptr, 16);
	if (endptr != name + 1 && !*endptr && !(rgb & ~0xffffff)) {
	    memset(&db, '\0', sizeof(db));
	    db.red = (rgb >> 16) & 0xff;
	    db.red |= (db.red << 8);
	    db.green = (rgb >> 8) & 0xff;
	    db.green |= (db.green << 8);
	    db.blue = rgb & 0xff;
	    db.blue |= (db.blue << 8);
	    if (XAllocColor(display, XDefaultColormapOfScreen(s), &db) != 0) {
		*pixel = db.pixel;
		return true;
	    }
	}
    } else {
	if (XAllocNamedColor(display, XDefaultColormapOfScreen(s), name, &cell,
		    &db) != 0) {
	    *pixel = db.pixel;
	    return true;
	}
    }
    switch (fb_color) {
    case FB_WHITE:
	*pixel = XWhitePixelOfScreen(s);
	break;
    case FB_BLACK:
	*pixel = XBlackPixelOfScreen(s);
	break;
    }
    return false;
}

/* Spell out a fallback color. */
static const char *
fb_name(enum fallback_color fb_color)
{
    switch (fb_color) {
	case FB_WHITE:
	    return "white";
	case FB_BLACK:
	    return "black";
    }
    return "chartreuse";	/* to keep Gcc -Wall happy */
}

/* Allocate color pixels. */
static void
allocate_pixels(void)
{
    if (appres.interactive.mono) {
	return;
    }

    /* Allocate constant elements. */
    if (!alloc_color(xappres.colorbg_name, FB_BLACK, &colorbg_pixel)) {
	popup_an_error("Cannot allocate colormap \"%s\" for screen "
		"background, using \"black\"", xappres.colorbg_name);
    }
    if (!alloc_color(xappres.selbg_name, FB_BLACK, &selbg_pixel)) {
	popup_an_error("Cannot allocate colormap \"%s\" for select "
		"background, using \"black\"", xappres.selbg_name);
    }
    if (!alloc_color(xappres.keypadbg_name, FB_WHITE, &keypadbg_pixel)) {
	popup_an_error("Cannot allocate colormap \"%s\" for keypad "
		"background, using \"white\"", xappres.keypadbg_name);
    }
    if (xappres.use_cursor_color &&
	    !alloc_color(xappres.cursor_color_name, FB_WHITE,
		&cursor_pixel)) {
	popup_an_error("Cannot allocate colormap \"%s\" for cursor color, "
		"using \"white\"", xappres.cursor_color_name);
    }

    /* Allocate 3278 colors. */
    if (!mode3279) {
	if (!alloc_color(xappres.normal_name, FB_WHITE, &normal_pixel)) {
	    popup_an_error("Cannot allocate colormap \"%s\" for text, "
		    "using \"white\"", xappres.normal_name);
	}
	if (!alloc_color(xappres.select_name, FB_WHITE, &select_pixel)) {
	    popup_an_error("Cannot allocate colormap \"%s\" for selectable "
		    "text, using \"white\"", xappres.select_name);
	}
	if (!alloc_color(xappres.bold_name, FB_WHITE, &bold_pixel)) {
	    popup_an_error("Cannot allocate colormap \"%s\" for bold text, "
		    "using \"white\"", xappres.bold_name);
	}
    }
}

/* Deallocate pixels. */
static void
destroy_pixels(void)
{
    int i;

    /*
     * It would make sense to deallocate many of the pixels here, but
     * the only available call (XFreeColors) would deallocate cells
     * that may be in use by other Xt widgets.  Occh.
     */

    for (i = 0; i < 16; i++) {
	cpx_done[i] = false;
    }
}

/*
 * Create graphics contexts.
 */
static void
make_gcs(struct sstate *s)
{
    XGCValues xgcv;

    if (mode3279) {
	int i;

	for (i = 0; i < NGCS; i++) {
	    if (s->gc[i] != (GC)None) {
		XtReleaseGC(toplevel, s->gc[i]);
		s->gc[i] = (GC)None;
	    }
	    if (s->gc[i + NGCS] != (GC)None) {
		XtReleaseGC(toplevel, s->gc[i + NGCS]);
		s->gc[i + NGCS] = (GC)None;
	    }
	    if (s->selgc[i] != (GC)None) {
		XtReleaseGC(toplevel, s->selgc[i]);
		s->selgc[i] = (GC)None;
	    }
	}
    } else {
	if (!appres.interactive.mono) {
	    make_gc_set(s, FA_INT_NORM_NSEL, normal_pixel, colorbg_pixel);
	    make_gc_set(s, FA_INT_NORM_SEL,  select_pixel, colorbg_pixel);
	    make_gc_set(s, FA_INT_HIGH_SEL,  bold_pixel,   colorbg_pixel);
	} else {
	    make_gc_set(s, FA_INT_NORM_NSEL, xappres.foreground, xappres.background);
	    make_gc_set(s, FA_INT_NORM_SEL,  xappres.foreground, xappres.background);
	    make_gc_set(s, FA_INT_HIGH_SEL,  xappres.foreground, xappres.background);
	}
    }
    if (s->clrselgc != (GC)None) {
	XtReleaseGC(toplevel, s->clrselgc);
	s->clrselgc = (GC)None;
    }
    xgcv.foreground = selbg_pixel;
    s->clrselgc = XtGetGC(toplevel, GCForeground, &xgcv);

    /* Create monochrome block cursor GC. */
    if (appres.interactive.mono && s->mcgc == (GC)None) {
	if (screen_depth > 1) {
	    xgcv.function = GXinvert;
	} else {
	    xgcv.function = GXxor;
	}
	xgcv.foreground = 1L;
	s->mcgc = XtGetGC(toplevel, GCForeground|GCFunction, &xgcv);
    }

    /* Create explicit cursor color cursor GCs. */
    if (xappres.use_cursor_color) {
	if (s->ucgc != (GC)None) {
	    XtReleaseGC(toplevel, s->ucgc);
	    s->ucgc = (GC)None;
	}
	xgcv.foreground = cursor_pixel;
	s->ucgc = XtGetGC(toplevel, GCForeground, &xgcv);

	if (s->invucgc != (GC)None) {
	    XtReleaseGC(toplevel, s->invucgc);
	    s->invucgc = (GC)None;
	}
	xgcv.foreground = colorbg_pixel;
	xgcv.font = s->fid;
	s->invucgc = XtGetGC(toplevel, GCForeground|GCFont, &xgcv);
    }

    /* Set the flag for overstriking bold. */
    s->overstrike = (s->char_width > 1);
}

/* Set up a default color scheme. */
static void
default_color_scheme(void)
{
    static int default_attrib_fg[4] = {
	GC_NONDEFAULT | HOST_COLOR_GREEN,	/* default */
	GC_NONDEFAULT | HOST_COLOR_RED,		/* intensified */
	GC_NONDEFAULT | HOST_COLOR_BLUE,	/* protected */
	GC_NONDEFAULT | HOST_COLOR_NEUTRAL_WHITE /* protected, intensified */
    };
    int i;

    ibm_fb = FB_WHITE;
    for (i = 0; i < 16; i++) {
	XtFree(color_name[i]);
	color_name[i] = XtNewString("white");
    }
    for (i = 0; i < 4; i++) {
	field_fg[i] = default_attrib_fg[i];
    }
}

/* Transfer the colorScheme resource into arrays. */
static bool
xfer_color_scheme(char *cs, bool do_popup)
{
    int i;
    char *scheme_name = NULL;
    char *s0 = NULL, *scheme = NULL;
    char *tk;

    char *tmp_color_name[16];
    enum fallback_color tmp_ibm_fb = FB_WHITE;
    char *tmp_colorbg_name = NULL;
    char *tmp_selbg_name = NULL;
    int tmp_field_fg[4];

    if (cs == NULL) {
	goto failure;
    }
    scheme_name = Asprintf("%s.%s", ResColorScheme, cs);
    s0 = get_resource(scheme_name);
    if (s0 == NULL) {
	if (do_popup) {
	    popup_an_error("Can't find resource %s", scheme_name);
	} else {
	    xs_warning("Can't find resource %s", scheme_name);
	}
	goto failure;
    }
    scheme = s0 = XtNewString(s0);
    for (i = 0; (tk = strtok(scheme, " \t\n")) != NULL; i++) {
	scheme = NULL;
	if (i > 22) {
	    popup_an_error("Ignoring excess data in %s resource", scheme_name);
	    break;
	}
	switch (i) {
	case  0: case  1: case  2: case  3:
	case  4: case  5: case  6: case  7:
	case  8: case  9: case 10: case 11:
	case 12: case 13: case 14: case 15:	/* IBM color name */
	    tmp_color_name[i] = tk;
	    break;
	case 16:	/* default for IBM colors */
	    if (!strcmp(tk, "white")) {
		tmp_ibm_fb = FB_WHITE;
	    } else if (!strcmp(tk, "black")) {
		tmp_ibm_fb = FB_BLACK;
	    } else {
		if (do_popup) {
		    popup_an_error("Invalid default color");
		} else {
		    xs_warning("Invalid default color");
		}
		goto failure;
	    }
	    break;
	case 17:	/* screen background */
	    tmp_colorbg_name = tk;
	    break;
	case 18:	/* select background */
	    tmp_selbg_name = tk;
	    break;
	case 19: case 20: case 21: case 22:	/* attribute colors */
	    tmp_field_fg[i-19] = atoi(tk);
	    if (tmp_field_fg[i-19] < 0 ||
		tmp_field_fg[i-19] > 0x0f) {
		if (do_popup) {
		    popup_an_error("Invalid %s resource, ignoring",
			    scheme_name);
		} else {
		    xs_warning("Invalid %s resource, ignoring", scheme_name);
		}
		goto failure;
	    }
	    tmp_field_fg[i-19] |= GC_NONDEFAULT;
	}
    }
    if (i < 23) {
	if (do_popup) {
	    popup_an_error("Insufficient data in %s resource",
		scheme_name);
	} else {
	    xs_warning("Insufficient data in %s resource",
		scheme_name);
	}
	goto failure;
    }

    /* Success: transfer to live variables. */
    for (i = 0; i < 16; i++) {
	XtFree(color_name[i]);
	color_name[i] = XtNewString(tmp_color_name[i]);
    }
    ibm_fb = tmp_ibm_fb;
    XtFree(xappres.colorbg_name);
    xappres.colorbg_name = XtNewString(tmp_colorbg_name);
    XtFree(xappres.selbg_name);
    xappres.selbg_name = XtNewString(tmp_selbg_name);
    for (i = 0; i < 4; i++) {
	field_fg[i] = tmp_field_fg[i];
    }

    /* Clean up and exit. */
    XtFree(scheme_name);
    XtFree(s0);
    return true;

failure:
    XtFree(scheme_name);
    XtFree(s0);
    return false;
}

/* Look up a GC, allocating it if necessary. */
static GC
get_gc(struct sstate *s, int color)
{
    int pixel_index;
    XGCValues xgcv;
    GC r;
    static bool in_gc_error = false;

    if (color & GC_NONDEFAULT) {
	color &= ~GC_NONDEFAULT;
    } else {
	color = (color & INVERT_MASK) | DEFAULT_PIXEL;
    }

    if ((r = s->gc[color]) != (GC)None) {
	return r;
    }

    /* Allocate the pixel. */
    pixel_index = PIXEL_INDEX(color);
    if (!cpx_done[pixel_index]) {
	if (!alloc_color(color_name[pixel_index], ibm_fb, &cpx[pixel_index])) {
	    if (!in_gc_error) {
		in_gc_error = true;
		popup_an_error("Cannot allocate colormap \"%s\" for 3279 "
			"color %d (%s), using \"%s\"",
			color_name[pixel_index],
			pixel_index,
			see_color((unsigned char)(pixel_index + 0xf0)),
			fb_name(ibm_fb));
		in_gc_error = false;
	    }
	}
	cpx_done[pixel_index] = true;
    }

    /* Allocate the GC. */
    xgcv.font = s->fid;
    if (!(color & INVERT_MASK)) {
	xgcv.foreground = cpx[pixel_index];
    } else {
	xgcv.foreground = colorbg_pixel;
    }
    r = XtGetGC(toplevel, GCForeground|GCFont, &xgcv);
    return s->gc[color] = r;
}

/* Look up a selection GC, allocating it if necessary. */
static GC
get_selgc(struct sstate *s, int color)
{
    XGCValues xgcv;
    GC r;

    if (color & GC_NONDEFAULT) {
	color = PIXEL_INDEX(color);
    } else {
	color = DEFAULT_PIXEL;
    }

    if ((r = s->selgc[color]) != (GC)None) {
	return r;
    }

    /* Allocate the pixel. */
    if (!cpx_done[color]) {
	if (!alloc_color(color_name[color], FB_WHITE, &cpx[color])) {
	    popup_an_error("Cannot allocate colormap \"%s\" for 3279 color "
		    "%d (%s), using \"white\"",
		    color_name[color], color,
		    see_color((unsigned char)(color + 0xf0)));
	    }
	cpx_done[color] = true;
    }

    /* Allocate the GC. */
    xgcv.font = s->fid;
    xgcv.foreground = cpx[color];
    return s->selgc[color] = XtGetGC(toplevel, GCForeground|GCFont, &xgcv);
}

/* External entry points for GC allocation. */

GC
screen_gc(int color)
{
    return get_gc(ss, color | GC_NONDEFAULT);
}

GC
screen_invgc(int color)
{
    return get_gc(ss, INVERT_COLOR(color | GC_NONDEFAULT));
}

/*
 * Preallocate a set of graphics contexts for a given color.
 *
 * This logic is used only in 3278 mode. In full color mode,
 * GCs are allocated dynamically by get_gc().
 */
static void
make_gc_set(struct sstate *s, int i, Pixel fg, Pixel bg)
{
    XGCValues xgcv;

    if (s->gc[i] != (GC)None) {
	XtReleaseGC(toplevel, s->gc[i]);
    }
    xgcv.foreground = fg;
    xgcv.font = s->fid;
    s->gc[i] = XtGetGC(toplevel, GCForeground|GCFont, &xgcv);

    if (s->gc[NGCS + i] != (GC)None) {
	XtReleaseGC(toplevel, s->gc[NGCS + i]);
    }
    xgcv.foreground = bg;
    s->gc[NGCS + i] = XtGetGC(toplevel, GCForeground|GCFont, &xgcv);

    if (!appres.interactive.mono) {
	if (s->selgc[i] != (GC)None) {
	    XtReleaseGC(toplevel, s->selgc[i]);
	}
	xgcv.foreground = fg;
	s->selgc[i] = XtGetGC(toplevel, GCForeground|GCFont, &xgcv);
    }
}

/*
 * Convert an attribute to a foreground color index.
 */
static int
fa_fg(unsigned char fa)
{
#   define DEFCOLOR_MAP(f) \
		((((f) & FA_PROTECT) >> 4) | (((f) & FA_INT_HIGH_SEL) >> 3))

    if (mode3279) {
	/*
	 * Color indices are the low-order 4 bits of a 3279 color
	 * identifier (0 through 15)
	 */
	if (appres.modified_sel && FA_IS_MODIFIED(fa)) {
	    return GC_NONDEFAULT | (xappres.modified_sel_color & 0xf);
	} else if (xappres.visual_select &&
		 FA_IS_SELECTABLE(fa) &&
		 !FA_IS_INTENSE(fa)) {
	    return GC_NONDEFAULT | (xappres.visual_select_color & 0xf);
	} else {
	    return field_fg[DEFCOLOR_MAP(fa)];
	}
    } else {
	/*
	 * Color indices are the intensity bits (0 through 2)
	 */
	if (FA_IS_ZERO(fa) || (appres.modified_sel && FA_IS_MODIFIED(fa))) {
	    return GC_NONDEFAULT | FA_INT_NORM_SEL;
	} else {
	    return GC_NONDEFAULT | (fa & 0x0c);
	}
    }
}


/*
 * Event handlers for toplevel FocusIn, FocusOut, KeymapNotify and
 * PropertyChanged events.
 */

static bool toplevel_focused = false;
static bool keypad_entered = false;

void
PA_Focus_xaction(Widget w _is_unused, XEvent *event, String *params _is_unused,
	Cardinal *num_params _is_unused)
{
    XFocusChangeEvent *fe = (XFocusChangeEvent *)event;

    xaction_debug(PA_Focus_xaction, event, params, num_params);
    switch (fe->type) {
    case FocusIn:
	if (fe->detail != NotifyPointer) {
	    toplevel_focused = true;
	    screen_focus(true);
	}
	break;
    case FocusOut:
	toplevel_focused = false;
	if (!toplevel_focused && !keypad_entered) {
	    screen_focus(false);
	}
	break;
    }

    /* Implement the -maximize and -fullscreen command-line options. */
    {
	static bool first = true;

	if (first) {
	    first = false;
	    if (xappres.fullscreen) {
		send_wmgr(AnWindowState, a_net_wm_state, NWS_ADD, a_net_wm_state_fullscreen, 0);
	    } else if (xappres.maximize) {
		send_wmgr(AnWindowState, a_net_wm_state, NWS_ADD, a_net_wm_state_maximized_horz, a_net_wm_state_maximized_vert);
	    }
	    fullmax_done = true;
	}
    }
}

void
PA_EnterLeave_xaction(Widget w _is_unused, XEvent *event _is_unused,
	String *params _is_unused, Cardinal *num_params _is_unused)
{
    XCrossingEvent *ce = (XCrossingEvent *)event;

    xaction_debug(PA_EnterLeave_xaction, event, params, num_params);
    switch (ce->type) {
    case EnterNotify:
	keypad_entered = true;
	screen_focus(true);
	break;
    case LeaveNotify:
	keypad_entered = false;
	if (!toplevel_focused && !keypad_entered) {
	    screen_focus(false);
	}
	break;
    }
}

void
PA_StateChanged_xaction(Widget w _is_unused, XEvent *event, String *params,
	Cardinal *num_params)
{
    xaction_debug(PA_StateChanged_xaction, event, params, num_params);
    query_window_state();
}

/**
 * @brief Handle Shift events: when the state of Shift, Alt, Meta or CapsLock changes.
 *
 * @param[in] event_state	Mask of shift state
 * @param[in] override		If true, ignore in_focus
 */
void
shift_event(int event_state, bool override)
{
    if (!override && !in_focus) {
	/* Ignore shift state changes when we don't have focus. */
	vctrace(TC_UI, "deferring a shift transition to 0x%x\n", event_state);
	suppressed_shift.valid = true;
	suppressed_shift.mask = event_state;
	return;
    }

    bool shifted_now = (event_state & (ShiftKeyDown | MetaKeyDown | AltKeyDown | CapsLock)) != 0;

    if (event_state != current_shift_mask) {
	current_shift_mask = event_state;
	status_shift_mode(event_state);
	if (shifted != shifted_now) {
	    shifted = shifted_now;
	    keypad_shift();
	}
    }
}

/*
 * Handle the mouse entering and leaving the window.
 */
static void
screen_focus(bool in)
{
    /*
     * Update the input context focus.
     */
    if (ic != NULL) {
	if (in) {
	    XSetICFocus(ic);
	} else {
	    XUnsetICFocus(ic);
	}
    }

    /*
     * Cancel any pending cursor blink.  If we just came into focus and
     * have a blinking cursor, we will start a fresh blink cycle below, so
     * the filled-in cursor is visible for a full turn.
     */
    cancel_blink();

    /*
     * If the cursor is disabled, simply change internal state.
     */
    if (!CONNECTED) {
	in_focus = in;
    } else {

	/*
	 * Change the appearance of the cursor.  Make it hollow out or fill in
	 * instantly, even if it was blinked off originally.
	 */
	cursor_off("focus", true, NULL);
	in_focus = in;
	cursor_on("focus");

	/*
	 * Slight kludge: If the crosshair cursor is enabled, redraw the whole
	 * screen, to draw or erase it.
	 */
	if (toggled(CROSSHAIR)) {
	    screen_changed = true;
	    first_changed = 0;
	    last_changed = ROWS*COLS;
	    screen_disp(false);
	}

	/*
	 * If we just came into focus and we're supposed to have a blinking
	 * cursor, schedule a blink.
	 */
	if (in_focus && toggled(CURSOR_BLINK)) {
	    schedule_cursor_blink();
	}
    }

    /*
     * If we just came into focus, process suppressed shift transitions.
     * If we just came out of focus, fake a no-shift state.
     */
    if (in) {
	if (suppressed_shift.valid) {
	    vctrace(TC_UI, "screen_focus: processing deferred shift 0x%x\n", suppressed_shift.mask);
	    shift_event(suppressed_shift.mask, false);
	    suppressed_shift.valid = false;
	}
    } else {
	if (current_shift_mask != 0) {
	    suppressed_shift.valid = true;
	    suppressed_shift.mask = current_shift_mask;
	    vctrace(TC_UI, "screen_focus: faking a 0x0 shift\n");
	    shift_event(0, true);
	}
    }
}

/*
 * Change fonts.
 */
static bool
SetFont_action(ia_t ia, unsigned argc, const char **argv)
{
    action_debug(AnSetFont, ia, argc, argv);
    if (check_argc(AnSetFont, argc, 1, 1) < 0) {
	return false;
    }

    screen_newfont(argv[0], true, false);
    return true;
}

/*
 * Split an emulatorFontList resource entry, which looks like:
 *  [menu-name:] [#noauto] [#resize] font-name
 * Modifies the input string.
 */
static void
split_font_list_entry(char *entry, char **menu_name, bool *noauto,
	bool *resize, char **font_name)
{
    char *colon;
    char *s;
    bool any = false;

    if (menu_name != NULL) {
	*menu_name = NULL;
    }
    if (noauto != NULL) {
	*noauto = false;
    }
    if (resize != NULL) {
	*resize = false;
    }

    colon = strchr(entry, ':');
    if (colon != NULL) {
	if (menu_name != NULL) {
	    *menu_name = entry;
	}
	*colon = '\0';
	s = colon + 1;
    } else {
	s = entry;
    }

    do {
	any = false;
	while (isspace((unsigned char)*s)) {
	    s++;
	}
	if (!strncmp(s, "#noauto", 7) && (!s[7] || isspace((unsigned char)s[7]))) {
	    if (noauto != NULL) {
		*noauto = true;
	    }
	    s += 7;
	    any = true;
	} else if (!strncmp(s, "#resize", 7) && (!s[7] || isspace((unsigned char)s[7]))) {
	    if (resize != NULL) {
		*resize = true;
	    }
	    s += 7;
	    any = true;
	}
    } while (any);

    *font_name = s;
}

/* Test for a charset present in a comma-separated list of charsets. */
static bool
find_charset(const char *needle, const char *haystack)
{
    char *hcopy = NewString(haystack);
    char *str = hcopy;
    char *strand;
    bool found = false;

    while ((strand = strtok(str, ",")) != NULL) {
	if ((found = !strcasecmp(needle, strand))) {
	    break;
	}
	str = NULL;
    }
    Free(hcopy);
    return found;
}

/* Test for charsets present in an SBCS+DBCS charset list. */
static bool
charsets_present(const char *sbcs, const char *dbcs, const char *list)
{
    const char *plus = strchr(list, '+');
    bool is_dbcs = plus != NULL;

    if (sbcs == NULL || (dbcs == NULL && is_dbcs)) {
	/* Missing one or the other. */
	return false;
    }

    if (is_dbcs) {
	char *list_copy;
	bool found;

	if (!find_charset(dbcs, plus + 1)) {
	    return false;
	}
	list_copy = NewString(list);
	*(list_copy + (plus - list)) = '\0';
	found = find_charset(sbcs, list_copy);
	Free(list_copy);
	return found;
    }

    return find_charset(sbcs, list);
}

/*
 * Load a font with a display character set required by a charset.
 * Returns true for success, false for failure.
 * If it succeeds, the caller is responsible for calling:
 *	screen_reinit(FONT_CHANGE)
 */
bool
screen_new_display_charsets(const char *realname)
{
    char *rl;
    char *s0, *s;
    char *chosen_fontname = NULL;
    char *lff;
    bool font_found = false;
    const char *display_charsets;
    const char *dbcs_display_charsets;

    if (realname == NULL) {
	/* Handle the default. */
	display_charsets = default_display_charset;
    } else {
	/* Look up the display character set(s). */
	display_charsets = lookup_display_charset(realname);
	assert(display_charsets != NULL);
	dbcs_display_charsets = lookup_display_charset_dbcs(realname);
	if (dbcs_display_charsets != NULL) {
	    display_charsets = txAsprintf("%s+%s", display_charsets,
		    dbcs_display_charsets);
	}
    }

    bool scale_switching = (scale.efontname != NULL) && scale.efontname[0] && scale.switching;

    /*
     * If the emulator font already implements one of those charsets, we're
     * done.
     */
    if (!scale_switching && charsets_present(efont_charset, efont_charset_dbcs, display_charsets)) {
	goto done;
    }

    /*
     * If there is a scaled font, but we haven't tried it yet, see if it
     * implements the right charset.
     *
     * If the specified efont is '3270', treat it like a family.
     */
    bool scale_override_3270 = xappres.efontname != NULL && !strcmp(xappres.efontname, "3270") &&
	scale.efontname != NULL && !strncmp(scale.efontname, "3270", 4);
    if ((efontname == NULL && (scale_override_3270 || (xappres.efontname == NULL && scale.efontname != NULL)))
	    || scale_switching) {
	lff = load_fixed_font(scale.efontname, display_charsets);
	if (lff != NULL) {
	    Free(lff);
	} else {
	    chosen_fontname = scale.efontname;
	    if (scale_switching) {
		efont_changed = true;
	    }
	}
    }

    /*
     * If the user chose an emulator font, but we haven't tried it yet,
     * see if it implements the right charset.
     */
    if (chosen_fontname == NULL && efontname == NULL && xappres.efontname != NULL) {
	lff = load_fixed_font(xappres.efontname, display_charsets);
	if (lff != NULL) {
	    if (strcmp(xappres.efontname, "3270")) {
		popup_an_error("%s", lff);
	    }
	    Free(lff);
	} else {
	    chosen_fontname = xappres.efontname;
	}
    }

    /*
     * Otherwise, try to get a font from the resize lists.
     */
    if (chosen_fontname == NULL) {
	rl = get_fresource("%s.%s", ResEmulatorFontList, display_charsets);
	if (rl != NULL) {
	    s0 = s = NewString(rl);
	    while (!font_found && split_lresource(&s, &chosen_fontname) == 1) {
		bool noauto = false;
		char *fn = NULL;

		split_font_list_entry(chosen_fontname, NULL, &noauto, NULL, &fn);
		if (noauto || !*fn) {
		    continue;
		}

		lff = load_fixed_font(fn, display_charsets);
		if (lff != NULL) {
		    Free(lff);
		} else {
		    font_found = true;
		}
	    }
	    Free(s0);
	}

	if (!font_found &&
	    (!strcasecmp(display_charsets, default_display_charset) ||
	     !strcasecmp(display_charsets, "iso8859-1") ||
	     !strcasecmp(display_charsets, "iso10646-1"))) {
	    /* Try "fixed-medium-r-normal", which is scalable, and then "fixed". */
	    if ((lff = load_fixed_font("!fixed-medium-r-normal", display_charsets)) == NULL) {
		font_found = true;
	    } else if ((lff = load_fixed_font("!fixed", display_charsets)) == NULL) {
		font_found = true;
	    } else {
		/* Fatal. */
		xs_error("%s", lff);
		Free(lff);
		/*NOTREACHED*/
		return false;
	    }
	}

	if (!font_found) {
	    char *cs_dup;
	    char *cs;
	    char *buf;
	    char *lasts = NULL;

	    if (strchr(display_charsets, '+') != NULL) {
		/*
		 * Despite what the code below appears to be
		 * able to do, we don't know how to search for a
		 * DBCS font.  Bail here.
		 */
		return false;
	    }

	    buf = cs_dup = NewString(display_charsets);
	    while (!font_found &&
		   (cs = strtok_r(buf, ",", &lasts)) != NULL) {
		char *part1 = NULL, *part2 = NULL;
		int n_parts = 1;

		buf = NULL;
		n_parts = split_dbcs_resource(cs, '+', &part1, &part2);

		if (n_parts == 1 && !strncasecmp(cs, "3270cg", 6)) {
		    free(part1);
		    continue;
		}

		lff = load_fixed_font(NULL, cs);
		if (lff != NULL) {
		    Free(lff);
		} else {
		    font_found = true;
		}
		if (part1 != NULL) {
		    Free(part1);
		}
		if (part2 != NULL) {
		    Free(part2);
		}
	    }
	    Free(cs_dup);
	}

	if (!font_found) {
	    char *xs = expand_cslist(display_charsets);

	    popup_an_error("No %s fonts found", xs);
	    Free(xs);
	    return false;
	}
    }
    allow_resize = xappres.allow_resize;

done:
    /* Set the appropriate global. */
    Replace(required_display_charsets, display_charsets? NewString(display_charsets): NULL);
    init_fonts_from_resources(required_display_charsets);

    return true;
}

void
screen_newfont(const char *fontnames, bool do_popup, bool is_cs)
{
    char *lff;

    /* Do nothing, successfully. */
    if (!is_cs && efontname && !strcasecmp(fontnames, efontname)) {
	return;
    }

    if (!screen_safe_to_reconfigure()) {
	vctrace(TC_UI, "screen_newfont: not safe to reconfigure, suppressing\n");
	return;
    }

    /* Try the new one. */
    if ((lff = load_fixed_font(fontnames, required_display_charsets)) != NULL) {
	if (do_popup) {
	    popup_an_error("%s", lff);
	}
	Free(lff);
	return;
    }

    screen_reinit(FONT_CHANGE);
    efont_changed = true;
}

/*
 * Expand a character set list into English.
 */
static char *
expand_cslist(const char *s)
{
    int commas = 0;
    const char *t;
    const char *comma;
    char *r;

    /* Count the commas. */
    for (t = s; (comma = strchr(t, ',')) != NULL; t = comma + 1) {
	commas++;
    }

    /* If there aren't any, there isn't any work to do. */
    if (!commas) {
	return NewString(s);
    }

    /* Allocate enough space for "a, b, c or d". */
    r = Malloc(strlen(s) + (commas * 2) + 2 + 1);
    *r = '\0';

    /* Copy and expand. */
    for (t = s; (comma = strchr(t, ',')) != NULL; t = comma + 1) {
	int wl = comma - t;

	if (*r) {
	    strcat(r, ", ");
	}
	strncat(r, t, wl);
    }
    return strcat(strcat(r, " or "), t);
}

/*
 * Load and query a font.
 * Returns NULL (okay) or an error message.
 */
static char *
load_fixed_font(const char *names, const char *reqd_display_charsets)
{
    int num_names = 1, num_cs = 1;
    char *name1 = NULL, *name2 = NULL;
    char *charset1 = NULL, *charset2 = NULL;
    char *r;

#if defined(DEBUG_FONTPICK) /*[*/
    fprintf(stderr, "load_fixed_font(\"%s", \"%s\")\n",
	    names? names: "*", reqd_display_charsets);
#endif /*]*/

    /* Split out the names and character sets. */
    if (names) {
	num_names = split_dbcs_resource(names, '+', &name1, &name2);
    }
    num_cs = split_dbcs_resource(reqd_display_charsets, '+', &charset1,
	    &charset2);
    if (!names) {
	num_names = num_cs;
    }
    if (num_names == 1 && num_cs >= 2) {
	Free(name1);
	Free(name2);
	Free(charset1);
	Free(charset2);
	return NewString("Must specify two font names (SBCS+DBCS)");
    }
    if (num_names == 2 && num_cs < 2) {
	Free(name2);
	name2 = NULL;
    }

    /* If there's a DBCS font, load that first. */
    if (name2 != NULL) {
	/* Load the second font. */
	r = lff_single(name2, charset2, true);
	if (r != NULL) {
	    Free(name1);
	    Free(charset1);
	    return r;
	}
    } else {
	dbcs_font.font_struct = NULL;
	dbcs_font.font = None;
	dbcs = false;
    }

    /* Load the SBCS font. */
    r = lff_single(name1, charset1, false);

    /* Free the split-out names and return the final result. */
    Free(name1);
    Free(name2);
    Free(charset1);
    Free(charset2);
    return r;
}

static bool
charset_in_reqd(const char *charset, const char *reqd)
{
    char *r = NewString(reqd);
    char *str = r;
    char *tok;
    bool rv = false;

    while ((tok = strtok(str, ",")) != NULL) {
	str = NULL;
	if (!strcasecmp(charset, tok)) {
	    rv = true;
	    break;
	}
    }
    Free(r);
    return rv;
}

/**
 * @brief Rank a partial-selector candidate's character set.
 *
 * @param[in] charset	Candidate character set
 * @param[in] reqd	Required display character set list
 *
 * @return -1 if incompatible, otherwise a lower-is-better rank
 */
static int
partial_charset_rank(const char *charset, const char *reqd)
{
    if (!strcasecmp(charset, "iso10646-1") &&
	    (charset_in_reqd(charset, reqd) ||
	     charset_in_reqd("iso8859-1", reqd))) {
	return 0;
    }
    if (!charset_in_reqd(charset, reqd)) {
	return -1;
    }
    return !strcasecmp(charset, "iso8859-1")? 1: 2;
}

/**
 * @brief Determine whether an XLFD matches one partial-selector form.
 *
 * @param[in] font_name		Candidate XLFD
 * @param[in] fields		Selector fragments
 * @param[in] nfields		Number of selector fragments
 * @param[in] has_foundry	true if the first fragment denotes the foundry
 *
 * @return true if the candidate matches the selector and required defaults
 */
static bool
partial_efont_match(const char *font_name, char **fields, unsigned nfields,
	bool has_foundry)
{
    split_t res;
    unsigned first = has_foundry? 1: 2;
    unsigned i;

    if (split_name(font_name, res) != XLFD_NUM_FIELDS) {
	return false;
    }
    for (i = 0; i < nfields; i++) {
	if (strcasecmp(res[first + i], fields[i])) {
	    return false;
	}
    }
    if ((XLFD_WEIGHT - first >= nfields && strcasecmp(res[XLFD_WEIGHT], "medium")) ||
	    (XLFD_SLANT - first >= nfields && strcasecmp(res[XLFD_SLANT], "r")) ||
	    (XLFD_SETWIDTH - first >= nfields && strcasecmp(res[XLFD_SETWIDTH], "normal"))) {
	return false;
    }
    return !strcasecmp(res[XLFD_SPACING], "m") || !strcasecmp(res[XLFD_SPACING], "c");
}

/**
 * @brief Construct a scalable XLFD for a target pixel height.
 *
 * @param[in] font_name		Source XLFD
 * @param[in] pixel_size	Desired pixel height
 *
 * @return Allocated XLFD pattern
 */
static const char *
scaled_efont_name(const char *font_name, unsigned pixel_size)
{
    split_t res;
    varbuf_t r;
    const char *dash = "";
    int i;

    split_name(font_name, res);
    vb_init(&r);
    for (i = 0; i < XLFD_NUM_FIELDS; i++) {
	if (i == XLFD_PIXELSIZE) {
	    vb_appendf(&r, "%s%u", dash, pixel_size);
	} else if (i == XLFD_POINTSIZE || i == XLFD_RESX || i == XLFD_RESY || i == XLFD_AVGWIDTH) {
	    vb_appendf(&r, "%s*", dash);
	} else {
	    vb_appendf(&r, "%s%s", dash, res[i]);
	}
	dash = "-";
    }
    return txdFree(vb_consume(&r));
}

/**
 * @brief Find the best partial-selector candidate for one selector form.
 *
 * @param[in] fields			Selector fragments
 * @param[in] nfields			Number of selector fragments
 * @param[in] has_foundry		True if the first fragment denotes the foundry
 * @param[in] reqd_display_charset	Required display character set list
 *
 * @return Selected font name, or NULL if none matches
 */
static const char *
find_partial_efont_pass(char **fields, unsigned nfields, bool has_foundry, const char *reqd_display_charset)
{
    const char *best_scalable = NULL;
    const char *best_enumerated = NULL;
    int scalable_rank = 0;
    int enumerated_rank = 0;
    int enumerated_size = -1;
    dfc_t *d;

    for (d = dfc; d != NULL; d = d->next) {
	int charset_rank;
	int pixel_size;
	bool scalable;

	if (!partial_efont_match(d->name, fields, nfields, has_foundry) || d->split_count != XLFD_NUM_FIELDS) {
	    continue;
	}
	charset_rank = partial_charset_rank(d->charset, reqd_display_charset);
	if (charset_rank < 0) {
	    continue;
	}
	scalable = !strcmp(d->split[XLFD_PIXELSIZE], "0") &&
		   !strcmp(d->split[XLFD_POINTSIZE], "0") &&
		   !strcmp(d->split[XLFD_AVGWIDTH], "0");
	if (scalable) {
	    if (best_scalable == NULL || charset_rank < scalable_rank) {
		best_scalable = d->name;
		scalable_rank = charset_rank;
	    }
	    continue;
	}
	pixel_size = atoi(d->split[XLFD_PIXELSIZE]);
	if (pixel_size <= (int)scale.font_height &&
		(best_enumerated == NULL || charset_rank < enumerated_rank ||
		 (charset_rank == enumerated_rank &&
		  pixel_size > enumerated_size))) {
	    best_enumerated = d->name;
	    enumerated_size = pixel_size;
	    enumerated_rank = charset_rank;
	}
    }
    if (best_scalable != NULL) {
	return scaled_efont_name(best_scalable, scale.font_height);
    }
    return best_enumerated;
}

/**
 * @brief Resolve a partial SBCS font selector.
 *
 * @param[in] selector			Partial selector
 * @param[in] reqd_display_charset	Required display character set list
 *
 * @return Selected font name, or NULL if none matches
 */
static const char *
find_partial_efont(const char *selector, const char *reqd_display_charset)
{
    char *copy = NewString(selector);
    char *fields[5];
    char *s = copy;
    char *field;
    char *lasts = NULL;
    unsigned nfields = 0;
    const char *result = NULL;

    while ((field = strtok_r(s, "-", &lasts)) != NULL) {
	s = NULL;
	if (!*field || nfields == array_count(fields)) {
	    Free(copy);
	    return NULL;
	}
	fields[nfields++] = field;
    }
    if (!nfields) {
	Free(copy);
	return NULL;
    }
    if (nfields <= 4) {
	result = find_partial_efont_pass(fields, nfields, false,
		reqd_display_charset);
    }
    if (result == NULL && nfields > 1) {
	result = find_partial_efont_pass(fields, nfields, true,
		reqd_display_charset);
    }
    Free(copy);
    return result;
}

/*
 * Load and query one font.
 * Returns NULL (okay) or an error message.
 */
static char *
lff_single(const char *name, const char *reqd_display_charset, bool is_dbcs)
{
    XFontStruct *g;
    const char *best = NULL;
    const char *partial = NULL;

    vctrace(TC_UI, "lff_single: name %s, cs %s, %s\n",
	    name? name: "(wild)",
	    reqd_display_charset, is_dbcs? "dbcs": "sbcs");

    if (name && *name == '!') {
	name++;
    }

    if (name) {
	char **names;
	int count;
	XFontStruct *f;
	unsigned long svalue;
	char *spacing, *family_name, *font_encoding, *fe, *charset;

	/* Check the character set */
	names = XListFontsWithInfo(display, name, 1, &count, &f);
	if (names == NULL) {
	    if (is_dbcs || (partial = find_partial_efont(name,
		    reqd_display_charset)) == NULL) {
		return Asprintf("Font %s:\nno matching font or font family found",
			scatv(name));
	    }
	    best = partial;
	    goto load;
	}
	if (XGetFontProperty(f, a_spacing, &svalue)) {
	    spacing = XGetAtomName(display, svalue);
	    txdFree(spacing);
	} else {
	    XFreeFontInfo(names, f, count);
	    return Asprintf("Font %s\nhas no spacing property", scatv(name));
	}
	if (strcasecmp(spacing, "c") && strcasecmp(spacing, "m")) {
	    XFreeFontInfo(names, f, count);
	    return Asprintf("Font %s\nhas invalid spacing property '%s'",
		    scatv(name), spacing);
	}
	if (XGetFontProperty(f, a_registry, &svalue)) {
	    family_name = XGetAtomName(display, svalue);
	} else {
	    XFreeFontInfo(names, f, count);
	    return Asprintf("Font %s\nhas no registry property", scatv(name));
	}
	if (XGetFontProperty(f, a_encoding, &svalue)) {
	    font_encoding = XGetAtomName(display, svalue);
	} else {
	    XFreeFontInfo(names, f, count);
	    return Asprintf("Font %s\nhas no encoding property", scatv(name));
	}
	if (font_encoding[0] == '-') {
	    fe = font_encoding + 1;
	} else {
	    fe = font_encoding;
	}
	XFreeFontInfo(names, f, count);
	charset = Asprintf("%s-%s", family_name, fe);
	Free(family_name);
	Free(font_encoding);
	if (!charset_in_reqd(charset, reqd_display_charset)) {
	    char *r = Asprintf("Font %s\nimplements %s, not %s\n", scatv(name),
		    charset, reqd_display_charset);

	    Free(charset);
	    return r;
	}
	Free(charset);

	best = name;
    } else {
	void *cookie;
	dfc_t *d;
	int best_pixel_size = 0;
	char *best_weight = NULL;

	cookie = NULL;
	while (dfc_search_family(reqd_display_charset, &d, &cookie)) {
	    if (best == NULL ||
		(labs(d->points - scale.font_height) <
		 labs(best_pixel_size - scale.font_height)) ||
		(best_weight == NULL ||
		 (!strcasecmp(best_weight, "bold") &&
		  strcasecmp(d->weight, "bold")))) {
		best = d->name;
		best_weight = d->weight;
		best_pixel_size = d->points;
	    }
	}
	if (best == NULL) {
	    return Asprintf("No %s fonts found", reqd_display_charset);
	}
    }

load:
    g = XLoadQueryFont(display, best);
    if (g == NULL) {
	return Asprintf("Font %s could not be loaded", scatv(best));
    }
    set_font_globals(g, best, best, g->fid, is_dbcs);
    return NULL;
}

/*
 * Figure out what sort of registry and encoding we want.
 */
char *
display_charset(void)
{
    return (required_display_charsets != NULL)? required_display_charsets:
					        default_display_charset;
}

/*
 * Set globals based on font name and info
 */
static void
set_font_globals(XFontStruct *f, const char *ef, const char *fef, Font ff,
	bool is_dbcs)
{
    unsigned long svalue;
    unsigned i;
    char *family_name = NULL;
    char *font_encoding = NULL;
    char *fe = NULL;
    char *font_charset = NULL;
    unsigned long pixel_size = 0;
    char *full_font = NULL;

    if (XGetFontProperty(f, a_registry, &svalue)) {
	family_name = XGetAtomName(display, svalue);
    }
    if (family_name == NULL) {
	Error("Cannot get font family_name");
    }
    if (XGetFontProperty(f, a_encoding, &svalue)) {
	font_encoding = XGetAtomName(display, svalue);
    }
    if (font_encoding == NULL) {
	Error("Cannot get font encoding");
    }
    if (font_encoding[0] == '-') {
	fe = font_encoding + 1;
    } else {
	fe = font_encoding;
    }
    if (XGetFontProperty(f, a_pixel_size, &svalue)) {
	pixel_size = svalue;
    }
    if (XGetFontProperty(f, a_font, &svalue)) {
	full_font = XGetAtomName(display, svalue);
    }

    font_charset = Asprintf("%s-%s", family_name, fe);
    Free(font_encoding);

    if (is_dbcs) {
	/* Hack. */
	dbcs_font.font_struct = f;
	dbcs_font.font = f->fid;
	dbcs_font.unicode = !strcasecmp(family_name, "iso10646");
	dbcs_font.ascent = f->max_bounds.ascent;
	dbcs_font.descent = f->max_bounds.descent;
	dbcs_font.char_width = fCHAR_WIDTH(f);
	dbcs_font.char_height = dbcs_font.ascent + dbcs_font.descent;
	dbcs_font.d16_ix = display16_init(font_charset);
	dbcs = true;
	Replace(full_efontname_dbcs, XtNewString(fef));
	Replace(efont_charset_dbcs, font_charset);

	Free(family_name);
	return;
    }

    Replace(efontname, XtNewString(ef));
    Replace(full_efontname, XtNewString(full_font? full_font: fef));
    if (full_font != NULL) {
	XFree(full_font);
    }
    Replace(efont_charset, font_charset);
    check_scalable_and_variants(full_efontname, &efont_is_scalable, &efont_has_variants);
    if (efont_is_scalable) {
	vctrace(TC_UI, "set_font_globals: font %s is scalable\n", ef);
    } else if (efont_has_variants) {
	vctrace(TC_UI, "set_font_globals: font %s has size variants\n", ef);
    } else {
	vctrace(TC_UI, "set_font_globals: font %s cannot be resized\n", ef);
    }
    efont_scale_size = (efont_is_scalable || efont_has_variants)? pixel_size: 0;

    /* Set the dimensions. */
    nss.char_width  = fCHAR_WIDTH(f);
    nss.char_height = fCHAR_HEIGHT(f);
    nss.fid = ff;
    if (nss.font != NULL) {
	XFreeFontInfo(NULL, nss.font, 1);
    }
    nss.font = f;
    nss.ascent = f->ascent;
    nss.descent = f->descent;

    /* Figure out if this is a 3270 font, or a standard X font. */
    if (XGetFontProperty(f, XA_FAMILY_NAME, &svalue)) {
	nss.standard_font = (Atom) svalue != a_3270;
    } else if (!strncmp(efontname, "3270", 4)) {
	nss.standard_font = false;
    } else {
	nss.standard_font = true;
    }

    /* Set other globals. */
    if (nss.standard_font) {
	nss.extended_3270font = false;
	nss.full_apl_font = false;
	nss.font_8bit = efont_matches;
	nss.font_16bit = (f->max_byte1 > 0);
	nss.d8_ix = display8_init(nss.font_8bit? font_charset: "ascii-7");
    } else {
#if defined(BROKEN_MACH32)
	nss.extended_3270font = false;
#else
	nss.extended_3270font = f->max_byte1 > 0 || f->max_char_or_byte2 > 255;
#endif
	nss.full_apl_font = !strcmp(ef, "3270"); /* hack! */
	nss.font_8bit = false;
	nss.font_16bit = false;
	nss.d8_ix = display8_init(font_charset);
    }
    nss.unicode_font = !strcasecmp(family_name, "iso10646");
    Free(family_name);

    /* See if this font has any unusually-shaped characters. */
    INIT_ODD(nss.odd_width);
    INIT_ODD(nss.odd_lbearing);
    nss.funky_font = false;
    if (!nss.extended_3270font && f->per_char != NULL) {
	for (i = 0; i < 256; i++) {
	    if (PER_CHAR(f, i).width == 0 &&
		(PER_CHAR(f, i).rbearing |
		 PER_CHAR(f, i).lbearing |
		 PER_CHAR(f, i).ascent |
		 PER_CHAR(f, i).descent) == 0) {
		/* Missing character. */
		continue;
	    }

	    if (PER_CHAR(f, i).width != f->max_bounds.width) {
		SET_ODD(nss.odd_width, i);
		nss.funky_font = true;
	    }
	    if (PER_CHAR(f, i).lbearing < 0) {
		SET_ODD(nss.odd_lbearing, i);
		nss.funky_font = true;
	    }
	}
    }

    /*
     * If we've changed the rules for resizing, let the window manager
     * know.
     */
    if (container != NULL) {
	vctrace(TC_UI, "set_font_globals(\"%s\")\n", ef);
    }
}

/*
 * Font initialization.
 */
void
font_init(void)
{
}

/*
 * Change models, from the menu.
 */
void
screen_remodel(int mn, int ovc, int ovr)
{
    if (CONNECTED || (model_num == mn && ovc == ov_cols && ovr == ov_rows)) {
	return;
    }
    if (!screen_safe_to_reconfigure()) {
	return;
    }

    model_changed = true;
    if (ov_cols != ovc || ov_rows != ovr) {
	oversize_changed = true;
    }
    set_cols_rows(mn, ovc, ovr);
    screen_reinit(MODEL_CHANGE);

    /* Redo the terminal type. */
    net_set_default_termtype();
}

/*
 * Change models, from a script.
 */
void
screen_change_model(int mn, int ovc, int ovr)
{
    model_changed = true;
    oversize_changed = true;
    screen_reinit(MODEL_CHANGE);
    screen_m3279(mode3279);
}

/*
 * Change emulation modes.
 */
void
screen_extended(bool extended _is_unused)
{
    set_cols_rows(model_num, ov_cols, ov_rows);
    model_changed = true;
}

/**
 * @brief Verifies that it is safe to change the screen dimensions
 *
 * @returns true if it is safe
 */
bool
model_can_change(void)
{
    return screen_safe_to_reconfigure();
}

/**
 * @brief Verifies that it is safe to change the host code page
 *
 * @returns true if it is safe
 */
bool
codepage_can_change(void)
{
    return screen_safe_to_reconfigure();
}

void
screen_m3279(bool m3279 _is_unused)
{
    if (!appres.interactive.mono) {
	destroy_pixels();
	screen_reinit(COLOR_CHANGE);
	set_cols_rows(model_num, ov_cols, ov_rows);
	model_changed = true;
    }
}

/*
 * Change color schemes.  Alas, this is destructive if it fails.
 */
void
screen_newscheme(char *s)
{
    bool xferred;

    if (!mode3279) {
	return;
    }

    destroy_pixels();
    xferred = xfer_color_scheme(s, true);
    if (xferred) {
	xappres.color_scheme = s;
    }
    screen_reinit(COLOR_CHANGE);
    scheme_changed = true;
}

/*
 * Change host code pages.
 */
void
screen_newcodepage(const char *cpname)
{
    if (!screen_safe_to_reconfigure()) {
	vctrace(TC_UI, "screen_newcodepage: not safe to reconfigure, suppressing\n");
	return;
    }

    char *prev_codepage = NewString(get_codepage_name());

    switch (codepage_init(cpname)) {
    case CS_OKAY:
	/* Success. */
	st_changed(ST_CODEPAGE, true);
	if (strcmp(get_codepage_name(), prev_codepage)) {
	    codepage_changed = true;
	}
	break;
    case CS_NOTFOUND:
	popup_an_error("Cannot find definition of host code page '%s'", scatv(cpname));
	break;
    case CS_BAD:
	popup_an_error("Invalid code page definition for '%s'", scatv(cpname));
	break;
    case CS_PREREQ:
	popup_an_error("No fonts for host code page '%s'", scatv(cpname));
	break;
    case CS_ILLEGAL:
	/* Error already popped up. */
	break;
    }

    Free(prev_codepage);
}

/*
 * Visual or not-so-visual bell
 */
void
ring_bell(void)
{
    /* Ring the real display's bell. */
    if (!appres.interactive.visual_bell) {
	XBell(display, xappres.bell_volume);
    }

    /* If we're iconic, invert the icon and return. */
    if (!xappres.active_icon) {
	query_window_state();
	if (iconic) {
	    invert_icon(true);
	    return;
	}
    }

    if (appres.interactive.visual_bell) {
	flash_screen();
    }
}

/*
 * Window deletion
 */
void
PA_WMProtocols_xaction(Widget w, XEvent *event, String *params,
	Cardinal *num_params)
{
    XClientMessageEvent *cme = (XClientMessageEvent *)event;

    xaction_debug(PA_WMProtocols_xaction, event, params, num_params);
    if ((Atom)cme->data.l[0] == a_delete_me) {
	if (w == toplevel) {
	    x3270_exit(0);
	} else {
	    XtPopdown(w);
	}
    }
}

/* Initialize the icon. */
void
icon_init(void)
{
    x3270_icon = XCreateBitmapFromData(display, root_window,
	    (char *)x3270_bits, x3270_width, x3270_height);

    if (xappres.active_icon) {
	Dimension iw, ih;

	aicon_font_init();
	aicon_size(&iw, &ih);
	icon_shell =  XtVaAppCreateShell(
		"x3270icon",
		"X3270",
		overrideShellWidgetClass,
		display,
		XtNwidth, iw,
		XtNheight, ih,
	    XtNmappedWhenManaged, False,
	    NULL);
	XtRealizeWidget(icon_shell);
	XtVaSetValues(toplevel,
	    XtNiconWindow, XtWindow(icon_shell),
	    NULL);
	if (xappres.active_icon) {
	    XtVaSetValues(icon_shell,
		    XtNbackground, appres.interactive.mono?
			xappres.background: colorbg_pixel,
		    NULL);
	}
    } else {
	unsigned i;

	for (i = 0; i < sizeof(x3270_bits); i++) {
	    x3270_bits[i] = ~x3270_bits[i];
	}
	inv_icon = XCreateBitmapFromData(display, root_window,
		(char *)x3270_bits, x3270_width, x3270_height);
	wait_icon = XCreateBitmapFromData(display, root_window,
		(char *)wait_bits, wait_width, wait_height);
	for (i = 0; i < sizeof(wait_bits); i++) {
	    wait_bits[i] = ~wait_bits[i];
	}
	inv_wait_icon = XCreateBitmapFromData(display, root_window,
		(char *)wait_bits, wait_width, wait_height);
	XtVaSetValues(toplevel,
		XtNiconPixmap, x3270_icon,
		XtNiconMask, x3270_icon,
		NULL);
    }
}

/*
 * Initialize the active icon font information.
 */
static void
aicon_font_init(void)
{
    XFontStruct *f;
    Font ff;
    char **matches;
    int count;

    if (!xappres.active_icon) {
	xappres.label_icon = False;
	return;
    }

    matches = XListFontsWithInfo(display, xappres.icon_font, 1, &count,
	    &f);
    if (matches == NULL) {
	popup_an_error("No font %s \"%s\"\nactiveIcon will not work",
		ResIconFont, xappres.icon_font);
	xappres.active_icon = False;
	return;
    }
    ff = XLoadFont(display, matches[0]);
    iss.char_width = fCHAR_WIDTH(f);
    iss.char_height = fCHAR_HEIGHT(f);
    iss.fid = ff;
    iss.font = f;
    iss.ascent = f->ascent;
    iss.overstrike = false;
    iss.standard_font = true;
    iss.extended_3270font = false;
    iss.font_8bit = false;
    iss.obscured = true;
    iss.d8_ix = display8_init("ascii-7");
    if (xappres.label_icon) {
	matches = XListFontsWithInfo(display, xappres.icon_label_font, 1,
		&count, &ailabel_font);
	if (matches == NULL) {
	    popup_an_error("Cannot load %s \"%s\" font\nlabelIcon will not "
		    "work", ResIconLabelFont, xappres.icon_label_font);
	    xappres.label_icon = False;
	    return;
	}
	ailabel_font->fid = XLoadFont(display, matches[0]);
	aicon_label_height = fCHAR_HEIGHT(ailabel_font) + 2;
    }
    INIT_ODD(iss.odd_width);
    INIT_ODD(iss.odd_lbearing);
    iss.funky_font = false;
}

/*
 * Determine the current size of the active icon.
 */
static void
aicon_size(Dimension *iw, Dimension *ih)
{
    XIconSize *is;
    int count;

    *iw = maxCOLS*iss.char_width + 2*VHALO;
    *ih = maxROWS*iss.char_height + 2*HHALO + aicon_label_height;
    if (XGetIconSizes(display, root_window, &is, &count)) {
	if (*iw > (unsigned) is[0].max_width) {
	    *iw = is[0].max_width;
	}
	if (*ih > (unsigned) is[0].max_height) {
	    *ih = is[0].max_height;
	}
    }
}

/*
 * Initialize the active icon.  Assumes that aicon_font_init has already been
 * called.
 */
static void
aicon_init(void)
{
    if (!xappres.active_icon) {
	return;
    }

    iss.widget = icon_shell;
    iss.window = XtWindow(iss.widget);
    iss.cursor_daddr = 0;
    iss.exposed_yet = false;
    if (xappres.label_icon) {
	XGCValues xgcv;

	xgcv.font = ailabel_font->fid;
	xgcv.foreground = xappres.foreground;
	ailabel_gc = XtGetGC(toplevel, GCFont|GCForeground, &xgcv);
    }
}

/*
 * Reinitialize the active icon.
 */
static void
aicon_reinit(unsigned cmask)
{
    if (!xappres.active_icon) {
	return;
    }

    if (cmask & (FONT_CHANGE | COLOR_CHANGE)) {
	make_gcs(&iss);
    }

    if (cmask & MODEL_CHANGE) {
	aicon_size(&iss.screen_width, &iss.screen_height);
	Replace(iss.image, (struct sp *)XtMalloc(sizeof(struct sp) * maxROWS *
		    maxCOLS));
	XtVaSetValues(iss.widget,
		XtNwidth, iss.screen_width,
		XtNheight, iss.screen_height,
		NULL);
    }
    if (cmask & (MODEL_CHANGE | FONT_CHANGE | COLOR_CHANGE)) {
	memset((char *)iss.image, 0, sizeof(struct sp) * maxROWS * maxCOLS);
    }
}

/* Draw the aicon label */
static void
draw_aicon_label(void)
{
    int len;
    Position x;

    if (!xappres.label_icon || !iconic) {
	return;
    }

    XFillRectangle(display, iss.window,
	get_gc(&iss, INVERT_COLOR(0)),
	0, iss.screen_height - aicon_label_height,
	iss.screen_width, aicon_label_height);
    len = strlen(aicon_text);
    x = ((int)iss.screen_width - XTextWidth(ailabel_font, aicon_text, len)) / 2;
    if (x < 0) {
	x = 2;
    }
    XDrawImageString(display, iss.window, ailabel_gc,
	    x,
	    iss.screen_height - aicon_label_height + ailabel_font->ascent,
	    aicon_text, len);
}

/* Set the aicon label */
void
set_aicon_label(char *l)
{
    Replace(aicon_text, XtNewString(l));
    draw_aicon_label();
}

/* Change the bitmap icon. */
static void
flip_icon(bool inverted, enum mcursor_state mstate)
{
    Pixmap p = x3270_icon;

    if (mstate == LOCKED) {
	mstate = NORMAL;
    }
    if (xappres.active_icon
	|| (inverted == icon_inverted && mstate == icon_cstate)) {
	return;
    }
    switch (mstate) {
    case WAIT:
	if (inverted) {
	    p = inv_wait_icon;
	} else {
	    p = wait_icon;
	}
	break;
    case LOCKED:
    case NORMAL:
	if (inverted) {
	    p = inv_icon;
	} else {
	    p = x3270_icon;
	}
	break;
    }
    XtVaSetValues(toplevel,
	    XtNiconPixmap, p,
	    XtNiconMask, p,
	    NULL);
    icon_inverted = inverted;
    icon_cstate = mstate;
}

/*
 * Invert the icon.
 */
static void
invert_icon(bool inverted)
{
    flip_icon(inverted, icon_cstate);
}

/*
 * Change to the lock icon.
 */
static void
lock_icon(enum mcursor_state state)
{
    flip_icon(icon_inverted, state);
}

/* Check the font menu for an existing name. */
static bool
font_in_menu(const char *font)
{
    struct font_list *g;

    for (g = font_list; g != NULL; g = g->next) {
	if (!strcasecmp(NO_BANG(font), NO_BANG(g->font))) {
	    return true;
	}
    }
    return false;
}

/* Add a font to the font menu. */
static bool
add_font_to_menu(char *label, const char *font)
{
    struct font_list *f;

    label = NewString(label);
    f = (struct font_list *)XtMalloc(sizeof(*f));
    if (!split_hier(label, &f->label, &f->parents)) {
	Free((XtPointer)f);
	return false;
    }
    f->font = NewString(font);
    f->next = NULL;
    f->mlabel = label;
    if (font_list) {
	font_last->next = f;
    } else {
	font_list = f;
    }
    font_last = f;
    font_count++;
    return true;
}

/**
 * @brief Rebuild the list of partial font-family selectors.
 *
 * @param charset_name Comma-separated required display character sets.
 */
static void
init_font_families(const char *charset_name)
{
    font_family_list_t names;
    struct font_family *family;
    struct font_family *last = NULL;
    const char **cached_names;
    dfc_t *d;
    size_t i;
    size_t nfonts = 0;

    while (font_families != NULL) {
	family = font_families->next;
	Free(font_families->name);
	Free(font_families);
	font_families = family;
    }
    font_family_count = 0;
    if (dbcs || charset_name == NULL) {
	return;
    }

    for (d = dfc; d != NULL; d = d->next) {
	if (d->good) {
	    nfonts++;
	}
    }
    if (nfonts == 0) {
	return;
    }
    cached_names = (const char **)Malloc(nfonts * sizeof(*cached_names));
    for (d = dfc, i = 0; d != NULL; d = d->next) {
	if (d->good) {
	    cached_names[i++] = d->name;
	}
    }
    font_family_list(cached_names, nfonts, charset_name, &names);
    Free(cached_names);
    for (i = 0; i <= names.count; i++) {
	if (i == 0 && !have_3270_fonts) {
	    continue;
	}
	family = (struct font_family *)XtMalloc(sizeof(*family));
	family->name = i? names.names[i - 1]: NewString("3270");
	family->next = NULL;
	if (last == NULL) {
	    font_families = family;
	} else {
	    last->next = family;
	}
	last = family;
	font_family_count++;
    }
    Free(names.names);
}

/*
 * Resize font list parser.
 */
static void
init_fonts_from_resources(char *charset_name)
{
    char *ms;
    struct rsfont *r;
    struct font_list *f;
    char *dupcsn, *csn, *buf;
    char *lasts = NULL;
    XFontStruct *fs;
    char *hier_name;

    /* Clear the old lists. */
    while (resource_rsfonts != NULL) {
	r = resource_rsfonts->next;
	Free(resource_rsfonts->desc.name);
	Free(resource_rsfonts);
	resource_rsfonts = r;
    }
    while (font_list != NULL) {
	f = font_list->next;
	if (font_list->parents != NULL) {
	    free_parents(font_list->parents);
	}
	Free(font_list->label);
	Free(font_list->mlabel);
	Free(font_list->font);
	Free(font_list);
	font_list = f;
    }
    font_last = NULL;
    font_count = 0;
    resource_font_count = 0;

    /* If there's no character set, we're done. */
    if (charset_name == NULL) {
	return;
    }

    /* Get the emulatorFontList resource. */
    ms = get_fresource("%s.%s", ResEmulatorFontList, charset_name);
    if (ms != NULL) {
	char *ns;
	char *line;
	char *label;
	char *font;
	bool resize;
	char **matches;
	int count;
	const char *plus;
	char *fcopy;

	ns = ms = NewString(ms);
	while (split_lresource(&ms, &line) == 1) {

	    vctrace(TC_UI, "init_fonts_from_resources: parsing %s\n", line);

	    /* Figure out what it's about. */
	    split_font_list_entry(line, &label, NULL, &resize, &font);
	    if (!*font) {
		continue;
	    }

	    /* Search for duplicates. */
	    if (font_in_menu(font)) {
		continue;
	    }

	    /* Add it to the font_list (menu) if it exists. */
	    fcopy = NewString(NO_BANG(font));
	    txdFree(fcopy);
	    if ((plus = strchr(fcopy, '+')) != NULL) {
		*(fcopy + (plus - fcopy)) = '\0';
	    }
	    matches = XListFonts(display, NO_BANG(fcopy), 1, &count);
	    if (matches == NULL) {
		vctrace(TC_UI, "init_fonts_from_resources: no such font %s\n", NO_BANG(fcopy));
		continue;
	    }
	    XFreeFontNames(matches);
	    if (!add_font_to_menu((label != NULL)? label: NO_BANG(font), font)) {
		continue;
	    }
	    resource_font_count++;

	    /* Add it to the resize menu, if possible. */
	    if (!resize) {
		continue;
	    }
	    /*
	     * If DBCS (names split by +), we need to load both, and use the
	     * maximum height, width and descent of the two,
	     */
	    matches = XListFontsWithInfo(display, fcopy, 1, &count, &fs);
	    if (matches == NULL) {
		vctrace(TC_UI, "init_fonts_from_resources: no such font %s\n", font);
		continue;
	    }
	    r = (struct rsfont *)XtMalloc(sizeof(*r));
	    r->desc.name = XtNewString(font);
	    r->desc.width = fCHAR_WIDTH(fs);
	    r->desc.height = fCHAR_HEIGHT(fs);
	    r->desc.descent = fs->descent;
	    XFreeFontInfo(matches, fs, count);

	    if (plus != NULL) {
		int w;

		matches = XListFontsWithInfo(display, plus + 1, 1, &count, &fs);
		if (matches == NULL) {
		    vctrace(TC_UI, "init_fonts_from_resources: no such font %s\n", plus + 1);
		    continue;
		}
		w = fCHAR_WIDTH(fs);
		if (w > r->desc.width * 2) {
		    r->desc.width = w / 2; /* XXX: round-off error if odd? */
		}
		if (fCHAR_HEIGHT(fs) > r->desc.height) {
		    r->desc.height = fCHAR_HEIGHT(fs);
		}
		if (fs->descent > r->desc.descent) {
		    r->desc.descent = fs->descent;
		}
		XFreeFontInfo(matches, fs, count);
	    }

	    r->next = resource_rsfonts;
	    resource_rsfonts = r;
	}
	free(ns);
    }

    /*
     * In DBCS mode, if we've found at least one appropriate font from the
     * list, we're done.
     */
    if (dbcs) {
	init_font_families(charset_name);
	return;
    }

    /* Add 'fixed' to the menu, so there's at least one alternative. */
    const char *fx = find_partial_efont("fixed-medium-r-normal", "iso10646-1");
    add_font_to_menu("fixed", fx? "!fixed-medium-r-normal": "!fixed");

    /* Expand out wild-cards based on the display character set names. */
    buf = dupcsn = NewString(charset_name);
    while ((csn = strtok_r(buf, ",", &lasts)) != NULL) {
	void *cookie;
	const char *name;

	buf = NULL;
	if (!strncasecmp(csn, "3270cg", 6)) {
	    continue;
	}

	cookie = NULL;
	while ((name = dfc_search_family(csn, NULL, &cookie)) != NULL) {
	    if (!font_in_menu(name)) {
		const char *dash1 = NULL, *dash2 = NULL;

		if (name[0] == '-') {
		    dash1 = strchr(name + 1, '-');
		    if (dash1 != NULL) {
			dash2 = strchr(dash1 + 1, '-');
		    }
		}
		if (dash2 != NULL) {
		    hier_name = Asprintf("%s>%.*s>%s",
			    csn, (int)(dash2 - name - 1), name + 1, dash2 + 1);
		} else
		    hier_name = Asprintf("%s>%s", csn, name);
		add_font_to_menu(hier_name, name);
		Free(hier_name);
	    }
	}
    }
    Free(dupcsn);
    init_font_families(charset_name);
}

/*
 * Handle ConfigureNotify events.
 */

/*
 * Find the next variant of a font.
 */
static char *
find_next_variant(const char *font_name, void **dp, int *size)
{
    split_t res;
    dfc_t *d;
    dfc_t **xdp = (dfc_t **)dp;

    /* Split out the fields for this font. */
    split_name(font_name, res);

    for (d = *xdp? (*xdp)->next: dfc; d != NULL; d = d->next) {
	bool matches = true;
	int i;

	if (!strcasecmp(font_name, d->name) || !d->good) {
	    continue;
	}
	if (!strcasecmp(d->split[XLFD_PIXELSIZE], "0")) {
	    /* A rescalable font is not a variant. */
	    continue;
	}
	for (i = 0; matches && i < XLFD_NUM_FIELDS; i++) {
	    switch (i) {
	    case XLFD_PIXELSIZE:
	    case XLFD_POINTSIZE:
	    case XLFD_RESX:
	    case XLFD_RESY:
	    case XLFD_AVGWIDTH:
	    	/* These can differ. */
		break;
	    default:
	    	/* These can't. */
		if (strcasecmp(res[i], d->split[i])) {
		    matches = false;
		}
		break;
	    }
	}
	if (!matches) {
	    continue;
	}
	*size = atoi(d->split[XLFD_PIXELSIZE]);
	*dp = (void **)d;
	return d->name;
    }
    *size = 0;
    *dp = NULL;
    return NULL;
}

/* Generate the variants of a non-scalable font. */
static struct rsfont *
generate_non_scalable(char *key)
{
    struct rsfont *rdyn = NULL;
    struct rsfont *rlast = NULL;
    char *next_name;
    void *x = NULL;
    int p;
    drc_t *d;

    while ((next_name = find_next_variant(full_efontname, &x, &p)) != NULL) {
	int count;
	XFontStruct *fs;
	char **matches;
	struct rsfont *r;

	matches = XListFontsWithInfo(display, next_name, 1, &count, &fs);
	if (matches == NULL) {
	    continue;
	}
	r = (struct rsfont *)XtMalloc(sizeof(*r));
	r->desc.name = XtNewString(next_name);
	r->desc.width = fCHAR_WIDTH(fs);
	r->desc.height = fCHAR_HEIGHT(fs);
	r->desc.descent = fs->descent;
	XFreeFontInfo(matches, fs, count);

	/* Add it to end of the list. */
	r->next = NULL;
	if (rlast != NULL) {
	    rlast->next = r;
	} else {
	    rdyn = r;
	}
	rlast = r;
    }

    /* Add the list to the cache. */
    d = (drc_t *)Malloc(sizeof(drc_t));
    d->key = key;
    d->scalable = false;
    d->u.rsfonts = rdyn;
    d->next = drc;
    drc = d;

    /* That's our candidate list. */
    return rdyn;
}

/* Compute the area for a font. */
static void
compute_area(struct rsfont_desc *r)
{
    Dimension cw, ch;	/* container_width, container_height */
    Dimension mkw;

    /* Recompute for the current screen rows/columns. */
    cw = SCREEN_WIDTH(r->width, HHALO) + 2 + scrollbar_width;
    mkw = min_keypad_width();
    if (kp_placement == kp_integral && xappres.keypad_on && cw < mkw) {
	cw = mkw;
    }

    ch = menubar_qheight(cw) + SCREEN_HEIGHT(r->height, r->descent, VHALO) + 2;
    if (kp_placement == kp_integral && xappres.keypad_on) {
	ch += keypad_qheight();
    }

    r->total_width = cw;
    r->total_height = ch;
    r->area = cw * ch;
}

/* Allocate a scalable font. */
struct rsfont_desc *
allocate_rsfont(int p)
{
    split_t res;
    varbuf_t rv;
    char *dash = "";
    char *new_font_name;
    char **matches;
    int count;
    XFontStruct *fs;
    struct rsfont_desc *r;
    int i;

    split_name(full_efontname, res);
    vb_init(&rv);
    dash = "";
    for (i = 0; i < XLFD_NUM_FIELDS; i++) {
	switch (i) {
	case XLFD_PIXELSIZE:
	    vb_appendf(&rv, "%s%i", dash, p);
	    break;
	case XLFD_POINTSIZE:
	case XLFD_RESX:
	case XLFD_RESY:
	case XLFD_AVGWIDTH:
	    vb_appendf(&rv, "%s*", dash);
	    break;
	default:
	    vb_appendf(&rv, "%s%s", dash, res[i]);
	    break;
	}
	dash = "-";
    }
    new_font_name = vb_consume(&rv);

    /* Get the basic information. */
    matches = XListFontsWithInfo(display, new_font_name, 1, &count, &fs);
    if (matches == NULL) {
	/* XXX: This could mess with the binary search. */
	Free(new_font_name);
	return NULL;
    }
    r = Calloc(1, sizeof(struct rsfont_desc));
    r->name = new_font_name;
    r->width = fCHAR_WIDTH(fs);
    r->height = fCHAR_HEIGHT(fs);
    r->descent = fs->descent;
    r->pixelsize = p;
    XFreeFontInfo(matches, fs, count);
    return r;
}

/* Search for the best scalable font. */
static struct rsfont_desc *
search_scalable(drc_t *d, int target_height, bool use_pixelsize)
{
    struct rsfont_desc *best = NULL;
    struct rsfont_desc *r;
    int current;
    int low_bound = F_MIN - 1;
    int high_bound = F_MAX + 1;
    bool any = false;

    /*
     * Find the font with the largest area or height that fits within the requested
     * dimensions.
     *
     * Classic binary search.
     */
    current = (high_bound - low_bound) / 2;
    while (true) {
	int cnext;

	if (any) {
	    vctrace(TC_UI, ";");
	} else {
	    vctrace(TC_UI, " search_scalable(");
	    if (use_pixelsize) {
		vctrace(TC_UI, "%d", target_height);
	    }
	    vctrace(TC_UI, "):");
	}
	vctrace(TC_UI, " [%d %d %d]", low_bound, current, high_bound);
	any = true;
	if ((r = d->u.rsfont_descs[current]) == NULL) {
	    /* This is a new size. */
	    r = allocate_rsfont(current);
	    if (r != NULL) {
		vctrace(TC_UI, "*");
		d->u.rsfont_descs[current] = r;
	    } else {
		vctrace(TC_UI, " no font\n");
		return NULL;
	    }
	}
	if (!use_pixelsize) {
	    compute_area(r);
	}

	bool too_big = use_pixelsize?
	    (r->pixelsize > target_height):
	    (r->total_width > cn.width || r->total_height > cn.height);

	if (too_big) {
	    /* Too big. */
	    vctrace(TC_UI, " too big");
	    if (current == F_MIN) {
		/* Nothing fits. */
		vctrace(TC_UI, ", nothing fits -> %d\n", current);
		return r;
	    }

	    /* Search down. */
	    cnext = current - (current - low_bound) / 2;
	    if (cnext == current) {
		vctrace(TC_UI, ", can't to go down");
		current = F_MIN;
		continue;
	    }
	    high_bound = current;
	    current = cnext;
	    continue;
	}

	vctrace(TC_UI, " not too big");
	best = r;

	/* Try going up to see if we can do better. */
	cnext = current + (high_bound - current) / 2;
	if (cnext == current) {
	    vctrace(TC_UI, ", can't go up -> %d\n", current);
	    return r;
	}
	low_bound = current - 1;
	current = cnext;
    }

    return best;
}

/* Generate a resize cache for a scalable font, and search it. */
static struct rsfont_desc *
generate_scalable(char *key, int target_height, bool use_pixelsize)
{
    drc_t *d;

    vctrace(TC_UI, "Did not find scalable font %s in drc, building\n", key);

    /* Add to the cache. */
    d = (drc_t *)Malloc(sizeof(drc_t));
    d->key = key;
    d->scalable = true;
    d->u.rsfont_descs = Calloc(F_MAX + 1, sizeof(struct rsfont_desc *));
    d->next = drc;
    drc = d;

    /* Search the list. */
    return search_scalable(d, target_height, use_pixelsize);
}

/* Perform a resize operation. */
static void
do_resize(void)
{
    struct rsfont *r;
    struct rsfont_desc *best = NULL;
    struct rsfont *rcand = NULL;

    if (nss.standard_font && !efont_scale_size) {
	vctrace(TC_UI, "  no scalable font available\n");
	vctrace(TC_UI, "setting fixed_from cn %dx%d\n", cn.width, cn.height);
	fixed_width = cn.width;
	fixed_height = cn.height;
	screen_reinit(FONT_CHANGE);
	clear_fixed();
	return;
    }

    /*
     * Recompute the resulting screen area for each font, based on the
     * current keypad, model, and scrollbar settings, and snapped to the
     * minimum size.
     */
    if (!dbcs && nss.standard_font) {
	split_t res;
	varbuf_t rv;
	int i;
	char *dash = "";
	char *key;
	drc_t *d;

	/* Construct the cache key. */
	split_name(full_efontname, res);
	vb_init(&rv);
	for (i = 0; i < XLFD_PIXELSIZE; i++) {
	    vb_appendf(&rv, "%s%s", dash, res[i]);
	    dash = "-";
	}
	key = vb_consume(&rv);

	/* Seach for a match. */
	for (d = drc; d != NULL; d = d->next) {
	    if (!strcasecmp(key, d->key)) {
		break;
	    }
	}
	if (d != NULL) {
	    if (d->scalable) {
		vctrace(TC_UI, "Found scalable font %s in drc\n", key);
		best = search_scalable(d, -1, false);
	    } else {
		vctrace(TC_UI, "Found non-scalable font %s in drc\n", key);
		rcand = d->u.rsfonts;
	    }
	} else {
	    if (efont_is_scalable) {
		best = generate_scalable(key, -1, false);
	    } else {
		rcand = generate_non_scalable(key);
	    }
	}
    } else {
	rcand = resource_rsfonts;
    }

    /* Compute the area of the screen with each font. */
    for (r = rcand; r != (struct rsfont *) NULL; r = r->next) {
	compute_area(&r->desc);
    }

    /*
     * Find the font with the largest area that fits within the requested
     * dimensions.
     */
    for (r = rcand; r != (struct rsfont *) NULL; r = r->next) {
	if (r->desc.total_width <= cn.width &&
	    r->desc.total_height <= cn.height &&
	    (best == NULL || r->desc.area > best->area)) {
	    best = &r->desc;
	}
    }

    /*
     * If the screen got smaller, but none of the fonts is small enough,
     * switch to the smallest.
     */
    if (!best && cn.width <= main_width && cn.height <= main_height) {
	for (r = rcand; r != (struct rsfont *) NULL; r = r->next) {
	    if (best == NULL || r->desc.area < best->area) {
		best = &r->desc;
	    }
	}
    }

    if (!best || (efontname && !strcmp(best->name, efontname))) {
	/* Accept the change and float inside the new size. */
	vctrace(TC_UI, "  no better font available\n");
	vctrace(TC_UI, "setting fixed %dx%d\n", cn.width, cn.height);
	fixed_width = cn.width;
	fixed_height = cn.height;
	screen_reinit(FONT_CHANGE);
	clear_fixed();
    } else {
	/* Change fonts. */
	vctrace(TC_UI, "    switching to font '%s', snap size %dx%d\n",
		best->name, best->total_width, best->total_height);
	vctrace(TC_UI, "setting fixed_from cn %dx%d\n", cn.width, cn.height);
	fixed_width = cn.width;
	fixed_height = cn.height;
	screen_newfont(best->name, false, true);
    }
}

/**
 * @brief Find a scaled non-3270 font for a new scale size.
 *
 * @returns Font name, or NULL.
 */
static const char *
resize_font_for_scale(void)
{
    struct rsfont *r;
    struct rsfont_desc *best = NULL;
    struct rsfont *rcand = NULL;

    if (nss.standard_font && !efont_scale_size) {
	return NULL;
    }

    /* Search. */
    if (!dbcs && nss.standard_font) {
	split_t res;
	varbuf_t rv;
	int i;
	char *dash = "";
	char *key;
	drc_t *d;

	/* Construct the cache key. */
	split_name(full_efontname, res);
	vb_init(&rv);
	for (i = 0; i < XLFD_PIXELSIZE; i++) {
	    vb_appendf(&rv, "%s%s", dash, res[i]);
	    dash = "-";
	}
	key = vb_consume(&rv);

	/* Seach for a match. */
	for (d = drc; d != NULL; d = d->next) {
	    if (!strcasecmp(key, d->key)) {
		break;
	    }
	}
	if (d != NULL) {
	    if (d->scalable) {
		vctrace(TC_UI, "Found scalable font %s in drc\n", key);
		best = search_scalable(d, scale.font_height, true);
	    } else {
		vctrace(TC_UI, "Found non-scalable font %s in drc\n", key);
		rcand = d->u.rsfonts;
	    }
	} else {
	    if (efont_is_scalable) {
		best = generate_scalable(key, scale.font_height, true);
	    } else {
		rcand = generate_non_scalable(key);
	    }
	}
    } else {
	rcand = resource_rsfonts;
    }

    /* Find the font with the largest height that fits within the rescaled height. */
    for (r = rcand; r != (struct rsfont *) NULL; r = r->next) {
	if (r->desc.height < scale.font_height && (best == NULL || r->desc.height > best->height)) {
	    best = &r->desc;
	}
    }

    return best? best->name: NULL;
}

/*
 * Logic to handle continuous streams of ConfigureNotify events, as the window is moved or resized externally.
 * We delay processing these until they stop for a while, so we don't thrash the window manager or ourselves.
 */

/**
 * @brief Timeout routine called 0.1 sec after x3270 receives the last ConfigureNotify that indicates a move.
 *
 * @param[in] closure	Unused
 * @param[in] id	Unused
 */
static void
move_timeout(XtPointer closure _is_unused, XtIntervalId *id _is_unused)
{
    cn.move_ticking = false;
    keypad_move();
    popups_move();
    st_changed(ST_MOVING, true);
}

/**
 * @brief Process a ConfigureNotify event.
 *
 * @param[in] from_timeout	True if called from a timeout
 */
static void
process_configure(bool from_timeout)
{
    bool needs_moving = false;

    vctrace(TC_UI, "process_configure(%s) %hux%hu+%hd+%hd\n",
	    from_timeout? "timeout": "synchronous",
	    cn.width, cn.height, cn.x, cn.y);

    /* Not ticking any more. */
    cn.ticking = false;
    st_changed(ST_UNSAFE, false);

    /* Save the new coordinates in globals for next time. */
    if (cn.x != main_x || cn.y != main_y) {
	main_x = cn.x;
	main_y = cn.y;
	needs_moving = true;
    }

    clear_fixed();
    if (cn.width == main_width && cn.height == main_height) {
	vctrace(TC_UI, "  width and height match, done\n");
    } else {
	vctrace(TC_UI, "  width and height do not match, resizing\n");
	do_resize();
    }

    if (needs_moving && !iconic) {
	/* Schedule or reschedule the move timeout. */
	if (cn.move_ticking) {
	    XtRemoveTimeOut(cn.move_id);
	}
	cn.move_id = XtAppAddTimeOut(appcontext, 100, move_timeout, NULL);
	cn.move_ticking = true;
    }
}

/* Timeout callback. */
static void
stream_end(XtPointer closure _is_unused, XtIntervalId *id _is_unused)
{
    /* Not ticking any more. */
    cn.ticking = false;
    st_changed(ST_UNSAFE, false);
    process_configure(true);
}

void
PA_ConfigureNotify_xaction(Widget w _is_unused, XEvent *event,
	String *params _is_unused, Cardinal *num_params _is_unused)
{
    xaction_debug(PA_ConfigureNotify_xaction, event, params, num_params);

    /*
     * Get the new window coordinates.  If the configure event reports it
     * as (0,0), ask for it explicitly.
     */
    XConfigureEvent *re = (XConfigureEvent *)event;
    Position xx, yy;
    if (re->x || re->y) {
	xx = re->x;
	yy = re->y;
    } else {
	XtVaGetValues(toplevel, XtNx, &xx, XtNy, &yy, NULL);
    }

    /* See if we're maximized. */
    query_window_state();

    const char *msec_env = ut_getenv("X3270CNMSEC");
    if (msec_env == NULL  && re->width == main_width && re->height == main_height) {
	/* The dimensions are what what we want. */
	if (cn.ticking) {
	    /* No need for the timeout. cn.ticking will be cleared by process_configure(). */
	    XtRemoveTimeOut(cn.id);
	}
	cn.width = main_width;
	cn.height = main_height;
	cn.x = xx;
	cn.y = yy;
	process_configure(false);
	return;
    }

    /* Save the latest values. */
    cn.x = xx;
    cn.y = yy;
    cn.width = re->width;
    cn.height = re->height;

    if (user_resize_allowed) {
	/* Take the current dimensions as fixed. */
	vctrace(TC_UI, "setting fixed %dx%d\n", cn.width, cn.height);
	fixed_width = cn.width;
	fixed_height = cn.height;
    }

    /* Set or reset the stream timer for 0.1 sec from now. */
    if (cn.ticking) {
	XtRemoveTimeOut(cn.id);
    }
    int msec = 0;
    if (msec_env != NULL) {
	msec = atoi(msec_env);
    }
    if (msec <= 0) {
	msec = 100;
    }
    cn.id = XtAppAddTimeOut(appcontext, msec, stream_end, 0);
    cn.ticking = true;
    st_changed(ST_UNSAFE, true);
}

/*
 * Process a VisibilityNotify event, setting the 'visibile' flag in nss.
 * This will switch the behavior of screen scrolling.
 */
void
PA_VisibilityNotify_xaction(Widget w _is_unused, XEvent *event _is_unused,
	String *params _is_unused, Cardinal *num_params _is_unused)
{
    XVisibilityEvent *e;

    xaction_debug(PA_VisibilityNotify_xaction, event, params, num_params);
    e = (XVisibilityEvent *)event;
    nss.obscured = (e->state != VisibilityUnobscured);
}

/*
 * Process a GraphicsExpose event, refreshing the screen if we have done
 * one or more failed XCopyArea calls.
 */
void
PA_GraphicsExpose_xaction(Widget w _is_unused, XEvent *event _is_unused,
	String *params _is_unused, Cardinal *num_params _is_unused)
{
    int i;

    xaction_debug(PA_GraphicsExpose_xaction, event, params, num_params);

    if (nss.copied) {
	/*
	 * Force a screen redraw.
	 */
	memset((char *) ss->image, 0,
		(maxROWS*maxCOLS) * sizeof(struct sp));
	if (visible_control) {
	    for (i = 0; i < maxROWS*maxCOLS; i++) {
		ss->image[i].u.bits.ec = EBC_space;
	    }
	}
	ctlr_changed(0, ROWS*COLS);
	cursor_changed = true;

	nss.copied = false;
    }
}

/* Display size functions. */
unsigned
display_width(void)
{
    return XDisplayWidth(display, default_screen);
}

unsigned
display_widthMM(void)
{
    return XDisplayWidthMM(display, default_screen);
}

unsigned
display_height(void)
{
    return XDisplayHeight(display, default_screen);
}

unsigned
display_heightMM(void)
{
    return XDisplayHeightMM(display, default_screen);
}

/* Translate an EBCDIC DBCS character to a display character. */
static void
xlate_dbcs(unsigned char c0, unsigned char c1, XChar2b *r)
{
    unsigned long u;
    int d;

    /* Translate NULLs to spaces. */
    if (c0 == EBC_null && c1 == EBC_null) {
	c0 = EBC_space;
	c1 = EBC_space;
    }
    /* Then handle special cases. */
    if ((c0 < 0x41 && (c0 != EBC_space && c1 != EBC_space)) || c0 == 0xff) {
	/* Junk. */
	r->byte1 = 0;
	r->byte2 = 0;
    }
    u = ebcdic_dbcs_to_unicode((c0 << 8) | c1, EUO_BLANK_UNDEF);
    d = display16_lookup(dbcs_font.d16_ix, u);
    if (d >= 0) {
	r->byte1 = (d >> 8) & 0xff;
	r->byte2 = d & 0xff;
    } else {
	r->byte1 = 0;
	r->byte2 = 0;
    }

#if defined(_ST) /*[*/
    printf("EBC %02x%02x -> X11 font %02x%02x\n", c0, c1, r->byte1, r->byte2);
#endif /*]*/
}

/* Translate a Unicode character to a display character. */
static void
xlate_dbcs_unicode(ucs4_t ucs, XChar2b *r)
{
    int d = display16_lookup(dbcs_font.d16_ix, ucs);

    if (d >= 0) {
	r->byte1 = (d >> 8) & 0xff;
	r->byte2 = d & 0xff;
    } else {
	r->byte1 = 0;
	r->byte2 = 0;
    }

#if defined(_ST) /*[*/
    printf("UCS4 %04x -> X11 font %02x%02x\n", ucs, r->byte1, r->byte2);
#endif /*]*/
}

static void
destroy_callback_func(XIM current_ic, XPointer client_data, XPointer call_data)
{
    ic = NULL;
    im = NULL;
    ic_focus = 0;

#if defined(_ST) /*[*/
    printf("destroy_callback_func\n");
#endif /*]*/
}

#define OTS_LEN		(sizeof(PT_OVER_THE_SPOT) - 1)

static void
im_callback(Display *display, XPointer client_data, XPointer call_data)
{
    XIMStyles *xim_styles = NULL;
    XIMCallback destroy;
    int i, j;
    XVaNestedList preedit_attr = NULL;
    XPoint spot;
    XRectangle local_win_rect;
    static im_style_t im_styles[] = {
	{ XIMPreeditNothing  | XIMStatusNothing,    PT_ROOT },
	{ XIMPreeditPosition | XIMStatusNothing,    PT_OVER_THE_SPOT },
	{ XIMPreeditArea     | XIMStatusArea,       PT_OFF_THE_SPOT },
	{ XIMPreeditCallbacks| XIMStatusCallbacks,  PT_ON_THE_SPOT },
	{ (XIMStyle)0,                              NULL }
    };
    char *im_style = (xappres.preedit_type != NULL)?
	strip_whitespace(xappres.preedit_type): PT_OVER_THE_SPOT;
    char c;

#if defined(_ST) /*[*/
    printf("im_callback\n");
#endif /*]*/

    if (!strcasecmp(im_style, "None")) {
	return;
    }

    /* Parse the offset value for OverTheSpot. */
    if (!strncasecmp(im_style, PT_OVER_THE_SPOT, OTS_LEN) &&
	((c = im_style[OTS_LEN]) == '+' ||
	 c == '-')) {
	ovs_offset = atoi(im_style + OTS_LEN);
	im_style = NewString(im_style);
	im_style[OTS_LEN] = '\0';
    }

    /* Open connection to IM server. */
    if ((im = XOpenIM(display, NULL, NULL, NULL)) == NULL) {
	popup_an_error("XOpenIM failed\nXIM-based input disabled");
	goto error_return;
    }

    destroy.callback = (XIMProc)destroy_callback_func;
    destroy.client_data = NULL;
    XSetIMValues(im, XNDestroyCallback, &destroy, NULL);

    /* Detect the input style supported by XIM server. */
    if (XGetIMValues(im, XNQueryInputStyle, &xim_styles, NULL) != NULL ||
	    xim_styles == NULL) {
	popup_an_error("Input method doesn't support any styles\n"
		       "XIM-based input disabled");
	goto error_return;
    }
    for (i = 0; i < xim_styles->count_styles; i++) {
	for (j = 0; im_styles[j].description != NULL; j++) {
	    if (im_styles[j].style == xim_styles->supported_styles[i]) {
#if defined(_ST) /*[*/
		printf("XIM server supports input_style %s\n",
			im_styles[j].description);
#endif /*]*/
		break;
	    }
	}
#if defined(_ST) /*[*/
	if (im_styles[j].description == NULL) {
	    printf("XIM server supports unknown input style %x\n",
		    (unsigned)(xim_styles->supported_styles[i]));
	}
#endif /*]*/
    }

    /* Set my preferred style. */
    for (j = 0; im_styles[j].description != NULL; j++) {
	if (!strcasecmp(im_styles[j].description, im_style)) {
	    style = im_styles[j].style;
	    break;
	}
    }
    if (im_styles[j].description == NULL) {
	popup_an_error("Input style '%s' not supported\n"
		       "XIM-based input disabled", im_style);
	goto error_return;
    }

    if (style == (XIMPreeditPosition | XIMStatusNothing)) {
	char *fsname;
	XFontSet fontset;
	char **charset_list;
	int charset_count;
	char *def_string;

	fsname = Asprintf("-*-%s,-*-iso8859-1", efont_charset_dbcs);
	for (;;) {
#if defined(_ST) /*[*/
	    printf("trying fsname: %s\n", fsname);
#endif /*]*/
	    fontset = XCreateFontSet(display, fsname, &charset_list,
		    &charset_count, &def_string);
	    if (charset_count || fontset == NULL) {
		if (charset_count > 0) {
		    int i;

		    for (i = 0; i < charset_count; i++) {
#if defined(_ST) /*[*/
			printf("missing: %s\n", charset_list[0]);
#endif /*]*/
			fsname = Asprintf("%s,-*-%s", fsname,
				charset_list[i]);
		    }
		    continue;

		}
		popup_an_error("Cannot create fontset '%s' "
			"for input context\n"
			"XIM-based input disabled",
			fsname);
		goto error_return;
	    } else {
		break;
	    }
	}

	spot.x = 0;
	spot.y = ovs_offset * nss.char_height;
	local_win_rect.x = 1;
	local_win_rect.y = 1;
	local_win_rect.width  = main_width;
	local_win_rect.height = main_height;
	preedit_attr = XVaCreateNestedList(0, XNArea, &local_win_rect,
		XNSpotLocation, &spot, XNFontSet, fontset, NULL);
    }

    /* Create IC. */
    ic = XCreateIC(im, XNInputStyle, style, XNClientWindow, nss.window,
	    XNFocusWindow, nss.window,
	    (preedit_attr) ? XNPreeditAttributes : NULL, preedit_attr, NULL);
    if (ic == NULL) {
	popup_an_error("Cannot create input context\n"
		       "XIM-based input disabled");
	goto error_return;
    }
    return;

error_return:
    if (im != NULL) {
	XCloseIM(im);
	im = NULL;
	xim_error = true;
    }
}

static void
xim_init(void)
{
    const char *buf = "";
    static bool xim_initted = false;
    char *s;

    if (!dbcs || xim_initted) {
	return;
    }

    xim_initted = true;

    s = setlocale(LC_CTYPE, "");
    if (s != NULL) {
	s = NewString(s);
    }
    Replace(locale_name, s);
    if (s == NULL) {
	popup_an_error("setlocale(LC_CTYPE) failed\nXIM-based input disabled");
	xim_error = true;
	return;
    }

    if (xappres.input_method != NULL) {
	buf = txAsprintf("@im=%s", xappres.input_method);
    }
    if (XSetLocaleModifiers(buf) == NULL) {
	popup_an_error("XSetLocaleModifiers failed\nXIM-based input disabled");
	xim_error = true;
    } else if (XRegisterIMInstantiateCallback(display, NULL, NULL, NULL,
		im_callback, NULL) != true) {
	popup_an_error("XRegisterIMInstantiateCallback failed\n"
		"XIM-based input disabled");
	xim_error = true;
    }
    return;
}

static void
send_spot_loc(void)
{
    XPoint spot;
    XVaNestedList preedit_attr;

    spot.x = (cursor_addr % COLS) * nss.char_width + hhalo;
    spot.y = ((cursor_addr / COLS) + ovs_offset) * nss.char_height + vhalo;
    preedit_attr = XVaCreateNestedList(0, XNSpotLocation, &spot, NULL);
    XSetICValues(ic, XNPreeditAttributes, preedit_attr, NULL);
    XFree(preedit_attr);
}

/* Change the window title. */
static bool
Title_action(ia_t ia, unsigned argc, const char **argv)
{
    action_debug(AnTitle, ia, argc, argv);
    if (check_argc(AnTitle, argc, 1, 1) < 0) {
	return false;
    }

    user_title = NewString(argv[0]);
    screen_set_title(user_title);
    return true;
}

/* Change the window state. */
static bool
WindowState_action(ia_t ia, unsigned argc, const char **argv)
{
    bool toggle = false;
    window_state_t ws = WS_NONE;
    unsigned i;

    action_debug(AnWindowState, ia, argc, argv);
    if (check_argc(AnWindowState, argc, 1, 2) < 0) {
	return false;
    }

    for (i = 0; i < argc; i++) {
	if (!strcasecmp(argv[i], KwNormal)) {
	    if (ws != WS_NONE) {
		goto usage;
	    }
	    ws = WS_NORMAL;
	} else if (!strcasecmp(argv[i], KwIconic)) {
	    if (ws != WS_NONE) {
		goto usage;
	    }
	    ws = WS_ICONIFIED;
	} else if (!strcasecmp(argv[i], KwMaximized)) {
	    if (ws != WS_NONE) {
		goto usage;
	    }
	    ws = WS_MAXIMIZED;
	} else if (!strcasecmp(argv[i], KwFullScreen)) {
	    if (ws != WS_NONE) {
		goto usage;
	    }
	    ws = WS_FULLSCREEN;
	} else if (!strcasecmp(argv[i], KwToggle)) {
	    if (toggle) {
		goto usage;
	    }
	    toggle = true;
	}
    }

    switch (ws) {
	default:
	case WS_NONE:
	    goto usage;
	case WS_NORMAL:
	    if (toggle) {
		goto usage;
	    }
	    /* Not iconic, not maximized, not fullscreen. */
	    XtVaSetValues(toplevel, XtNiconic, false, NULL);
	    send_wmgr(AnWindowState, a_net_wm_state, NWS_REMOVE, a_net_wm_state_maximized_horz, a_net_wm_state_maximized_vert);
	    send_wmgr(AnWindowState, a_net_wm_state, NWS_REMOVE, a_net_wm_state_fullscreen, 0L);
	    break;
	case WS_MAXIMIZED:
	    if (!iconic) {
		send_wmgr(AnWindowState, a_net_wm_state, toggle? NWS_TOGGLE: NWS_ADD,
			a_net_wm_state_maximized_horz, a_net_wm_state_maximized_vert);
	    }
	    break;
	case WS_FULLSCREEN:
	    if (!iconic) {
		send_wmgr(AnWindowState, a_net_wm_state, toggle? NWS_TOGGLE: NWS_ADD, a_net_wm_state_fullscreen, 0);
	    }
	    break;
	case WS_ICONIFIED:
	    XtVaSetValues(toplevel, XtNiconic, toggle? !iconic: true, NULL);
	    break;
    }
    return true;

usage:
    popup_an_error(AnWindowState "(): Parameter must be '" KwIconic "', '" KwMaximized "', or '"
	    KwFullScreen "' optionally followed by '" KwToggle "', or '" KwNormal "'");
    return false;
}

/* Send a message to the window manager. */
void
send_wmgr(const char *why, unsigned long message_type, unsigned long l0, unsigned long l1, unsigned long l2)
{
    XEvent xev;
    int ret = 0;
    XWindowAttributes wattr;

    memset(&xev, 0, sizeof(xev));
    xev.type = ClientMessage;
    xev.xclient.display = display;
    xev.xclient.send_event = True;
    xev.xclient.window = XtWindow(toplevel);
    xev.xclient.message_type = message_type;
    xev.xclient.format = 32;
    xev.xclient.data.l[0] = l0;
    xev.xclient.data.l[1] = l1;
    xev.xclient.data.l[2] = l2;
    XGetWindowAttributes(display, XtWindow(toplevel), &wattr);
    ret = XSendEvent(display, wattr.screen->root, False, SubstructureNotifyMask | SubstructureRedirectMask, &xev);
    if (ret == 0) {
	vctrace(TC_UI, "%s: XSendEvent failed\n", why);
    }
}

/* Initialize the dumb font cache. */
static void
dfc_init(void)
{
    char **namelist;
    int count;
    int i;
    dfc_t *d, *e;
    split_t nl_arr;
    dfc_t *c_first = NULL;
    dfc_t *c_last = NULL;
    dfc_t *m_first = NULL;
    dfc_t *m_last = NULL;

    /* Get all of the font names. */
    namelist = XListFonts(display, "*", MAX_FONTS, &count);
    if (namelist == NULL) {
	Error("No fonts");
    }
    for (i = 0; i < count; i++) {
	if (!strncmp(namelist[i], "3270", 4)) {
	    have_3270_fonts = true;
	}

	/* Pick apart the font names. */
	int nf = split_name(namelist[i], nl_arr);
	int good = true;

	if ((nf == 1 && strncmp(nl_arr[0], "3270", 4)) ||
	    (nf != XLFD_NUM_FIELDS) ||
	    (strcasecmp(nl_arr[XLFD_SPACING], "c") &&
	     strcasecmp(nl_arr[XLFD_SPACING], "m"))) {
	    good = false;
	}

	/* Make sure it isn't a dup. */
	for (e = dfc; e != NULL; e = e->next) {
	    if (!strcasecmp(namelist[i], e->name)) {
		break;
	    }
	}
	if (e != NULL) {
	    continue;
	}

	/* Append this entry to the cache. */
	d = (dfc_t *)Malloc(sizeof(dfc_t));
	d->next = NULL;
	d->name = NewString(namelist[i]);
	d->weight = NewString(nl_arr[XLFD_WEIGHT]);
	d->points = atoi(nl_arr[XLFD_PIXELSIZE]);
	d->spacing = NewString(nl_arr[XLFD_SPACING]);
	d->charset = Asprintf("%s-%s", nl_arr[XLFD_REGISTRY], nl_arr[XLFD_ENCODING]);
	d->good = good;
	d->split_count = nf;
	memcpy(&d->split, nl_arr, sizeof(split_t));
	if (!d->spacing[0] ||
		(!strcasecmp(d->spacing, "c") ||
		 !strcasecmp(d->spacing, "m"))) {
	    if (c_last) {
		c_last->next = d;
	    } else {
		c_first = d;
	    }
	    c_last = d;
	} else {
	    if (m_last) {
		m_last->next = d;
	    } else {
		m_first = d;
	    }
	    m_last = d;
	}
    }

    if (c_first != NULL) {
	c_last->next = m_first;
	dfc = c_first;
	if (m_last != NULL) {
	    dfc_last = m_last;
	} else {
	    dfc_last = c_last;
	}
    } else {
	dfc = m_first;
	dfc_last = m_last;
    }

    XFreeFontNames(namelist);
}

/* Search iteratively for fonts whose names specify a given character set. */
static const char *
dfc_search_family(const char *charset, dfc_t **dp, void **cookie)
{
    dfc_t *d;

    if (*cookie == NULL) {
	d = dfc;
    } else {
	d = ((dfc_t *)*cookie)->next;
	if (d == NULL) {
	    if (dp) {
		*dp = NULL;
	    }
	    *cookie = NULL;
	    return NULL;
	}
    }
    while (d != NULL) {
	if (d->good && !strcasecmp(charset, d->charset)) {
	    if (dp) {
		*dp = d;
	    }
	    *cookie = d;
	    return d->name;
	}
	d = d->next;
    }
    *cookie = NULL;
    return NULL;
}

/**
 * @brief Check if a font is scalable or has variants.
 *
 * @param[in] font_name		Font name
 * @param[out] scalable		Returned true if the font is scalable
 * @param[out] vairants		Returned true if the font has variants
 */
static void
check_scalable_and_variants(const char *font_name, bool *scalable, bool *variants)
{
    /*
     * The definition of a scalable font is that given the name returned by the
     * FONT property, there exists a font with 0 values for PIXELSIZE, POINTSIZE
     * and AVGWIDTH, and possibly RESX and REXY as well.
     *
     * This function prefers size variants over allegedly-scalable fonts, based on the
     * observation that fonts which offer both are generally unreadable in any size
     * except the ones explicitly enumerated.
     *
     * It carries this one step further for a font that is allegedly scalable and with
     * just one size variant: it reports it as neither. (e.g., 'dec-terminal').
     */

    /* Construct the names of the possible scalable fonts. */
    split_t res;
    varbuf_t r1, r2;
    char *dash = "";

    split_name(font_name, res);
    vb_init(&r1);
    vb_init(&r2);
    for (int i = 0; i < XLFD_NUM_FIELDS; i++) {
	if (i == XLFD_PIXELSIZE || i == XLFD_POINTSIZE || i == XLFD_AVGWIDTH) {
	    vb_appendf(&r1, "%s0", dash);
	} else {
	    vb_appendf(&r1, "%s%s", dash, res[i]);
	}
	if (i == XLFD_PIXELSIZE || i == XLFD_POINTSIZE || i == XLFD_RESX || i == XLFD_RESY || i == XLFD_AVGWIDTH) {
	    vb_appendf(&r2, "%s0", dash);
	} else {
	    vb_appendf(&r2, "%s%s", dash, res[i]);
	}
	dash = "-";
    }
    const char *scalable_name1 = txdFree(vb_consume(&r1));
    const char *scalable_name2 = txdFree(vb_consume(&r2));

    bool see_scalable = false;
    int variant_count = 0;
    for (dfc_t *d = dfc; d != NULL; d = d->next) {
	bool is_scalable = !strcasecmp(d->name, scalable_name1) || !strcasecmp(d->name, scalable_name2);
	see_scalable |= is_scalable;

	if (is_scalable) {
	    /* A scalable font does not count as a variant. */
	    continue;
	}
	if (!strcasecmp(font_name, d->name)) {
	    variant_count++;
	    continue;
	}
	bool matches = true;
	for (int i = 0; matches && i < XLFD_NUM_FIELDS; i++) {
	    switch (i) {
		case XLFD_PIXELSIZE:
		case XLFD_POINTSIZE:
		case XLFD_RESX:
		case XLFD_RESY:
		case XLFD_AVGWIDTH:
		    /* These can differ. */
		    break;
		default:
		    /* These can't. */
		    if (strcasecmp(res[i], d->split[i])) {
			matches = false;
		    }
		    break;
	    }
	}
	if (matches) {
	    variant_count++;
	}
    }

    vctrace(TC_UI, "check: %s %s scalable and has %d variant(s)", font_name,
	    see_scalable? "is": "is not",
	    variant_count);

    *scalable = false;
    *variants = false;
    if (see_scalable) {
	if (variant_count == 0) {
	    /* There is a scalable font and no variants. Pure scalable. */
	    *scalable = true;
	} else if (variant_count > 1) {
	    /* There's more than one variant, prefer the variants to the scalable font. */
	    *variants = true;
	}
    } else if (variant_count > 1) {
	/* More than one variant (the font itself and some other font). */
	*variants = true;
    }
    vctrace(TC_UI, " -> %s\n", *scalable? "scalable": (*variants? "variants": "singleton"));
}

/*
 * Find a bigger or smaller variant of a font.
 * Returns the font name, or NULL.
 */
static char *
find_variant(const char *font_name, bool bigger)
{
    split_t res;
    int psize;
    void *d = NULL;
    int best_psize = -1;
    char *next_name;
    char *best_name = NULL;
    int p;

    /* Split out the fields for this font and find its size. */
    split_name(font_name, res);
    psize = atoi(res[XLFD_PIXELSIZE]);

    /* Find the best match. */
    while ((next_name = find_next_variant(font_name, &d, &p)) != NULL) {
	if (bigger) {
	    if (p > psize && (best_psize < 0 || p < best_psize)) {
		best_name = next_name;
		best_psize = p;
	    }
	} else {
	    if (p < psize && (best_psize < 0 || p > best_psize)) {
		best_name = next_name;
		best_psize = p;
	    }
	}
    }
    return best_name;
}

/* Return the window for the screen. */
unsigned long
screen_window_number(void)
{
    return XtWindow(toplevel);
}

/**
 * Check if an area of the screen is selected.
 *
 * @param[in] baddr	Buffer address.
 *
 * @return true if cell is selected
 */
bool
screen_selected(int baddr)
{
    return SELECTED(baddr) != 0;
}

/**
 * External interface to the SET_SELECT macro.
 *
 * @param[in] baddr	Buffer address.
 */
void
screen_set_select(int baddr)
{
    SET_SELECT(baddr);
}

/**
 * Unselect everything.
 */
void
screen_unselect_all(void)
{
    memset((char *)selected, 0, (ROWS*COLS + 7) / 8);
}

/**
 * Does this display support background color? (No.)
 *
 * @return true if supported, false if not.
 */
bool
screen_has_bg_color(void)
{
    return false;
}

/**
 * Snap the screen to the current size.
 */
void
screen_snap_size(void)
{
    if (!user_resize_allowed)
    {
	return;
    }
    clear_fixed();
    screen_reinit(FONT_CHANGE);
}

/* State change handler for host code pages. */
static void
screen_codepage_changed(bool ignored _is_unused)
{
    screen_reinit(CODEPAGE_CHANGE | FONT_CHANGE);
}

/* Change the window title and set the _NET_WM_NAME property (which Xt does not do). */
void
screen_set_title(const char *title)
{
    XtVaSetValues(toplevel, XtNtitle, title, NULL);
    if (XtWindow(toplevel) != 0)
    {
        XChangeProperty(display, XtWindow(toplevel), a_net_wm_name, XInternAtom(display, "UTF8_STRING", False), 8,
                PropModeReplace, (unsigned char *)title, (int)strlen(title));
    } else {
        Replace(pending_title, NewString(title));
    }
}

/**
 * @brief Checks if it is safe to reconfigure the screen.
 *
 * @returns true if it is safe.
 */
bool
screen_safe_to_reconfigure(void)
{
    return !cn.ticking;
}

/**
 * Screen module registration.
 */
void
screen_register(void)
{
    static toggle_register_t toggles[] = {
	{ MONOCASE,		toggle_monocase,	0 },
	{ ALT_CURSOR,		toggle_altCursor,	0 },
	{ CURSOR_BLINK,		toggle_cursorBlink,	0 },
	{ SHOW_TIMING,		toggle_showTiming,	0 },
	{ CROSSHAIR,		toggle_crosshair,	0 },
	{ VISIBLE_CONTROL,	toggle_visible_control, 0 },
	{ SCROLL_BAR,		toggle_scrollBar,	0 },
	{ MARGINED_PASTE,	NULL,			0 },
	{ OVERLAY_PASTE,	NULL,			0 },
	{ TYPEAHEAD,		NULL,			0 },
	{ APL_MODE,		toggle_aplMode,		0 }
    };
    static action_table_t screen_actions[] = {
	{ AnSetFont,		SetFont_action,		ACTION_KE },
	{ AnTitle,		Title_action,		ACTION_KE },
	{ AnWindowState,	WindowState_action,	ACTION_KE }
    };
    static query_t queries[] = {
	{ KwFont, efont_dump, NULL, QF_MULTILINE | QF_TRACEHDR },
	{ KwWindowId, windowid_dump, NULL, QF_TRACEHDR },
	{ KwWindowScale, scale_dump, NULL, QF_TRACEHDR },
    };

    /* Register our toggles. */
    register_toggles(toggles, array_count(toggles));

    /* Register our actions. */
    register_actions(screen_actions, array_count(screen_actions));

    /* Register state change callbacks. */
    register_schange(ST_CONNECT, screen_connect);
    register_schange(ST_3270_MODE, screen_connect);
    register_schange(ST_CODEPAGE, screen_codepage_changed);

    /* Register our query. */
    register_queries(queries, array_count(queries));
}
