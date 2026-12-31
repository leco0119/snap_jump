// SPDX-License-Identifier: Apache-2.0
#include "../../app_game/include/switch.h"

/* Night shift. The glass sorting tube sits below both catwalks. */
enum { SW_GLASS=0x21ef, SW_SKY=0x296e, SW_RIB=0x3a0e, SW_DIM=0x31cc, SW_RED=0xf30a };

static void sw_hall(canvas_t c, const sj_game_t *g)
{
    int u=g->camera/3, v=g->factory.camera_y;
    mail_rect(c,0,0,SJ_SIZE,SJ_SIZE,FG_DEEP);
    for (int i=0;i<5;++i) {
        int x=8+160*i-u;
        mail_round(c,x,118-v,142,334,25,FG_INK);
        mail_round(c,x+5,123-v,132,324,21,SW_RIB);
        mail_round(c,x+9,127-v,124,316,17,SW_SKY);
        for (int j=0;j<3;++j) {
            int h=65+(j*23+i*51)%87, bx=x+10+j*41;
            mail_rect(c,bx,425-v-h,39,h,SW_DIM);
            for (int row=1;row<5;++row)
                mail_rect(c,bx+6,425-v-h+row*11,24,3,(i+row+j)%4?FG_STEEL:0xb514);
        }
        mail_rect(c,x+69,123-v,5,322,FG_INK);
        for (int row=0;row<4;++row) mail_rect(c,x+5,187-v+row*76,132,5,FG_INK);
        mail_rect(c,x+146,0,10,SJ_SIZE,SW_DIM);
        fg_wheel(c,x+82,370-v,49,g->tick/16+i*3,FG_DEEP,FG_STEEL,SW_RIB);
        if (i%2==0) fg_lamp(c,x+151,175-v);
    }
}

static void sw_track(canvas_t c,int x0,int y0,int x1,int y1,uint16_t color,unsigned motion)
{
    int dx=x1-x0,dy=y1-y0;
    int n=abs(dx)>abs(dy)?abs(dx):abs(dy);
    mail_line(c,x0,y0,x1,y1,9,FG_INK);
    mail_line(c,x0,y0,x1,y1,6,FG_STEEL);
    for (int i=motion%18;i<n;i+=18) {
        int x=x0+i*dx/n, y=y0+i*dy/n;
        mail_dot(c,x,y,4,FG_INK);
        mail_dot(c,x,y,2,color);
    }
    mail_line(c,x0,y0-6,x1,y1-6,1,color);
}

/* Rotate one crate about its centre as it takes the spur. Tangent is
 * expressed in hundredths. The slats, braces and bolts share the frame. */
static void sw_box(canvas_t c,int x,int y,int cs,int sn,bool delivered)
{
    for (int j=-26;j<=26;++j) {
        for (int i=-26;i<=26;++i) {
            if (x+i<0 || x+i>=SJ_SIZE || y+j<0 || y+j>=SJ_SIZE) continue;
            int u=abs(i*cs+j*sn)/100,v=abs(j*cs-i*sn)/100;
            if (u>SW_HALF || v>SW_HALF || u+v>34) continue;
            uint16_t ink=FG_INK;
            if (u<16 && v<16) {
                ink=u>=11 || v>=11 ? FG_YELLOW : FG_COPPER;
                if (abs(u-v)<3 && u+v<23) ink=FG_LIGHT;
                if (u>=12 && v>=12 && u<15 && v<15) ink=FG_STEEL;
            }
            c.data[(y+j)*c.pitch+x+i]=ink;
        }
    }
    mail_dot(c,x,y,7,FG_INK);
    mail_dot(c,x,y,4,delivered?FG_GREEN:FG_ORANGE);
}

static void sw_sorter(canvas_t c,const sj_game_t *g)
{
    const sj_works_t *w=&g->works;
    int u=g->camera, v=g->factory.camera_y;
    int fork=sw_world(w,SW_FORK)-u, level=SW_FORK_Y-v;
    int loading=sw_world(w,SW_SEND)-u, bin=sw_world(w,SW_BIN)-u, reset=sw_world(w,SW_CATCH)-u;
    bool good=(w->stage==SW_RACE && g->charge>=sw_hold(w)) || w->stage>=SW_DOCK;
    bool lost=w->stage==SW_RETURN;
    int chute=SW_CHUTE-v;
    unsigned turn=g->tick*2;
    mail_rect(c,0,SW_BOTTOM-v+16,SJ_SIZE,SJ_SIZE,FG_INK);
    mail_rect(c,0,SW_BOTTOM-v+23,SJ_SIZE,SJ_SIZE,SW_GLASS);
    for (int k=0;k<9;++k) {
        int x=114*k-u;
        mail_rect(c,x,SW_BOTTOM-v+23,7,170,FG_DEEP);
        mail_line(c,x,SW_BOTTOM-v+23,x+100,chute+40,2,FG_DEEP);
    }
    uint16_t warn=lost?SW_RED:FG_STEEL_LIT;
    sw_track(c,fork,level+28,fork,chute+28,warn,turn);
    sw_track(c,fork,chute+28,reset,chute+28,warn,turn);
    sw_track(c,reset,chute+28,reset,sw_rail(SW_CATCH)-v+28,warn,turn);
    sw_track(c,loading,SW_START_Y-v+28,fork,level+28,FG_YELLOW,turn);
    sw_track(c,fork,level+28,bin,SW_START_Y-v+28,good?FG_GREEN:FG_STEEL_LIT,turn);
    int dir=w->direction;
    fg_arrow(c,fork,level-29,good?7*dir:0,good?-3:7,good?FG_GREEN:SW_RED);
    if (w->stage==SW_RACE || w->stage==SW_DOCK) {
        int gauge=fork-dir*59;
        mail_round(c,gauge-36,level-36,72,15,5,FG_INK);
        mail_dot(c,gauge-dir*28,level-29,4,w->held==w->team?FG_YELLOW:FG_STEEL);
        mail_dot(c,gauge+dir*28,level-29,4,(w->done|w->team)==(1u<<g->count)-1?FG_BLUE:FG_STEEL);
        int filled=42*(int)g->charge/(int)sw_hold(w);
        mail_rect(c,gauge-21,level-32,42,6,FG_STEEL);
        if (filled) mail_rect(c,gauge-(dir>0?21:filled-21),level-32,filled,6,FG_GREEN);
    }
    fg_arrow(c,reset+dir*62,chute,-8*dir,0,warn);
    if (w->stage==SW_SWAP) {
        int next=SW_WIDTH-SW_SEND-u, y=SW_START_Y-v;
        sw_track(c,bin,y+28,next,y+28,FG_GREEN,turn);
        sw_box(c,w->x-u,y,100,0,true);
        return;
    }
    int cs=lost?100:w->stage==SW_DOCK?89:99;
    int sn=lost?0:w->stage==SW_DOCK?-46:10;
    sw_box(c,w->x-u,w->y-v,cs,dir*sn,w->stage==SW_DOCK);
}

static void sw_wire(canvas_t c,int left,int width,int y,unsigned tick)
{
    mail_rect(c,left,y,width,6,SW_RED);
    for (int i=0;i<width-7;i+=8) {
        int v=(i/8+tick/4)%2?1:4;
        mail_line(c,left+i,y+v,left+i+7,y+5-v,1,FG_LIGHT);
    }
}

/* The yellow paint spans the running takeoff window. The live red line
 * starts exactly SW_LIVE below the deck, the contact height in the model. */
static void sw_trench(canvas_t c,int x,int y,int dir,unsigned tick)
{
    int start=x-dir*SW_CUE, span=SW_CUE-SW_GAP;
    int left=x-SW_GAP, right=x+SW_GAP, wire=y+SW_LIVE;
    mail_rect(c,dir>0?start:right,y,span,12,FG_YELLOW);
    for (int i=4;i<span-5;i+=12)
        mail_line(c,start+dir*i,y+9,start+dir*(i+5),y+3,2,FG_INK);
    fg_arrow(c,start+dir*span/2,y+27,7*dir,-6,FG_YELLOW);
    mail_rect(c,left,y+4,2*SW_GAP,SW_LIVE+6,FG_INK);
    for (int side=-1;side<=1;side+=2) {
        int edge=x+side*(SW_GAP+3);
        mail_rect(c,edge-3,y,6,SW_LIVE+6,FG_STEEL);
        mail_rect(c,edge-3,y,6,6,FG_LIGHT);
        mail_dot(c,edge,wire+2,6,FG_INK);
        mail_dot(c,edge,wire+2,4,SW_RED);
    }
    sw_wire(c,left,2*SW_GAP,wire,tick);
}

/* Draw under the cars, including the open gap behind a departing car. */
static void sw_shaft(canvas_t c,const sj_game_t *g,bool lower)
{
    const sj_works_t *w=&g->works;
    int y=sw_height(w,lower)-g->factory.camera_y+SW_LIVE;
    int end=sw_world(w,sw_end(lower)+SW_MARGIN)-g->camera;
    if (w->stage==SW_SWAP) {
        /* The shafts share a narrow opening. Keep the arc clear of the
         * other crew's feet as the cars pass one another. */
        int gap=SW_SWITCH-SW_LOADER-SW_BOARD-SJ_BODY;
        int behind=lower?SW_WIRE:gap;
        sw_wire(c,end,lower?gap:SW_WIRE,y,g->tick);
        sw_wire(c,end-SW_BOARD-SJ_BODY-behind,behind,y,g->tick);
    } else sw_wire(c,end-(w->direction<0?SW_WIRE:0),SW_WIRE,y,g->tick);
}

static void sw_pad(canvas_t c,int edge,int y,int dir,uint16_t color,unsigned count,unsigned on)
{
    int width=SW_BOARD+SJ_BODY, mid=edge-dir*(SW_BOARD/2);
    mail_round(c,mid-width/2,y-3,width,25,6,FG_INK);
    mail_rect(c,mid-width/2+4,y,width-8,9,color);
    mail_rect(c,mid-width/2+6,y,width-12,3,FG_WHITE);
    fg_indicators(c,mid,y+17,count,on,color);
}

static void sw_walkway(canvas_t c,const sj_game_t *g,bool lower)
{
    const sj_works_t *w=&g->works;
    int dir=w->direction, u=g->camera;
    int y=(lower?SW_BOTTOM:SW_TOP)-g->factory.camera_y;
    int end=sw_world(w,sw_end(lower))-u;
    bool sending=lower && (w->stage==SW_WAIT || w->stage==SW_RETURN);
    int start=sw_world(w,w->misses?SW_CATCH+SW_BOARD:SW_SEND)-u;
    uint16_t color=lower?FG_YELLOW:FG_BLUE;
    unsigned count=sj_total(w->team);
    if (!lower) count=g->count-count;
    int cap=end+dir*SW_MARGIN;
    if (w->stage==SW_SWAP) cap-=dir*(SW_BOARD+SJ_BODY+SW_WIRE);
    int from=sw_world(w,0)-u;
    for (int k=0,gap; (gap=sw_gap(w,lower,k)); ++k) {
        int mid=sw_world(w,gap)-u, lip=mid-dir*SW_GAP;
        fg_platform(c,dir>0?from:lip,y,abs(lip-from),FG_STEEL_LIT);
        from=mid+dir*SW_GAP;
    }
    fg_platform(c,dir>0?from:cap,y,abs(cap-from),FG_STEEL_LIT);
    for (int k=0,gap; (gap=sw_gap(w,lower,k)); ++k)
        sw_trench(c,sw_world(w,gap)-u,y,dir,g->tick);
    if (w->stage==SW_SWAP) {
        for (int post=0;post<2;++post) {
            int x=end-80+post*74;
            mail_rect(c,x-3,SW_TOP-g->factory.camera_y,6,SW_BOTTOM-SW_TOP+20,FG_INK);
            mail_rect(c,x-1,SW_TOP-g->factory.camera_y,2,SW_BOTTOM-SW_TOP+20,FG_STEEL_LIT);
        }
        y=sw_height(w,lower)-g->factory.camera_y;
    }
    if (sending) {
        sw_pad(c,start,y,dir,color,count,sj_total(w->held));
        int post=w->misses?start-dir*(SW_BOARD+20):start+dir*20;
        mail_round(c,post-7,y-60,14,64,4,FG_INK);
        mail_rect(c,post-3,y-56,6,54,FG_COPPER);
        int rise=54*(int)g->charge/SW_CHARGE;
        mail_rect(c,post-3,y-2-rise,6,rise,FG_GREEN);
        mail_dot(c,post,y-64,9,FG_INK);
        mail_dot(c,post,y-64,6,g->charge?FG_GREEN:FG_ORANGE);
    }
    if (!sending || !w->misses)
        sw_pad(c,end,y,dir,color,count,sending?0:sj_total(lower?w->held:w->done));
    /* A floating pennant marks the limit. No solid post across the path. */
    int x=end+dir*SW_MARGIN;
    mail_rect(c,x-2,y-73,4,24,FG_WHITE);
    for (int j=0;j<8;++j) {
        int width=21-j*2;
        mail_rect(c,x+(dir<0?-width:0),y-73+2*j,width,2,g->won?FG_GREEN:color);
    }
    mail_rect(c,x-4,y,8,10,SW_RED);
    if (w->stage==SW_SWAP) mail_rect(c,x-dir*(SW_BOARD+SJ_BODY)-4,y,8,10,SW_RED);
}

static void switch_view(canvas_t c,const sj_game_t *g)
{
    const sj_works_t *w=&g->works;
    int dir=w->direction;
    sw_hall(c,g);
    sw_sorter(c,g);
    sw_shaft(c,g,true);
    sw_shaft(c,g,false);
    sw_walkway(c,g,true);
    sw_walkway(c,g,false);
    /* Leave both the helmet and the focus cursor visible at the apex. */
    bool lamps=true,map=true;
    for (unsigned i=0;i<g->count;++i) {
        int x=g->players[i].x/SJ_SUB-g->camera,y=g->players[i].y/SJ_SUB-g->factory.camera_y;
        if (x<135 && y<105) lamps=false;
        if (x>350 && y<144) map=false;
    }
    if (lamps) {
        mail_panel(c,12,10,105,37,FG_DEEP);
        fg_arrow(c,33,28,dir*10,0,w->stage==SW_RETURN?SW_RED:FG_LIGHT);
        for (int i=0; i<2; ++i) {
            bool lit=i==0?dir<0 || w->stage==SW_SWAP:g->won;
            mail_dot(c,69+27*i,28,11,lit?FG_GREEN:(i==(dir<0)?FG_YELLOW:FG_STEEL_LIT));
            mail_label(c,6+i,69+27*i,28,2,FG_INK);
        }
    }
    static const int route[][2]={{60,SW_TOP},{SW_SWITCH,SW_TOP},{SW_SWITCH,SW_BOTTOM},
                                 {SW_WIDTH-SW_SWITCH,SW_BOTTOM}};
    if (map) fg_locator(c,g,SW_HEIGHT,route,4);
}
