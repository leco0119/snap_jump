// SPDX-License-Identifier: Apache-2.0
/* Two-way airmail. The red letter's matching box is on the right. The
 * blue letter travels left. One and two seal dots distinguish them even
 * when the two flight paths cross. Coordinates are station numbers. */
enum { CROSS_HIGH_Y=PO_NET-SJ_HAT, CROSS_RACK=PO_LETTER-SJ_HAT };
static const uint16_t cross_colors[2]={PO_RGB(0xf25445),PO_RGB(0x357beb)};

static void cross_envelope(canvas_t c,unsigned i,int x,int y)
{
    mail_round(c,x-22,y-15,45,31,5,PO_INK);
    mail_round(c,x-19,y-12,39,25,3,cross_colors[i]);
    for (int d=-1;d<=1;d+=2) {
        mail_line(c,x+d*17,y-9,x,y+2,1,PO_PAPER);
        mail_line(c,x+d*17,y+9,x+d*11,y+3,1,PO_INK);
    }
    mail_dot(c,x,y+2,7,PO_INK);
    mail_dot(c,x,y+2,5,PO_PAPER);
    if (!i) mail_dot(c,x,y+2,2,PO_INK);
    else for (int d=-1;d<=1;d+=2) mail_dot(c,x+d*2,y+2,1,PO_INK);
}

static void cross_box(canvas_t c,unsigned i,bool done)
{
    mail_edge_slot(c,i?1:SJ_MAX,done?PO_TEAL:cross_colors[i],done,SJ_LETTERS);
}

static void cross_lamp(canvas_t c,int x,bool on,bool live)
{
    mail_rect(c,x-3,23,6,30,PO_WOOD);
    mail_dot(c,x,68,20,PO_INK);
    mail_dot(c,x,68,17,on?PO_TEAL:live?PO_GOLD:PO_WOOD);
    mail_dot(c,x,68,13,on?PO_MINT:live?PO_PAPER:PO_RGB(0xf1cd9a));
    if (on) paint(c,ART_on,x-12,56);
    else mail_up(c,x,68,live?PO_GOLD:PO_PAPER);
}

/* When both couriers arrive, show the two alternatives above the crossing.
 * Drop the unused one as soon as a team actually builds the tower. */
static void cross_tower(canvas_t c,const sj_game_t *g,int x,unsigned base,unsigned rider,
                        int dir,uint16_t color,bool live,bool level)
{
    bool seated=g->players[rider].support==(int)base;
    bool ready=live && (level || seated);
    mail_panel(c,x-32,42,65,54,ready?PO_MINT:PO_PAPER);
    if (level) {
        mail_badge(c,rider,x-14*dir,69);
        mail_badge(c,base,x+14*dir,69);
        return;
    }
    mail_badge(c,base,x-16*dir,80);
    mail_badge(c,rider,x-(seated?16:9)*dir,58);
    if (color==PO_GOLD) mail_up(c,x+14*dir,69,ready?PO_MINT:color);
    else mail_direction(c,x+14*dir,69,dir,color);
}

static void cross_launch(canvas_t c,int x,int dir,bool ready)
{
    int dx=mail_x(1)==x || mail_x(SJ_MAX)==x ? 58 : 32;
    for (int j=1;j<=9;++j)
        mail_dot(c,x+dir*j*dx/10,188-j*8,2,ready?PO_TEAL:PO_INK);
    mail_up(c,x+dir*dx,108,ready?PO_MINT:PO_GOLD);
}

/* A dotted curve is an offer. A filled one has the receiving formation.
 * The upper lane ends at the turned-out high net, never the lower ledge. */
static int cross_y(int step,int length,int first,int last,int arc)
{
    return first+(last-first)*step/length-4*arc*step*(length-step)/(length*length);
}

static void cross_path(canvas_t c,uint16_t color,int x,int y,int tx,int ty,int arc,
                       bool ready)
{
    enum { N=22 };
    int dx=tx-x;
    bool posting=ty==PO_EDGE_SLOT;
    uint16_t ink=ready?color:PO_INK;
    for (int t=1;t<N-1;++t) {
        int at=x+dx*t/N, height=cross_y(t,N,y,ty,arc);
        if (posting && height<138) break;
        if (ready) mail_line(c,at,height,x+dx*(t+1)/N,cross_y(t+1,N,y,ty,arc),2,ink);
        else if (t%2 || dx>125 || dx< -125) mail_dot(c,at,height,2,ink);
    }
    int mid=x+dx/2, my=cross_y(N/2,N,y,ty,arc);
    if (posting) {
        if (y==CROSS_RACK) { mid+=x<SJ_SIZE/2?39:-39; my=151; }
        mail_up(c,mid,my,ready?PO_MINT:PO_PAPER);
    }
    else mail_direction(c,mid,my,dx<0?-1:1,color);
}

static unsigned cross_choice(const sj_game_t *g)
{
    for (unsigned i=0;i<2;++i) {
        unsigned rider=sj_mail_owner(g,3+i),base=sj_mail_owner(g,4-i);
        if (g->players[rider].support==(int)base || (g->mail.launched&(1u<<rider))) return i+1;
    }
    return 0;
}

/* On shorter teams the B and E couriers must run after their own
 * letters. Show their hat once, on the rack they now need to reach. */
static bool cross_open(const sj_game_t *g,unsigned pad)
{
    if (g->count==SJ_MAX || pad==1 || pad==6 || g->lift) return true;
    unsigned i=pad<=3?0:1;
    unsigned here=g->mail.pos[i],middle=3+i;
    bool inward=here==middle || g->mail.high ||
                (here==(i?5u:2u) && g->mail.flight[i]);
    return (pad==middle)==inward;
}

static bool cross_raised(const sj_game_t *g,unsigned end)
{
    unsigned base=sj_mail_owner(g,end);
    if (g->count==4) {
        int x=g->players[base].x;
        return sj_mail_pad(g,base)==(int)end &&
               (end==1?x<=SJ_HIGH_EDGE*SJ_SUB:x>=(SJ_SIZE-SJ_HIGH_EDGE)*SJ_SUB);
    }
    unsigned top=g->count==5?2:sj_mail_owner(g,end==6?5:2);
    return g->players[top].support==(int)base;
}

static void cross_edge(canvas_t c,unsigned end,bool raised)
{
    int x=end==1?SJ_EDGE:SJ_SIZE-SJ_HIGH_EDGE;
    int width=SJ_HIGH_EDGE-SJ_EDGE+1;
    mail_round(c,x-2,SJ_LOW-3,width+4,12,4,PO_INK);
    mail_rect(c,x,SJ_LOW,width,5,raised?PO_MINT:PO_GOLD);
    mail_up(c,end==1?16:SJ_SIZE-17,218,raised?PO_MINT:PO_GOLD);
}

static void cross_view(canvas_t c,const sj_game_t *g)
{
    const sj_mail_t *m=&g->mail;
    bool meet=!m->high && m->pos[0]==3 && m->pos[1]==4;
    unsigned choice=m->high?m->high:meet?cross_choice(g):0;
    cross_lamp(c,240,m->high!=0,meet);
    /* The fifth hat is free to choose either side before C and D
     * choose a rider. The other side must stay low. */
    if (g->count==5 && !choice && m->seals && g->players[2].support<0 &&
        g->players[2].contact==SJ_GROUND) {
        mail_badge(c,2,240,126);
        mail_direction(c,207,126,-1,cross_colors[1]);
        mail_direction(c,273,126,1,cross_colors[0]);
    }
    int charge[SJ_MAX+1]={0};
    for (unsigned j=0;j<g->count;++j) {
        int pad=sj_mail_pad(g,j);
        if (pad) charge[pad]=m->net[j];
    }
    for (unsigned pad=1;pad<=SJ_MAX;++pad) {
        if (cross_open(g,pad)) mail_pad_view(c,g,pad,0,false);
        else mail_lid(c,mail_x(pad));
        if (g->lift) continue;
        bool carrying=false;
        for (unsigned i=0;i<2;++i)
            if (m->pos[i]==pad && !m->flight[i]) carrying=true;
        bool tall=false;
        bool end=pad==1 || pad==6;
        bool ask_high=choice && pad==(choice==1?6u:1u);
        if (ask_high || (end && g->count<6 && (meet || m->high))) {
            bool tower=cross_raised(g,pad);
            if (g->count==4 && !carrying && (ask_high || !choice || tower)) cross_edge(c,pad,tower);
            tall=tower || (ask_high && carrying);
            int x=mail_x(pad);
            if (tower) {
                for (int d=-1;d<=1;d+=2)
                    mail_round(c,x+19*d-2,CROSS_HIGH_Y,5,53,2,PO_TEAL);
            } else if (ask_high && !carrying) {
                for (int j=-3;j<=3;++j)
                    mail_dot(c,x+7*j,CROSS_HIGH_Y+10-j*j,2,PO_INK);
            }
        }
        if (charge[pad] || carrying || tall)
            mail_net_at(c,mail_x(pad),tall?CROSS_HIGH_Y:PO_NET,charge[pad],carrying);
    }
    for (unsigned i=0;i<2;++i) {
        int dir=i?-1:1;
        unsigned from=i?6:1, side=i?5:2;
        unsigned base=sj_mail_owner(g,from),rider=sj_mail_owner(g,side);
        bool on=(m->seals&(1u<<(from-1)))!=0;
        int x=240-dir*56;
        /* The other letter's slot is directly behind this rider. */
        if (!(m->launched&(1u<<rider))) cross_box(c,1-i,m->pos[1-i]==PO_SEALED);
        cross_lamp(c,240-dir*116,on,true);
        if (g->lift) continue;
        if (!on) {
            bool live=charge[from]==SJ_NET_TICKS;
            cross_tower(c,g,x,base,rider,dir,PO_GOLD,live,false);
            if (!(m->launched&(1u<<rider)))
                cross_launch(c,mail_x(from),dir,live && g->players[rider].support==(int)base);
        } else if (meet && !choice) {
            cross_tower(c,g,x,sj_mail_owner(g,3+i),sj_mail_owner(g,4-i),-dir,
                        cross_colors[1-i],false,false);
        } else if (choice && m->pos[1-i]!=PO_SEALED) {
            bool high=choice==2-i;
            bool live=high?sj_mail_high_net(g,1-i):charge[g->count==6?side:from]==SJ_NET_TICKS;
            if (!high && g->count<6 && sj_mail_high_net(g,1-i)) live=false;
            if (g->count==6 || (high && g->count==5)) {
                cross_tower(c,g,x,base,g->count==5?2:rider,-dir,cross_colors[1-i],live,!high);
            } else {
                mail_panel(c,x-32,42,65,54,live?PO_MINT:PO_PAPER);
                mail_badge(c,base,x+16*dir,69);
                if (high) mail_up(c,x-14*dir,69,cross_colors[1-i]);
                else mail_direction(c,x-14*dir,69,-dir,cross_colors[1-i]);
            }
        }
        if (meet && choice==i+1 && !(m->launched&(1u<<sj_mail_owner(g,3+i))))
            cross_launch(c,mail_x(4-i),-dir,charge[4-i]==SJ_NET_TICKS);
    }
    for (unsigned i=0;i<2;++i) {
        unsigned pad=m->pos[i];
        if (!pad || pad>SJ_MAX) continue;
        int x=mail_x(pad),y=PO_LETTER;
        unsigned next=sj_mail_destination(g,i);
        bool high=choice==i+1;
        bool arc=high && pad==3+i;
        bool posting=pad==sj_mail_end(g,i);
        if (posting && high) y=CROSS_RACK;
        if (meet && choice) next=high || g->count<6?sj_mail_end(g,i):i?2:5;
        bool blocked=pad==(i?6u:1u) && !(m->seals&(1u<<(pad-1)));
        if (!blocked && next) {
            int tx=posting?x:mail_x(next);
            int ty=posting?PO_EDGE_SLOT:arc?CROSS_RACK:PO_LETTER;
            int height=posting?0:arc?58:36;
            int length=arc?SJ_HIGH_FLIGHT:SJ_FLIGHT;
            if (!m->flight[i]) {
                bool ready=posting?charge[pad]==SJ_NET_TICKS:
                           arc?sj_mail_high_net(g,i):charge[next]==SJ_NET_TICKS;
                if (g->count<6 && pad==(i?5u:2u)) ready=charge[pad]==SJ_NET_TICKS;
                if (g->count<6 && pad==3+i && !arc && sj_mail_high_net(g,i)) ready=false;
                cross_path(c,cross_colors[i],x,y,tx,ty,height,ready);
            } else {
                int step=length-m->flight[i];
                x+=(tx-x)*step/length;
                y=cross_y(step,length,y,ty,height);
            }
        }
        cross_envelope(c,i,x,y);
    }
}
