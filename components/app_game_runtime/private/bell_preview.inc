// SPDX-License-Identifier: Apache-2.0
/* Both little stages run on the game clock. Pause, replay and a guest
 * joining at the mooring all see the same part of the demonstration. */
static void bell_title(canvas_t c,int center,unsigned bell)
{
    static const uint16_t title[8][11]={
        {0x120,0x120,0x27f,0x241,0x68a,0x208,0x22a,0x22a,0x249,0x208,0x218}, /* 你 */
        {0x108,0x104,0x7bf,0x100,0x122,0x1a2,0x312,0x514,0x104,0x17f,0x300}, /* 拉 */
        {0x04a,0x389,0x088,0x7ff,0x089,0x0ba,0x38c,0x48c,0x095,0x0a5,0x183}, /* 我 */
        {0x794,0x494,0x4d5,0x7b6,0x114,0x594,0x536,0x555,0x594,0x625,0x047}, /* 跳 */
        {0x7ff,0x401,0x5fd,0x401,0x5fd,0x505,0x505,0x505,0x5fd,0x401,0x407}, /* 同 */
        {0x118,0x3d4,0x254,0x314,0x263,0x7c0,0x25f,0x351,0x251,0x251,0x4df}, /* 船 */
        {0x124,0x124,0x2ff,0x224,0x6ff,0x200,0x27e,0x242,0x27e,0x242,0x27e}, /* 借 */
        {0x020,0x020,0x020,0x3fe,0x022,0x042,0x042,0x082,0x102,0x20a,0x406} /* 力 */
    };
    for (int i=0;i<4;++i) {
        const uint16_t *glyph=title[i+(bell==SJ_GOLD ? 0 : 4)];
        for (int y=0;y<11;++y)
            for (int x=0;x<11;++x)
                if (glyph[y]&(1<<(10-x)))
                    mail_rect(c,center-50+i*26+2*x,17+2*y,2,2,PO_INK);
    }
}

static void bell_actor(canvas_t c,unsigned seat,int x,int y,int stride)
{
    for (int d=-1;d<=1;d+=2)
        mail_round(c,x+5*d-3,y-5+(stride*d<0 ? -2 : 0),7,5,2,PO_INK);
    mail_round(c,x-10,y-18,21,15,5,PO_INK);
    mail_round(c,x-7,y-14,15,8,3,PO_PAPER);
    for (int d=-1;d<=1;d+=2) mail_rect(c,x+3*d-1,y-12,3,4,PO_INK);
    mail_round(c,x-11,y-30,23,16,5,PO_INK);
    mail_round(c,x-9,y-28,19,11,3,mail_coats[seat]);
    mail_label(c,SJ_MAX+seat,x,y-23,1,PO_INK);
}

static int bell_lerp(int t,int a,int b,int from,int to)
{
    if (t<=a) return from;
    if (t>=b) return to;
    return from+(to-from)*(t-a)/(b-a);
}

/* The operator stays on the quay. The hook outruns the empty boat,
 * leaving the passenger suspended until the winch catches up. */
static void bell_winch(canvas_t c,int x,unsigned driver,unsigned rider,int t)
{
    int boat=t<0 ? bell_lerp(t,-96,-39,139,46) :
             t<160 ? bell_lerp(t,5,48,46,67) : bell_lerp(t,166,216,67,139);
    int ring=bell_lerp(t,99,151,67,139);
    int lift=bell_lerp(t,60,81,0,15)-bell_lerp(t,230,248,0,15);
    int gate=bell_lerp(t,81,102,86,134);
    mail_round(c,x+8,109,17,24,4,PO_INK);
    mail_rect(c,x+11,112,11,18,PO_WOOD);
    mail_round(c,x+162,110,49,25,5,PO_INK);
    mail_round(c,x+165,113,43,19,3,PO_WOOD);
    mail_rect(c,x+61,49,85,4,PO_INK);
    mail_rect(c,x+ring-2,52,5,8,PO_INK);
    mail_dot(c,x+ring,58,8,PO_INK);
    mail_dot(c,x+ring,58,5,PO_GOLD);
    mail_dot(c,x+ring,58,2,PO_INK);
    if (t>=0 && gate<134) {
        mail_round(c,x+98,gate,12,137-gate,3,PO_INK);
        for (int y=gate+3;y<132;y+=8) mail_rect(c,x+101,y,6,4,PO_RED);
    }
    relay_rope(c,x+boat+19,119,x+169,101,PO_WOOD);
    mail_panel(c,x+boat-23,109,46,18,PO_WOOD);
    mail_rect(c,x+boat-19,112,38,4,PO_GOLD);
    if (t<0) {
        int step=bell_lerp(t,-35,-5,0,30);
        bell_actor(c,rider,x+17+step,109-step*(30-step)/10,0);
    } else {
        int at=x+(lift ? ring : boat);
        if (lift>=12)
            for (int d=-1;d<=1;d+=2)
                mail_line(c,at+d*9,109-lift-10,at+d*4,62,2,PO_INK);
        bell_actor(c,rider,at,109-lift,0);
        if (lift>=12) {
            mail_dot(c,at,58,8,PO_INK);
            mail_dot(c,at,58,5,PO_MINT);
            mail_dot(c,at,58,2,PO_INK);
        }
    }
    int moving=t<-39 || (t>=5 && t<48) || (t>=166 && t<216);
    bell_actor(c,driver,x+193,110,moving ? bob(t/2) : 0);
    mail_dot(c,x+169,100,11,PO_INK);
    mail_dot(c,x+169,100,8,PO_GOLD);
    mail_line(c,x+169,100,x+169+2*bob(boat/2),100+2*bob(boat/2+3),2,PO_INK);
    if (moving) relay_arrow(c,x+176,68,t<0 ? -1 : 1,PO_INK);
    if (t>=43 && t<78) {
        mail_line(c,x+45,94,x+45,75,2,PO_INK);
        for (int d=-1;d<=1;d+=2) mail_line(c,x+45,75,x+45+d*6,81,2,PO_INK);
    }
}

/* Miniature hats leave room for a two-high stack and both jump arcs.
 * Seats match the full-sized passengers below the bell. */
static void bell_balancer(canvas_t c,unsigned seat,int x,int y,int stride)
{
    for (int d=-1;d<=1;d+=2)
        mail_round(c,x+4*d-2,y-4-(stride*d>0 ? 2 : 0),5,4,2,PO_INK);
    mail_round(c,x-8,y-13,17,11,4,PO_INK);
    mail_round(c,x-5,y-10,11,6,2,PO_PAPER);
    for (int d=-1;d<=1;d+=2) mail_rect(c,x+3*d-1,y-9,2,4,PO_INK);
    mail_round(c,x-9,y-20,19,11,3,PO_INK);
    mail_round(c,x-7,y-19,15,8,2,mail_coats[seat]);
    mail_label(c,SJ_MAX+seat,x,y-15,1,PO_INK);
}

/* The branch rises out of the log once it reaches the keel. */
static void bell_pivot(canvas_t c,int mid,int tilt,int t)
{
    int log=mid+bell_lerp(t,0,41,86,0)+bell_lerp(t,313,356,0,-86);
    mail_dot(c,log,124,12,PO_INK);
    mail_dot(c,log,124,9,PO_WOOD);
    mail_dot(c,log,124,6,PO_GOLD);
    mail_dot(c,log,124,3,PO_WOOD);
    for (int d=-83;d<=83;++d) {
        int y=106+d*tilt/83;
        mail_rect(c,mid+d,y,1,10,PO_INK);
        if (d>-81 && d<81) mail_rect(c,mid+d,y+2,1,6,PO_WOOD);
        if (d>-81 && d<81) mail_rect(c,mid+d,y+2,1,3,PO_MINT);
    }
    if (t<41 || t>=313) return;
    int top=bell_lerp(t,41,56,110,76)+bell_lerp(t,295,313,0,34);
    mail_round(c,mid-5,top,11,117-top,3,PO_INK);
    mail_round(c,mid-3,top+2,7,113-top,1,PO_WOOD);
    if (top<94) relay_rope(c,mid+3,top+17,mid+9,top+11,PO_WOOD);
    mail_round(c,mid-6,top,13,7,3,PO_INK);
    mail_rect(c,mid-4,top+2,9,3,PO_GOLD);
}

/* Both leaps pass above the same branch. Interpolate the two halves of
 * each parabola separately because the boat tilts under the landing. */
static int bell_arc(int t,int a,int b,int from,int high,int to)
{
    int z=bell_lerp(t,a,b,-64,64);
    return high+(z<0 ? from-high : to-high)*z*z/4096;
}

static void bell_balance(canvas_t c,int x,unsigned driver,unsigned rider,int tick)
{
    /* Alternate a steady counterweight at the bow with a shorter run
     * followed by a stomp. In both cases the first jumper pays it back. */
    int mid=x+111, t=tick%360;
    bool kick=tick>=360;
    int tilt=bell_lerp(t,0,24,0,-14)+bell_lerp(t,123,172,0,15);
    if (kick) tilt+=bell_lerp(t,195,224,0,-12)+bell_lerp(t,233,244,0,26);
    else tilt+=bell_lerp(t,173,213,0,14);
    tilt-=bell_lerp(t,314,359,0,15);
    bell_pivot(c,mid,tilt,t);

    int a=bell_lerp(t,0,25,-9,-36)+bell_lerp(t,172,204,0,-15);
    int b=bell_lerp(t,0,25,-39,-66)+bell_lerp(t,68,96,0,30);
    b+=bell_lerp(t,115,168,0,82)+bell_lerp(t,172,209,0,kick ? 10 : 26);
    a+=bell_lerp(t,245,295,0,86);
    int ay=106+a*tilt/83, by=106+b*tilt/83;
    if (t>=55 && t<96) by=bell_arc(t,55,96,117,81,92);
    if (t>=96 && t<115) by=ay-20;
    if (t>=115 && t<168) by=bell_arc(t,115,168,92,66,106);
    if (kick && t>=193 && t<233) by=bell_arc(t,193,233,106,80,99);
    if (t>=245 && t<295) ay=bell_arc(t,245,295,97,66,112);

    if (t<33) relay_arrow(c,mid-36,61,-1,PO_INK);
    if (t>=93 && t<122) relay_arrow(c,mid+7,60,1,PO_INK);
    if (t>=173 && t<204) relay_arrow(c,mid-55,61,-1,PO_INK);
    if (t>=179 && t<238 && (!kick || t<193)) relay_stomp(c,mid+b,71,t);
    if (kick && t>=233 && t<250) {
        for (int d=-1;d<=1;d+=2)
            mail_line(c,mid+b+11*d,by-4,mid+b+17*d,by-11,2,PO_GOLD);
    }
    if (t>=226 && t<256) {
        int at=mid+a-17;
        mail_line(c,at,89,at,72,2,PO_INK);
        for (int d=-1;d<=1;d+=2) mail_line(c,at,72,at+5*d,78,2,PO_INK);
    }
    int step=t<25 || (t>=172 && t<209) ? bob(t/2) : 0;
    bell_balancer(c,rider,mid+a,ay,step);
    bell_balancer(c,driver,mid+b,by,-step);
}

static void bell_preview(canvas_t c,const sj_game_t *g,unsigned bell)
{
    const sj_meadow_t *r=&g->meadow;
    bool gold=bell==SJ_GOLD, live=r->phase==2;
    int x=gold ? 10 : 248, at=SJ_FERRY_BELL_X+(gold ? -SJ_BELL_OFFSET : SJ_BELL_OFFSET);
    int y=SJ_FERRY_BELL_Y-10;
    unsigned crew=r->team, shore=((1u<<g->count)-1)^crew;
    unsigned driver=0,rider=0;
    bool aimed=false;
    for (unsigned i=0;i<g->count;++i) {
        if (crew&(1u<<i)) {
            driver=i;
            if (sj_bell_above(&g->players[i])==bell) aimed=true;
        }
        if (shore&(1u<<i)) rider=i;
    }
    bool picked=r->hook==bell, glow=picked || (live && aimed);
    uint16_t tint=r->timer && (r->timer/5)%2 ? PO_RED : relay_color(bell);
    /* Keep the titles between the jump pads and both full-size stages
     * just below them. Only the animation uses the offset canvas. */
    int title=gold?169:311;
    relay_rope(c,at,170,at,y-12,tint);
    if (glow) mail_round(c,x-5,78,232,109,15,PO_PAPER);
    mail_panel(c,title-65,9,130,88,tint);
    bell_title(c,title,bell);
    relay_eye(c,title,59,bell);
    mail_panel(c,x,83,222,99,tint);
    mail_round(c,x+7,89,208,86,6,PO_PAPER);
    mail_round(c,x+7,160,208,16,5,PO_SKY);
    canvas_t stage={c.data+39*c.pitch,c.pitch};
    if (gold) bell_winch(stage,x,driver,rider,(int)(g->tick%360)-100);
    else bell_balance(stage,x,driver,rider,(int)(g->tick%720));
    if (glow || live) {
        mail_dot(c,at,y,glow ? 25 : 21,glow ? PO_PAPER : PO_INK);
        mail_dot(c,at,y,glow ? 21 : 18,tint);
    }
    paint(c,r->hook && !picked ? ART_bellOff : gold ? ART_bell1 : ART_bell5,at-13,y-16);
    if (live && !r->timer) {
        int d=gold ? -1 : 1;
        relay_arrow(c,at+42*d,y,d,PO_INK);
        if (glow) {
            int tip=y+35+bob(g->tick/5);
            for (int k=-1;k<=1;k+=2) mail_line(c,at,tip,at+6*k,tip+6,2,PO_PAPER);
        }
    }
    if (picked || r->timer) {
        mail_dot(c,at+16,y-14,10,PO_INK);
        if (picked) {
            mail_line(c,at+11,y-14,at+15,y-10,1,PO_PAPER);
            mail_line(c,at+15,y-10,at+21,y-18,1,PO_PAPER);
        } else for (int d=-1;d<=1;d+=2)
            mail_line(c,at+12,y-14+4*d,at+20,y-14-4*d,1,PO_PAPER);
    }
}
