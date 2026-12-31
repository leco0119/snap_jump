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

/* All couplers are 54 pixels. Only the distance travelled per tick changes.
 * Integrate a linear acceleration on the clear run-in, then stay at 9/8. */
static int mine_pixels(const sj_game_t *g, unsigned section, int t)
{
    if (sj_mine_interval(g,section)==SJ_PITCH) return t;
    if (section==2 && t<SJ_DESCENT) return t+(t*t+8*SJ_DESCENT)/(16*SJ_DESCENT);
    return t+(t+4)/8-(section==2 ? SJ_DESCENT/16 : 0);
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

static void mine_hurdle(canvas_t c, int x, sj_obstacle_t kind, const sj_game_t *g, bool fast)
{
    if (x<-SJ_PITCH || x>SJ_SIZE+MN_STRIP || kind==SJ_MINE_OPEN) return;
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
        mine_strip(c,x,fast ? MN_STRIP-1 : MN_STRIP);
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
    if (air) {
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
    int hx=x+9*dir, hy=y-(dir?60:77);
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
    mine_slab(c,x-23,y-32,47,5,21,37,MN_INK);
    mine_slab(c,x-20,y-31,41,5,18,31,coat);
    mail_round(c,x-25,y-35,51,7,3,MN_INK);
    mail_rect(c,x-22,y-32,45,3,focus?MN_AMBER:PO_PAPER);
    mail_dot(c,x-12,y-22,2,MN_INK);
    mail_dot(c,x+12,y-22,2,MN_INK);
    mail_label(c,6+i,x,y-21,2,MN_INK);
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

static void mine_cue(canvas_t c, const sj_game_t *g, unsigned i, int action, int until,
                     bool focus, const sj_mine_feedback_t *f)
{
    int x=g->players[i].x/SJ_SUB;
    unsigned bit=1u<<i;
    bool hit=(g->mine.beam|g->mine.rock|g->mine.roof|g->mine.blame|f->late)&bit;
    bool rescue=g->mine.hung && !g->mine.resuming;
    int cue=sj_mine_cue(g);
    bool now=action && !g->retry && !g->won && until<=cue &&
             (action<3 || until>SJ_LAST_JUMP || (rescue && sj_mine_helpers(g,i)));
    /* A free jump before the stripe is not a successful tap for this stone. */
    bool launched=g->mine.air[i] && g->mine.air[i]>=until+SJ_RISE_TICKS-SJ_TAKEOFF;
    bool primed=!g->retry && !rescue && ((action>=3 && until<=cue && (g->players[i].queued || launched)) ||
                (g->level==SJ_FIRST_RIDE && g->players[i].queued));
    uint16_t coat=mail_coats[i], rim=hit?MN_HIT:focus?MN_AMBER:MN_INK;
    mail_round(c,x-24,10,49,74,10,rim);
    mail_round(c,x-21,13,43,68,7,MN_INK);
    mail_round(c,x-17,16,35,21,5,coat);
    mail_label(c,6+i,x,26,2,MN_INK);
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
        int charge=g->mine.lean[i]==action ? g->mine.press[i] : 0;
        for (int k=0;k<SJ_PRIME;++k)
            mail_rect(c,x-17+6*k,75,5,4,k<charge?MN_AMBER:MN_NIGHT);
    }
}

/* The smaller, muted strip belongs only to the local player. Its cue is
 * the following beat in that player's current position after the hoist. */
static void mine_preview(canvas_t c, const sj_game_t *g, unsigned focus, int beat)
{
    if (g->level!=SJ_MINE || !g->mine.step || g->mine.rotating || g->retry || g->won) return;
    int next=sj_mine_action(g,focus,beat+1);
    if (!next) return;
    int x=g->players[focus].x/SJ_SUB;
    mail_round(c,x-21,85,43,22,5,MN_INK);
    for (int k=-15;k<=-10;k+=5) {
        mail_line(c,x+k,92,x+k+4,96,1,MN_STEEL);
        mail_line(c,x+k,100,x+k+4,96,1,MN_STEEL);
    }
    x+=7;
    if (next<=SJ_RIGHT) {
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
    mine_slab(c,x-15,y+39,31,15,-15,1,MN_INK);
    mine_slab(c,x-10,y+36,21,10,-10,1,MN_AMBER);
}

/* Ease in and out on the lift, overhead rail and descent. Derive the entire
 * transfer from the checkpoint clock so a paused or rejoining guest sees it. */
static int mine_slide(int t, int ticks, int length)
{
    if (t<=0) return 0;
    if (t>=ticks) return length;
    return length*t*t*(3*ticks-2*t)/(ticks*ticks*ticks);
}

static void mine_hoist(canvas_t c, const sj_game_t *g, unsigned focus)
{
    enum { LIFT=SJ_HOIST/4, ROLL=SJ_HOIST-2*LIFT, HEIGHT=126 };
    int t=g->mine.step, span=((int)g->count-1)*SJ_PITCH;
    int x=SJ_LEAD-mine_slide(t-LIFT,ROLL,span);
    int y=SJ_RAIL-mine_slide(t<LIFT?t:SJ_HOIST-t,LIFT,HEIGHT);
    int shift=SJ_PITCH-mine_slide(t-LIFT,ROLL,SJ_PITCH);
    unsigned tail=sj_mine_seat(g,g->count-1);

    /* The old leader hangs from a trolley, the coupled cars roll forward. */
    for (unsigned pos=0; pos+1<g->count; ++pos) {
        unsigned i=sj_mine_seat(g,pos);
        int at=g->players[i].x/SJ_SUB-shift;
        if (pos) {
            mail_line(c,at+17,SJ_RAIL-18,at+SJ_PITCH-17,SJ_RAIL-18,4,MN_INK);
            mail_line(c,at+17,SJ_RAIL-18,at+SJ_PITCH-17,SJ_RAIL-18,1,MN_STEEL);
        }
        mine_wagon(c,g,i,i==focus,at,SJ_RAIL);
        if (i==focus) mine_marker(c,at,SJ_RAIL);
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
    mail_direction(c,x,y-99,-1,MN_LIGHT);
    mine_wagon(c,g,tail,tail==focus,x,y);
    if (tail==focus) mine_marker(c,x,y);
}

/* Keep the checkpoint on screen even when its lamp is behind the train.
 * The current lamp is gold, the completed ones mint and the rest dark. */
static void mine_sign(canvas_t c, const sj_game_t *g)
{
    int x=417;
    unsigned section=g->mine.section;
    mail_rect(c,x-33,0,5,17,MN_INK);
    mail_rect(c,x+29,0,5,17,MN_INK);
    mail_round(c,x-50,10,101,74,10,MN_INK);
    mail_round(c,x-46,14,93,66,6,MN(0x9e543b));
    mail_rect(c,x-41,16,83,3,MN(0xe49056));
    mail_dot(c,x-38,33,2,MN_INK);
    mail_dot(c,x+38,33,2,MN_INK);
    mail_label(c,5+section,x-19,33,3,MN_LIGHT);
    mail_line(c,x-4,42,x+4,23,2,MN_LIGHT);
    mail_label(c,5+SJ_MINE_SECTIONS,x+19,33,3,MN_LIGHT);
    mail_round(c,x-42,47,85,30,4,MN_INK);
    for (unsigned s=1;s<=SJ_MINE_SECTIONS;++s) {
        int lamp=x+((int)s-2)*27;
        bool done=s<section || g->won;
        uint16_t ink=done?MN_CYAN:s==section?MN_AMBER:MN(0x5c5376);
        mail_round(c,lamp-11,51,23,4,2,ink);
        mail_round(c,lamp-8,56,17,12,3,ink);
        mail_round(c,lamp-9,69,19,4,2,ink);
        if (done) {
            mail_line(c,lamp-4,61,lamp-1,64,1,MN_INK);
            mail_line(c,lamp-1,64,lamp+4,59,1,MN_INK);
        } else if (s==section) mail_round(c,lamp-3,57,7,10,3,PO_PAPER);
    }
}

/* Clear one lamp per car, even if another car is crossing the same stone.
 * At the station only a complete crossing counts. */
static void mine_training_lights(canvas_t c, const sj_game_t *g)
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
        uint16_t light=m->rock&(1u<<i)?MN_HIT:passed?MN_CYAN:MN_NIGHT;
        mail_dot(c,x,149,15,MN_INK);
        mail_dot(c,x,149,12,light);
        if (passed) {
            mail_line(c,x-6,149,x-2,153,2,MN_INK);
            mail_line(c,x-2,153,x+6,145,2,MN_INK);
        } else mail_label(c,6+i,x,149,2,light==MN_HIT?MN_INK:mail_coats[i]);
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
    if (seat) mail_direction(c,cx+40,130,-1,light);
    if (seat+1<g->count) mail_direction(c,cx-40,130,1,light);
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

static void mine_view(canvas_t c, const sj_game_t *g, unsigned focus)
{
    int until, beat=sj_mine_beat(g,&until);
    sj_mine_feedback_t feedback=sj_mine_feedback(g,beat,until);
    bool intro=g->level==SJ_FIRST_RIDE;
    int rewind=intro && g->retry ? SJ_CRASH-(int)g->retry : 0;
    int distance=mine_origin(g,g->mine.section)+mine_pixels(g,g->mine.section,g->mine.step)
                 -mine_slide(rewind-30,SJ_CRASH-30,g->mine.step);
    int grade=mine_grade(g);
    mine_cavern(c,g,distance);
    mine_daylight(c,g);
    mine_track(c,distance,grade);
    mail_rect(c,0,86,SJ_SIZE,8,MN_INK);
    mail_rect(c,0,89,SJ_SIZE,2,MN(0x675479));
    /* The previous beams scroll off screen behind the last car while
     * the first beam of the new section approaches from the right. */
    for (unsigned s=1;s<=SJ_MINE_SECTIONS;++s) {
        sj_mine_route_t route=sj_mine_route(g,s);
        int first=SJ_LEAD+mine_pixels(g,s,SJ_APPROACH)+mine_origin(g,s)-distance;
        if (first>SJ_SIZE+MN_STRIP) break;
        for (unsigned j=0;j<route.length;++j)
            mine_hurdle(c,first+(int)j*SJ_PITCH,sj_mine_tile(g,s,j),g,sj_mine_interval(g,s)==SJ_FAST_PITCH);
    }
    if (intro) mine_training_lights(c,g);
    if (g->mine.rotating) {
        mine_hoist(c,g,focus);
        for (unsigned i=0;i<g->count;++i) mine_cue(c,g,i,0,until,i==focus,&feedback);
        mine_sign(c,g);
        return;
    }
    int height[SJ_MAX];
    for (unsigned i=0;i<g->count;++i) {
        int y=g->players[i].y/SJ_SUB+mine_slope(g->players[i].x/SJ_SUB,grade);
        if (i+1==g->mine.hung) y=mine_hang_y(&g->mine,y);
        if (rewind && g->mine.section==SJ_MINE_SECTIONS && (g->mine.rock&(1u<<i)))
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
        mine_cue(c,g,i,rewind>30?0:action,until,i==focus,&feedback);
        if (intro && i==focus && action==3 && until<=SJ_MINE_CUE && until>SJ_LAST_JUMP &&
            !g->players[i].queued && !g->mine.air[i] && !g->retry) {
            int x=g->players[i].x/SJ_SUB, y=SJ_RAIL-110+bob(g->tick/4);
            mail_dot(c,x,y,19,MN_INK);
            mail_dot(c,x,y,16,MN_AMBER);
            mine_chevron(c,x,y-8,1,8,MN_INK);
            mail_rect(c,x-2,y-6,5,16,MN_INK);
        }
        if (i==focus) mine_marker(c,g->players[i].x/SJ_SUB,SJ_RAIL+mine_slope(g->players[i].x/SJ_SUB,grade));
        if (g->retry && rewind<30) mine_impact(c,g,i);
    }

    mine_preview(c,g,focus,beat);
    if (sj_mine_lesson_stop(g)) mine_lesson_gauge(c,g,beat);
    if (g->mine.hung) mine_hook(c,g,height[g->mine.hung-1]);
    mine_sign(c,g);
    if (g->won) cheer(c,g);
}
#undef MN
