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
 *	xscreen_private.h
 *		Private screen definitions for x3270.
 */

#if !defined(_XSCREEN_PRIVATE_H_) /*[*/
# define _XSCREEN_PRIVATE_H_ 1

# define NO_BANG(s)	(((s)[0] == '!')? (s)+1: (s))

# if !defined(NBBY) /*[*/
#  define NBBY 8
# endif /*]*/
# define BPW     (NBBY * sizeof(unsigned long))

/* Dimensions of a single character. */
typedef struct {
    /* Working values with SBCS/DBCS size-matching adjustments applied. */
    int width;
    int height;
    int ascent;
    int descent;

    /* Base values from the font descriptor. */
    int base_width;
    int base_height;
    int base_ascent;
    int base_descent;

    /* true if adjustments have been applied. */
    bool has_xtra_width;
} char_dims_t;

/* DBCS font descriptor. */
typedef struct {
    Font fid;
    XFontStruct *font_struct;
    bool unicode;
    char_dims_t dims;
    int d16_ix;
} dbcs_font_t;

/*
 * The screen state structure.  This structure is swapped whenever we switch
 * between normal and active-iconic states.
 */
# define NGCS	16
struct sstate {
    Widget         widget;		/* the widget */
    Window         window;		/* the window */
    struct sp      *image;		/* what's on the X display */
    int            cursor_daddr;	/* displayed cursor address */
    bool	   xh_alt;		/* crosshair was drawn in alt area */
    bool           exposed_yet;		/* have we been exposed yet? */
    bool           overstrike;		/* are we overstriking? */
    Dimension      screen_width;	/* screen dimensions in pixels */
    Dimension      screen_height;
    GC             gc[NGCS * 2],	/* standard, inverted GCs */
		   selgc[NGCS],		/* color selected text GCs */
		   mcgc,		/* monochrome block cursor GC */
		   ucgc,		/* unique-cursor-color cursor GC */
		   invucgc,		/* inverse ucgc */
		   clrselgc;		/* selected clearing GC */
    Font	   fid;
    XFontStruct   *font;
    char_dims_t	   dims;
    bool           standard_font;
    bool	   extended_3270font;
    bool	   full_apl_font;
    bool	   font_16bit;
    bool	   funky_font;
    bool           copied;
    bool	   unicode_font;
    bool           obscured;
    int		   d8_ix;
    unsigned long  odd_width[256 / BPW];
    unsigned long  odd_lbearing[256 / BPW];
    XChar2b       *hx_text;
    int            nhx_text;

    dbcs_font_t   *dfd;		/* associated DBCS font descriptor */
};

extern struct scale {
    unsigned dpi;	/* display DPI */
    unsigned percent;	/* scale percent */
    bool clamped;	/* true if dpi/scale clamped to min/max */
    const char *via;	/* how scale was learned */
    char *efontname;	/* emulator fontname */
    Dimension font_height; /* target font height */
    bool switching;	/* true if switch in progress (force efontname to be used) */
} scale;
extern struct sstate nss;
extern struct sstate *ss;
extern bool allow_resize;

bool charset_in_reqd(const char *charset, const char *reqd);

#endif /*]*/
