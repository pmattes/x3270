/*
 * Copyright (c) 2026 Paul Mattes.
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
 *	font_private.h
 *		Font support.
 */

#if !defined(_FONT_PRIVATE_H_) /*[*/
# define _FONT_PRIVATE_H_ 1

# include "xlfd.h"
# include "xscreen_private.h"

# define INIT_ODD(odd)		memset(odd, '\0', sizeof(odd))
# define SET_ODD(odd, n)	(odd)[(n) / BPW] |= 1 << ((n) % BPW)
# define IS_ODD(odd, n)		((odd)[(n) / BPW] & 1 << ((n) % BPW))

typedef char split_t[XLFD_NUM_FIELDS][256];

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

/* Dynamic resize font cache. */
typedef struct drc {
    struct drc *next;
    char *key;		/* first 7 and last 2 properties */
    bool scalable;	/* true if font is scalable */
    bool iterable;	/* true if font is iterable */
    union {
	struct rsfont_desc **rsfont_descs; /* Array of rsfont_desc, if scalable */
	struct rsfont *rsfonts; /* Linked list of struct rsfont, if not scalable */
    } u;
} drc_t;

typedef struct {
    enum { USE_HEIGHT, USE_AREA } mode;
    union {
	int target_height;
	struct {
	    Dimension width, height;
	} area;
    } u;
} scale_goal_t;

extern struct drc *drc;
extern bool efont_is_scalable;
extern unsigned long efont_scale_size;
extern struct rsfont *resource_rsfonts;

drc_t *find_drc(const char *fontname, const char **keyp);
drc_t *find_populate_drc(const char *fontname, const char *why);
void aicon_font_init(struct sstate *iss, XFontStruct **ailabel_font, Dimension *aicon_label_height);
void dfc_init(void);
void font_detach_dbcs(struct sstate *nssp);
void font_match_sizes(struct sstate *nssp);
struct rsfont *generate_non_scalable(const char *fontname, const char *key);
struct rsfont_desc *generate_and_search_scalable(const char *key, scale_goal_t goal);
void init_fonts_from_resources(char *charset_name);
void init_readable(void);
char *load_fixed_font(const char *names, const char *reqd_display_charsets, struct sstate *nss, dbcs_font_t *dbcs_font);
const char *resize_font_for_scale(void);
struct rsfont_desc *search_scalable(drc_t *d, scale_goal_t);
void split_font_list_entry(char *entry, char **menu_name, bool *noauto, bool *resize, char **font_name);
int split_xlfd(const char *name, split_t res);

#endif /*]*/
