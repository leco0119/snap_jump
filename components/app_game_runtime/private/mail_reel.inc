// SPDX-License-Identifier: Apache-2.0
/* Each hanging ring is above the actual mechanical detent. The three
 * long-rope stripes and one short-rope stripe also mark the rail stops.
 * The socket lights on foot contact, the check stays with the latch. */
static uint16_t reel_paint(unsigned gear)
{
    return gear==2 ? PO_RGB(0x65e2ec) : PO_GOLD;
}

static void reel_marks(canvas_t c,int x,int y,unsigned gear,uint16_t color)
{
    int length=gear==2?1:0;
    for (int j=-length;j<=length;++j)
        mail_round(c,x+j*6-2,y-4,4,9,2,color);
}

static void reel_stops(canvas_t c,const sj_game_t *g,sj_reel_t r)
{
    int far=sj_reel_stop(g,2), near=sj_reel_stop(g,1);
    if (r.gear==1)
        for (int j=far;j<near-25;j+=6) mail_dot(c,j,PO_TROLLEY,1,PO_INK);
    for (unsigned i=1;i<=2;++i) {
        int x=i==1?near:far;
        bool selected=r.gear==i;
        /* Hang the final pair below the rail, clear of the left jump key. */
        int y=PO_TROLLEY+(far<110?20:-20);
        mail_round(c,x-13,y-7,26,15,4,PO_INK);
        if (selected) mail_round(c,x-11,y-5,22,11,3,reel_paint(i));
        reel_marks(c,x,y,i,selected?PO_INK:reel_paint(i));
    }
}

static void mail_reel(canvas_t c,const sj_game_t *g)
{
    sj_reel_t r=sj_parcel_reel(g);
    if (!r.visible) return;
    if (g->mail.returning) reel_stops(c,g,r);
    int x=r.x,y=r.y;
    if (g->mail.returning) {
        mail_panel(c,x-31,SJ_LOW,62,32,PO_PAPER);
        mail_badge(c,r.base,x,PO_PAD_Y);
        for (int d=-1;d<=1;d+=2) {
            int at=x+d*20;
            mail_dot(c,at,PO_PAD_Y,7,PO_INK);
            mail_dot(c,at,PO_PAD_Y,5,reel_paint(d<0?2:1));
        }
    }
    int side=g->mail.parcel.leg?1:-1;
    /* With two legs the first reel shares D with the waiting pair.
     * Leave room for the parked trolley's claw just above the rings. */
    /* On the outward leg the dormant A slot sits left of the reel. */
    int hub=g->mail.returning ? x+side*(g->count<=4 && !g->mail.parcel.leg?68:49) : x;
    if (hub>SJ_SIZE-24) hub=SJ_SIZE-24;
    if (hub<24) hub=24;
    bool solo=r.top==r.base;
    bool stacked=solo || g->players[r.top].support==(int)r.base;
    mail_round(c,x-29,y-34,59,9,4,PO_INK);
    mail_round(c,x-26,y-32,53,4,2,PO_WOOD);
    mail_line(c,x,y-30,hub,y-43,2,PO_INK);
    bool ready=solo?(r.side || r.gear):stacked;
    mail_panel(c,hub-19,y-(solo?65:75),38,solo?35:55,ready?PO_MINT:PO_PAPER);
    if (!solo) mail_badge(c,r.top,hub+(stacked?0:side*4),y-59);
    mail_badge(c,r.base,hub,solo?y-48:y-37);
    for (unsigned i=1;i<=2;++i) {
        int dx=i==2?-1:1;
        int at=x+dx*20;
        uint16_t color=reel_paint(i);
        bool standing=r.side==i;
        bool latched=r.gear==i;
        mail_rect(c,at-3,y-28,7,20,PO_INK);
        mail_rect(c,at-1,y-28,3,17,color);
        mail_dot(c,at,y,17,PO_INK);
        mail_dot(c,at,y,14,latched?PO_MINT:color);
        if (latched) paint(c,ART_on,at-12,y-12);
        else reel_marks(c,at,y,i,PO_INK);
        /* Preserve the landing shadow and carrier footprints under the
         * active hook. The two contacts live at the lip of the floor. */
        int left=x+dx*22-16;
        mail_round(c,left-2,SJ_LOW-4,36,13,4,PO_INK);
        mail_round(c,left,SJ_LOW-1,32,7,3,standing?PO_MINT:color);
        if (standing && !latched && g->players[r.top].contact!=SJ_AIR) {
            mail_up(c,at,y+40,stacked?PO_MINT:color);
        } else if (!standing) {
            for (int d=-1;d<=1;d+=2)
                mail_line(c,at-3*dx,SJ_LOW+2+3*d,at+2*dx,SJ_LOW+2,1,PO_INK);
        }
    }
}
