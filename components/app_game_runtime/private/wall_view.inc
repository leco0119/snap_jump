// SPDX-License-Identifier: Apache-2.0
/* A low bell carried on a branch, and a high bell on a counterweighted
 * pulley. A numbered, colored tag identifies the new passenger in-world. */
static void wall_chime(canvas_t c, const sj_game_t *g, unsigned rider, bool high)
{
    unsigned index=high ? 1 : 0;
    bool rung=g->meadow.phase>index, current=g->meadow.phase==index;
    int pulse=g->meadow.phase==index+1 ? (int)g->meadow.timer : 0;
    int x=high ? 270 : 165;
    int tip=high ? 104+3*(int)g->meadow.travel : 240;
    if (rung) tip-=2*(30-pulse);
    int y=tip-32;
    int swing=rung ? bob(g->tick/2)*pulse/8 : bob(g->tick/6+index);
    mail_line(c,x,high?49:123,x+swing,y+4,2,PO_INK);
    mail_line(c,x,high?49:123,x+swing,y+4,1,PO_PAPER);
    x+=swing;
    if (current) {
        mail_dot(c,x,y+16,22,PO_PAPER);
        mail_dot(c,x,y+16,19,PO_GOLD);
    }
    paint(c,current||rung ? ART_bell0+rider : ART_bellOff,x-13,y);
    if (current) {
        int tag=x-35;
        mail_dot(c,tag,y+16,13,PO_INK);
        mail_dot(c,tag,y+16,10,mail_coats[rider]);
        paint(c,ART_number0+rider,tag-8,y+7);
    }
    if (rung) {
        mail_dot(c,x+17,y+6,10,PO_INK);
        mail_line(c,x+12,y+6,x+16,y+10,1,PO_MINT);
        mail_line(c,x+16,y+10,x+22,y+2,1,PO_MINT);
        if (pulse>5) {
            int dist=40-pulse/2;
            for (int d=-1;d<=1;d+=2) {
                mail_line(c,x+d*dist,y+16,x+d*(dist+7),y+16,1,PO_PAPER);
                mail_line(c,x+d*dist,y+23,x+d*(dist+6),y+27,1,PO_GOLD);
            }
        }
    }
}

static void wall_view(canvas_t c,const sj_game_t *g,unsigned focus)
{
    (void)focus;
    unsigned rider=0;
    while (rider+1<g->count && !(g->meadow.team&(1u<<rider))) ++rider;
    /* Keep the middle of the canopy open around the counterweight. */
    for (int d=3;d>=0;d-=3) {
        uint16_t bark=d ? 0x7247 : PO_WOOD;
        mail_line(c,21,336,64,132,14+d,bark);
        mail_line(c,64,136,186,117,8+d,bark);
        mail_line(c,56,179,119,126,6+d,bark);
        mail_line(c,61,151,25,105,7+d,bark);
    }
    mail_line(c,41,271,53,215,2,0xe48a);
    mail_line(c,45,210,42,225,2,0x7247);
    mail_line(c,25,302,31,273,2,0x7247);
    static const int leaves[][3]={
        {6,101,39},{69,67,62},{147,82,38},{177,85,31},{119,52,40},{16,53,47},{55,91,37}
    };
    for (unsigned i=0;i<sizeof(leaves)/sizeof(leaves[0]);++i) {
        int x=leaves[i][0],y=leaves[i][1],r=leaves[i][2];
        mail_dot(c,x,y,r,PO_TEAL);
        mail_dot(c,x+1,y-6,r-4,0x454e);
        mail_dot(c,x-6,y-15,r/2,0x86f0);
    }
    for (int i=0;i<5;++i) {
        int x=16+38*i, y=64+(i*29)%41;
        mail_line(c,x,y,x+2,y-8,1,PO_TEAL);
        mail_dot(c,x,y,6,PO_GOLD);
        mail_dot(c,x-2,y-2,2,PO_PAPER);
    }
    /* Follow the green cable from the floor up to the pulley's axle. */
    mail_rect(c,297,49,6,SJ_LOW-49,PO_INK);
    mail_rect(c,299,49,2,SJ_LOW-49,PO_MINT);
    for (int y=77-(int)g->meadow.travel%18;y<282;y+=18)
        mail_round(c,296,y,8,5,2,PO_GOLD);
    mail_round(c,245,37,63,17,6,PO_INK);
    mail_round(c,248,40,57,11,4,PO_WOOD);
    mail_dot(c,285,51,18,PO_INK);
    mail_dot(c,285,51,14,PO_GOLD);
    for (int i=0;i<4;++i) {
        unsigned t=g->meadow.travel+4*i;
        mail_dot(c,285+3*bob(t),51+3*bob(t+4),3,PO_WOOD);
    }
    wall_chime(c,g,rider,false);
    wall_chime(c,g,rider,true);
    paint(c,ART_ridge,-3,SJ_LOW-2);
    paint(c,ART_flowers,34,SJ_LOW-38);
    flag(c,g,SJ_LOW);
    if (!g->lift) paint(c,ART_gate,282,SJ_LOW-63);
    mail_round(c,111,SJ_LOW-3,182,43,8,PO_INK);
    mail_round(c,114,SJ_LOW,176,8,3,PO_MINT);
    fg_weight_row(c,202,SJ_LOW+16,g->count-1,sj_total(g->plate),PO_MINT,false);
}
