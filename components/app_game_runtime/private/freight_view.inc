// SPDX-License-Identifier: Apache-2.0
#include "../../app_game/include/freight.h"

#define FR_RGB(v) ((((v)>>8)&0xf800)|(((v)>>5)&0x07e0)|(((v)>>3)&31))
enum {
    FR_NIGHT=FR_RGB(0x272236), FR_SMOKE=FR_RGB(0x42344b), FR_BRICK=FR_RGB(0x63404a),
    FR_RUST=FR_RGB(0x965148), FR_TUBE=FR_RGB(0xc57046), FR_MELON=FR_RGB(0xff9271),
    FR_SKY=FR_RGB(0x7588cd), FR_WINDOW=FR_RGB(0xf9c080), FR_MAUVE=FR_RGB(0xb57087),
    FR_LEMON=FR_RGB(0xffdd75), FR_PLUM=FR_RGB(0x785175), FR_CITY=FR_RGB(0x484565),
    FR_HOT=FR_RGB(0xff5149), FR_TEETH_INK=FR_RGB(0x7c1b32)
};
#undef FR_RGB

/* Chimneys move slowly across the rising sun. In the lower chamber the
 * same parallax moves the pipes behind the cage and its counterweight. */
static void fr_sky(canvas_t c,const sj_game_t *g)
{
    int v=g->factory.camera_y, u=g->camera/3;
    int horizon=FR_HIGH-v, sun=454-u;
    if (horizon<=0) return;
    for (int j=0;j<horizon;++j) {
        int t=(j+v)*32/FR_HIGH;
        uint16_t col=t<16 ? blend(FR_MELON,FR_SKY,(unsigned)t) :
                            blend(FR_WINDOW,FR_MELON,(unsigned)(t-16));
        mail_rect(c,0,j,SJ_SIZE,1,col);
    }
    mail_dot(c,sun,221-v,53,FR_LEMON);
    mail_dot(c,sun,221-v,44,FG_LIGHT);
    paint(c,ART_cloud,234-u/2,166-v);
    paint(c,ART_puff,553-u/2,204-v);
    for (int i=0;i<24;++i) {
        int x=41*i-u, y=horizon-46-((i*38+85)%97);
        mail_rect(c,x,y,47,horizon-y,FR_MAUVE);
        mail_rect(c,x+4,y-9,30,10,FR_MAUVE);
        if (i%3==0) mail_rect(c,x+6,y-41,13,34,FR_MAUVE);
        for (int k=0;k<3;++k) mail_rect(c,x+5+k*11,y+8,6,10,FR_WINDOW);
    }
    for (int i=0;i<12;++i) {
        int x=i*87-g->camera/2, y=horizon-48-i*31%40;
        mail_rect(c,x,y,90,horizon-y,FR_CITY);
        if (i%2==1) {
            mail_rect(c,x+53,y-66,24,67,FR_PLUM);
            mail_rect(c,x+48,y-71,34,9,FR_CITY);
            mail_rect(c,x+53,y-52,24,10,FR_MAUVE);
        }
        for (int j=0;j<4;++j)
            mail_rect(c,x+3+j*18,y+9,10,16,(i+j)%2 ? FR_PLUM : FR_WINDOW);
    }
}

static void fr_boiler(canvas_t c,int x,int y,unsigned tick)
{
    mail_panel(c,x-72,y-130,144,157,FR_RUST);
    mail_panel(c,x-65,y-106,130,132,FR_BRICK);
    mail_round(c,x-47,y-86,94,99,16,FR_NIGHT);
    mail_round(c,x-42,y-81,84,92,14,FG_COPPER);
    for (int k=-2;k<=2;++k) {
        int h=15+2*bob(tick/5+3*k);
        mail_round(c,x+16*k-7,y-39-h,15,65,7,FG_ORANGE);
        mail_round(c,x+16*k-5,y-32-h/2,11,49,5,FG_YELLOW);
        mail_rect(c,x+16*k-3,y-84,5,89,FR_BRICK);
    }
    mail_rect(c,x-47,y-64,94,6,FR_BRICK);
    mail_dot(c,x,y-118,21,FR_NIGHT);
    mail_dot(c,x,y-118,16,FR_WINDOW);
    mail_line(c,x,y-118,x+4+bob(tick/6),y-128,2,FR_RUST);
    mail_dot(c,x,y-118,4,FG_INK);
}

static void fr_interior(canvas_t c,const sj_game_t *g)
{
    int u=g->camera/2,v=g->factory.camera_y,roof=FR_HIGH-v;
    mail_rect(c,0,0,SJ_SIZE,SJ_SIZE,FR_NIGHT);
    fr_sky(c,g);
    for (int i=0;i<10;++i) {
        int x=126*i-u;
        if (x<-125 || x>SJ_SIZE) continue;
        mail_rect(c,x,roof,121,FR_HEIGHT-FR_HIGH,FR_SMOKE);
        for (int k=0;k<2;++k) {
            int y=roof+24+k*247;
            mail_round(c,x+12,y,92,210,22,FR_BRICK);
            mail_round(c,x+18,y+7,80,198,20,FR_NIGHT);
            for (int j=0;j<3;++j) mail_rect(c,x+24+24*j,y+20,20,170,FR_SMOKE);
            if ((i+k)%2) fg_wheel(c,x+57,y+101,37,g->tick/11,FR_BRICK,FR_SMOKE,FR_RUST);
        }
        mail_rect(c,x+111,roof,17,FR_HEIGHT-FR_HIGH,FR_NIGHT);
        mail_rect(c,x+114,roof,11,FR_HEIGHT-FR_HIGH,FR_RUST);
        mail_rect(c,x+116,roof,3,FR_HEIGHT-FR_HIGH,FR_TUBE);
        for (int k=0;k<6;++k) mail_round(c,x+108,roof+42+103*k,23,10,3,FR_BRICK);
    }
    for (int i=0;i<2;++i) {
        int y=roof+i*225;
        mail_rect(c,0,y,SJ_SIZE,22,FR_NIGHT);
        mail_rect(c,0,y+4,SJ_SIZE,8,FR_RUST);
        mail_rect(c,0,y+5,SJ_SIZE,2,FR_TUBE);
    }
    if (g->works.stage<=FR_ENGINE) {
        for (int i=0;i<5;++i) fr_boiler(c,96+215*i-u,FR_LOW-v,g->tick+i*21);
    }
}

static void fr_wall(canvas_t c,int x,int y,int height)
{
    mail_round(c,x-7,y-height,14,height+9,5,FG_INK);
    mail_rect(c,x-4,y-height+5,8,height-6,FR_RUST);
    for (int k=9;k<height-8;k+=20) mail_rect(c,x-4,y-height+k,8,9,FG_YELLOW);
    mail_dot(c,x,y-height,9,FG_INK);
    mail_dot(c,x,y-height,5,FG_ORANGE);
}

static void fr_deck(canvas_t c,int x,int y,int width,uint16_t color)
{
    fg_platform(c,x,y,width,color);
    mail_rect(c,x+5,y+23,width-10,10,FG_INK);
    for (int i=12;i<width-15;i+=21)
        mail_line(c,x+i,y+24,x+i+5,y+29,2,color);
}

/* Only exposed red wheels have a hot rim. Grey pulleys are behind the
 * shaft. The outline is the exact circle used for body collision. */
static void fr_roller(canvas_t c,int x,int y,int radius,unsigned tick)
{
    if (x+radius<0 || x-radius>=SJ_SIZE || y+radius<0 || y-radius>=SJ_SIZE) return;
    mail_dot(c,x,y,radius,FR_HOT);
    mail_dot(c,x,y,radius-2,FR_TEETH_INK);
    fg_wheel(c,x,y,radius-3,tick,FR_HOT,FR_TEETH_INK,FR_LEMON);
}

static void fr_pit(canvas_t c,const sj_game_t *g)
{
    unsigned stage=g->works.stage;
    if (stage==FR_LOAD || (stage==FR_ENGINE && !g->works.travel)) return;
    int y=fr_pit_height(stage)-g->factory.camera_y, start=fr_pit_start(stage)-g->camera;
    int count=fr_pit_count(stage);
    mail_rect(c,start-FR_PIT_R,y,2*count*FR_PIT_R,FR_PIT_R+15,FR_TEETH_INK);
    for (int i=0;i<count;++i)
        fr_roller(c,start+2*i*FR_PIT_R,y,FR_PIT_R,(i&1)?g->tick/2:31-(g->tick/2)%32);
}

/* Match the contact gauge in the loading bay. The downward arrow
 * identifies the chute even while the load is still approaching. */
static void fr_loader(canvas_t c,const sj_game_t *g)
{
    int u=g->camera,v=g->factory.camera_y;
    const sj_works_t *w=&g->works;
    int left=FR_BAY-u, right=FR_END-u+15, slot=FR_SLOT-u;
    int low=FR_LOW-v, y=low-w->travel, cx=w->x-u, cy=w->y-v;
    if (!w->travel) fg_platform(c,-u,low,FR_BAY,FG_STEEL_LIT);
    for (int i=0;i<2;++i) {
        int x=i ? right : left;
        mail_rect(c,x-6,FR_MID-v,12,FR_ENGINE_RISE,FR_NIGHT);
        mail_rect(c,x-2,FR_MID-v,4,FR_ENGINE_RISE,FG_STEEL_LIT);
        fg_wheel(c,x,FR_MID-v,25,g->tick/6,FG_INK,FG_STEEL,FG_ORANGE);
    }
    if (!w->travel) {
        mail_round(c,slot-37,low-77,74,145,9,FG_INK);
        mail_round(c,slot-31,low-69,62,133,7,FR_RUST);
        fg_arrow(c,slot,low-40+bob(g->tick/3),0,11,FG_LIGHT);
    }
    if (cy<low+FR_CRATE) {
        mail_round(c,cx-27,cy-54,FR_CRATE,FR_CRATE,6,FG_INK);
        mail_round(c,cx-24,cy-51,48,48,4,FG_YELLOW);
        mail_rect(c,cx-18,cy-45,36,36,FG_COPPER);
        for (int sign=-1;sign<=1;sign+=2)
            mail_line(c,cx-18,cy-27-sign*18,cx+18,cy-27+sign*18,3,FG_LIGHT);
        mail_dot(c,cx,cy-27,10,FG_INK);
        mail_dot(c,cx,cy-27,7,w->stage==FR_LOAD ? FG_ORANGE : FG_GREEN);
    }
    fr_deck(c,left,y,right-left,FG_ORANGE);
    fr_wall(c,right,y,94);
    if (w->stage==FR_LOAD) {
        fg_force(c,g,(fg_force_t){w->held,w->done},(int)g->count/2,cx,cy-FR_CRATE);
    } else {
        /* The platform fascia is under the jump key at the lower stop. */
        fg_indicators(c,187,32,g->count,sj_total(w->done),FG_ORANGE);
        fg_arrow(c,slot-169,y-97+bob(g->tick/5),0,-10,FG_YELLOW);
    }
}

/* Hats point back to the landing, squares count the load including
 * shoulder riders. They share one line on the moving fascia so even the
 * lowest stop stays above the thumb. Extra waiting hats extend right,
 * away from the gear on the left. */
static void fr_manifest(canvas_t c,const sj_game_t *g,int center,int car,unsigned seats)
{
    unsigned waiting=fr_waiting(g);
    unsigned aboard=sj_total(g->works.done);
    int count=(int)sj_total(waiting);
    int width=24*(int)seats+8+(waiting?20+25*count:0);
    int x=center-width/2, y=car+13;
    if (x<center-87) x=center-87;
    if (x+width>SJ_SIZE-4) x=SJ_SIZE-width-4;
    /* Leave the whole row on the car fascia, above the room sign. */
    if (y>393) y=393;
    mail_round(c,x,y-11,width,23,5,FG_INK);
    mail_rect(c,center-85,car,170,3,FG_BLUE);
    if (waiting) {
        int dy=g->works.travel>FR_MID-FR_LEDGE?5:0;
        mail_line(c,x+17,y-dy,x+5,y+dy,2,FG_YELLOW);
        mail_line(c,x+5,y+dy,x+11-dy,y-6+dy,2,FG_YELLOW);
        mail_line(c,x+5,y+dy,x+11+dy,y+6,2,FG_YELLOW);
        x+=20;
        for (unsigned i=0;i<g->count;++i) if (waiting&(1u<<i)) {
            fg_hat(c,x+13,y,i,true);
            x+=25;
        }
    }
    for (unsigned i=0;i<seats;++i,x+=24)
        fg_weight(c,x+16,y,i<aboard,FG_BLUE);
}

/* Both deck leaves rotate down from their outside pivots. Keep the
 * blue tread on each leaf so a release can't look like a missing rider. */
static void fr_open_floor(canvas_t c,int left,int right,int car)
{
    for (int dir=-1;dir<=1;dir+=2) {
        int x=dir>0?left+6:right-6;
        int tip=x+dir*32;
        mail_line(c,x,car,tip,car+65,10,FG_INK);
        mail_line(c,x,car,tip,car+65,7,FR_HOT);
        mail_line(c,x+dir*4,car,tip+dir*4,car+62,2,FG_BLUE);
        for (int k=1;k<=4;++k)
            mail_line(c,x+dir*(6*k-5),car+12*k,x+dir*(6*k+1),car+12*k+4,1,FG_INK);
        mail_dot(c,x,car,12,FG_INK);
        mail_dot(c,x,car,9,FR_LEMON);
        mail_dot(c,x,car,5,FR_RUST);
        mail_line(c,x,car-2,x+dir*2,car+2,1,FG_LIGHT);
    }
    fg_arrow(c,(left+right)/2,car+35,0,10,FR_HOT);
}

static void fr_lift(canvas_t c,const sj_game_t *g)
{
    const sj_works_t *w=&g->works;
    int u=g->camera,v=g->factory.camera_y;
    int left=FR_GUARD-u-15, gear=FR_GEAR-u, right=FR_EXIT-u;
    int y=FR_MID-v, top=FR_HIGH-v, car=y-w->travel;
    int pad=FR_LEDGE-v, gate=FR_GATE-u+15, center=(gear+right)/2;
    bool back=w->stage>=FR_RETURN;
    unsigned guards=g->count/2, passengers=g->count-guards;
    bool power=sj_total(w->held)>=(back ? passengers : guards);
    for (int i=0;i<2;++i) {
        int x=i ? right-8 : gear+8;
        mail_rect(c,x-5,top-59,10,y-top+81,FG_INK);
        mail_rect(c,x-1,top-59,3,y-top+81,FG_STEEL_LIT);
        fg_wheel(c,x,top-42,18,g->tick/6,FG_INK,FG_STEEL,FG_YELLOW);
    }
    if (w->stage==FR_SORT) {
        fg_platform(c,right,y,FR_END+15-FR_EXIT,FG_STEEL_LIT);
        fr_wall(c,FR_END-u+15,y,90);
    }
    if (w->flags&FR_FOLD) {
        fr_open_floor(c,gear,right,car);
    } else {
        fr_deck(c,gear,car,right-gear,FG_BLUE);
        fr_manifest(c,g,center,car,back?guards:passengers);
    }
    fg_platform(c,right,top,gate-right+14,FG_STEEL_LIT);
    fg_platform(c,FR_ROOF_PAD-u-12,top,FR_GATE-FR_ROOF_PAD+40,back&&power?FG_GREEN:FG_YELLOW);
    fr_wall(c,gate,top,94);
    int edge=FR_EDGE-u;
    fg_platform(c,left,pad,edge-left,FG_STEEL_LIT);
    fg_platform(c,left,pad,FR_PEDAL_END-FR_GUARD+30,!back&&power?FG_GREEN:FG_YELLOW);
    fr_wall(c,left,pad,86);
    fr_roller(c,FR_TOOTH_X-u,FR_TOOTH_Y-v,FR_TOOTH_R,g->tick/2);
    unsigned riders=fg_riders(g), below=fr_waiting(g);
    bool at_roof=w->stage==FR_OUT && w->travel==FR_RISE;
    if (!back) {
        fg_shoes(c,left+60,pad+44,guards,(1u<<sj_total(w->held))-1,FG_YELLOW,riders&below);
        if (w->stage==FR_SORT)
            fg_arrow(c,FR_LEAP_LEFT-u,car-90+bob(g->tick/5),-10,-10,FG_YELLOW);
    }
    if (back || at_roof) {
        /* During unloading, held still belongs to the guards downstairs.
         * Show the upper pedal before the last passenger has stepped off. */
        unsigned down=back?sj_total(w->held):0;
        if (at_roof) for (unsigned i=0;i<g->count;++i) {
            const sj_player_t *p=&g->players[i];
            if (p->contact==SJ_HILL && p->x>=FR_ROOF_PAD*SJ_SUB) ++down;
        }
        fg_shoes(c,right+67,top+49,passengers,(1u<<down)-1,FG_YELLOW,riders&~below);
        if (w->stage==FR_PICKUP && !w->travel)
            fg_arrow(c,FR_LEAP_RIGHT-u,pad-86+bob(g->tick/5),10,-10,FG_YELLOW);
    }
    if (w->stage==FR_SORT) {
        for (int x=right+61;x<=FR_END-u;x+=132) {
            mail_panel(c,x-29,y-127,58,44,FG_DEEP);
            fg_arrow(c,x,y-105,-12,0,FG_YELLOW);
        }
    } else if (w->stage==FR_RETURN) {
        fg_arrow(c,center,car-25,0,power?10:-10,FG_BLUE);
    } else if (!(w->flags&FR_FOLD) && sj_total(w->done)>=(back?guards:passengers)) {
        if (at_roof && !(riders&~below))
            fg_arrow(c,right+22,top+25,11,0,FG_YELLOW);
        else if (w->travel<FR_RISE && power) {
            /* The roof pedal sits above this arrow on the second trip. */
            int arrow=top+(car-top)/2;
            if (arrow<top+86) arrow=top+86;
            fg_arrow(c,right+45,arrow,0,-10,FG_BLUE);
        }
    }
}

static void fr_roof(canvas_t c,const sj_game_t *g)
{
    int u=g->camera,v=g->factory.camera_y, y=FR_HIGH-v;
    fg_platform(c,FR_GEAR-u,y,FR_FIRST-FR_GEAR,FG_BLUE);
    for (int k=0;k<2;++k) {
        int x=(k ? FR_SECOND : FR_FIRST)-u;
        int width=k ? FR_WIDTH-FR_SECOND : FR_SECOND-FR_FIRST;
        int top=y-FR_STEP*(k+1);
        mail_rect(c,x,top,width,y-top+18,FG_DEEP);
        for (int j=12;j<width-14;j+=33)
            mail_round(c,x+j,top+29,18,y-top-15,7,FG_STEEL);
        fg_platform(c,x,top,width,FG_GREEN);
        mail_panel(c,x-57,top-52,49,42,FG_DEEP);
        fg_arrow(c,x-33,top-31,8,-8,FG_GREEN);
    }
    int flag=FR_WIDTH-u-72;
    paint(c,ART_flagpole,flag+39,FR_TOP-v-114);
    paint(c,ART_flag0+(g->tick/10)%3,flag-13,FR_TOP-v-105);
    paint(c,ART_star,flag-48,FR_TOP-v-99+bob(g->tick/4));
    /* The staircase scrolls the finish below the right thumb. */
    if (flag<SJ_SIZE) fg_indicators(c,187,31,g->count,sj_total(g->ready),FG_YELLOW);
}

static void freight_view(canvas_t c,const sj_game_t *g)
{
    static const int route[][2]={
        {64,FR_LOW},{620,FR_LOW},{620,FR_MID},{256,FR_MID},{445,FR_MID},
        {445,FR_HIGH},{FR_FIRST,FR_HIGH},{FR_FIRST,FR_HIGH-FR_STEP},
        {FR_SECOND,FR_HIGH-FR_STEP},{FR_SECOND,FR_TOP},{FR_WIDTH-72,FR_TOP}
    };
    fr_interior(c,g);
    fr_pit(c,g);
    if (g->works.stage<FR_SORT) fr_loader(c,g);
    else if (g->works.stage<FR_ROOF) fr_lift(c,g);
    else fr_roof(c,g);
    fg_locator(c,g,FR_HEIGHT,route,(int)(sizeof(route)/sizeof(route[0])));
}
