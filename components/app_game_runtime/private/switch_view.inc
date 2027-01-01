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
    mail_line(c,x0,y0,x1,y1,6,FG_INK);
    mail_line(c,x0,y0,x1,y1,4,FG_STEEL);
    for (int i=motion%18;i<n;i+=18) {
        int x=x0+i*dx/n, y=y0+i*dy/n;
        mail_dot(c,x,y,3,FG_INK);
        mail_dot(c,x,y,2,color);
    }
    mail_line(c,x0,y0-4,x1,y1-4,1,color);
}

/* The sorter sits behind the catwalks. Compress only this non-walkable
 * machine into the gap between the live wires and the key faces. Keep
 * true horizontal positions, fork timing and each player's hit box. */
static int sw_glass_y(int y)
{
    return 385+(y-SW_START_Y)/3;
}

static void sw_box(canvas_t c,int x,int y,int cs,int sn,bool delivered)
{
    for (int j=-17;j<=17;++j) {
        for (int i=-17;i<=17;++i) {
            if (x+i<0 || x+i>=SJ_SIZE || y+j<0 || y+j>=SJ_SIZE) continue;
            int u=abs(i*cs+j*sn)/73,v=abs(j*cs-i*sn)/73;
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
    mail_dot(c,x,y,5,FG_INK);
    mail_dot(c,x,y,3,delivered?FG_GREEN:FG_ORANGE);
}

static void sw_sorter(canvas_t c,const sj_game_t *g)
{
    const sj_works_t *w=&g->works;
    int u=g->camera, v=g->factory.camera_y;
    int fork=sw_world(w,SW_FORK)-u, level=sw_glass_y(SW_FORK_Y);
    int loading=sw_world(w,SW_SEND)-u, bin=sw_world(w,SW_BIN)-u, reset=sw_world(w,SW_CATCH)-u;
    bool good=(w->stage==SW_RACE && g->charge>=sw_hold(w)) || w->stage>=SW_DOCK;
    bool lost=w->stage==SW_RETURN;
    int chute=sw_glass_y(SW_CHUTE), entry=sw_glass_y(SW_START_Y);
    unsigned turn=g->tick*2;
    mail_rect(c,0,SW_BOTTOM-v+16,SJ_SIZE,SJ_SIZE,FG_INK);
    mail_rect(c,0,SW_BOTTOM-v+23,SJ_SIZE,SJ_SIZE,SW_GLASS);
    for (int k=0;k<9;++k) {
        int x=114*k-u;
        mail_rect(c,x,SW_BOTTOM-v+23,7,170,FG_DEEP);
        mail_line(c,x,SW_BOTTOM-v+23,x+100,chute+40,2,FG_DEEP);
    }
    uint16_t warn=lost?SW_RED:FG_STEEL_LIT;
    enum { AXLE=20 };
    sw_track(c,fork,level+AXLE,fork,chute+AXLE,warn,turn);
    sw_track(c,fork,chute+AXLE,reset,chute+AXLE,warn,turn);
    sw_track(c,reset,chute+AXLE,reset,sw_glass_y(sw_rail(SW_CATCH))+AXLE,warn,turn);
    sw_track(c,loading,entry+AXLE,fork,level+AXLE,FG_YELLOW,turn);
    sw_track(c,fork,level+AXLE,bin,entry+AXLE,good?FG_GREEN:FG_STEEL_LIT,turn);
    int dir=w->direction;
    fg_arrow(c,fork+dir*26,level-5,good?7*dir:0,good?-3:7,good?FG_GREEN:SW_RED);
    if (lost) fg_arrow(c,reset+dir*62,level-8,-8*dir,0,warn);
    if (w->stage==SW_SWAP) {
        int next=SW_WIDTH-SW_SEND-u, y=entry;
        sw_track(c,bin,y+AXLE,next,y+AXLE,FG_GREEN,turn);
        sw_box(c,w->x-u,y,100,0,true);
        return;
    }
    int sn=lost?0:w->stage==SW_DOCK?-9:2;
    sw_box(c,w->x-u,sw_glass_y(w->y),100,dir*sn,w->stage==SW_DOCK);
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

static void sw_pad(canvas_t c,int edge,int y,int dir,int span,uint16_t color,
                   unsigned count,unsigned on,unsigned riders)
{
    int width=span+SJ_BODY, mid=edge-dir*(span/2);
    mail_round(c,mid-width/2,y-3,width,25,6,FG_INK);
    mail_rect(c,mid-width/2+4,y,width-8,9,color);
    mail_rect(c,mid-width/2+6,y,width-12,3,FG_WHITE);
    fg_shoes(c,mid,y<336?y+17:353,count,(1u<<on)-1,color,riders);
}

/* Miniature first trench beside the piston. No green go-light or check:
 * the lower crew can start the belt with any number of hats across. */
static void sw_report(canvas_t c,const sj_game_t *g,int post,int y)
{
    int dir=g->works.direction;
    unsigned upper=((1u<<g->count)-1)^g->works.team, across=sw_cleared(g);
    int width=46+28*(int)sj_total(upper);
    int left=post+(dir>0?-17:17-width);
    if (left+width<=0 || left>=SJ_SIZE) return;
    if (g->works.stage==SW_WAIT) mail_rect(c,post-3,y+14,6,17,FG_INK);
    mail_panel(c,left,y-19,width,38,FG_DEEP);
    int gap=left+(dir>0?23:width-23);
    mail_rect(c,gap-dir*11-5,y+6,11,4,FG_YELLOW);
    mail_rect(c,gap+dir*11-5,y+6,11,4,FG_BLUE);
    mail_rect(c,gap-5,y+10,11,3,SW_RED);
    for (int i=-2;i<=2;++i) mail_dot(c,gap+i*5,y-8+i*i*2,1,FG_WHITE);
    mail_line(c,gap+dir*6,y,gap+dir*11,y+1,1,FG_WHITE);
    mail_line(c,gap+dir*11,y+1,gap+dir*12,y-4,1,FG_WHITE);
    int x=gap+dir*33;
    for (unsigned i=0;i<g->count;++i) if (upper&(1u<<i)) {
        bool crossed=(across&(1u<<i))!=0;
        fg_hat(c,x,y+(crossed?-3:3),i,crossed);
        x+=dir*28;
    }
}

static void sw_walkway(canvas_t c,const sj_game_t *g,bool lower)
{
    const sj_works_t *w=&g->works;
    int dir=w->direction, u=g->camera;
    int y=(lower?SW_BOTTOM:SW_TOP)-g->factory.camera_y;
    int end=sw_world(w,sw_end(lower))-u;
    bool sending=lower && (w->stage==SW_WAIT || w->stage==SW_RETURN);
    int span=sw_launch_width(w);
    int start=sw_world(w,w->misses?SW_CATCH+span:SW_SEND)-u;
    uint16_t color=lower?FG_YELLOW:FG_BLUE;
    unsigned count=sj_total(w->team);
    if (!lower) count=g->count-count;
    unsigned riders=fg_riders(g)&(lower?w->team:~w->team);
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
        sw_pad(c,start,y,dir,span,color,count,sj_total(w->held),riders);
        int post=w->misses?start-dir*(span+20):start+dir*20;
        mail_round(c,post-7,y-60,14,64,4,FG_INK);
        mail_rect(c,post-3,y-56,6,54,FG_COPPER);
        int rise=54*(int)g->charge/SW_CHARGE;
        mail_rect(c,post-3,y-2-rise,6,rise,FG_GREEN);
        mail_dot(c,post,y-64,9,FG_INK);
        mail_dot(c,post,y-64,6,g->charge?FG_GREEN:FG_ORANGE);
    }
    /* Leave the report in the world after an early launch. The runners
     * can still see the last hat cross as the station scrolls away. */
    if (lower && !w->misses && (sending || w->stage==SW_RACE))
        sw_report(c,g,start+dir*20,y-99);
    if (!sending || !w->misses)
        sw_pad(c,end,y,dir,SW_BOARD,color,count,sending?0:sj_total(lower?w->held:w->done),
               sending?0:riders);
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

/* A leading runner can scroll the crate out of view, and a thumb can
 * cover the track. Keep both plates and the crate visible on one gauge. */
static void sw_progress(canvas_t c,const sj_game_t *g,int x)
{
    const sj_works_t *w=&g->works;
    int dir=w->direction;
    int width=132, span=width-36;
    int along=sw_world(w,w->x)-SW_SEND;
    if (along<0) along=0;
    if (along>SW_BIN-SW_SEND) along=SW_BIN-SW_SEND;
    int offset=span*along/(SW_BIN-SW_SEND);
    int parcel=x+18+(dir>0?offset:span-offset);
    uint16_t box=w->stage==SW_RETURN?SW_RED:w->stage>=SW_DOCK?FG_GREEN:FG_YELLOW;
    mail_panel(c,x,4,width,38,FG_DEEP);
    mail_rect(c,x+18,15,span,4,FG_STEEL_LIT);
    mail_round(c,parcel-9,8,18,18,3,FG_INK);
    mail_round(c,parcel-7,10,14,14,2,box);
    for (int s=-1;s<=1;s+=2)
        mail_line(c,parcel-5,17+s*5,parcel+5,17-s*5,1,FG_INK);
    int gauge=x+width/2,y=32;
    bool both=w->stage==SW_SWAP;
    mail_dot(c,gauge-dir*53,y,6,both || w->held==w->team?FG_YELLOW:FG_STEEL_LIT);
    mail_dot(c,gauge+dir*53,y,6,both || (w->done|w->team)==(1u<<g->count)-1?FG_BLUE:FG_STEEL_LIT);
    int filled=both?84:84*(int)g->charge/(int)(w->stage==SW_WAIT?SW_CHARGE:sw_hold(w));
    mail_round(c,gauge-42,y-4,84,8,3,FG_STEEL_LIT);
    if (filled) mail_rect(c,gauge-(dir>0?42:filled-42),y-4,filled,8,FG_GREEN);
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
    bool lamps=true,map=true,progress=true,spare=true;
    for (unsigned i=0;i<g->count;++i) {
        int x=g->players[i].x/SJ_SUB-g->camera,y=g->players[i].y/SJ_SUB-g->factory.camera_y;
        int top=y-(i==g->active?86:56);
        if (x>104 && x<254 && top<92) lamps=false;
        if (x>92 && x<266 && top<42) progress=false;
        if (x>208 && x<382 && top<42) spare=false;
        if (x>256 && x<396 && top<90) map=false;
    }
    if (lamps) {
        mail_panel(c,126,50,105,42,FG_DEEP);
        fg_arrow(c,147,71,dir*10,0,w->stage==SW_RETURN?SW_RED:FG_LIGHT);
        for (int i=0; i<2; ++i) {
            bool lit=i==0?dir<0 || w->stage==SW_SWAP:g->won;
            mail_dot(c,183+27*i,71,11,lit?FG_GREEN:(i==(dir<0)?FG_YELLOW:FG_STEEL_LIT));
            mail_label(c,6+i,183+27*i,71,2,FG_INK);
        }
    }
    if (progress || spare) sw_progress(c,g,progress?112:229);
    static const int route[][2]={{60,SW_TOP},{SW_SWITCH,SW_TOP},{SW_SWITCH,SW_BOTTOM},
                                 {SW_WIDTH-SW_SWITCH,SW_BOTTOM}};
    if (map && (progress || !spare)) fg_locator(c,g,SW_HEIGHT,route,4);
}
