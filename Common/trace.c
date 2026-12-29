/*
 * Copyright (c) 1993-2026 Paul Mattes.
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
 *	trace.c
 *		3270 data stream tracing.
 *
 */

#include "globals.h"

#include <assert.h>
#include <errno.h>
#include <signal.h>
#include <fcntl.h>
#include <limits.h>
#include <sys/stat.h>
#include "3270ds.h"
#include "appres.h"
#include "ctlr.h"

#include "actions.h"
#include "codepage.h"
#include "child.h"
#include "ctlrc.h"
#include "find_console.h"
#include "fprint_screen.h"
#include "menubar.h"
#include "model.h"
#include "names.h"
#include "nvt.h"
#include "popups.h"
#include "print_screen.h"
#include "product.h"
#include "query.h"
#include "resources.h"
#include "status.h"
#include "task.h"
#include "telnet.h"
#include "telnet_core.h"
#include "toggles.h"
#include "trace.h"
#include "trace_gui.h"
#include "txa.h"
#include "utf8.h"
#include "utils.h"
#include "varbuf.h"
#if defined(_WIN32) /*[*/
# include "w3misc.h"
# include "windirs.h"
# include "winprint.h"
#endif /*]*/

/* Size of the data stream trace buffer. */
#define TRACE_DS_BUFSIZE	(4*1024)

/* Wrap column for data stream tracing. */
#define TRACE_DS_WRAP		75

/* Maximum size of a tracefile header. */
#define MAX_HEADER_SIZE		(32*1024)

/* Minimum size of a trace file. */
#define MIN_TRACEFILE_SIZE	(64*1024)
#define MIN_TRACEFILE_SIZE_NAME	"64K"

/* System calls which may not be there. */
#if !defined(HAVE_FSEEKO) /*[*/
#define fseeko(s, o, w)	fseek(s, (long)o, w)
#define ftello(s)	(off_t)ftell(s)
#endif /*]*/

#if defined(EILSEQ) /*[*/
# define IS_EILSEQ(e)	((e) == EILSEQ)
#else /*]*/
# define IS_EILSEQ(e)	0
#endif /*]*/

/* Typedefs */

/* Statics */
static size_t   dscnt = 0;
#if !defined(_WIN32) /*[*/
static int      tracewindow_pid = -1;
#else /*][*/
static HANDLE	tracewindow_handle = NULL;
#endif /*]*/
static varbuf_t	*tracef_headerp = NULL;
static off_t	tracef_size = 0;
static off_t	tracef_max = 0;
static char    *onetime_tracefile_name = NULL;
static char    *temporary_trace_mask = NULL;
static int	trace_reason;

static const char *canonical_trace_mask(const char *res);
static bool check_trace_mask(const char *value);

static bool 	wrote_ts = false;
static bool	tolr_active = false;
static const char *tolr_path = NULL;

static void	vwtrace(bool do_ts, tc_t category, const char *fmt, va_list args);
static void	wtrace(bool do_ts, tc_t category, const char *fmt, ...);
static char    *create_tracefile_header(const char *mode);
static void	stop_tracing(void);

static bool category_initted[NUM_TC];
static bool category_enabled[NUM_TC];
static bool detail_initted[NUM_TC];
static bool detail_enabled[NUM_TC];

/* Globals */
FILE           *tracef = NULL;
bool		trace_skipping = false;
char	       *tracefile_name = NULL;

/* Statics */

/* Start the trace-of-last-resort. */
void
tolr_start(void)
{
    char *path;

    if ((path = getenv("X3270TOLR")) != NULL) {
	tracef = fopen(path, "w");
	if (tracef != NULL) {
	    set_toggle(TRACING, true);
	    tolr_active = true;
	}
	tolr_path = NewString(path);
	vtrace(TC_INFRA, "trace of last resort started\n");
    }
}

/* display a (row,col) */
const char *
rcba(int baddr)
{
    return txAsprintf("(%d,%d)", baddr/COLS + 1, baddr%COLS + 1);
}

/* Data Stream trace print, handles line wraps */

/*
 * This function is careful to do line breaks based on wchar_t's, not
 * bytes, so multi-byte characters are traced properly.
 * However, it doesn't know that DBCS characters are two columns wide, so it
 * will get those wrong and break too late.  To get that right, it needs some
 * sort of function to tell it that a wchar_t is double-width, which we lack at
 * the moment.
 *
 * If wchar_t's are Unicode, it could perhaps use some sort of heuristic based
 * on which plane the character is in.
 */
static void
trace_ds_s(char *s, bool can_break)
{
    size_t len = strlen(s);
    size_t len0 = len + 1;
    size_t wlen;
    bool nl = false;
    wchar_t *w_buf;		/* wchar_t translation of s */
    wchar_t *w_cur;		/* current wchar_t pointer */
    wchar_t *w_chunk;		/* transient wchar_t buffer */
    char *mb_chunk;		/* transient multibyte buffer */

    if (!toggled(TRACING) || tracef == NULL || !len) {
	return;
    }

    /* Allocate buffers for chunks of output data. */
    mb_chunk = Malloc(len0);
    w_chunk = (wchar_t *)Malloc(len0 * sizeof(wchar_t));

    /* Convert the input string to wchar_t's. */
    w_buf = (wchar_t *)Malloc(len0 * sizeof(wchar_t));
    wlen = mbstowcs(w_buf, s, len);
    if (wlen == (size_t)-1) {
	Error("trace_ds_s: mbstowcs failed");
    }
    w_cur = w_buf;

    /* Check for a trailing newline. */
    if (len && s[len-1] == '\n') {
	wlen--;
	nl = true;
    }

    if (!can_break && dscnt + wlen >= TRACE_DS_WRAP) {
	wtrace(false, TC_INFRA, "...\n... ");
	dscnt = 0;
    }

    while (dscnt + wlen >= TRACE_DS_WRAP) {
	size_t plen = TRACE_DS_WRAP - dscnt;
	size_t mblen;

	if (plen) {
	    memcpy(w_chunk, w_cur, plen * sizeof(wchar_t));
	    w_chunk[plen] = 0;
	    mblen = wcstombs(mb_chunk, w_chunk, len0);
	    if (mblen == 0 || mblen == (size_t)-1) {
		Error("trace_ds_s: wcstombs 1 failed");
	    }
	} else {
	    mb_chunk[0] = '\0';
	    mblen = 0;
	}

	wtrace(false, TC_INFRA, "%.*s ...\n... ", mblen, mb_chunk);
	dscnt = 4;
	w_cur += plen;
	wlen -= plen;
    }
    if (wlen) {
	size_t mblen;

	memcpy(w_chunk, w_cur, wlen * sizeof(wchar_t));
	w_chunk[wlen] = 0;
	mblen = wcstombs(mb_chunk, w_chunk, len0);
	if (mblen == 0 || mblen == (size_t)-1)
	    Error("trace_ds_s: wcstombs 2 failed");
	wtrace(false, TC_INFRA, "%.*s", mblen, mb_chunk);
	dscnt += wlen;
    }
    if (nl) {
	wtrace(false, TC_INFRA, "\n");
	dscnt = 0;
    }
    Free(mb_chunk);
    Free(w_buf);
    Free(w_chunk);
}

/*
 * External interface to data stream tracing -- no timestamps, automatic line
 * wraps.
 */
void
_trace_ds(const char *fmt, ...)
{
    va_list args;
    char *s;

    if (!toggled(TRACING) || tracef == NULL) {
	return;
    }

    /* print out remainder of message */
    va_start(args, fmt);
    s = Vasprintf(fmt, args);
    va_end(args);
    trace_ds_s(s, true);
    Free(s);
}

/* Set the value of a trace category. */
static bool
check_trace_category(const char *spec, const char *catname)
{
    if (spec == NULL) {
	return false;
    }
    if (!strcasecmp(spec, KwAll)) {
	return true;
    }

    char *copy = NewString(spec);
    char *str = copy;
    char *saveptr = NULL;
    char *token;
    bool found = false;
    while ((token = strtok_r(str, ":", &saveptr)) != NULL) {
	if (!strcasecmp(token, catname)) {
	    found = true;
	    break;
	}
	str = NULL;
    }
    Free(copy);
    return found;
}

/**
 * @brief Test whether a trace category is configured by the main mask.
 *
 * @param[in] tc	Trace category
 *
 * @returns true if the category is configured
 */
static bool
trace_category_configured(tc_t tc)
{
    char *cat_env;

    if (temporary_trace_mask != NULL) {
	return check_trace_category(temporary_trace_mask, cats[tc]);
    }

    cat_env = getenv("X3270TRACEMASK");
    if (cat_env == NULL && (appres.trace_mask == NULL || !appres.trace_mask[0])) {
	return true;
    }
    return check_trace_category(cat_env, cats[tc])
	|| check_trace_category(appres.trace_mask, cats[tc]);
}

/**
 * @brief Test whether a trace category is configured by the detail mask.
 *
 * @param[in] tc	Trace category
 *
 * @returns true if the category is configured
 */
static bool
trace_detail_configured(tc_t tc)
{
    if (temporary_trace_mask != NULL) {
	return false;
    }
    return check_trace_category(getenv("X3270TRACEDETAIL"), cats[tc])
	|| check_trace_category(appres.trace_detail, cats[tc]);
}

/* Returns true if the specified category is enabled for tracing. */
bool
trace_category_enabled(tc_t tc)
{
    if (!toggled(TRACING) || tracef == NULL) {
	return false;
    }

    if (!category_initted[tc]) {
	category_enabled[tc] = trace_category_configured(tc);
	category_initted[tc] = true;
    }
    return category_enabled[tc];
}

/* Returns true if the specified category is enabled for detail tracing. */
bool
trace_detail_enabled(tc_t tc)
{
    if (!toggled(TRACING) || tracef == NULL) {
	return false;
    }

    if (!detail_initted[tc]) {
	detail_enabled[tc] = trace_detail_configured(tc);
	detail_initted[tc] = true;
    }
    return detail_enabled[tc];
}

/* Reset the cached trace category configuration. */
void
trace_category_reset(void)
{
    memset(category_initted, 0, sizeof(category_enabled));
    memset(detail_initted, 0, sizeof(detail_enabled));
}

/* Event trace for a specific category. */
void
_vtrace(tc_t category, const char *fmt, ...)
{
    va_list args;

    if (!toggled(TRACING) || tracef == NULL ||
	    !(trace_category_enabled(category) ||
	      trace_detail_enabled(category))) {
	return;
    }

    /* print out message */
    va_start(args, fmt);
    vwtrace(true, category, fmt, args);
    va_end(args);
}

/* Detailed event trace for a specific category. */
void
_vdtrace(tc_t category, const char *fmt, ...)
{
    va_list args;

    if (!toggled(TRACING) || tracef == NULL ||
	    !trace_category_enabled(category) ||
	    !trace_detail_enabled(category)) {
	return;
    }

    /* print out message */
    va_start(args, fmt);
    vwtrace(true, category, fmt, args);
    va_end(args);
}

/* Conditional event trace. */
void
_ntvtrace(const char *fmt, ...)
{
    va_list args;

    if (!toggled(TRACING) || tracef == NULL) {
	return;
    }

    /* print out message */
    va_start(args, fmt);
    vwtrace(false, TC_INFRA, fmt, args);
    va_end(args);
}

/*
 * Generate a timestamp for the trace file.
 */
static const char *
gen_ts(tc_t category)
{
    struct timeval tv;
    time_t t;
    struct tm *tm;

    gettimeofday(&tv, NULL);
    t = tv.tv_sec;
    tm = localtime(&t);
    return txAsprintf("%d%02d%02d.%02d%02d%02d.%03d %-6s ",
	    tm->tm_year + 1900,
	    tm->tm_mon + 1,
	    tm->tm_mday,
	    tm->tm_hour,
	    tm->tm_min,
	    tm->tm_sec,
	    (int)(tv.tv_usec / 1000L),
	    cats[category]);
}

/*
 * Write to the trace file, varargs style.
 * This is the only function that actually does output to the trace file --
 * all others are wrappers around this function.
 */
static void
vwtrace(bool do_ts, tc_t category, const char *fmt, va_list args)
{
    size_t n2w_left, n2w, nw;
    const char *ts;
    char *buf = NULL;
    char *bp;

    /* Ugly hack to write into a memory buffer. */
    if (tracef_headerp != NULL) {
	if (do_ts) {
	    vb_appends(tracef_headerp, gen_ts(category));
	}
	vb_vappendf(tracef_headerp, fmt, args);
	return;
    }

    if (tracef == NULL) {
	return;
    }

    ts = NULL;

    buf = Vasprintf(fmt, args);
    n2w_left = strlen(buf);
    bp = buf;

    while (n2w_left > 0) {
	char *nl;
	bool wrote_nl = false;

	if (do_ts && !wrote_ts) {
	    if (ts == NULL) {
		ts = gen_ts(category);
	    }
	    fwrite(ts, strlen(ts), 1, tracef);
	    fflush(tracef);
	    wrote_ts = true;
	}

	nl = strchr(bp, '\n');
	if (nl != NULL) {
	    wrote_nl = true;
	    n2w = nl - bp + 1;
	} else {
	    n2w = n2w_left;
	}

	nw = fwrite(bp, n2w, 1, tracef);
	if (nw == 1) {
	    fflush(tracef);
	} else {
	    if (errno != EPIPE && !IS_EILSEQ(errno)) {
		popup_an_errno(errno, "Write to trace file failed");
	    }
	    if (!IS_EILSEQ(errno)) {
		stop_tracing();
		goto done;
	    }
	}

	if (wrote_nl) {
	    wrote_ts = false;
	}

	bp += n2w;
	n2w_left -= n2w;
    }

    tracef_size = ftello(tracef);

done:
    if (buf != NULL) {
	Free(buf);
    }
    return;
}

/* Write to the trace file. */
static void
wtrace(bool do_ts, tc_t category, const char *fmt, ...)
{
    if (tracef != NULL) {
	va_list args;

	va_start(args, fmt);
	vwtrace(do_ts, category, fmt, args);
	va_end(args);
    }
}

static void
stop_tracing(void)
{
    if (tracef != NULL && tracef != stdout) {
	fclose(tracef);
    }
    tracef = NULL;
    if (toggled(TRACING)) {
	toggle_toggle(TRACING);
	menubar_retoggle(TRACING);
    }
}

/* Check for a trace file rollover event. */
void
trace_rollover_check(void)
{
    if (tracef == NULL || tracef_max == 0) {
	return;
    }

    /* See if we've reached a rollover point. */
    if (tracef_size >= tracef_max) {
	char *alt_filename;
	char *new_header;
#if defined(_WIN32) /*[*/
	char *period;
#endif /*]*/

	/* Close up this file. */
	wtrace(true, TC_INFRA, "Trace rolled over, size %jd, max %jd\n",
		(intmax_t)tracef_size, (intmax_t)tracef_max);
	fclose(tracef);
	tracef = NULL;

	/* Unlink and rename the alternate file. */
#if defined(_WIN32) /*[*/
	period = strrchr(tracefile_name, '.');
	if (period != NULL && !strcasecmp(period, ".txt")) {
	    alt_filename = Asprintf("%.*s-%s", (int)(period - tracefile_name),
		    tracefile_name, period);
	} else
#endif /*]*/
	{
	    alt_filename = Asprintf("%s-", tracefile_name);
	}
	unlink(alt_filename);
	rename(tracefile_name, alt_filename);
	Free(alt_filename);
	alt_filename = NULL;
	tracef = fopen(tracefile_name, "w");
	if (tracef == NULL) {
	    popup_an_errno(errno, "%s", scatv(tracefile_name));
	    return;
	}

	/* Initialize it. */
	tracef_size = 0L;
	SETLINEBUF(tracef);
	new_header = create_tracefile_header("rolled over");
	wtrace(false, TC_INFRA, new_header);
	Free(new_header);
    }
}

/* Put the output of most queries into the trace file. */
static void
dump_queries(void)
{
    char **query_strings;
    int i;

    query_strings = query_all_strings(true);

    for (i = 0; query_strings[i] != NULL; i++) {
	wtrace(false, TC_INFRA, " %s\n", query_strings[i]);
    }

    free_query_all(query_strings);
}

/* Dump one setting. */
static void
dump_setting(int i, const char *setting, size_t *len)
{
    if (*len + (i? 2: 1) + strlen(setting) >= 132) {
	wtrace(false, TC_INFRA, "\n");
	*len = 0;
    }
    wtrace(false, TC_INFRA, "%s%s", i? "  ": " ", setting);
    *len += (i? 2: 1) + strlen(setting);
}

/* Put the values of modifiable settings into the trace file. */
static void
dump_settings(void)
{
    int i;
    tnv_t *tnv;
    char *setting;
    size_t len;

    wtrace(false, TC_INFRA, " Settings:");
    len = 10;
    tnv = toggle_values();
    for (i = 0; tnv[i].name != NULL; i++) {
	if (tnv[i].value != NULL) {
	    setting = Asprintf("%s=%s", tnv[i].name, scatv(tnv[i].value));
	} else {
	    setting = Asprintf("%s=", tnv[i].name);
	}
	dump_setting(i, setting, &len);
	Free(setting);
    }

    wtrace(false, TC_INFRA, "\n");
}

/* Create a trace file header. */
static char *
create_tracefile_header(const char *trace_mode)
{
    /* Create a buffer and redirect output. */
    varbuf_t v;
    tracef_headerp = &v;
    vb_init(tracef_headerp);

    /* Display current status */
    wtrace(true, TC_INFRA, "Trace %s\n", trace_mode);
    wtrace(false, TC_INFRA, " Version: %s\n", build);
    dump_queries();
    dump_settings();

    /* Snap the current TELNET options. */
    if (net_snap_options()) {
	wtrace(false, TC_INFRA, " TELNET state:\n");
	trace_netdata('<', obuf, obptr - obuf);
    }

    /* Dump the screen contents and modes into the trace file. */
    if (CONNECTED) {
	/*
	 * Note that if the screen is not formatted, we do not
	 * attempt to save what's on it.  However, if we're in
	 * 3270 SSCP-LU or NVT mode, we'll do a dummy, empty
	 * write to ensure that the display is in the right
	 * mode.
	 */
	if (IN_3270) {
	    wtrace(false, TC_INFRA, " Screen contents (%s3270) %sformatted:\n",
		    IN_E? "TN3270E-": "",
		    formatted? "": "un");
	    obptr = obuf;
	    net_add_dummy_tn3270e();
	    ctlr_snap_buffer();
	    space3270out(2);
	    net_add_eor(obuf, obptr - obuf);
	    obptr += 2;
	    trace_netdata('<', obuf, obptr - obuf);

	    obptr = obuf;
	    if (ctlr_snap_modes()) {
		wtrace(false, TC_INFRA, " 3270 modes:\n");
		space3270out(2);
		net_add_eor(obuf, obptr - obuf);
		obptr += 2;
		trace_netdata('<', obuf, obptr - obuf);
	    }
	} else if (IN_E) {
	    obptr = obuf;
	    net_add_dummy_tn3270e();
	    wtrace(false, TC_INFRA, " Screen contents (%s):\n",
		    IN_SSCP? "SSCP-LU": "TN3270E-NVT");
	    if (IN_SSCP) {
		ctlr_snap_buffer_sscp_lu();
	    } else if (IN_NVT) {
		nvt_snap();
	    }
	    space3270out(2);
	    net_add_eor(obuf, obptr - obuf);
	    obptr += 2;
	    trace_netdata('<', obuf, obptr - obuf);
	    if (IN_NVT) {
		wtrace(false, TC_INFRA, " NVT modes:\n");
		obptr = obuf;
		nvt_snap_modes();
		trace_netdata('<', obuf, obptr - obuf);
	    }
	} else if (IN_NVT) {
	    obptr = obuf;
	    wtrace(false, TC_INFRA, " Screen contents (NVT):\n");
	    nvt_snap();
	    trace_netdata('<', obuf, obptr - obuf);
	    wtrace(false, TC_INFRA, " NVT modes:\n");
	    obptr = obuf;
	    nvt_snap_modes();
	    trace_netdata('<', obuf, obptr - obuf);
	}
    }

    wtrace(false, TC_INFRA, " Data stream:\n");

    /* Return the buffer. */
    char *ret = vb_consume(tracef_headerp);
    tracef_headerp = NULL;
    return ret;
}

/* Calculate the tracefile maximum size. */
static void
get_tracef_max(void)
{
    static bool calculated = false;
    char *ptr;
    bool bad = false;

    if (calculated) {
	return;
    }

    calculated = true;

    if (appres.trace_file_size == NULL ||
	!strcmp(appres.trace_file_size, "0") ||
	!strcasecmp(appres.trace_file_size, "none")) {
	tracef_max = 0;
	return;
    }

    tracef_max = strtoul(appres.trace_file_size, &ptr, 0);
    if (tracef_max == 0 || ptr == appres.trace_file_size) {
	bad = true;
    } else switch (*ptr) {
    case 'k':
    case 'K':
	tracef_max *= 1024;
	ptr++;
	break;
    case 'm':
    case 'M':
	tracef_max *= 1024 * 1024;
	ptr++;
	break;
    case 'g':
    case 'G':
	tracef_max *= 1024 * 1024 * 1024;
	ptr++;
	break;
    case '\0':
	break;
    default:
	bad = true;
	break;
    }
    if (*ptr) {
	bad = true;
    }

    if (bad) {
	tracef_max = MIN_TRACEFILE_SIZE;
	trace_gui_bad_size(MIN_TRACEFILE_SIZE_NAME);
    } else if (tracef_max < MIN_TRACEFILE_SIZE) {
	tracef_max = MIN_TRACEFILE_SIZE;
    }
}

/* Parse the name '/dev/fd<n>', so we can simulate it. */
static int
get_devfd(const char *pathname)
{
    unsigned long fd;
    char *ptr;

    if (strncmp(pathname, "/dev/fd/", 8)) {
	return -1;
    }
    fd = strtoul(pathname + 8, &ptr, 10);
    if (ptr == pathname + 8 || *ptr != '\0' || fd > INT_MAX) {
	return -1;
    }
    return fd;
}

#if !defined(_WIN32) /*[*/
/* The trace window process exited. */
static void
trace_exited(ioid_t id, int status)
{
    tracewindow_pid = -1;
}

/*
 * Start up a window to monitor the trace file.
 *
 * @param[in] path	Trace file path.
 * @param[in] port	Port to connect to.
 */
static void
start_trace_window(const char *path)
{
#if defined(__APPLE__) /*[*/
    /* Make sure mtrun is available. */
    const char *mtrun_path = find_in_path("mtrun.sh");
    if (mtrun_path == NULL) {
        popup_an_error("Trace window: can't find mtrun.sh");
        return;
    }

    /* Create the inner script. */
    char *inner_script = NewString("/tmp/innerXXXXXX");
    FILE *inner = fdopen(mkstemp(inner_script), "w");
    fprintf(inner, "#!/bin/sh\n");
    fprintf(inner, "# x3270 trace monitor inner Terminal script\n");
    fprintf(inner, "echo $$>$1\n");
    fprintf(inner, "echo '\033[2J\033[H\033]0;%s\007'\n", path);
    fprintf(inner, "tail -n+0 -F %s\n", path);
    fclose(inner);
    (void) chmod(inner_script, 0700);
#else /*][*/
    const char *errmsg;
    console_desc_t *t = find_console(&errmsg);
    if (t == NULL) {
	popup_an_error("Trace window: %s", errmsg);
	return;
    }
#endif /*]*/
    const char **argv = NULL;
    int argc = 0;

    switch (tracewindow_pid = fork_child(true)) {
    case 0:	/* child process */
#if defined(__APPLE__) /*[*/
	array_add(&argv, argc++, mtrun_path);
	array_add(&argv, argc++, inner_script);
	array_add(&argv, argc++, NULL);
	execvp(mtrun_path, (char *const*)argv);
	perror("exec(mtrun) failed");
#else /*][*/
	argc = console_args(t, path, &argv, argc);
	array_add(&argv, argc++, "/bin/sh");
	array_add(&argv, argc++, "-c");
# if defined(TAIL_PID) /*[*/
	array_add(&argv, argc++, Asprintf("tail -n+0 -F --pid=%u %s", (unsigned)getppid(), path));
# else /*][*/
	array_add(&argv, argc++, Asprintf("tail -n+0 -f %s", path));
# endif /*]*/
	array_add(&argv, argc++, NULL);
	execvp(t->program, (char *const*)argv);
	perror(Asprintf("exec(%s) failed", t->program));
#endif /*]*/
	_exit(1);
	break;
    default:	/* parent */
	AddChild(tracewindow_pid, trace_exited);
	break;
    case -1:	/* error */
	popup_an_errno(errno, "trace window: fork() failed");
	break;
    }
}

#else /*][*/
/*
 * Start up a window to monitor the trace file.
 *
 * @param[in] path	Trace file path.
 */
static void
start_trace_window(const char *path)
{
    STARTUPINFO startupinfo;
    PROCESS_INFORMATION process_information;

    memset(&startupinfo, 0, sizeof(STARTUPINFO));
    startupinfo.cb = sizeof(STARTUPINFO);
    startupinfo.lpTitle = (char *)path;
    memset(&process_information, 0, sizeof(PROCESS_INFORMATION));
    if (CreateProcess(txAsprintf("%scatf.exe", instdir),
		(char *)txAsprintf("\"%scatf.exe\"%s \"%s\"",
		    instdir,
		    appres.utf8? " -utf8": "",
		    path),
		NULL, NULL, FALSE, CREATE_NEW_CONSOLE, NULL,
		NULL, &startupinfo, &process_information) == 0) {
	popup_an_error("CreateProcess(%scatf.exe \"%s\") failed: %s", instdir,
		path, win32_strerror(GetLastError()));
    } else {
	tracewindow_handle = process_information.hProcess;
	CloseHandle(process_information.hThread);
    }
}
#endif /*]*/

/* Start tracing, using the specified file. */
void
tracefile_ok(const char *tfn, bool just_keymaps)
{
    int devfd = -1;
    char *buf;
    char *stfn;

    stfn = do_subst(tfn, DS_VARS | DS_TILDE | DS_UNIQUE);
    if (strchr(stfn, '\'') ||
	((int)strlen(stfn) > 0 && stfn[strlen(stfn)-1] == '\\')) {
	popup_an_error("Illegal file name: %s", scatv(tfn));
	Free(stfn);
	goto done;
    }

    tracef_max = 0;

    if (!strcmp(stfn, "stdout")) {
	tracef = stdout;
    } else {
	bool append = false;

	if (!strcmp(stfn, "none") || !stfn[0]) {
	    popup_an_error("Must specify a trace file name");
	}

	/* Get the trace file maximum. */
	get_tracef_max();

	/* Open and configure the file. */
	if ((devfd = get_devfd(stfn)) >= 0)
	    tracef = fdopen(dup(devfd), "a");
	else if (!strncmp(stfn, ">>", 2)) {
	    append = true;
	    tracef = fopen(stfn + 2, "a");
	} else {
	    tracef = fopen(stfn, "w");
	}
	if (tracef == NULL) {
	    popup_an_errno(errno, "%s", scatv(stfn));
	    Free(stfn);
	    goto done;
	}
	tracef_size = ftello(tracef);
	Replace(tracefile_name, NewString(append? stfn + 2: stfn));
	SETLINEBUF(tracef);
#if !defined(_WIN32) /*[*/
	fcntl(fileno(tracef), F_SETFD, 1);
#endif /*]*/
	if (just_keymaps) {
	    Replace(temporary_trace_mask, NewString(cats[TC_KEYMAP]));
	}
    }

    /* Start the monitor window. */
    if (tracef != stdout && appres.trace_monitor && product_has_display()) {
#if !defined(_WIN32) /*[*/
	start_trace_window(stfn);
#else /*][*/
	if (windirs_flags && GD_CATF) {
	    start_trace_window(stfn);
	}
#endif /*]*/
    }

    Free(stfn);

    /* We're really tracing, turn the flag on. */
    set_toggle(trace_reason, true);
    menubar_retoggle(trace_reason);

    /* Display current status. */
    if (temporary_trace_mask == NULL) {
	buf = create_tracefile_header("started");
	wtrace(false, TC_INFRA, "%s", buf);
	Free(buf);
    } else {
	wtrace(true, TC_INFRA, "Trace started with mask '%s'\n", temporary_trace_mask);
    }
done:
    return;
}

#if defined(_WIN32) /*[*/
const char *
default_trace_dir(void)
{
    if (product_portable()) {
	/* In portable mode, traces go in the install directory. */
	return instdir;
    }

    if (product_has_display()) {
	/*
	 * wc3270 puts traces on the desktop, and if that's not defined, in
	 * the current directory.
	 */
	return mydesktop? mydesktop: ".\\";
    } else {
	/* ws3270 puts traces in the current directory. */
	return ".\\";
    }
}
#endif /*]*/


/* Open the trace file. */
static void
tracefile_on(int reason, enum toggle_type tt)
{
    char *tracefile_buf = NULL;
    char *tracefile;

    if (tracef != NULL) {
	return;
    }

    trace_reason = reason;
    if (appres.secure && tt != TT_INITIAL) {
	tracefile_ok("none", false);
	return;
    }
    if (onetime_tracefile_name != NULL) {
	tracefile = tracefile_buf = onetime_tracefile_name;
	onetime_tracefile_name = NULL;
    } else if (appres.trace_file) {
	tracefile = appres.trace_file;
    } else {
#if defined(_WIN32) /*[*/
	tracefile_buf = Asprintf("%s%sx3trc.$UNIQUE.txt",
		appres.trace_dir? appres.trace_dir: default_trace_dir(),
		appres.trace_dir? "\\": "");
#else /*][*/
	tracefile_buf = Asprintf("%s/x3trc.$UNIQUE", appres.trace_dir);
#endif /*]*/
	tracefile = tracefile_buf;
    }

    if (!trace_gui_on(reason, tt, tracefile)) {
	tracefile_ok(tracefile, false);
    } else {
	/* Turn the toggle _off_ until the popup succeeds. */
	set_toggle(reason, false);
    }

    if (tracefile_buf != NULL) {
	Free(tracefile_buf);
    }
}

/* Close the trace file. */
static void
tracefile_off(void)
{
    wtrace(true, TC_INFRA, "Trace stopped\n");
#if !defined(_WIN32) /*[*/
    if (tracewindow_pid != -1) {
	kill(tracewindow_pid, SIGTERM);
	tracewindow_pid = -1;
    }
#else /*][*/
    if (tracewindow_handle != NULL) {
	TerminateProcess(tracewindow_handle, 0);
	CloseHandle(tracewindow_handle);
	tracewindow_handle = NULL;
    }

#endif /*]*/
    stop_tracing();
}

void
trace_set_trace_file(const char *path)
{
    Replace(onetime_tracefile_name, NewString(path));
}

static void
toggle_tracing(toggle_index_t ix _is_unused, enum toggle_type tt)
{
    if (!toggled(TRACING) && temporary_trace_mask != NULL) {
	Replace(temporary_trace_mask, NULL);
	trace_category_reset();
    }

    if (tt == TT_INITIAL && tolr_active) {
	if (tracef != stdout && appres.trace_monitor && product_has_display()) {
#if !defined(_WIN32) /*[*/
	    start_trace_window(tolr_path);
#else /*][*/
	    if (windirs_flags && GD_CATF) {
		start_trace_window(tolr_path);
	    }
#endif /*]*/
	}

	/* Display current status */
	wtrace(true, TC_INFRA, "Trace info\n");
	wtrace(false, TC_INFRA, " Version: %s\n", build);
	dump_queries();
	dump_settings();
	return;
    }

    /* If turning on trace and no trace file, open one. */
    if (toggled(TRACING) && tracef == NULL) {
	tracefile_on(TRACING, tt);
	if (tracef == NULL) {
	    set_toggle(TRACING, false);
	}
    } else if (!toggled(TRACING) || (toggled(TRACING) && tt == TT_FINAL)) {
	/* If turning off trace and not still tracing events, close the
	   trace file. */
	vtrace(TC_INFRA, "Cleaning up trace\n");
	tracefile_off();
    }
}

/**
 * @brief Test for tracing enabled for a specific category.
 *
 * @param[in] category	Trace category
 *
 * @returns true if tracing is enabled for that category
 */
bool
trace_enabled(tc_t category)
{
    return toggled(TRACING) &&
	   tracef != NULL &&
	   (trace_category_enabled(category) ||
	    trace_detail_enabled(category));
}

/**
 * @brief Return the effective trace mask.
 *
 * @param[in] detail	Whether to return the detail trace mask
 *
 * @returns Effective trace mask, possibly marked as temporary
 */
static const char *
trace_mask_query(bool detail)
{
    varbuf_t r;
    unsigned ncat = 0;

    vb_init(&r);
    for (int i = 0; i < NUM_TC; i++) {
	if (detail? trace_detail_configured(i):
		trace_category_configured(i) || trace_detail_configured(i)) {
	    vb_appendf(&r, "%s%s", vb_len(&r)? ":": "", cats[i]);
	    ncat++;
	}
    }
    if (ncat == NUM_TC) {
	vb_free(&r);
	vb_init(&r);
	vb_appends(&r, KwAll);
    } else if (ncat == 0) {
	vb_appends(&r, KwNone);
    }
    if (!detail && temporary_trace_mask != NULL) {
	vb_appends(&r, " (temporary)");
    }
    return txdFree(vb_consume(&r));
}

/**
 * @brief Return the effective trace mask for Query().
 *
 * @returns Effective trace mask
 */
static const char *
query_trace_mask(void)
{
    return trace_mask_query(false);
}

/**
 * @brief Return the trace file maximum size.
 *
 * @returns Maximum size
 */
static const char *
query_trace_file_size(void)
{
    get_tracef_max();
    return (tracef_max != 0)? txAsprintf("%jd", (intmax_t)tracef_max): NULL;
}

/**
 * @brief Return the effective detail trace mask for Query().
 *
 * @returns Effective detail trace mask
 */
static const char *
query_trace_detail(void)
{
    return trace_mask_query(true);
}

/* Trace(On[,filename][,-mask,temporary-mask]|Off) */
static bool
Trace_action(ia_t ia, unsigned argc, const char **argv)
{
    bool on = false;
    unsigned arg0 = 0;
    const char *new_trace_file = NULL;
    const char *new_trace_mask = NULL;

    action_debug(AnTrace, ia, argc, argv);

    if (argc == 0) {
	goto confirm;
    }

    if (!strcasecmp(argv[arg0], KwOff)) {
	on = false;
	arg0++;
	if (argc > arg0) {
	    goto usage;
	}
    } else if (!strcasecmp(argv[arg0], KwOn)) {
	if (toggled(TRACING)) {
	}
	on = true;
	arg0++;
	if (argc > arg0 && strcasecmp(argv[arg0], KwDashMask)) {
	    if (toggled(TRACING)) {
		popup_an_error(AnTrace "(): Cannot specify filename when tracing is already on");
		return false;
	    }
	    new_trace_file = argv[arg0++];
	}
	if (argc > arg0) {
	    if (strcasecmp(argv[arg0], KwDashMask)) {
		goto usage;
	    }
	    if (argc != arg0 + 2) {
		goto usage;
	    }
	    if (toggled(TRACING)) {
		popup_an_error(AnTrace "(): Cannot specify mask when tracing is already on");
		return false;
	    }
	    new_trace_mask = argv[arg0 + 1];
	    if (!check_trace_mask(new_trace_mask)) {
		return false;
	    }
	    const char *canon = canonical_trace_mask(new_trace_mask);
	    Replace(temporary_trace_mask, NewString(canon));
	    trace_category_reset();
	}
	if (new_trace_file != NULL) {
	    trace_set_trace_file(new_trace_file);
	}
    } else {
	goto usage;
    }

    if (on ^ toggled(TRACING)) {
	do_toggle(TRACING);
    }

confirm:
    if (toggled(TRACING)) {
	if (tracefile_name != NULL) {
	    action_output("Trace file is %s.", scatv(tracefile_name));
	} else {
	    action_output("Tracing is enabled to stdout.");
	}
	if (temporary_trace_mask != NULL) {
	    action_output("Temporary trace mask is '%s'.", scatv(temporary_trace_mask));
	}
    } else {
	action_output("Tracing is disabled.");
    }
    return true;

usage:
    popup_an_error("Usage: " AnTrace "()\n"
"       " AnTrace "(" KwOff ")\n"
"       " AnTrace "(" KwOn "[,filename][," KwDashMask ",mask])");
    return false;
}

/**
 * @brief Return the canonical form of a trace mask, given a resource value.
 *
 * @param[in] res       Resource value, or NULL
 *
 * @returns Canonical representation.
 */
static const char *
canonical_trace_mask(const char *res)
{
    if (res == NULL) {
        return NULL;
    }

    if (!strcasecmp(res, KwAll)) {
	return KwAll;
    }
    if (!strcasecmp(res, KwNone)) {
	return KwNone;
    }

    /* Edit out the junk, remove duplicates, and set to lowercase. */
    varbuf_t r;
    vb_init(&r);
    const char *sep = "";
    for (int i = 0; i < NUM_TC; i++) {
	if (check_trace_category(res, cats[i])) {
	    vb_appendf(&r, "%s%s", sep, cats[i]);
	    sep = ":";
	}
    }
    if (vb_len(&r) == 0) {
	vb_free(&r);
	return KwNone;
    }
    return txdFree(vb_consume(&r));
}

/**
 * @brief Check a trace mask value.
 *
 * @param[in] value	New value
 *
 * @returns true for success, false for failure
 */
static bool
check_trace_mask(const char *value)
{
    if (value == NULL || !strcasecmp(value, KwAll)) {
	return true;
    }

    /* Make sure each component is an actual category name. */
    char *copy = NewString(value);
    txdFree(copy);
    char *s = copy;
    char *token;
    while ((token = strtok(s, ":")) != NULL) {
	s = NULL;
	bool found = false;
	for (int i = 0; i < NUM_TC; i++) {
	    if (!strcasecmp(token, cats[i])) {
		found = true;
		break;
	    }
	}
	if (!found) {
	    popup_an_error("Invalid trace category '%s'", scatv(token));
	    return false;
	}
    }

    return true;
}

/**
 * @brief Extended toggle for the trace mask.
 *
 * @param[in] name      Toggle name
 * @param[in] value     New value, might be NULL
 * @param[in] flags     Operation flags
 * @param[in] ia        Cause of operation
 *
 * @returns toggle_upcall_ret_t
 */
static toggle_upcall_ret_t
toggle_trace_mask(const char *name, const char *value, unsigned flags _is_unused, ia_t ia _is_unused)
{
    if (!check_trace_mask(value)) {
	return TU_FAILURE;
    }

    const char *canon = canonical_trace_mask(value);
    if (!strcmp(name, ResTraceMask)) {
	Replace(appres.trace_mask, NewString(canon));
    } else if (!strcmp(name, ResTraceDetail)) {
	Replace(appres.trace_detail, NewString(canon));
    } else {
	assert(false);
    }

    /* Re-scan the categories. */
    trace_category_reset();

    return TU_SUCCESS;
}

/**
 * Trace module registration.
 */
void
trace_register(void)
{
     static action_table_t actions[] = {
	 { AnTrace,	Trace_action,	ACTION_KE },
     };
    static query_t queries[] = {
	{ KwTraceDetail, query_trace_detail, NULL, QF_TRACEHDR },
	{ KwTraceMask, query_trace_mask, NULL, QF_TRACEHDR },
	{ KwTraceFileSize, query_trace_file_size, NULL, QF_HIDDEN },
    };
    static toggle_register_t toggles[] = {
	{ TRACING,
	  toggle_tracing,
	  TOGGLE_NEED_INIT | TOGGLE_NEED_CLEANUP },
    };

    /* Register our actions. */
    register_actions(actions, array_count(actions));

    /* Register our queries. */
    register_queries(queries, array_count(queries));

    /* Register our toggles. */
    register_toggles(toggles, array_count(toggles));
    register_extended_toggle(ResTraceMask, toggle_trace_mask, NULL, canonical_trace_mask,
	    (void **)&appres.trace_mask, XRM_STRING);
    register_extended_toggle(ResTraceDetail, toggle_trace_mask, NULL, canonical_trace_mask,
	    (void **)&appres.trace_detail, XRM_STRING);
}
