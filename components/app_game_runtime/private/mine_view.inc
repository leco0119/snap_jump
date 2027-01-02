// SPDX-License-Identifier: Apache-2.0
/* The cars have fixed lanes in screen space. Move the scenery and the
 * hazards underneath them, using only the received simulation state. */
#define MN(v) ((((v) >> 8) & 0xf800) | (((v) >> 5) & 0x07e0) | (((v) >> 3) & 31))
enum {
    MN_INK=MN(0x181731), MN_NIGHT=MN(0x282542),
    MN_AMBER=MN(0xffc14f), MN_LIGHT=MN(0xffedac), MN_CYAN=MN(0x71f1db),
    MN_HIT=MN(0xff644e), MN_STEEL=MN(0xa5afd2), MN_GO=MN(0x66f794),
    MN_LAMP_START=84, MN_LAMP_GAP=172,
    MN_AXLE=13, MN_RADIUS=8, MN_STRIP=SJ_MINE_CUE-MN_AXLE-MN_RADIUS
};

/* Horizontal spans, also used for facets and diagonal timber braces. */
static void mine_slab(canvas_t c, int x, int y, int w, int dx, int h, int endw, uint16_t color)
{
    int n=h<0?-h:h, left=dx*256/n, width=(endw-w)*256/n;
    for (int i=0;i<n;++i)
        mail_rect(c,x+i*left/256,y+(h<0?-i:i),w+i*width/256,1,color);
}

static void mine_crystal(canvas_t c, int x, int y, int h, int dir, uint16_t face)
{
    int w=h/5, cap=h/4, d=dir*h/6;
    uint16_t edge=blend(face,MN_NIGHT,9);
    mine_slab(c,x-w,y,2*w,d,-h,2*w,edge);
    mine_slab(c,x-w,y,w,d,-h,w,face);
    mine_slab(c,x-w+d,y-h,2*w,d/2+w,-cap,1,face);
    mine_slab(c,x-w+d,y-h,w,d/2+w,-cap,1,blend(face,PO_PAPER,9));
    mine_slab(c,x-w+d+2,y-h+3,3,-d/2,h/2,1,blend(face,PO_PAPER,9));
}

static void mine_lamp(canvas_t c, int x, int y, uint16_t wall, unsigned checkpoint, const sj_mine_t *m)
{
    bool saved=checkpoint && m->section>=checkpoint;
    bool entering=saved && m->section==checkpoint && m->step<SJ_APPROACH-SJ_MINE_CUE;
    mail_rect(c,x-2,0,4,y,MN_INK);
    for (int r=37;r>=13;r-=6) {
        uint16_t tint=saved?MN_CYAN:checkpoint?MN_STEEL:MN(0xffa849);
        uint16_t glow=blend(tint,wall,(unsigned)(43-r)/(entering?3:checkpoint?8:5));
        mail_dot(c,x,y,r,glow);
    }
    if (checkpoint) {
        mail_round(c,x-21,y-24,43,48,9,MN_INK);
        mail_round(c,x-17,y-20,35,40,6,saved?MN_CYAN:MN_STEEL);
        mail_rect(c,x-18,y-16,37,3,MN_INK);
        mail_rect(c,x-18,y+13,37,3,MN_INK);
        if (!entering) mail_label(c,5+checkpoint,x,y,3,MN_INK);
        else {
            mail_line(c,x-10,y-1,x-3,y+6,3,MN_INK);
            mail_line(c,x-3,y+6,x+10,y-7,3,MN_INK);
            for (int d=-1;d<=1;d+=2) {
                mail_rect(c,x+30*d-4,y,9,3,PO_PAPER);
                mail_dot(c,x+26*d,y-12,2,MN_CYAN);
                mail_dot(c,x+26*d,y+13,2,MN_CYAN);
            }
        }
        return;
    }
    mail_dot(c,x,y-21,6,MN_INK);
    mail_dot(c,x,y-21,3,MN(0xeaa366));
    mail_round(c,x-13,y-17,27,35,6,MN_INK);
    mail_round(c,x-10,y-13,21,26,5,MN_AMBER);
    mail_round(c,x-6,y-11,13,21,5,MN_LIGHT);
    mail_rect(c,x-3,y-9,6,16,PO_PAPER);
    mail_round(c,x-16,y-18,33,7,3,MN_INK);
    mail_rect(c,x-12,y-16,17,2,MN(0xc77b58));
    mail_round(c,x-14,y+12,29,7,3,MN_INK);
    mail_rect(c,x-9,y+14,19,2,MN(0xc77b58));
    for (int j=-1;j<=1;j+=2) {
        mail_rect(c,x+j*22-3,y+j*4,7,2,MN_LIGHT);
        mail_dot(c,x+j*18,y-j*11,1,MN_AMBER);
    }
}

/* The same clock drives scenery, obstacle centres and collision checks.
 * One full beat always travels exactly one coupler, including on a slope. */
static int mine_pixels(const sj_game_t *g, unsigned section, int t)
{
    int interval=sj_mine_interval(g,section);
    return (t*SJ_PITCH+interval/2)/interval;
}

static int mine_origin(const sj_game_t *g, unsigned section)
{
    int offset=0;
    for (unsigned s=1;s<section;++s)
        offset+=mine_pixels(g,s,(int)sj_mine_route(g,s).end);
    return offset;
}

static void mine_cavern(canvas_t c, const sj_game_t *g, int step)
{
    /* Tint the cavern only after the tail clears the last hazard. Use total
     * distance for all parallax layers so that changing sections never
     * resets the moving track or the phase of the wheels. */
    static const uint16_t colors[SJ_MINE_SECTIONS][4]={
        {MN(0x295875),MN(0x6ad7c4),MN(0x70addd),MN(0x83d8ea)},
        {MN(0x453e76),MN(0x69c5c5),MN(0xaf85df),MN(0x788edf)},
        {MN(0x693759),MN(0xdf799c),MN(0xf0af76),MN(0xb784d6)}
    };
    unsigned tick=g->tick, section=g->mine.section;
    unsigned left=sj_mine_route(g,section).end-g->mine.step;
    unsigned fade=SJ_RUNOUT-SJ_DUCK_RADIUS;
    uint16_t palette[4];
    for (int j=0;j<4;++j) {
        palette[j]=colors[section-1][j];
        if (section<SJ_MINE_SECTIONS && left<fade)
            palette[j]=blend(palette[j],colors[section][j],left*16/fade);
    }
    uint16_t wall=palette[0], high=blend(wall,PO_PAPER,14), low=blend(wall,MN_NIGHT,9);
    uint16_t timber=blend(wall,MN_INK,12);
    mail_rect(c,0,0,SJ_SIZE,SJ_RAIL,wall);
    for (int i=step/6/115;i*115-step/6<SJ_SIZE+68;++i) {
        int x=i*115-step/6;
        int depth=101+(i*37)%104;
        mine_slab(c,x-68,SJ_RAIL,177,100,-depth,19,high);
        mine_slab(c,x+6,SJ_RAIL,105,44,-depth,1,blend(high,wall,8));
        mine_slab(c,x-54,0,188,70,96+(i*29)%72,21,low);
    }
    /* A second trestle catches the light deep in the mine. */
    for (int x=-step/5%92;x<SJ_SIZE;x+=92) {
        int y=245-x/7;
        mail_rect(c,x,y,7,70,timber);
        mine_slab(c,x+3,y+3,7,81,61,7,timber);
        for (int j=0;j<92;j+=4)
            mail_rect(c,x+j,y-j/7,4,7,timber);
    }
    for (int i=0;i<42;++i) {
        int x=(i*71+SJ_SIZE-(step/5)%SJ_SIZE)%SJ_SIZE, y=78+(i*53)%205;
        int r=bob(tick/9+i*5);
        if (r>1) {
            mail_rect(c,x-r,y,r*2+1,1,MN(0xbfb0ed));
            mail_rect(c,x,y-r,1,r*2+1,MN(0xbfb0ed));
        } else mail_rect(c,x,y,2,2,MN(0x8e7ec6));
    }
    for (int i=step/4/43;i*43-step/4<SJ_SIZE+66;++i) {
        int x=i*43-step/4;
        mine_slab(c,x-59,0,82,38,53+(i*29)%61,7,MN_NIGHT);
        mine_slab(c,x-66,SJ_RAIL,97,64,-66-(i*31)%52,9,low);
    }
    const uint16_t *gems=palette+1;
    for (int i=step/3/137;i*137+46-step/3<SJ_SIZE+64;++i) {
        int x=i*137+46-step/3, y=SJ_RAIL-19;
        if (x<-64 || x>SJ_SIZE+64) continue;
        int tall=59+(i*23+29)%39;
        mine_crystal(c,x-15,y,37+i*7%21,-2,gems[(i+1)%3]);
        mine_crystal(c,x+8,y,tall,1,gems[i%3]);
        mine_crystal(c,x+28,y,32+i*9%18,2,gems[i%3]);
        mail_dot(c,x-8,SJ_RAIL+2,32,MN_NIGHT);
        mail_dot(c,x+24,SJ_RAIL+1,23,MN_NIGHT);
    }
    /* Each checkpoint takes the place of the lamp nearest the middle
     * of the train at the instant the last car reaches the safe zone. */
    int middle=SJ_LEAD-((int)g->count-1)*SJ_PITCH/2;
    int lamps[SJ_MINE_SECTIONS];
    for (unsigned s=2;s<=SJ_MINE_SECTIONS;++s) {
        int at=middle+mine_origin(g,s)/2;
        lamps[s-1]=(at-MN_LAMP_START+MN_LAMP_GAP/2)/MN_LAMP_GAP;
    }
    for (int i=step/2/MN_LAMP_GAP;;++i) {
        int x=i*MN_LAMP_GAP+MN_LAMP_START-step/2;
        if (x>SJ_SIZE+39) break;
        if (x<-39) continue;
        unsigned checkpoint=0;
        for (unsigned s=2;s<=SJ_MINE_SECTIONS;++s)
            if (lamps[s-1]==i) checkpoint=s;
        mine_lamp(c,x,128+(i%2)*18+bob(tick/7+i),wall,checkpoint,&g->mine);
    }
}

static int mine_grade(const sj_game_t *g)
{
    int t=g->mine.step;
    if (g->level!=SJ_RUNAWAY || g->mine.section!=2 || t>=SJ_DESCENT) return 0;
    return t<SJ_DESCENT/2 ? t : SJ_DESCENT-t;
}

static int mine_slope(int x, int grade)
{
    return (x-SJ_SIZE)*grade/SJ_SIZE;
}

static void mine_track(canvas_t c, int step, int grade)
{
    int y=SJ_RAIL;
    mail_rect(c,0,y,SJ_SIZE,SJ_SIZE-y,MN_NIGHT);
    for (int x=-step%108-20;x<SJ_SIZE;x+=108) {
        mine_slab(c,x,y+22,14,98,125,14,MN(0x45354e));
        mine_slab(c,x+98,y+22,14,-98,125,14,MN(0x45354e));
        mail_rect(c,x-8,y+22,20,120,MN_INK);
        mail_rect(c,x-5,y+22,14,120,MN(0x594055));
        mail_rect(c,x-5,y+22,3,120,MN(0x755465));
        mail_dot(c,x+2,y+36,3,MN_INK);
    }
    for (int x=-step%27;x<SJ_SIZE;x+=27) {
        int ay=y+mine_slope(x+12,grade);
        if (grade) mail_rect(c,x,ay+8,27,y-ay+6,MN_NIGHT);
        mail_round(c,x,ay+8,23,17,3,MN_INK);
        mail_round(c,x+2,ay+10,19,12,2,MN(0xa4624e));
        mail_rect(c,x+2,ay+14,17,3,MN(0xd58b5d));
    }
    int width=grade ? 8 : SJ_SIZE;
    for (int x=0;x<SJ_SIZE;x+=width) {
        int ay=y+mine_slope(x,grade);
        mail_rect(c,x,ay,width,13,MN_INK);
        mail_rect(c,x,ay+2,width,7,MN_STEEL);
        mail_rect(c,x,ay+2,width,3,MN(0xdeddf0));
    }
}

static void mine_chevron(canvas_t c, int x, int y, int d, int w, uint16_t color)
{
    mail_line(c,x-w,y+d*w,x,y,w>6?2:1,color);
    mail_line(c,x,y,x+w,y+d*w,w>6?2:1,color);
}

/* At the first accepted tick the leading edge of the front wheel is
 * exactly on the left end of the brass. The white notch marks release. */
static void mine_strip(canvas_t c, int x, int reach)
{
    mail_rect(c,x-reach,SJ_RAIL,reach-SJ_LAST_JUMP+1,10,MN_AMBER);
    mail_rect(c,x-SJ_TAKEOFF,SJ_RAIL,4,10,PO_PAPER);
}

static void mine_training_obstacle(canvas_t c, int x, bool gap)
{
    const int y=SJ_RAIL;
    mine_strip(c,x,MN_STRIP);
    if (gap) {
        mail_rect(c,x-12,y,25,SJ_SIZE-y,MN_INK);
        for (int d=-1;d<=1;d+=2) {
            mail_rect(c,x+16*d-3,y,7,40,MN_INK);
            mail_rect(c,x+16*d-2,y+3,5,24,MN_AMBER);
            for (int j=1;j<=3;++j) mail_rect(c,x+16*d-2,y+j*7,5,3,MN_INK);
        }
        mine_crystal(c,x,y+115,52,1,MN(0x416098));
        mine_crystal(c,x+5,y+128,60,-1,MN(0x6059a4));
        /* A chequered pennant marks the receiving bank. */
        mail_rect(c,x+12,y-130,6,130,MN_INK);
        mail_rect(c,x+14,y-130,2,130,MN_STEEL);
        mail_dot(c,x+15,y-132,5,MN_INK);
        mail_dot(c,x+15,y-132,3,MN_AMBER);
        mail_rect(c,x+16,y-128,37,28,MN_INK);
        for (int r=0;r<3;++r) for (int j=0;j<4;++j)
            if ((r+j)%2==0) mail_rect(c,x+18+8*j,y-126+8*r,8,8,MN_LIGHT);
    } else {
        mail_round(c,x-11,y-SJ_CORK_HEIGHT,23,SJ_CORK_HEIGHT,4,MN_INK);
        mail_round(c,x-8,y-21,17,18,2,MN(0xc47738));
        mail_rect(c,x-8,y-21,17,4,MN(0xffda82));
        mail_rect(c,x-8,y-12,17,2,MN(0x93472f));
        for (int d=-1;d<=1;d+=2) {
            mail_rect(c,x+d*6-2,y-21,5,18,MN(0x703f31));
            mail_rect(c,x+d*6-1,y-21,3,16,MN_AMBER);
        }
    }
    mail_dot(c,x,y-46,15,MN_INK);
    mine_chevron(c,x,y-53,1,7,MN_CYAN);
    mail_rect(c,x-2,y-51,5,13,MN_CYAN);
}

/* The pressure shoe and the car's cue share one pictogram. No direction key
 * is required. The passenger holds the shoe down just by staying grounded. */
static void mine_rail_icon(canvas_t c,int x,int y,uint16_t ink,uint16_t fill)
{
    mail_dot(c,x,y-3,8,ink);
    mail_dot(c,x,y-3,4,fill);
    mail_rect(c,x-12,y+6,25,4,ink);
    for (int d=-1;d<=1;d+=2) mail_rect(c,x+7*d-2,y+10,5,3,ink);
}

static void mine_weight_rail(canvas_t c,int x,bool loaded,bool missed)
{
    const int left=x-SJ_RAIL_LEAD, w=SJ_RAIL_LEAD+SJ_DUCK_RADIUS+1;
    if (left>SJ_SIZE || left+w<0) return;
    int y=SJ_RAIL+(loaded?2:0), mid=left+w/2;
    uint16_t ink=missed?MN_HIT:loaded?MN_GO:MN_CYAN;
    mail_round(c,left-2,y-3,w+4,23,4,MN_INK);
    mail_rect(c,left,y,w,6,ink);
    for (int i=0;i<3;++i) mail_rect(c,mid+i*10-12,y+9,5,6,ink);
    if (!loaded && !missed) {
        mail_dot(c,mid,y+29,17,MN_INK);
        mine_rail_icon(c,mid,y+27,ink,MN_INK);
    }
}

/* Trace the pressure from the left wheel to the following car's wheel.
 * The shoe scrolls under the train, but both endpoints stay on the cars. */
static void mine_rail_link(canvas_t c, const sj_game_t *g, unsigned i, const int *height,
                           const sj_mine_feedback_t *f)
{
    int x=g->players[i].x/SJ_SUB-MN_AXLE, y=height[i]-MN_RADIUS+1;
    int base=SJ_RAIL+17;
    bool broken=g->mine.rock&(1u<<i);
    uint16_t ink=broken?MN_HIT:MN_GO;
    /* Keep the shoe connected to the wheel from the first tick of contact. */
    mail_rect(c,x-2,SJ_RAIL+2,MN_AXLE+6,6,ink);
    if (f->rail_to) {
        int tx=g->players[i+1].x/SJ_SUB-MN_AXLE, ty=height[i+1]-MN_RADIUS+1;
        uint16_t line=broken?(f->rail_lost?MN_HIT:MN_STEEL):ink;
        for (int r=5;r>0;r-=3) {
            uint16_t color=r==5?MN_INK:line;
            mail_line(c,x,broken?base-3:y,x,base,r,color);
            mail_line(c,x,base,tx,base,r,color);
            mail_line(c,tx,base,tx,ty,r,color);
        }
        if (!broken) {
            int pulse=x-(int)(g->mine.step%18)*3;
            mail_dot(c,pulse,base,3,PO_PAPER);
        }
        mail_dot(c,tx,ty,7,line);
        mail_dot(c,tx,ty,4,MN_INK);
        if (f->rail_lost) {
            mail_dot(c,tx,ty,13,MN_INK);
            for (int d=-1;d<=1;d+=2) mail_line(c,tx-6,ty-6*d,tx+6,ty+6*d,2,line);
        }
    }
    mail_dot(c,x,y,8,ink);
    mail_dot(c,x,y,4,MN_INK);
    if (broken) {
        /* The gap between the raised wheel and the shoe opens first. */
        for (int d=-1;d<=1;d+=2)
            mail_line(c,x+d*5,SJ_RAIL-5,x+d*10,SJ_RAIL-11,2,MN_HIT);
    } else mail_dot(c,x,y,2,PO_PAPER);
}

static void mine_soft_lamp(canvas_t c, int x, const sj_game_t *g)
{
    bool swing=g->mine.swing;
    int dx=swing ? -9+bob(g->tick/3)*3 : bob(g->tick/9);
    int y=SJ_RAIL-85+(swing?3:0);
    mail_line(c,x,91,x+dx,y-18,3,MN_INK);
    mail_line(c,x,91,x+dx,y-18,1,MN_STEEL);
    x+=dx;
    uint16_t shade=swing?MN_HIT:MN_AMBER;
    mail_dot(c,x,y+11,10,MN_INK);
    mail_dot(c,x,y+11,6,MN_LIGHT);
    mail_round(c,x-14,y-17,29,27,10,MN_INK);
    mail_round(c,x-11,y-14,23,20,7,shade);
    mail_round(c,x-18,y+2,37,10,4,MN_INK);
    mail_rect(c,x-15,y+5,31,4,MN_LIGHT);
    mine_chevron(c,x,y-5,-1,6,MN_INK);
    if (swing) mail_direction(c,x-20,y-30,1,MN_AMBER);
}

static void mine_hurdle(canvas_t c, int x, sj_obstacle_t kind, const sj_game_t *g, int strip)
{
    if (x<-SJ_PITCH || x>SJ_SIZE+strip || kind==SJ_MINE_OPEN) return;
    if (kind==SJ_MINE_LAMP) {
        mine_soft_lamp(c,x,g);
        return;
    }
    if (kind==SJ_MINE_CORK || kind==SJ_MINE_GAP) {
        mine_training_obstacle(c,x,kind==SJ_MINE_GAP);
        return;
    }
    bool low=kind==SJ_MINE_BEAM, roof=kind==SJ_MINE_ROOF;
    uint16_t cue=roof ? MN_CYAN : MN_AMBER;
    if (low || roof) {
        int y=SJ_RAIL-(low?62:129);
        for (int j=-1;j<=1;j+=2) {
            int rope=x+j*11;
            mail_rect(c,rope-3,90,6,y-102,MN_INK);
            mail_rect(c,rope-1,90,2,y-102,MN(0x8a7ba7));
            mail_dot(c,rope,90,6,MN_INK);
            mail_dot(c,rope,90,3,MN_STEEL);
            for (int dy=98;dy<y-28;dy+=17) mail_rect(c,rope-3,dy,6,3,MN_INK);
        }
        mail_round(c,x-20,y-27,41,27,5,MN_INK);
        mail_round(c,x-17,y-24,35,15,2,low?MN(0xb45e3b):MN(0x348887));
        mail_rect(c,x-17,y-23,35,3,cue);
        for (int j=-1;j<=1;j+=2) mail_dot(c,x+j*12,y-16,2,MN_LIGHT);
        for (int i=-16;i<16;i+=9) mine_slab(c,x+i,y-3,5,5,-6,5,cue);
        if (low) {
            mail_dot(c,x,y-39,15,MN_INK);
            mine_chevron(c,x,y-32,-1,8,MN_LIGHT);
            mail_round(c,x-2,y-48,5,16,2,MN_LIGHT);
        } else mail_rect(c,x-7,y-17,15,4,PO_PAPER);
    }
    if (!low) {
        int h=roof?SJ_SMALL_HEIGHT:SJ_ROCK_HEIGHT, y=SJ_RAIL-h;
        mine_slab(c,x-12,SJ_RAIL-1,25,5,-h,15,MN_INK);
        mine_slab(c,x-9,SJ_RAIL-2,19,5,-h+4,9,roof?MN(0x348887):MN(0xb85836));
        mine_slab(c,x-9,SJ_RAIL-2,4,5,-h+4,3,cue);
        mine_slab(c,x-4,y+3,9,-1,7,6,blend(cue,PO_PAPER,11));
        int gy=SJ_RAIL-(roof?13:32);
        mail_round(c,x-9,gy-(roof?8:15),19,roof?16:30,5,MN_INK);
        mine_chevron(c,x,gy-(roof?3:10),1,6,cue);
        if (!roof) mine_chevron(c,x,gy+1,1,6,cue);
        mine_strip(c,x,strip);
        if (kind==SJ_MINE_RAMP) {
            /* The broken rail has the same narrow silhouette and clearance
             * as a tall stone. The black shaft and split ties identify it. */
            mail_rect(c,x-12,SJ_RAIL,26,SJ_SIZE-SJ_RAIL,MN_INK);
            for (int d=-1;d<=1;d+=2) {
                mail_line(c,x+d*17,SJ_RAIL+4,x+d*11,SJ_RAIL-5,2,MN_LIGHT);
                for (int k=0;k<3;++k)
                    mail_rect(c,x+d*11-2,SJ_RAIL+10+k*8,5,4,MN_AMBER);
            }
            mine_crystal(c,x,SJ_RAIL+138,66,1,MN(0xa14c68));
            for (int j=0;j<3;++j) mail_rect(c,x-7,y+14+j*17,14,3,MN_AMBER);
            for (int j=0;j<2;++j) mine_chevron(c,x,gy-10+j*11,1,6,MN_LIGHT);
        }
    }
}

static void mine_wheel(canvas_t c, int x, int y, int step)
{
    static const int8_t spokes[]={0,3,4,3,0,-3,-4,-3};
    int dx=spokes[(step/4)%8], dy=spokes[(step/4+2)%8];
    mail_dot(c,x,y,MN_RADIUS,MN_INK);
    mail_dot(c,x,y,5,MN_STEEL);
    mail_dot(c,x+dx,y+dy,1,PO_PAPER);
    mail_dot(c,x,y,2,MN_NIGHT);
}

static void mine_wagon(canvas_t c, const sj_game_t *g, unsigned i, bool focus, int x, int y)
{
    const sj_mine_t *m=&g->mine;
    int dir=(m->lean[i]==SJ_RIGHT)-(m->lean[i]==SJ_LEFT);
    bool air=m->air[i]!=0, crash=(m->beam|m->rock|m->roof)&(1u<<i);
    uint16_t coat=mail_coats[i];
    if (air && !(g->level==SJ_FIRST_RIDE && crash)) {
        uint16_t glow=m->source[i]?MN_AMBER:MN_CYAN;
        for (int j=-1;j<=1;++j)
            mail_round(c,x+11*j-2,y+3,4,j?12:22,2,glow);
    }
    for (int j=-1;j<=1;j+=2) mine_wheel(c,x+j*MN_AXLE,y-MN_RADIUS+1,(int)g->elapsed);

    /* A buffered tap compresses the suspension immediately. The wheels
     * stay on the rail until the spring actually samples its neighbours. */
    if (g->players[i].queued && !air && !g->retry) y+=5;

    /* Lower the helmet into the tub to duck. Keep the number on the
     * same colour even as the rider reaches across towards a neighbour. */
    int hx=x+9*dir, hy=y-(dir?62:77);
    if (crash && g->level==SJ_FIRST_RIDE && g->retry>SJ_CRASH/2) {
        int t=SJ_CRASH-g->retry;
        hy-=t*(SJ_CRASH/2-t)/34;
        hx+=bob(t/2)*2;
    }
    if (!dir && !air) hy+=bob(g->tick/6+3*i)/2;
    if (m->tilted&(1u<<i)) hx-=4;
    if (dir) {
        mail_round(c,hx-17,hy,35,32,12,MN_INK);
        mail_round(c,hx-14,hy+3,29,28,9,coat);
        mail_round(c,hx-18+dir*3,hy+9,37,6,3,MN_INK);
        mail_rect(c,hx-15+dir*3,hy+10,31,3,coat);
        mail_round(c,hx-12,hy+13,25,14,6,MN_INK);
        paint(c,ART_eyes,hx-8+dir*3,hy+15);
    } else {
        paint(c,ART_hero0_0+3*i+air,hx-25,hy);
        if (g->won) paint(c,ART_smile,hx-10,hy+30);
        else if (crash || (g->tick+19*i+17)%181<6) paint(c,ART_blink,hx-9,hy+30);
        else paint(c,ART_eyes,hx-7,hy+29);
    }
    if (m->tilted&(1u<<i)) {
        mail_line(c,hx-15,hy+10,hx+14,hy-2,4,MN_INK);
        mail_line(c,hx-15,hy+10,hx+14,hy-2,2,MN_AMBER);
        mail_dot(c,hx+12,hy-8,3,MN_LIGHT);
    }
    mine_slab(c,x-23,y-34,47,5,23,37,MN_INK);
    mine_slab(c,x-20,y-33,41,5,20,31,coat);
    mail_round(c,x-25,y-37,51,7,3,MN_INK);
    mail_rect(c,x-22,y-35,45,3,focus?MN_AMBER:PO_PAPER);
    mail_dot(c,x-12,y-22,2,MN_INK);
    mail_dot(c,x+12,y-22,2,MN_INK);
    paint(c,ART_number0+i,x-8,y-31);
}

static void mine_spring(canvas_t c, const sj_game_t *g, unsigned i, int action,
                        const sj_mine_feedback_t *f)
{
    const sj_mine_t *m=&g->mine;
    int x=g->players[i].x/SJ_SUB, y=g->players[i].y/SJ_SUB;
    /* The airborne car keeps its original source, even if a teammate
     * releases the lever or changes sides before landing. */
    unsigned from=m->air[i]?m->source[i]:sj_mine_helpers(g,i);
    bool wrong=action==3 || (m->roof&(1u<<i));
    bool boosted=(f->boosted&(1u<<i))!=0;
    if (m->air[i] && !boosted && !wrong) from=0;
    uint16_t light=wrong?MN_HIT:boosted?MN_GO:MN_AMBER;
    for (unsigned j=0;j<g->count;++j) {
        if (!(from&(1u<<j))) continue;
        int dir=g->players[j].x<g->players[i].x?-1:1;
        int a=x+dir*(SJ_PITCH-25), b=x+dir*17;
        uint16_t wire=m->blame&(1u<<j)?MN_HIT:light;
        mail_line(c,a,SJ_RAIL-26,b,y-9,4,MN_INK);
        mail_line(c,a,SJ_RAIL-26,b,y-9,m->air[i]?3:2,wire);
        mail_dot(c,b,y-9,4,wire);
    }
    int dir=(m->lean[i]==SJ_RIGHT)-(m->lean[i]==SJ_LEFT);
    if (dir) {
        int gx=x+dir*25, gy=y-33+m->press[i];
        mail_line(c,x+dir*11,gy-4,gx,gy,5,MN_INK);
        mail_line(c,x+dir*11,gy-4,gx,gy,2,mail_coats[i]);
        mail_dot(c,gx,gy,6,MN_INK);
        mail_dot(c,gx,gy,4,m->press[i]<SJ_PRIME?MN_AMBER:PO_PAPER);
    }
    mail_rect(c,x-6,y-12,13,12,MN_INK);
    int charge=0;
    if (!m->air[i]) {
        unsigned pos=(SJ_LEAD-x)/SJ_PITCH;
        if (pos) {
            unsigned j=sj_mine_seat(g,pos-1);
            if (m->lean[j]==SJ_LEFT) charge=m->press[j];
        }
        if (pos+1<g->count) {
            unsigned j=sj_mine_seat(g,pos+1);
            if (m->lean[j]==SJ_RIGHT && m->press[j]>charge) charge=m->press[j];
        }
    }
    int h=4-2*charge/SJ_PRIME;
    for (int k=0;k<3;++k)
        mail_line(c,x+(k%2?4:-4),y-1-k*h,x+(k%2?-4:4),y-1-(k+1)*h,1,from||charge?light:MN_STEEL);
    if (from) {
        mail_round(c,x-11,SJ_RAIL+8,23,21,5,MN_INK);
        mine_chevron(c,x,SJ_RAIL+11,1,6,light);
        mine_chevron(c,x,SJ_RAIL+18,1,6,light);
        if (wrong) mail_line(c,x-8,SJ_RAIL+27,x+8,SJ_RAIL+10,2,MN_HIT);
    }
}

static void mine_impact(canvas_t c, const sj_game_t *g, unsigned i)
{
    const sj_mine_t *m=&g->mine;
    unsigned bit=1u<<i;
    int x=g->players[i].x/SJ_SUB, y=g->players[i].y/SJ_SUB;
    if (m->blame&bit) {
        mail_dot(c,x,y-103,17,MN_INK);
        mail_dot(c,x,y-103,14,MN_HIT);
        mail_round(c,x-2,y-114,5,14,2,PO_PAPER);
        mail_dot(c,x,y-96,2,PO_PAPER);
        /* Show the actual pedal, not just the correction on the sign. */
        for (unsigned j=0;j<g->count;++j) {
            if ((m->roof&(1u<<j)) && (m->source[j]&bit))
                mail_direction(c,x,y-74,g->players[i].x<g->players[j].x?1:-1,MN_HIT);
            else if ((m->rock&(1u<<j)) && (m->wrong[j]&bit))
                mail_direction(c,x,y-74,g->players[i].x<g->players[j].x?-1:1,MN_HIT);
        }
    }
    if ((m->beam|m->rock|m->roof)&bit) {
        int spark=y-(m->beam&bit?70:m->roof&bit?57:6);
        x+=14;
        for (int dir=-1;dir<=1;dir+=2) {
            mail_line(c,x-13,spark-13*dir,x+13,spark+13*dir,4,MN_HIT);
            mail_line(c,x,spark,x+20*dir,spark,3,MN_HIT);
            mail_line(c,x,spark,x,spark+20*dir,3,MN_HIT);
        }
        mail_dot(c,x,spark,12,MN_AMBER);
        mail_line(c,x-9,spark,x+9,spark,2,PO_PAPER);
        mail_line(c,x,spark-9,x,spark+9,2,PO_PAPER);
    }
}

/* The top row already occupies the new car positions while the hoist is
 * moving. Show the new couplers there, including a restart without a hoist.
 * Give the full first input window back to the ordinary cue. */
static bool mine_show_order(const sj_game_t *g)
{
    return (g->level==SJ_MINE || g->level==SJ_RUNAWAY) && g->mine.section>1 &&
           g->mine.step<sj_mine_approach(g,g->mine.section)-sj_mine_cue(g);
}

/* Leave the two top corners to jumping thumbs. Keep the cards above their
 * cars where possible, and center longer trains in the remaining strip.
 * At six seats only the gutters and borders shrink, never the symbols. */
static int mine_card_pitch(const sj_game_t *g)
{
    return g->count==6 ? 46 : SJ_PITCH;
}

static int mine_card_x(const sj_game_t *g,unsigned i)
{
    int pitch=mine_card_pitch(g);
    int lead=g->count<=4 ? SJ_LEAD : (SJ_SIZE+((int)g->count-1)*pitch)/2;
    return lead-(int)sj_mine_position(g,i)*pitch;
}

static void mine_card_frame(canvas_t c,const sj_game_t *g,int x,uint16_t rim)
{
    int r=g->count==6 ? 21 : 24;
    mail_round(c,x-r,10,2*r+1,74,10,rim);
    mail_round(c,x-r+3,13,2*r-5,68,7,MN_INK);
}

static void mine_order_badge(canvas_t c,const sj_game_t *g,unsigned i,int x,int home)
{
    uint16_t coat=mail_coats[i], rim=x==home?MN_AMBER:MN_CYAN;
    mine_card_frame(c,g,x,rim);
    mail_round(c,x-16,19,33,32,12,coat);
    mail_rect(c,x-16,35,33,13,coat);
    mail_round(c,x-19,47,39,5,2,coat);
    mail_label(c,6+i,x,35,3,MN_INK);
    int pitch=mine_card_pitch(g);
    unsigned pos=sj_mine_position(g,i);
    int left=pos+1<g->count && x>=home ? pitch/2 : 0;
    int right=pos && x<=home ? pitch/2 : 0;
    mail_rect(c,x-left,60,left+right+1,11,MN_INK);
    mail_rect(c,x-left,63,left+right+1,5,PO_PAPER);
    mail_dot(c,x,65,8,rim);
    mail_dot(c,x,65,4,MN_INK);
    if (x==home) mail_dot(c,x,65,2,PO_PAPER);
}

static void mine_cue(canvas_t c, const sj_game_t *g, unsigned i, int action, int until,
                     unsigned local, const sj_mine_feedback_t *f, bool directions, bool hidden)
{
    int x=mine_card_x(g,i);
    bool focus=i==local;
    if (mine_show_order(g)) {
        int home=mine_card_x(g,local),pitch=mine_card_pitch(g);
        if (x>=home-pitch && x<=home+pitch) {
            mine_order_badge(c,g,i,x,home);
            return;
        }
        action=0;
    }
    unsigned bit=1u<<i;
    bool hit=(g->mine.beam|g->mine.rock|g->mine.roof|g->mine.blame|f->late)&bit;
    bool rescue=g->mine.hung && !g->mine.resuming;
    int cue=sj_mine_cue(g);
    bool now=action && !g->retry && !g->won && until<=cue &&
             (action<3 || until>SJ_LAST_JUMP || (rescue && sj_mine_helpers(g,i)));
    /* A free jump before the stripe is not a successful tap for this stone. */
    bool launched=g->mine.air[i] && g->mine.air[i]>=until+SJ_RISE_TICKS-SJ_TAKEOFF;
    bool primed=!g->retry && !rescue && ((action>=3 && until<=cue && (g->players[i].queued || launched)) ||
                (g->level==SJ_FIRST_RIDE && g->players[i].queued && !g->mine.air[i]));
    uint16_t coat=mail_coats[i], rim=hit?MN_HIT:focus?MN_AMBER:MN_INK;
    mine_card_frame(c,g,x,rim);
    mail_round(c,x-17,15,35,23,5,coat);
    paint(c,ART_number0+i,x-8,18);
    /* A partner sees the required height. My lamp only reports the common
     * beat, plus the outcome of inputs I have already made. */
    if (hidden && action && !hit && !primed && !g->retry && !g->won &&
        !((f->failed|f->missed|f->early_jump|f->late_jump)&bit)) {
        bool open=until<=cue;
        uint16_t ink=open?MN_INK:MN_LIGHT;
        if (open) mail_round(c,x-17,40,35,34,6,PO_PAPER);
        mail_line(c,x-8,52,x-4,47,2,ink);
        mail_line(c,x-4,47,x+5,47,2,ink);
        mail_line(c,x+5,47,x+8,52,2,ink);
        mail_line(c,x+8,52,x,59,2,ink);
        mail_rect(c,x-2,59,5,4,ink);
        mail_dot(c,x,68,2,ink);
        if (open) mail_rect(c,x-17,76,34*(cue-(until>0?until:0))/cue,3,MN_LIGHT);
        return;
    }
    if (now || primed) mail_round(c,x-17,40,35,34,6,primed?PO_PAPER:action==3?MN_CYAN:MN_AMBER);
    uint16_t ink=now?MN_INK:action==3?MN_CYAN:action==4?MN_AMBER:PO_PAPER;
    if (f->late&bit) {
        mail_dot(c,x,57,14,MN_HIT);
        mail_dot(c,x,57,10,MN_INK);
        mail_line(c,x,50,x,57,1,MN_LIGHT);
        mail_line(c,x,57,x+5,61,1,MN_LIGHT);
    } else if ((f->failed|f->missed|f->early_jump|f->late_jump)&bit) {
        mail_round(c,x-17,40,35,34,6,MN_HIT);
        for (int d=-1;d<=1;d+=2) mail_line(c,x-8,57+d*8,x+8,57-d*8,2,MN_INK);
    } else if (primed || g->won || (g->ready&bit) || (!action && (f->release&bit))) {
        if (f->boosted&bit) mail_round(c,x-17,40,35,34,6,MN_GO);
        uint16_t check=primed?MN_INK:MN_CYAN;
        mail_line(c,x-9,56,x-3,62,3,check);
        mail_line(c,x-3,62,x+9,49,3,check);
    } else if (!directions && (action==SJ_LEFT || action==SJ_RIGHT)) {
        /* Show the low beam. Let the team choose which way to lean. */
        mail_round(c,x-12,46,25,5,2,ink);
        mail_dot(c,x,58,4,ink);
        mail_round(c,x-9,64,19,5,2,ink);
    } else if (action==SJ_LEFT || action==SJ_RIGHT) {
        int d=action==SJ_LEFT?-1:1;
        mail_line(c,x-10*d,57,x+10*d,57,2,ink);
        mail_line(c,x+d,48,x+10*d,57,2,ink);
        mail_line(c,x+d,66,x+10*d,57,2,ink);
    } else if (action==4) {
        mine_chevron(c,x,47,1,10,ink);
        mine_chevron(c,x,57,1,10,ink);
    } else if (action==3) {
        mine_chevron(c,x,47,1,10,ink);
        mail_round(c,x-2,48,5,20,2,ink);
    } else mail_round(c,x-6,55,13,4,2,MN_STEEL);
    int interval=sj_mine_interval(g,g->mine.section);
    if (action && until<interval) {
        int width=until>0?34*(interval-until)/interval:34;
        mail_rect(c,x-17,76,width,2,now?MN_LIGHT:coat);
    }
    if ((action==SJ_LEFT || action==SJ_RIGHT) && now && !(f->late&bit)) {
        int charge=!directions || g->mine.lean[i]==action ? g->mine.press[i] : 0;
        for (int k=0;k<SJ_PRIME;++k)
            mail_rect(c,x-17+6*k,75,5,4,k<charge?MN_AMBER:MN_NIGHT);
    }
}

/* A caller gets a full beat to name a neighbour's obstacle. Their own
 * next beat and the suggested pedal direction stay off the private panel. */
static void mine_preview(canvas_t c, const sj_game_t *g, unsigned focus, int beat, bool report)
{
    if ((g->level!=SJ_MINE && g->level!=SJ_RUNAWAY) || !g->mine.step ||
        g->mine.rotating || g->mine.hung || g->retry || g->won) return;
    int next=sj_mine_action(g,focus,beat+1);
    if (!next) return;
    int x=mine_card_x(g,focus);
    mail_round(c,x-21,85,43,22,5,MN_INK);
    for (int k=-15;k<=-10;k+=5) {
        mail_line(c,x+k,92,x+k+4,96,1,MN_STEEL);
        mail_line(c,x+k,100,x+k+4,96,1,MN_STEEL);
    }
    x+=7;
    if (next<=SJ_RIGHT && report) {
        mail_rect(c,x-8,90,17,4,MN_LIGHT);
        mail_dot(c,x,99,4,MN_LIGHT);
    } else if (next<=SJ_RIGHT) {
        int d=next==SJ_LEFT?-1:1;
        mail_line(c,x-7*d,96,x+7*d,96,1,MN_LIGHT);
        for (int k=-1;k<=1;k+=2) mail_line(c,x+d,96+5*k,x+7*d,96,1,MN_LIGHT);
    } else {
        mine_chevron(c,x,93,1,5,next==3?MN_CYAN:MN_AMBER);
        if (next==4) mine_chevron(c,x,98,1,5,MN_AMBER);
    }
}

static void mine_marker(canvas_t c, int x, int y)
{
    /* Keep the focus marker on the sleepers, above a resting thumb. */
    mine_slab(c,x-13,y+23,27,13,-13,1,MN_INK);
    mine_slab(c,x-8,y+20,17,8,-8,1,MN_AMBER);
}

/* Ease in and out on the lift, overhead rail and descent. Derive the entire
 * transfer from the checkpoint clock so a paused or rejoining guest sees it. */
static int mine_slide(int t, int ticks, int length)
{
    if (t<=0) return 0;
    if (t>=ticks) return length;
    return (int)((int64_t)length*t*t*(3*ticks-2*t)/((int64_t)ticks*ticks*ticks));
}

/* Reconstruct the first winch directly from the old positions (hat numbers
 * on section one). Only the pair's two ends move, even on a three-car bar. */
static void mine_reverse_bars(canvas_t c, const sj_game_t *g, unsigned focus, int ticks)
{
    int t=g->mine.step, grade=mine_grade(g);
    int lift=ticks/4, up=mine_slide(t<lift?t:ticks-t,lift,95);
    for (unsigned first=0;first<g->count;) {
        unsigned last=first+(g->count-first==3?2:1);
        bool swap=(g->mine.flips&(1u<<first))!=0;
        int delta=mine_slide(t-lift,ticks-2*lift,(int)(last-first)*SJ_PITCH);
        for (unsigned i=first;i<=last;++i) {
            int x=SJ_LEAD-(int)i*SJ_PITCH;
            if (swap) x+=i==first?-delta:i==last?delta:0;
            int y=SJ_RAIL+mine_slope(x,grade);
            if (swap && i==first) {
                y-=up;
                mail_rect(c,x-3,92,7,y-161,MN_INK);
                mail_rect(c,x-1,92,3,y-161,MN_AMBER);
                mail_dot(c,x,93,6,MN_LIGHT);
            }
            mine_wagon(c,g,i,i==focus,x,y);
            if (i==focus) mine_marker(c,x,y);
        }
        first=last+1;
    }
}

static void mine_hoist(canvas_t c, const sj_game_t *g, unsigned focus)
{
    enum { REVERSE=32, HEIGHT=126 };
    int before=g->level==SJ_RUNAWAY && g->mine.section==2 && g->mine.flips ? REVERSE : 0;
    int t=g->mine.step-before, span=((int)g->count-1)*SJ_PITCH;
    if (t<0) {
        mine_reverse_bars(c,g,focus,REVERSE);
        return;
    }
    int total=SJ_HOIST-before, lift=total/4, roll=total-2*lift, grade=mine_grade(g);
    int x=SJ_LEAD-span+mine_slide(t-lift,roll,span);
    int y=SJ_RAIL+mine_slope(x,grade)-mine_slide(t<lift?t:total-t,lift,HEIGHT);
    int shift=SJ_PITCH-mine_slide(t-lift,roll,SJ_PITCH);
    unsigned lead=sj_mine_seat(g,0);

    /* Lift the former tail and ease the coupled cars back one place. */
    for (unsigned pos=1; pos<g->count; ++pos) {
        unsigned i=sj_mine_seat(g,pos);
        int at=g->players[i].x/SJ_SUB+shift;
        int rail=SJ_RAIL+mine_slope(at,grade);
        if (pos>1) {
            int next=SJ_RAIL+mine_slope(at+SJ_PITCH,grade);
            mail_line(c,at+17,rail-18,at+SJ_PITCH-17,next-18,4,MN_INK);
            mail_line(c,at+17,rail-18,at+SJ_PITCH-17,next-18,1,MN_STEEL);
        }
        mine_wagon(c,g,i,i==focus,at,rail);
        if (i==focus) mine_marker(c,at,rail);
    }
    for (int d=-1; d<=1; d+=2) {
        int a=x+12*d;
        mail_rect(c,a-3,93,7,y-178,MN_INK);
        mail_rect(c,a-1,93,3,y-178,MN_STEEL);
        mail_line(c,a,y-86,x+d*23,y-34,3,MN_INK);
        mail_line(c,a,y-86,x+d*23,y-34,1,MN_AMBER);
        mail_dot(c,a,93,7,MN_INK);
        mail_dot(c,a,93,3,MN_STEEL);
    }
    mail_round(c,x-23,97,47,19,6,MN_INK);
    mail_round(c,x-19,100,39,13,3,MN_AMBER);
    for (int k=-1;k<=1;++k) mine_slab(c,x-3+11*k,100,6,-6,13,6,MN_INK);
    mail_direction(c,x,y-99,1,MN_LIGHT);
    mine_wagon(c,g,lead,lead==focus,x,y);
    if (lead==focus) mine_marker(c,x,y);
}

/* The center console sits below the moving rail and between the swap
 * and pause controls. The current lamp is gold and completed ones mint. */
static void mine_sign(canvas_t c, const sj_game_t *g)
{
    int x=SJ_SIZE/2, y=SJ_SIZE-85;
    unsigned section=g->mine.section;
    mail_rect(c,x-33,y+68,5,17,MN_INK);
    mail_rect(c,x+29,y+68,5,17,MN_INK);
    mail_round(c,x-50,y,101,74,10,MN_INK);
    mail_round(c,x-46,y+4,93,66,6,MN(0x9e543b));
    /* The route number has a dash. After departure the same board
     * counts checkpoints with a slash, above the three fixed lamps. */
    if (g->paused || (section==1 && g->mine.step<SJ_HZ)) {
        room_tab(c,g->level,x,y+20);
    } else {
        mail_rect(c,x-41,y+6,83,3,MN(0xe49056));
        mail_label(c,5+section,x-19,y+23,3,MN_LIGHT);
        mail_line(c,x-4,y+32,x+4,y+13,2,MN_LIGHT);
        mail_label(c,5+SJ_MINE_SECTIONS,x+19,y+23,3,MN_LIGHT);
    }
    mail_round(c,x-42,y+37,85,30,4,MN_INK);
    for (unsigned s=1;s<=SJ_MINE_SECTIONS;++s) {
        int lamp=x+((int)s-2)*27;
        bool done=s<section || g->won;
        uint16_t ink=done?MN_CYAN:s==section?MN_AMBER:MN(0x5c5376);
        mail_round(c,lamp-11,y+41,23,4,2,ink);
        mail_round(c,lamp-8,y+46,17,12,3,ink);
        mail_round(c,lamp-9,y+59,19,4,2,ink);
        if (done) {
            mail_line(c,lamp-4,y+51,lamp-1,y+54,1,MN_INK);
            mail_line(c,lamp-1,y+54,lamp+4,y+49,1,MN_INK);
        } else if (s==section) mail_round(c,lamp-3,y+47,7,10,3,PO_PAPER);
    }
}

/* Clear one lamp per car, even if another car is crossing the same stone.
 * At the station only a complete crossing counts. */
static void mine_training_lights(canvas_t c, const sj_game_t *g, unsigned lost)
{
    const sj_mine_t *m=&g->mine;
    int w=36*(int)g->count, left=(SJ_SIZE-w)/2;
    for (int i=0;i<2;++i) {
        int x=left+10+i*(w-20);
        mail_rect(c,x-3,90,7,47,MN_INK);
        mail_rect(c,x-1,90,3,47,MN_STEEL);
    }
    mail_round(c,left-9,128,w+18,43,9,MN_INK);
    mail_round(c,left-5,132,w+10,35,6,MN(0x74462f));
    for (unsigned i=0;i<g->count;++i) {
        int x=left+w-18-36*(int)i;
        unsigned last=SJ_APPROACH+(i+sj_mine_route(g,m->section).length-1)*SJ_PITCH;
        bool passed=m->section==SJ_MINE_SECTIONS ? !!(g->ready&(1u<<i)) : m->step>last;
        uint16_t light=(m->rock|lost)&(1u<<i)?MN_HIT:passed?MN_CYAN:MN_NIGHT;
        mail_dot(c,x,149,17,MN_INK);
        mail_dot(c,x,149,14,light);
        if (passed) {
            mail_line(c,x-6,149,x-2,153,2,MN_INK);
            mail_line(c,x-2,153,x+6,145,2,MN_INK);
        } else mail_label(c,6+i,x,149,3,light==MN_HIT?MN_INK:mail_coats[i]);
    }
}

/* The opening grows along the right edge as the tail approaches daylight. */
static void mine_daylight(canvas_t c, const sj_game_t *g)
{
    if (g->level!=SJ_RUNAWAY || g->mine.section<2) return;
    int sec=g->mine.section;
    int end=(int)sj_mine_route(g,sec).end;
    int open=sec==2 ? mine_slide(g->mine.step,end,48) :
             48+mine_slide(g->mine.step,end,95)+mine_slide(g->celebration,SJ_HZ,245);
    if (!open) return;
    int x=SJ_SIZE-open;
    mine_slab(c,x-13,SJ_RAIL,open+13,15,-157,open+13,MN_NIGHT);
    mine_slab(c,x+2,189,open+13,52,-73,open+13,MN_NIGHT);
    mine_slab(c,x,SJ_RAIL,open,15,-157,open,MN(0xffb56a));
    mine_slab(c,x+15,189,open,46,-62,open,MN(0xffda87));
    if (open<80) return;
    mail_dot(c,x+72,192,27,MN_LIGHT);
    mail_dot(c,x+72,192,20,PO_PAPER);
    for (int j=0;j<open;j+=53) {
        int h=45+(j*7)%60;
        mine_slab(c,x+j+3,SJ_RAIL,95,50,-h,1,MN(0xce7864));
        mine_slab(c,x+j+3,SJ_RAIL,44,50,-h,1,MN(0xe99763));
    }
}

static int mine_hang_y(const sj_mine_t *m, int rail)
{
    if (m->resuming) return SJ_RAIL+38-mine_slide(SJ_RELAUNCH-m->hold,33,SJ_RAIL+38-rail);
    return rail+mine_slide(SJ_HOOK_TIME-m->hold,14,SJ_RAIL+38-rail);
}

static void mine_hook(canvas_t c, const sj_game_t *g, int y)
{
    const sj_mine_t *m=&g->mine;
    unsigned seat=m->hung-1;
    int x=g->players[seat].x/SJ_SUB;
    uint16_t light=m->resuming||sj_mine_helpers(g,seat) ? MN_CYAN : MN_AMBER;
    for (int d=-1;d<=1;d+=2) {
        int at=x+d*21;
        mail_rect(c,at-2,94,5,y-120,MN_INK);
        mail_rect(c,at,94,2,y-120,light);
        mail_line(c,at,y-25,x+d*7,y+3,4,MN_INK);
        mail_line(c,at,y-25,x+d*7,y+3,2,light);
        mail_dot(c,at,94,6,MN_INK);
        mail_dot(c,at,94,3,light);
    }
    int cx=x<90 ? 90 : x;
    mail_round(c,cx-70,111,141,51,10,MN_INK);
    if (m->resuming) {
        for (int j=0;j<3;++j) {
            bool lit=SJ_RELAUNCH-m->hold>=j*SJ_RELAUNCH/3;
            mail_dot(c,cx+(j-1)*41,136,13,lit?MN_CYAN:MN_NIGHT);
            if (lit) mail_dot(c,cx+(j-1)*41-3,133,4,PO_PAPER);
        }
        return;
    }
    mail_round(c,cx-15,115,31,30,6,mail_coats[seat]);
    mail_label(c,6+seat,cx,130,3,MN_INK);
    unsigned pos=sj_mine_position(g,seat);
    if (pos) mail_direction(c,cx+40,130,-1,light);
    if (pos+1<g->count) mail_direction(c,cx-40,130,1,light);
    mail_rect(c,cx-59,150,118,5,MN_NIGHT);
    mail_rect(c,cx-59,150,118*m->hold/SJ_HOOK_TIME,5,m->hold<=SJ_HZ?MN_HIT:light);
    if (sj_mine_helpers(g,seat)) {
        mail_dot(c,x,y-101,16,MN_INK);
        mine_chevron(c,x,y-110,1,8,MN_CYAN);
        mail_rect(c,x-2,y-106,5,15,MN_CYAN);
    }
}

static void mine_lesson_gauge(canvas_t c, const sj_game_t *g, int beat)
{
    /* Keep the numbers in screen order. Reverse the arrow and the filling
     * direction when the lead cart has to charge its neighbor. */
    unsigned helper=sj_mine_action(g,0,beat)==SJ_LEFT ? 0 : 1;
    int dir=helper==0 ? -1 : 1;
    int charge=g->mine.lean[helper]==sj_mine_action(g,helper,beat) ? g->mine.press[helper] : 0;
    int x=SJ_LEAD-SJ_PITCH/2;
    mail_round(c,x-70,114,140,49,9,MN_INK);
    mail_label(c,7,x-48,135,3,mail_coats[1]);
    mail_direction(c,x,135,dir,MN_AMBER);
    mail_label(c,6,x+46,135,3,mail_coats[0]);
    for (int k=0;k<SJ_PRIME;++k)
        mail_rect(c,x-53+(dir>0?k:SJ_PRIME-1-k)*18,150,15,6,k<charge?MN_CYAN:MN_NIGHT);
}

/* Each hook belongs to a physical position, not the hat that occupied it
 * on the previous stretch. A caught hook can still be a working pedal. */
static void mine_link_card(canvas_t c,const sj_game_t *g,unsigned i,bool focus,bool ready)
{
    int x=mine_card_x(g,i);
    unsigned keys=sj_mine_link_keys(g,i), sides=keys&(SJ_LEFT|SJ_RIGHT);
    int charge=(g->mine.lean[i]&sides)?g->mine.press[i]:0;
    mine_card_frame(c,g,x,focus?MN_AMBER:MN_INK);
    mail_round(c,x-17,15,35,24,5,mail_coats[i]);
    mail_label(c,6+i,x,27,3,MN_INK);
    if (!keys) {
        mail_line(c,x-9,56,x-3,62,3,MN_CYAN);
        mail_line(c,x-3,62,x+9,49,3,MN_CYAN);
    } else if (ready || !sides) {
        if (ready) mail_round(c,x-17,41,35,34,6,MN_GO);
        uint16_t ink=ready?MN_INK:MN_STEEL;
        mine_chevron(c,x,47,1,10,ink);
        mail_rect(c,x-2,49,5,19,ink);
    } else {
        mail_round(c,x-17,41,35,31,6,charge==SJ_PRIME?MN_CYAN:MN_AMBER);
        bool both=sides==(SJ_LEFT|SJ_RIGHT);
        for (int dir=-1;dir<=1;dir+=2) {
            if (!(sides&(dir<0?SJ_LEFT:SJ_RIGHT))) continue;
            int end=x+dir*(both?13:10);
            mail_line(c,x-(both?0:dir*10),56,end,56,2,MN_INK);
            for (int k=-1;k<=1;k+=2) mail_line(c,end,56,end-dir*7,56+k*8,2,MN_INK);
        }
        for (int k=0;k<SJ_PRIME;++k)
            mail_rect(c,x-17+6*k,75,5,4,k<charge?MN_LIGHT:MN(0x584c75));
    }
}

static void mine_link_cable(canvas_t c,int x,bool linked,bool ready,unsigned tick)
{
    int y=linked?220:ready?232+bob(tick/5):232;
    uint16_t ink=linked?MN_CYAN:ready?MN_GO:MN_AMBER;
    mail_rect(c,x-4,187,9,y-187,MN_INK);
    mail_rect(c,x-1,187,3,y-187,ink);
    mail_dot(c,x,187,8,MN_INK);
    mail_dot(c,x,187,4,ink);
    mail_dot(c,x,y,19,MN_INK);
    if (linked) {
        mail_dot(c,x,y,15,MN_CYAN);
        mail_line(c,x-8,y,x-2,y+6,2,MN_INK);
        mail_line(c,x-2,y+6,x+8,y-6,2,MN_INK);
    } else if (ready) {
        mail_dot(c,x,y,16,MN_GO);
        mine_chevron(c,x,y-9,1,9,MN_INK);
        mail_rect(c,x-2,y-8,5,18,MN_INK);
    } else {
        mail_line(c,x,y-9,x,y-1,2,ink);
        mail_line(c,x,y-1,x+7,y+4,2,ink);
        mail_line(c,x+7,y+4,x+3,y+10,2,ink);
        mail_line(c,x+3,y+10,x-5,y+10,2,ink);
        mail_line(c,x-5,y+10,x-9,y+3,2,ink);
        mail_dot(c,x,y-9,5,ink);
        mail_dot(c,x,y-9,2,MN_INK);
    }
}

static void mine_link_caption(canvas_t c,const sj_game_t *g,unsigned focus,unsigned first,unsigned last,
                              bool personal)
{
    bool trio=first+2==last;
    unsigned keys=sj_mine_link_keys(g,focus);
    unsigned ends=(1u<<first)|(1u<<last);
    bool turn=(g->mine.linked&ends)!=0;
    bool middle=turn && trio && !(g->mine.linked&(1u<<(first+1)));
    const char *title=g->mine.section==2?"第二站  每组左车先接":
                      g->count<=3?"商量谁先接  先接的领车":"商量谁先接  先接的换组";
    const char *hint=trio?"中车向一侧压  绿灯点跳":"一人朝队友压  绿灯点跳";
    if (!keys) {
        title="本组已接好";
        hint="看其他组的灯  帮忙报号";
    } else if (turn) {
        title=middle?"换手  接中车":"换手  接另一边";
        hint=middle?"两端一起向内压  中车跳":"按住箭头  搭档绿灯点跳";
    }
    bool common=g->mine.section==2 && g->count>=4;
    if (common && keys) {
        title=middle?"共用吊轴  两端压中车":turn?"共用吊轴  换手回压":"共用吊轴  各组左车先接";
        hint="每组都要压稳  绿灯再跳";
    }
    bool ready=!personal && sj_mine_link_ready(g,focus);
    unsigned other=focus==sj_mine_seat(g,first)?last:first;
    bool both=ready && !trio && sj_mine_link_ready(g,sj_mine_seat(g,other));
    if (both) hint="只跳一人  另一人继续压";
    else if (ready) hint=(g->players[focus].keys&SJ_JUMP)?"松开跳键  再点一次":"你的绿灯亮了  现在点跳";
    else if (keys && g->mine.press[focus]==SJ_PRIME && (keys&g->mine.lean[focus]))
        hint="继续压住  喊队友看绿灯";
    if (personal && keys) {
        bool call=false;
        for (unsigned p=first;p<=last;++p) {
            unsigned seat=sj_mine_seat(g,p);
            if (seat!=focus && sj_mine_link_ready(g,seat)) call=true;
        }
        if (call) hint="压住别松  喊绿灯车跳";
        else if (g->players[focus].keys&SJ_JUMP) hint="松开跳键  听到帽号再点";
        else if (keys==SJ_JUMP) hint="搭档看灯  喊到你再跳";
        else if (common) hint="各组压齐  给搭档报绿灯";
        else if (keys&SJ_JUMP) hint="一人压住报号  另一人跳";
        else hint="按箭头压住  给搭档报号";
    }
    mail_round(c,44,97,392,74,12,MN_INK);
    ui_label(c,240,117,title,MN_LIGHT);
    ui_label(c,240,151,hint,ready?MN_GO:PO_PAPER);
}

/* Separate beams make it clear which two or three cars share a winch.
 * The returning rider's check stays below the live pedal instructions. */
static void mine_transfer_view(canvas_t c,const sj_game_t *g,unsigned focus,bool personal)
{
    unsigned home=sj_mine_position(g,focus);
    if (g->mine.section==2 && g->count>=4) {
        int span=(g->count-1)*SJ_PITCH;
        mail_rect(c,SJ_LEAD-span,180,span,15,MN_INK);
        mail_rect(c,SJ_LEAD-span,184,span,7,MN_LIGHT);
    }
    for (unsigned first=0;first<g->count;) {
        unsigned last=first+(g->count-first==3?2:1);
        bool local=first<=home && home<=last;
        int left=SJ_LEAD-(int)last*SJ_PITCH-19;
        int width=(int)(last-first)*SJ_PITCH+39;
        mail_round(c,left-3,177,width+6,21,6,MN_INK);
        mail_round(c,left,180,width,15,4,local?MN_AMBER:MN_STEEL);
        for (unsigned pos=first;pos<=last;++pos) {
            unsigned i=sj_mine_seat(g,pos);
            bool linked=(g->mine.linked&(1u<<pos))!=0;
            bool ready=(!personal || i!=focus) && sj_mine_link_ready(g,i);
            int x=g->players[i].x/SJ_SUB, y=SJ_RAIL-(linked?17:0);
            mine_link_card(c,g,i,i==focus,ready);
            mine_link_cable(c,x,linked,ready,g->tick);
            if (linked) {
                for (int d=-1;d<=1;d+=2)
                    mail_line(c,x+10*d,231,x+21*d,y-35,2,MN_CYAN);
            }
            mine_wagon(c,g,i,i==focus,x,y);
            if (i==focus) mine_marker(c,x,SJ_RAIL);
        }
        if (local) mine_link_caption(c,g,focus,first,last,personal);
        first=last+1;
    }
}

static void mine_view(canvas_t c, const sj_game_t *g, unsigned focus, bool walkthrough, bool personal)
{
    bool hidden=personal && (g->level==SJ_MINE || g->level==SJ_RUNAWAY) && !g->mine.hung;
    if (hidden) walkthrough=false;
    bool directions=walkthrough || g->mine.hung || g->level==SJ_HEADROOM;
    int until, beat=sj_mine_beat(g,&until);
    sj_mine_feedback_t feedback=sj_mine_feedback(g,beat,until);
    bool intro=g->level==SJ_FIRST_RIDE;
    unsigned rail=sj_mine_rail(g,beat,until);
    int rewind=intro && g->retry ? SJ_CRASH-(int)g->retry : 0;
    int distance=mine_origin(g,g->mine.section)+mine_pixels(g,g->mine.section,g->mine.step)
                 -mine_slide(rewind-30,SJ_CRASH-30,g->mine.step);
    int grade=mine_grade(g);
    mine_cavern(c,g,distance);
    mine_daylight(c,g);
    mine_track(c,distance,grade);
    mail_rect(c,0,86,SJ_SIZE,8,MN_INK);
    mail_rect(c,0,89,SJ_SIZE,2,MN(0x675479));
    if (sj_mine_transfer(g)) {
        mine_transfer_view(c,g,focus,personal);
        mine_sign(c,g);
        return;
    }
    /* The previous beams scroll off screen behind the last car while
     * the first beam of the new section approaches from the right. */
    for (unsigned s=1;s<=SJ_MINE_SECTIONS;++s) {
        sj_mine_route_t route=sj_mine_route(g,s);
        int approach=sj_mine_approach(g,s);
        int first=SJ_LEAD+mine_pixels(g,s,approach)+mine_origin(g,s)-distance;
        int strip=mine_pixels(g,s,approach)-mine_pixels(g,s,SJ_APPROACH-SJ_MINE_CUE)-MN_AXLE-MN_RADIUS;
        if (first>SJ_SIZE+strip) break;
        for (unsigned j=0;j<route.length;++j)
            mine_hurdle(c,first+(int)j*SJ_PITCH,sj_mine_tile(g,s,j),g,strip);
        if (intro && s>=2) {
            bool on=s==g->mine.section && rail && until<=SJ_RAIL_LEAD && rewind<30;
            bool missed=on && (rail&g->mine.rock);
            mine_weight_rail(c,first+SJ_PITCH,on&&!missed,missed);
        }
    }
    if (intro) mine_training_lights(c,g,feedback.rail_lost);
    if (g->mine.rotating) {
        mine_hoist(c,g,focus);
        for (unsigned i=0;i<g->count;++i) mine_cue(c,g,i,0,until,focus,&feedback,directions,false);
        mine_sign(c,g);
        return;
    }
    int height[SJ_MAX];
    for (unsigned i=0;i<g->count;++i) {
        int y=g->players[i].y/SJ_SUB+mine_slope(g->players[i].x/SJ_SUB,grade);
        if (i+1==g->mine.hung) y=mine_hang_y(&g->mine,y);
        /* A jump on the shoe fails at takeoff, before physics raises the cart. */
        if ((rail&g->mine.rock&(1u<<i)) && y>SJ_RAIL-17) y=SJ_RAIL-17;
        if (rewind && g->mine.section==SJ_MINE_SECTIONS && (g->mine.rock&~rail&(1u<<i)))
            y+=mine_slide(rewind,23,47);
        height[i]=y+mine_slide(rewind-23,18,SJ_RAIL-y);
    }
    for (unsigned pos=1;pos<g->count;++pos) {
        unsigned i=sj_mine_seat(g,pos);
        int x=g->players[i].x/SJ_SUB, y=height[i];
        int next=height[sj_mine_seat(g,pos-1)];
        mail_line(c,x+17,y-18,x+SJ_PITCH-17,next-18,4,MN_INK);
        mail_line(c,x+17,y-18,x+SJ_PITCH-17,next-18,1,MN_STEEL);
    }
    for (unsigned i=0;i<g->count;++i)
        mine_wagon(c,g,i,i==focus,g->players[i].x/SJ_SUB,height[i]);
    for (unsigned i=0;i<g->count;++i) {
        int action=until < -SJ_DUCK_RADIUS ? 0 : sj_mine_action(g,i,beat);
        if (!intro && !grade && !g->mine.hung) mine_spring(c,g,i,action,&feedback);
        mine_cue(c,g,i,rewind>30?0:action,until,focus,&feedback,directions,hidden && i==focus);
        if ((rail&(1u<<i)) && rewind<30) {
            int x=mine_card_x(g,i);
            bool missed=g->mine.rock&rail;
            uint16_t ink=missed?MN_HIT:until<=SJ_RAIL_LEAD?MN_GO:MN_CYAN;
            mail_round(c,x-17,40,35,34,6,ink);
            mine_rail_icon(c,x,56,MN_INK,ink);
            if (until<=SJ_RAIL_LEAD) mine_rail_link(c,g,i,height,&feedback);
        }
        if (intro && i==focus && action==3 && until<=SJ_MINE_CUE && until>SJ_LAST_JUMP &&
            !g->players[i].queued && !g->mine.air[i] && !g->retry && !(feedback.rail_to&(1u<<i))) {
            int x=g->players[i].x/SJ_SUB, y=SJ_RAIL-110+bob(g->tick/4);
            mail_dot(c,x,y,19,MN_INK);
            mail_dot(c,x,y,16,MN_AMBER);
            mine_chevron(c,x,y-8,1,8,MN_INK);
            mail_rect(c,x-2,y-6,5,16,MN_INK);
        }
        if (i==focus) mine_marker(c,g->players[i].x/SJ_SUB,SJ_RAIL+mine_slope(g->players[i].x/SJ_SUB,grade));
        if (g->retry && rewind<30 && !(rail&(1u<<i))) mine_impact(c,g,i);
    }

    if (walkthrough && !mine_show_order(g)) mine_preview(c,g,focus,beat,false);
    if (hidden && !g->mine.step) {
        mail_round(c,47,111,386,76,11,MN_INK);
        ui_label(c,240,132,"问号是你  帮邻车报牌",MN_LIGHT);
        ui_label(c,240,166,"喊帽号  再喊高跳小跳低头",PO_PAPER);
    } else if (hidden && !mine_show_order(g)) {
        unsigned pos=sj_mine_position(g,focus);
        if (pos) mine_preview(c,g,sj_mine_seat(g,pos-1),beat,true);
        if (pos+1<g->count) mine_preview(c,g,sj_mine_seat(g,pos+1),beat,true);
    }
    if (sj_mine_lesson_stop(g)) mine_lesson_gauge(c,g,beat);
    if (g->mine.hung) mine_hook(c,g,height[g->mine.hung-1]);
    mine_sign(c,g);
    if (g->won) cheer(c,g);
}
#undef MN
