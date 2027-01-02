// SPDX-License-Identifier: Apache-2.0
/* The post office uses the native sprites, with small RGB565 primitives for
 * the station lettering, opening nets and continuously changing flight arcs.
 * All postal coordinates are in the fixed 480 by 480 playfield. */
#define PO_RGB(v) ((((v) >> 8) & 0xf800) | (((v) >> 5) & 0x07e0) | (((v) >> 3) & 31))
enum {
    PO_INK = PO_RGB(0x202f4a), PO_PAPER = PO_RGB(0xfff6da),
    PO_GOLD = PO_RGB(0xffcf52), PO_MINT = PO_RGB(0x75e5be),
    PO_RED = PO_RGB(0xdd5148), PO_TEAL = PO_RGB(0x1c726b),
    PO_WOOD = PO_RGB(0xaf5e3c), PO_SKY = PO_RGB(0x9adddf),
    PO_PAD_Y = SJ_LOW + 16, PO_SLOT = 75, PO_EDGE_SLOT = 116,
    PO_LETTER = 208, PO_NET = 226, PO_TROLLEY = 111, PO_SEALED = SJ_MAX + 1
};
static const uint16_t mail_coats[SJ_MAX] = {
    PO_RGB(0x56bcff), PO_RGB(0xff994c), PO_RGB(0x89dc71),
    PO_RGB(0xff8fa8), PO_RGB(0xbc9aff), PO_RGB(0x3aded0)
};
static const uint16_t mail_seals[] = { PO_GOLD, PO_RGB(0xc099ff), PO_RGB(0xff8870) };

static int mail_x(unsigned pad)
{
    return SJ_MAIL_FIRST + ((int)pad - 1)*SJ_MAIL_STEP;
}

static void mail_rect(canvas_t c, int x, int y, int w, int h, uint16_t color)
{
    int right=x+w, bottom=y+h;
    if (x<0) x=0;
    if (y<0) y=0;
    if (right>SJ_SIZE) right=SJ_SIZE;
    if (bottom>SJ_SIZE) bottom=SJ_SIZE;
    for (; y<bottom; ++y) {
        uint16_t *row=c.data+y*c.pitch;
        for (int j=x; j<right; ++j) row[j]=color;
    }
}

/* Integer quarter circles. Only the corners need row-by-row spans. */
static void mail_round(canvas_t c, int x, int y, int w, int h, int radius, uint16_t color)
{
    mail_rect(c,x,y+radius,w,h-2*radius,color);
    int dx=0;
    for (int dy=radius; dy>0; --dy) {
        while ((dx+1)*(dx+1)+dy*dy<=radius*(radius+1)) ++dx;
        int d=radius-dx;
        mail_rect(c,x+d,y+radius-dy,w-2*d,1,color);
        mail_rect(c,x+d,y+h-radius+dy-1,w-2*d,1,color);
    }
}

static void mail_dot(canvas_t c, int x, int y, int r, uint16_t color)
{
    mail_round(c,x-r,y-r,2*r+1,2*r+1,r,color);
}

static void mail_line(canvas_t c, int x, int y, int endx, int endy, int r, uint16_t color)
{
    int dx=endx-x, dy=endy-y;
    int w=dx<0?-dx:dx, h=dy<0?-dy:dy;
    int steps=w>h?w:h;
    mail_dot(c,x,y,r,color);
    for (int i=1; i<=steps; ++i) mail_dot(c,x+i*dx/steps,y+i*dy/steps,r,color);
}

static void mail_panel(canvas_t c, int x, int y, int w, int h, uint16_t color)
{
    mail_round(c,x,y,w,h,8,PO_INK);
    mail_round(c,x+3,y+3,w-6,h-6,5,color);
}

/* Five by seven sign lettering. A..F are fixed stations, 1..6 are seats. */
static void mail_label(canvas_t c, unsigned id, int x, int y, int size, uint16_t color)
{
    static const uint8_t rows[][7] = {
        {14,17,17,31,17,17,17}, {30,17,17,30,17,17,30},
        {15,16,16,16,16,16,15}, {30,17,17,17,17,17,30},
        {31,16,16,30,16,16,31}, {31,16,16,30,16,16,16},
        {4,12,4,4,4,4,14},      {14,17,1,2,4,8,31},
        {30,1,1,14,1,1,30},     {2,6,10,18,31,2,2},
        {31,16,16,30,1,1,30},   {14,16,16,30,17,17,14}
    };
    for (int j=0;j<7;++j) {
        for (int i=0;i<5;++i) if (rows[id][j] & (16 >> i))
            mail_rect(c,x+i*size-5*size/2,y+j*size-7*size/2,size,size,color);
    }
}

/* Keep the same chapter tab on post boards, mine lamps and free-standing
 * room signs. The chapter is boxed, the room is light on dark. */
static void room_tab(canvas_t c,unsigned level,int x,int y)
{
    mail_round(c,x-35,y-17,70,35,7,PO_INK);
    mail_round(c,x-31,y-13,27,27,5,PO_GOLD);
    mail_label(c,SJ_MAX+(level-1)/4,x-18,y,3,PO_INK);
    mail_rect(c,x+1,y-1,9,3,PO_PAPER);
    mail_label(c,SJ_MAX+(level-1)%4,x+21,y,3,PO_PAPER);
}

static void mail_backdrop(canvas_t c, unsigned t)
{
    mail_rect(c,0,0,SJ_SIZE,PO_NET,PO_SKY);
    paint(c,ART_puff,(int)((t/10+62)%595)-75,118);
    paint(c,ART_cloud,(int)((t/9+427)%710)-117,104);
    paint(c,ART_puff,(int)((t/11+249)%596)-75,140);
    /* A distant street, warm windows, then the striped awning. */
    for (int i=0;i<12;++i) {
        int x=i*40, y=181+(i*29)%34;
        uint16_t color=i%2?PO_RGB(0x73c3ba):PO_RGB(0x80cbc1);
        mail_rect(c,x,y,40,PO_NET-y,color);
        for (int j=0;j<18;++j) mail_rect(c,x+j,y-17+j,40-2*j,1,color);
        mail_rect(c,x+9,y+1,7,11,PO_RGB(0xffe1a3));
        mail_rect(c,x+24,y+1,7,11,PO_RGB(0xffe1a3));
    }
    for (int x=0;x<SJ_SIZE;x+=30) {
        uint16_t stripe=x%60?PO_PAPER:PO_RED;
        mail_dot(c,x+15,26,14,PO_RGB(0x75bab0));
        mail_dot(c,x+15,23,14,stripe);
        mail_rect(c,x,0,30,24,stripe);
    }
    mail_rect(c,0,0,SJ_SIZE,7,PO_RGB(0xb43e36));
    mail_rect(c,0,PO_NET,SJ_SIZE,SJ_LOW-PO_NET,PO_RGB(0xffdf9f));
    for (int x=0;x<SJ_SIZE;x+=40) {
        mail_rect(c,x+4,PO_NET,3,SJ_LOW-PO_NET,PO_RGB(0xf7c77d));
        mail_rect(c,x+7,PO_NET,2,SJ_LOW-PO_NET,PO_RGB(0xffebb9));
    }
    mail_rect(c,0,PO_NET-5,SJ_SIZE,12,PO_WOOD);
    mail_rect(c,0,PO_NET-5,SJ_SIZE,5,PO_RGB(0xf5ac62));
    /* The touch strip below the labels contains only quiet drawer fronts. */
    mail_rect(c,0,SJ_LOW,SJ_SIZE,SJ_SIZE-SJ_LOW,PO_WOOD);
    mail_rect(c,0,SJ_LOW,SJ_SIZE,9,PO_RGB(0xf2af54));
    mail_rect(c,0,385,SJ_SIZE,6,PO_RGB(0x834232));
    for (int x=0;x<SJ_SIZE;x+=80) {
        mail_round(c,x+3,394,74,84,6,PO_RGB(0xc57a4e));
        mail_round(c,x+24,400,32,5,2,PO_RGB(0xa15c39));
    }
}

/* The return parcel carries the windmill's four vanes. */
static void mail_stamp(canvas_t c, unsigned letter, int x, int y, bool reply)
{
    mail_dot(c,x,y,9,PO_INK);
    if (reply) {
        mail_dot(c,x,y,7,PO_MINT);
        mail_rect(c,x-2,y-6,3,6,PO_INK);
        mail_rect(c,x,y-2,6,3,PO_INK);
        mail_rect(c,x,y,3,6,PO_INK);
        mail_rect(c,x-6,y,6,3,PO_INK);
        mail_dot(c,x,y,1,PO_GOLD);
        return;
    }
    mail_dot(c,x,y,7,mail_seals[letter]);
    for (int j=0;j<=(int)letter;++j)
        mail_dot(c,x+4*j-2*(int)letter,y,1,PO_INK);
}

static void mail_direction(canvas_t c, int x, int y, int dir, uint16_t fill)
{
    for (int r=4;r>=2;r-=2) {
        uint16_t color=r==4?PO_INK:fill;
        mail_line(c,x-dir*11,y,x+dir*11,y,r,color);
        mail_line(c,x+dir*3,y-8,x+dir*11,y,r,color);
        mail_line(c,x+dir*3,y+8,x+dir*11,y,r,color);
    }
}

static void mail_up(canvas_t c, int x, int y, uint16_t fill)
{
    for (int r=4;r>=2;r-=2) {
        uint16_t color=r==4?PO_INK:fill;
        mail_line(c,x,y+11,x,y-11,r,color);
        mail_line(c,x-8,y-3,x,y-11,r,color);
        mail_line(c,x+8,y-3,x,y-11,r,color);
    }
}

static void mail_badge(canvas_t c, unsigned seat, int x, int y)
{
    mail_round(c,x-11,y-11,23,23,6,PO_INK);
    mail_round(c,x-9,y-9,19,19,4,mail_coats[seat]);
    paint(c,ART_number0+seat,x-8,y-9);
}

/* Rightmost pair picks up first. The two numbers always read as the people
 * on screen: rider above, supporting player below. */
static void mail_pairs(canvas_t c, const sj_game_t *g)
{
    const sj_parcel_t *box=&g->mail.parcel;
    unsigned n=sj_parcel_legs(g);
    for (unsigned i=0;i<n;++i) {
        int x=220+18*((int)n-1-2*(int)i);
        if (i<box->leg || box->mode==SJ_BOX_DONE) {
            paint(c,ART_on,x-12,21);
            continue;
        }
        if (i==box->leg) {
            mail_round(c,x-16,10,33,47,6,PO_GOLD);
            for (int j=0;j<9;++j) {
                mail_rect(c,x-8+j,59+j,17-2*j,1,PO_INK);
                if (j<5) mail_rect(c,x-4+j,59+j,9-2*j,1,PO_GOLD);
            }
        }
        /* On odd teams the next base waits alone for this same rider. */
        if (i==box->leg || sj_parcel_top(g,i)!=sj_parcel_top(g,i-1))
            mail_badge(c,sj_parcel_top(g,i),x,22);
        mail_badge(c,sj_parcel_base(g,i),x,44);
    }
}

static void mail_board(canvas_t c, const sj_game_t *g)
{
    if (g->level==SJ_FIRST_MAIL || g->level==SJ_MAIL_LINE) return;
    bool turnaround=g->level==SJ_MAIL_RETURN;
    int w=turnaround?150:114;
    int x=turnaround?(SJ_SIZE-w)/2:107;
    /* Lift the return sign into the awning to clear the trolley. */
    bool back=g->mail.returning;
    int y=back?7:45;
    mail_rect(c,x+16,y-21,5,26,PO_WOOD);
    mail_rect(c,x+w-21,y-21,5,26,PO_WOOD);
    mail_panel(c,x,y,w,53,PO_PAPER);
    if (turnaround)
        mail_direction(c,x+w-21,y+26,back?-1:1,back?PO_MINT:PO_GOLD);
    if (back) {
        mail_pairs(c,g);
        return;
    }
    int n=0;
    while (n<SJ_LETTERS && sj_mail_end(g,n)) ++n;
    int rack=x+56;
    for (int i=0;i<n;++i) {
        int at=rack+(2*i+1-n)*17;
        bool sealed=g->mail.pos[i]==PO_SEALED;
        if (sealed) paint(c,ART_on,at-12,59);
        else {
            /* The stamps double as an itinerary. A green destination means
             * that envelope is parked, even while other letters still fly. */
            unsigned stop=g->level==SJ_MAIL?sj_mail_stop(g,i):0;
            if (stop && stop<=SJ_MAX) {
                bool parked=g->mail.pos[i]==stop && !g->mail.flight[i];
                mail_round(c,at-13,51,27,41,6,parked?PO_MINT:PO_RGB(0xf1d8a9));
                mail_stamp(c,(unsigned)i,at,62,false);
                mail_label(c,stop-1,at,82,2,PO_INK);
                continue;
            }
            mail_dot(c,at,71,14,g->mail.pos[i]?PO_WOOD:PO_RGB(0xe2c9a0));
            mail_stamp(c,(unsigned)i,at,71,false);
        }
    }
}

/* A and F stay directly over their stations, below the two jump keys.
 * Use the same slot height for the marker, flight guide and actual letter. */
static int mail_slot_y(unsigned pad)
{
    return pad==1 || pad==SJ_MAX ? PO_EDGE_SLOT : PO_SLOT;
}

static void mail_edge_slot(canvas_t c,unsigned pad,uint16_t coat,bool done,unsigned seal)
{
    int x=mail_x(pad),y=PO_EDGE_SLOT;
    mail_panel(c,x-36,y-15,73,31,coat);
    mail_round(c,x-28,y-4,32,8,3,PO_INK);
    if (seal<SJ_LETTERS) mail_stamp(c,seal,x-13,y,false);
    if (done) paint(c,ART_on,x+6,y-12);
    else mail_label(c,pad-1,x+18,y,2,PO_PAPER);
}

/* A shared box stays open until all its stamps are in. On the return trip
 * both boxes join the crew sign so the trolley can use the whole width. */
static void mail_slot(canvas_t c, const sj_game_t *g, unsigned pad)
{
    int x=mail_x(pad);
    bool open=false, done=true;
    unsigned letter=SJ_LETTERS;
    for (unsigned i=0;i<SJ_LETTERS;++i) {
        if (sj_mail_end(g,i)!=pad) continue;
        letter=i;
        if (g->mail.pos[i]==PO_SEALED) continue;
        done=false;
        if (g->mail.pos[i]) open=true;
    }
    if (letter==SJ_LETTERS) {
        if (g->level!=SJ_MAIL_RETURN || (pad!=1 && pad!=SJ_MAX)) return;
        done=false;
    }
    if (g->mail.returning) {
        x=pad==1?134:346;
        done=pad==SJ_MAX || g->mail.parcel.mode==SJ_BOX_DONE;
        mail_panel(c,x-26,10,53,51,done?PO_TEAL:PO_RED);
        mail_round(c,x-29,7,59,13,5,PO_INK);
        mail_round(c,x-26,10,53,7,3,done?PO_PAPER:PO_RGB(0xff8863));
        mail_round(c,x-18,24,37,7,3,PO_INK);
        if (done) paint(c,ART_on,x-12,33);
        else mail_label(c,pad-1,x,44,2,PO_PAPER);
        return;
    }
    if (g->level==SJ_FIRST_MAIL) {
        int start=mail_x(sj_mail_start(g,letter));
        mail_round(c,start-29,386,x-start+58,4,2,done?PO_MINT:mail_seals[letter]);
    }
    uint16_t coat=open?PO_RED:done?PO_TEAL:PO_RGB(0xb58974);
    if (mail_slot_y(pad)==PO_EDGE_SLOT) {
        mail_edge_slot(c,pad,coat,done,g->level==SJ_FIRST_MAIL?letter:SJ_LETTERS);
        return;
    }
    /* B and E are close to a jump key's inner edge. Keep the whole lip
     * between the two touch discs even when those boxes are open. */
    mail_rect(c,x-17,24,5,31,PO_WOOD);
    mail_rect(c,x+12,24,5,31,PO_WOOD);
    mail_panel(c,x-24,48,49,58,coat);
    mail_round(c,x-27,43,55,17,7,PO_INK);
    mail_round(c,x-24,46,49,11,4,open?PO_RGB(0xff8863):PO_PAPER);
    if (g->level==SJ_FIRST_MAIL) mail_stamp(c,letter,x,51,false);
    mail_round(c,x-20,69,40,10,4,PO_INK);
    mail_rect(c,x-16,69,32,open?2:7,PO_WOOD);
    if (done) paint(c,ART_on,x-12,81);
    else mail_label(c,pad-1,x,91,2,PO_PAPER);
}

/* Idle practice stations stay covered until the all-player finish. */
static void mail_lid(canvas_t c, int x)
{
    mail_round(c,x-31,SJ_LOW-2,62,42,7,PO_RGB(0x834232));
    mail_round(c,x-28,SJ_LOW+1,56,36,5,PO_RGB(0xca8552));
    mail_round(c,x-27,SJ_LOW+1,54,5,2,PO_RGB(0xf7b463));
    for (int d=-1;d<=1;d+=2) {
        mail_rect(c,x+7*d,SJ_LOW+7,2,29,PO_WOOD);
        mail_dot(c,x+21*d,SJ_LOW+12,2,PO_WOOD);
        mail_dot(c,x+21*d,SJ_LOW+30,2,PO_WOOD);
    }
    mail_line(c,x-21,SJ_LOW+30,x+21,SJ_LOW+12,4,PO_WOOD);
    mail_line(c,x-21,SJ_LOW+29,x+21,SJ_LOW+11,3,PO_RGB(0xf3af64));
}

static void mail_pad_view(canvas_t c, const sj_game_t *g, unsigned pad, int remaining, bool highlight)
{
    int x=mail_x(pad);
    if (!g->lift && g->level==SJ_FIRST_MAIL && pad>g->count) {
        mail_lid(c,x);
        return;
    }
    unsigned seat=sj_mail_owner(g,pad);
    /* Smaller teams reuse hat numbers as they advance. Hide every duplicate
     * outside this round's actual landing area, including earlier stations. */
    bool swapping=g->mail.swap==1;
    bool assigned=swapping?sj_mail_target(g,seat)==pad:remaining!=0;
    bool arrived=swapping && assigned && sj_mail_pad(g,seat)==(int)pad;
    uint16_t face=highlight?PO_GOLD:arrived?PO_MINT:assigned?PO_PAPER:PO_RGB(0xe5ae78);
    mail_panel(c,x-31,SJ_LOW,62,32,face);
    mail_round(c,x-31,SJ_LOW-2,62,8,4,PO_INK);
    if (swapping && !assigned) {
        mail_round(c,x-28,SJ_LOW+1,56,4,2,PO_WOOD);
        mail_label(c,pad-1,x,PO_PAD_Y,3,PO_INK);
        return;
    }
    mail_round(c,x-28,SJ_LOW+1,56,4,2,mail_coats[seat]);
    if (g->lift) {
        for (int i=0;i<8;++i) {
            mail_rect(c,x-24+i*6,SJ_LOW+8,6,12,PO_PAPER);
            mail_rect(c,x-24+i*6,SJ_LOW+8+(i%2)*6,6,6,PO_INK);
        }
        mail_rect(c,x-24,SJ_LOW+22,(int)g->charge*48/SJ_CHARGE,4,PO_TEAL);
        return;
    }
    mail_label(c,pad-1,x-15,PO_PAD_Y,3,PO_INK);
    /* The small coloured seat label stays visible when its owner is away. */
    mail_badge(c,seat,x+14,PO_PAD_Y);
    for (int j=0;!swapping && j<remaining;++j)
        mail_dot(c,x+8*j-4*(remaining-1),SJ_LOW+3,2,PO_INK);
    if (highlight) paint(c,ART_chevron,x-16,SJ_LOW-54+bob(g->tick/4));
}

/* Both ends light up only at full extension. The mesh expands without
 * covering the focused player's marker at y=257 or the hat below it. */
static void mail_net_at(canvas_t c, int x, int y, int ticks, bool carrying)
{
    bool ready=ticks==SJ_NET_TICKS;
    int r=12+ticks*15/SJ_NET_TICKS;
    if (carrying && r<20) r=20;
    int drop=carrying?21:16;
    uint16_t mesh=ready?PO_MINT:PO_PAPER;
    for (int j=0;j<drop;++j) {
        int w=r*(drop*drop-j*j)/(drop*drop);
        mail_rect(c,x-w,y+j,2*w+1,1,PO_INK);
        if (w>=3) mail_rect(c,x-w+2,y+j,2*w-3,1,mesh);
    }
    for (int i=-1;i<=1;i+=2) {
        mail_line(c,x-i*r/2,y+3,x+i*r/4,y+drop-4,1,ready?PO_TEAL:PO_RGB(0xe4ac70));
    }
    mail_round(c,x-r-2,y-4,2*r+5,9,4,PO_INK);
    mail_rect(c,x-r,y-1,2*r+1,3,ready?PO_MINT:PO_GOLD);
    mail_dot(c,x-r,y,3,ready?PO_MINT:PO_GOLD);
    mail_dot(c,x+r,y,3,ready?PO_MINT:PO_GOLD);
}

#include "mail_cross.inc"

static int mail_arc(int step, int slot)
{
    if (slot) return PO_LETTER-(PO_LETTER-slot)*step/SJ_FLIGHT;
    return PO_LETTER-4*64*step*(SJ_FLIGHT-step)/(SJ_FLIGHT*SJ_FLIGHT);
}

static void mail_path(canvas_t c, int x, int slot, bool ready)
{
    int dx=slot?0:SJ_MAIL_STEP;
    uint16_t color=ready?PO_TEAL:PO_INK;
    /* Stop before the box's lower rim so its station letter remains readable. */
    int last=SJ_FLIGHT-1;
    while (slot && mail_arc(last,slot)<(slot==PO_EDGE_SLOT?137:112)) --last;
    for (int t=1;t<last;++t) {
        int tx=x+dx*t/SJ_FLIGHT, ty=mail_arc(t,slot);
        if (ready) mail_line(c,tx,ty,x+dx*(t+1)/SJ_FLIGHT,mail_arc(t+1,slot),2,color);
        else mail_dot(c,tx,ty,2,color);
    }
    int tip=x+dx*last/SJ_FLIGHT, y=mail_arc(last,slot);
    mail_line(c,tip,y,tip-(slot?7:10),y+(slot?10:-7),2,color);
    mail_line(c,tip,y,tip+(slot?7:4),y+(slot?10:-11),2,color);
}

/* The wings stay with the special letter even as it leaves the rack. */
static void mail_wings(canvas_t c, int x, int y, unsigned tick)
{
    int flap=bob(tick/3);
    for (int sign=-1;sign<=1;sign+=2) {
        for (int r=4;r>=2;r-=2) {
            uint16_t color=r==4?PO_INK:PO_PAPER;
            mail_line(c,x+sign*20,y-1,x+sign*34,y-9+flap,r,color);
            mail_line(c,x+sign*20,y+4,x+sign*30,y+1+flap,r,color);
        }
    }
}

static void mail_bag(canvas_t c, const sj_game_t *g)
{
    int x=SJ_EXPRESS_X, y=SJ_EXPRESS_Y;
    unsigned t=g->mail.bounce;
    bool active=t!=0;
    if (active) {
        /* Two tabs on the bag track the real number of bounces remaining. */
        if (t<=2*SJ_EXPRESS_ARC) {
            int phase=(2*SJ_EXPRESS_ARC-t)%SJ_EXPRESS_ARC;
            if (phase<6) y+=6-phase;
        }
        mail_direction(c,x-58,147,1,mail_coats[sj_mail_owner(g,3)]);
        mail_direction(c,x+58,147,-1,mail_coats[sj_mail_owner(g,4)]);
        mail_badge(c,sj_mail_owner(g,3),x-84,147);
        mail_badge(c,sj_mail_owner(g,4),x+84,147);
        mail_up(c,x,147,PO_GOLD);
    }
    mail_round(c,x-17,y+2,35,22,9,PO_INK);
    mail_round(c,x-14,y+4,29,17,7,active?PO_MINT:PO_GOLD);
    mail_round(c,x-22,y,45,10,5,PO_INK);
    mail_round(c,x-19,y+3,39,4,2,PO_PAPER);
    for (int n=0;n<2;++n) {
        mail_dot(c,x-6+n*12,y+15,4,PO_INK);
        if (!active || t>(unsigned)(n*SJ_EXPRESS_ARC)) mail_dot(c,x-6+n*12,y+15,2,PO_PAPER);
    }
}

static void mail_flying_express(canvas_t c, const sj_game_t *g)
{
    int x,y;
    sj_mail_bounce(g,&x,&y);
    mail_wings(c,x,y,g->tick);
    paint(c,ART_letter,x-22,y-18);
    mail_stamp(c,g->count<=3?0:1,x,y+2,false);
}

static void mail_send(canvas_t c, const sj_game_t *g, unsigned i)
{
    unsigned pad=g->mail.pos[i];
    bool posting=pad==sj_mail_end(g,i);
    int dx=posting?0:SJ_MAIL_STEP;
    int step=g->mail.flight[i]?SJ_FLIGHT-g->mail.flight[i]:0;
    int x=mail_x(pad)+dx*step/SJ_FLIGHT;
    int y=mail_arc(step,posting?mail_slot_y(pad):0);
    if (g->level==SJ_MAIL_LINE && g->count==3 && !posting &&
        sj_mail_destination(g,i)==pad+2) {
        x=mail_x(pad)+2*SJ_MAIL_STEP*step/SJ_FLIGHT;
        y=cross_y(step,SJ_FLIGHT,PO_LETTER,PO_LETTER,86);
    }
    if (pad==3 && sj_mail_express(g)) {
        if (g->mail.bounce) return;
        mail_wings(c,x,y,g->tick);
    }
    if (step && !posting) {
        mail_line(c,x-33,y-5,x-27,y-5,1,PO_PAPER);
        mail_line(c,x-38,y+2,x-27,y+2,1,PO_PAPER);
    }
    paint(c,ART_letter,x-22,y-18);
    mail_stamp(c,i,x,y+2,false);
}

/* At the last spring keep the receiver visible through the descent.
 * The narrow bracket is F's actual acceptance interval. A solid net only
 * appears when the rider has landed and opened it on a fresh press. */
static void mail_receive(canvas_t c, const sj_game_t *g, int charge)
{
    unsigned rider=sj_mail_owner(g,6);
    int x=mail_x(6);
    bool landed=sj_mail_pad(g,rider)==6;
    mail_badge(c,rider,310,71);
    mail_label(c,5,344,62,2,PO_INK);
    for (int sign=-1;sign<=1;sign+=2) {
        mail_line(c,344,86,344+sign*13,75,2,PO_INK);
        mail_line(c,344,86,344+sign*13,75,1,landed?PO_MINT:PO_PAPER);
        int edge=x+SJ_MAIL_RADIUS*sign;
        mail_round(c,edge+(sign<0?-7:0),SJ_LOW-15,8,18,3,PO_INK);
        mail_rect(c,edge+(sign<0?-5:2),SJ_LOW-13,4,14,landed?PO_MINT:PO_GOLD);
    }
    mail_line(c,330,75,358,75,3,PO_INK);
    mail_line(c,330,75,358,75,1,charge==SJ_NET_TICKS?PO_MINT:PO_GOLD);
    if (!charge) {
        for (int j=-3;j<=3;++j)
            mail_dot(c,x+7*j,PO_NET+10-j*j,2,PO_INK);
    }
}

/* A shows the complete launch. At C the sign itself is a pair of hats:
 * separated while looking for each other, touching once seated. */
static void mail_switches(canvas_t c, const sj_game_t *g, unsigned spring, const int *charge)
{
    for (unsigned pad=1;pad<SJ_MAX;pad+=2) {
        int x=132+30*((int)pad-1);
        bool on=(g->mail.seals&(1u<<(pad-1)))!=0;
        bool active=pad==spring;
        mail_rect(c,x-3,23,6,30,PO_WOOD);
        mail_dot(c,x,68,23,PO_INK);
        mail_dot(c,x,68,20,on?PO_TEAL:active?PO_GOLD:PO_RGB(0xbc8363));
        mail_dot(c,x,68,15,on?PO_MINT:active?PO_PAPER:PO_RGB(0xf1cd9a));
        if (on) {
            paint(c,ART_on,x-12,56);
            if (g->mail.launched && g->mail.pos[0]==pad) {
                for (int d=-1;d<=1;d+=2) {
                    int sx=x+26*d;
                    mail_line(c,sx-5,97,sx+5,97,1,PO_PAPER);
                    mail_line(c,sx,91,sx,103,1,PO_PAPER);
                    mail_dot(c,sx,97,2,PO_GOLD);
                }
            }
            continue;
        }
        mail_label(c,pad-1,x,68,3,PO_INK);
        if (!active) continue;
        int flare=26+bob(g->tick/4);
        for (int sign=-1;sign<=1;sign+=2) {
            mail_dot(c,x+sign*flare,68,3,PO_PAPER);
            mail_dot(c,x+sign*20,48,2,PO_GOLD);
        }
    }
    /* The second sign switches between a shoulder diagram and a handoff. */
    mail_rect(c,308,24,5,28,PO_WOOD);
    mail_rect(c,347,24,5,28,PO_WOOD);
    mail_panel(c,292,43,76,56,PO_PAPER);
    if (g->mail.pos[0]==5 && !g->mail.flight[0] && !spring) {
        mail_receive(c,g,charge[6]);
        return;
    }
    if (!spring) {
        if (g->mail.pos[0]==PO_SEALED) paint(c,ART_on,318,59);
        else {
            mail_stamp(c,0,313,71,false);
            mail_direction(c,342,71,1,PO_GOLD);
        }
        return;
    }
    unsigned base=sj_mail_owner(g,spring), top=sj_mail_owner(g,spring+1);
    const sj_player_t *p=&g->players[top];
    bool stacked=p->contact==SJ_SHOULDER && p->support==(int)base &&
                 sj_mail_pad(g,base)==(int)spring;
    bool ready=stacked && charge[spring]==SJ_NET_TICKS;
    int x=mail_x(spring);
    int recoil=stacked && p->recoil<=SJ_RECOIL ? (int)p->recoil : 0;
    if (recoil) {
        for (int d=-1;d<=1;d+=2) {
            int dx=d*(39-recoil);
            mail_line(c,x+dx,SJ_LOW-SJ_HAT-7,x+dx+6*d,SJ_LOW-SJ_HAT-14,2,PO_INK);
            mail_line(c,x+dx,SJ_LOW-SJ_HAT,x+dx+9*d,SJ_LOW-SJ_HAT,2,PO_GOLD);
        }
    }
    if (spring==3) {
        mail_badge(c,top,stacked?330:346,60);
        mail_badge(c,base,stacked?330:314,82);
        if (stacked) {
            for (int d=-1;d<=1;d+=2)
                mail_line(c,330+13*d,71,330+23*d,71,2,ready?PO_TEAL:PO_WOOD);
        }
        return;
    }
    mail_badge(c,top,stacked?313:324,60);
    mail_badge(c,base,313,82);
    if (spring==5) {
        mail_label(c,5,350,70,3,PO_INK);
        return;
    }
    mail_up(c,349,71,ready?PO_MINT:PO_GOLD);
    for (int i=0;i<11;++i) {
        int tx=x+6*i, ty=181-i*7;
        if (ready) mail_line(c,tx,ty,tx+6,ty-7,2,PO_TEAL);
        else mail_dot(c,tx,ty,2,PO_INK);
    }
    mail_up(c,x+61,110,ready?PO_MINT:PO_GOLD);
    if (!stacked && !g->mail.launched) {
        /* The rider is being invited onto the base, not to open another net. */
        mail_badge(c,top,x+SJ_MAIL_STEP,202);
        mail_direction(c,x+SJ_MAIL_STEP/2+5,202,-1,mail_coats[top]);
    }
}

static void mail_exchange(canvas_t c, const sj_game_t *g)
{
    bool crossing=g->mail.swap==1;
    unsigned completed=g->mail.round-(crossing?1u:0u);
    mail_rect(c,323,24,5,30,PO_WOOD);
    mail_rect(c,354,24,5,30,PO_WOOD);
    mail_panel(c,307,45,68,53,crossing?PO_GOLD:PO_PAPER);
    /* Keep the right sign clear of both the D and F mailboxes. Its three
     * segments track the exchanges independently from the postal stamps. */
    for (int d=-1;d<=1;d+=2) {
        int y=66-d*6;
        mail_line(c,342,y,363,y,2,PO_INK);
        mail_line(c,352+d*11,y,352+d*5,y-d*6,2,PO_INK);
    }
    for (unsigned i=0;i<3;++i) {
        int x=315+(int)i*18;
        mail_round(c,x,82,16,9,4,PO_INK);
        mail_round(c,x+2,84,12,5,2,i<completed?PO_MINT:i==completed?PO_GOLD:PO_PAPER);
    }
    if (completed==3) paint(c,ART_on,312,54);
    else mail_label(c,SJ_MAX+completed,324,66,3,PO_INK);
    unsigned urgent=g->count<=3?0:1;
    if (!crossing && g->mail.rescuer && g->mail.round<=2 &&
        g->mail.pos[urgent]==4 && !g->mail.flight[urgent]) {
        /* Keep the new D operator visible while other letters are catching up.
         * Only show the new assignments on the floor once the round begins. */
        int x=mail_x(4);
        mail_panel(c,x-30,108,60,32,PO_GOLD);
        mail_label(c,3,x-14,124,2,PO_INK);
        mail_badge(c,g->mail.rescuer-1,x+12,124);
    }
    if (!crossing) return;
    unsigned pairs=sj_mail_pairs(g,g->mail.round);
    /* The middle crossing invites the right player to jump instead. */
    int to_left=g->mail.round==2?126:151, to_right=g->mail.round==2?151:126;
    for (unsigned pad=1;pad<=SJ_MAX;++pad) {
        unsigned seat=sj_mail_owner(g,pad);
        if (sj_mail_target(g,seat)!=pad) continue;
        int x=mail_x(pad);
        int drop=pad==SJ_MAX?16:0; /* Clear F's lowered mail slot. */
        if (g->mail.rescuer && g->mail.round==2) {
            /* A rescue can turn two short crossings into a long run. Use
             * the actual distance, never the pre-planned pair arrows. */
            if (pad==4) mail_panel(c,x-17,113,35,68,PO_GOLD);
            if (sj_mail_pad(g,seat)==(int)pad) paint(c,ART_on,x-12,134+drop);
            else {
                mail_badge(c,seat,x,131+drop);
                int dx=x-g->players[seat].x/SJ_SUB;
                if (dx>SJ_MAIL_RADIUS) mail_direction(c,x,161+drop,1,mail_coats[seat]);
                else if (dx< -SJ_MAIL_RADIUS) mail_direction(c,x,161+drop,-1,mail_coats[seat]);
            }
            continue;
        }
        /* Stationary teammates get the same arrival check as the runners,
         * but only the actual crossing pairs are linked by coloured arrows. */
        if (sj_mail_pad(g,seat)==(int)pad) {
            paint(c,ART_on,x-12,127+drop);
            continue;
        }
        mail_badge(c,seat,x,139+drop);
        unsigned bit=1u<<(pad-1);
        if (pairs&bit) mail_direction(c,x+SJ_MAIL_STEP/2,to_left,-1,mail_coats[seat]);
        else if ((pairs<<1)&bit) mail_direction(c,x-SJ_MAIL_STEP/2,to_right,1,mail_coats[seat]);
    }
}

/* Oversize airmail. The red twine, heavy lid and windmill seal remain
 * recognizable both on the rider's hat and when the parcel is dropped. */
static void mail_box(canvas_t c, int x, int y)
{
    /* At the last bumper the rider can land almost against the wall. */
    if (x<31) x=31;
    if (x>SJ_SIZE-32) x=SJ_SIZE-32;
    mail_panel(c,x-28,y-19,57,41,PO_RGB(0xe9954a));
    mail_rect(c,x-25,y-10,50,7,PO_WOOD);
    mail_round(c,x-30,y-22,61,17,6,PO_INK);
    mail_round(c,x-27,y-19,55,11,3,PO_GOLD);
    mail_rect(c,x-24,y-18,48,3,PO_PAPER);
    mail_rect(c,x-17,y-19,8,38,PO_RED);
    mail_rect(c,x-14,y-19,2,38,PO_PAPER);
    mail_line(c,x-13,y-21,x-21,y-28,3,PO_INK);
    mail_line(c,x-13,y-21,x-5,y-28,3,PO_INK);
    mail_line(c,x-13,y-21,x-21,y-28,1,PO_RED);
    mail_line(c,x-13,y-21,x-5,y-28,1,PO_RED);
    mail_round(c,x+1,y-4,22,21,4,PO_PAPER);
    mail_stamp(c,0,x+12,y+6,true);
}

static void mail_carriage(canvas_t c,sj_hook_t h,bool held,bool parked)
{
    int x=h.x,y=PO_TROLLEY;
    if (parked) {
        mail_panel(c,x-16,y-11,33,23,PO_PAPER);
        for (int d=-1;d<=1;d+=2) mail_rect(c,x+4*d-2,y-5,4,11,PO_INK);
        return;
    }
    mail_panel(c,x-16,y-11,33,23,held?PO_MINT:PO_GOLD);
    mail_line(c,x-7*h.dir,y,x+7*h.dir,y,2,PO_INK);
    for (int d=-1;d<=1;d+=2)
        mail_line(c,x+2*h.dir,y+5*d,x+7*h.dir,y,2,PO_INK);
}

/* Both springs compress near the end of travel. The moving chevrons and
 * the jaws share the trolley's actual direction and position. */
static void mail_trolley(canvas_t c, sj_hook_t h, bool held, bool parked)
{
    int x=h.x, y=PO_TROLLEY;
    mail_round(c,h.left-11,y-7,h.right-h.left+23,15,6,PO_INK);
    mail_rect(c,h.left-6,y-5,h.right-h.left+13,2,PO_PAPER);
    for (int i=h.left+(x-h.left)%22; !parked && i<=h.right; i+=22) {
        for (int side=-1;side<=1;side+=2)
            mail_line(c,i-2*h.dir,y+side*3+1,i+2*h.dir,y+1,1,held?PO_MINT:PO_GOLD);
    }
    for (int d=-1;d<=1;d+=2) {
        int end=d<0?h.left:h.right;
        int gap=(end-x)*d;
        int stroke=gap<24?gap:24;
        mail_round(c,end+15*d-4,y-11,9,23,3,PO_INK);
        mail_rect(c,end+15*d-2,y-8,5,17,PO_RED);
        for (int pass=2;pass;--pass) {
            int prev=end+10*d, py=y;
            for (int j=1;j<=6;++j) {
                int at=end+d*(10-(stroke+3)*j/6);
                int z=j==6?y:y+(j%2?5:-5);
                mail_line(c,prev,py,at,z,pass==2?2:0,pass==2?PO_INK:PO_GOLD);
                prev=at;
                py=z;
            }
        }
    }
    for (int d=-1;d<=1;d+=2) {
        int tip=x+d*(held?9:19);
        mail_line(c,x+d*5,y+8,tip,y+18,4,PO_INK);
        mail_line(c,tip,y+18,tip-d*4,y+24,4,PO_INK);
        mail_line(c,x+d*5,y+8,tip,y+18,2,PO_PAPER);
        mail_line(c,tip,y+18,tip-d*4,y+24,2,held?PO_MINT:PO_RED);
    }
    if (!held) mail_carriage(c,h,false,parked);
}

/* Project a release now onto the original carrier's shoulder, then
 * show the catch interval and travel direction beneath the crowd. */
static void mail_catch(canvas_t c, const sj_game_t *g, int rail, sj_hook_t h)
{
    const sj_parcel_t *box=&g->mail.parcel;
    unsigned base=sj_parcel_base(g,box->leg);
    int dir=box->swing?box->swing:h.dir;
    int target=h.landing, carrier=g->players[base].x/SJ_SUB;
    bool settle=box->mode==SJ_BOX_SETTLE;
    bool crossed=h.clear;
    /* An unsafe release can point past the right edge. The last crew
     * can also brake right at A, where the left stop needs room. */
    if (target>SJ_SIZE-SJ_BODY-1) target=SJ_SIZE-SJ_BODY-1;
    int left=target-SJ_BODY, right=target+SJ_BODY;
    if (left<5) left=5;
    if (crossed && right>rail) right=rail;
    int feet=g->players[sj_parcel_top(g,box->leg)].y/SJ_SUB;
    int shoulder=SJ_LOW-SJ_HAT;
    uint16_t path=crossed?PO_TEAL:PO_RED;
    for (int i=1; i<=10; ++i) {
        int dy=(shoulder-feet)*i*i/100;
        if (dy>5) mail_dot(c,box->x+(target-box->x)*i/10,feet+dy,2,path);
    }
    if (!settle)
        for (int dot=SJ_LOW-6;dot>shoulder;dot-=11)
            mail_dot(c,target,dot,2,path);
    int y=PO_PAD_Y;
    mail_round(c,left,y-11,right-left,22,10,PO_INK);
    mail_round(c,left+3,y-8,right-left-6,16,7,h.aligned?PO_MINT:crossed?PO_PAPER:PO_RED);
    if (settle) {
        /* The shadow stops at impact. Two end stops replace the running
         * arrows until both players brake, never a premature check. */
        for (int j=0;j<2;++j) {
            int end=j?right:left;
            mail_round(c,end-4,y-14,9,29,3,PO_INK);
            mail_rect(c,end-2,y-11,5,23,PO_GOLD);
        }
    } else if (h.aligned) {
        paint(c,ART_on,carrier-12,y-36);
    } else if (crossed) {
        for (int x=left+9;x<right-6;x+=13) {
            for (int d=-1;d<=1;d+=2)
                mail_line(c,x-2*dir,y+4*d,x+2*dir,y,1,PO_TEAL);
        }
    } else {
        mail_line(c,target-5,y-5,target+5,y+5,2,PO_PAPER);
        mail_line(c,target+5,y-5,target-5,y+5,2,PO_PAPER);
    }
    /* The exact shadow and both prints remain visible below the sprites,
     * even with the rider descending onto a crowd of waiting hats. */
    for (int d=-1;d<=1;d+=2) {
        int x=carrier+d*7;
        int dy=settle?0:d*2;
        mail_round(c,x-6,y-10+dy,13,21,5,PO_INK);
        mail_round(c,x-4,y-8+dy,9,10,4,mail_coats[base]);
        mail_round(c,x-3,y+4+dy,7,5,2,mail_coats[base]);
    }
    if (box->swing && box->run) {
        int streak=3+2*box->run;
        for (int d=-1;d<=1;d+=2)
            mail_line(c,carrier-dir*16,y+d*4,carrier-dir*(16+streak),y+d*4,1,PO_INK);
    }
}

/* A tag follows the next carrier wherever they choose to wait. Keep the
 * rider slot empty if this leg shares the active rider. */
static void mail_waiting(canvas_t c, const sj_game_t *g)
{
    const sj_parcel_t *box=&g->mail.parcel;
    unsigned next=box->leg+1;
    if (next>=sj_parcel_legs(g)) return;
    unsigned base=sj_parcel_base(g,next), top=sj_parcel_top(g,next);
    /* A small team may both operate this reel and receive the parcel.
     * Show their hats only on the reel until the rider detaches. */
    sj_reel_t r=sj_parcel_reel(g);
    if (r.visible && r.base==base) return;
    bool shared=top==sj_parcel_top(g,box->leg);
    int x=g->players[base].x/SJ_SUB;
    int rail=SJ_SUB*sj_parcel_bar(g,next);
    bool waiting=g->players[base].x>rail && g->players[base].contact==SJ_GROUND &&
                 (shared || (g->players[top].support==(int)base &&
                             g->players[top].x>rail));
    /* Keep the next pair on the sign only when their tag would cover
     * the parcel. During braking the box rides above a fixed shadow. */
    int rider_x=box->mode==SJ_BOX_SETTLE ?
        g->players[sj_parcel_top(g,box->leg)].x/SJ_SUB : box->x;
    int badge_x=x+(waiting||shared?0:10);
    if (badge_x>rider_x-46 && x<rider_x+46) return;
    if (!shared) mail_badge(c,top,badge_x,145);
    mail_badge(c,base,x,167);
    if (waiting) paint(c,ART_chevron,x-16,181+bob(g->tick/4));
}

/* A hook carries the rider over the taller rail. The carrier still
 * runs under it. Future rails stay folded until handoff. */
static void mail_bar(canvas_t c, const sj_game_t *g, unsigned i, sj_hook_t h)
{
    const sj_parcel_t *box=&g->mail.parcel;
    int x=sj_parcel_bar(g,i);
    if (i!=box->leg) {
        sj_reel_t r=sj_parcel_reel(g);
        if (r.visible && x>r.x-69 && x<r.x+69) return;
    }
    if (i<box->leg || (i==box->leg && box->gate)) {
        paint(c,ART_on,x-12,215);
        return;
    }
    if (i>box->leg) {
        mail_round(c,x-11,223,22,9,4,PO_WOOD);
        mail_round(c,x-7,226,14,3,1,PO_PAPER);
        return;
    }
    int top_y=SJ_HOOK_FEET+7;
    mail_round(c,x-13,top_y,27,273-top_y,5,PO_INK);
    for (int y=top_y+3;y<270;++y)
        for (int j=0;j<21;++j)
            mail_rect(c,x-10+j,y,1,1,((j+y)/7)%2?PO_PAPER:PO_RED);
    mail_dot(c,x,260,4,PO_INK);
    mail_dot(c,x,260,2,PO_GOLD);
    if (box->mode==SJ_BOX_AIR || box->mode==SJ_BOX_HOOK || box->mode==SJ_BOX_SETTLE) {
        mail_catch(c,g,x,h);
    } else if (box->mode==SJ_BOX_CARRY && (!sj_reel_enabled(g) || box->gear)) {
        /* The rider can jump before the hook reaches the pickup side. */
        if (h.x>x)
            for (int dot=PO_TROLLEY+33;dot<=170;dot+=12) mail_dot(c,h.x,dot,2,PO_TEAL);
        mail_up(c,box->x,152,mail_coats[sj_parcel_top(g,i)]);
    }
}

#include "mail_reel.inc"

static void mail_parcel_view(canvas_t c, const sj_game_t *g)
{
    const sj_parcel_t *box=&g->mail.parcel;
    sj_hook_t h=sj_parcel_hook(g);
    bool catching=h.active && (box->mode==SJ_BOX_AIR || box->mode==SJ_BOX_HOOK ||
                                box->mode==SJ_BOX_SETTLE);
    if (h.active) mail_trolley(c,h,box->mode==SJ_BOX_HOOK,sj_reel_enabled(g) && !box->gear);
    unsigned n=sj_parcel_legs(g);
    for (unsigned pad=1;pad<=SJ_MAX;++pad) {
        int x=mail_x(pad);
        /* These are waypoints now. The old net assignments no longer apply. */
        bool home=pad==1, depot=pad==SJ_MAX && !box->leg && box->mode==SJ_BOX_WAIT;
        if (g->lift) {
            mail_pad_view(c,g,pad,0,false);
            continue;
        }
        mail_panel(c,x-31,SJ_LOW,62,32,home||depot?PO_GOLD:PO_RGB(0xf5bd7a));
        mail_round(c,x-31,SJ_LOW-2,62,8,4,PO_INK);
        mail_round(c,x-28,SJ_LOW+1,56,4,2,home?PO_MINT:PO_PAPER);
        if (catching) {
            int carrier=g->players[sj_parcel_base(g,box->leg)].x/SJ_SUB;
            int target=h.landing;
            if ((target>x-60 && target<x+60) || (carrier>x-44 && carrier<x+44)) continue;
        }
        mail_label(c,pad-1,x-(catching&&!home?0:16),PO_PAD_Y,3,PO_INK);
        if (home) {
            for (int j=0;j<4;++j) {
                mail_rect(c,x+1+j*6,SJ_LOW+10,6,12,PO_PAPER);
                mail_rect(c,x+1+j*6,SJ_LOW+10+(j%2)*6,6,6,PO_INK);
            }
        } else if (!catching) {
            mail_direction(c,x+11,PO_PAD_Y,-1,PO_PAPER);
        }
    }
    if (box->mode==SJ_BOX_DONE) return;
    mail_reel(c,g);
    for (unsigned i=0;i<n;++i) mail_bar(c,g,i,h);
    mail_waiting(c,g);
    int x=box->x;
    if (box->mode==SJ_BOX_WAIT || box->mode==SJ_BOX_DROP) {
        bool dropped=box->mode==SJ_BOX_DROP;
        int y=dropped?SJ_LOW-22:173+bob(g->tick/5);
        mail_box(c,x,y);
        if (dropped) {
            /* A player can obscure the whole box on the floor. Keep a
             * remount cue above their head, even while they are standing on it. */
            int at=x<38?38:x>SJ_SIZE-38?SJ_SIZE-38:x;
            int mid=172+bob(g->tick/4);
            mail_panel(c,at-34,mid-28,68,56,PO_GOLD);
            mail_badge(c,sj_parcel_top(g,box->leg),at-15,mid-11);
            mail_badge(c,sj_parcel_base(g,box->leg),at-15,mid+11);
            mail_up(c,at+15,mid,PO_PAPER);
            paint(c,ART_chevron,at-16,mid+28);
        } else if (!h.active) {
            paint(c,ART_chevron,x-16,y-66+bob(g->tick/4));
        }
        /* Floor bracket shows where the supporting player must stand. */
        mail_round(c,x-40,SJ_LOW-4,81,10,4,PO_INK);
        mail_round(c,x-37,SJ_LOW-1,75,4,2,mail_coats[sj_parcel_base(g,box->leg)]);
        return;
    }
    const sj_player_t *rider=&g->players[sj_parcel_top(g,box->leg)];
    if (box->mode==SJ_BOX_SETTLE) x=rider->x/SJ_SUB;
    int y=rider->y/SJ_SUB-77;
    mail_box(c,x,y);
    if (box->mode==SJ_BOX_HOOK) {
        /* Draw the grips and direction in front of the lid at the lower rail. */
        for (int d=-1;d<=1;d+=2) {
            mail_round(c,x+d*9-4,y-11,9,12,4,PO_INK);
            mail_rect(c,x+d*9-2,y-9,5,7,PO_MINT);
        }
        mail_carriage(c,h,true,false);
    }
    if (box->gate && box->mode==SJ_BOX_CARRY) {
        mail_direction(c,x-43,y-25,-1,PO_MINT);
    }
}

/* Keep the active pair and the next input on the glass. The two rows
 * replace the stamp board only while the load is in play. */
static void mail_catch_prompt(canvas_t c,const sj_game_t *g)
{
    const sj_parcel_t *b=&g->mail.parcel;
    unsigned base=sj_parcel_base(g,b->leg), top=sj_parcel_top(g,b->leg);
    sj_hook_t h=sj_parcel_hook(g);
    bool landed=b->mode==SJ_BOX_SETTLE, flying=b->swing!=0;
    int at=g->players[base].x/SJ_SUB, bar=sj_parcel_bar(g,b->leg);
    const char *below=landed?"松方向站稳":flying?"接住就松手":
                      h.aligned?"站稳别动":at>=bar?"到杆左停住":
                      at<h.left-SJ_BODY?"往右靠近杆":"站稳等绿灯";
    const char *above=landed?"等杆打勾":flying?"落回原搭档":
                      h.aligned?"再点跳落下":"松开等绿灯";
    mail_panel(c,126,4,228,74,h.aligned?PO_MINT:PO_PAPER);
    mail_badge(c,top,153,24);
    mail_badge(c,base,153,57);
    ui_label(c,258,24,above,PO_INK);
    ui_label(c,258,57,below,PO_INK);
}

/* Build the local signal overlay from the same authoritative occupancy as
 * the mail, never from keyboard state or elapsed presentation time. */
static void mail_view(canvas_t c, const sj_game_t *g, unsigned focus)
{
    mail_backdrop(c,g->tick);
    if (sj_mail_cross(g)) {
        cross_view(c,g);
        return;
    }
    const sj_parcel_t *b=&g->mail.parcel;
    if (g->mail.returning && (b->mode==SJ_BOX_HOOK || b->swing || b->mode==SJ_BOX_SETTLE)) {
        mail_catch_prompt(c,g);
    } else {
        mail_board(c,g);
        for (unsigned pad=1;pad<=SJ_MAX;++pad) mail_slot(c,g,pad);
    }
    if (g->mail.returning) {
        mail_parcel_view(c,g);
        return;
    }
    unsigned spring=sj_mail_spring(g);
    bool swap=g->mail.swap==1;
    unsigned occupied=0, reserved=0;
    int remaining[SJ_MAX+1]={0};
    for (unsigned i=0;i<SJ_LETTERS;++i) {
        int pad=g->mail.pos[i], end=(int)sj_mail_end(g,i);
        if (!end || pad==PO_SEALED) continue;
        /* Pending letters still need their full route. In flight, the
         * source is already free and the destination is reserved. */
        if (!pad) pad=(int)sj_mail_start(g,i);
        else if (!g->mail.flight[i]) occupied|=1u<<pad;
        else {
            if (pad==end) continue;
            pad=(int)sj_mail_destination(g,i);
            reserved|=1u<<pad;
        }
        for (; pad<=end; ++pad) ++remaining[pad];
    }
    int charge[SJ_MAX+1]={0};
    for (unsigned i=0;i<g->count;++i) {
        int pad=sj_mail_pad(g,i);
        if (pad) charge[pad]=g->mail.net[i];
    }
    unsigned next=swap?sj_mail_target(g,focus):0;
    for (unsigned pad=1;!swap && pad<=SJ_MAX;++pad) {
        if (sj_mail_owner(g,pad)==focus && remaining[pad]!=0) {
            next=pad;
            break;
        }
    }
    if (spring && next==spring+1) next=0;
    if (g->mail.bounce && (focus==sj_mail_owner(g,3) || focus==sj_mail_owner(g,4))) next=0;
    for (unsigned pad=1;pad<=SJ_MAX;++pad) {
        bool highlight=pad==next && sj_mail_pad(g,focus)!=(int)pad;
        mail_pad_view(c,g,pad,remaining[pad],highlight);
        if (g->lift) continue;
        if (g->level==SJ_MAIL_RETURN && pad<SJ_MAX) {
            int mid=mail_x(pad)+SJ_MAIL_STEP/2;
            uint16_t color=(occupied&(1u<<pad)) ? PO_PAPER : PO_RGB(0xe9a868);
            for (int j=-5;j<=5;++j)
                mail_rect(c,mid+1-(j<0?-j:j),PO_PAD_Y+j,3,1,color);
        }
        if (highlight && spring!=3) {
            int delta=mail_x(pad)-g->players[focus].x/SJ_SUB;
            int toward=delta<0?-1:1;
            if (delta*toward>SJ_MAIL_STEP-16)
                mail_direction(c,mail_x(pad)-toward*36,SJ_LOW-20,toward,PO_GOLD);
        }
        bool holding=(occupied & (1u<<pad))!=0;
        if (g->mail.bounce && pad==3) continue;
        if (holding || charge[pad] || (reserved & (1u<<pad)))
            mail_net_at(c,mail_x(pad),PO_NET,charge[pad],holding);
    }
    if (g->level==SJ_MAIL_LINE) mail_switches(c,g,spring,charge);
    if (g->level==SJ_MAIL) mail_exchange(c,g);
    if (sj_mail_express(g)) mail_bag(c,g);
    for (unsigned i=0;i<SJ_LETTERS && !swap && !spring;++i) {
        int pad=g->mail.pos[i];
        if (!pad || pad>SJ_MAX || g->mail.flight[i]) continue;
        if (g->mail.bounce && pad==3) continue;
        if (g->level==SJ_MAIL && pad==(int)sj_mail_stop(g,i)) continue;
        if (g->level==SJ_MAIL_LINE && pad==5 && charge[6]!=SJ_NET_TICKS) continue;
        bool posting=pad==(int)sj_mail_end(g,i);
        int target=pad+1;
        if (g->level==SJ_MAIL_LINE && g->count==3 && (pad==1 || pad==3)) {
            /* Prefer the nearer net. Once released, the long throw
             * follows the latched destination, even if a new net opens. */
            bool short_net=charge[target]==SJ_NET_TICKS;
            bool long_net=sj_mail_destination(g,i)==(unsigned)pad+2;
            if (!short_net)
                cross_path(c,PO_TEAL,mail_x(pad),PO_LETTER,mail_x(pad+2),PO_LETTER,86,long_net);
            if (!long_net)
                cross_path(c,PO_TEAL,mail_x(pad),PO_LETTER,mail_x(target),PO_LETTER,35,short_net);
            continue;
        }
        bool receiver=posting || (target>=1 && target<=SJ_MAX && charge[target]==SJ_NET_TICKS &&
                                 !((occupied|reserved)&(1u<<target)));
        mail_path(c,mail_x(pad),posting?mail_slot_y(pad):0,
                  receiver && charge[pad]==SJ_NET_TICKS);
    }
    for (unsigned i=0;i<SJ_LETTERS;++i) {
        unsigned pad=g->mail.pos[i];
        if (pad && pad<=SJ_MAX) mail_send(c,g,i);
    }
    if (g->level==SJ_MAIL_RETURN) mail_reel(c,g);
}

/* A rider occupies the normal overhead marker's space. At the left wall
 * there may not be room even for the grassland's right-pointing sprite. */
static void mail_side_marker(canvas_t c, const sj_game_t *g, int x, int y)
{
    bool left=x>=55, right=x<=SJ_SIZE-55;
    if (g->mail.returning && !g->mail.parcel.gate && y>248 && y<320) {
        int dx=sj_parcel_bar(g,g->mail.parcel.leg)-x;
        if (dx<0 && dx>-68) left=false;
        if (dx>0 && dx<68) right=false;
    }
    for (unsigned i=0;i<g->count;++i) {
        int dx=g->players[i].x/SJ_SUB-g->camera-x, dy=sj_screen_feet(g,i)-y;
        if (dy<=-SJ_HAT || dy>=SJ_HAT) continue;
        if (dx<0 && dx>-SJ_MAIL_STEP) left=false;
        if (dx>0 && dx<SJ_MAIL_STEP) right=false;
    }
    if (left) {
        paint(c,ART_beside,x-52+bob(g->tick/4),y-44);
    } else if (right) {
        int edge=x+48+bob(g->tick/4);
        for (int i=-15;i<=15;++i) {
            int w=18-(i<0?-i:i);
            mail_rect(c,edge-w,y-25+i,w+1,1,PO_INK);
            if (w>7) mail_rect(c,edge-w+4,y-25+i,w-6,1,PO_GOLD);
        }
    } else {
        /* In a tight crowd, mark the owner's feet instead of a neighbour. */
        mail_round(c,x-17,y-2,34,7,3,PO_INK);
        mail_round(c,x-15,y,30,3,1,PO_GOLD);
    }
}
#undef PO_RGB
