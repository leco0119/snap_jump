// SPDX-License-Identifier: Apache-2.0
/* The cars have fixed lanes in screen space. Move the scenery and the
 * hazards underneath them, using only the received simulation state. */
#define MN(v) ((((v) >> 8) & 0xf800) | (((v) >> 5) & 0x07e0) | (((v) >> 3) & 31))
enum {
    MN_INK=MN(0x181731), MN_NIGHT=MN(0x282542),
    MN_AMBER=MN(0xffc14f), MN_LIGHT=MN(0xffedac), MN_CYAN=MN(0x71f1db),
    MN_HIT=MN(0xff644e), MN_STEEL=MN(0xa5afd2),
    MN_LAMP_START=84, MN_LAMP_GAP=172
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
    bool entering=saved && m->section==checkpoint && m->step<SJ_APPROACH-SJ_PEDAL_CUE;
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

static void mine_cavern(canvas_t c, const sj_game_t *g)
{
    /* Tint the cavern only after the tail clears the last hazard. Use total
     * distance for all parallax layers so that changing sections never
     * resets the moving track or the phase of the wheels. */
    static const uint16_t colors[SJ_MINE_SECTIONS][4]={
        {MN(0x295875),MN(0x6ad7c4),MN(0x70addd),MN(0x83d8ea)},
        {MN(0x453e76),MN(0x69c5c5),MN(0xaf85df),MN(0x788edf)},
        {MN(0x693759),MN(0xdf799c),MN(0xf0af76),MN(0xb784d6)}
    };
    int step=(int)g->elapsed;
    unsigned tick=g->tick, section=g->mine.section;
    unsigned left=sj_mine_end(g->count,section)-g->mine.step;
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
        int at=middle+(int)sj_mine_offset(g->count,s)/2;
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

static void mine_track(canvas_t c, int step)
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
        mail_round(c,x,y+8,23,17,3,MN_INK);
        mail_round(c,x+2,y+10,19,12,2,MN(0xa4624e));
        mail_rect(c,x+2,y+14,17,3,MN(0xd58b5d));
    }
    mail_rect(c,0,y,SJ_SIZE,13,MN_INK);
    mail_rect(c,0,y+2,SJ_SIZE,7,MN_STEEL);
    mail_rect(c,0,y+2,SJ_SIZE,3,MN(0xdeddf0));
}

static void mine_chevron(canvas_t c, int x, int y, int d, int w, uint16_t color)
{
    mail_line(c,x-w,y+d*w,x,y,w>6?2:1,color);
    mail_line(c,x,y,x+w,y+d*w,w>6?2:1,color);
}

static void mine_hurdle(canvas_t c, int x, sj_obstacle_t kind)
{
    if (x<-30 || x>SJ_SIZE+32) return;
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
        int h=roof?32:70, y=SJ_RAIL-h;
        mine_slab(c,x-22,SJ_RAIL-1,45,12,-h,20,MN_INK);
        mine_slab(c,x-18,SJ_RAIL-2,37,11,-h+4,16,roof?MN(0x348887):MN(0xb85836));
        mine_slab(c,x-18,SJ_RAIL-2,6,11,-h+4,8,cue);
        mine_slab(c,x-7,y+3,16,-1,9,10,blend(cue,PO_PAPER,11));
        int gy=SJ_RAIL-(roof?13:32);
        mail_round(c,x-11,gy-(roof?8:17),23,roof?18:34,6,MN_INK);
        mine_chevron(c,x,gy-(roof?3:11),1,7,cue);
        if (!roof) mine_chevron(c,x,gy+1,1,7,cue);
        /* This patch on the rail passes the wheel during the takeoff window. */
        mail_rect(c,x-22,SJ_RAIL,15,10,MN_AMBER);
        mail_rect(c,x-20,SJ_RAIL,4,10,PO_PAPER);
    }
}

static void mine_wheel(canvas_t c, int x, int y, int step)
{
    static const int8_t spokes[]={0,3,4,3,0,-3,-4,-3};
    int dx=spokes[(step/4)%8], dy=spokes[(step/4+2)%8];
    mail_dot(c,x,y,8,MN_INK);
    mail_dot(c,x,y,5,MN_STEEL);
    mail_dot(c,x+dx,y+dy,1,PO_PAPER);
    mail_dot(c,x,y,2,MN_NIGHT);
}

static void mine_wagon(canvas_t c, const sj_game_t *g, unsigned i, bool focus)
{
    const sj_mine_t *m=&g->mine;
    int x=g->players[i].x/SJ_SUB, y=g->players[i].y/SJ_SUB;
    int dir=(m->lean[i]==SJ_RIGHT)-(m->lean[i]==SJ_LEFT);
    bool air=m->air[i]!=0, crash=(m->beam|m->rock|m->roof)&(1u<<i);
    uint16_t coat=mail_coats[i];
    if (air) {
        uint16_t glow=m->source[i]?MN_AMBER:MN_CYAN;
        for (int j=-1;j<=1;++j)
            mail_round(c,x+11*j-2,y+3,4,j?12:22,2,glow);
    }
    for (int j=-1;j<=1;j+=2) mine_wheel(c,x+j*13,y-7,(int)g->elapsed);

    /* Lower the helmet into the tub to duck. Keep the number on the
     * same colour even as the rider reaches across towards a neighbour. */
    int hx=x+9*dir, hy=y-(dir?60:77);
    if (!dir && !air) hy+=bob(g->tick/6+3*i)/2;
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
    mine_slab(c,x-23,y-32,47,5,21,37,MN_INK);
    mine_slab(c,x-20,y-31,41,5,18,31,coat);
    mail_round(c,x-25,y-35,51,7,3,MN_INK);
    mail_rect(c,x-22,y-32,45,3,focus?MN_AMBER:PO_PAPER);
    mail_dot(c,x-12,y-22,2,MN_INK);
    mail_dot(c,x+12,y-22,2,MN_INK);
    mail_label(c,6+i,x,y-21,2,MN_INK);
}

static void mine_spring(canvas_t c, const sj_game_t *g, unsigned i, int action)
{
    const sj_mine_t *m=&g->mine;
    int x=g->players[i].x/SJ_SUB, y=g->players[i].y/SJ_SUB;
    /* The airborne car keeps its original source, even if a teammate
     * releases the lever or changes sides before landing. */
    unsigned from=m->air[i]?m->source[i]:sj_mine_helpers(g,i);
    bool wrong=action==3 || (m->roof&(1u<<i));
    uint16_t light=wrong?MN_HIT:MN_LIGHT;
    for (unsigned j=0;j<g->count;++j) {
        if (!(from&(1u<<j))) continue;
        int dir=j>i?-1:1;
        int a=x+dir*(SJ_PITCH-25), b=x+dir*17;
        uint16_t wire=m->blame&(1u<<j)?MN_HIT:light;
        mail_line(c,a,SJ_RAIL-26,b,y-9,4,MN_INK);
        mail_line(c,a,SJ_RAIL-26,b,y-9,2,wire);
        mail_dot(c,b,y-9,3,wire);
    }
    int dir=(m->lean[i]==SJ_RIGHT)-(m->lean[i]==SJ_LEFT);
    if (dir) {
        int gx=x+dir*25, gy=y-33+m->press[i];
        mail_line(c,x+dir*11,gy-4,gx,gy,5,MN_INK);
        mail_line(c,x+dir*11,gy-4,gx,gy,2,mail_coats[i]);
        mail_dot(c,gx,gy,6,MN_INK);
        mail_dot(c,gx,gy,4,PO_PAPER);
    }
    mail_rect(c,x-6,y-12,13,12,MN_INK);
    int h=from&&!m->air[i]?2:4;
    for (int k=0;k<3;++k)
        mail_line(c,x+(k%2?4:-4),y-1-k*h,x+(k%2?-4:4),y-1-(k+1)*h,1,from?light:MN_STEEL);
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
                mail_direction(c,x,y-74,i>j?1:-1,MN_HIT);
            else if ((m->rock&(1u<<j)) && (m->wrong[j]&bit))
                mail_direction(c,x,y-74,i>j?-1:1,MN_HIT);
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

static void mine_cue(canvas_t c, const sj_game_t *g, unsigned i, int action, int until, bool focus)
{
    int x=g->players[i].x/SJ_SUB;
    bool hit=(g->mine.beam|g->mine.rock|g->mine.roof|g->mine.blame)&(1u<<i);
    bool now=action && !g->retry && !g->won &&
             (action<3 ? until<=SJ_PEDAL_CUE : until<=SJ_JUMP_CUE && until>=8);
    uint16_t coat=mail_coats[i], rim=hit?MN_HIT:focus?MN_AMBER:MN_INK;
    mail_round(c,x-24,10,49,74,10,rim);
    mail_round(c,x-21,13,43,68,7,MN_INK);
    mail_round(c,x-17,16,35,21,5,coat);
    mail_label(c,6+i,x,26,2,MN_INK);
    if (now) mail_round(c,x-17,40,35,34,6,action==3?MN_CYAN:MN_AMBER);
    uint16_t ink=now?MN_INK:action==3?MN_CYAN:action==4?MN_AMBER:PO_PAPER;
    if (g->won) {
        mail_line(c,x-9,56,x-3,62,3,MN_CYAN);
        mail_line(c,x-3,62,x+9,49,3,MN_CYAN);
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
    if (action && until<SJ_PITCH) {
        int width=until>0?34*(SJ_PITCH-until)/SJ_PITCH:34;
        mail_rect(c,x-17,76,width,2,now?MN_LIGHT:coat);
    }
    if (focus) {
        mine_slab(c,x-15,SJ_RAIL+39,31,15,-15,1,MN_INK);
        mine_slab(c,x-10,SJ_RAIL+36,21,10,-10,1,MN_AMBER);
    }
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

static void mine_view(canvas_t c, const sj_game_t *g, unsigned focus)
{
    int until, beat=sj_mine_beat(g,&until);
    mine_cavern(c,g);
    mine_track(c,(int)g->elapsed);
    mail_rect(c,0,86,SJ_SIZE,8,MN_INK);
    mail_rect(c,0,89,SJ_SIZE,2,MN(0x675479));
    /* The previous beams scroll off screen behind the last car while
     * the first beam of the new section approaches from the right. */
    for (unsigned s=1;s<=SJ_MINE_SECTIONS;++s) {
        int first=SJ_LEAD+SJ_APPROACH+(int)sj_mine_offset(g->count,s)-(int)g->elapsed;
        if (first>SJ_SIZE+32) break;
        unsigned length=sj_mine_length(s);
        for (unsigned j=0;j<length;++j)
            mine_hurdle(c,first+(int)j*SJ_PITCH,sj_mine_obstacle(s,j));
    }
    for (unsigned i=1;i<g->count;++i) {
        int x=g->players[i].x/SJ_SUB, y=g->players[i].y/SJ_SUB;
        int next=g->players[i-1].y/SJ_SUB;
        mail_line(c,x+17,y-18,x+SJ_PITCH-17,next-18,4,MN_INK);
        mail_line(c,x+17,y-18,x+SJ_PITCH-17,next-18,1,MN_STEEL);
    }
    for (unsigned i=0;i<g->count;++i) mine_wagon(c,g,i,i==focus);
    for (unsigned i=0;i<g->count;++i) {
        int action=until < -SJ_DUCK_RADIUS ? 0 : sj_mine_action(g,i,beat);
        mine_spring(c,g,i,action);
        mine_cue(c,g,i,action,until,i==focus);
        if (g->retry) mine_impact(c,g,i);
    }

    mine_sign(c,g);
    if (g->won) cheer(c,g);
}
#undef MN
