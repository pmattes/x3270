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
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define DEFAULT_LOWER_WIDTH 320
#define DEFAULT_LOWER_HEIGHT 240
#define DEFAULT_UPPER_WIDTH 640
#define DEFAULT_UPPER_HEIGHT 480

typedef struct {
    unsigned width;
    unsigned height;
} dimensions_t;

static XtAppContext app_context;
static Widget toplevel;
static dimensions_t lower_dimensions = {
    DEFAULT_LOWER_WIDTH, DEFAULT_LOWER_HEIGHT
};
static dimensions_t upper_dimensions = {
    DEFAULT_UPPER_WIDTH, DEFAULT_UPPER_HEIGHT
};
static dimensions_t from_dimensions;
static dimensions_t to_dimensions;
static dimensions_t initial_dimensions;
static dimensions_t expected_dimensions;
static dimensions_t stride_dimensions;
static dimensions_t current_dimensions;
static bool once;
static bool stride;
static bool attach;
static bool xresize;
static bool stride_complete;
static bool have_from;
static bool have_to;
static bool started;
static bool pending;
static bool finished;
static bool have_current_dimensions;
static bool timeout_pending;
static XtInputId attach_input_id;
static int exit_status;
static uint32_t random_state;
static XtIntervalId configure_timeout_id;

static void configure_timeout(XtPointer client_data,
        XtIntervalId *interval_id);
static void next_resize_timeout(XtPointer client_data,
        XtIntervalId *interval_id);
static void attach_input(XtPointer client_data, int *source,
        XtInputId *input_id);

/**
 * Print command-line usage information.
 */
static void
usage(FILE *stream)
{
    fprintf(stream,
            "Usage: wmtest [options]\n"
            "\n"
            "Options:\n"
            "  --lower WxH  lower random size bounds (default %ux%u)\n"
            "  --upper WxH  upper random size bounds (default %ux%u)\n"
            "  --from WxH   initial size for --once\n"
            "  --to WxH     requested size for --once\n"
            "  --once       resize from --from to --to, then exit\n"
            "  --stride     walk between --lower and --upper by one pixel\n"
            "  --attach     display the window ID and wait before resizing\n"
            "  --xresize    use XResizeWindow instead of XtVaSetValues\n"
            "  --help       show this help\n",
            DEFAULT_LOWER_WIDTH, DEFAULT_LOWER_HEIGHT,
            DEFAULT_UPPER_WIDTH, DEFAULT_UPPER_HEIGHT);
}

/**
 * Report a command-line error and terminate.
 */
static void
usage_error(const char *message)
{
    fprintf(stderr, "wmtest: %s\n", message);
    usage(stderr);
    exit(EXIT_FAILURE);
}

/**
 * Parse a WIDTHxHEIGHT dimension string.
 */
static dimensions_t
parse_dimensions(const char *text)
{
    char extra;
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
    extra = *end;
    if (errno || end == text || extra != '\0' ||
            width == 0 || height == 0 ||
            width > USHRT_MAX || height > USHRT_MAX) {
        usage_error("dimensions must be positive and no larger than 65535");
    }
    return (dimensions_t){ (unsigned)width, (unsigned)height };
}

/**
 * Parse command-line options.
 */
static void
parse_options(int argc, char **argv)
{
    int i;

    for (i = 1; i < argc; i++) {
        const char *option = argv[i];
        const char *value = NULL;

        if (!strcmp(option, "--help")) {
            usage(stdout);
            exit(EXIT_SUCCESS);
        }
        if (!strcmp(option, "--once")) {
            once = true;
            continue;
        }
        if (!strcmp(option, "--stride")) {
            stride = true;
            continue;
        }
        if (!strcmp(option, "--attach")) {
            attach = true;
            continue;
        }
        if (!strcmp(option, "--xresize")) {
            xresize = true;
            continue;
        }
        if (!strncmp(option, "--lower=", 8)) {
            value = option + 8;
            lower_dimensions = parse_dimensions(value);
            continue;
        }
        if (!strncmp(option, "--upper=", 8)) {
            value = option + 8;
            upper_dimensions = parse_dimensions(value);
            continue;
        }
        if (!strncmp(option, "--from=", 7)) {
            value = option + 7;
            from_dimensions = parse_dimensions(value);
            have_from = true;
            continue;
        }
        if (!strncmp(option, "--to=", 5)) {
            value = option + 5;
            to_dimensions = parse_dimensions(value);
            have_to = true;
            continue;
        }
        if (!strcmp(option, "--lower") || !strcmp(option, "--upper") ||
                !strcmp(option, "--from") || !strcmp(option, "--to")) {
            if (++i == argc) {
                usage_error("missing value for dimension option");
            }
            value = argv[i];
            if (!strcmp(option, "--lower")) {
                lower_dimensions = parse_dimensions(value);
            } else if (!strcmp(option, "--upper")) {
                upper_dimensions = parse_dimensions(value);
            } else if (!strcmp(option, "--from")) {
                from_dimensions = parse_dimensions(value);
                have_from = true;
            } else {
                to_dimensions = parse_dimensions(value);
                have_to = true;
            }
            continue;
        }
        usage_error("unknown option");
    }
    if (once) {
        if (stride) {
            usage_error("--once and --stride cannot be combined");
        }
        if (!have_from || !have_to) {
            usage_error("--once requires both --from and --to");
        }
        initial_dimensions = from_dimensions;
    } else {
        if (have_from || have_to) {
            usage_error("--from and --to require --once");
        }
        if (lower_dimensions.width > upper_dimensions.width ||
                lower_dimensions.height > upper_dimensions.height) {
            usage_error("each lower dimension must not exceed its upper dimension");
        }
        if (stride &&
                lower_dimensions.width == upper_dimensions.width &&
                lower_dimensions.height == upper_dimensions.height) {
            usage_error("--stride requires at least one size range");
        }
        initial_dimensions = lower_dimensions;
    }
    stride_dimensions = initial_dimensions;
}

/**
 * Generate a pseudo-random value in an inclusive range.
 */
static unsigned
random_in_range(unsigned low, unsigned high)
{
    random_state = random_state * 1103515245U + 12345U;
    return low + (random_state % (high - low + 1));
}

/**
 * Select the next requested window dimensions.
 */
static dimensions_t
next_dimensions(void)
{
    return (dimensions_t){
        random_in_range(lower_dimensions.width, upper_dimensions.width),
        random_in_range(lower_dimensions.height, upper_dimensions.height)
    };
}

/**
 * Select the next one-pixel stride size.
 */
static dimensions_t
next_stride_dimensions(void)
{
    static unsigned phase;

    for (;;) {
        switch (phase) {
        case 0:
            if (stride_dimensions.height < upper_dimensions.height) {
                stride_dimensions.height++;
                return stride_dimensions;
            }
            phase = 1;
            break;
        case 1:
            if (stride_dimensions.width < upper_dimensions.width) {
                stride_dimensions.width++;
                return stride_dimensions;
            }
            phase = 2;
            break;
        case 2:
            if (stride_dimensions.width > lower_dimensions.width) {
                stride_dimensions.width--;
                return stride_dimensions;
            }
            phase = 3;
            break;
        case 3:
            if (stride_dimensions.height > lower_dimensions.height) {
                stride_dimensions.height--;
                return stride_dimensions;
            }
            phase = 4;
            break;
        case 4:
            if (stride_dimensions.width < upper_dimensions.width) {
                stride_dimensions.width++;
                return stride_dimensions;
            }
            phase = 5;
            break;
        case 5:
            if (stride_dimensions.height < upper_dimensions.height) {
                stride_dimensions.height++;
                return stride_dimensions;
            }
            phase = 6;
            break;
        case 6:
            if (stride_dimensions.height > lower_dimensions.height) {
                stride_dimensions.height--;
                if (stride_dimensions.height == lower_dimensions.height &&
                        stride_dimensions.width == lower_dimensions.width) {
                    stride_complete = true;
                }
                return stride_dimensions;
            }
            phase = 7;
            break;
        case 7:
            if (stride_dimensions.width > lower_dimensions.width) {
                stride_dimensions.width--;
                if (stride_dimensions.width == lower_dimensions.width) {
                    stride_complete = true;
                }
                return stride_dimensions;
            }
            stride_complete = true;
            return stride_dimensions;
        }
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
 * Request a resize and record the dimensions to validate.
 */
static void
request_resize(void)
{
    Dimension width;
    Dimension height;
    XWindowAttributes attrs;

    expected_dimensions = once? to_dimensions:
        (stride? next_stride_dimensions(): next_dimensions());
    pending = true;
    printf("Resize request: %ux%u\n", expected_dimensions.width,
            expected_dimensions.height);
    fflush(stdout);

    XGetWindowAttributes(XtDisplay(toplevel), XtWindow(toplevel), &attrs);
    XtVaGetValues(toplevel,
            XtNwidth, &width,
            XtNheight, &height,
            NULL);
    printf("'Before' dimensions (X): %dx%d\n", attrs.width, attrs.height);
    printf("'Before' dimensions (Xt): %dx%d\n", width, height);
    fflush(stdout);

    if (xresize) {
	if (expected_dimensions.width == attrs.width || expected_dimensions.height == attrs.height) {
	    /* Do what Xt does -- use XConfigureWindow. */
	    XWindowChanges changes;
	    unsigned value_mask = 0;

	    memset(&changes, 0, sizeof(changes));
	    if (expected_dimensions.width != attrs.width) {
		value_mask |= CWWidth;
		changes.width = expected_dimensions.width;
	    }
	    if (expected_dimensions.height != attrs.height) {
		value_mask |= CWHeight;
		changes.height = expected_dimensions.height;
	    }
	    XConfigureWindow(XtDisplay(toplevel), XtWindow(toplevel), value_mask, &changes);
	} else {
	    XResizeWindow(XtDisplay(toplevel), XtWindow(toplevel),
		    expected_dimensions.width, expected_dimensions.height);
	}
    } else {
        XtVaSetValues(toplevel,
                XtNwidth, expected_dimensions.width,
                XtNheight, expected_dimensions.height,
                NULL);
    }
    XFlush(XtDisplay(toplevel));

    XGetWindowAttributes(XtDisplay(toplevel), XtWindow(toplevel), &attrs);
    XtVaGetValues(toplevel,
            XtNwidth, &width,
            XtNheight, &height,
            NULL);
    printf("'After' dimensions (X): %dx%d", attrs.width, attrs.height);
    if ((unsigned)attrs.width != expected_dimensions.width) {
	printf(" *** width is %+d from expected", attrs.width - expected_dimensions.width);
    }
    if ((unsigned)attrs.height != expected_dimensions.height) {
	printf(" *** height is %+d from expected", attrs.height - expected_dimensions.height);
    }
    printf("\n");
    printf("'After' dimensions (Xt): %dx%d", width, height);
    if (width != expected_dimensions.width) {
	printf(" *** width is %+d from expected", width - expected_dimensions.width);
    }
    if (height != expected_dimensions.height) {
	printf(" *** height is %+d from expected", height - expected_dimensions.height);
    }
    printf("\n");
    fflush(stdout);

    configure_timeout_id = XtAppAddTimeOut(app_context, 1000,
            configure_timeout, NULL);
    timeout_pending = true;
}

/**
 * Report a resize request that received no ConfigureNotify.
 */
static void
configure_timeout(XtPointer client_data, XtIntervalId *interval_id)
{
    XWindowAttributes attributes;
    Dimension xt_height;
    Dimension xt_width;

    (void)client_data;
    (void)interval_id;
    timeout_pending = false;
    if (pending) {
        pending = false;
        fprintf(stdout,
                "Timeout: no ConfigureNotify for requested %ux%u\n",
                expected_dimensions.width, expected_dimensions.height);
        fflush(stdout);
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
        fflush(stdout);
        finish(EXIT_FAILURE);
    }
}

/**
 * Display the window ID and wait for the user to attach an event tracer.
 */
static void
wait_for_attach(void)
{
    printf("Window ID: 0x%lx\n", (unsigned long)XtWindow(toplevel));
    printf("Attach xev to the window, then press Return.\n");
    fflush(stdout);
    attach_input_id = XtAppAddInput(app_context, 0,
            (XtPointer)XtInputReadMask, attach_input, NULL);
}

/**
 * Start resizing after the attach input receives a newline.
 */
static void
attach_input(XtPointer client_data, int *source, XtInputId *input_id)
{
    char character;
    ssize_t count;

    (void)client_data;
    (void)input_id;
    count = read(*source, &character, 1);
    if (count < 0) {
        if (errno == EINTR) {
            return;
        }
        fprintf(stderr, "wmtest: read from stdin failed: %s\n",
                strerror(errno));
        fflush(stderr);
        XtRemoveInput(attach_input_id);
        finish(EXIT_FAILURE);
        return;
    }
    if (count == 0) {
        fprintf(stderr, "wmtest: stdin closed before Return was pressed\n");
        fflush(stderr);
        XtRemoveInput(attach_input_id);
        finish(EXIT_FAILURE);
        return;
    }
    if (character == '\n') {
        XtRemoveInput(attach_input_id);
        XtAppAddTimeOut(app_context, 1, next_resize_timeout, NULL);
    }
}

/**
 * Issue the next resize after a successful ConfigureNotify.
 */
static void
next_resize_timeout(XtPointer client_data, XtIntervalId *interval_id)
{
    (void)client_data;
    (void)interval_id;
    request_resize();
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
    fflush(stdout);
    if (!started) {
        current_dimensions = (dimensions_t){
            (unsigned)configure->width, (unsigned)configure->height
        };
        have_current_dimensions = true;
        started = true;
        if (attach) {
            wait_for_attach();
        } else {
	    printf("Pausing to ensure window appears\n");
	    fflush(stdout);
            XtAppAddTimeOut(app_context, 1000, next_resize_timeout, NULL);
        }
        return;
    }
    if (!pending) {
        current_dimensions = (dimensions_t){
            (unsigned)configure->width, (unsigned)configure->height
        };
        have_current_dimensions = true;
        return;
    }
    if ((unsigned)configure->width == expected_dimensions.width &&
            (unsigned)configure->height == expected_dimensions.height) {
        if (timeout_pending) {
            XtRemoveTimeOut(configure_timeout_id);
            timeout_pending = false;
        }
        pending = false;
        printf("Match: %ux%u\n", expected_dimensions.width,
                expected_dimensions.height);
        fflush(stdout);
        if (once || (stride && stride_complete)) {
            if (stride && stride_complete) {
                printf("Stride complete\n");
                fflush(stdout);
            }
            finish(EXIT_SUCCESS);
        } else {
            XtAppAddTimeOut(app_context, 1, next_resize_timeout, NULL);
        }
        current_dimensions = expected_dimensions;
        have_current_dimensions = true;
        return;
    }
    if (have_current_dimensions &&
            (unsigned)configure->width == current_dimensions.width &&
            (unsigned)configure->height == current_dimensions.height) {
        printf("Ignoring stale ConfigureNotify: %ux%u\n",
                current_dimensions.width, current_dimensions.height);
        fflush(stdout);
        return;
    }
    if (timeout_pending) {
        XtRemoveTimeOut(configure_timeout_id);
        timeout_pending = false;
    }
    pending = false;
    fprintf(stdout,
            "Mismatch: expected %ux%u, actual %ux%u\n",
            expected_dimensions.width, expected_dimensions.height,
            configure->width, configure->height);
    fflush(stdout);
    finish(EXIT_FAILURE);
}

/**
 * Run the Xt application.
 */
int
main(int argc, char **argv)
{
    XtAppContext context;
    Display *display;

    parse_options(argc, argv);
    random_state = (uint32_t)time(NULL) ^ (uint32_t)getpid();
    toplevel = XtVaAppInitialize(&context, "Wmtest", NULL, 0,
            &argc, argv, NULL,
            XtNwidth, initial_dimensions.width,
            XtNheight, initial_dimensions.height,
            NULL);
    app_context = context;
    display = XtDisplay(toplevel);
    printf("Initial size: %ux%u\n", initial_dimensions.width,
            initial_dimensions.height);
    fflush(stdout);
    XtAddEventHandler(toplevel, StructureNotifyMask, False,
            configure_event, NULL);
    XtRealizeWidget(toplevel);
    XtAppMainLoop(app_context);
    XFlush(display);
    return exit_status;
}
