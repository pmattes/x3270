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
 *	xlfd.h
 *		X Logical Font Description (XLFD) conventions.
 */

#if !defined(_XLFD_H_) /*[*/
# define _XLFD_H_ 1

enum xlfd {
    XLFD_EMPTY,
    XLFD_FOUNDRY,	/* 1 */
    XLFD_FAMILY,	/* 2 */
    XLFD_WEIGHT,	/* 3 */
    XLFD_SLANT,		/* 4 */
    XLFD_SETWIDTH,	/* 5 */
    XLFD_ADDSTYLE,	/* 6 */
    XLFD_PIXELSIZE,	/* 7 */
    XLFD_POINTSIZE,	/* 8 */
    XLFD_RESX,		/* 9 */
    XLFD_RESY,		/* 10 */
    XLFD_SPACING,	/* 11 */
    XLFD_AVGWIDTH,	/* 12 */
    XLFD_REGISTRY,	/* 13 */
    XLFD_ENCODING,	/* 14 */
    XLFD_NUM_FIELDS	/* 15 */
};

#endif /*]*/
