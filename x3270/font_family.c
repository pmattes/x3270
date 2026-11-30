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
 *	font_family.c
 *	X11-independent XLFD family selector generation.
 */

#include "globals.h"

#include <stdlib.h>
#include <strings.h>

#include "font_family.h"
#include "utils.h"

/**
 * @brief Test whether a character set is required.
 *
 * @param charset Character set to find.
 * @param required Comma-separated required character sets.
 *
 * @return True if charset appears in required.
 */
static bool
charset_required(const char *charset, const char *required)
{
    char *copy = NewString(required);
    char *s = copy;
    char *token;
    bool found = false;

    while ((token = strsep(&s, ",")) != NULL) {
	if (!strcasecmp(charset, token)) {
	    found = true;
	    break;
	}
    }
    Free(copy);
    return found;
}

/**
 * @brief Test whether an XLFD can provide a family selector.
 *
 * @param fields Parsed XLFD fields.
 * @param required_charsets Comma-separated required display character sets.
 *
 * @return True if the XLFD has an eligible face, spacing and character set.
 */
static bool
family_eligible(char **fields, const char *required_charsets)
{
    char *charset;
    bool eligible;

    if (!strcmp(fields[0], "*") || !strcmp(fields[1], "*") ||
	    !*fields[2] || !strcmp(fields[2], "*") ||
	    !*fields[3] || !strcmp(fields[3], "*") ||
	    !*fields[4] || !strcmp(fields[4], "*") ||
	    (strcasecmp(fields[10], "c") && strcasecmp(fields[10], "m"))) {
	return false;
    }
    charset = Asprintf("%s-%s", fields[12], fields[13]);
    eligible = charset_required(charset, required_charsets) ||
	(!strcasecmp(charset, "iso10646-1") &&
	 charset_required("iso8859-1", required_charsets));
    Free(charset);
    return eligible;
}

/**
 * @brief Split a complete XLFD into its fourteen fields.
 *
 * @param font XLFD name.
 *
 * @return Allocated field array, or NULL if font is not a full XLFD.
 */
static char **
split_xlfd(const char *font)
{
    char *copy;
    char *s;
    char **fields;
    unsigned i;

    if (font[0] != '-') {
	return NULL;
    }
    copy = NewString(font + 1);
    fields = (char **)Malloc(14 * sizeof(*fields));
    s = copy;
    for (i = 0; i < 13; i++) {
	fields[i] = strsep(&s, "-");
	if (fields[i] == NULL) {
	    Free(fields);
	    Free(copy);
	    return NULL;
	}
    }
    fields[13] = s;
    if (s == NULL || strchr(s, '-') != NULL) {
	Free(fields);
	Free(copy);
	return NULL;
    }
    return fields;
}

/**
 * @brief Free fields returned by split_xlfd().
 *
 * @param fields Field array to free.
 */
static void
free_xlfd(char **fields)
{
    if (fields != NULL) {
	Free(fields[0]);
	Free(fields);
    }
}

/**
 * @brief Test whether a selector is already in a family list.
 *
 * @param list Family selector list.
 * @param name Selector to find.
 *
 * @return True if name already appears in list.
 */
static bool
family_known(const font_family_list_t *list, const char *name)
{
    size_t i;

    for (i = 0; i < list->count; i++) {
	if (!strcasecmp(list->names[i], name)) {
	    return true;
	}
    }
    return false;
}

/**
 * @brief Construct a partial selector for an XLFD face.
 *
 * @param fields Parsed XLFD fields.
 *
 * @param foundry True if the foundry must be included.
 * @param weight True if the weight must be included.
 * @param slant True if the slant must be included.
 * @param setwidth True if the setwidth must be included.
 *
 * @return Allocated selector.
 */
static char *
family_selector(char **fields, bool foundry, bool weight, bool slant,
	bool setwidth)
{
    if (setwidth) {
	if (foundry) {
	    return Asprintf("%s-%s-%s-%s-%s", fields[0], fields[1],
		    fields[2], fields[3], fields[4]);
	}
	return Asprintf("%s-%s-%s-%s", fields[1], fields[2], fields[3],
		fields[4]);
    }
    if (slant) {
	if (foundry) {
	    return Asprintf("%s-%s-%s-%s", fields[0], fields[1],
		    fields[2], fields[3]);
	}
	return Asprintf("%s-%s-%s", fields[1], fields[2], fields[3]);
    }
    if (weight) {
	if (foundry) {
	    return Asprintf("%s-%s-%s", fields[0], fields[1], fields[2]);
	}
	return Asprintf("%s-%s", fields[1], fields[2]);
    }
    return foundry? Asprintf("%s-%s", fields[0], fields[1]):
	    NewString(fields[1]);
}

/**
 * @brief Determine which XLFD face attributes a family selector needs.
 *
 * @param fields Parsed XLFD fields for one family member.
 * @param fonts Font names to examine.
 * @param nfonts Number of font names.
 * @param required_charsets Comma-separated required display character sets.
 * @param foundries Returns whether the selector must include foundry.
 * @param weights Returns whether the selector must include weight.
 * @param slants Returns whether the selector must include slant.
 * @param setwidths Returns whether the selector must include setwidth.
 *
 */
static void
family_variants(char **fields, const char *const *fonts, size_t nfonts,
	const char *required_charsets, bool *foundries, bool *weights,
	bool *slants, bool *setwidths)
{
    size_t i;

    *foundries = false;
    *weights = strcasecmp(fields[2], "medium") != 0;
    *slants = strcasecmp(fields[3], "r") != 0;
    *setwidths = strcasecmp(fields[4], "normal") != 0;
    for (i = 0; i < nfonts; i++) {
	char **other = split_xlfd(fonts[i]);

	if (other != NULL && family_eligible(other, required_charsets) &&
		!strcasecmp(fields[1], other[1])) {
	    if (strcasecmp(fields[0], other[0])) {
		*foundries = true;
	    } else {
		*weights |= strcasecmp(fields[2], other[2]) != 0;
		*slants |= strcasecmp(fields[3], other[3]) != 0;
		*setwidths |= strcasecmp(fields[4], other[4]) != 0;
	    }
	}
	free_xlfd(other);
    }
}

/**
 * @brief Compare two family selectors alphabetically without case.
 *
 * @param v1 First selector pointer.
 * @param v2 Second selector pointer.
 *
 * @return Negative, zero or positive as v1 sorts before, equals or follows v2.
 */
static int
family_compare(const void *v1, const void *v2)
{
    const char *const *s1 = v1;
    const char *const *s2 = v2;

    return strcasecmp(*s1, *s2);
}

/**
 * @brief Derive unique foundry-family selectors from a list of XLFD names.
 *
 * @param fonts Font names to examine.
 * @param nfonts Number of font names.
 * @param required_charsets Comma-separated required display charsets.
 * @param result Initialized result list.
 */
void
font_family_list(const char *const *fonts, size_t nfonts,
	const char *required_charsets, font_family_list_t *result)
{
    size_t i;

    result->names = NULL;
    result->count = 0;
    for (i = 0; i < nfonts; i++) {
	char **fields = split_xlfd(fonts[i]);
	char *name;
	bool foundries;
	bool weights;
	bool slants;
	bool setwidths;

	if (fields == NULL || !family_eligible(fields, required_charsets)) {
	    free_xlfd(fields);
	    continue;
	}
	family_variants(fields, fonts, nfonts, required_charsets, &foundries,
		&weights, &slants, &setwidths);
	name = family_selector(fields, foundries, weights || slants || setwidths,
		slants || setwidths, setwidths);
	free_xlfd(fields);
	if (family_known(result, name)) {
	    Free(name);
	    continue;
	}
	result->names = (char **)Realloc(result->names,
		(result->count + 1) * sizeof(*result->names));
	result->names[result->count++] = name;
    }
    qsort(result->names, result->count, sizeof(*result->names),
	    family_compare);
}

/**
 * @brief Release a list returned by font_family_list().
 *
 * @param list List to release.
 */
void
font_family_list_free(font_family_list_t *list)
{
    size_t i;

    for (i = 0; i < list->count; i++) {
	Free(list->names[i]);
    }
    Free(list->names);
    list->names = NULL;
    list->count = 0;
}
