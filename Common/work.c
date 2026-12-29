/*
 * Copyright (c) 1999-2026 Paul Mattes.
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
 * 	work.c
 * 		Work proc support.
 */

#include "globals.h"

#include <assert.h>

#include "glue.h"
#include "product.h"
#include "task.h"
#include "timeouts.h"
#include "trace.h"
#include "utils.h"

typedef struct {
    llist_t llist;	/* linkage */
    tofn_t fn;		/* callback */
    bool added_while_running;
} work_t;
llist_t work = LLIST_INIT(work);

/*
 * Set while we are executing the list, so we can tell which ones were added
 * while excuting others.
 */
bool run_work_running = false;

/*
 * Work procedures have the lowest precedence in the scheudler (I/O is first,
 * timeouts are second, work procs are third).
 *
 * If you want something to happen right away, just not on the current call thread,
 * use AddTimeOut(0, xxx).
 *
 * If you want something to happen after pending I/O and timeouts, use AddWork(xxx).
 */

/**
 * Add a work procedure. It will be run once.
 *
 * @param[in] fn	Function to execute.
 *
 * @returns I/O ID.
 */
ioid_t
AddWork(tofn_t fn)
{
    work_t *d = Malloc(sizeof(work_t));

    vdtrace(TC_SCHED, "AddWork 0x%lx\n", (unsigned long)(size_t)d);
    memset(d, 0, sizeof(work_t));
    llist_init(&d->llist);
    d->fn = fn;
    d->added_while_running = run_work_running;
    LLIST_APPEND(&d->llist, work);
    return (ioid_t)d;
}

/**
 * (Possibly) Remove a work procedure.
 *
 * @param[in] id	I/O identifier
 */
void
RemoveWork(ioid_t id)
{
    work_t *d;
    bool found = false;

    FOREACH_LLIST(&work, d, work_t *) {
	if (d == (work_t *)id) {
	    found = true;
	    break;
	}
    } FOREACH_LLIST_END(&work, d, work_t *);

    if (found) {
	vdtrace(TC_SCHED, "RemoveWork 0x%lx\n", (unsigned long)(size_t)d);
	llist_unlink(&d->llist);
	Free(d);
	return;
    }
}

/**
 * Run the work procs, stopping when we hit one that was added while we were running.
 */
bool
run_work(void)
{
    work_t *d;
    bool any = false;

    run_work_running = true;
    while (!llist_isempty(&work)) {
	d = (work_t *)work.next;
	if (d->added_while_running) {
	    vdtrace(TC_SCHED, "run_work stop @ 0x%lx, added while running\n", (unsigned long)(size_t)d);
	    break;
	}
	vdtrace(TC_SCHED, "run_work 0x%lx\n", (unsigned long)(size_t)d);
	llist_unlink(&d->llist);
	(*d->fn)((ioid_t)d);
	Free(d);
	any = true;
    }
    run_work_running = false;

    /* Clean up the added_while_running flags. */
    FOREACH_LLIST(&work, d, work_t *) {
	d->added_while_running = false;
    } FOREACH_LLIST_END(&work, d, work_t *);

    return any;
}

/**
 * Check for any pending work.
 *
 * @returns true if there is any work queued.
 */
bool
any_work(void)
{
#if !defined(_WIN32) /*[*/
    return !llist_isempty(&work);
#else /*][*/
    return false;
#endif /*]*/
}
