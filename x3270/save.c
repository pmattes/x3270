/*
 * Copyright (c) 1994-2026 Paul Mattes.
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
 *	save.c
 *		x3270 profile and session file support
 */

#include "globals.h"
#include "xglobals.h"

#include <X11/StringDefs.h>
#include <X11/Xatom.h>
#include <assert.h>
#include <errno.h>
#include <pwd.h>
#include "appres.h"
#include "resources.h"

#include "codepage.h"
#include "fallbacks.h"
#include "idle.h"
#include "keymap.h"
#include "popups.h"
#include "save.h"
#include "screen.h"
#include "toggles.h"
#include "trace.h"
#include "txa.h"
#include "utils.h"
#include "varbuf.h"
#include "xappres.h"
#include "xkeypad.h"
#include "xsave.h"
#include "xscreen.h"

#define PROFILE_ENV	"X3270PRO"
#define NO_PROFILE_ENV	"NOX3270PRO"
#define RDB_ENV		"X3270RDB"
#define DEFAULT_PROFILE	"~/.x3270pro"
#define SESSION_SUFFIX	".x3270"

typedef struct scs {
    struct scs *next;
    char *name;
} scs_t;
scs_t *cc_list = NULL;

/**
 * @brief Checks if a pathname represents a session file.
 *
 * @param[in] path	Pathname
 * @returns true if it is a session file
 */
bool
is_session_file(const char *path)
{
    size_t sl = strlen(path);
    size_t suffix_len = strlen(SESSION_SUFFIX);

    return sl > suffix_len && !strcmp(path + sl - suffix_len, SESSION_SUFFIX);
}

void
charset_list_changed(char *charset)
{
    scs_t *c;

    for (c = cc_list; c != NULL; c = c->next) {
	if (!strcasecmp(c->name, charset)) {
	    return;
	}
    }
    c = (scs_t *)Malloc(sizeof(scs_t));
    c->name = NewString(charset);
    c->next = cc_list;
    cc_list = c;
}

/* Save one option in the file. */
static void
save_opt(FILE *f, const char *full_name, const char *opt_name,
	const char *res_name, const char *value)
{
    fprintf(f, "! %s", full_name);
    if (opt_name != NULL) {
	fprintf(f, " (%s)", opt_name);
    }
    fprintf(f, "\n%s.%s: %s\n", XtName(toplevel), res_name, value);
}

/**
 * @brief Save the current options settings in a profile/session file.
 *        Updates the current profile if a new one is specified.
 *
 * @param[in] n	Pathname, or NULL for the current profile/session file
 *
 * @returns NULL for success, or an allocated error message
 */
char *
save_options(const char *n)
{
    FILE *f;
    bool exists = false;
    char *ct;
    toggle_index_t i;
    time_t clk;
    char *buf;
    char *path;
    bool any_toggles = false;

    if (n == NULL || !n[0]) {
	n = (profile_name != NULL)? profile_name: DEFAULT_PROFILE;
    }

    /* Open the file. */
    path = do_subst(n, DS_VARS | DS_TILDE);
    f = fopen(path, "r");
    if (f != NULL) {
	fclose(f);
	exists = true;
    }
    f = fopen(path, "a");
    if (f == NULL) {
	char *error = Asprintf("Cannot open %s: %s", scatv(path), strerror(errno));
	XtFree(path);
	return error;
    }

    /* Save the name. */
    Replace(profile_name, path);

    /* Print the header. */
    clk = time((time_t *)0);
    ct = ctime(&clk);
    if (ct[strlen(ct)-1] == '\n') {
	ct[strlen(ct)-1] = '\0';
    }
    if (exists) {
	fprintf(f, "! File updated %s by %s\n", ct, build);
    } else {
	if (is_session_file(path)) {
	    /* It's a session file. */
	    fprintf(f, "\
! x3270 session file\n\
! File created %s by %s\n", ct, build);
	} else {
	    /* It's a profile. */
	    fprintf(f, "\
! x3270 profile\n\
! File created %s by %s\n\
! This file overrides xrdb and .Xdefaults.\n\
! To skip reading this file, set %s in the environment.\n\
!\n",
		    ct, build, NO_PROFILE_ENV);
	}
    }

    /* Save most of the toggles. */
    for (i = 0; toggle_names[i].name; i++) {
	toggle_index_t tix = toggle_names[i].index;

	if (toggle_names[i].is_alias || !toggle_changed(tix)) {
	    continue;
	}
	if (!any_toggles) {
	    fprintf(f, "! toggles (%s, %s)\n", OptSet, OptClear);
	    any_toggles = true;
	}
	fprintf(f, "%s.%s: %s\n", XtName(toplevel),
		toggle_names[i].name,
		toggled(tix)? ResTrue: ResFalse);
    }

    /* Save the keypad state. */
    if (keypad_changed) {
	save_opt(f, "keypad state", OptKeypadOn, ResKeypadOn,
		(xappres.keypad_on || keypad_popped)? ResTrue: ResFalse);
    }

    /* Save other menu-changeable options. */
    if (efont_changed) {
	save_opt(f, "emulator font", OptEmulatorFont, ResEmulatorFont, efontname);
    }
    if (model_changed) {
	buf = Asprintf("%d", model_num);
	save_opt(f, "model", OptModel, ResModel, buf);
	Free(buf);
    }
    if (oversize_changed) {
	save_opt(f, "oversize", OptOversize, ResOversize,
		(ov_cols && ov_rows)? txAsprintf("%dx%d", ov_cols, ov_rows): "");
    }
    if (scheme_changed && xappres.color_scheme != NULL) {
	save_opt(f, "color scheme", OptColorScheme, ResColorScheme,
	    xappres.color_scheme);
    }
    if (keymap_changed && current_keymap != NULL) {
	save_opt(f, "keymap", OptKeymap, ResKeymap, current_keymap);
    }
    if (codepage_changed) {
	save_opt(f, "codepage", OptCodePage, ResCodePage, get_codepage_name());
    }
    if (idle_changed) {
	save_opt(f, "idle command", NULL, ResIdleCommand, idle_command);
	save_opt(f, "idle timeout", NULL, ResIdleTimeout, idle_timeout_string);
	save_opt(f, "idle enabled", NULL, ResIdleCommandEnabled,
		(idle_user_enabled == IDLE_PERM)?  ResTrue: ResFalse);
    }
    if (scale_changed) {
	buf = Asprintf("%u%%", screen_get_scale());
	save_opt(f, "window scale", OptScale, ResScale, buf);
	Free(buf);
    }

    /* Done. */
    fclose(f);

    vctrace(TC_INFRA, "saved changed options to %s\n", scatv(path));

    return NULL;
}

/**
 * @brief Append the contents of one named file to another open file.
 *
 * @param[in] from_name	Source file name
 * @param[in] to_varbuf	Destination varbuf
 *
 * @returns true for success
 */
static bool
append_file(const char *from_name, varbuf_t *to_varbuf)
{
    FILE *from_file = fopen(from_name, "r");
    if (from_file != NULL) {
	char buf[1024];
	size_t nr;

	while ((nr = fread(buf, 1, sizeof(buf), from_file)) > 0) {
	    vb_append(to_varbuf, buf, nr);
	}
	fclose(from_file);
	vb_appends(to_varbuf, "\n");
	return true;
    } else {
	return false;
    }
}

/**
 * @brief Generate fallback resources, incorporating the user's ~/.xrd or session file.
 *
 * @param[in] session	Session file name, or NULL
 * @param[in] mono	True if in monochrome mode
 *
 * @returns app-defaults
 */
String *
generate_fallbacks(char *session, bool mono)
{
    varbuf_t r;

    vb_init(&r);

    /* Start with the fallbacks. */
    vb_appendf(&r, "%s\n", common_fallbacks);
    vb_appendf(&r, "%s\n", mono? mono_fallbacks: color_fallbacks);

    if (session == NULL && getenv(NO_PROFILE_ENV) != NULL) {
	profile_name = do_subst(DEFAULT_PROFILE, DS_VARS | DS_TILDE);
    } else {
	const char *fname;

	/* Open the file. */
	if (session != NULL) {
	    fname = session;
	} else {
	    fname = getenv(PROFILE_ENV);
	}
	if (fname == NULL || *fname == '\0') {
	    fname = DEFAULT_PROFILE;
	}
	profile_name = do_subst(fname, DS_VARS | DS_TILDE);

	/* Append it. */
	if (!append_file(profile_name, &r) && session != NULL) {
	    Error("Session file not found");
	}
    }

    /* See if there are any environment resources. */
    char *env_resources = getenv(RDB_ENV);
    if (env_resources != NULL) {
	(void) append_file(env_resources, &r);
    }

    /* Convert the resources to strings. */
    char *s = vb_consume(&r);
    int nlines = 0;
    String *ret = NULL;
    char *token;
    bool line_continue = false;
    char *building_line = NULL;
    while ((token = strtok(s, "\n")) != NULL) {
	s = NULL;
	while (*token && isspace((unsigned char)*token)) {
	    token++;
	}
	if (!*token || (!line_continue && *token == '!')) {
	    continue;
	}
	if (line_continue) {
	    char *new = Asprintf("%s%s", building_line, token);
	    Replace(building_line, new);
	    token = building_line;
	    line_continue = false;
	}
	if (token[strlen(token) - 1] == '\\') {
	    token[strlen(token) - 1] = '\0';
	    Replace(building_line, NewString(token));
	    line_continue = true;
	} else {
	    ret = Realloc(ret, ++nlines * sizeof(String));
	    ret[nlines - 1] = token;
	}
    }
    if (line_continue) {
	ret = Realloc(ret, ++nlines * sizeof(String));
	ret[nlines - 1] = token;
    }
    ret = Realloc(ret, ++nlines * sizeof(String));
    ret[nlines - 1] = NULL;

#if defined(MERGE_DEBUG) /*[*/
    for (int i = 0; ret[i] != NULL; i++) {
	printf("%d: %s\n", i, ret[i]);
    }
#endif /*]*/

    return ret;
}
