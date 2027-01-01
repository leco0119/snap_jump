// SPDX-License-Identifier: Apache-2.0
/* Shared bridge, crew markings and the first stretch of river. */
static uint16_t relay_color(unsigned rope)
{
    return rope==SJ_GOLD ? PO_GOLD : rope==SJ_TEAL ? PO_MINT : PO_PAPER;
}

static void relay_eye(canvas_t c,int x,int y,unsigned rope)
{
    if (rope==SJ_TEAL) {
        for (int dy=-11;dy<=11;++dy) {
            int d=11-(dy<0?-dy:dy);
            mail_rect(c,x-d,y+dy,2*d+1,1,PO_INK);
            if (d>3) mail_rect(c,x-d+4,y+dy,2*d-7,1,PO_MINT);
        }
    } else {
        mail_dot(c,x,y,9,PO_INK);
        mail_dot(c,x,y,6,relay_color(rope));
    }
    mail_dot(c,x,y,2,PO_INK);
}

static void relay_selector(canvas_t c,const sj_game_t *g)
{
    int x=SJ_NEAR-g->camera, y=SJ_LOW;
    int half=(SJ_WEST-SJ_NEAR)/2;
    unsigned picked=sj_relay_choice(g);
    /* Follow the live cable to the first post as the camera pans. */
    if (g->meadow.rig) {
        int start=x+(picked==SJ_GOLD?half/2:3*half/2);
        int end=SJ_RIVER_ORIGIN-g->camera;
        mail_rect(c,start,y+54,end-start,7,PO_INK);
        mail_rect(c,start,y+56,end-start,3,relay_color(picked));
    }
    if (x+2*half<0) return;
    mail_round(c,x-2,y-4,4+2*half,14,5,PO_INK);
    for (unsigned i=SJ_GOLD;i<=SJ_TEAL;++i) {
        int at=x+(int)(i-1)*half;
        mail_round(c,at+1,y-1,half-2,8,3,relay_color(i));
        if (i==picked) mail_rect(c,at+5,y,half-10,3,PO_PAPER);
    }
    if (picked) {
        int at=x+(picked==SJ_GOLD?half/2:3*half/2);
        mail_rect(c,at-2,y+39,5,16,PO_INK);
        mail_rect(c,at-1,y+40,3,14,relay_color(picked));
        relay_eye(c,at,y+57,picked);
    }
}

static void relay_tokens(canvas_t c,unsigned team,unsigned on,int center,int y)
{
    int x=center-12*((int)sj_total(team)-1);
    for (unsigned i=0;i<SJ_MAX;++i) {
        if (!(team&(1u<<i))) continue;
        /* Names stay on the dock until their owners arrive. */
        mail_dot(c,x,y,12,PO_INK);
        if (on&(1u<<i)) {
            mail_dot(c,x,y,10,PO_MINT);
            mail_line(c,x-5,y,x-1,y+4,2,PO_INK);
            mail_line(c,x-1,y+4,x+5,y-3,2,PO_INK);
        } else {
            mail_round(c,x-10,y-10,21,21,6,mail_coats[i]);
            paint(c,ART_number0+i,x-8,y-9);
        }
        x+=24;
    }
}

static void relay_arrow(canvas_t c,int x,int y,int direction,uint16_t color)
{
    mail_line(c,x-7*direction,y,x+7*direction,y,2,color);
    for (int d=-1;d<=1;d+=2) mail_line(c,x+7*direction,y,x+direction,y+d*6,2,color);
}

static void relay_stomp(canvas_t c,int x,int y,unsigned tick)
{
    int at=y+3+bob(tick/4);
    mail_line(c,x,at,x,at-11,2,PO_INK);
    for (int d=-1;d<=1;d+=2) mail_line(c,x,at,x+5*d,at-5,2,PO_INK);
}

static void relay_rope(canvas_t c,int x,int y,int to,int end,uint16_t coat)
{
    mail_line(c,x,y,to,end,3,PO_INK);
    mail_line(c,x,y,to,end,1,coat);
}

#include "bell_preview.inc"

static void relay_skiff(canvas_t c,const sj_game_t *g,int dx,bool stomp)
{
    const sj_meadow_t *r=&g->meadow;
    int x=dx+SJ_PIER+(int)r->travel, y=SJ_LOW;
    if (x>SJ_SIZE+4) return;
    uint16_t rail=relay_color(r->rig);
    for (int i=0;i<36;++i) {
        int inset=i<12?0:(i-12)/2;
        mail_rect(c,x+inset,y+i,SJ_BOAT-2*inset,1,PO_INK);
        if (i>3 && i<32) mail_rect(c,x+inset+4,y+i,SJ_BOAT-2*inset-8,1,PO_WOOD);
    }
    mail_round(c,x-2,y-3,SJ_BOAT+4,12,5,PO_INK);
    mail_round(c,x+1,y,SJ_BOAT-2,6,2,rail);
    for (int i=0;i<2;++i) {
        int wheel=x+15+i*(SJ_BOAT-30);
        mail_dot(c,wheel,y+38,10,PO_INK);
        mail_dot(c,wheel,y+38,7,PO_TEAL);
        for (int k=0;k<4;++k) {
            unsigned t=r->travel/2+4*k;
            mail_dot(c,wheel+2*bob(t),y+38+2*bob(t+4),2,PO_MINT);
        }
    }
    int mid=x+SJ_BOAT/2;
    paint(c,ART_rim,x+SJ_BOAT-9,y-11);
    relay_tokens(c,r->team,g->bases,mid,y+16);
    if (stomp) {
        mail_dot(c,mid,y+41,13,PO_INK);
        mail_dot(c,mid,y+41,10,PO_MINT);
        relay_stomp(c,mid,y+43,g->tick);
    }
}

static void relay_approach(canvas_t c,const sj_game_t *g,int dx)
{
    const sj_meadow_t *r=&g->meadow;
    unsigned shore=((1u<<g->count)-1)^r->team;
    bool pump=r->stage==1 && !r->phase && g->bases==r->team && g->plate==shore;
    if (r->stage==1) {
        bell_preview(c,g,SJ_GOLD);
        bell_preview(c,g,SJ_TEAL);
    }
    paint(c,ART_turf,dx+SJ_PIER-216,SJ_LOW-2);
    paint(c,ART_turf,dx+SJ_DOCK,SJ_LOW-2);
    mail_panel(c,dx,SJ_LOW-2,SJ_PIER,38,r->rig==SJ_GOLD?PO_GOLD:PO_WOOD);
    /* Keep the cable eye just above the crew switch. */
    mail_rect(c,dx,SJ_LOW+54,126,7,PO_INK);
    mail_rect(c,dx,SJ_LOW+56,126,3,relay_color(r->rig));
    relay_eye(c,dx+126,SJ_LOW+57,r->rig);
    relay_tokens(c,shore,r->stage==1?g->plate:0,dx+SJ_PIER/2,SJ_LOW+17);
    if (pump && r->rig==SJ_GOLD) {
        relay_stomp(c,dx+10,SJ_LOW+19,g->tick);
        relay_stomp(c,dx+SJ_PIER-11,SJ_LOW+19,g->tick);
    }
    relay_skiff(c,g,dx,pump && r->rig==SJ_TEAL);
}

#include "winch_view.inc"
#include "balance_view.inc"

static void relay_view(canvas_t c,const sj_game_t *g,unsigned focus,bool walkthrough)
{
    if (g->meadow.stage==2) {
        if (g->meadow.hook==SJ_GOLD) winch_view(c,g,focus);
        else balance_view(c,g,walkthrough);
        return;
    }
    river(c,g,392);
    relay_approach(c,g,0);
}
