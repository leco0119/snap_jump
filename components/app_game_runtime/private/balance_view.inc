// SPDX-License-Identifier: Apache-2.0
#include "../../app_game/include/balance.h"

static void balance_log(canvas_t c,int x,int y,unsigned roll)
{
    /* Concentric end grain and an off-centre knot show which way it rolls. */
    mail_dot(c,x,y,SJ_BAL_LOG_R,PO_INK);
    mail_dot(c,x,y,16,PO_WOOD);
    mail_dot(c,x,y,13,PO_GOLD);
    mail_dot(c,x,y,9,PO_WOOD);
    mail_dot(c,x,y,6,PO_GOLD);
    mail_dot(c,x,y,3,PO_WOOD);
    int dx=4*bob(roll/2), dy=4*bob(roll/2+4);
    mail_line(c,x+dx/2,y+dy/2,x+dx,y+dy,2,PO_WOOD);
    mail_dot(c,x+dx,y+dy,3,PO_PAPER);
}

static void balance_hull(canvas_t c,const sj_game_t *g,int open)
{
    const sj_meadow_t *r=&g->meadow;
    int x=sj_balance_x(g), width=sj_balance_width(g), mid=x+width/2;
    int y=sj_balance_y(g,mid);
    bool stern=r->phase==SJ_BAL_STERN, bow=r->phase==SJ_BAL_BOW && !sj_balance_fork(g);
    int edge=sj_balance_target(g), wheel=10-10*open/(2*SJ_BAL_LEVEL);
    for (int i=0;i<=width;++i) {
        int at=x+i, top=sj_balance_y(g,at), end=i<width-i?i:width-i;
        int draft=(end<16 ? 9+end : SJ_BAL_DRAFT)+wheel;
        bool lit=(stern && at<=mid-edge) || (bow && at>=mid+edge);
        mail_rect(c,at,top-3,1,draft+3,PO_INK);
        if (end>=3) mail_rect(c,at,top,1,6,lit ? PO_GOLD : PO_MINT);
        if (end>=3 && i%25>=2) mail_rect(c,at,top+9,1,draft-12,PO_WOOD);
    }
    for (int side=-1;side<=1;side+=2) {
        int rail=mid+side*(width/2-3), top=sj_balance_y(g,rail);
        if (side>0 || r->phase>=SJ_BAL_STERN || (r->phase==SJ_BAL_BOARD && r->timer)) {
            mail_round(c,rail-5,top-15,11,21,4,PO_INK);
            mail_round(c,rail-2,top-12,5,15,2,PO_MINT);
        }
        int bolt=mid+side*(width/2-20);
        mail_dot(c,bolt,sj_balance_y(g,bolt)+14,3,PO_INK);
        mail_dot(c,bolt,sj_balance_y(g,bolt)+14,1,PO_GOLD);
        if (wheel>=3) {
            int hub=y+18+2*wheel;
            mail_dot(c,bolt,hub,wheel,PO_INK);
            mail_dot(c,bolt,hub,wheel-2,PO_TEAL);
            for (unsigned k=0;k<4;++k) {
                unsigned t=r->travel/2+4*k;
                mail_dot(c,bolt+bob(t)*wheel/6,hub+bob(t+4)*wheel/6,1,PO_MINT);
            }
        }
    }
    if (r->phase<=SJ_BAL_BOARD) {
        unsigned team=r->phase==SJ_BAL_RETURN ? r->team : (1u<<g->count)-1;
        relay_tokens(c,team,g->bases,mid,y+15);
    } else {
        mail_dot(c,mid,y+14,10,PO_INK);
        mail_dot(c,mid,y+14,7,PO_MINT);
        mail_dot(c,mid,y+14,3,PO_TEAL);
    }
}

static void balance_meter(canvas_t c,const sj_game_t *g,bool walkthrough)
{
    const sj_meadow_t *r=&g->meadow;
    int x=sj_balance_x(g)+sj_balance_width(g)/2, y=144;
    int side=r->phase==SJ_BAL_STERN?-1:1;
    int weight=sj_balance_weight(g), target=sj_balance_target(g);
    int tip=x+weight, span=sj_balance_width(g)/2;
    /* Same footprint and target as the deck. The pointer sits over
     * the whole team's centre of mass, not over the active player. */
    mail_round(c,x-span-4,y-11,2*span+9,23,11,PO_INK);
    mail_round(c,x-span,y-7,2*span+1,15,7,PO_PAPER);
    /* Show both ends until the crew finds the working one. The arrow is
     * a local walkthrough preference, never a hint sent to a peer. */
    for (int d=-1;d<=1;d+=2)
        if (!walkthrough || d==side)
            mail_round(c,x+(d<0?-span:target),y-7,span-target+1,15,7,PO_GOLD);
    mail_rect(c,x-1,y-6,3,13,PO_INK);
    if (g->charge) {
        int run=(span-target)*(int)g->charge/SJ_CHARGE;
        mail_round(c,x+(side<0?-target-run:target),y-5,run+1,11,3,PO_MINT);
    }
    mail_dot(c,tip,y,12,PO_INK);
    mail_dot(c,tip,y,8,PO_MINT);
    mail_dot(c,tip,y,4,PO_TEAL);
    int at=x+side*(span-20+bob(g->tick/5));
    if (walkthrough && g->charge!=SJ_CHARGE) {
        mail_dot(c,at,y-31,16,PO_INK);
        mail_dot(c,at,y-31,13,PO_GOLD);
        relay_arrow(c,at,y-31,side,PO_INK);
    }
}

/* The fork is attached to the floating log, not to the tilting deck. */
static void balance_branch(canvas_t c,const sj_game_t *g,bool walkthrough)
{
    int x=sj_balance_mid(g), top=SJ_BAL_TOP;
    const sj_meadow_t *r=&g->meadow;
    if (!sj_balance_fork(g)) {
        if (r->phase==SJ_BAL_STERN && r->travel>=SJ_STROKE-15) {
            int y=sj_balance_y(g,x);
            mail_round(c,x-12,y-4,25,12,5,PO_INK);
            mail_round(c,x-8,y-2,17,7,3,PO_GOLD);
            if (r->travel==SJ_STROKE-1 && r->timer<=3)
                relay_arrow(c,x+21,y-23,-1,PO_PAPER);
        }
        return;
    }
    int base=SJ_BAL_LOG_Y-SJ_BAL_LOG_R;
    mail_round(c,x-8,top+3,17,base-top,5,PO_INK);
    mail_round(c,x-5,top+4,11,base-top-4,3,PO_WOOD);
    mail_rect(c,x-4,top+11,2,base-top-17,PO_GOLD);
    for (int y=top+35;y<base-16;y+=30) mail_rect(c,x+1,y,3,10,PO_INK);
    relay_rope(c,x+4,top+27,x+13,top+18,PO_WOOD);
    mail_round(c,x-11,top-2,23,12,5,PO_INK);
    mail_round(c,x-8,top+1,17,5,2,PO_GOLD);
    if (g->charge) {
        /* A traveling ripple links the landing on the right to the lift
         * on the left. The whole branch is visible during the jump. */
        int dx=(int)g->charge*12-78;
        for (int k=-1;k<=1;++k) {
            int at=x+dx+8*k;
            mail_dot(c,at,sj_balance_y(g,at)+4,4,PO_GOLD);
        }
        for (int d=0;d<=1;++d) {
            int at=x-55, y=sj_balance_y(g,at)+16+8*d;
            mail_line(c,at-6,y,at,y-6,2,PO_PAPER);
            mail_line(c,at+6,y,at,y-6,2,PO_PAPER);
        }
    }
    if (!walkthrough) return;
    /* Compare each grounded stern player's apex with the branch cap.
     * A dot at eye height is visible even when a stack covers the deck. */
    for (unsigned i=0;i<g->count;++i) {
        const sj_player_t *p=&g->players[i];
        if (p->contact==SJ_AIR || p->x>=x*SJ_SUB) continue;
        int at=p->x/SJ_SUB, peak=sj_balance_peak(p);
        uint16_t tint=peak<=top ? PO_MINT : PO_GOLD;
        for (int j=at;j<x-13;j+=9) mail_dot(c,j,peak,2,tint);
        mail_round(c,at-7,peak-3,15,7,3,PO_INK);
        mail_rect(c,at-5,peak-1,11,3,tint);
    }
}

static void balance_view(canvas_t c,const sj_game_t *g,bool walkthrough)
{
    const sj_meadow_t *r=&g->meadow;
    int open=r->phase==SJ_BAL_RETURN ? 0 : r->phase==SJ_BAL_BOARD ? (int)r->timer : 2*SJ_BAL_LEVEL;
    river(c,g,392-24*open/(2*SJ_BAL_LEVEL));
    int left=SJ_PIER-SJ_PIER*open/(2*SJ_BAL_LEVEL), right=SJ_DOCK+24*open/(2*SJ_BAL_LEVEL);
    paint(c,ART_turf,left-216,SJ_LOW-2);
    paint(c,ART_turf,right,SJ_LOW-2);
    paint(c,ART_star,right+28,SJ_LOW-68+bob(g->tick/5));
    if (left>0) {
        mail_panel(c,left-SJ_PIER,SJ_LOW-2,SJ_PIER,38,PO_WOOD);
        unsigned wait=((1u<<g->count)-1)^r->team;
        relay_tokens(c,wait,g->bases,left-SJ_PIER/2,SJ_LOW+17);
    }
    if (r->phase==SJ_BAL_RETURN || (r->phase==SJ_BAL_BOARD && !r->timer)) {
        int dir=r->phase==SJ_BAL_RETURN ? -1 : 1;
        int x=sj_balance_x(g)+sj_balance_width(g)/2+bob(g->tick/5);
        mail_dot(c,x,183,17,PO_INK);
        mail_dot(c,x,183,14,PO_MINT);
        relay_arrow(c,x,183,dir,PO_INK);
    }
    if (r->phase>=SJ_BAL_BOARD) {
        int roll=r->phase==SJ_BAL_BOARD ? 0 : (int)r->travel;
        int at=sj_balance_log(g);
        if (r->phase==SJ_BAL_BOARD) at=right-29+(at-right+29)*open/(2*SJ_BAL_LEVEL);
        balance_log(c,at,SJ_BAL_LOG_Y,(unsigned)roll);
    }
    balance_hull(c,g,open);
    if (r->phase==SJ_BAL_STERN || r->phase==SJ_BAL_BOW) {
        balance_branch(c,g,walkthrough);
        if (!sj_balance_fork(g)) balance_meter(c,g,walkthrough);
    }
    mail_dot(c,right+6,SJ_LOW+10,13,PO_INK);
    mail_dot(c,right+6,SJ_LOW+10,10,g->won?PO_MINT:PO_PAPER);
    if (g->won) {
        mail_line(c,right+1,SJ_LOW+10,right+5,SJ_LOW+14,2,PO_INK);
        mail_line(c,right+5,SJ_LOW+14,right+11,SJ_LOW+6,2,PO_INK);
    } else mail_dot(c,right+6,SJ_LOW+10,5,PO_WOOD);
}
