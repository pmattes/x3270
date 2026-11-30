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
 *     * Neither the name of Paul Mattes nor his contributors may be used
 *       to endorse or promote products derived from this software without
 *       specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY PAUL MATTES "AS IS" AND ANY EXPRESS OR
 * IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES
 * OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED. IN
 * NO EVENT SHALL PAUL MATTES BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
 * SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED
 * TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
 * PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF
 * LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING
 * NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS
 * SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */

#include <X11/Intrinsic.h>
#include <X11/Shell.h>
#include <X11/StringDefs.h>
#include <X11/Xlib.h>

#include <errno.h>
#include <limits.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    unsigned width;
    unsigned height;
} dimensions_t;

static dimensions_t from_dimensions;
static dimensions_t to_dimensions;
static bool have_from;
static bool have_to;
static XtAppContext app_context;
static Widget toplevel;
static unsigned current_width;
static unsigned current_height;
static bool started;
static bool pending;
static bool finished;
static bool timeout_pending;
static int exit_status;
static XtIntervalId configure_timeout_id;

static void configure_timeout(XtPointer client_data,
        XtIntervalId *interval_id);
static void request_timeout(XtPointer client_data,
        XtIntervalId *interval_id);

/**
 * Print command-line usage information.
 */
static void
usage(FILE *stream)
{
    fprintf(stream,
            "Usage: wmsimple --from WxH --to WxH\n");
}

/**
 * Report a command-line error and terminate.
 */
static void
usage_error(const char *message)
{
    fprintf(stderr, "wmsimple: %s\n", message);
    usage(stderr);
    exit(EXIT_FAILURE);
}

/**
 * Parse a WIDTHxHEIGHT dimension string.
 */
static dimensions_t
parse_dimensions(const char *text)
{
    char *end;
    unsigned long width;
    unsigned long height;

    errno = 0;
    width = strtoul(text, &end, 10);
    if (errno || end == text || *end != 'x') {
        usage_error("dimensions must have the form WIDTHxHEIGHT");
    }
    text = end + 1;
    errno = 0;
    height = strtoul(text, &end, 10);
    if (errno || end == text || *end != '\0' ||
            width == 0 || height == 0 ||
            width > USHRT_MAX || height > USHRT_MAX) {
        usage_error("dimensions must be positive and no larger than 65535");
    }
    return (dimensions_t){ (unsigned)width, (unsigned)height };
}

/**
 * Parse the required command-line options.
 */
static void
parse_options(int argc, char **argv)
{
    int i;

    for (i = 1; i < argc; i++) {
        const char *option = argv[i];
        const char *value;

        if (!strcmp(option, "--from") || !strcmp(option, "--to")) {
            if (++i == argc) {
                usage_error("missing value for dimension option");
            }
            value = argv[i];
            if (!strcmp(option, "--from")) {
                from_dimensions = parse_dimensions(value);
                have_from = true;
            } else {
                to_dimensions = parse_dimensions(value);
                have_to = true;
            }
            continue;
        }
        if (!strncmp(option, "--from=", 7)) {
            from_dimensions = parse_dimensions(option + 7);
            have_from = true;
            continue;
        }
        if (!strncmp(option, "--to=", 5)) {
            to_dimensions = parse_dimensions(option + 5);
            have_to = true;
            continue;
        }
        if (!strcmp(option, "--help")) {
            usage(stdout);
            exit(EXIT_SUCCESS);
        }
        usage_error("unknown option");
    }
    if (!have_from || !have_to) {
        usage_error("both --from and --to are required");
    }
}

/**
 * Exit from the Xt event loop with a final status.
 */
static void
finish(int status)
{
    if (finished) {
        return;
    }
    if (timeout_pending) {
        XtRemoveTimeOut(configure_timeout_id);
        timeout_pending = false;
    }
    finished = true;
    exit_status = status;
    XtAppSetExitFlag(app_context);
}

/**
 * Request the one diagnostic resize and record its expected dimensions.
 */
static void
request_resize(void)
{
    pending = true;
    printf("Resize request: %ux%u\n", to_dimensions.width, to_dimensions.height);

    XWindowAttributes attributes;
    XGetWindowAttributes(XtDisplay(toplevel), XtWindow(toplevel),
            &attributes);
    XWindowChanges changes;
    unsigned value_mask = 0;
    memset(&changes, 0, sizeof(changes));
    if (to_dimensions.width != attributes.width) {
	value_mask |= CWWidth;
	changes.width = to_dimensions.width;
    }
    if (to_dimensions.height != attributes.height) {
	value_mask |= CWHeight;
	changes.height = to_dimensions.height;
    }
    XConfigureWindow(XtDisplay(toplevel), XtWindow(toplevel), value_mask, &changes);
    XFlush(XtDisplay(toplevel));

    configure_timeout_id = XtAppAddTimeOut(app_context, 1000,
            configure_timeout, NULL);
    timeout_pending = true;
}

/**
 * Schedule the resize after the initial ConfigureNotify is dispatched.
 */
static void
request_timeout(XtPointer client_data, XtIntervalId *interval_id)
{
    (void)client_data;
    (void)interval_id;
    request_resize();
}

/**
 * Report a resize request that received no ConfigureNotify.
 */
static void
configure_timeout(XtPointer client_data, XtIntervalId *interval_id)
{
    Dimension xt_height;
    Dimension xt_width;
    XWindowAttributes attributes;

    (void)client_data;
    (void)interval_id;
    timeout_pending = false;
    if (!pending) {
        return;
    }
    pending = false;
    printf("Timeout: no ConfigureNotify for requested %ux%u\n",
            to_dimensions.width, to_dimensions.height);
    XGetWindowAttributes(XtDisplay(toplevel), XtWindow(toplevel),
            &attributes);
    printf("Current dimensions (X): %dx%d\n",
            attributes.width, attributes.height);
    XtVaGetValues(toplevel,
            XtNwidth, &xt_width,
            XtNheight, &xt_height,
            NULL);
    printf("Current dimensions (Xt): %ux%u\n",
            (unsigned)xt_width, (unsigned)xt_height);
    finish(EXIT_FAILURE);
}

/**
 * Trace and validate a ConfigureNotify event.
 */
static void
configure_event(Widget widget, XtPointer client_data, XEvent *event,
        Boolean *continue_dispatch)
{
    XConfigureEvent *configure;

    (void)widget;
    (void)client_data;
    (void)continue_dispatch;
    if (event->type != ConfigureNotify) {
        return;
    }
    configure = (XConfigureEvent *)event;
    printf("ConfigureNotify: %ux%u+%d+%d\n",
            configure->width, configure->height,
            configure->x, configure->y);
    if (!started) {
        current_width = (unsigned)configure->width;
        current_height = (unsigned)configure->height;
        started = true;
        XtAppAddTimeOut(app_context, 1000, request_timeout, NULL);
        return;
    }
    if (!pending) {
        current_width = (unsigned)configure->width;
        current_height = (unsigned)configure->height;
        return;
    }
    if ((unsigned)configure->width == to_dimensions.width &&
            (unsigned)configure->height == to_dimensions.height) {
        if (timeout_pending) {
            XtRemoveTimeOut(configure_timeout_id);
            timeout_pending = false;
        }
        pending = false;
        printf("Match: %ux%u\n", to_dimensions.width, to_dimensions.height);
        finish(EXIT_SUCCESS);
        return;
    }
    if ((unsigned)configure->width == current_width &&
            (unsigned)configure->height == current_height) {
        printf("Ignoring stale ConfigureNotify: %ux%u\n",
                current_width, current_height);
        return;
    }
    if (timeout_pending) {
        XtRemoveTimeOut(configure_timeout_id);
        timeout_pending = false;
    }
    pending = false;
    printf("***** Mismatch: expected %ux%u, actual %ux%u",
            to_dimensions.width, to_dimensions.height,
            configure->width, configure->height);
    if (configure->width != to_dimensions.width) {
	printf(", width is %+d", configure->width - to_dimensions.width);
    }
    if (configure->height != to_dimensions.height) {
	printf(", height is %+d", configure->height - to_dimensions.height);
    }
    printf("\n");
    finish(EXIT_FAILURE);
}

/**
 * Run the simple one-shot resize diagnostic.
 */
int
main(int argc, char **argv)
{
    XtAppContext context;

    parse_options(argc, argv);
    toplevel = XtVaAppInitialize(&context, "Wmsimple", NULL, 0,
            &argc, argv, NULL,
            XtNwidth, from_dimensions.width,
            XtNheight, from_dimensions.height,
            NULL);
    app_context = context;
    printf("Initial size: %ux%u\n", from_dimensions.width, from_dimensions.height);
    XtAddEventHandler(toplevel, StructureNotifyMask, False,
            configure_event, NULL);
    XtRealizeWidget(toplevel);
    XtAppMainLoop(app_context);
    return exit_status;
}
