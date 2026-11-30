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
 *	scale_test.c
 *	Font and margin scaling unit tests.
 */

#include "globals.h"

#include <assert.h>

#include "scale.h"
#include "sa_malloc.h"

static struct {
    unsigned scale;
    const char *result;
} margin_result[] = {
    { 75, "\
x3270*fileMenu*leftMargin: 20\n\
x3270*fileMenu*rightMargin: 20\n\
x3270*optionsMenu*rightMargin: 20\n\
x3270*togglesMenu*leftMargin: 20\n\
x3270*fontsMenu*leftMargin: 20\n\
x3270*fontsMenu*rightMargin: 20\n\
x3270*modelsMenu*leftMargin: 20\n\
x3270*modelsMenu*rightMargin: 20\n\
x3270*colorsMenu*leftMargin: 20\n\
x3270*colorsMenu*rightMargin: 20\n\
x3270*codepageMenu*leftMargin: 20\n\
x3270*codepageMenu*rightMargin: 20\n\
x3270*hostMenu*rightMargin: 20\n\
x3270*macrosMenu*rightMargin: 20\n\
x3270*scaleMenu*leftMargin: 20\n" },
    { 100, "\
x3270*fileMenu*leftMargin: 20\n\
x3270*fileMenu*rightMargin: 20\n\
x3270*optionsMenu*rightMargin: 20\n\
x3270*togglesMenu*leftMargin: 20\n\
x3270*fontsMenu*leftMargin: 20\n\
x3270*fontsMenu*rightMargin: 20\n\
x3270*modelsMenu*leftMargin: 20\n\
x3270*modelsMenu*rightMargin: 20\n\
x3270*colorsMenu*leftMargin: 20\n\
x3270*colorsMenu*rightMargin: 20\n\
x3270*codepageMenu*leftMargin: 20\n\
x3270*codepageMenu*rightMargin: 20\n\
x3270*hostMenu*rightMargin: 20\n\
x3270*macrosMenu*rightMargin: 20\n\
x3270*scaleMenu*leftMargin: 20\n" },
    { 150, "\
x3270*fileMenu*leftMargin: 30\n\
x3270*fileMenu*rightMargin: 30\n\
x3270*optionsMenu*rightMargin: 30\n\
x3270*togglesMenu*leftMargin: 30\n\
x3270*fontsMenu*leftMargin: 30\n\
x3270*fontsMenu*rightMargin: 30\n\
x3270*modelsMenu*leftMargin: 30\n\
x3270*modelsMenu*rightMargin: 30\n\
x3270*colorsMenu*leftMargin: 30\n\
x3270*colorsMenu*rightMargin: 30\n\
x3270*codepageMenu*leftMargin: 30\n\
x3270*codepageMenu*rightMargin: 30\n\
x3270*hostMenu*rightMargin: 30\n\
x3270*macrosMenu*rightMargin: 30\n\
x3270*scaleMenu*leftMargin: 30\n" },
    { 250, "\
x3270*fileMenu*leftMargin: 50\n\
x3270*fileMenu*rightMargin: 50\n\
x3270*optionsMenu*rightMargin: 50\n\
x3270*togglesMenu*leftMargin: 50\n\
x3270*fontsMenu*leftMargin: 50\n\
x3270*fontsMenu*rightMargin: 50\n\
x3270*modelsMenu*leftMargin: 50\n\
x3270*modelsMenu*rightMargin: 50\n\
x3270*colorsMenu*leftMargin: 50\n\
x3270*colorsMenu*rightMargin: 50\n\
x3270*codepageMenu*leftMargin: 50\n\
x3270*codepageMenu*rightMargin: 50\n\
x3270*hostMenu*rightMargin: 50\n\
x3270*macrosMenu*rightMargin: 50\n\
x3270*scaleMenu*leftMargin: 50\n" },
    { 300, "\
x3270*fileMenu*leftMargin: 50\n\
x3270*fileMenu*rightMargin: 50\n\
x3270*optionsMenu*rightMargin: 50\n\
x3270*togglesMenu*leftMargin: 50\n\
x3270*fontsMenu*leftMargin: 50\n\
x3270*fontsMenu*rightMargin: 50\n\
x3270*modelsMenu*leftMargin: 50\n\
x3270*modelsMenu*rightMargin: 50\n\
x3270*colorsMenu*leftMargin: 50\n\
x3270*colorsMenu*rightMargin: 50\n\
x3270*codepageMenu*leftMargin: 50\n\
x3270*codepageMenu*rightMargin: 50\n\
x3270*hostMenu*rightMargin: 50\n\
x3270*macrosMenu*rightMargin: 50\n\
x3270*scaleMenu*leftMargin: 50\n" }
};

/**
 * @brief Verify a scale result and release its allocated resources.
 *
 * @param scale Scale percentage to test.
 * @param efont Expected emulator font.
 * @param resources Expected resource text.
 */
static void
verify_font_result(unsigned scale, const char *efont, const char *resources)
{
    scale_t result;

    printf(".");
    fflush(stdout);
    scale_fonts(scale, &result);
    assert(!strcmp(result.efont, efont));
    assert(!strcmp(result.resources, resources));
    scale_free(&result);
    sa_malloc_leak_check();
}

/**
 * @brief Test 100% font resources and display font selection.
 */
static void
test_base_scale(void)
{
    verify_font_result(100, "3270",
	    "x3270*dataLabel.font: "
		"-*-courier-medium-r-normal--14-*-100-100-m-*-iso8859-1\n"
	    "x3270*filename*font: "
		"-misc-fixed-medium-r-normal--13-*-*-*-*-*-iso8859-1\n"
	    "x3270*keyPad*large*font: "
		"-misc-fixed-medium-r-normal--13-*-*-*-*-*-iso8859-1\n"
	    "x3270*keyPad*small*font: "
		"-misc-fixed-medium-r-normal--10-*-*-*-*-*-iso8859-1\n"
	    "x3270*kmPopup*text*font: "
		"-misc-fixed-medium-r-normal--13-*-*-*-*-*-iso8859-1\n"
	    "x3270*smallLabel.font: "
		"-misc-fixed-medium-r-normal--13-*-*-*-*-*-iso8859-1\n"
	    "x3270*value*font: "
		"-misc-fixed-medium-r-normal--13-*-*-*-*-*-iso8859-1\n"
	    "x3270*font: "
		"-*-helvetica-bold-r-normal--14-*-*-*-p-*-iso8859-1\n");
}

/**
 * @brief Test resource generation at a representative non-integral scale.
 */
static void
test_scaled_resources(void)
{
    verify_font_result(120, "3270gt16",
	    "x3270*dataLabel.font: "
		"-*-courier-medium-r-normal--16-*-100-100-m-*-iso8859-1\n"
	    "x3270*filename*font: "
		"-misc-fixed-medium-r-normal--15-*-*-*-*-*-iso8859-1\n"
	    "x3270*keyPad*large*font: "
		"-misc-fixed-medium-r-normal--15-*-*-*-*-*-iso8859-1\n"
	    "x3270*keyPad*small*font: "
		"-misc-fixed-medium-r-normal--12-*-*-*-*-*-iso8859-1\n"
	    "x3270*kmPopup*text*font: "
		"-misc-fixed-medium-r-normal--15-*-*-*-*-*-iso8859-1\n"
	    "x3270*smallLabel.font: "
		"-misc-fixed-medium-r-normal--15-*-*-*-*-*-iso8859-1\n"
	    "x3270*value*font: "
		"-misc-fixed-medium-r-normal--15-*-*-*-*-*-iso8859-1\n"
	    "x3270*font: "
		"-*-helvetica-bold-r-normal--16-*-*-*-p-*-iso8859-1\n");
}

/**
 * @brief Test no-overshoot selection at readability gaps.
 */
static void
test_readability_gaps(void)
{
    printf(".");
    fflush(stdout);

    scale_t result;

    scale_fonts(130, &result);
    assert(strstr(result.resources,
	    "keyPad*large*font: "
	    "-misc-fixed-medium-r-normal--15-*-*-*-*-*-iso8859-1") != NULL);
    assert(strstr(result.resources,
	    "dataLabel.font: "
	    "-*-courier-medium-r-normal--18-*-100-100-m-*-iso8859-1") != NULL);
    scale_free(&result);
    sa_malloc_leak_check();

    scale_fonts(160, &result);
    assert(strstr(result.resources,
	    "keyPad*small*font: "
	    "-misc-fixed-medium-r-normal--15-*-*-*-*-*-iso8859-1") != NULL);
    assert(strstr(result.resources,
	    "dataLabel.font: "
	    "-*-courier-medium-r-normal--20-*-100-100-m-*-iso8859-1") != NULL);
    scale_free(&result);
    sa_malloc_leak_check();
}

/**
 * @brief Test display-font selection boundaries.
 */
static void
test_display_fonts(void)
{
    static const struct {
	unsigned scale;
	const char *efont;
    } cases[] = {
	{ 100, "3270" },
	{ 114, "3270" },
	{ 115, "3270gt16" },
	{ 142, "3270gt16" },
	{ 143, "3270-20" },
	{ 171, "3270-20" },
	{ 172, "3270gt24" },
	{ 228, "3270gt24" },
	{ 229, "3270gt32" },
	{ 250, "3270gt32" }
    };
    size_t i;

    for (i = 0; i < array_count(cases); i++) {
	printf(".");
	fflush(stdout);

	scale_t result;

	scale_fonts(cases[i].scale, &result);
	assert(!strcmp(result.efont, cases[i].efont));
	scale_free(&result);
	sa_malloc_leak_check();
    }
}

/**
 * @brief Test minimum and maximum scale clamping.
 */
static void
test_scale_clamping(void)
{
    printf(".");
    fflush(stdout);

    scale_t low;
    scale_t base;
    scale_t high;
    scale_t maximum;

    scale_fonts(1, &low);
    scale_fonts(100, &base);
    assert(!strcmp(low.efont, base.efont));
    assert(!strcmp(low.resources, base.resources));
    scale_free(&low);
    scale_free(&base);
    sa_malloc_leak_check();

    scale_fonts(1000, &high);
    scale_fonts(250, &maximum);
    assert(!strcmp(high.efont, maximum.efont));
    assert(!strcmp(high.resources, maximum.resources));
    assert(strstr(maximum.resources,
	    "keyPad*large*font: "
	    "-misc-fixed-medium-r-normal--31-*-*-*-*-*-iso8859-1") != NULL);
    assert(strstr(maximum.resources,
	    "keyPad*small*font: "
	    "-misc-fixed-medium-r-normal--21-*-*-*-*-*-iso8859-1") != NULL);
    assert(strstr(maximum.resources,
	    "dataLabel.font: "
	    "-*-courier-medium-r-normal--34-*-100-100-m-*-iso8859-1") != NULL);
    assert(strstr(maximum.resources,
	    "x3270*font: "
	    "-*-helvetica-bold-r-normal--35-*-*-*-p-*-iso8859-1") != NULL);
    scale_free(&high);
    scale_free(&maximum);
    sa_malloc_leak_check();
}

/**
 * @brief Run the margin scaling tests.
 */
static void
test_scale_margins(void)
{
    for (unsigned i = 0; i < array_count(margin_result); i++) {
	char *margin_resources = scale_margins(margin_result[i].scale);

	assert(!strcmp(margin_resources, margin_result[i].result));
	Free(margin_resources);
	printf(".");
	fflush(stdout);
    }

    sa_malloc_leak_check();
}

/**
 * @brief Run the scaling unit tests.
 *
 * @param argc Argument count.
 * @param argv Argument vector.
 *
 * @return Process status.
 */
int
main(int argc _is_unused, char *argv[] _is_unused)
{
    test_base_scale();
    test_scaled_resources();
    test_readability_gaps();
    test_display_fonts();
    test_scale_clamping();
    test_scale_margins();
    printf("\nPASS\n");
    return 0;
}
