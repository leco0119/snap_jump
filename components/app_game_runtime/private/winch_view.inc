// SPDX-License-Identifier: Apache-2.0
#include "../../app_game/include/winch.h"

static void winch_wheel(canvas_t c,int x,int y,int turn,int radius,uint16_t color)
{
    static const int wave[]={0,4,7,9,10,9,7,4,0,-4,-7,-9,-10,-9,-7,-4};
    mail_dot(c,x,y,radius,PO_INK);
    mail_dot(c,x,y,radius-3,color);
    mail_dot(c,x,y,radius-6,PO_WOOD);
    for (int k=0;k<4;++k) {
        int dx=wave[(turn+4*k)&15]*(radius-5)/10;
        int dy=wave[(turn+4*k+4)&15]*(radius-5)/10;
        mail_line(c,x,y,x+dx,y+dy,1,PO_INK);
    }
    mail_dot(c,x,y,4,PO_INK);
    mail_dot(c,x,y,2,PO_PAPER);
}

/* The cable, crank, numbered signal and illuminated operator's step all
 * refer to the current length of line, including the reverse hand-off. */
static void winch_post(canvas_t c,const sj_game_t *g,int direction,unsigned focus)
{
    const sj_meadow_t *r=&g->meadow;
    int x=428,y=162;
    int turn=(int)r->travel/3;
    unsigned driver=sj_winch_driver(g,direction);
    uint16_t color=direction ? mail_coats[driver] : PO_GOLD;
    int top=r->phase==SJ_WINCH_LAND ? SJ_LOW : g->players[driver].y/SJ_SUB;
    relay_rope(c,391,y,391,top,PO_WOOD);
    relay_rope(c,469,y,469,top,PO_WOOD);
    relay_rope(c,x,y,469,y,PO_GOLD);
    winch_wheel(c,469,y,-turn,10,PO_GOLD);
    mail_round(c,x-22,y-6,45,46,8,PO_INK);
    mail_round(c,x-19,y-3,39,40,5,PO_WOOD);
    relay_rope(c,379,SJ_LOW+21,379,y,PO_GOLD);
    relay_rope(c,379,y,x,y,PO_GOLD);
    winch_wheel(c,379,y,turn,11,PO_GOLD);
    winch_wheel(c,x,y,turn,27,color);
    if (direction) {
        mail_dot(c,x,y,12,PO_INK);
        mail_dot(c,x,y,10,color);
        paint(c,ART_number0+driver,x-8,y-9);
        relay_arrow(c,x,y+33,direction,PO_PAPER);
    }
    mail_panel(c,384,top-3,97,16,PO_WOOD);
    if (r->phase==SJ_WINCH_LAND) {
        for (int k=0;k<(int)sj_total(r->team);++k) {
            int at=SJ_SIZE-SJ_EDGE-SJ_BODY*k;
            mail_round(c,at-13,top,26,10,3,PO_GOLD);
            relay_arrow(c,at,top+5,1,PO_INK);
        }
    }
    for (unsigned i=0;i<g->count;++i) {
        if (!(r->team&(1u<<i))) continue;
        int at=g->players[i].x/SJ_SUB;
        if (r->phase==SJ_WINCH_LAND) continue;
        bool lit=direction && driver==i;
        mail_round(c,at-13,top,26,10,3,lit?color:PO_PAPER);
        if (lit) relay_arrow(c,at,top+5,direction,PO_INK);
        if (lit && driver==focus) mail_rect(c,at-9,top+13,18,3,PO_GOLD);
    }
    if (r->phase==SJ_WINCH_EXIT) relay_arrow(c,424,SJ_LOW+22,1,PO_INK);
}

static void winch_gate(canvas_t c,const sj_game_t *g)
{
    const sj_meadow_t *r=&g->meadow;
    int lift=0;
    if (r->phase==SJ_WINCH_HOOK) lift=108;
    if (r->phase==SJ_WINCH_SLIDE) lift=108-(int)r->timer*108/SJ_WINCH_TICKS;
    if (!lift) return;
    int y=389-lift;
    mail_round(c,SJ_WINCH_GATE-6,y,13,lift+2,5,PO_INK);
    for (int k=y+4;k<383;k+=14)
        mail_rect(c,SJ_WINCH_GATE-3,k,7,7,PO_GOLD);
    mail_dot(c,SJ_WINCH_GATE,y,10,PO_INK);
    mail_dot(c,SJ_WINCH_GATE,y,7,r->phase==SJ_WINCH_HOOK?PO_RED:PO_MINT);
    mail_rect(c,SJ_WINCH_GATE-4,y-1,9,3,PO_PAPER);
}

static void winch_rail(canvas_t c,const sj_game_t *g,int count)
{
    const sj_meadow_t *r=&g->meadow;
    if (r->phase<SJ_WINCH_BOARD || r->phase>SJ_WINCH_CATCH) return;
    int y=149,grip=SJ_WINCH_HAND-SJ_HAT-9;
    int center=SJ_PIER+SJ_BOAT/2;
    int half=(count-1)*SJ_BODY/2;
    int left=center+SJ_WINCH_FIRST-half-12;
    int size=SJ_WINCH_LAST-SJ_WINCH_FIRST+2*half+25;
    mail_round(c,left,y-6,size,13,6,PO_INK);
    mail_round(c,left+3,y-3,size-6,7,3,PO_WOOD);
    mail_rect(c,left+5,y-3,size-10,2,PO_GOLD);
    int first=center+sj_winch_target(g)-half;
    bool hit=sj_winch_aligned(g);
    for (int k=0;k<count;++k) {
        int at=first+k*SJ_BODY;
        bool held=false, bounced=false;
        for (unsigned i=0;i<g->count;++i) {
            const sj_player_t *p=&g->players[i];
            if ((g->plate&(1u<<i)) && p->x/SJ_SUB==at) {
                held=true;
                bounced=p->vy<0;
                if (bounced)
                    relay_rope(c,at,grip,at,p->y/SJ_SUB-SJ_HAT,PO_RED);
            }
        }
        uint16_t color=bounced || (g->charge&&!held) ? PO_RED : held||hit ? PO_MINT : PO_GOLD;
        relay_rope(c,at,y,at,grip-10,color);
        mail_dot(c,at,y,8,PO_INK);
        mail_dot(c,at,y,5,color);
        mail_dot(c,at,grip,13,PO_INK);
        mail_dot(c,at,grip,10,color);
        mail_dot(c,at,grip,6,PO_INK);
        mail_dot(c,at,grip,4,PO_PAPER);
        if (r->phase==SJ_WINCH_SLIDE) continue;
        for (int t=grip+22;t<SJ_LOW-8;t+=13) mail_dot(c,at,t,2,hit?PO_MINT:PO_PAPER);
    }
}

/* Same skiff silhouette and paddles as the bell approach. Its painted
 * slots line up with the corresponding handles on the moving rail. */
static void winch_hull(canvas_t c,const sj_game_t *g,int count,int direction)
{
    const sj_meadow_t *r=&g->meadow;
    int x=SJ_PIER+(int)r->travel,y=sj_winch_deck(g);
    int mid=x+SJ_BOAT/2;
    bool aim=r->phase==SJ_WINCH_HOOK || r->phase==SJ_WINCH_CATCH;
    uint16_t stripe=g->charge ? PO_RED : aim && !direction ? PO_MINT : PO_GOLD;
    relay_rope(c,x+SJ_BOAT-10,y+21,379,SJ_LOW+21,PO_GOLD);
    for (int i=0;i<36;++i) {
        int inset=i<12?0:(i-12)/2;
        mail_rect(c,x+inset,y+i,SJ_BOAT-2*inset,1,PO_INK);
        if (i>3 && i<32) mail_rect(c,x+inset+4,y+i,SJ_BOAT-2*inset-8,1,PO_WOOD);
    }
    mail_round(c,x-2,y-3,SJ_BOAT+4,12,5,PO_INK);
    mail_round(c,x+1,y,SJ_BOAT-2,6,2,stripe);
    for (int k=0;k<2;++k)
        winch_wheel(c,x+15+k*(SJ_BOAT-30),y+38,(int)r->travel/2,10,PO_MINT);
    if (aim || r->phase==SJ_WINCH_BOARD) {
        for (int k=0;k<count;++k) {
            int at=mid+(2*k-count+1)*SJ_BODY/2;
            mail_round(c,at-SJ_WINCH_WINDOW-2,y+6,2*SJ_WINCH_WINDOW+5,21,5,PO_INK);
            if (direction) {
                relay_arrow(c,at,y+16,direction,stripe);
                continue;
            }
            int d=r->phase==SJ_WINCH_CATCH ? 1 : -1;
            int tip=y+16+5*d+bob(g->tick/4);
            mail_line(c,at,tip,at,tip-9*d,2,PO_PAPER);
            for (int side=-1;side<=1;side+=2) mail_line(c,at,tip,at+side*5,tip-5*d,2,PO_PAPER);
        }
    } else relay_arrow(c,mid,y+21,direction?direction:1,PO_PAPER);
}

static void winch_view(canvas_t c,const sj_game_t *g,unsigned focus)
{
    river(c,g,392);
    paint(c,ART_turf,SJ_PIER-216,SJ_LOW-2);
    paint(c,ART_turf,SJ_DOCK,SJ_LOW-2);
    int count=(int)g->count-(int)sj_total(g->meadow.team);
    int direction=sj_winch_direction(g);
    winch_post(c,g,direction,focus);
    winch_rail(c,g,count);
    winch_hull(c,g,count,direction);
    winch_gate(c,g);
    if (g->meadow.phase==SJ_WINCH_BOARD) {
        for (int k=0;k<9;++k) mail_dot(c,81+9*k,259-3*k*(8-k),3,PO_INK);
        paint(c,ART_signJump,30,SJ_LOW+5);
    }
}
