// SPDX-License-Identifier: Apache-2.0
// cc -std=c11 -Wall -Wextra -Werror tools/sim/test_touch.c -o test_touch
#include "../../components/app_game_runtime/private/touch.h"
#include <assert.h>
#include <limits.h>
#include <stdio.h>

#ifdef NDEBUG
#error "Enable assertions when testing touch controls"
#endif

static bool inside(int x, int y, double cx, double cy, double d)
{
    double dx=x-cx*SJ_SIZE, dy=y-cy*SJ_SIZE, r=d*SJ_SIZE/2;
    return dx*dx+dy*dy<=r*r+1e-8;
}

static void test_layout(bool intro)
{
    for (int y=0;y<SJ_SIZE;++y) {
        for (int x=0;x<SJ_SIZE;++x) {
            int key=0;
            if (inside(x,y,52./480,50./480,98./480) ||
                inside(x,y,428./480,50./480,98./480)) key=SJ_JUMP;
            if (!intro && inside(x,y,.13,.895,.19)) key=SJ_LEFT;
            if (!intro && inside(x,y,.87,.895,.19)) key=SJ_RIGHT;
            assert(sj_pad_at(x,y,intro)==key);
        }
    }
    assert(!sj_pad_at(INT_MIN,430,intro));
    assert(!sj_pad_at(240,INT_MAX,intro));
}

static void test_chord(void)
{
    sj_touch_t t={0};
    assert(!sj_touch_has(&t,0) && sj_touch_mask(&t)==0);
    assert(sj_touch_update(&t,0,418,430,true,false)==SJ_RIGHT);
    assert(sj_touch_update(&t,178,52,50,true,false)==(SJ_RIGHT|SJ_JUMP));
    // Host resends both contacts, and the player slides across to the left.
    assert(sj_touch_update(&t,178,52,50,true,false)==(SJ_RIGHT|SJ_JUMP));
    assert(sj_touch_update(&t,0,62,430,true,false)==(SJ_RIGHT|SJ_JUMP));
    assert(sj_touch_update(&t,9,62,430,true,false)==(SJ_RIGHT|SJ_JUMP));
    assert(!sj_touch_has(&t,9));
    assert(sj_touch_update(&t,9,0,0,false,false)==(SJ_RIGHT|SJ_JUMP));
    assert(sj_touch_update(&t,178,-1,-1,false,false)==SJ_RIGHT);
    assert(sj_touch_update(&t,178,52,50,true,false)==(SJ_RIGHT|SJ_JUMP));
    assert(sj_touch_update(&t,0,0,0,false,false)==SJ_JUMP);
    assert(sj_touch_update(&t,178,0,0,false,false)==0);
}

static void test_conflict(void)
{
    sj_touch_t t={0};
    assert(sj_touch_update(&t,8,62,430,true,false)==SJ_LEFT);
    assert(sj_touch_update(&t,2,418,430,true,false)==SJ_LEFT);
    assert(sj_touch_update(&t,8,0,0,false,false)==0);
    assert(sj_touch_has(&t,2));
    assert(sj_touch_update(&t,2,418,430,true,false)==0);
    assert(sj_touch_update(&t,2,240,430,true,false)==0);
    assert(sj_touch_update(&t,2,240,430,false,false)==0);
    assert(sj_touch_update(&t,2,240,430,true,false)==0);
}

static void test_handoff(void)
{
    for (int last=0; last<2; ++last) {
        sj_touch_t t={0};
        assert(sj_touch_update(&t,0,52,50,true,false)==SJ_JUMP);
        assert(sj_jump_sides(&t)==1);
        assert(sj_touch_update(&t,1,428,50,true,false)==SJ_JUMP);
        assert(sj_jump_sides(&t)==3);
        assert(sj_touch_update(&t,1-last,0,0,false,false)==SJ_JUMP);
        assert(sj_jump_sides(&t)==(1u<<last));
        assert(sj_touch_update(&t,1-last,62,430,true,false)==(SJ_LEFT|SJ_JUMP));
        assert(sj_touch_update(&t,last,0,0,false,false)==SJ_LEFT);
        assert(!sj_jump_sides(&t));
    }
}

static void test_cancel(void)
{
    sj_touch_t t={0};
    assert(sj_touch_update(&t,0,149,430,true,false)==0);
    assert(sj_touch_update(&t,0,62,430,true,false)==0);
    assert(sj_touch_update(&t,1,52,50,true,false)==SJ_JUMP);
    sj_touch_clear(&t);
    assert(!sj_touch_mask(&t) && sj_touch_has(&t,0) && sj_touch_has(&t,1));
    assert(sj_touch_update(&t,1,52,50,true,false)==0);
    assert(sj_touch_update(&t,1,52,50,false,false)==0);
    assert(sj_touch_update(&t,1,52,50,true,false)==SJ_JUMP);
    sj_touch_reset(&t);
    assert(!sj_touch_mask(&t) && !sj_touch_has(&t,0) && !sj_touch_has(&t,1));
    assert(sj_touch_update(&t,0,62,430,true,true)==0);
    assert(sj_touch_update(&t,0,52,50,true,true)==0);
    assert(sj_touch_update(&t,1,52,50,true,true)==SJ_JUMP);
}

int main(void)
{
    test_layout(false);
    test_layout(true);
    test_handoff();
    test_chord();
    test_conflict();
    test_cancel();
    puts("PASS both corners, handoff, intro, chords, contact capture, conflicts and cancellation");
    return 0;
}
