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

#include <stdio.h>
#include <string.h>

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

    if (failures)
    {
        fprintf(stderr, "%d failure(s)\n", failures);
        return 1;
    }
    return 0;
}
