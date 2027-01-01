// SPDX-License-Identifier: Apache-2.0
/* A down arrow means the blue brake will lower the lift, up means power. */
static void mill_cable(canvas_t c,int x,int y,int w,int h)
{
    mail_rect(c,x,y,w,h,PO_WOOD);
    mail_rect(c,x+1,y+1,w-2,h-2,PO_GOLD);
}

static void mill_wheel(canvas_t c,int x,int y,unsigned t)
{
    mail_dot(c,x,y,13,PO_INK);
    mail_dot(c,x,y,10,PO_GOLD);
    mail_dot(c,x,y,7,PO_WOOD);
    int d=(int)(t%4);
    mail_line(c,x-5+d,y-d,x+5-d,y+d,1,PO_PAPER);
    mail_dot(c,x,y,2,PO_INK);
}

static void mill_lights(canvas_t c,int x,int y,unsigned need,unsigned lit,bool locked)
{
    fg_weight_row(c,x,y,need,locked?need:lit,PO_PAPER,false);
}

static void mill_pad(canvas_t c,int x,int y,int w,unsigned need,unsigned lit,
                     uint16_t coat,bool up,bool locked)
{
    mail_panel(c,x,y,w,35,PO_INK);
    mail_round(c,x,y-4,w,13,5,PO_INK);
    mail_round(c,x+3,y-1,w-6,7,3,locked ? PO_MINT : coat);
    mill_lights(c,x+w/2-10,y+20,need,lit,locked);
    int a=x+w-14, d=up?-1:1;
    if (locked) {
        mail_dot(c,a,y+18,5,PO_MINT);
        mail_rect(c,a-3,y+18,7,4,PO_INK);
        mail_rect(c,a-6,y+18,13,9,PO_MINT);
    } else {
        mail_line(c,a,y+20-d*6,a,y+20+d*6,1,coat);
        for (int j=-1;j<=1;j+=2) mail_line(c,a+j*5,y+20,a,y+20+d*6,1,coat);
    }
}

/* A striped sleeve sags before turning. Only the letter's flight locks
 * the direction, so a player can watch this before choosing to jump. */
static void mill_sleeve(canvas_t c, const sj_game_t *g)
{
    const sj_meadow_t *m=&g->meadow;
    int wind=sj_mill_wind(m->timer), x=168, y=39;
    int remaining=SJ_MAIL_WIND/2-(int)(m->timer%(SJ_MAIL_WIND/2));
    int sag=m->phase==SJ_MILL_SEEK && remaining<20 ? 20-remaining : 0;
    mill_cable(c,x-3,y-11,7,114);
    mail_dot(c,x,y-12,6,PO_INK);
    mail_dot(c,x,y-12,4,PO_GOLD);
    for (int i=0;i<60-sag;++i) {
        int d=i*wind;
        int mid=y+(sag*i)/32+bob(g->tick/4+14-i/5);
        int h=13-i/8;
        mail_rect(c,x+d,mid-h,1,h*2+1,PO_INK);
        if (i>=2 && i<58-sag)
            mail_rect(c,x+d,mid-h+2,1,h*2-3,(i/12)%2 ? PO_PAPER : PO_RED);
    }
}

static void mill_landing(canvas_t c,const sj_game_t *g)
{
    const sj_meadow_t *m=&g->meadow;
    const sj_player_t *p=&g->players[m->carrier-1];
    int x=p->x/SJ_SUB, y=p->y/SJ_SUB, target=sj_mill_target(g);
    int floor=SJ_MILL_TOP;
    bool covered=false;
    for (unsigned i=0;i<g->count;++i) {
        const sj_player_t *q=&g->players[i];
        if (q->contact==SJ_HILL && abs(q->x/SJ_SUB-target)<SJ_BODY) covered=true;
    }
    /* The band is as wide as the ordinary hat catch. Stay visible below
     * the boots even with a whole team standing in the landing lane. */
    mail_round(c,target-SJ_BODY,floor-3,SJ_BODY*2,13,5,PO_INK);
    mail_round(c,target-SJ_BODY+3,floor,SJ_BODY*2-6,7,3,covered?PO_MINT:PO_GOLD);
    int ty=floor-SJ_HAT-6;
    for (int i=1;i<=5;++i) {
        int dx=x+(target-x)*i/6, dy=y+(ty-y)*i*i/36;
        mail_dot(c,dx,dy,3,PO_TEAL);
        mail_dot(c,dx,dy,2,PO_PAPER);
    }
    if (covered) {
        /* The boots can hide the change in color. Mark the helmet's
         * position on the fascia too, below the collision surface. */
        for (int j=-1;j<=1;j+=2) {
            int x1=target+j*SJ_BODY, x2=x1-j*9;
            mail_line(c,x1,floor+19,x2,floor+11,3,PO_INK);
            mail_line(c,x1,floor+19,x2,floor+11,1,PO_MINT);
        }
    } else {
        int ay=ty+bob(g->tick/3);
        for (int j=-1;j<=1;j+=2) {
            mail_line(c,target+j*10,ay-6,target,ay+3,3,PO_INK);
            mail_line(c,target+j*10,ay-6,target,ay+3,1,PO_GOLD);
        }
    }
    paint(c,ART_letter,x-22,y>86?y-85:1);
}

/* Skylights and the recessed braces belong behind the control strip.
 * Keep contrast and motion concentrated above the roof line. */
static void mill_gallery(canvas_t c,int roof)
{
    enum { PLASTER=0xf5ec, SHADE=0xd427, BEAM=0xca86, LINTEL=0xec48,
           RECESS=0x9ac6, GLASS=0x5391, LIGHT=0x84d2 };
    mail_rect(c,0,roof,SJ_SIZE,SJ_SIZE-roof,PLASTER);
    for (int bay=0;bay<3;++bay) {
        int x=80+bay*160, y=roof+115;
        for (int side=-1;side<=1;side+=2) {
            mail_line(c,x+side*76,y+3,x+side*29,y-47,5,SHADE);
            mail_line(c,x+side*76,y,x+side*29,y-50,4,LINTEL);
        }
        mail_round(c,x-31,y-36,63,85,31,LINTEL);
        mail_round(c,x-27,y-32,55,80,27,RECESS);
        mail_round(c,x-22,y-27,45,75,22,GLASS);
        mail_rect(c,x-22,y+6,45,26,LIGHT);
        mail_rect(c,x-2,y-29,5,63,RECESS);
        mail_rect(c,x-23,y+1,47,5,RECESS);
        mail_rect(c,x-34,y+31,69,24,PLASTER);
        mail_round(c,x-32,y+31,65,10,4,BEAM);
        mail_round(c,x-35,y+28,71,7,3,LINTEL);
        mail_rect(c,x-86,roof,13,SJ_SIZE-roof,BEAM);
        mail_rect(c,x-81,roof,8,SJ_SIZE-roof,LINTEL);
    }
    mail_rect(c,SJ_SIZE-6,roof,6,SJ_SIZE-roof,BEAM);
    mail_rect(c,0,roof+51,SJ_SIZE,16,SHADE);
}

static void mill_rooftop(canvas_t c,const sj_game_t *g)
{
    const sj_meadow_t *m=&g->meadow;
    int roof=SJ_MILL_TOP;
    /* Terracotta eaves wrap around the windmill gallery. */
    enum { TILES=0xe3c8, GLAZE=0xfd0b };
    mill_sleeve(c,g);
    paint(c,ART_tower,42,roof-117);
    paint(c,ART_mill0+(g->tick/4)%16,21,roof-154);
    mill_gallery(c,roof);
    for (int row=2;row>=0;--row)
        for (int x=-20*(row%2);x<SJ_SIZE;x+=40) {
            int y=roof+row*13+10;
            mail_round(c,x,y,41,26,11,PO_WOOD);
            mail_round(c,x+2,y,37,23,10,TILES);
            mail_round(c,x+9,y+16,13,3,1,GLAZE);
        }
    for (int x=0;x<SJ_SIZE;x+=21) paint(c,ART_deck,x,roof-1);
    paint(c,ART_mailPost,429,roof-61);
    if (m->phase==SJ_MILL_SEALED) {
        flag(c,g,roof);
        paint(c,ART_letter,390,roof-79);
        mill_lights(c,414,roof-50,1,1,true);
    } else if (m->phase==SJ_MILL_FLY) {
        mill_landing(c,g);
    } else {
        int x=sj_letter_x(m->timer), y=57+bob(g->tick/4);
        int wind=sj_mill_wind(m->timer);
        if (m->phase==SJ_MILL_LOST) {
            int t=SJ_MILL_MISS-(int)m->travel;
            x-=wind*t*2;
            y+=t*t/16;
            paint(c,ART_danger,x-14,y+35);
        }
        for (int i=0;i<3;++i) {
            int d=(29+6*i+(int)(g->tick/3)%9)*wind;
            mail_round(c,x-d-6,y+6+10*i,13,3,1,PO_PAPER);
        }
        paint(c,ART_letter,x-22,y);
    }
}

static void mill_view(canvas_t c,const sj_game_t *g,unsigned focus)
{
    const sj_meadow_t *m=&g->meadow;
    if (m->stage==2) {
        mill_rooftop(c,g);
        return;
    }
    bool locked=m->phase==3;
    unsigned operators=g->count/2, passengers=g->count-operators;
    int car=SJ_LOW-(int)m->travel;
    int high=SJ_MILL_ROOF;
    int turbine=384, hub=SJ_MILL_ROOF-96;
    unsigned spin=m->phase==1?15-(g->tick/3)%16:(g->tick/4)%16;
    river(c,g,SJ_WATER);
    paint(c,ART_tower,turbine-36,SJ_MILL_ROOF-117);
    mill_cable(c,231,hub-2,154,5);
    paint(c,ART_mill0+spin,turbine-57,hub-57);
    paint(c,ART_turf,SJ_BASKET_LEFT-216,SJ_LOW-2);
    paint(c,ART_flowers,-6,SJ_LOW-37);
    paint(c,ART_ridge,SJ_BASKET_RIGHT-1,high-2);
    /* Paired sheaves, suspension ropes and a low-profile wooden gondola. */
    mill_cable(c,186,hub-2,90,5);
    for (int x=186;x<=276;x+=90) {
        mill_cable(c,x-2,hub,5,car-hub+4);
        for (int d=hub+18+(int)(SJ_BASKET_RISE-m->travel)%19;d<car-5;d+=19)
            mail_rect(c,x-1,d,3,4,PO_WOOD);
        mill_wheel(c,x,hub,m->travel/3);
    }
    mill_wheel(c,231,hub,m->travel/3);
    mail_round(c,SJ_BASKET_LEFT,car-3,117,41,8,PO_INK);
    mail_round(c,SJ_BASKET_LEFT+3,car,111,35,5,PO_WOOD);
    mail_rect(c,SJ_BASKET_LEFT+3,car,111,6,locked?PO_MINT:PO_GOLD);
    for (int j=0;j<2;j++) {
        int x=j?275:186;
        mail_rect(c,x-4,car+6,9,29,PO_GOLD);
        mail_dot(c,x,car+17,2,PO_WOOD);
    }
    mill_lights(c,231,car+16,m->phase<2?passengers:operators,sj_total(g->bases),locked);
    if (locked) {
        paint(c,ART_step,100,SJ_LOW-SJ_BASKET_RISE/2-2);
        paint(c,ART_flagpole,462,high-114);
        paint(c,ART_flag0+(g->tick/10)%3,411,high-105);
    }
    mill_pad(c,54,SJ_LOW,119,operators,sj_total(g->plate),PO_GOLD,true,m->phase>0);
    if (m->phase==0 && !m->travel && g->charge)
        mail_rect(c,59,SJ_LOW+31,(int)(108*g->charge/SJ_CHARGE),3,PO_MINT);
    mill_pad(c,SJ_MILL_BLUE,SJ_MILL_ROOF,104,passengers,
             sj_total(g->far),mail_coats[0],false,locked);
    (void)focus;
}
