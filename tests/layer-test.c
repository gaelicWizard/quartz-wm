/* layer-test.c
 *
 * Copyright (c) 2026 Apple Inc. All Rights Reserved.
 *
 * @APPLE_LICENSE_HEADER_START@
 *
 * This file contains Original Code and/or Modifications of Original Code
 * as defined in and that are subject to the Apple Public Source License
 * Version 2.0 (the 'License'). You may not use this file except in
 * compliance with the License. Please obtain a copy of the License at
 * http://www.opensource.apple.com/apsl/ and read it before using this
 * file.
 *
 * The Original Code and all software distributed under the License are
 * distributed on an 'AS IS' basis, WITHOUT WARRANTY OF ANY KIND, EITHER
 * EXPRESS OR IMPLIED, AND APPLE HEREBY DISCLAIMS ALL SUCH WARRANTIES,
 * INCLUDING WITHOUT LIMITATION, ANY WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE, QUIET ENJOYMENT OR NON-INFRINGEMENT.
 * Please see the License for the specific language governing rights and
 * limitations under the License.
 *
 * @APPLE_LICENSE_HEADER_END@
 */

#include <assert.h>
#include <stdio.h>
#include <string.h>

#include <X11/X.h>
#include <X11/extensions/applewmconst.h>

#include "layer.h"

static int failures;

#define CHECK(cond) do {                                                \
        if (!(cond)) {                                                  \
            fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
            failures++;                                                 \
        }                                                               \
    } while (0)

static struct qwm_layer
layer (unsigned above, unsigned below)
{
    struct qwm_layer l;

    l.above = above;
    l.below = below;
    return l;
}

static void
test_change (void)
{
    struct qwm_layer l = layer (0, 0);

    CHECK(qwm_layer_change (&l, 0, 1) && l.above && !l.below);
    CHECK(!qwm_layer_change (&l, 0, 1) && l.above);
    CHECK(qwm_layer_change (&l, 0, 0) && !l.above);
    CHECK(!qwm_layer_change (&l, 0, 0) && !l.above);
    CHECK(qwm_layer_change (&l, 0, 2) && l.above);
    CHECK(qwm_layer_change (&l, 0, 2) && !l.above);

    CHECK(qwm_layer_change (&l, 1, 1) && l.below && !l.above);
    CHECK(!qwm_layer_change (&l, 1, 1) && l.below);
    CHECK(qwm_layer_change (&l, 1, 2) && !l.below);
    CHECK(qwm_layer_change (&l, 1, 2) && l.below);
    CHECK(qwm_layer_change (&l, 1, 0) && !l.below);

    /* A set of one flag clears the other. */
    l = layer (0, 1);
    CHECK(qwm_layer_change (&l, 0, 1) && l.above && !l.below);
    CHECK(qwm_layer_change (&l, 1, 1) && l.below && !l.above);
    l = layer (0, 1);
    CHECK(qwm_layer_change (&l, 0, 2) && l.above && !l.below);
    l = layer (1, 0);
    CHECK(qwm_layer_change (&l, 1, 2) && l.below && !l.above);

    /* A remove of the other flag changes nothing. */
    l = layer (1, 0);
    CHECK(!qwm_layer_change (&l, 1, 0) && l.above && !l.below);

    /* Unknown actions change nothing. */
    l = layer (1, 0);
    CHECK(!qwm_layer_change (&l, 0, 3) && l.above);
    CHECK(!qwm_layer_change (&l, 1, -1) && l.above && !l.below);
}

static void
test_allowed (void)
{
    CHECK(qwm_layer_allowed (AppleWMWindowLevelNormal));
    CHECK(!qwm_layer_allowed (AppleWMWindowLevelFloating));
    CHECK(!qwm_layer_allowed (AppleWMWindowLevelTornOff));
    CHECK(!qwm_layer_allowed (AppleWMWindowLevelDock));
    CHECK(!qwm_layer_allowed (AppleWMWindowLevelDesktop));
}

static void
test_level (void)
{
    static const int fixed[] = {
        AppleWMWindowLevelFloating, AppleWMWindowLevelTornOff, AppleWMWindowLevelDock, AppleWMWindowLevelDesktop,
    };
    unsigned i, above, below, anc;

    CHECK(qwm_layer_level (AppleWMWindowLevelNormal, layer (0, 0), 0) == AppleWMWindowLevelNormal);
    CHECK(qwm_layer_level (AppleWMWindowLevelNormal, layer (1, 0), 0) == AppleWMWindowLevelFloating);
    CHECK(qwm_layer_level (AppleWMWindowLevelNormal, layer (0, 1), 0) == AppleWMWindowLevelNormal);
    CHECK(qwm_layer_level (AppleWMWindowLevelNormal, layer (0, 0), 1) == AppleWMWindowLevelFloating);
    CHECK(qwm_layer_level (AppleWMWindowLevelNormal, layer (0, 1), 1) == AppleWMWindowLevelFloating);

    for (i = 0; i < sizeof (fixed) / sizeof (fixed[0]); i++)
        for (above = 0; above < 2; above++)
            for (below = 0; below < 2; below++)
                for (anc = 0; anc < 2; anc++)
                    CHECK(qwm_layer_level (fixed[i], layer (above, below), anc) == fixed[i]);
}

static void
test_in_below (void)
{
    CHECK(qwm_layer_in_below (AppleWMWindowLevelNormal, layer (0, 1), 0));
    CHECK(!qwm_layer_in_below (AppleWMWindowLevelNormal, layer (0, 0), 0));
    CHECK(!qwm_layer_in_below (AppleWMWindowLevelNormal, layer (0, 1), 1));
    CHECK(!qwm_layer_in_below (AppleWMWindowLevelDock, layer (0, 1), 0));
    CHECK(!qwm_layer_in_below (AppleWMWindowLevelDesktop, layer (0, 1), 0));
}

static void
test_rank (void)
{
    /* The order that the stacking sort used before the below layer, indexed by level. */
    static const int old_phys[AppleWMNumWindowLevels] = {0, 1, 2, -1, -2};
    int x, y;

    CHECK(qwm_layer_rank (AppleWMWindowLevelTornOff, 0) > qwm_layer_rank (AppleWMWindowLevelFloating, 0));
    CHECK(qwm_layer_rank (AppleWMWindowLevelFloating, 0) > qwm_layer_rank (AppleWMWindowLevelNormal, 0));
    CHECK(qwm_layer_rank (AppleWMWindowLevelNormal, 0) > qwm_layer_rank (AppleWMWindowLevelNormal, 1));
    CHECK(qwm_layer_rank (AppleWMWindowLevelNormal, 1) > qwm_layer_rank (AppleWMWindowLevelDock, 0));
    CHECK(qwm_layer_rank (AppleWMWindowLevelDock, 0) > qwm_layer_rank (AppleWMWindowLevelDesktop, 0));

    for (x = 0; x < AppleWMNumWindowLevels; x++)
        for (y = 0; y < AppleWMNumWindowLevels; y++)
            CHECK((qwm_layer_rank (x, 0) > qwm_layer_rank (y, 0)) == (old_phys[x] > old_phys[y]));

    CHECK(qwm_layer_rank (AppleWMNumWindowLevels, 0) == 0);
    CHECK(qwm_layer_rank (-1, 0) == 0);

    /* Only a window at the Normal level can be in the below layer. */
    CHECK(qwm_layer_rank (AppleWMWindowLevelFloating, 1) == qwm_layer_rank (AppleWMWindowLevelFloating, 0));
    CHECK(qwm_layer_rank (AppleWMWindowLevelDock, 1) == qwm_layer_rank (AppleWMWindowLevelDock, 0));
}

enum { MV = QWM_RS_MOVED, MP = QWM_RS_MAPPED, SK = QWM_RS_SKIP, FO = QWM_RS_FORCED, RT = QWM_RS_RETURNING };

/* Return nonzero when qwm_restack_span gives the N_WANT indices WANT and the raise RAISE_WANT. */
static int
span_is (const unsigned char *flags, int n, int raise_ok, const int *want, int n_want, int raise_want)
{
    int out[16], raise = -1, n_out;

    n_out = qwm_restack_span (flags, n, raise_ok, out, &raise);
    if (n_out != n_want || raise != raise_want)
        return 0;
    return n_out == 0 || memcmp (out, want, n_out * sizeof (int)) == 0;
}

#define SPAN(flags, raise_ok, want, raise_want) \
    span_is (flags, sizeof (flags), raise_ok, want, sizeof (want) / sizeof (int), raise_want)

static void
test_restack_span (void)
{
    static const int none[1] = {0};

    {
        static const unsigned char f[] = {MP, MP, MP};
        CHECK(span_is (f, 3, 1, none, 0, 0));
    }
    CHECK(span_is (NULL, 0, 1, none, 0, 0));
    {
        /* A moved window off screen above the anchor stays out of the restack. */
        static const unsigned char f[] = {MV, MP | MV, MP};
        static const int w[] = {1};
        CHECK(SPAN(f, 1, w, 1));
    }
    {
        /* A hidden window at the head is never the anchor. */
        static const unsigned char f[] = {0, MP | MV, MP | MV};
        static const int w[] = {1, 2};
        CHECK(SPAN(f, 0, w, 0));
    }
    {
        static const unsigned char f[] = {MP | MV, MP | MV};
        static const int w[] = {0, 1};
        CHECK(SPAN(f, 0, w, 0));
    }
    {
        /* A raise under a mapped torn-off window does not bring it forward. */
        static const unsigned char f[] = {MP, MP | MV, MP};
        static const int w[] = {0, 1};
        CHECK(SPAN(f, 1, w, 0));
    }
    {
        static const unsigned char f[] = {MP | MV, MP};
        static const int w[] = {0};
        CHECK(SPAN(f, 1, w, 1));
    }
    {
        static const unsigned char f[] = {0, MP | MV};
        static const int w[] = {1};
        CHECK(SPAN(f, 1, w, 1));
    }
    {
        /* A raised BELOW window sorts under the normal windows, which stay in place. */
        static const unsigned char f[] = {MP, MP, MP | MV};
        static const int w[] = {1, 2};
        CHECK(SPAN(f, 1, w, 0));
    }
    {
        static const unsigned char f[] = {MV, MV, 0};
        CHECK(span_is (f, 3, 1, none, 0, 0));
    }
    {
        static const unsigned char f[] = {MP, MV | SK, MP | MV};
        static const int w[] = {0, 2};
        CHECK(SPAN(f, 1, w, 0));
    }
    {
        /* A returning window at the head is raised while XQuartz is active. */
        static const unsigned char f[] = {MP | MV | RT | FO, MP, MP};
        static const int w[] = {0};
        CHECK(SPAN(f, 0, w, 1));
    }
    {
        static const unsigned char f[] = {MP, MP | MV | RT | FO, MP};
        static const int w[] = {0, 1};
        CHECK(SPAN(f, 0, w, 0));
    }
    {
        /* While XQuartz is inactive, the windows after a returning head go below it. */
        static const unsigned char f[] = {MP | MV | RT, MP, MP};
        static const int w[] = {0, 1, 2};
        CHECK(SPAN(f, 0, w, 0));
    }
    {
        static const unsigned char f[] = {MP | MV | RT, MP, 0};
        static const int w[] = {0, 1};
        CHECK(SPAN(f, 0, w, 0));
    }
    {
        static const unsigned char f[] = {MP | MV | RT, SK, MP};
        static const int w[] = {0, 2};
        CHECK(SPAN(f, 0, w, 0));
    }
    {
        /* A restack forces only the moved block, and a window that only shifted goes below it. */
        static const unsigned char f[] = {MP | MV | FO, MP | MV};
        static const int w[] = {0, 1};
        CHECK(SPAN(f, 0, w, 1));
    }
    {
        static const unsigned char f[] = {MP, MP | MV | FO, MP | MV};
        static const int w[] = {0, 1, 2};
        CHECK(SPAN(f, 0, w, 0));
    }
}

enum { BL = 1, AN = 2, OV = 4, GR = 8 };

/* Build the entries of a stacking list from RANK and BITS (BL block, AN ancestor, OV overlap, GR group). */
static void
rq_entries (struct qwm_rq_entry *e, int n, const int *rank, const int *bits)
{
    int i;

    for (i = 0; i < n; i++)
    {
        e[i].rank = rank != NULL ? rank[i] : 0;
        e[i].block = (bits[i] & BL) != 0;
        e[i].ancestor = (bits[i] & AN) != 0;
        e[i].overlap = (bits[i] & OV) != 0;
        e[i].group = (bits[i] & GR) != 0;
    }
}

/* Return nonzero if qwm_restack_request yields ACTION and (unless QWM_RQ_IGNORE) order WANT. */
static int
request_is (int n, const int *rank, const int *bits, int w, int s, long mode, int action, const int *want)
{
    struct qwm_rq_entry e[16];
    int order[16], untouched[16], got;

    assert (n <= 16);
    rq_entries (e, n, rank, bits);
    memset (order, 0xff, sizeof (order));
    memset (untouched, 0xff, sizeof (untouched));
    got = qwm_restack_request (e, n, w, s, mode, order);
    if (got != action)
    {
        fprintf (stderr, "  request_is: action got %d, want %d\n", got, action);
        return 0;
    }
    if (action == QWM_RQ_IGNORE)
    {
        if (memcmp (order, untouched, sizeof (order)) != 0)
        {
            fprintf (stderr, "  request_is: order was modified on QWM_RQ_IGNORE\n");
            return 0;
        }
        return 1;
    }
    if (memcmp (order, want, n * sizeof (int)) != 0)
    {
        int i;
        fprintf (stderr, "  request_is: order mismatch:");
        for (i = 0; i < n; i++)
            fprintf (stderr, " %d!=%d", order[i], want[i]);
        fprintf (stderr, "\n");
        return 0;
    }
    return 1;
}

#define RQ(rank, bits, w, s, mode, action, want) \
    request_is (sizeof (bits) / sizeof (int), rank, bits, w, s, mode, action, want)

static void
test_restack_request (void)
{
    static const int none[1] = {0};

    {
        static const int b[] = {0, 0, BL};
        CHECK(request_is (0, NULL, b, 0, -1, Above, QWM_RQ_IGNORE, none));
        CHECK(RQ(NULL, b, 3, -1, Above, QWM_RQ_IGNORE, none));
        CHECK(RQ(NULL, b, -1, -1, Above, QWM_RQ_IGNORE, none));
        CHECK(RQ(NULL, b, 0, -1, Above, QWM_RQ_IGNORE, none));
        CHECK(RQ(NULL, b, 2, 2, Above, QWM_RQ_IGNORE, none));
        CHECK(RQ(NULL, b, 2, 3, Above, QWM_RQ_IGNORE, none));
        CHECK(RQ(NULL, b, 2, -2, Above, QWM_RQ_IGNORE, none));
        CHECK(RQ(NULL, b, 2, -1, 5, QWM_RQ_IGNORE, none));
        CHECK(RQ(NULL, b, 2, -1, -1, QWM_RQ_IGNORE, none));
        CHECK(RQ(NULL, b, 2, -1, 0x100000000L, QWM_RQ_IGNORE, none));
    }
    {
        /* The sibling is a dialog of the window. */
        static const int b[] = {BL, 0, BL};
        CHECK(RQ(NULL, b, 2, 0, Above, QWM_RQ_IGNORE, none));
        CHECK(RQ(NULL, b, 2, 0, Below, QWM_RQ_IGNORE, none));
    }

    /* Above and Below with sibling None. */
    {
        static const int b[] = {0, 0, BL}, w[] = {2, 0, 1};
        CHECK(RQ(NULL, b, 2, -1, Above, QWM_RQ_TOP, w));
    }
    {
        static const int r[] = {1, 0, 0}, b[] = {0, 0, BL}, w[] = {0, 2, 1};
        CHECK(RQ(r, b, 2, -1, Above, QWM_RQ_TOP, w));
    }
    {
        static const int b[] = {BL, 0}, w[] = {0, 1};
        CHECK(RQ(NULL, b, 0, -1, Above, QWM_RQ_TOP, w));
    }
    {
        static const int b[] = {BL, 0, 0}, w[] = {1, 2, 0};
        CHECK(RQ(NULL, b, 0, -1, Below, QWM_RQ_BOTTOM, w));
    }
    {
        static const int r[] = {0, 0, -1}, b[] = {BL, 0, 0}, w[] = {1, 0, 2};
        CHECK(RQ(r, b, 0, -1, Below, QWM_RQ_BOTTOM, w));
    }

    /* With a sibling. */
    {
        static const int b[] = {0, 0, BL}, w[] = {0, 2, 1};
        CHECK(RQ(NULL, b, 2, 1, Above, QWM_RQ_ABOVE, w));
    }
    {
        static const int b[] = {BL, 0, 0}, w[] = {1, 0, 2};
        CHECK(RQ(NULL, b, 0, 1, Below, QWM_RQ_BELOW, w));
    }

    /* A sibling in another layer clamps to the nearest end of W's layer. */
    {
        static const int r[] = {1, 0, 0}, b[] = {0, 0, BL}, w[] = {0, 2, 1};
        CHECK(RQ(r, b, 2, 0, Above, QWM_RQ_ABOVE, w));
        CHECK(RQ(r, b, 2, 0, Below, QWM_RQ_BELOW, w));
    }
    {
        static const int r[] = {0, 0, -1}, b[] = {BL, 0, 0}, w[] = {1, 0, 2};
        CHECK(RQ(r, b, 0, 2, Above, QWM_RQ_ABOVE, w));
    }

    /* The dialogs of the window move with it and stay above it. */
    {
        static const int b[] = {BL, 0, BL}, w[] = {0, 2, 1};
        CHECK(RQ(NULL, b, 2, -1, Above, QWM_RQ_TOP, w));
    }
    {
        static const int b[] = {BL, BL, 0}, w[] = {2, 0, 1};
        CHECK(RQ(NULL, b, 1, -1, Below, QWM_RQ_BOTTOM, w));
    }
    {
        static const int b[] = {BL, BL, 0}, w[] = {1, 0, 2};
        CHECK(RQ(NULL, b, 0, -1, Above, QWM_RQ_TOP, w));
    }
    {
        static const int r[] = {1, 1, 0, 0}, b[] = {0, BL, 0, BL}, w[] = {1, 0, 3, 2};
        CHECK(RQ(r, b, 3, -1, Above, QWM_RQ_TOP, w));
    }

    /* A dialog stays above an ancestor of its own layer. */
    {
        static const int b[] = {BL, 0, AN, 0}, w[] = {1, 0, 2, 3};
        CHECK(RQ(NULL, b, 0, -1, Below, QWM_RQ_BOTTOM, w));
        CHECK(RQ(NULL, b, 0, 3, Below, QWM_RQ_BELOW, w));
    }
    {
        static const int r[] = {1, 0, 0}, b[] = {AN, BL, 0}, w[] = {0, 2, 1};
        CHECK(RQ(r, b, 1, -1, Below, QWM_RQ_BOTTOM, w));
    }
    {
        static const int b[] = {BL, AN, 0}, w[] = {0, 1, 2};
        CHECK(RQ(NULL, b, 0, 2, Above, QWM_RQ_ABOVE, w));
    }

    /* TopIf, BottomIf, and Opposite require overlap with a non-block window. */
    {
        static const int b[] = {OV, BL}, w[] = {1, 0};
        CHECK(RQ(NULL, b, 1, 0, TopIf, QWM_RQ_TOP, w));
        CHECK(RQ(NULL, b, 1, -1, TopIf, QWM_RQ_TOP, w));
        CHECK(RQ(NULL, b, 1, 0, BottomIf, QWM_RQ_IGNORE, none));
        CHECK(RQ(NULL, b, 1, 0, Opposite, QWM_RQ_TOP, w));
        CHECK(RQ(NULL, b, 1, -1, Opposite, QWM_RQ_TOP, w));
    }
    {
        static const int b[] = {0, BL};
        CHECK(RQ(NULL, b, 1, 0, TopIf, QWM_RQ_IGNORE, none));
        CHECK(RQ(NULL, b, 1, -1, TopIf, QWM_RQ_IGNORE, none));
        CHECK(RQ(NULL, b, 1, 0, Opposite, QWM_RQ_IGNORE, none));
        CHECK(RQ(NULL, b, 1, -1, Opposite, QWM_RQ_IGNORE, none));
    }
    {
        static const int b[] = {BL | OV, BL};
        CHECK(RQ(NULL, b, 1, -1, TopIf, QWM_RQ_IGNORE, none));
    }
    {
        static const int b[] = {BL, OV}, w[] = {1, 0};
        CHECK(RQ(NULL, b, 0, 1, TopIf, QWM_RQ_IGNORE, none));
        CHECK(RQ(NULL, b, 0, 1, BottomIf, QWM_RQ_BOTTOM, w));
        CHECK(RQ(NULL, b, 0, -1, BottomIf, QWM_RQ_BOTTOM, w));
        CHECK(RQ(NULL, b, 0, 1, Opposite, QWM_RQ_BOTTOM, w));
        CHECK(RQ(NULL, b, 0, -1, Opposite, QWM_RQ_BOTTOM, w));
    }

    /* Do not insert W between the sibling and its dialogs. */
    {
        static const int b[] = {GR, GR, 0, BL}, w[] = {3, 0, 1, 2};
        CHECK(RQ(NULL, b, 3, 1, Above, QWM_RQ_ABOVE, w));
        CHECK(RQ(NULL, b, 3, 0, Above, QWM_RQ_ABOVE, w));
    }
    {
        static const int b[] = {BL, GR, GR, 0}, w[] = {1, 2, 0, 3};
        CHECK(RQ(NULL, b, 0, 1, Below, QWM_RQ_BELOW, w));
        CHECK(RQ(NULL, b, 0, 2, Below, QWM_RQ_BELOW, w));
    }

    /* An entry that is block and ancestor (a WM_TRANSIENT_FOR cycle) counts as block only. */
    {
        static const int b[] = {BL, BL | AN, 0}, w[] = {2, 1, 0};
        CHECK(RQ(NULL, b, 0, -1, Below, QWM_RQ_BOTTOM, w));
    }

    {
        static const int b[] = {BL}, w[] = {0};
        CHECK(RQ(NULL, b, 0, -1, Above, QWM_RQ_TOP, w));
        CHECK(RQ(NULL, b, 0, -1, Below, QWM_RQ_BOTTOM, w));
    }

    /* A higher-layer overlap does not trap Opposite at the top of W's layer. */
    {
        static const int r[] = {1, 0, 0}, b[] = {OV, BL, OV}, w[] = {0, 2, 1};
        CHECK(RQ(r, b, 1, -1, Opposite, QWM_RQ_BOTTOM, w));
        CHECK(RQ(r, b, 1, -1, TopIf, QWM_RQ_IGNORE, none));
    }

    /* A hidden window at the tail can have a higher rank. */
    {
        static const int r[] = {0, 0, 1}, b[] = {0, BL, 0}, w[] = {2, 1, 0};
        CHECK(RQ(r, b, 1, -1, Above, QWM_RQ_TOP, w));
    }
}

/* Run a request through qwm_restack_flags and qwm_restack_span and verify RF, WANT[0..N_WANT-1], and RAISE_WANT. */
static int
chain_is (int n, const int *rank, const int *bits, const int *mapped, int w, int s, long mode, int active, int rf,
          const int *want, int n_want, int raise_want)
{
    struct qwm_rq_entry e[16];
    unsigned char flags[16];
    int order[16], out[16], action, got, n_out, raise = -1, i;

    assert (n <= 16);
    rq_entries (e, n, rank, bits);
    action = qwm_restack_request (e, n, w, s, mode, order);
    if (action == QWM_RQ_IGNORE)
    {
        fprintf (stderr, "  chain_is: unexpected QWM_RQ_IGNORE\n");
        return 0;
    }
    got = qwm_restack_flags (e, n, order, action, active, flags);
    if (got != rf)
    {
        fprintf (stderr, "  chain_is: rf got %d, want %d\n", got, rf);
        return 0;
    }
    for (i = 0; i < n; i++)
        if (mapped == NULL || mapped[i])
            flags[i] |= QWM_RS_MAPPED;
    n_out = qwm_restack_span (flags, n, 0, out, &raise);
    if (n_out != n_want || raise != raise_want)
    {
        fprintf (stderr, "  chain_is: n_out=%d (want %d), raise=%d (want %d)\n", n_out, n_want, raise, raise_want);
        return 0;
    }
    if (n_out != 0 && memcmp (out, want, n_out * sizeof (int)) != 0)
    {
        fprintf (stderr, "  chain_is: out mismatch\n");
        return 0;
    }
    return 1;
}

#define CHAIN(rank, bits, mapped, w, s, mode, active, rf, want, raise_want) \
    chain_is (sizeof (bits) / sizeof (int), rank, bits, mapped, w, s, mode, active, rf, want, \
              sizeof (want) / sizeof (int), raise_want)

static void
test_restack_chain (void)
{
    {
        /* Already on top: no-op while inactive, raise-only while active. */
        static const int b[] = {BL, 0}, w[] = {0};
        CHECK(CHAIN(NULL, b, NULL, 0, -1, Above, 0, QWM_RF_NONE, w, 0));
        CHECK(CHAIN(NULL, b, NULL, 0, -1, Above, 1, QWM_RF_RAISE_ONLY, w, 1));
    }
    {
        static const int b[] = {0, BL}, w[] = {0, 1};
        CHECK(CHAIN(NULL, b, NULL, 1, -1, Above, 0, QWM_RF_CHANGED, w, 0));
        CHECK(CHAIN(NULL, b, NULL, 1, -1, Above, 1, QWM_RF_CHANGED, w, 1));
    }
    {
        /* A window shifted to the top becomes the anchor without being raised. */
        static const int b[] = {BL, 0, 0}, w[] = {0, 1, 2};
        CHECK(CHAIN(NULL, b, NULL, 0, -1, Below, 1, QWM_RF_CHANGED, w, 0));
    }
    {
        static const int b[] = {0, 0, BL}, w[] = {0, 1, 2};
        CHECK(CHAIN(NULL, b, NULL, 2, 1, Above, 1, QWM_RF_CHANGED, w, 0));
    }
    {
        static const int r[] = {1, 0, 0}, b[] = {0, 0, BL}, m[] = {0, 1, 1}, w[] = {1, 2};
        CHECK(CHAIN(r, b, m, 2, -1, Above, 1, QWM_RF_CHANGED, w, 1));
    }
    {
        static const int r[] = {1, 0, 0}, b[] = {0, 0, BL}, w[] = {0, 1, 2};
        CHECK(CHAIN(r, b, NULL, 2, -1, Above, 1, QWM_RF_CHANGED, w, 0));
    }
    {
        /* Already at the bottom: QWM_RF_NONE even while XQuartz is active. */
        static const int b[] = {0, BL}, w[] = {0, 1};
        CHECK(CHAIN(NULL, b, NULL, 1, -1, Below, 1, QWM_RF_NONE, w, 0));
    }
    {
        /* The dialog is the first window of the block, so the raise lands on it. */
        static const int b[] = {0, BL, BL}, w[] = {0, 1, 2};
        CHECK(CHAIN(NULL, b, NULL, 2, -1, Above, 1, QWM_RF_CHANGED, w, 1));
    }
}

/* Return the result of qwm_restack_lowered for the request. */
static int
lowered (int n, const int *rank, const int *bits, int w, int s, long mode)
{
    struct qwm_rq_entry e[16];
    int order[16];

    assert (n <= 16);
    rq_entries (e, n, rank, bits);
    if (qwm_restack_request (e, n, w, s, mode, order) == QWM_RQ_IGNORE)
        return -1;
    return qwm_restack_lowered (e, n, w, order);
}

#define LOWERED(rank, bits, w, s, mode) lowered (sizeof (bits) / sizeof (int), rank, bits, w, s, mode)

static void
test_restack_lowered (void)
{
    {
        static const int b[] = {BL, 0, 0};
        CHECK(LOWERED(NULL, b, 0, -1, Below) == 1);
        CHECK(LOWERED(NULL, b, 0, -1, Above) == 0);
        /* Above with a lower sibling lowers W below the intervening window. */
        CHECK(LOWERED(NULL, b, 0, 2, Above) == 1);
    }
    {
        /* Below with a higher sibling raises W, so it is not lowered. */
        static const int b[] = {0, 0, BL};
        CHECK(LOWERED(NULL, b, 2, 0, Below) == 0);
    }
    {
        /* Only the stale dialog moves, so W keeps its place among the other windows. */
        static const int b[] = {0, BL, BL};
        CHECK(LOWERED(NULL, b, 1, -1, Below) == 0);
    }
    {
        /* The sort pulls a hidden window of a higher rank to the top, which does not lower W. */
        static const int r[] = {0, 0, 1}, b[] = {0, BL, 0};
        CHECK(LOWERED(r, b, 1, -1, Below) == 0);
    }
}

int
main (void)
{
    test_change ();
    test_allowed ();
    test_level ();
    test_in_below ();
    test_rank ();
    test_restack_span ();
    test_restack_request ();
    test_restack_chain ();
    test_restack_lowered ();

    if (failures)
    {
        fprintf(stderr, "%d failure(s)\n", failures);
        return 1;
    }
    return 0;
}
