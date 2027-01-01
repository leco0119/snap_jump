// SPDX-License-Identifier: Apache-2.0
/* Two independent outer springs. At the centre it is the actual passenger
 * who chooses the high letter. A missed switch leaves the choice open. */
enum { WEST_LAMP=1, CENTRE_LAMP=4, EAST_LAMP=32 };

bool sj_mail_high_net(const sj_game_t *g,unsigned letter)
{
    if (!sj_mail_cross(g) || letter>1) return false;
    unsigned end=sj_mail_end(g,letter), base=sj_mail_owner(g,end);
    if (sj_mail_pad(g,base)!=(int)end || g->mail.net[base]!=SJ_NET_TICKS) return false;
    if (g->count==4) {
        int x=g->players[base].x;
        return letter ? x<=UNIT(SJ_HIGH_EDGE) : x>=UNIT(SJ_SIZE-SJ_HIGH_EDGE);
    }
    unsigned top=g->count==5 ? 2 : sj_mail_owner(g,letter ? 2 : 5);
    return g->players[top].support==(int)base;
}

unsigned sj_mail_destination(const sj_game_t *g,unsigned i)
{
    if (i>=SJ_LETTERS) return 0;
    const sj_mail_t *m=&g->mail;
    unsigned pad=m->pos[i],end=sj_mail_end(g,i);
    if (!pad || pad==STAMPED || !end) return 0;
    if (pad==end) return STAMPED;
    if (g->level==SJ_MAIL_LINE && g->count==3 && (pad==1 || pad==3)) {
        /* Snapshot the throw on release. Moving a net while the letter
         * is airborne must not divert it to a different player. */
        if (m->flight[i]) return pad+1+!!(m->high&BIT(pad/2));
        unsigned near=sj_mail_owner(g,pad+1),far=sj_mail_owner(g,pad+2);
        if ((m->seals&BIT(pad-1)) && m->net[far]==SJ_NET_TICKS &&
            sj_mail_pad(g,far)==(int)pad+2 &&
            (m->net[near]!=SJ_NET_TICKS || sj_mail_pad(g,near)!=(int)pad+1)) return pad+2;
    }
    if (!sj_mail_cross(g)) return pad+1;
    if (pad==3+i) {
        if (!m->high) return 0;
        return m->high==i+1 || g->count<6 ? end : (i ? 2 : 5);
    }
    return i ? pad-1 : pad+1;
}

static bool crosses_lamp(const sj_player_t *p,int left)
{
    int center=UNIT(SJ_MAIL_FIRST+(left-1)*SJ_MAIL_STEP+SJ_MAIL_STEP/2);
    return p->y<=UNIT(126) && abs(p->x-center)<=UNIT(26);
}

static void cross_lamps(sj_game_t *g)
{
    sj_mail_t *m=&g->mail;
    for (unsigned seat=0;seat<g->count;++seat) {
        if (!(m->launched&BIT(seat))) continue;
        const sj_player_t *p=&g->players[seat];
        if (p->contact!=SJ_AIR) {
            m->launched&=~BIT(seat);
            continue;
        }
        if (seat==sj_mail_owner(g,2) && !(m->seals&WEST_LAMP)) {
            if (crosses_lamp(p,1)) m->seals|=WEST_LAMP;
        } else if (seat==sj_mail_owner(g,5) && !(m->seals&EAST_LAMP)) {
            if (crosses_lamp(p,5)) m->seals|=EAST_LAMP;
        } else if (!m->high && m->pos[0]==3 && m->pos[1]==4 && crosses_lamp(p,3)) {
            unsigned high=seat==sj_mail_owner(g,3) ? 0 : 1;
            m->high=high+1;
            m->seals|=CENTRE_LAMP;
            m->flight[high]=SJ_HIGH_FLIGHT;
        }
    }
}

static void cross_relay(sj_game_t *g,unsigned sending,unsigned receiving)
{
    sj_mail_t *m=&g->mail;
    for (unsigned pad=1;pad<=PADS;++pad) {
        if (!(sending&BIT(pad))) continue;
        unsigned dest=passenger(g,pad);
        if (!dest) continue;
        /* A central lamp can't be hit twice by launching a second
         * rider while the first is still in the air. */
        if ((pad!=3 && pad!=4) || !m->launched) launch(g,pad,dest);
        sending&=~BIT(pad);
    }
    for (unsigned i=0;i<2;++i) {
        unsigned from=m->pos[i],to=sj_mail_destination(g,i);
        if (!to) continue;
        bool overhead=from==3+i && m->high==i+1;
        if (m->flight[i]) {
            if (!--m->flight[i] && (!overhead || sj_mail_high_net(g,i)))
                m->pos[i]=to;
        } else if (sending&BIT(from)) {
            /* The first high throw leaves with the switch, so the far
             * pair must get ready in advance. Re-throw just that letter
             * from its home pad. The other letter never rolls back. */
            if (overhead) {
                if (sj_mail_high_net(g,i)) m->flight[i]=SJ_HIGH_FLIGHT;
            } else if (to==STAMPED || sj_mail_owner(g,from)==sj_mail_owner(g,to) ||
                       ((receiving&BIT(to)) && !(g->count<6 && from==3+i && sj_mail_high_net(g,i)))) {
                m->flight[i]=SJ_FLIGHT;
            }
        }
    }
    if (m->launched) cross_lamps(g);
}
