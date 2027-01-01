// SPDX-License-Identifier: Apache-2.0
/* Collision boxes use the feet of the exact pose sent to the display. */
typedef struct { uint16_t x,y,sprite; } sj_title_actor_t;
typedef struct {
    sj_title_actor_t base, rider;
    uint8_t bump,bell;
} sj_title_pose_t;
#include "title_art.inc"

static const sj_title_pose_t *title_pose(const sj_title_t *t)
{
    return &title_motion[t->climber&1][t->frame%SJ_TITLE_TICKS];
}

int sj_title_hit(const sj_pocket_t *u,int x,int y)
{
    if (u->title.starting) return UI_NONE;
    if (sj_inside(sj_button(UI_BEGIN,u),x,y)) return UI_BEGIN;
    const sj_title_pose_t *p=title_pose(&u->title);
    for (int i=0;i<2;i++) {
        const sj_title_actor_t *a=i ? &p->base : &p->rider;
        if (x>=a->x-47 && x<a->x+47 && y>=a->y-84 && y<a->y+2)
            return (u->title.climber^i) ? UI_HAT_ORANGE : UI_HAT_BLUE;
    }
    return UI_NONE;
}

static void title_layer(canvas_t c,unsigned id,int x,int y)
{
    paint_runs(c,&title_sprites[id],title_runs,x,y);
}

static void title_actor(canvas_t c,const sj_title_actor_t *a)
{
    int w=31-(350-a->y)/6;
    mail_round(c,a->x-w,347,w*2,6,3,0x452d);
    title_layer(c,a->sprite,a->x-63,a->y-95);
}

static void ui_title(canvas_t c,const sj_pocket_t *u)
{
    const sj_title_pose_t *p=title_pose(&u->title);
    int t=u->title.frame;
    title_layer(c,TITLE_SKY,0,0);
    title_layer(c,TITLE_FAN+t/4%21,-13,180);
    title_layer(c,TITLE_LOGO+p->bump,0,0);
    title_layer(c,TITLE_BELL+p->bell,181,15-2*p->bump);
    title_actor(c,&p->base);
    title_actor(c,&p->rider);
    if (t>=134 && t<194) title_layer(c,TITLE_BURST+(t-134)/3,0,0);
    bool linked=u->role && !u->waiting;
    title_layer(c,TITLE_KEY+(linked?2:0)+(u->tap==UI_BEGIN || u->title.starting),36,372);
    if (linked) {
        for (int side=-1;side<=1;side+=2) {
            int x=240+side*188;
            mail_round(c,x-25,390,50,48,18,UI_INK);
            for (int i=0;i<3;i++) mail_round(c,x-14+11*i,418-i*9,7,10+i*9,3,UI_MINT);
        }
    }
    if (u->title.wipe) title_layer(c,TITLE_WIPE+u->title.wipe-1,0,0);
}
