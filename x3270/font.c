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
 *	font.c
 *		Font support.
 */

#include "globals.h"
#include "xglobals.h"

#include <assert.h>
#include <X11/Xatom.h>

#include "actions.h"
#include "display8.h"
#include "font_family.h"
#include "names.h"
#include "popups.h"
#include "resources.h"
#include "scale.h"
#include "screen.h"
#include "trace.h"
#include "txa.h"
#include "utils.h"
#include "varbuf.h"
#include "xactions.h"
#include "xappres.h"
#include "xscreen.h"
#include "xscreen_private.h"

#include "font.h"
#include "font_private.h"

#define MAX_FONTS	50000

/* Globals */
bool		efont_changed = false;
struct font_list *font_list = (struct font_list *) NULL;
int             font_count = 0;
int             resource_font_count = 0;
struct font_family *font_families = (struct font_family *) NULL;
int             font_family_count = 0;
char	       *efontname;
char           *efont_charset;
char           *efont_charset_dbcs;
unsigned long	efont_scale_size = 0UL;
bool		efont_is_scalable = false;
bool		efont_is_iterable = false;
char	       *full_efontname;
char	       *full_efontname_dbcs;
struct drc     *drc;
struct rsfont  *resource_rsfonts;

/* Statics */
static struct font_list *font_last = (struct font_list *) NULL;

#define DEFAULT_CHAR(f) (((f)->default_char >= (f)->min_char_or_byte2 && \
			  (f)->default_char <= (f)->max_char_or_byte2)? \
			    (f)->default_char: 32)
#define WHICH_CHAR(f, n) (((n) < (f)->min_char_or_byte2 || \
			   (n) > (f)->max_char_or_byte2)? \
			    DEFAULT_CHAR(f) : (n))
#define PER_CHAR(f, n)	((f)->per_char[WHICH_CHAR(f, n) - (f)->min_char_or_byte2])

/* Dumb font cache. */
typedef struct dfc {
    struct dfc *next;
    char *name;
    char *weight;
    int pixelsize;
    char *spacing;
    char *charset;
    bool good;
    int split_count;
    split_t split;
    bool scalable_instance;
} dfc_t;
static dfc_t *dfc = NULL, *dfc_last = NULL;
static bool have_3270_fonts;

static void set_font_globals(XFontStruct *f, const char *ef, const char *fef, Font ff, bool is_dbcs,
	struct sstate *sbcsp, dbcs_font_t *dbcsp, bool ignore_charset);
static char *lff_single(const char *name, const char *reqd_display_charset, bool is_dbcs, struct sstate *sbcsp,
	dbcs_font_t *dbcsp);
static const char *find_partial_efont(const char *selector, const char *reqd_display_charset, bool any_charset);
static const char *dfc_search_family(const char *charset, dfc_t **dfc, void **cookie);
static void check_scalable_iterable(const char *why, const char *font_name, bool *scalable, bool *iterable);
static char *find_variant(const char *font_name, bool bigger);
static drc_t *generate_scalable(const char *key);
static char **dfc_find(const char *wildname, int max, int *num_matches);

/* Resource-defined resize fonts. */

/* Smallest and largest font sizes searched for scalable fonts. */
#define F_MIN	2
#define F_MAX	100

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
void
init_readable(void)
{
    const char **names = scaled_font_names();
    for (int n = 0; names[n] != NULL; n++) {
	const char *name = names[n];
        const char *xxx = strstr(name, HEIGHT_PLACEHOLDER);
	bool scalable = false;

	if (xxx == NULL) {
	    vtrace(TC_UI, "init_readable: %s has no %s\n", name, HEIGHT_PLACEHOLDER);
	    continue;
	}
	const char *scalable_name = txAsprintf("%.*s0%s", (int)(xxx - name), name, xxx + strlen(HEIGHT_PLACEHOLDER));
	int count;
	char **matches = dfc_find(scalable_name, 1, &count);
	if (matches != NULL) {
	    XtFree((XtPointer)matches);
	    scalable = true;
	}
	const char *any_name = txAsprintf("%.*s*%s", (int)(xxx - name), name, xxx + strlen(HEIGHT_PLACEHOLDER));
	matches = dfc_find(any_name, MAX_FONTS, &count);
	if (matches == NULL) {
	    vtrace(TC_UI, "init_readable: %s does not exist\n", name);
	    continue;
	}

	/* Walk the list. */
	unsigned *sizes = NULL;
	unsigned sizes_count = 0;
	sizes = (unsigned *)XtMalloc(count);
	int last_pixelsize = -1;
	for (int i = 0; i < count; i++) {
	    split_t res;
	    split_xlfd(matches[i], res);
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

	XtFree((XtPointer)matches);
	vtrace(TC_UI, "init_readable: %s%s", name, scalable? " scalable": "");
	if (sizes_count > 0) {
	    for (unsigned i = 0; i < sizes_count; i++) {
		vtrace(TC_UI, " %u", sizes[i]);
	    }
	    scale_set_sizes(n, sizes, sizes_count);
	}
	vtrace(TC_UI, "\n");
    }
}

/* Split a font name into parts. */
int
split_xlfd(const char *name, split_t res)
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

/*
 * Make the emulator font bigger or smaller.
 */
void
StepEfont_xaction(Widget w, XEvent *event, String *params, Cardinal *num_params)
{
    bool bigger;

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
	vtrace(TC_UI, AnStepEfont "(): resize not allowed\n");
	return;
    }
    if (!screen_safe_to_reconfigure()) {
	vtrace(TC_UI, AnStepEfont "(): not safe to reconfigure, suppressing\n");
	return;
    }

    /*
     * Check if this is possible at all.
     * Note that if we are running a 3270 font, we assume we have a set of 3270
     * resize fonts with at least one member in it.
     */
    if (nss.standard_font) {
	if (!efont_scale_size) {
	    vtrace(TC_UI, AnStepEfont "(): font is not scalable\n");
	    return;
	}
	if (!bigger && efont_scale_size <= 2UL) {
	    vtrace(TC_UI, AnStepEfont "(): scale limit reached\n");
	    return;
	}
    }

    const char *new_font_name = NULL;
    if (dbcs || !nss.standard_font) {
	/* Use the resource-defined fonts. */
	int best_area = -1;
	int current_area = *char_width * *char_height;
	struct rsfont *best_r = NULL;

	for (struct rsfont *r = resource_rsfonts; r != NULL; r = r->next) {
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
	    vtrace(TC_UI, AnStepEfont "(): No better candidate\n");
	    return;
	}

	/* Switch. */
	new_font_name = best_r->desc.name;
    } else {
	/* Try rescaling the current font. */
	if (efont_is_scalable) {
	    split_t res;
	    varbuf_t r;
	    char *dash = "";
	    unsigned long new_font_size = bigger?
		efont_scale_size + 1UL:
		efont_scale_size - 1UL;

	    split_xlfd(full_efontname, res);
	    vb_init(&r);
	    for (int i = 0; i < XLFD_NUM_FIELDS; i++) {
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
	    /* Iterable. */
	    new_font_name = find_variant(full_efontname, bigger);
	    if (new_font_name == NULL) {
		vtrace(TC_UI, AnStepEfont "(): no better candidate\n");
		return;
	    }
	}
    }

    if (new_font_name != NULL) {
	vtrace(TC_UI, AnStepEfont "(): Switching to %s\n", new_font_name);
	screen_newfont(new_font_name, true, false);
    }
    return;

param_error:
    popup_an_error("Usage: " AnStepEfont "(" KwBigger "|" KwSmaller ")");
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
void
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

/**
 * @brief Load and query a font.
 *
 * @param[in] font_names		Font names
 * @param[in] reqd_display_charsets	Required charsets
 * @param[out] sbcsp			Returned SBCS font info
 * @param[out] dbcsp			Returned DBCS font info
 *
 * @returns NULL (okay) or an error message.
 */
char *
load_fixed_font(const char *font_names, const char *reqd_display_charsets, struct sstate *sbcsp, dbcs_font_t *dbcsp)
{
    int num_names = 1, num_cs = 1;
    char *font_name1 = NULL, *font_name2 = NULL;
    char *charset1 = NULL, *charset2 = NULL;
    char *r;
    struct sstate temp_sbcs;
    dbcs_font_t temp_dbcs;
    bool greeked_dbcs = false;

#if defined(DEBUG_FONTPICK) /*[*/
    fprintf(stderr, "load_fixed_font(\"%s", \"%s\")\n",
	    font_names? font_names: "*", reqd_display_charsets);
#endif /*]*/

    /* Split out the character sets and font names. */
    num_cs = split_dbcs_resource(reqd_display_charsets, '+', &charset1, &charset2);
    assert(num_cs == 1 || num_cs == 2);

    if (font_names != NULL) {
	num_names = split_dbcs_resource(font_names, '+', &font_name1, &font_name2);
	if (num_names > num_cs) {
	    r = NewString("Too many font names");
	    goto done;
	}
	if (num_names < 1) {
	    r = NewString("Missing or empty font name");
	    goto done;
	}
	greeked_dbcs = num_names == 2 && !strcmp(font_name2, "-");
    } else {
	num_names = num_cs;
    }
    if (num_names < num_cs) {
	r = NewString("Must specify two font names (SBCS+DBCS)");
	goto done;
    }

    /* Save the current contents of the font descriptors. */
    memcpy(&temp_sbcs, sbcsp, sizeof(struct sstate));
    memcpy(&temp_dbcs, dbcsp, sizeof(dbcs_font_t));

    /* If there's a DBCS font, load that first. */
    if (font_name2 != NULL && !greeked_dbcs) {
	/* Load the DBCS font. */
	r = lff_single(font_name2, charset2, true, NULL, &temp_dbcs);
	if (r != NULL) {
	    goto done;
	}
    }

    /* Load the SBCS font. */
    r = lff_single(font_name1, charset1, false, &temp_sbcs, NULL);
    if (r != NULL) {
	goto done;
    }

    /* Success. */

    /* Copy the results out. */
    memcpy(sbcsp, &temp_sbcs, sizeof(struct sstate));
    memcpy(dbcsp, &temp_dbcs, sizeof(dbcs_font_t));

    /* Set the 'dbcs' global and either link SBCS to DBCS or close DBCS. */
    bool close_dbcs = false;
    if (num_cs == 2) {
	/* DBCS */
	dbcs = true;
	if (num_names == 2 && !greeked_dbcs) {
	    sbcsp->dfd = dbcsp;
	} else {
	    vtrace(TC_UI, "Greeking the SBCS font to draw DBCS characters\n");
	    close_dbcs = true;
	}
    } else {
	/* SBCS */
	dbcs = false;
	close_dbcs = true;
    }
    if (close_dbcs) {
	font_detach_dbcs(sbcsp);
    }

done:
    /* Free the split-out names and return the final result. */
    Free(font_name1);
    Free(font_name2);
    Free(charset1);
    Free(charset2);
    return r;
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

    if (split_xlfd(font_name, res) != XLFD_NUM_FIELDS) {
	return false;
    }
    for (i = 0; i < nfields; i++) {
	if (strcasecmp(res[first + i], fields[i])) {
	    return false;
	}
    }
    if ((XLFD_WEIGHT - first >= nfields && strcasecmp(res[XLFD_WEIGHT], "medium")) ||
	    (XLFD_SLANT - first >= nfields && strcasecmp(res[XLFD_SLANT], "r")) ||
	    (XLFD_SETWIDTH - first >= nfields && strcasecmp(res[XLFD_SETWIDTH], "normal")) ||
	    (XLFD_ADDSTYLE - first >= nfields && strcasecmp(res[XLFD_ADDSTYLE], ""))) {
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

    split_xlfd(font_name, res);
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
 * @brief Rank a partial-selector candidate's character set.
 *
 * @param[in] charset	Candidate character set
 * @param[in] reqd	Required display character set list
 * @param[in] any_charset	true to allow any character set to be found
 *
 * @return -1 if incompatible, otherwise a lower-is-better rank
 */
static int
partial_charset_rank(const char *charset, const char *reqd, bool any_charset)
{
    /*
     * The rank is the order that 'charset' appears in 'reqd'.
     * If any_charset is set, this function can also return values for character sets that
     * don't appear in 'reqd', with the following precedence:
     *  +1 iso10646-1
     *  +2 iso8859-1
     *  +3 any other character set
     */
    char *r = NewString(reqd);
    txdFree(r);

    char *str = r;
    char *tok;
    int order = 0;
    int ret = -1;

    while ((tok = strtok(str, ",")) != NULL) {
	str = NULL;
	if (!strcasecmp(charset, tok)) {
	    ret = order;
	}
	order++;
    }
    if (ret >= 0) {
	return ret;
    }
    if (!any_charset) {
	return -1;
    }
    if (!strcasecmp(charset, "iso10646-1")) {
	return order;
    }
    if (!strcasecmp(charset, "iso8859-1")) {
	return order + 1;
    }
    return order + 2;
}

/**
 * @brief Find the best partial-selector candidate for one selector form.
 *
 * @param[in] fields			Selector fragments
 * @param[in] nfields			Number of selector fragments
 * @param[in] has_foundry		true if the first fragment denotes the foundry
 * @param[in] reqd_display_charset	Required display character set list
 * @param[in] any_charset		true to allow any character set to be found
 *
 * @return Selected font name, or NULL if none matches
 */
static const char *
find_partial_efont_pass(char **fields, unsigned nfields, bool has_foundry, const char *reqd_display_charset, bool any_charset)
{
    const char *best_scalable = NULL;
    const char *best_enumerated = NULL;
    const char *best_toobig_enumerated = NULL;
    int scalable_rank = 0;
    int enumerated_rank = 0;
    int enumerated_size = -1;
    int toobig_enumerated_rank = 0;
    int toobig_enumerated_size = -1;

    for (dfc_t *d = dfc; d != NULL; d = d->next) {
	if (!partial_efont_match(d->name, fields, nfields, has_foundry) || d->split_count != XLFD_NUM_FIELDS) {
	    continue;
	}
	int charset_rank = partial_charset_rank(d->charset, reqd_display_charset, any_charset);
	if (charset_rank < 0) {
	    continue;
	}
	bool scalable;
	drc_t *dr = find_populate_drc(d->name, "find_partial");
	assert(dr != NULL);
	scalable = dr->scalable;
	if (scalable) {
	    if (best_scalable == NULL || charset_rank < scalable_rank) {
		best_scalable = d->name;
		scalable_rank = charset_rank;
	    }
	}
	if (d->scalable_instance) {
	    continue;
	}
	int pixel_size = d->pixelsize;
	if (pixel_size <= (int)scale.font_height &&
		(best_enumerated == NULL || charset_rank < enumerated_rank ||
		 (charset_rank == enumerated_rank &&
		  pixel_size > enumerated_size))) {
	    best_enumerated = d->name;
	    enumerated_size = pixel_size;
	    enumerated_rank = charset_rank;
	}
	if (pixel_size > (int)scale.font_height &&
		(best_toobig_enumerated == NULL || charset_rank < toobig_enumerated_rank ||
		 (charset_rank == toobig_enumerated_rank &&
		  pixel_size < toobig_enumerated_size))) {
	    best_toobig_enumerated = d->name;
	    toobig_enumerated_size = pixel_size;
	    toobig_enumerated_rank = charset_rank;
	}
    }
    if (best_scalable != NULL) {
	return scaled_efont_name(best_scalable, scale.font_height);
    }
    if (best_enumerated != NULL) {
	return best_enumerated;
    }
    return best_toobig_enumerated;
}

/**
 * @brief Resolve a partial SBCS font selector.
 *
 * @param[in] selector			Partial selector
 * @param[in] reqd_display_charset	Required display character set list
 * @param[in] any_charset		true to allow any character set to be found
 *
 * @return Selected font name, or NULL if none matches
 */
static const char *
find_partial_efont(const char *selector, const char *reqd_display_charset, bool any_charset)
{
    char *copy = NewString(selector);
    char *fields[6];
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
	result = find_partial_efont_pass(fields, nfields, false, reqd_display_charset, any_charset);
    }
    if (result == NULL && nfields > 1) {
	result = find_partial_efont_pass(fields, nfields, true, reqd_display_charset, any_charset);
    }
    Free(copy);
    return result;
}

/*
 * Load and query one font.
 * Returns NULL (okay) or an error message.
 */
static char *
lff_single(const char *name, const char *reqd_display_charset, bool is_dbcs, struct sstate *sbcsp, dbcs_font_t *dbcsp)
{
    XFontStruct *g;
    const char *best = NULL;
    const char *partial = NULL;
    bool ignore_charset = false;

    if (name && *name == '!') {
	ignore_charset = true;
	name++;
    }

    vtrace(TC_UI, "loading %s cs %s %s\n",
	    name? name: "(wild)",
	    reqd_display_charset, is_dbcs? "dbcs": "sbcs");

    const char *fail = ut_getenv("FAILFONT");
    if (fail != NULL && !strcasecmp(name, fail)) {
	return NewString("Forced font load failure");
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
	    if (is_dbcs || (partial = find_partial_efont(name, reqd_display_charset, ignore_charset)) == NULL) {
		return Asprintf("Font %s:\nNo matching font found", scatv(name));
	    }
	    /* We trust that the font found by find_partial_efont() is usable. */
	    best = partial;
	    goto load;
	}
	if (!ignore_charset) {
	    split_t split;
	    if (split_xlfd(name, split) == XLFD_NUM_FIELDS) {
		/* Infer the properties from the XLFD. */
		XFreeFontInfo(names, f, count);
		if (strcasecmp(split[XLFD_SPACING], "c") && strcasecmp(split[XLFD_SPACING], "m")) {
		    return Asprintf("Font %s\nhas invalid spacing property '%s'", scatv(name), split[XLFD_SPACING]);
		}
		const char *encoding = txAsprintf("%s-%s", split[XLFD_REGISTRY], split[XLFD_ENCODING]);
		if (!charset_in_reqd(encoding, reqd_display_charset)) {
		    return Asprintf("Font %s\nimplements %s, not %s\n", scatv(name), encoding, reqd_display_charset);
		}
	    } else {
		/* Inspect the actual properties. */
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
	    }
	}

	best = name;
    } else {
	void *cookie;
	dfc_t *d;
	int best_pixel_size = 0;
	char *best_weight = NULL;

	cookie = NULL;
	while (dfc_search_family(reqd_display_charset, &d, &cookie)) {
	    if (best == NULL ||
		(labs(d->pixelsize - scale.font_height) <
		 labs(best_pixel_size - scale.font_height)) ||
		(best_weight == NULL ||
		 (!strcasecmp(best_weight, "bold") &&
		  strcasecmp(d->weight, "bold")))) {
		best = d->name;
		best_weight = d->weight;
		best_pixel_size = d->pixelsize;
	    }
	}
	if (best == NULL) {
	    return Asprintf("No %s fonts found", reqd_display_charset);
	}
    }

load:
    g = XLoadQueryFont(display, best);
    if (g == NULL) {
	return Asprintf("Font %s\ncould not be loaded", scatv(best));
    }

    /* For standard fonts, check the basic ASCII-7 range. */
    if (strncmp(best, "3270", 4) && g->per_char != NULL) {
	for (unsigned i = '!'; i <= '~'; i++) {
	    if (PER_CHAR(g, i).width == 0) {
		XFreeFontInfo(NULL, g, 1);
		return Asprintf("Font %s\nis missing '%c' (0x%x)", best, i, i);
	    }
	}
    }

    set_font_globals(g, best, best, g->fid, is_dbcs, sbcsp, dbcsp, ignore_charset);
    return NULL;
}

/*
 * Set globals based on font name and info
 */
static void
set_font_globals(XFontStruct *f, const char *ef, const char *fef, Font ff,
	bool is_dbcs, struct sstate *sbcsp, dbcs_font_t *dbcsp, bool ignore_charset)
{
    unsigned long svalue;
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
	dbcsp->font_struct = f;
	dbcsp->fid = f->fid;
	dbcsp->unicode = !strcasecmp(family_name, "iso10646");
	dbcsp->dims.width   = dbcsp->dims.base_width   = fCHAR_WIDTH(f);
	dbcsp->dims.height  = dbcsp->dims.base_height  = fCHAR_HEIGHT(f);
	dbcsp->dims.ascent  = dbcsp->dims.base_ascent  = f->max_bounds.ascent;
	dbcsp->dims.descent = dbcsp->dims.base_descent = f->max_bounds.descent;
	dbcsp->d16_ix = display16_init(font_charset);
	dbcsp->dims.has_xtra_width = false;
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

    drc_t *dr = find_populate_drc(full_efontname, "set_font_globals");
    assert(dr != NULL);
    efont_is_scalable = dr->scalable;
    efont_is_iterable = !dr->scalable && dr->iterable;

    if (efont_is_scalable) {
	vtrace(TC_UI, "%s is scalable\n", ef);
    } else if (efont_is_iterable) {
	vtrace(TC_UI, "%s is iterable\n", ef);
    } else {
	vtrace(TC_UI, "%s cannot be resized\n", ef);
    }
    efont_scale_size = (efont_is_scalable || efont_is_iterable)? pixel_size: 0;

    /* Set the dimensions. */
    sbcsp->dims.width   = sbcsp->dims.base_width   = fCHAR_WIDTH(f);
    sbcsp->dims.height  = sbcsp->dims.base_height  = fCHAR_HEIGHT(f);
    sbcsp->dims.ascent  = sbcsp->dims.base_ascent  = f->ascent;
    sbcsp->dims.descent = sbcsp->dims.base_descent = f->descent;
    sbcsp->dims.has_xtra_width = false;

    if (sbcsp->font != NULL) {
	XFreeFontInfo(NULL, sbcsp->font, 1);
    }
    sbcsp->font = f;
    sbcsp->fid = ff;

    /* Figure out if this is a 3270 font, or a standard X font. */
    if (XGetFontProperty(f, XA_FAMILY_NAME, &svalue)) {
	sbcsp->standard_font = (Atom) svalue != a_3270;
    } else if (!strncmp(efontname, "3270", 4)) {
	sbcsp->standard_font = false;
    } else {
	sbcsp->standard_font = true;
    }

    /* Set other globals. */
    if (sbcsp->standard_font) {
	sbcsp->extended_3270font = false;
	sbcsp->full_apl_font = false;
	sbcsp->font_16bit = (f->max_byte1 > 0);
	sbcsp->d8_ix = display8_init(ignore_charset? ASCII7: font_charset);
    } else {
	sbcsp->extended_3270font = f->max_byte1 > 0 || f->max_char_or_byte2 > 255;
	sbcsp->full_apl_font = true;
	sbcsp->font_16bit = false;
	sbcsp->d8_ix = display8_init(font_charset);
    }
    sbcsp->unicode_font = !strcasecmp(family_name, "iso10646");
    Free(family_name);

    /* See if this font has any unusually-shaped characters. */
    INIT_ODD(sbcsp->odd_width);
    INIT_ODD(sbcsp->odd_lbearing);
    sbcsp->funky_font = false;
    if (!sbcsp->extended_3270font && f->per_char != NULL) {
	for (unsigned i = 0; i < 256; i++) {
	    if (PER_CHAR(f, i).width == 0 &&
		(PER_CHAR(f, i).rbearing |
		 PER_CHAR(f, i).lbearing |
		 PER_CHAR(f, i).ascent |
		 PER_CHAR(f, i).descent) == 0) {
		/* Missing character. */
		continue;
	    }

	    if (PER_CHAR(f, i).width != f->max_bounds.width) {
		SET_ODD(sbcsp->odd_width, i);
		sbcsp->funky_font = true;
	    }
	    if (PER_CHAR(f, i).lbearing < 0) {
		SET_ODD(sbcsp->odd_lbearing, i);
		sbcsp->funky_font = true;
	    }
	}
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
 * Initialize the active icon font information.
 */
void
aicon_font_init(struct sstate *issp, XFontStruct **ailabel_font, Dimension *aicon_label_height)
{
    if (!xappres.active_icon) {
	xappres.label_icon = False;
	return;
    }

    int count;
    XFontStruct *f;
    char **matches = XListFontsWithInfo(display, xappres.icon_font, 1, &count, &f);
    if (matches == NULL) {
	popup_an_error("No font %s \"%s\"\nactiveIcon will not work",
		ResIconFont, xappres.icon_font);
	xappres.active_icon = False;
	return;
    }

    Font ff = XLoadFont(display, matches[0]);
    (void) memset(issp, 0, sizeof(struct sstate));
    issp->dims.width   = issp->dims.base_width   = fCHAR_WIDTH(f);
    issp->dims.height  = issp->dims.base_height  = fCHAR_HEIGHT(f);
    issp->dims.ascent  = issp->dims.base_ascent  = f->ascent;
    issp->dims.descent = issp->dims.base_descent = f->ascent;
    issp->fid = ff;
    issp->font = f;
    issp->standard_font = true;
    issp->obscured = true;
    issp->d8_ix = display8_init(ASCII7);
    if (xappres.label_icon) {
	matches = XListFontsWithInfo(display, xappres.icon_label_font, 1,
		&count, ailabel_font);
	if (matches == NULL) {
	    popup_an_error("Cannot load %s \"%s\" font\nlabelIcon will not "
		    "work", ResIconLabelFont, xappres.icon_label_font);
	    xappres.label_icon = False;
	    return;
	}
	(*ailabel_font)->fid = XLoadFont(display, matches[0]);
	*aicon_label_height = fCHAR_HEIGHT(*ailabel_font) + 2;
    }
    INIT_ODD(issp->odd_width);
    INIT_ODD(issp->odd_lbearing);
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
void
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

	    vtrace(TC_UI, "init_fonts_from_resources: parsing %s\n", line);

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
	    matches = dfc_find(NO_BANG(fcopy), 1, &count);
	    if (matches == NULL) {
		vtrace(TC_UI, "init_fonts_from_resources: no such font %s\n", NO_BANG(fcopy));
		continue;
	    }
	    XtFree((XtPointer)matches);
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
		vtrace(TC_UI, "init_fonts_from_resources: no such font %s\n", font);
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
		    vtrace(TC_UI, "init_fonts_from_resources: no such font %s\n", plus + 1);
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
    const char *fx = find_partial_efont("fixed-medium-r-normal", "iso10646-1", false);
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
find_next_variant(const char *font_name, dfc_t **dp, int *size)
{
    /* Split out the fields for this font. */
    split_t split;
    split_xlfd(font_name, split);

    for (dfc_t *d = *dp? (*dp)->next: dfc; d != NULL; d = d->next) {
	bool matches = true;
	int i;

	if (!strcasecmp(font_name, d->name) || !d->good) {
	    continue;
	}
	if (d->scalable_instance) {
	    /* A scalable instance is not a variant. */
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
		if (strcasecmp(split[i], d->split[i])) {
		    matches = false;
		}
		break;
	    }
	}
	if (matches) {
	    *size = d->pixelsize;
	    *dp = d;
	    return d->name;
	}
    }

    /* No more. */
    *size = 0;
    *dp = NULL;
    return NULL;
}

/* Generate the variants of a non-scalable font. */
struct rsfont *
generate_non_scalable(const char *fontname, const char *key)
{
    struct rsfont *rdyn = NULL;
    struct rsfont *rlast = NULL;
    char *next_name;
    dfc_t *x = NULL;
    int p;
    drc_t *dr;

    int n_added = 0;
    while ((next_name = find_next_variant(fontname, &x, &p)) != NULL) {
	int count;
	XFontStruct *fs;
	char **matches;

	matches = XListFontsWithInfo(display, next_name, 1, &count, &fs);
	if (matches == NULL) {
	    continue;
	}

	/*
	 * Make sure the font is sane.
	 * Note tht the XFontStruct returned by XListFontsWithInfo is not complete -- we need
	 * to do an XLoadQueryFont to get all of it.
	 */
	XFontStruct *g = XLoadQueryFont(display, next_name);
	if (g->per_char != NULL) {
	    bool failed_per_char = false;
	    for (unsigned i = '!'; !failed_per_char && i <= '~'; i++) {
		if (PER_CHAR(g, i).width == 0) {
		    vtrace(TC_UI, "generate_non_scalable: font %s is missing '%c' (0x%x), omitting\n", next_name, i, i);
		    failed_per_char = true;
		}
	    }
	    if (failed_per_char) {
		XFreeFontInfo(NULL, g, 1);
		XFreeFontInfo(matches, fs, count);
		continue;
	    }
	}
	XFreeFontInfo(NULL, g, 1);

	struct rsfont *r = (struct rsfont *)XtCalloc(1, sizeof(*r));
	r->desc.name = XtNewString(next_name);
	r->desc.width = fCHAR_WIDTH(fs);
	r->desc.height = fCHAR_HEIGHT(fs);
	r->desc.descent = fs->descent;
	unsigned long svalue;
	if (XGetFontProperty(fs, a_pixel_size, &svalue)) {
	    r->desc.pixelsize = svalue;
	}
	XFreeFontInfo(matches, fs, count);

	/* Add it to end of the list. */
	r->next = NULL;
	if (rlast != NULL) {
	    rlast->next = r;
	} else {
	    rdyn = r;
	}
	rlast = r;
	n_added++;
    }

    /* Add the list to the cache. */
    vtrace(TC_UI, "generate_non_scalable: adding %s with %d font(s)\n", key, n_added);
    dr = (drc_t *)Malloc(sizeof(drc_t));
    dr->key = NewString(key);
    dr->scalable = false;
    dr->iterable = n_added > 1;
    dr->u.rsfonts = rdyn;
    dr->next = drc;
    drc = dr;

    /* That's our candidate list. */
    return rdyn;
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

    split_xlfd(full_efontname, res);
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
struct rsfont_desc *
search_scalable(drc_t *dr, scale_goal_t goal)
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
	    vtrace(TC_UI, ";");
	} else {
	    vtrace(TC_UI, " search_scalable(");
	    if (goal.mode == USE_HEIGHT) {
		vtrace(TC_UI, "%d", goal.u.target_height);
	    }
	    vtrace(TC_UI, "):");
	}
	vtrace(TC_UI, " [%d %d %d]", low_bound, current, high_bound);
	any = true;
	if ((r = dr->u.rsfont_descs[current]) == NULL) {
	    /* This is a new size. */
	    r = allocate_rsfont(current);
	    if (r != NULL) {
		vtrace(TC_UI, "*");
		dr->u.rsfont_descs[current] = r;
	    } else {
		vtrace(TC_UI, " no font\n");
		return NULL;
	    }
	}
	if (goal.mode == USE_AREA) {
	    compute_area(r);
	}

	bool too_big = goal.mode == USE_HEIGHT?
	    (r->pixelsize > goal.u.target_height):
	    (r->total_width > goal.u.area.width || r->total_height > goal.u.area.height);

	if (too_big) {
	    /* Too big. */
	    vtrace(TC_UI, " too big");
	    if (current == F_MIN) {
		/* Nothing fits. */
		vtrace(TC_UI, ", nothing fits -> %d\n", current);
		return r;
	    }

	    /* Search down. */
	    cnext = current - (current - low_bound) / 2;
	    if (cnext == current) {
		vtrace(TC_UI, ", can't to go down");
		current = F_MIN;
		continue;
	    }
	    high_bound = current;
	    current = cnext;
	    continue;
	}

	vtrace(TC_UI, " not too big");
	best = r;

	/* Try going up to see if we can do better. */
	cnext = current + (high_bound - current) / 2;
	if (cnext == current) {
	    vtrace(TC_UI, ", can't go up -> %d\n", current);
	    return r;
	}
	low_bound = current - 1;
	current = cnext;
    }

    return best;
}

/**
 * @brief Add a scalable font entry to the drc.
 *
 * @param[in] key	Cache key
 *
 * @returns new drc entry
 */
static drc_t *
generate_scalable(const char *key)
{
    drc_t *dr;

    vtrace(TC_UI, "generate_scalable: adding %s\n", key);

    /* Add to the cache. */
    dr = (drc_t *)Malloc(sizeof(drc_t));
    dr->key = NewString(key);
    dr->scalable = true;
    dr->iterable = false;
    dr->u.rsfont_descs = Calloc(F_MAX + 1, sizeof(struct rsfont_desc *));
    dr->next = drc;
    drc = dr;

    return dr;
}

/* Generate a resize cache for a scalable font, and search it. */
struct rsfont_desc *
generate_and_search_scalable(const char *key, scale_goal_t goal)
{
    /* Add to the cache. */
    drc_t *dr = generate_scalable(key);

    /* Search the list. */
    return search_scalable(dr, goal);
}

/**
 * @brief Find a drc entry, given a font name.
 *
 * @param[in] fontnme	Font name
 * @param[out] keyp	Returned drc key -- even if this function returns NULL
 *
 * @returns drc entry, or NULL.
 */
drc_t *
find_drc(const char *fontname, const char **keyp)
{
    /* Construct the cache key. */
    split_t res;
    split_xlfd(fontname, res);
    varbuf_t rv;
    vb_init(&rv);
    char *dash = "";
    for (int i = 0; i < XLFD_PIXELSIZE; i++) {
	vb_appendf(&rv, "%s%s", dash, res[i]);
	dash = "-";
    }
    vb_appendf(&rv, "-%s-%s", res[XLFD_REGISTRY], res[XLFD_ENCODING]);
    const char *key = txdFree(vb_consume(&rv));
    *keyp = key;

    /* Seach for a match. */
    for (drc_t *dr = drc; dr != NULL; dr = dr->next) {
	if (!strcasecmp(key, dr->key)) {
	    return dr;
	}
    }
    return NULL;
}

/**
 * @brief Find and (if need be) populate a drc entry, given a font name.
 *
 * @param[in] fontname	Font name
 * @param[in] why	Purpose for lookup
 *
 * @returns drc entry
 */
drc_t *
find_populate_drc(const char *fontname, const char *why)
{
    const char *key;
    drc_t *dr = find_drc(fontname, &key);
    if (dr != NULL) {
	return dr;
    }

    /* Create the entry. */
    bool scalable, iterable;
    check_scalable_iterable(why, fontname, &scalable, &iterable);
    if (scalable) {
	return generate_scalable(key);
    }

    /* We create a non-scalable entry even if the font isn't iterable. */
    generate_non_scalable(fontname, key);
    dr = find_drc(fontname, &key);
    assert(dr != NULL);
    return dr;
}

/**
 * @brief Find a scaled non-3270 font for a new scale size.
 *
 * @returns Font name, or NULL.
 */
const char *
resize_font_for_scale(void)
{
    if (nss.standard_font && !efont_scale_size) {
	return NULL;
    }

    /* Search. */
    struct rsfont_desc *best = NULL;
    struct rsfont *rcand = NULL;
    if (!dbcs && nss.standard_font) {
	const char *key;
	drc_t *dr = find_drc(full_efontname, &key);
	if (dr != NULL) {
	    if (dr->scalable) {
		vtrace(TC_UI, "Found scalable font %s in drc\n", dr->key);
		scale_goal_t goal = { .mode = USE_HEIGHT, .u.target_height = scale.font_height };
		best = search_scalable(dr, goal);
	    } else {
		vtrace(TC_UI, "Found non-scalable font %s in drc\n", dr->key);
		rcand = dr->u.rsfonts;
	    }
	} else {
	    if (efont_is_scalable) {
		scale_goal_t goal = { .mode = USE_HEIGHT, .u.target_height = scale.font_height };
		best = generate_and_search_scalable(key, goal);
	    } else {
		rcand = generate_non_scalable(full_efontname, key);
	    }
	}
    } else {
	rcand = resource_rsfonts;
    }

    /* Find the font with the largest height that fits within the rescaled height. */
    for (struct rsfont *r = rcand; r != (struct rsfont *) NULL; r = r->next) {
	if (r->desc.height < scale.font_height && (best == NULL || r->desc.height > best->height)) {
	    best = &r->desc;
	}
    }

    return best? best->name: NULL;
}

/* Initialize the dumb font cache. */
void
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
	int nf = split_xlfd(namelist[i], nl_arr);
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
	d->pixelsize = atoi(nl_arr[XLFD_PIXELSIZE]);
	d->spacing = NewString(nl_arr[XLFD_SPACING]);
	d->charset = Asprintf("%s-%s", nl_arr[XLFD_REGISTRY], nl_arr[XLFD_ENCODING]);
	d->good = good;
	memcpy(&d->split, nl_arr, sizeof(split_t));
	d->split_count = nf;
	d->scalable_instance = !strcmp(nl_arr[XLFD_PIXELSIZE], "0") &&
			       !strcmp(nl_arr[XLFD_POINTSIZE], "0") &&
			       !strcmp(nl_arr[XLFD_AVGWIDTH],  "0");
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
 * @brief Find the first match for a (possibly wild-carded) font name in the dfc.
 *
 * @param[in] wildname		Name with possible wild-cards
 * @param[in] max		Maximum number of matches
 * @param[out] num_matches	Returned number of matches
 *
 * @returns array of matches if found, NULL otherwise
 */
static char **
dfc_find(const char *wildname, int max, int *num_matches)
{
    split_t split;
    int split_count = split_xlfd(wildname, split);

    char **ret = (char **)NULL;
    *num_matches = 0;

    for (dfc_t *d = dfc; d != NULL && *num_matches < max; d = d->next) {
	if (d->split_count != split_count) {
	    continue;
	}
	bool matches = true;
	for (int i = 0; i < split_count; i++) {
	    if (strcmp(split[i], "*") && strcasecmp(split[i], d->split[i])) {
		matches = false;
		break;
	    }
	}
	if (matches) {
	    ret = (char **)XtRealloc((XtPointer)ret, ++(*num_matches) * sizeof(char *));
	    ret[*num_matches - 1] = d->name;
	}
    }
    return ret;
}

/**
 * @brief Check if a font is scalable or iterable.
 *
 * @param[in] why		Source of call
 * @param[in] font_name		Font name
 * @param[out] scalable		Returned true if the font is scalable
 * @param[out] iterable		Returned true if the font iterable
 */
static void
check_scalable_iterable(const char *why, const char *font_name, bool *scalable, bool *iterable)
{
    /*
     * The definition of a scalable font is that given the name returned by the
     * FONT property, there exists a font with 0 values for PIXELSIZE, POINTSIZE
     * and AVGWIDTH, and possibly RESX and REXY as well.
     *
     * This function prefers size variants over allegedly-scalable fonts, based on the
     * observation that fonts which offer both are generally unreadable in any size
     * except the ones explicitly enumerated.
     */

    split_t res;
    split_xlfd(font_name, res);

    int skip = 0;
    int chop = 0;
    for (int i = 0; i < XLFD_PIXELSIZE; i++) {
            skip += 1 + strlen(res[i]);
        }
        chop = 2 + strlen(res[XLFD_REGISTRY]) + strlen(res[XLFD_ENCODING]);

    bool see_scalable = false;
    int variant_count = 0;

    for (dfc_t *d = dfc; d != NULL; d = d->next) {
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
	    vtrace(TC_UI, "check(%s): got %.*s%s\n", why,
		    (int)(strlen(d->name) - skip - chop), d->name + skip,
		    d->scalable_instance? " (scalable)": "");
	    if (d->scalable_instance) {
		see_scalable = true;
	    } else {
		variant_count++;
	    }
	}
    }

    vtrace(TC_UI, "check(%s): %s%s + %d variant(s)",
	    why,
	    font_name,
	    see_scalable? " scalable": "",
	    variant_count);

    *scalable = false;
    *iterable = false;
    if (variant_count > 1) {
	*iterable = true;
    } else if (see_scalable) {
	*scalable = true;
    }
    vtrace(TC_UI, " -> %s\n", *scalable? "scalable": (*iterable? "iterable": "singleton"));
}

/*
 * Find a bigger or smaller variant of a font.
 * Returns the font name, or NULL.
 */
static char *
find_variant(const char *font_name, bool bigger)
{
    /* Split out the fields for this font and find its size. */
    split_t res;
    split_xlfd(font_name, res);
    int psize = atoi(res[XLFD_PIXELSIZE]);

    /* Find or create the resize cache entry for this font. */
    drc_t *dr = find_populate_drc(font_name, "find_variant");
    assert(dr != NULL);

    /* Find the best match. */
    int best_psize = -1;
    char *best_name = NULL;
    for (struct rsfont *rs = dr->u.rsfonts; rs != NULL; rs = rs->next) {
	int p = rs->desc.pixelsize;
	if (( bigger && (p > psize && (best_psize < 0 || p < best_psize))) ||
	    (!bigger && (p < psize && (best_psize < 0 || p > best_psize)))) {
		best_name = rs->desc.name;
		best_psize = p;
	}
    }

    return best_name;
}

/**
 * @brief Trace the adjustments made to match DBCS and DBCS font sizes.
 *
 * @param[in] which	Which font is being adjusted
 * @param[in] dims	Character dimensions
 */
static void
trace_adjustments(const char *which, char_dims_t *dims)
{
    varbuf_t r;
    vb_init(&r);

    const char *pfx = txAsprintf("Adjusting %s font", which);
    if (dims->width > dims->base_width) {
	vb_appendf(&r, "%s width +%d", pfx, dims->width - dims->base_width);
	pfx = "";
    }
    if (dims->ascent > dims->base_ascent) {
	vb_appendf(&r, "%s ascent +%d", pfx, dims->ascent - dims->base_ascent);
	pfx = "";
    }
    if (dims->descent > dims->base_descent) {
	vb_appendf(&r, "%s descent +%d", pfx, dims->descent - dims->base_descent);
	pfx = "";
    }
    if (vb_len(&r) > 0) {
	char *s = vb_consume(&r);
	vtrace(TC_UI, "%s\n", s);
	Free(s);
    }
}

/**
 * @brief Calibrate (or recalibrate) SBCS+DBCS font sizes.
 *
 * @param[in,out] sbcsp	SBCS font state
 */
void
font_match_sizes(struct sstate *sbcsp)
{
    /* Reset SBCS adjustments. */
    sbcsp->dims.width   = sbcsp->dims.base_width;
    sbcsp->dims.height  = sbcsp->dims.base_height;
    sbcsp->dims.ascent  = sbcsp->dims.base_ascent;
    sbcsp->dims.descent = sbcsp->dims.base_descent;
    sbcsp->dims.has_xtra_width = false;

    dbcs_font_t *dbcsp;
    if (dbcs && (dbcsp = sbcsp->dfd) != NULL) {
	/* Reset DBCS adjustments. */
	dbcsp->dims.width   = dbcsp->dims.base_width;
	dbcsp->dims.height  = dbcsp->dims.base_height;
	dbcsp->dims.ascent  = dbcsp->dims.base_ascent;
	dbcsp->dims.descent = dbcsp->dims.base_descent;
	dbcsp->dims.has_xtra_width = false;

	/* Compute width difference. */
	int sbcs_xtra_width = 0;
	int dbcs_xtra_width = 0;
	int wdiff = (2 * sbcsp->dims.base_width) - dbcsp->dims.base_width;
	if (wdiff > 0) {
	    /* SBCS font is too wide. */
	    dbcs_xtra_width = wdiff;
	} else if (wdiff < 0) {
	    /* SBCS font is too narrow. */
	    if (wdiff % 2) {
		sbcs_xtra_width = (-wdiff) / 2 + 1;
		dbcs_xtra_width = 1;
	    } else {
		sbcs_xtra_width = (-wdiff) / 2;
	    }
	} else {
	    dbcs_xtra_width = sbcs_xtra_width = 0;
	}
	sbcsp->dims.width += sbcs_xtra_width;
	sbcsp->dims.has_xtra_width = sbcs_xtra_width != 0;
	dbcsp->dims.width += dbcs_xtra_width;
	dbcsp->dims.has_xtra_width = dbcs_xtra_width != 0;

	/*
	 * Compute height difference, doing ascent and descent
	 * separately.
	 */
	int adiff = sbcsp->dims.base_ascent - dbcsp->dims.base_ascent;
	if (adiff > 0) {
	    dbcsp->dims.ascent += adiff;
	    dbcsp->dims.height += adiff;
	} else if (adiff < 0) {
	    sbcsp->dims.ascent += -adiff;
	    sbcsp->dims.height += -adiff;
	}
	int ddiff = sbcsp->dims.base_descent - dbcsp->dims.base_descent;
	if (ddiff > 0) {
	    dbcsp->dims.descent += ddiff;
	    dbcsp->dims.height += ddiff;
	} else if (ddiff < 0) {
	    sbcsp->dims.descent += -ddiff;
	    sbcsp->dims.height += -ddiff;
	}

	if (trace_enabled(TC_UI)) {
	    trace_adjustments("SBCS", &sbcsp->dims);
	    trace_adjustments("DBCS", &dbcsp->dims);
	}
    }
}

/**
 * @brief Detach the DBCS font from the SBCS font and discard the DBCS font.
 *
 * @param[in,out] sbcsp	SBCS font state
 */
void
font_detach_dbcs(struct sstate *sbcsp)
{
    dbcs_font_t *dbcsp = sbcsp->dfd;
    if (dbcsp != NULL) {
	/* Wipe out the DBCS state. */
	vtrace(TC_UI, "Closing the DBCS font %s\n", full_efontname_dbcs);
	XFreeFontInfo(NULL, dbcsp->font_struct, 1);
	memset(dbcsp, 0, sizeof(dbcs_font_t));
	Replace(full_efontname_dbcs, NULL);
	Replace(efont_charset_dbcs, NULL);

	/* Detach the DBCS font from the SBCS font. */
	sbcsp->dfd = NULL;
    }
}

/**
 * Font module registration.
 */
void
font_register(void)
{
    static action_table_t font_actions[] = {
	{ AnSetFont,	SetFont_action, 	ACTION_KE },
    };

    /* Register our actions. */
    register_actions(font_actions, array_count(font_actions));
}
