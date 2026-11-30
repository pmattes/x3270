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
 *	km_expand_test.c
 *		Keymap expansion tests.
 */

#include "globals.h"

#include <assert.h>

#include "km_expand.h"
#include "sa_malloc.h"
#include "txa.h"

/**
 * @brief Verify the keymap expansion.
 */
static void
test_km_expand(void)
{
    printf(".");
    fflush(stdout);

    const char *result = km_expand("   :<Key>Multi_key: Compose()\n\
   Ctrl<Btn1Down>: HandleMenu(foo)\n\
   Ctrl<Btn2Down>: HandleMenu(bar,baz)\n\
   Alt<Btn2Up>: insert-selection(-nomargin,PRIMARY)",
       "Mod2");
    assert(!strcmp(result,
"   :<Key>Multi_key: Compose()\n\
   Ctrl<Btn1Down>: HandleMenu(foo)\n\
   Lock Ctrl<Btn1Down>: HandleMenu(foo)\n\
   Mod2 Ctrl<Btn1Down>: HandleMenu(foo)\n\
   Mod2 Lock Ctrl<Btn1Down>: HandleMenu(foo)\n\
   Ctrl<Btn2Down>: HandleMenu(bar,baz)\n\
   Lock Ctrl<Btn2Down>: HandleMenu(bar,baz)\n\
   Mod2 Ctrl<Btn2Down>: HandleMenu(bar,baz)\n\
   Mod2 Lock Ctrl<Btn2Down>: HandleMenu(bar,baz)\n\
   Alt<Btn2Up>: insert-selection(-nomargin,PRIMARY)\
"));

    result = km_expand("foo", "Mod2");
    assert(!strcmp(result, "foo"));

    const char *bar = "bar";
    result = km_expand(bar, NULL);
    assert(result == bar);

    sa_malloc_leak_check();
}

void
Error(const char *message)
{
    fprintf(stderr, "Error: %s\n", message);
    assert(false);
}

/**
 * @brief Run the keymap expansion tests.
 *
 * @param argc Argument count.
 * @param argv Argument vector.
 *
 * @return Process status.
 */
int
main(int argc _is_unused, char *argv[] _is_unused)
{
    test_km_expand();
    printf("\nPASS\n");
    return 0;
}
