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
 *	scale.c
 *	Font and margin resource selection for display scaling.
 */

#include "globals.h"

#include <string.h>

#include "scale.h"
#include "varbuf.h"

#define MIN_SCALE	100
#define MAX_SCALE	250

#define FONT_BASE	14
#define MARGIN_BASE	20

#define FIXED_NAME	"-misc-fixed-medium-r-normal--xxx-*-*-*-*-*-iso8859-1"
#define COURIER_NAME	"-*-courier-medium-r-normal--xxx-*-100-100-m-*-iso8859-1"
#define HELVETICA_NAME	"-*-helvetica-bold-r-normal--xxx-*-*-*-p-*-iso8859-1"

typedef struct {
    const char *type;
    unsigned base;
    unsigned font;
} object_font_t;

typedef struct {
    const char *template;
    const unsigned *sizes;
    size_t nsizes;
} readable_font_t;

typedef struct {
    const char *name;
    unsigned size;
} display_font_t;

static const char *font_names[] = { FIXED_NAME, COURIER_NAME, HELVETICA_NAME, NULL };

static const unsigned fixed_sizes[] = {
    7, 8, 9, 10, 11, 12, 13, 14, 15, 18, 20, 21, 27, 29, 31, 33, 35, 36,
    37, 38, 40, 41, 42, 43, 44, 45, 46, 47, 48, 49, 50
};
static const unsigned courier_sizes[] = {
    10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 24, 25, 29, 33, 34
};
static const unsigned helvetica_sizes[] = {
    13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29,
    30, 31, 32, 33, 34, 35, 36, 37, 38, 39, 40, 41, 42, 43, 44, 45, 46,
    47, 48, 49, 50
};
static readable_font_t readable_fonts[] = {
    { FIXED_NAME, fixed_sizes, array_count(fixed_sizes) },
    { COURIER_NAME, courier_sizes, array_count(courier_sizes) },
    { HELVETICA_NAME, helvetica_sizes, array_count(helvetica_sizes) }
};
static const object_font_t object_fonts[] = {
    { "dataLabel.", 14, 1 },
    { "filename*", 13, 0 },
    { "keyPad*large*", 13, 0 },
    { "keyPad*small*", 10, 0 },
    { "kmPopup*text*", 13, 0 },
    { "smallLabel.", 13, 0 },
    { "value*", 13, 0 },
    { "", 14, 2 }
};
static const display_font_t display_fonts[] = {
    { "3270", 14 },
    { "3270gt16", 16 },
    { "3270-20", 20 },
    { "3270gt24", 24 },
    { "3270gt32", 32 }
};
static const char *margins[] = {
    "x3270*fileMenu*leftMargin",
    "x3270*fileMenu*rightMargin",
    "x3270*optionsMenu*rightMargin",
    "x3270*togglesMenu*leftMargin",
    "x3270*fontsMenu*leftMargin",
    "x3270*fontsMenu*rightMargin",
    "x3270*modelsMenu*leftMargin",
    "x3270*modelsMenu*rightMargin",
    "x3270*colorsMenu*leftMargin",
    "x3270*colorsMenu*rightMargin",
    "x3270*codepageMenu*leftMargin",
    "x3270*codepageMenu*rightMargin",
    "x3270*hostMenu*rightMargin",
    "x3270*macrosMenu*rightMargin",
    "x3270*scaleMenu*leftMargin"
};

/**
 * @brief Select the largest available size no greater than the target.
 *
 * @param sizes Ascending list of readable sizes.
 * @param nsizes Number of entries in sizes.
 * @param target Desired size.
 *
 * @return The selected size.
 */
static unsigned
select_size(const unsigned *sizes, size_t nsizes, unsigned target)
{
    unsigned selected = sizes[0];
    size_t i;

    for (i = 1; i < nsizes && sizes[i] <= target; i++) {
	selected = sizes[i];
    }
    return selected;
}

/**
 * @brief Append an XLFD with its size placeholder replaced.
 *
 * @param output Destination buffer.
 * @param template Font template containing "xxx".
 * @param size Size to substitute.
 */
static void
append_font_name(varbuf_t *output, const char *template, unsigned size)
{
    const char *placeholder = strstr(template, "xxx");

    vb_append(output, template, (size_t)(placeholder - template));
    vb_appendf(output, "%u", size);
    vb_appends(output, placeholder + 3);
}

/**
 * @brief Clamp a scale value.
 *
 * @param[in] scale	Input scale percentage
 * @returns clamped scale percentage
 */
static unsigned
clamp(unsigned scale)
{
    if (scale < MIN_SCALE) {
	return MIN_SCALE;
    }
    if (scale > MAX_SCALE) {
	return MAX_SCALE;
    }
    return scale;
}

/**
 * @brief Generate scaled font resources and select an emulator font.
 *
 * @param[in] scale	Scale percentage, clamped to 100 through 250.
 * @param[out] result	Result to initialize.
 */
void
scale_fonts(unsigned scale, scale_t *result)
{
    varbuf_t resources;
    size_t i;

    scale = clamp(scale);
    vb_init(&resources);
    for (i = 0; i < array_count(object_fonts); i++) {
	const object_font_t *object = &object_fonts[i];
	const readable_font_t *font = &readable_fonts[object->font];
	unsigned target = (object->base * scale) / 100;
	unsigned selected = select_size(font->sizes, font->nsizes, target);

	if (object->type[0]) {
	    vb_appendf(&resources, "x3270*%sfont: ", object->type);
	} else {
	    vb_appends(&resources, "x3270*font: ");
	}
	append_font_name(&resources, font->template, selected);
	vb_appends(&resources, "\n");
    }
    result->resources = vb_consume(&resources);

    result->efont = display_fonts[0].name;
    for (i = 1; i < array_count(display_fonts); i++) {
	if (display_fonts[i].size > (FONT_BASE * scale) / 100) {
	    break;
	}
	result->efont = display_fonts[i].name;
    }
}

/**
 * @brief Generate scaled margin resources.
 *
 * @param[in] scale	Scale percentage, will be clamped.
 * @returns Resource values.
 */
char *
scale_margins(unsigned scale)
{
    varbuf_t r;

    scale = clamp(scale);
    vb_init(&r);
    for (size_t i = 0; i < array_count(margins); i++) {
	vb_appendf(&r, "%s: %d\n", margins[i], (MARGIN_BASE * scale) / 100);
    }
    return vb_consume(&r);
}

/**
 * @brief Release resources allocated by scale_fonts.
 *
 * @param result Result to release.
 */
void
scale_free(scale_t *result)
{
    Free(result->resources);
    result->resources = NULL;
    result->efont = NULL;
}

/**
 * @brief Set the discrete sizes for a font.
 *
 * @param[in] index	Index of font
 * @param[in] sizes	Array of fixed sizes
 * @param[in] count	Number of elements in the array
 */
void
scale_set_sizes(int index, unsigned *sizes, unsigned count)
{
    readable_fonts[index].sizes = sizes;
    readable_fonts[index].nsizes = count;
}

/**
 * @brief Return the set of font names used for scaling.
 *
 * @returns array of names, NULL-terminated
 */
const char **
scaled_font_names(void)
{
    return font_names;
}
