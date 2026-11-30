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
 *	km_expand.c
 *		Automatic keymap expansions (Xaw/Xt bug workaround)
 */

#include "globals.h"

#include <assert.h>
#include <regex.h>

#include "txa.h"
#include "varbuf.h"
#include "km_expand.h"

static regex_t km_regex;
static bool regex_compiled;

/**
 * @brief Expand a keymap with HandleMenu actions in it, so it works
 * 	  with CapsLock and NumLock active.
 * @param[in] str		Text of keymap to expand
 * @param[in] numlock_mod	Name of the modifier for NumLock
 *
 * @returns expanded keymap
 */
const char *
km_expand(const char *str, const char *numlock_mod)
{
    if (numlock_mod == NULL) {
	return str;
    }

    /*
     * Compile the regular expression.
     * We want lines that look like: Ctrl<BtnNDown>: HandleMenu(foo)
     */
    if (!regex_compiled) {
	if (regcomp(&km_regex,
		    "^([ \t\f]*)(Ctrl[ \t\f]*<Btn[1-3]Down>[ \t\f]*:[ \t\f]*HandleMenu\\([ \t\f]*[a-zA-Z,]+[ \t\f]*\\)[ \t\f]*)$", 
		    REG_EXTENDED | REG_NEWLINE)) {
	    Error("km_expand: regcomp failed");
	}
	regex_compiled = true;
    }

    varbuf_t r;
    vb_init(&r);

    const char *s = str;
    regmatch_t pmatch[3];
    while (true) {
	if (regexec(&km_regex, s, array_count(pmatch), pmatch, 0)) {
	    /* Copy over the balance. */
	    vb_appends(&r, s);
	    break;
	}
	assert(km_regex.re_nsub == 2);

	/* Accumulate. */
	/*  First everything up and including the HandleMenu line. */
	vb_appendf(&r, "%.*s\n", (int)pmatch[0].rm_eo, s);
	/*  Then insert the Lock modifier. */
	vb_appendf(&r, "%.*sLock %.*s\n",
		(int)(pmatch[1].rm_eo - pmatch[1].rm_so), s,
		(int)(pmatch[2].rm_eo - pmatch[2].rm_so), s + pmatch[2].rm_so);
	/*  Then the NumLock modifier. */
	vb_appendf(&r, "%.*s%s %.*s\n",
		(int)(pmatch[1].rm_eo - pmatch[1].rm_so), s,
		numlock_mod,
		(int)(pmatch[2].rm_eo - pmatch[2].rm_so), s + pmatch[2].rm_so);
	/*  Then NumLock and Lock. */
	vb_appendf(&r, "%.*s%s Lock %.*s\n",
		(int)(pmatch[1].rm_eo - pmatch[1].rm_so), s,
		numlock_mod,
		(int)(pmatch[2].rm_eo - pmatch[2].rm_so), s + pmatch[2].rm_so);

	s += pmatch[0].rm_eo;
	if (*s == '\n') {
	    s++;
	}
    }
    return txdFree(vb_consume(&r));
}
