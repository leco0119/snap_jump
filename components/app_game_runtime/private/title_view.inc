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

enum { TITLE_GROUND=350, TITLE_HIT=134 };

static void title_meadow(canvas_t c,int t)
{
    paint(c,ART_hills,0,0);
    /* Move the meadow sun below the wordmark, preserving the atlas sky. */
    mail_rect(c,0,0,SJ_SIZE,105,c.data[0]);
    mail_dot(c,80,166,29,0xff11);
    paint(c,ART_cloud,-10+bob(t/12)*3,146);
    paint(c,ART_puff,110+bob(t/12+5)*2,173);
    paint(c,ART_puff,361+bob(t/12+8)*3,129);
    paint(c,ART_knoll,275,271);
    paint(c,ART_tower,345,178);
    paint(c,ART_mill0+t/7%16,324,144);
    paint(c,ART_tuft,53,TITLE_GROUND-36);
    paint(c,ART_tuft,423,TITLE_GROUND-36);
    paint(c,ART_flowers,5,TITLE_GROUND-38);
    paint(c,ART_flowers,374,TITLE_GROUND-38);
    paint(c,ART_ridge,-6,TITLE_GROUND-2);
    paint(c,ART_pad,209,TITLE_GROUND-6);
    if (t>=88 && t<120) {
        /* The two hats close the pressure plate during the shoulder stand. */
        mail_round(c,215,TITLE_GROUND-3,50,7,3,UI_MINT);
        for (int d=-1;d<=1;d+=2) {
            mail_line(c,240+35*d,343,240+40*d,337,2,UI_PAPER);
            mail_line(c,240+40*d,348,240+47*d,346,2,UI_PAPER);
        }
    }
}

static void title_actor(canvas_t c,const sj_title_actor_t *a)
{
    title_layer(c,a->sprite,a->x-39,a->y-82);
}

static void title_spark(canvas_t c,int t)
{
    /* A short fan of sparks on the same frame as the helmet strikes.
     * Start outside the bell and stay clear of both faces. */
    if (t<0 || t>=42) return;
    for (int d=-1;d<=1;d+=2) {
        for (int i=0;i<4;i++) {
            int x=240+d*(25+(t+3)*(i+3)/2);
            int y=152+t*(t-32)/8+(i-1)*(t+3);
            uint16_t color=i==0 ? UI_GOLD : i==1 ? UI_PAPER : i==2 ? UI_MINT : mail_coats[1];
            mail_dot(c,x,y,4-t/11,color);
        }
        if (t<28) paint(c,ART_star,227+d*(46+2*t),136+t*(t-16)/8);
    }
}

static void title_sign(canvas_t c,const sj_title_pose_t *p,int t)
{
    int lift=2*p->bump;
    mail_line(c,240,85-lift,240,132-lift,2,UI_INK);
    title_layer(c,TITLE_LOGO,0,-lift);
    title_layer(c,TITLE_BELL+p->bell,198,121-lift);
    for (int d=-1;d<=1;d+=2) {
        int x=240+d*(27+2*p->bump);
        mail_line(c,x,150-lift,x+d*8,145-lift,2,UI_INK);
        mail_line(c,x,160-lift,x+d*9,162-lift,2,UI_INK);
    }
    title_spark(c,t-TITLE_HIT);
}

static void title_begin(canvas_t c,const sj_pocket_t *u)
{
    sj_button_t b=sj_button(UI_BEGIN,u);
    bool held=u->tap==UI_BEGIN || u->title.starting;
    int y=b.y+5+(held?4:0);
    mail_round(c,b.x-133,y-34,266,held?68:72,16,UI_INK);
    mail_round(c,b.x-130,y-31,260,62,13,held?UI_MINT:UI_GOLD);
    ui_label(c,b.x-21,y,"一起出发",UI_INK);
    ui_arrow(c,b.x+76,y,1,UI_INK);
    if (u->role && !u->waiting) {
        for (int side=-1;side<=1;side+=2) {
            int x=b.x+side*186;
            mail_round(c,x-22,400,44,40,10,UI_INK);
            for (int i=0;i<3;i++) mail_rect(c,x-12+9*i,424-i*7,6,7+7*i,UI_MINT);
        }
    }
}

static void ui_title(canvas_t c,const sj_pocket_t *u)
{
    const sj_title_pose_t *p=title_pose(&u->title);
    int t=u->title.frame;
    title_meadow(c,t);
    title_sign(c,p,t);
    if (p->base.y>=TITLE_GROUND-4) paint(c,ART_shadow,p->base.x-22,TITLE_GROUND-4);
    if (p->rider.y>=TITLE_GROUND-4) paint(c,ART_shadow,p->rider.x-22,TITLE_GROUND-4);
    title_actor(c,&p->base);
    title_actor(c,&p->rider);
    if (t>=177 && t<190) {
        int d=t-177;
        for (int i=-1;i<=1;i+=2)
            paint(c,ART_dust,p->rider.x-6+i*(21+d),TITLE_GROUND-13-d);
    }
    title_begin(c,u);
    if (u->title.wipe) title_layer(c,TITLE_WIPE+u->title.wipe-1,0,0);
}
