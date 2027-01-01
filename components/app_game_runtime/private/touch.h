// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <stddef.h>
#include "../../app_game/include/app_game.h"

enum {
    SJ_TOUCH_FINGERS = 2,
    SJ_JUMP_INSET = 52, SJ_JUMP_Y = 50, SJ_JUMP_RADIUS = 49
};

/* Session-local state, owned by the Engine input loop. A down contact
 * with bit zero stays captured until release, including a touch on a gap. */
typedef struct {
    int id;
    unsigned bit;
    bool down, right;
} sj_contact_key_t;

typedef struct {
    sj_contact_key_t fingers[SJ_TOUCH_FINGERS];
} sj_touch_t;

/* The two jump pads feed the same game action. The signs are smaller
 * than the hit discs, leaving a little room around a thumb. */
static inline int sj_pad_at(int x, int y, bool intro)
{
    if ((unsigned)x>=SJ_SIZE || (unsigned)y>=SJ_SIZE) return 0;
    bool left=x<SJ_SIZE/2;
    int dx=x-(left?SJ_JUMP_INSET:SJ_SIZE-SJ_JUMP_INSET),dy=y-SJ_JUMP_Y;
    if (dx*dx+dy*dy<=SJ_JUMP_RADIUS*SJ_JUMP_RADIUS) return SJ_JUMP;
    if (intro) return 0;
    /* Preserve the fractional centres of the two direction keys. */
    enum {
        SCALE=10, SIDE=SJ_SIZE*SCALE,
        LEFT_X=SIDE*13/100, RIGHT_X=SIDE-LEFT_X,
        BASE_Y=SIDE*895/1000, DIRECTION_R=SIDE*19/200
    };
    dx=x*SCALE-(left?LEFT_X:RIGHT_X);
    dy=y*SCALE-BASE_Y;
    if (dx*dx+dy*dy<=DIRECTION_R*DIRECTION_R) return left?SJ_LEFT:SJ_RIGHT;
    return 0;
}

static inline bool sj_touch_has(const sj_touch_t *t, int id)
{
    for (int i=0; i<SJ_TOUCH_FINGERS; ++i)
        if (t->fingers[i].down && t->fingers[i].id==id) return true;
    return false;
}

static inline unsigned sj_touch_mask(const sj_touch_t *t)
{
    return t->fingers[0].bit | t->fingers[1].bit;
}

static inline unsigned sj_jump_sides(const sj_touch_t *t)
{
    unsigned sides=0;
    for (int i=0; i<SJ_TOUCH_FINGERS; ++i)
        if (t->fingers[i].bit==SJ_JUMP) sides|=1u<<t->fingers[i].right;
    return sides;
}

/* Pause, role change and retry must not reactivate held controls on drag. */
static inline void sj_touch_clear(sj_touch_t *t)
{
    for (int i=0; i<SJ_TOUCH_FINGERS; ++i) t->fingers[i].bit=0;
}

/* Only when the input stream ends, e.g. focus loss with no up events. */
static inline void sj_touch_reset(sj_touch_t *t)
{
    *t=(sj_touch_t){0};
}

/* Both the board and Host repeat pressed events for an existing track.
 * Lock each finger to its first hit and ignore conflicting downs, even
 * after the original finger releases. Track IDs are opaque, including 0. */
static inline unsigned sj_touch_update(sj_touch_t *t, int id, int x, int y,
                                       bool pressed, bool intro)
{
    sj_contact_key_t *empty=NULL;
    for (int i=0; i<SJ_TOUCH_FINGERS; ++i) {
        sj_contact_key_t *f=&t->fingers[i];
        if (!f->down) empty=f;
        else if (f->id==id) {
            if (!pressed) *f=(sj_contact_key_t){0};
            return sj_touch_mask(t);
        }
    }
    if (pressed && empty) {
        unsigned bit=sj_pad_at(x,y,intro);
        /* Handing a held jump to the other thumb must not release a net
         * or trigger a second takeoff. Only directions are exclusive. */
        if (bit!=SJ_JUMP && (sj_touch_mask(t)&(SJ_LEFT|SJ_RIGHT))) bit=0;
        *empty=(sj_contact_key_t){.id=id,.bit=bit,.down=true,.right=x>=SJ_SIZE/2};
    }
    return sj_touch_mask(t);
}
