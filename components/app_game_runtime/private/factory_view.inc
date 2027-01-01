// SPDX-License-Identifier: Apache-2.0
#include "../../app_game/include/factory.h"
#include "../../app_game/include/works.h"
#include <stdlib.h>

/* The camera and all silhouettes below share the native collision geometry.
 * The distant skyline and boiler house scroll more slowly than the gantry. */
#define FG_RGB(v) ((((v)>>8)&0xf800) | (((v)>>5)&0x07e0) | (((v)>>3)&31))
enum {
    FG_INK=FG_RGB(0x13283c), FG_DEEP=FG_RGB(0x18374a), FG_STEEL=FG_RGB(0x35576a),
    FG_STEEL_LIT=FG_RGB(0x638798), FG_YELLOW=FG_RGB(0xffc557), FG_LIGHT=FG_RGB(0xffedaa),
    FG_COPPER=FG_RGB(0xca6035), FG_ORANGE=FG_RGB(0xff8740), FG_GREEN=FG_RGB(0x66f4bd),
    FG_SEA=FG_RGB(0x178781), FG_BLUE=FG_RGB(0x5ecffc), FG_WHITE=FG_RGB(0xfffae0)
};

static void fg_wheel(canvas_t c, int x, int y, int r, unsigned turn,
                     uint16_t rim, uint16_t inside, uint16_t hub)
{
    if (x<-2*r || x>SJ_SIZE+2*r || y<-2*r || y>SJ_SIZE+2*r) return;
    static const int ring[32]={0,20,38,56,71,83,92,98,100,98,92,83,71,56,38,20,
                               0,-20,-38,-56,-71,-83,-92,-98,-100,-98,-92,-83,-71,-56,-38,-20};
    for (unsigned i=0; i<32; i+=4) {
        int dx=ring[(turn+i)%32], dy=ring[(turn+i+8)%32];
        mail_line(c,x+dx*r/134,y+dy*r/134,x+dx*r/101,y+dy*r/101,r/7,rim);
    }
    mail_dot(c,x,y,9*r/10,rim);
    mail_dot(c,x,y,2*r/3,inside);
    for (unsigned i=0; i<16; i+=8) {
        int dx=ring[(turn+i)%32]*r/142, dy=ring[(turn+i+8)%32]*r/142;
        mail_line(c,x-dx,y-dy,x+dx,y+dy,r/10,rim);
    }
    mail_dot(c,x,y,r/3,rim);
    mail_dot(c,x,y,r/6,hub);
}

static void fg_lamp(canvas_t c, int x, int y)
{
    mail_rect(c,x-2,y-60,5,56,FG_INK);
    mail_dot(c,x,y,21,FG_RGB(0x626454));
    mail_dot(c,x,y,15,FG_RGB(0xb28347));
    mail_dot(c,x,y,10,FG_YELLOW);
    mail_dot(c,x,y+1,6,FG_WHITE);
    mail_round(c,x-13,y-18,26,16,5,FG_INK);
    mail_round(c,x-21,y-8,42,7,3,FG_COPPER);
    mail_rect(c,x-17,y-3,34,3,FG_YELLOW);
}

static void fg_back(canvas_t c, const sj_game_t *g)
{
    const int u=g->camera/2, v=g->factory.camera_y;
    int skyline=260-v;
    mail_rect(c,0,0,SJ_SIZE,SJ_SIZE,FG_RGB(0x285064));
    if (skyline>0) {
        for (int j=0; j<skyline; ++j)
            mail_rect(c,0,j,SJ_SIZE,1,blend(FG_RGB(0xfde9ad),FG_RGB(0x81ddeb),(unsigned)(j*16/260)));
        mail_dot(c,349-u/2,95-v,33,FG_RGB(0xfff5c6));
        paint(c,ART_cloud,51-u/2,46-v);
        paint(c,ART_puff,302-u/2,112-v);
        for (int i=0;i<20;++i) {
            int x=i*46-u, y=skyline-28-i*41%52;
            mail_rect(c,x,y,48,skyline-y,FG_RGB(0x81b8b8));
            mail_rect(c,x+20,y-31,12,35,FG_RGB(0x81b8b8));
            mail_rect(c,x+17,y-33,18,6,FG_RGB(0x659ba3));
            for (int k=0;k<3;k++) mail_rect(c,x+4+14*k,y+6,8,13,FG_RGB(0xffe2a1));
        }
    }
    for (int j=0;j<3;j++) {
        int y=skyline+j*202;
        if (y+201<0 || y>SJ_SIZE) continue;
        for (int i=0;i<6;i++) {
            int x=190*i-u-38;
            if (x+190<0 || x>SJ_SIZE) continue;
            /* Glazed windows, broken up by iron mullions. */
            mail_round(c,x+12,y+18,146,170,32,FG_DEEP);
            mail_round(c,x+19,y+26,132,149,29,FG_RGB(0x428698));
            mail_rect(c,x+19,y+92,132,83,FG_RGB(0x397287));
            for (int k=0;k<3;k++) {
                mail_rect(c,x+46+36*k,y+26,6,149,FG_DEEP);
                mail_rect(c,x+19,y+55+k*44,132,6,FG_DEEP);
            }
            mail_rect(c,x+165,y,19,202,FG_DEEP);
            mail_rect(c,x+167,y,4,202,FG_RGB(0x457083));
            if ((i+j)%2==0) fg_wheel(c,x+91,y+112,58,g->tick/13,FG_RGB(0x2f596d),
                                    FG_RGB(0x3a7486),FG_RGB(0x72a09f));
        }
        mail_rect(c,0,y,SJ_SIZE,17,FG_DEEP);
        mail_rect(c,0,y,SJ_SIZE,4,FG_STEEL_LIT);
        mail_rect(c,0,y+12,SJ_SIZE,6,FG_INK);
        for (int i=0;i<5;i++) {
            int x=190*i-u+135;
            if (x>-30 && x<SJ_SIZE+30 && (i+j)%2==0) fg_lamp(c,x,y+65);
        }
    }
    int y=FG_BOTTOM-v;
    mail_rect(c,0,y-28,SJ_SIZE,170,FG_DEEP);
    mail_rect(c,0,y+18,SJ_SIZE,8,FG_INK);
    for (int i=0;i<17;++i) {
        int x=i*80-g->camera;
        mail_round(c,x+2,y+28,76,93,7,FG_INK);
        mail_round(c,x+5,y+31,70,86,5,FG_RGB(0x274358));
        for (int k=0;k<4;k++) mail_round(c,x+17,y+42+k*10,46,5,2,FG_DEEP);
    }
}

static void fg_arrow(canvas_t c, int x, int y, int dx, int dy, uint16_t color)
{
    mail_line(c,x-dx,y-dy,x+dx,y+dy,3,color);
    mail_line(c,x+dx,y+dy,x-dy,y+dx,3,color);
    mail_line(c,x+dx,y+dy,x+dy,y-dx,3,color);
}

static void fg_dock(canvas_t c, int x, int y)
{
    mail_round(c,x+30,y-149,188,165,13,FG_INK);
    mail_round(c,x+35,y-144,178,155,10,FG_STEEL_LIT);
    mail_rect(c,x+47,y-115,154,115,FG_DEEP);
    for (int i=0;i<6;++i) {
        mail_rect(c,x+50,y-111+19*i,148,16,FG_STEEL);
        mail_rect(c,x+50,y-111+19*i,148,3,FG_RGB(0x44687c));
    }
    mail_round(c,x+22,y-134,204,20,4,FG_INK);
    for (int i=0;i<8;++i) mail_line(c,x+34+i*25,y-120,x+42+i*25,y-129,4,FG_YELLOW);
    mail_panel(c,x+78,y-166,92,42,FG_YELLOW);
    /* A braced crate leaving the loading bay. */
    mail_round(c,x+92,y-158,26,26,4,FG_INK);
    mail_rect(c,x+96,y-154,18,18,FG_YELLOW);
    for (int d=-1;d<=1;d+=2)
        mail_line(c,x+96,y-145+d*9,x+113,y-145-d*9,2,FG_INK);
    fg_arrow(c,x+143,y-145,10,0,FG_INK);
}

/* A continuous sawtooth conveyor surface follows exactly the same pixel
 * samples as the feet. Its running lights are tied to crate displacement. */
static void fg_ramp_view(canvas_t c, const sj_game_t *g)
{
    int u=g->camera, v=g->factory.camera_y;
    for (int x=0; x<SJ_SIZE && x+u<FG_LOAD; x++) {
        int y=fg_ramp(x+u)-v;
        mail_rect(c,x,y,1,FG_BOTTOM-v-y+26,FG_INK);
        mail_rect(c,x,y+28,1,FG_BOTTOM-v-y,FG_DEEP);
        mail_rect(c,x,y,1,4,FG_LIGHT);
        mail_rect(c,x,y+4,1,5,FG_YELLOW);
        mail_rect(c,x,y+13,1,10,FG_STEEL);
    }
    for (int i=0;i<FG_LOAD;i+=28) {
        int x=i-u, y=fg_ramp(i)-v;
        if (x<-25 || x>SJ_SIZE+25) continue;
        mail_dot(c,x,y+18,6,FG_INK);
        mail_dot(c,x,y+18,3,FG_STEEL_LIT);
        if (i>FG_RAMP && i<FG_LANDING && ((i/28)%3)==0) {
            mail_round(c,x-18,y+36,36,36,8,FG_STEEL);
            fg_arrow(c,x,y+54,7,-5,FG_YELLOW);
        }
        if (i>FG_LANDING && i%84==0) {
            mail_rect(c,x,y+28,12,FG_BOTTOM-fg_ramp(i),FG_STEEL);
            mail_rect(c,x+3,y+28,3,FG_BOTTOM-fg_ramp(i),FG_STEEL_LIT);
        }
    }
    for (int i=0;i<FG_LOAD;i+=44) {
        int wx=i+g->factory.box_x%44;
        if (wx<FG_LOAD) mail_rect(c,wx-u,fg_ramp(wx)-v+5,6,3,FG_COPPER);
    }
    if (u<228) fg_dock(c,-u,FG_BOTTOM-v);
    int x=334-u, y=FG_BOTTOM-178-v;
    mail_rect(c,x-5,y+15,10,105,FG_INK);
    mail_panel(c,x-39,y-23,78,46,FG_SEA);
    fg_arrow(c,x-13,y,9,-6,FG_GREEN);
    fg_arrow(c,x+13,y,9,-6,FG_GREEN);
}

static void fg_platform(canvas_t c, int x, int y, int width, uint16_t color)
{
    if (y>SJ_SIZE || y<-40 || x>SJ_SIZE || x+width<0) return;
    mail_round(c,x,y,width,24,5,FG_INK);
    mail_round(c,x+3,y+2,width-6,12,3,color);
    mail_rect(c,x+6,y+2,width-12,3,FG_WHITE);
    for (int k=10;k<width-3;k+=20) mail_dot(c,x+k,y+18,2,FG_STEEL_LIT);
}

/* A rounded slot measures load, including riders on shoulders. An empty
 * outline carries the platform colour. Filled weights have a dark grip. */
static void fg_weight(canvas_t c,int x,int y,bool on,uint16_t color)
{
    mail_round(c,x-10,y-9,20,18,4,on?FG_GREEN:color);
    if (on) mail_round(c,x-6,y-2,12,4,2,FG_INK);
    else mail_round(c,x-7,y-6,14,12,2,FG_DEEP);
}

static void fg_weight_row(canvas_t c, int x, int y, unsigned n, unsigned lit, uint16_t color, bool reverse)
{
    int start=x-(int)(n-1)*12;
    mail_round(c,start-15,y-13,(int)n*24+6,26,7,FG_INK);
    for (unsigned i=0;i<n;++i)
        fg_weight(c,start+(int)(reverse?n-1-i:i)*24,y,i<lit,color);
}

/* Round lamps are reserved for the crew arriving at a destination. */
static void fg_indicators(canvas_t c, int x, int y, unsigned n, unsigned lit, uint16_t color)
{
    int start=x-(int)(n-1)*12;
    mail_round(c,start-15,y-14,(int)n*24+6,28,8,FG_INK);
    for (unsigned i=0;i<n;++i) {
        int u=start+(int)i*24;
        mail_dot(c,u,y,10,i<lit?FG_GREEN:color);
        if (i<lit) {
            mail_line(c,u-5,y,u-1,y+4,2,FG_INK);
            mail_line(c,u-1,y+4,u+5,y-3,2,FG_INK);
        } else mail_dot(c,u,y,7,FG_DEEP);
    }
}

/* The brim, number and coat match the workers on the floor. Outlined
 * hats are still on the approach. Filled hats report a position. */
static void fg_hat(canvas_t c,int x,int y,unsigned seat,bool filled)
{
    uint16_t coat=mail_coats[seat];
    mail_round(c,x-11,y-10,22,19,6,filled?coat:FG_STEEL_LIT);
    if (!filled) mail_round(c,x-9,y-8,18,16,4,FG_DEEP);
    mail_round(c,x-13,y+7,26,3,1,filled?coat:FG_STEEL_LIT);
    mail_label(c,6+seat,x,y-1,2,filled?FG_INK:FG_WHITE);
}

static unsigned fg_riders(const sj_game_t *g)
{
    unsigned mask=0;
    for (unsigned i=0;i<g->count;++i)
        if (sj_stacked_on_pad(g,i)) mask|=1u<<i;
    return mask;
}

/* Each lit shoe requires a separate grounded worker. Put stacked hats
 * beside the missing shoes, clear of the workers and their focus marker. */
static void fg_shoes(canvas_t c,int x,int y,unsigned count,unsigned pressed,
                     uint16_t color,unsigned riders)
{
    int width=24*(int)count;
    int extra=riders?26*(int)sj_total(riders)+22:0;
    bool left=x>SJ_SIZE/2;
    int panel=x-width/2-(left?extra:0);
    if (riders) {
        if (panel<5) panel=5;
        if (panel+width+extra>SJ_SIZE-5) panel=SJ_SIZE-5-width-extra;
    }
    mail_round(c,panel-3,y-14,width+extra+6,28,8,FG_INK);
    int start=panel+(left?extra:0)+12;
    if (riders) {
        int tag=panel+(left?0:width)+13;
        for (unsigned i=0;i<SJ_MAX;++i) if (riders&(1u<<i)) {
            fg_hat(c,tag,y,i,true);
            tag+=26;
        }
        int arrow=tag-3;
        mail_line(c,arrow,y-7,arrow,y+6,1,FG_LIGHT);
        for (int d=-1;d<=1;d+=2)
            mail_line(c,arrow,y+6,arrow+6*d,y,1,FG_LIGHT);
    }
    for (unsigned i=0;i<count;++i) {
        int foot=start+24*(int)i;
        bool down=(pressed&(1u<<i))!=0;
        int sole=y+(down?5:3);
        uint16_t ink=down?FG_GREEN:color;
        mail_round(c,foot-9,sole-15,12,16,3,ink);
        mail_round(c,foot-9,sole-8,19,9,3,ink);
        if (!down) {
            mail_rect(c,foot-6,sole-12,6,10,FG_DEEP);
            mail_rect(c,foot,sole-5,7,3,FG_DEEP);
        }
        mail_rect(c,foot-9,y+8,19,3,down?FG_GREEN:FG_STEEL_LIT);
    }
    if (sj_total(pressed)==count) mail_rect(c,start-9,y+8,width-5,3,FG_GREEN);
}

/* Inverse-map pixels to the box. Use the belt's integer sample locations
 * on the incline so the last row of ink touches the first row of belt. */
static void fg_crate(canvas_t c, const sj_game_t *g)
{
    fg_pose_t b=fg_crate_pose(&g->factory);
    int x=(b.x+SJ_SUB/2)/SJ_SUB-g->camera;
    int y=(b.y+SJ_SUB/2)/SJ_SUB-g->factory.camera_y;
    int extent=(b.run+b.rise)/SJ_SUB+1;
    int sample=b.rise?0:SJ_SUB/2;
    bool locked=g->factory.box_x==FG_SLOT;
    for (int j=y-extent;j<=y+extent;++j) {
        if (j<0 || j>=SJ_SIZE) continue;
        int dy=(j+g->factory.camera_y)*SJ_SUB+sample-b.y;
        for (int i=x-extent;i<=x+extent;++i) {
            if (i<0 || i>=SJ_SIZE) continue;
            int dx=(i+g->camera)*SJ_SUB+sample-b.x;
            int u=abs(dx*b.run-dy*b.rise)/(FG_HALF*SJ_SUB*SJ_SUB);
            int v=abs(dx*b.rise+dy*b.run)/(FG_HALF*SJ_SUB*SJ_SUB);
            if (u>=FG_HALF || v>=FG_HALF) continue;
            int a=u>FG_HALF-6?u-(FG_HALF-6):0, d=v>FG_HALF-6?v-(FG_HALF-6):0;
            if (a*a+d*d>30) continue;
            uint16_t color=FG_INK;
            if (u<FG_HALF-3 && v<FG_HALF-3) {
                color=u<18 && v<18 ? FG_COPPER : FG_YELLOW;
                if (abs(u-v)<=5 && u+v<=41) color=FG_LIGHT;
                if ((u-20)*(u-20)+(v-20)*(v-20)<=5) color=FG_STEEL;
            }
            c.data[j*c.pitch+i]=color;
        }
    }
    mail_dot(c,x,y,11,FG_INK);
    mail_dot(c,x,y,8,locked?FG_GREEN:FG_ORANGE);
    if (locked) {
        mail_line(c,x-4,y,x-1,y+3,1,FG_INK);
        mail_line(c,x-1,y+3,x+5,y-4,1,FG_INK);
    }
}

/* The white-hot upper rim is exactly the foot contact plane. Bubbles
 * move below it, never hiding the safe edge of a descending car. */
static void fg_furnace(canvas_t c,const sj_game_t *g)
{
    int x=FG_LOAD-g->camera, y=FG_LAVA-g->factory.camera_y;
    if (x>=SJ_SIZE || y>=SJ_SIZE) return;
    int width=FG_WIDTH-FG_LOAD;
    mail_rect(c,x,y-62,width,62,FG_RGB(0x332436));
    mail_rect(c,x,y-24,width,24,FG_RGB(0x662738));
    mail_rect(c,x,y-9,width,9,FG_RGB(0x9a332b));
    mail_rect(c,x,y,width,FG_HEIGHT-FG_LAVA,FG_RGB(0xdb3822));
    mail_rect(c,x,y,width,20,FG_RGB(0xff731e));
    mail_rect(c,x,y,width,7,FG_YELLOW);
    mail_rect(c,x,y,width,3,FG_LIGHT);
    for (int j=0;j<14;++j) {
        int t=(g->tick/2+j*17)%36, px=x+16+32*j;
        mail_dot(c,px,y+22+bob(t)/2,10,FG_RGB(0xff731e));
        mail_round(c,px-10,y+9+bob(t)/2,15,4,2,FG_YELLOW);
        mail_dot(c,px+9,y+47-t,4,t<25?FG_ORANGE:FG_LIGHT);
        mail_round(c,px-12,y+52+bob(t),18,5,2,FG_RGB(0xb22828));
    }
}

static void fg_elevators(canvas_t c, const sj_game_t *g)
{
    const sj_factory_t *f=&g->factory;
    int u=g->camera, v=f->camera_y, high=FG_HIGH-v, bottom=FG_BOTTOM-v;
    int lx=FG_LOAD-u, rx=FG_RIGHT-u, left=lx+FG_CAR_WIDTH/2, right=rx+(FG_PADS-FG_RIGHT)/2;
    int ly=fg_car_y(f)-v, ry=fg_right_y(f)-v, beam=high-131;
    if (lx>SJ_SIZE+40 || high>SJ_SIZE+150) return;
    fg_furnace(c,g);
    if (f->phase<SJ_HAUL) {
        mail_rect(c,left-4,beam,8,ly-beam,FG_INK);
        mail_rect(c,right-4,beam,8,ry-beam,FG_INK);
        mail_rect(c,left-1,beam,3,ly-beam,FG_STEEL_LIT);
        mail_rect(c,right-1,beam,3,ry-beam,FG_STEEL_LIT);
        mail_rect(c,left,beam-14,right-left,8,FG_INK);
        mail_rect(c,left,beam-12,right-left,3,FG_STEEL_LIT);
        fg_wheel(c,left,beam,22,g->tick/12,FG_INK,FG_STEEL_LIT,FG_YELLOW);
        fg_wheel(c,right,beam,22,g->tick/12,FG_INK,FG_STEEL_LIT,FG_YELLOW);
        if (f->box_x==FG_SLOT) {
            fg_weight_row(c,left,beam+40,g->count/2,sj_total(f->left),FG_ORANGE,false);
            fg_weight_row(c,right,beam+40,fg_pads(g),sj_total(f->right),FG_BLUE,false);
        }
        if (f->phase==SJ_LOAD && f->box_x==FG_SLOT && sj_total(f->right)<fg_pads(g))
            fg_arrow(c,right,high+53+bob(g->tick/4),0,13,FG_BLUE);
        if (f->phase==SJ_EXCHANGE) {
            fg_arrow(c,left-32,beam+76,0,12,FG_ORANGE);
            fg_arrow(c,right+32,beam+76,0,-12,FG_BLUE);
        }
    } else {
        for (int i=-1;i<=1;i+=2) {
            int x=left+i*23;
            mail_line(c,x,bottom,x+FG_TRAVEL,high,6,FG_INK);
            mail_line(c,x,bottom,x+FG_TRAVEL,high,3,FG_STEEL_LIT);
        }
        for (int j=0;j<8;++j) {
            int x=left+j*FG_TRAVEL/8, y=bottom-j*FG_RISE/8;
            mail_line(c,x-21,y,x+21,y,2,FG_STEEL);
        }
        if (f->phase==SJ_HAUL) fg_arrow(c,left+109,high+56,7,-11,FG_GREEN);
    }
    if (f->phase<=SJ_EXCHANGE) {
        mail_rect(c,FG_PADS-u,high,FG_WIDTH-FG_PADS,FG_RISE,FG_DEEP);
        for (int j=0;j<6;++j) {
            mail_rect(c,FG_PADS-u,high+26*j,10,23,FG_STEEL);
            mail_rect(c,FG_PADS-u+2,high+26*j,4,23,FG_STEEL_LIT);
        }
    }
    fg_platform(c,FG_PADS-u,high,FG_WIDTH-FG_PADS,FG_YELLOW);
    for (unsigned i=0; i<fg_pads(g); ++i) {
        int x=FG_PAD_LAST-u-(int)i*SJ_BODY;
        bool on=(f->buttons&(1u<<i)) || f->phase==SJ_ROOF;
        mail_round(c,x-15,high-(on?3:9),30,on?10:16,4,FG_INK);
        mail_round(c,x-12,high-(on?1:7),24,on?6:12,3,on?FG_GREEN:FG_YELLOW);
        mail_dot(c,x,high+12,5,FG_INK);
        mail_dot(c,x,high+12,3,on?FG_GREEN:FG_COPPER);
    }
    if (f->phase==SJ_HAUL) {
        /* Slot zero is the rightmost button. Match empty shoes to the
         * raised buttons, even when the middle worker steps off. */
        unsigned n=fg_pads(g), pressed=0;
        for (unsigned i=0;i<n;++i)
            if (f->buttons&(1u<<i)) pressed|=1u<<(n-i-1);
        int center=FG_PAD_LAST-u-((int)n-1)*SJ_BODY/2;
        fg_shoes(c,center,high+42,n,pressed,FG_YELLOW,fg_riders(g));
    }
    fg_platform(c,rx,ry,FG_PADS-FG_RIGHT,FG_BLUE);
    if (fg_return_spring(g)) {
        /* A green spring and a matching arrow point back over the crate. */
        int y=ry-96+bob(g->tick/4);
        mail_round(c,rx-14,y-20,40,40,8,FG_INK);
        fg_arrow(c,rx+6,y,-10,-11,FG_GREEN);
        for (int x=rx+7;x<FG_PADS-u-16;x+=20) {
            mail_line(c,x,ry+20,x+10,ry+7,2,FG_GREEN);
            mail_line(c,x+10,ry+7,x+20,ry+20,2,FG_GREEN);
        }
    }
    if (f->phase<=SJ_EXCHANGE) {
        fg_platform(c,lx,ly,FG_END-FG_LOAD,FG_ORANGE);
        for (int i=0;i<7;i++) mail_line(c,lx+11+i*23,ly+12,lx+17+i*23,ly+5,2,FG_INK);
    } else {
        fg_platform(c,fg_car_x(f)-u,ly,FG_CAR_WIDTH,FG_GREEN);
    }
}

static void fg_stairs(canvas_t c, const sj_game_t *g)
{
    int u=g->camera, v=g->factory.camera_y;
    if (g->factory.phase!=SJ_ROOF) return;
    fg_platform(c,FG_LOAD-u,FG_HIGH-v,FG_FIRST-FG_LOAD,FG_YELLOW);
    for (int i=0;i<FG_STEPS;i++) {
        int end=FG_FIRST-i*FG_TREAD-u, y=FG_HIGH-(i+1)*FG_HEIGHT_STEP-v;
        int w=i==FG_STEPS-1?FG_EXIT:FG_TREAD, x=end-w;
        if (end<0 || x>SJ_SIZE || y>SJ_SIZE) continue;
        int mid=end-FG_TREAD/2;
        mail_line(c,mid-44,y+16,mid,y+55,5,FG_INK);
        mail_line(c,mid+44,y+16,mid,y+55,5,FG_INK);
        mail_line(c,mid-44,y+16,mid,y+55,2,FG_STEEL_LIT);
        mail_line(c,mid+44,y+16,mid,y+55,2,FG_STEEL_LIT);
        fg_wheel(c,mid,y+44,16,g->tick/12,FG_INK,FG_STEEL,FG_YELLOW);
        fg_platform(c,x,y,w,FG_GREEN);
        if (i%2==0) {
            mail_round(c,mid-27,y-102,54,40,8,FG_INK);
            fg_arrow(c,mid,y-82,-10,-7,FG_YELLOW);
        }
    }
    int x=52-u, y=FG_TOP-v;
    paint(c,ART_flagpole,x+39,y-114);
    paint(c,ART_flag0+(g->tick/10)%3,x-13,y-105);
    paint(c,ART_star,x+88,y-100+bob(g->tick/4));
    fg_indicators(c,x+65,y+43,g->count,sj_total(g->ready),FG_YELLOW);
}

/* Draw the selected hat last so it cannot disappear inside a group.
 * A teammate separated from their nearest neighbour by over a third of
 * the screen gets a larger pin with a light rim. */
static void fg_map_people(canvas_t c,const sj_game_t *g,int x,int y,int scale)
{
    for (unsigned pass=g->count+1;pass-- > 0;) {
        if (pass && pass-1==g->active) continue;
        unsigned i=pass?pass-1:g->active;
        const sj_player_t *p=&g->players[i];
        int px=x+p->x/SJ_SUB/scale, py=y+(p->y/SJ_SUB-SJ_HAT/2)/scale;
        bool alone=true;
        for (unsigned j=0;j<g->count && alone;++j) {
            if (j==i) continue;
            int dx=(p->x-g->players[j].x)/SJ_SUB, dy=(p->y-g->players[j].y)/SJ_SUB;
            alone=dx*dx+dy*dy>SJ_SIZE*SJ_SIZE/9;
        }
        bool focus=i==g->active;
        if (focus || alone) {
            mail_dot(c,px,py,focus?9:8,FG_INK);
            mail_dot(c,px,py,focus?8:7,focus?FG_YELLOW:FG_WHITE);
        }
        int radius=focus || alone ? 4 : 3;
        mail_dot(c,px,py,radius+1,FG_INK);
        mail_dot(c,px,py,radius,mail_coats[i]);
    }
}

static void fg_map(canvas_t c, const sj_game_t *g)
{
    enum { SCALE=15, X=286, Y=18, W=SJ_SIZE/SCALE };
    mail_panel(c,X-8,Y-8,95,80,FG_DEEP);
    int low=Y+FG_BOTTOM/SCALE, high=Y+FG_HIGH/SCALE, roof=Y+FG_TOP/SCALE;
    int shade=g->factory.phase==SJ_ROOF ? FG_GREEN : FG_STEEL_LIT;
    mail_line(c,X+3,low,X+FG_RAMP/SCALE,low,1,FG_YELLOW);
    mail_line(c,X+FG_RAMP/SCALE,low,X+FG_LANDING/SCALE,high,1,FG_YELLOW);
    mail_line(c,X+FG_LANDING/SCALE,high,X+FG_LOAD/SCALE,high,1,FG_YELLOW);
    mail_line(c,X+FG_LOAD/SCALE,high,X+FG_LOAD/SCALE,low,1,FG_ORANGE);
    mail_line(c,X+FG_LOAD/SCALE,low,X+FG_RIGHT/SCALE,high,1,FG_GREEN);
    mail_line(c,X+FG_RIGHT/SCALE,low,X+FG_RIGHT/SCALE,high,1,FG_BLUE);
    mail_line(c,X+FG_FIRST/SCALE,high,X+FG_WIDTH/SCALE-2,high,1,FG_BLUE);
    for (int i=0;i<FG_STEPS;i++) {
        int x=X+(FG_FIRST-i*FG_TREAD)/SCALE, y=Y+(FG_HIGH-i*FG_HEIGHT_STEP)/SCALE;
        mail_rect(c,x-2,y-5,2,6,shade);
        mail_rect(c,x-8,y-6,8,2,shade);
    }
    mail_rect(c,X+4,roof,12,2,shade);
    mail_rect(c,X+7,roof-10,2,10,FG_WHITE);
    mail_rect(c,X+9,roof-10,7,5,FG_YELLOW);
    int x=X+g->camera/SCALE, y=Y+g->factory.camera_y/SCALE;
    mail_rect(c,x,y,W,2,FG_WHITE);
    mail_rect(c,x,y+W-2,W,2,FG_WHITE);
    mail_rect(c,x,y,2,W,FG_WHITE);
    mail_rect(c,x+W-2,y,2,W,FG_WHITE);
    fg_map_people(c,g,X,Y,SCALE);
}

/* Inverse sample the native RLE sprites in one shared local frame. Body,
 * helmet, number, eyes and boots all undergo exactly the same rotation. */
static void fg_sprite(canvas_t c, fg_pose_t pose, unsigned id, int x, int y)
{
    if (!pose.rise) {
        paint(c,id,pose.x/SJ_SUB+x,pose.y/SJ_SUB+y);
        return;
    }
    enum { ROWS=56, SCALE=FG_AXIS*SJ_SUB };
    const sprite_t *s=&sprites[id];
    if (s->h>ROWS) return;
    uint16_t offsets[ROWS];
    const uint16_t *data=runs+s->offset, *row=data;
    for (int j=0;j<s->h;++j) {
        offsets[j]=(uint16_t)(row-data);
        for (int i=0;i<s->w;row+=2) i+=*row&4095;
    }
    int cs=pose.run, sn=pose.rise;
    int left=pose.x/SJ_SUB+(x*cs+y*sn)/FG_AXIS-2;
    int top=pose.y/SJ_SUB+(y*cs-(x+s->w)*sn)/FG_AXIS-2;
    int right=left+(s->w*cs+s->h*sn)/FG_AXIS+5;
    int bottom=top+(s->h*cs+s->w*sn)/FG_AXIS+5;
    if (left<0) left=0;
    if (top<0) top=0;
    int dx=left*SJ_SUB+SJ_SUB/2-pose.x;
    for (int j=top;j<bottom && j<SJ_SIZE;++j) {
        int dy=j*SJ_SUB+SJ_SUB/2-pose.y;
        int u=dx*cs-dy*sn-x*SCALE, v=dx*sn+dy*cs-y*SCALE;
        for (int i=left;i<right && i<SJ_SIZE;++i,u+=cs*SJ_SUB,v+=sn*SJ_SUB) {
            if (u<0 || v<0 || u>=s->w*SCALE || v>=s->h*SCALE) continue;
            const uint16_t *run=data+offsets[v/SCALE];
            int col=u/SCALE;
            while (col>=(*run&4095)) { col-=*run&4095; run+=2; }
            unsigned a=*run>>12;
            uint16_t *pixel=c.data+j*c.pitch+i;
            if (a) *pixel=a==15 ? run[1] : blend(run[1],*pixel,a);
        }
    }
}

static bool fg_worker(canvas_t c, const sj_game_t *g, unsigned seat, fg_force_t force)
{
    const sj_player_t *p=&g->players[seat];
    fg_pose_t pose=g->level==SJ_FACTORY ? fg_worker_pose(&g->factory,p) :
                   (fg_pose_t){p->x,p->y-FG_TORSO*SJ_SUB,FG_AXIS,0};
    int dir=(force.pushers&(1u<<seat))?1:(force.opposing&(1u<<seat))?-1:0;
    if (!pose.rise && !dir) return false;
    pose.x-=g->camera*SJ_SUB;
    pose.y-=g->factory.camera_y*SJ_SUB;
    int stride=p->vx && !p->still ? bob(g->tick/3+seat*2) : 0;
    fg_sprite(c,pose,ART_foot,-15,FG_TORSO-10-(stride>0?stride:0));
    fg_sprite(c,pose,ART_foot,2,FG_TORSO-10+(stride<0?stride:0));
    fg_sprite(c,pose,ART_hero0_0+3*seat,-25,FG_TORSO-54);
    if ((g->tick+31*seat)%201<6) fg_sprite(c,pose,ART_blink,-9,FG_TORSO-24);
    else fg_sprite(c,pose,ART_eyes,-8+p->face,FG_TORSO-25);
    if (dir) {
        int dx=dir*FG_HAND, dy=FG_TORSO-15;
        int hand=pose.x/SJ_SUB+(dx*pose.run+dy*pose.rise)/FG_AXIS;
        int grip=pose.y/SJ_SUB+(dy*pose.run-dx*pose.rise)/FG_AXIS;
        mail_dot(c,hand,grip,4,PO_INK);
        mail_dot(c,hand,grip,2,dir<0?FG_ORANGE:mail_coats[seat]);
    }
    return true;
}

static void fg_force(canvas_t c, const sj_game_t *g, fg_force_t force,int needed,int x,int y)
{
    if (!needed) return;
    int count=fg_net(force);
    int warning=(force.opposing ? 44 : 0)+(g->factory.slip_ticks ? 25 : 0);
    int w=74+needed*13+warning, left=x-16, top=y-40;
    if (left+w>SJ_SIZE-6) left=SJ_SIZE-6-w;
    /* A rider or someone jumping over the load needs room for their hat. */
    for (unsigned i=0;i<g->count;++i) {
        const sj_player_t *p=&g->players[i];
        int px=p->x/SJ_SUB-g->camera, py=p->y/SJ_SUB-g->factory.camera_y;
        if (px>left-21 && px<left+w+36 && py-124<top)
            top=py-124;
    }
    if (top<4) top=4;
    uint16_t lit=count>=needed?FG_GREEN:FG_YELLOW;
    mail_round(c,left,top,w,33,9,FG_INK);
    mail_round(c,left+2,top+2,w-4,29,7,FG_DEEP);
    int cy=top+16;
    for (int i=0;i<needed;++i) {
        int cx=left+12+13*i;
        for (int d=-1;d<=1;d+=2)
            mail_line(c,cx-3,cy+d*6,cx+3,cy,2,i<count?lit:FG_STEEL_LIT);
    }
    int end=left+w-warning;
    if (warning) mail_rect(c,end,cy-8,1,17,FG_STEEL_LIT);
    if (force.opposing) {
        mail_rect(c,end+6,cy-1,16,3,FG_ORANGE);
        mail_line(c,end+6,cy,end+12,cy-6,1,FG_ORANGE);
        mail_line(c,end+6,cy,end+12,cy+6,1,FG_ORANGE);
        mail_label(c,5+sj_total(force.opposing),end+32,cy,3,FG_ORANGE);
    }
    if (g->factory.slip_ticks) {
        int bounce=g->factory.speed_pct<0 ? bob(g->tick/3)/2 : 0;
        fg_arrow(c,left+w-13,cy+bounce,0,6,FG_ORANGE);
    }
    if (count<0) mail_rect(c,end-64,cy-1,7,3,FG_ORANGE);
    if (count) mail_label(c,5+abs(count),end-46,cy,3,lit);
    else {
        mail_round(c,end-53,cy-10,15,21,5,lit);
        mail_round(c,end-50,cy-7,9,15,3,FG_DEEP);
    }
    mail_line(c,end-35,cy+9,end-27,cy-9,1,FG_STEEL_LIT);
    mail_label(c,5+needed,end-14,cy,3,FG_WHITE);
}

static void factory_view(canvas_t c, const sj_game_t *g, fg_force_t force)
{
    const sj_factory_t *f=&g->factory;
    fg_back(c,g);
    fg_ramp_view(c,g);
    fg_elevators(c,g);
    if (f->phase<=SJ_EXCHANGE) fg_crate(c,g);
    if (fg_required(g)) {
        fg_pose_t b=fg_crate_pose(f);
        fg_force(c,g,force,(int)fg_required(g),b.x/SJ_SUB-g->camera,
                 (b.y-b.run-b.rise)/SJ_SUB-f->camera_y);
    }
    fg_stairs(c,g);
    fg_map(c,g);
}
#undef FG_RGB
