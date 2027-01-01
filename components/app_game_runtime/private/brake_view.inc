// SPDX-License-Identifier: Apache-2.0
#include "../../app_game/include/brake.h"

#define BK_RGB(v) ((((v)>>8)&0xf800) | (((v)>>5)&0x07e0) | (((v)>>3)&31))
enum {
    BK_DARK=BK_RGB(0x241f39), BK_IRON=BK_RGB(0x413454), BK_WARM=BK_RGB(0x73445a),
    BK_COPPER=BK_RGB(0xb8634c), BK_RUST=BK_RGB(0x874846), BK_RIM=BK_RGB(0xcf8661),
    BK_AMBER=BK_RGB(0xffcd55), BK_SUN=BK_RGB(0xffefb5), BK_STOP=BK_RGB(0xff6447),
    BK_GREEN=BK_RGB(0x64f5ba), BK_CYAN=BK_RGB(0x6ce2fa), BK_SKY=BK_RGB(0x7acddd)
};
#undef BK_RGB

/* Tall banks of copper boilers, sight glasses and vents.
 * Roof vents are high enough to give the finish a band of daylight. */
static void bk_foundry(canvas_t c,const sj_game_t *g)
{
    int v=g->factory.camera_y;
    mail_rect(c,0,0,SJ_SIZE,SJ_SIZE,BK_DARK);
    for (int j=0;j<4;++j) {
        int x=j*155-48;
        mail_round(c,x,112-v,143,846,48,BK_IRON);
        mail_round(c,x+8,125-v,127,836,43,BK_WARM);
        mail_rect(c,x+20,172-v,7,770,BK_RUST);
        mail_rect(c,x+32,172-v,3,770,BK_RUST);
        mail_rect(c,x+115,172-v,20,770,BK_IRON);
    }
    for (int k=0;k<5;++k) {
        int y=202+184*k-v;
        if (y<-150 || y>SJ_SIZE+20) continue;
        mail_rect(c,0,y-20,SJ_SIZE,23,BK_DARK);
        mail_rect(c,0,y-16,SJ_SIZE,14,BK_RUST);
        mail_rect(c,0,y-14,SJ_SIZE,3,BK_COPPER);
        for (int x=12;x<SJ_SIZE;x+=36) mail_dot(c,x,y-9,3,BK_DARK);
        for (int i=0;i<3;++i) {
            int x=85+155*i;
            if ((k+i)&1) {
                mail_dot(c,x,y+79,53,BK_IRON);
                mail_dot(c,x,y+79,48,BK_RUST);
                mail_dot(c,x,y+79,41,BK_DARK);
                for (int j=-2;j<=2;++j) {
                    int span=40-3*j*j;
                    mail_rect(c,x-span,y+76+13*j,2*span,6,BK_WARM);
                }
            } else {
                mail_round(c,x-25,y+22,50,112,19,BK_IRON);
                mail_round(c,x-18,y+29,36,98,13,BK_DARK);
                for (int n=0;n<7;++n) {
                    int scale=(int)((g->tick/14+i*7+k*11)%14);
                    int color=n<abs(scale-7)?BK_WARM:BK_COPPER;
                    mail_round(c,x-13,y+38+12*n,26,8,3,color);
                }
            }
        }
    }
    if (v<170) {
        mail_rect(c,0,0,SJ_SIZE,164-v,BK_SKY);
        mail_dot(c,153,90-v,44,BK_SUN);
        paint(c,ART_cloud,36-(int)(g->tick/8%96),46-v);
        paint(c,ART_puff,267-(int)(g->tick/11%119),72-v);
        for (int i=0;i<11;++i) {
            int h=i*37%49;
            mail_rect(c,i*47,132-v-h,38,32+h,FG_STEEL_LIT);
            mail_rect(c,i*47,132-v-h,38,4,FG_STEEL);
        }
    }
}

static int bk_x(int way,int d)
{
    return way>0 ? d : SJ_SIZE-d;
}

static void bk_deck(canvas_t c,int way,int d,int y,int width,uint16_t paint_color)
{
    int x=bk_x(way,d)-(way<0?width:0);
    mail_round(c,x,y+10,width,39,7,BK_DARK);
    mail_rect(c,x+6,y+16,width-12,27,BK_IRON);
    for (int n=x+12;n<x+width-7;n+=21)
        mail_line(c,n,y+35,n+7,y+24,3,BK_WARM);
    fg_platform(c,x,y,width,paint_color);
}

static void bk_drop(canvas_t c,const sj_game_t *g)
{
    const sj_works_t *w=&g->works;
    int y=w->y-g->factory.camera_y, way=w->direction;
    bk_deck(c,way,0,y,BK_HATCH,FG_BLUE);
    bk_deck(c,way,0,y+BK_MIDDLE-BK_START,SJ_SIZE,FG_YELLOW);
    int x=bk_x(way,BK_HATCH+49);
    mail_panel(c,x-33,y-35,66,46,BK_IRON);
    fg_arrow(c,x,y-12,12*way,0,FG_GREEN);
    for (int i=0;i<3;++i)
        fg_arrow(c,x+48*way,y+21+29*i+bob(g->tick/5),0,8,i?FG_YELLOW:FG_LIGHT);
    /* The lower dock enters the screen underneath a direction key. Keep
     * the headcount beside the three stage lamps through both drops. */
    fg_indicators(c,187,71,g->count,sj_total(w->done),FG_BLUE);
}

static void bk_bar_view(canvas_t c,int way,int y,unsigned count,unsigned on,bool active)
{
    int len=bk_bar(count);
    int x=way>0?0:SJ_SIZE-len, centre=x+len/2;
    uint16_t color=on>=count ? BK_GREEN : active ? BK_AMBER : BK_CYAN;
    mail_round(c,x,y-8,len,20,5,BK_DARK);
    mail_round(c,x+3,y-5,len-6,12,3,color);
    /* Fill inwards from the wall, leaving empty slots on the approach. */
    fg_weight_row(c,centre,y+31,count,on,color,way<0);
    if (active) {
        int lock=bk_x(way,len+21);
        mail_round(c,lock-17,y+18,34,26,6,BK_DARK);
        for (int k=-1;k<=1;k+=2) mail_rect(c,lock+k*5-2,y+24,5,14,BK_AMBER);
    }
}

static void bk_cutter(canvas_t c,const sj_game_t *g,int way,int y)
{
    int x=bk_x(way,BK_CUTTER), cy=y+BK_DEPTH;
    mail_rect(c,x-BK_RADIUS,y,BK_RADIUS*2,BK_DEPTH+BK_RADIUS+5,BK_DARK);
    for (int j=-1;j<=1;j+=2) {
        int rail=x+j*(BK_RADIUS+4);
        mail_rect(c,rail-4,y+2,8,BK_DEPTH+BK_RADIUS,BK_IRON);
        for (int n=0;n<5;++n)
            mail_line(c,rail-3,y+6+13*n,rail+3,y+12+13*n,2,BK_AMBER);
    }
    mail_dot(c,x,cy,BK_RADIUS,BK_STOP);
    /* The wheel rocks about its real axle. Its collision rim never moves. */
    unsigned turn=g->tick/2;
    if (g->works.tension) {
        turn=2*((g->works.tension/3)%2);
        for (int s=-1;s<=1;s+=2) {
            int u=x+s*(BK_RADIUS+10);
            mail_line(c,u,cy-6,u+7*s,cy-13-(int)turn*4,2,BK_SUN);
            mail_line(c,u,cy+6,u+8*s,cy+10+(int)turn*4,2,BK_AMBER);
        }
    }
    fg_wheel(c,x,cy,BK_RADIUS-2,turn,BK_SUN,BK_STOP,BK_DARK);
}

static void bk_shortage(canvas_t c,int way,int y,unsigned count,unsigned on,unsigned tick)
{
    /* Keep the sender yellow and the receiver blue during the warning.
     * Pulse just the empty weights; solid slots still mean real load. */
    bk_bar_view(c,way,y,count,on,way<0);
    int centre=bk_x(way,(bk_bar(count)+(way<0))/2);
    int first=centre-way*((int)count-1)*12;
    for (unsigned i=on;i<count;++i) {
        int slot=first+way*(int)i*24;
        fg_weight(c,slot,y+31,false,(tick/7)%2 ? BK_AMBER : BK_SUN);
    }
    fg_arrow(c,first+way*(int)on*24,y+59+bob(tick/4),0,-7,BK_SUN);
}

/* Slack runs out from the safe side towards the teeth. Show both live
 * weights below the feet so a shoulder stack cannot obscure a gap. */
static void bk_spring(canvas_t c,const sj_game_t *g,int nose,int step,int y,int dock)
{
    const sj_works_t *w=&g->works;
    int span=BK_SECOND-BK_NOSE-8;
    int left=span*(int)w->tension/BK_TENSION;
    int h=step+10, x=nose+4;
    uint16_t color=w->tension>BK_TENSION/3 ? BK_AMBER : BK_STOP;
    mail_rect(c,x,h-3,span,6,BK_WARM);
    if (left) mail_rect(c,x+span-left,h-3,left,6,color);
    mail_rect(c,x+span-left-1,h-6,3,12,BK_SUN);
    int sign=x+span/2;
    mail_dot(c,sign,h+26,15,BK_DARK);
    mail_dot(c,sign,h+26,12,color);
    mail_rect(c,sign-2,h+18,5,10,BK_DARK);
    mail_dot(c,sign,h+33,2,BK_DARK);
    unsigned a=bk_near_count(g), b=g->count-a;
    bk_shortage(c,w->direction,y,a,sj_total(w->near_bar),g->tick);
    /* A shut leaf cannot be rescued by a crew still on the wrong side. */
    unsigned across=0;
    for (unsigned i=0;i<g->count;++i)
        if (g->players[i].x<nose*SJ_SUB) ++across;
    if (w->stage==BK_RECEIVE || across>=b)
        bk_shortage(c,-w->direction,dock,b,sj_total(w->far_bar),g->tick);
    else bk_bar_view(c,-w->direction,dock,b,sj_total(w->far_bar),false);
    if (w->stage==BK_SEND)
        fg_arrow(c,sign,h+51+bob(g->tick/4),0,-6,BK_SUN);
}

/* The yellow brake pulls a striped leaf upright. The tip follows a
 * quarter circle about the deck hinge, with the cable tied to the tip. */
static void bk_drawbridge(canvas_t c,const sj_game_t *g,int edge,int dock,int y)
{
    const sj_works_t *w=&g->works;
    static const int arc[]={0,10,21,31,40,49,57,63,69,74,77,79,80};
    int k=(int)w->flap*12/BK_OPEN;
    int x=edge-8, h=dock+8;
    int u=x-arc[k], v=h-arc[12-k];
    unsigned required=bk_near_count(g);
    bool held=sj_total(w->near_bar)>=required, latched=w->stage==BK_RECEIVE;
    if (!latched) {
        int bar=SJ_SIZE-bk_bar(required)/2, top=dock-110;
        uint16_t wire=held ? BK_AMBER : FG_STEEL_LIT;
        int dx=(x+bar)/2, dy=top+14+(held?0:16);
        for (int j=0;j<2;++j) {
            int r=j?1:3;
            uint16_t ink=j ? wire : BK_DARK;
            mail_line(c,u,v,x,top,r,ink);
            mail_line(c,x,top,dx,dy,r,ink);
            mail_line(c,dx,dy,bar,top+28,r,ink);
            mail_rect(c,bar-r,top+28,2*r+1,y-top-28,ink);
        }
        fg_wheel(c,x,top,13,w->flap,BK_DARK,wire,BK_SUN);
        fg_wheel(c,bar,top+28,13,w->flap,BK_DARK,wire,BK_SUN);
    }
    mail_line(c,x,h,u,v,8,BK_DARK);
    if (w->flap==BK_OPEN) {
        mail_rect(c,u,h-6,x-u,12,latched?BK_GREEN:BK_CYAN);
        mail_rect(c,u,h-6,x-u,3,BK_SUN);
    } else {
        for (int n=0;n<5;++n) {
            int px=x+(u-x)*(n*4+2)/20, py=h+(v-h)*(n*4+2)/20;
            int a=(u-x)/20, b=(v-h)/20;
            mail_line(c,px+a-b,py+b+a,px-a+b,py-b-a,2,BK_AMBER);
        }
        mail_dot(c,u,v,6,BK_STOP);
    }
    mail_dot(c,x,h,11,BK_DARK);
    mail_dot(c,x,h,7,w->flap==BK_OPEN?BK_GREEN:BK_AMBER);
    mail_dot(c,x,h,3,BK_DARK);
    if (latched) {
        mail_round(c,x-10,h+17,20,17,4,BK_GREEN);
        mail_round(c,x-7,h+10,14,12,5,BK_GREEN);
        mail_rect(c,x-4,h+13,8,5,BK_DARK);
        mail_dot(c,x,h+25,3,BK_DARK);
    }
}

/* The two treads share a single brake. Show the supporting boots, not
 * the heads in a tower, and keep both prints visible below the feet. */
static void bk_treads(canvas_t c,const sj_game_t *g,int x,int step)
{
    const sj_works_t *w=&g->works;
    int width=BK_SECOND-BK_NOSE;
    bool left=false,right=false;
    for (unsigned i=0;i<g->count;++i) {
        const sj_player_t *p=&g->players[i];
        if (!(w->middle&(1u<<i)) || p->support>=0) continue;
        if (p->x<(x+width/2)*SJ_SUB) left=true;
        else right=true;
    }
    for (int j=0;j<2;++j) {
        int u=x+width*(1+2*j)/4;
        int tread=step+(j?(int)w->dip:0);
        bool on=j?right:left;
        uint16_t light=on?BK_GREEN:w->speed?BK_STOP:BK_SUN;
        mail_round(c,u-16,tread,33,46,4,BK_DARK);
        mail_round(c,u-14,tread+2,29,10,3,on?BK_GREEN:FG_STEEL_LIT);
        mail_rect(c,u-11,tread+2,23,3,light);
        mail_round(c,u-14,tread+15,29,27,5,on?FG_SEA:BK_IRON);
        for (int foot=-1;foot<=1;foot+=2) {
            int fx=u+foot*5, fy=tread+20+foot*2;
            mail_round(c,fx-3,fy,7,10,3,light);
            mail_round(c,fx-3,fy+12,7,4,1,light);
        }
    }
}

static void bk_belt(canvas_t c,const sj_game_t *g)
{
    const sj_works_t *w=&g->works;
    int y=w->y-g->factory.camera_y, way=w->direction;
    int step=y-bk_lip(w->stage), dock=y-bk_landing(w->stage)-w->travel;
    int shaft=bk_x(way,BK_SAFE);
    for (int j=0;j<2;++j) {
        int x=shaft+way*(16+j*151);
        mail_rect(c,x-4,0,8,dock+8,BK_DARK);
        for (int n=dock-13;n>0;n-=20) mail_rect(c,x-2,n,4,11,FG_STEEL_LIT);
    }
    int edge=bk_x(way,BK_NOSE);
    bk_deck(c,way,0,y,BK_STEP,FG_BLUE);
    bk_cutter(c,g,way,y);
    int run=BK_SECOND-BK_NOSE;
    int nose=edge-(way<0?run:0);
    if (w->stage==BK_SEND && !w->tension) {
        /* The front tread moves the counterweight under the rear one. */
        int rod=nose+run/2;
        mail_line(c,rod-16,step+46,rod,step+52,3,FG_STEEL);
        mail_line(c,rod,step+52,rod+16,step+46+(int)w->dip,3,FG_STEEL);
        mail_dot(c,rod,step+52,5,BK_AMBER);
        mail_dot(c,rod,step+52,2,BK_DARK);
    } else {
        mail_rect(c,nose,step,run,y-step+2,BK_DARK);
        bk_deck(c,way,BK_NOSE,step,run,w->tension?BK_AMBER:w->speed?BK_STOP:BK_GREEN);
        mail_rect(c,nose,step+7,run,18,BK_DARK);
    }
    if (!w->timer) {
        int spacer=BK_SAFE-BK_SECOND;
        mail_rect(c,shaft-(way>0?spacer:0),dock,spacer,16,FG_STEEL);
    }
    bk_deck(c,way,BK_SAFE,dock,SJ_SIZE-BK_SAFE,w->timer?BK_GREEN:BK_CYAN);

    int sign=w->speed?-way:way;
    int offset=w->speed?(int)(g->tick%12)-6:0;
    bool handoff=bk_middle(w->stage) && !w->timer;
    if (!w->tension && (!handoff || w->stage==BK_RECEIVE))
        fg_arrow(c,bk_x(way,BK_NOSE+run/2-offset),step+16,sign*6,0,w->speed?BK_STOP:BK_GREEN);
    if (step>dock && !w->timer) {
        int x=bk_x(way,BK_SECOND);
        mail_rect(c,x-(way<0?12:0),dock,12,step-dock+3,BK_DARK);
        if (handoff) {
            bk_drawbridge(c,g,x,dock,y);
            if (!w->tension && w->stage==BK_SEND) bk_treads(c,g,nose,step);
            if (w->flap==BK_OPEN) fg_arrow(c,x-18,step-8,-7,-8,BK_GREEN);
        } else fg_arrow(c,x-18*way,step+42,6*way,-7,BK_AMBER);
    }
    fg_arrow(c,bk_x(way,BK_LAUNCH+20),y+27,7*way,-8,BK_AMBER);
    if (w->timer) {
        for (int n=0;n<3;++n)
            fg_arrow(c,shaft+way*(42+n*51),dock+34,0,-9,BK_GREEN);
        /* The cage only closes after all boots have boarded. Its inside
         * edge is flush with the leftmost allowed passenger's shoulder. */
        int gate=bk_x(way,BK_SAFE-SJ_BODY/2)-4*way;
        mail_rect(c,gate-5,0,10,dock+5,BK_DARK);
        for (int k=dock-10;k>0;k-=16)
            mail_line(c,gate-3,k,gate+3,k+6,2,BK_AMBER);
        return;
    }
    unsigned guards=(unsigned)w->target, lit=sj_total(w->held);
    if (w->tension) {
        bk_spring(c,g,nose,step,y,dock);
    } else if (!(w->stage&1)) {
        bool release=handoff && w->middle;
        if (release && lit<guards) {
            /* The middle plate now carries the brake. Empty slots here
             * would tell the sender to step back and close the leaf. */
            int span=bk_bar(guards);
            mail_round(c,SJ_SIZE-span,y-3,span,15,4,BK_DARK);
            mail_round(c,SJ_SIZE-span+3,y,span-6,9,3,FG_STEEL_LIT);
            mail_rect(c,SJ_SIZE-span+5,y,span-10,3,BK_AMBER);
        } else bk_bar_view(c,way,y,guards,lit,true);
        if (release && lit>=guards) {
            int cue=bk_x(way,bk_bar(guards)+21);
            mail_rect(c,cue-10,y+23,21,16,BK_DARK);
            fg_arrow(c,cue+bob(g->tick/4),y+31,-8,0,BK_SUN);
        }
        bk_bar_view(c,-way,dock,g->count-guards,sj_total(w->done),false);
    } else {
        bk_bar_view(c,-way,dock,guards,lit,true);
        fg_indicators(c,shaft+way*93,dock+77,g->count,sj_total(w->done),BK_CYAN);
    }
    if (w->speed) {
        for (int n=0;n<6;++n) {
            int x=bk_x(way,BK_SECOND-(int)((g->tick*4+n*23)%(BK_SECOND-BK_CUTTER)));
            mail_rect(c,x-5,step-18-n*16,12,2,BK_STOP);
        }
    }
}

static void brake_view(canvas_t c,const sj_game_t *g)
{
    static const int route[][2]={
        {30,BK_START},{378,BK_START},{378,BK_MIDDLE},{78,BK_MIDDLE},{78,BK_BOTTOM},
        {390,740},{390,612},{80,502},{80,382},{390,248},{390,160},{60,160}
    };
    const sj_works_t *w=&g->works;
    bk_foundry(c,g);
    if (w->stage<BK_FIRST) bk_drop(c,g);
    else if (w->stage<BK_ROOF) bk_belt(c,g);
    else {
        int y=w->y-g->factory.camera_y;
        bk_deck(c,1,0,y,SJ_SIZE,FG_YELLOW);
        paint(c,ART_flagpole,48,y-114);
        paint(c,ART_flag0+(g->tick/10)%3,-4,y-105);
        mail_rect(c,BK_FINISH-3,y,6,21,FG_WHITE);
        fg_indicators(c,103,y+40,g->count,sj_total(g->ready),BK_AMBER);
        fg_arrow(c,246,y+34,-12,0,FG_GREEN);
    }
    fg_locator(c,g,BK_HEIGHT,route,(int)(sizeof(route)/sizeof(route[0])));
    mail_panel(c,112,14,76,36,BK_IRON);
    int count=w->stage/2;
    /* Three ascending rails count climbs, distinct from the round
     * headcount lamps for the descent. */
    for (int n=0;n<3;++n)
        mail_round(c,120+n*21,36-n*7,18,7,3,n<count?BK_GREEN:BK_RIM);
}
