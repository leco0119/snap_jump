// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "app_game.h"

/* The three brake stations share the same mechanical layout, mirrored
 * on the second floor. Distances below start at the lower end. */
enum {
    BK_HEIGHT=1000, BK_START=472, BK_MIDDLE=636, BK_BOTTOM=800,
    BK_HATCH=182, BK_STEP=190, BK_NOSE=234, BK_SECOND=300, BK_SAFE=302,
    BK_CUTTER=(BK_STEP+BK_NOSE)/2, BK_RADIUS=(BK_NOSE-BK_STEP)/2,
    BK_DEPTH=BK_RADIUS+14, BK_LAUNCH=138, BK_VIEW_FOOT=304,
    BK_FINISH=202, BK_WIND=6, BK_LIFT=2,
    BK_ENTER=0, BK_DESCEND=1, BK_FIRST=2, BK_LAST=7, BK_ROOF=8
};

static inline int bk_lip(unsigned stage)
{
    return stage<4 ? 60 : stage<6 ? 66 : 74;
}

static inline int bk_landing(unsigned stage)
{
    return bk_lip(stage)+(stage<4 ? 0 : stage<6 ? 44 : 60);
}

static inline int bk_lift(unsigned stage)
{
    return stage<4 ? 128 : stage<6 ? 120 : 88;
}

/* Width of the shared load plate, including its outer edge margin. */
static inline int bk_bar(unsigned needed)
{
    return SJ_EDGE+(int)needed*SJ_BODY-9;
}
