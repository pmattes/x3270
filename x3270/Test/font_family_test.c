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
 *	font_family_test.c
 *	XLFD family selector unit tests.
 */

#include "globals.h"

#include <assert.h>

#include "font_family.h"
#include "sa_malloc.h"

/**
 * @brief Verify selector generation and release the result.
 *
 * @param fonts Font names to examine.
 * @param nfonts Number of font names.
 * @param charsets Required display charsets.
 * @param expected Expected selectors in order.
 * @param nexpected Number of expected selectors.
 */
static void
verify(const char *const *fonts, size_t nfonts, const char *charsets,
	const char *const *expected, size_t nexpected)
{
    font_family_list_t result;
    size_t i;

    font_family_list(fonts, nfonts, charsets, &result);
    assert(result.count == nexpected);
    for (i = 0; i < result.count; i++) {
	assert(!strcmp(result.names[i], expected[i]));
    }
    font_family_list_free(&result);
    sa_malloc_leak_check();
}

/**
 * @brief Test that only compatible full XLFD names become selectors.
 */
static void
test_eligible_families(void)
{
    static const char *const fonts[] = {
	"-misc-fixed-medium-i-normal--13-120-75-75-c-70-iso8859-1",
	"-adobe-courier-bold-r-normal--14-100-100-100-m-80-iso8859-1",
	"-misc-fixed-medium-r-normal--13-120-75-75-c-70-iso10646-1",
	"-misc-boldonly-bold-r-normal--13-120-75-75-c-70-iso8859-1",
	"-adobe-courier-medium-r-normal--14-100-100-100-m-80-iso8859-1",
	"-misc-variable-medium-r-normal--13-120-75-75-p-70-iso8859-1",
	"-*-wild-medium-r-normal--13-120-75-75-c-70-iso8859-1",
	"fixed"
    };
    static const char *const expected[] = {
	"boldonly-bold",
	"courier-bold",
	"courier-medium",
	"fixed-medium-i",
	"fixed-medium-r"
    };

    verify(fonts, array_count(fonts), "3270cg-1a,iso8859-1", expected,
	    array_count(expected));
    printf(".");
    fflush(stdout);
}

/**
 * @brief Test charset matching for non-Latin and Unicode-only lists.
 */
static void
test_charset_selection(void)
{
    static const char *const fonts[] = {
	"-one-latin-medium-r-normal--14-100-100-100-m-80-iso8859-1",
	"-two-unicode-medium-r-normal--14-100-100-100-m-80-iso10646-1",
	"-three-japanese-medium-r-normal--14-100-100-100-m-80-jisx0208.1990-0"
    };
    static const char *const japanese[] = {
	"japanese"
    };
    static const char *const unicode[] = {
	"unicode"
    };

    verify(fonts, array_count(fonts), "jisx0208.1990-0", japanese,
	    array_count(japanese));
    verify(fonts, array_count(fonts), "iso10646-1", unicode,
	    array_count(unicode));
    printf(".");
    fflush(stdout);
}

/**
 * @brief Test foundry omission and disambiguation.
 */
static void
test_foundry_selection(void)
{
    static const char *const fonts[] = {
	"-b&h-lucidatypewriter-bold-r-normal--14-100-100-100-m-80-iso8859-1",
	"-b&h-lucidatypewriter-medium-r-normal--14-100-100-100-m-80-iso8859-1",
	"-misc-fixed-medium-r-normal--14-100-100-100-m-80-iso8859-1",
	"-sony-fixed-medium-r-normal--14-100-100-100-m-80-iso8859-1"
    };
    static const char *const expected[] = {
	"lucidatypewriter-bold",
	"lucidatypewriter-medium",
	"misc-fixed",
	"sony-fixed"
    };

    verify(fonts, array_count(fonts), "iso8859-1", expected,
	    array_count(expected));
    printf(".");
    fflush(stdout);
}

/**
 * @brief Test that slant variants have distinct selectors.
 */
static void
test_slant_selection(void)
{
    static const char *const fonts[] = {
	"-misc-fixed-medium-o-normal--14-100-100-100-m-80-iso8859-1",
	"-misc-fixed-medium-r-normal--14-100-100-100-m-80-iso8859-1"
    };
    static const char *const expected[] = {
	"fixed-medium-o",
	"fixed-medium-r"
    };

    verify(fonts, array_count(fonts), "iso8859-1", expected,
	    array_count(expected));
    printf(".");
    fflush(stdout);
}

/**
 * @brief Test that setwidth variants have distinct selectors.
 */
static void
test_setwidth_selection(void)
{
    static const char *const fonts[] = {
	"-misc-fixed-medium-r-normal--14-100-100-100-m-80-iso8859-1",
	"-misc-fixed-medium-r-semicondensed--14-100-100-100-m-80-iso8859-1"
    };
    static const char *const expected[] = {
	"fixed-medium-r-normal",
	"fixed-medium-r-semicondensed"
    };

    verify(fonts, array_count(fonts), "iso8859-1", expected,
	    array_count(expected));
    printf(".");
    fflush(stdout);
}

/**
 * @brief Run the XLFD family selector tests.
 *
 * @param argc Argument count.
 * @param argv Argument vector.
 *
 * @return Process status.
 */
int
main(int argc _is_unused, char *argv[] _is_unused)
{
    test_eligible_families();
    test_charset_selection();
    test_foundry_selection();
    test_slant_selection();
    test_setwidth_selection();
    printf("\nPASS\n");
    return 0;
}
