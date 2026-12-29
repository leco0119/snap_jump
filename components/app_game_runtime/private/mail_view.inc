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
    PO_SLOT = 75, PO_LETTER = 208, PO_NET = 226, PO_SEALED = SJ_MAX + 1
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
    mail_label(c,SJ_MAX+seat,x,y,2,PO_INK);
}

/* Rightmost pair picks up first. The two numbers always read as the people
 * on screen: rider above, supporting player below. */
static void mail_pairs(canvas_t c, const sj_game_t *g)
{
    const sj_parcel_t *box=&g->mail.parcel;
    unsigned n=sj_parcel_legs(g);
    for (unsigned i=0;i<n;++i) {
        int x=256+18*((int)n-1-2*(int)i);
        if (i<box->leg || box->mode==SJ_BOX_DONE) {
            paint(c,ART_on,x-12,59);
            continue;
        }
        if (i==box->leg) {
            mail_round(c,x-16,48,33,47,6,PO_GOLD);
            for (int j=0;j<12;++j) {
                mail_rect(c,x-11+j,97+j,23-2*j,1,PO_INK);
                if (j<8) mail_rect(c,x-7+j,97+j,15-2*j,1,PO_GOLD);
            }
        }
        mail_badge(c,sj_parcel_top(g,i),x,60);
        mail_badge(c,sj_parcel_base(g,i),x,82);
    }
}

static void mail_board(canvas_t c, const sj_game_t *g)
{
    /* The first lesson reserves B for the first group's slot. In the last
     * lesson keep both ends clear even before the left-hand slot opens. */
    bool groups=g->level==SJ_FIRST_MAIL, turnaround=g->level==SJ_MAIL_RETURN;
    bool springs=g->level==SJ_MAIL_LINE;
    int w=groups||springs?76:turnaround?238:194;
    int x=groups?12:springs?128:turnaround?(SJ_SIZE-w)/2:20;
    mail_rect(c,x+16,24,5,26,PO_WOOD);
    mail_rect(c,x+w-21,24,5,26,PO_WOOD);
    mail_panel(c,x,45,w,53,PO_PAPER);
    int center=x+(groups||springs?w/2:43);
    mail_round(c,center-32,53,64,37,5,PO_INK);
    mail_label(c,7,center-19,71,3,PO_PAPER);
    mail_rect(c,center-6,70,12,3,PO_GOLD);
    mail_label(c,SJ_MAX+g->level-SJ_FIRST_MAIL,center+19,71,3,PO_PAPER);
    if (groups || springs) return;
    bool back=g->mail.returning;
    if (turnaround)
        mail_direction(c,x+w-27,71,back?-1:1,back?PO_MINT:PO_GOLD);
    if (back) {
        mail_pairs(c,g);
        return;
    }
    int n=0;
    while (n<SJ_LETTERS && sj_mail_end(g,n)) ++n;
    int rack=x+135;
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

/* Leave room for the last high switch, without moving the F pad itself. */
static int mail_slot_offset(const sj_game_t *g)
{
    return g->level==SJ_MAIL_LINE?20:0;
}

/* A shared box stays open until all its stamps are in. The two-way route
 * leaves the old box on screen, raising its flag once the reply is issued. */
static void mail_slot(canvas_t c, const sj_game_t *g, unsigned pad)
{
    int x=mail_x(pad)+mail_slot_offset(g);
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
        done=g->mail.returning && (pad==SJ_MAX || g->mail.parcel.mode==SJ_BOX_DONE);
        open=g->mail.returning && !done;
    }
    mail_rect(c,x-17,24,5,31,PO_WOOD);
    mail_rect(c,x+12,24,5,31,PO_WOOD);
    mail_panel(c,x-30,48,60,58,open?PO_RED:done?PO_TEAL:PO_RGB(0xb58974));
    mail_round(c,x-33,43,66,17,7,PO_INK);
    mail_round(c,x-30,46,60,11,4,open?PO_RGB(0xff8863):PO_PAPER);
    if (g->level==SJ_FIRST_MAIL) {
        mail_stamp(c,letter,x,51,false);
        int start=mail_x(sj_mail_start(g,letter));
        mail_round(c,start-29,386,x-start+58,4,2,done?PO_MINT:mail_seals[letter]);
    }
    if (g->mail.returning && pad==SJ_MAX) {
        mail_round(c,x+24,20,6,48,3,PO_INK);
        mail_round(c,x+27,20,25,21,4,PO_INK);
        mail_rect(c,x+30,23,19,15,PO_RED);
        mail_dot(c,x+39,30,4,PO_PAPER);
    }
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
    mail_panel(c,x-31,SJ_LOW,62,40,face);
    mail_round(c,x-31,SJ_LOW-2,62,12,5,PO_INK);
    if (swapping && !assigned) {
        mail_round(c,x-28,SJ_LOW+1,56,6,2,PO_WOOD);
        mail_label(c,pad-1,x,SJ_LOW+24,2,PO_WOOD);
        return;
    }
    mail_round(c,x-28,SJ_LOW+1,56,6,2,mail_coats[seat]);
    if (g->lift) {
        for (int i=0;i<8;++i) {
            mail_rect(c,x-24+i*6,SJ_LOW+14,6,12,PO_PAPER);
            mail_rect(c,x-24+i*6,SJ_LOW+14+(i%2)*6,6,6,PO_INK);
        }
        mail_rect(c,x-24,SJ_LOW+30,(int)g->charge*48/SJ_CHARGE,4,PO_TEAL);
        return;
    }
    mail_label(c,pad-1,x-15,SJ_LOW+24,2,PO_INK);
    /* The small coloured seat label stays visible when its owner is away. */
    mail_badge(c,seat,x+14,SJ_LOW+23);
    for (int j=0;!swapping && j<remaining;++j)
        mail_dot(c,x+8*j-4*(remaining-1),SJ_LOW+4,2,PO_INK);
    if (highlight) paint(c,ART_chevron,x-16,SJ_LOW-54+bob(g->tick/4));
}

/* Both ends light up only at full extension. The mesh expands without
 * covering the focused player's marker at y=257 or the hat below it. */
static void mail_net(canvas_t c, int x, int ticks, bool carrying)
{
    bool ready=ticks==SJ_NET_TICKS;
    int r=12+ticks*15/SJ_NET_TICKS;
    if (carrying && r<20) r=20;
    int drop=carrying?21:16;
    uint16_t mesh=ready?PO_MINT:PO_PAPER;
    for (int j=0;j<drop;++j) {
        int w=r*(drop*drop-j*j)/(drop*drop);
        mail_rect(c,x-w,PO_NET+j,2*w+1,1,PO_INK);
        if (w>=3) mail_rect(c,x-w+2,PO_NET+j,2*w-3,1,mesh);
    }
    for (int i=-1;i<=1;i+=2) {
        mail_line(c,x-i*r/2,PO_NET+3,x+i*r/4,PO_NET+drop-4,1,ready?PO_TEAL:PO_RGB(0xe4ac70));
    }
    mail_round(c,x-r-2,PO_NET-4,2*r+5,9,4,PO_INK);
    mail_rect(c,x-r,PO_NET-1,2*r+1,3,ready?PO_MINT:PO_GOLD);
    mail_dot(c,x-r,PO_NET,3,ready?PO_MINT:PO_GOLD);
    mail_dot(c,x+r,PO_NET,3,ready?PO_MINT:PO_GOLD);
}

static int mail_arc(int step, bool posting)
{
    if (posting) return PO_LETTER-(PO_LETTER-PO_SLOT)*step/SJ_FLIGHT;
    return PO_LETTER-4*64*step*(SJ_FLIGHT-step)/(SJ_FLIGHT*SJ_FLIGHT);
}

static void mail_path(canvas_t c, int x, int dx, bool posting, bool ready)
{
    uint16_t color=ready?PO_TEAL:PO_INK;
    /* Stop before the box's lower rim so its station letter remains readable. */
    int last=SJ_FLIGHT-1;
    while (posting && mail_arc(last,true)<112) --last;
    for (int t=1;t<last;++t) {
        int tx=x+dx*t/SJ_FLIGHT, ty=mail_arc(t,posting);
        if (ready) mail_line(c,tx,ty,x+dx*(t+1)/SJ_FLIGHT,mail_arc(t+1,posting),2,color);
        else mail_dot(c,tx,ty,2,color);
    }
    int tip=x+dx*last/SJ_FLIGHT, y=mail_arc(last,posting);
    mail_line(c,tip,y,tip-(posting?7:10),y+(posting?10:-7),2,color);
    mail_line(c,tip,y,tip+(posting?7:4),y+(posting?10:-11),2,color);
}

static void mail_send(canvas_t c, const sj_game_t *g, unsigned i)
{
    unsigned pad=g->mail.pos[i];
    bool posting=pad==sj_mail_end(g,i);
    int dx=posting?mail_slot_offset(g):SJ_MAIL_STEP;
    int step=g->mail.flight[i]?SJ_FLIGHT-g->mail.flight[i]:0;
    int x=mail_x(pad)+dx*step/SJ_FLIGHT;
    int y=mail_arc(step,posting);
    if (step && !posting) {
        mail_line(c,x-33,y-5,x-27,y-5,1,PO_PAPER);
        mail_line(c,x-38,y+2,x-27,y+2,1,PO_PAPER);
    }
    paint(c,ART_letter,x-22,y-18);
    mail_stamp(c,i,x,y+2,false);
}

/* A raised target sits at the centre of each actual collision interval.
 * A dotted track means form the stack first. Solid green means release. */
static void mail_switches(canvas_t c, const sj_game_t *g, unsigned spring, const int *charge)
{
    for (unsigned pad=1;pad<SJ_MAX;pad+=2) {
        int x=mail_x(pad)+SJ_MAIL_STEP/2;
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
            if (pad!=5 || sign<0) mail_dot(c,x+sign*flare,68,3,PO_PAPER);
            mail_dot(c,x+sign*20,48,2,PO_GOLD);
        }
    }
    /* The second sign switches between a shoulder diagram and a handoff. */
    mail_rect(c,292,24,5,28,PO_WOOD);
    mail_rect(c,331,24,5,28,PO_WOOD);
    mail_panel(c,276,43,76,56,PO_PAPER);
    if (!spring) {
        if (g->mail.pos[0]==PO_SEALED) paint(c,ART_on,302,59);
        else {
            mail_stamp(c,0,297,71,false);
            mail_direction(c,326,71,1,PO_GOLD);
        }
        return;
    }
    unsigned base=sj_mail_owner(g,spring), top=sj_mail_owner(g,spring+1);
    const sj_player_t *p=&g->players[top];
    bool stacked=p->contact==SJ_SHOULDER && p->support==(int)base;
    bool ready=stacked && charge[spring]==SJ_NET_TICKS;
    mail_badge(c,top,297,60);
    mail_badge(c,base,297,82);
    mail_up(c,329,71,ready?PO_MINT:PO_GOLD);
    int x=mail_x(spring);
    for (int i=0;i<11;++i) {
        int tx=x+3*i, ty=181-i*8;
        if (ready) mail_line(c,tx,ty,tx+3,ty-8,2,PO_TEAL);
        else mail_dot(c,tx,ty,2,PO_INK);
    }
    mail_up(c,x+SJ_MAIL_STEP/2-6,110,ready?PO_MINT:PO_GOLD);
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
    mail_rect(c,333,24,5,30,PO_WOOD);
    mail_rect(c,364,24,5,30,PO_WOOD);
    mail_panel(c,317,45,68,53,crossing?PO_GOLD:PO_PAPER);
    /* Keep the right sign clear of both the D and F mailboxes. Its three
     * segments track the exchanges independently from the postal stamps. */
    for (int d=-1;d<=1;d+=2) {
        int y=66-d*6;
        mail_line(c,352,y,373,y,2,PO_INK);
        mail_line(c,362+d*11,y,362+d*5,y-d*6,2,PO_INK);
    }
    for (unsigned i=0;i<3;++i) {
        int x=325+(int)i*18;
        mail_round(c,x,82,16,9,4,PO_INK);
        mail_round(c,x+2,84,12,5,2,i<completed?PO_MINT:i==completed?PO_GOLD:PO_PAPER);
    }
    if (completed==3) paint(c,ART_on,322,54);
    else mail_label(c,SJ_MAX+completed,334,66,3,PO_INK);
    if (!crossing) return;
    unsigned pairs=sj_mail_pairs(g,g->mail.round);
    /* The middle crossing invites the right player to jump instead. */
    int to_left=g->mail.round==2?126:151, to_right=g->mail.round==2?151:126;
    for (unsigned pad=1;pad<=SJ_MAX;++pad) {
        unsigned seat=sj_mail_owner(g,pad);
        if (sj_mail_target(g,seat)!=pad) continue;
        int x=mail_x(pad);
        /* Stationary teammates get the same arrival check as the runners,
         * but only the actual crossing pairs are linked by coloured arrows. */
        if (sj_mail_pad(g,seat)==(int)pad) {
            paint(c,ART_on,x-12,127);
            continue;
        }
        mail_badge(c,seat,x,139);
        unsigned bit=1u<<(pad-1);
        if (pairs&bit) mail_direction(c,x+SJ_MAIL_STEP/2,to_left,-1,mail_coats[seat]);
        else if ((pairs<<1)&bit) mail_direction(c,x-SJ_MAIL_STEP/2,to_right,1,mail_coats[seat]);
    }
}

/* Oversize airmail. The red twine, heavy lid and windmill seal remain
 * recognizable both on the rider's hat and when the parcel is dropped. */
static void mail_box(canvas_t c, int x, int y)
{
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

/* The rider's feet must cross above the striped rail. Its top is y=248;
 * the base can run through the opening below. Future rails stay folded. */
static void mail_bar(canvas_t c, const sj_game_t *g, unsigned i)
{
    const sj_parcel_t *box=&g->mail.parcel;
    int x=sj_parcel_bar(g,i);
    if (i<box->leg || (i==box->leg && box->gate)) {
        paint(c,ART_on,x-12,215);
        return;
    }
    if (i>box->leg) {
        mail_round(c,x-11,223,22,9,4,PO_WOOD);
        mail_round(c,x-7,226,14,3,1,PO_PAPER);
        return;
    }
    mail_round(c,x-13,248,27,25,5,PO_INK);
    for (int y=0;y<19;++y)
        for (int j=0;j<21;++j)
            mail_rect(c,x-10+j,251+y,1,1,((j+y)/7)%2?PO_PAPER:PO_RED);
    mail_dot(c,x,260,4,PO_INK);
    mail_dot(c,x,260,2,PO_GOLD);
    unsigned top=sj_parcel_top(g,i), base=sj_parcel_base(g,i);
    if (box->mode==SJ_BOX_AIR) {
        /* Show the required clearance even when the parcel covers the arc. */
        mail_round(c,x-16,242,33,4,2,PO_TEAL);
    } else if (box->mode!=SJ_BOX_DROP) {
        mail_up(c,x,223,mail_coats[top]);
        if (box->mode==SJ_BOX_CARRY)
            mail_direction(c,x,318,-1,mail_coats[base]);
    }
}

static void mail_parcel_view(canvas_t c, const sj_game_t *g)
{
    const sj_parcel_t *box=&g->mail.parcel;
    unsigned n=sj_parcel_legs(g);
    for (unsigned pad=1;pad<=SJ_MAX;++pad) {
        int x=mail_x(pad);
        /* These are waypoints now. The old net assignments no longer apply. */
        bool home=pad==1, depot=pad==SJ_MAX && !box->leg && box->mode==SJ_BOX_WAIT;
        if (g->lift) {
            mail_pad_view(c,g,pad,0,false);
            continue;
        }
        mail_panel(c,x-31,SJ_LOW,62,40,home||depot?PO_GOLD:PO_RGB(0xf5bd7a));
        mail_round(c,x-31,SJ_LOW-2,62,12,5,PO_INK);
        mail_round(c,x-28,SJ_LOW+1,56,6,2,home?PO_MINT:PO_PAPER);
        mail_label(c,pad-1,x-16,SJ_LOW+24,2,PO_INK);
        if (home) {
            for (int j=0;j<4;++j) {
                mail_rect(c,x+1+j*6,SJ_LOW+17,6,12,PO_PAPER);
                mail_rect(c,x+1+j*6,SJ_LOW+17+(j%2)*6,6,6,PO_INK);
            }
        } else {
            mail_direction(c,x+11,SJ_LOW+23,-1,PO_PAPER);
        }
    }
    if (box->mode==SJ_BOX_DONE) return;
    for (unsigned i=0;i<n;++i) mail_bar(c,g,i);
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
        } else {
            paint(c,ART_chevron,x-16,y-66+bob(g->tick/4));
        }
        /* Floor bracket shows where the supporting player must stand. */
        mail_round(c,x-40,SJ_LOW-4,81,10,4,PO_INK);
        mail_round(c,x-37,SJ_LOW-1,75,4,2,mail_coats[sj_parcel_base(g,box->leg)]);
        return;
    }
    const sj_player_t *rider=&g->players[sj_parcel_top(g,box->leg)];
    int y=rider->y/SJ_SUB-77;
    mail_box(c,x,y);
    if (box->gate && box->mode==SJ_BOX_CARRY) {
        unsigned next=box->leg+1;
        if (next<n) {
            unsigned base=sj_parcel_base(g,next), top=sj_parcel_top(g,next);
            int target=g->players[base].x/SJ_SUB;
            if (g->players[top].support!=(int)base) mail_badge(c,top,target,170);
            paint(c,ART_chevron,target-16,178+bob(g->tick/4));
        }
        mail_direction(c,x-43,y-25,-1,PO_MINT);
    }
}

/* Build the local signal overlay from the same authoritative occupancy as
 * the mail, never from keyboard state or elapsed presentation time. */
static void mail_view(canvas_t c, const sj_game_t *g, unsigned focus)
{
    mail_backdrop(c,g->tick);
    mail_board(c,g);
    for (unsigned pad=1;pad<=SJ_MAX;++pad) mail_slot(c,g,pad);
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
            ++pad;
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
    for (unsigned pad=1;pad<=SJ_MAX;++pad) {
        bool highlight=pad==next && sj_mail_pad(g,focus)!=(int)pad;
        mail_pad_view(c,g,pad,remaining[pad],highlight);
        if (g->lift) continue;
        if (g->level==SJ_MAIL_RETURN && pad<SJ_MAX) {
            int mid=mail_x(pad)+SJ_MAIL_STEP/2;
            uint16_t color=(occupied&(1u<<pad)) ? PO_PAPER : PO_RGB(0xe9a868);
            for (int j=-5;j<=5;++j)
                mail_rect(c,mid+1-(j<0?-j:j),SJ_LOW+24+j,3,1,color);
        }
        if (highlight) {
            int delta=mail_x(pad)-g->players[focus].x/SJ_SUB;
            int toward=delta<0?-1:1;
            if (delta*toward>SJ_MAIL_STEP-16)
                mail_direction(c,mail_x(pad)-toward*36,SJ_LOW-20,toward,PO_GOLD);
        }
        bool holding=(occupied & (1u<<pad))!=0;
        if (holding || charge[pad] || (reserved & (1u<<pad)))
            mail_net(c,mail_x(pad),charge[pad],holding);
    }
    if (g->level==SJ_MAIL_LINE) mail_switches(c,g,spring,charge);
    if (g->level==SJ_MAIL) mail_exchange(c,g);
    for (unsigned i=0;i<SJ_LETTERS && !swap && !spring;++i) {
        int pad=g->mail.pos[i];
        if (!pad || pad>SJ_MAX || g->mail.flight[i]) continue;
        if (g->level==SJ_MAIL && pad==(int)sj_mail_stop(g,i)) continue;
        bool posting=pad==(int)sj_mail_end(g,i);
        int target=pad+1;
        bool receiver=posting || (target>=1 && target<=SJ_MAX && charge[target]==SJ_NET_TICKS &&
                                 !((occupied|reserved)&(1u<<target)));
        mail_path(c,mail_x(pad),posting?mail_slot_offset(g):SJ_MAIL_STEP,posting,
                  receiver && charge[pad]==SJ_NET_TICKS);
    }
    for (unsigned i=0;i<SJ_LETTERS;++i) {
        unsigned pad=g->mail.pos[i];
        if (pad && pad<=SJ_MAX) mail_send(c,g,i);
    }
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
        int dx=g->players[i].x/SJ_SUB-x, dy=g->players[i].y/SJ_SUB-y;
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
