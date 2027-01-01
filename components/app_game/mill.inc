// SPDX-License-Identifier: Apache-2.0
/* The first lift brings everyone to the open roof. */
enum { MILL_OUT, MILL_RETURN, MILL_BOARD, MILL_HOME };
enum { MILL_REACH=SJ_MILL_TOP-118 };

static void mill_start(sj_game_t *g)
{
    if (g->meadow.stage!=2) return;
    /* Leave both drift lanes open to a late catch by a third player. */
    static const int start[SJ_MAX]={240,210,60,420,30,450};
    for (unsigned i=0;i<g->count;++i) {
        sj_player_t *p=&g->players[i];
        p->x=UNIT(start[i]);
        p->y=UNIT(SJ_MILL_TOP);
        p->contact=SJ_HILL;
    }
}

static int mill_edge(const sj_game_t *g, const sj_player_t *p)
{
    (void)g;
    (void)p;
    return SJ_SIZE-SJ_EDGE;
}

static sj_contact_t mill_floor(const sj_game_t *g, const sj_player_t *p, int *y)
{
    if (g->meadow.stage==2) {
        *y=UNIT(SJ_MILL_TOP);
        return SJ_HILL;
    }
    int x=p->x/SJ_SUB;
    if (x<SJ_BASKET_LEFT) {
        /* A folded step is released by the final lock. A player who
         * walks back down can rejoin the group without a forced reset. */
        if (g->meadow.phase==MILL_HOME && x>=110 && p->y<=UNIT(SJ_LOW-SJ_BASKET_RISE/2)) {
            *y=UNIT(SJ_LOW-SJ_BASKET_RISE/2);
            return SJ_STAIR;
        }
        *y=UNIT(SJ_LOW);
        return SJ_GROUND;
    }
    if (x<=SJ_BASKET_RIGHT) {
        *y=UNIT(SJ_LOW-(int)g->meadow.travel);
        return SJ_BRIDGE;
    }
    *y=UNIT(SJ_MILL_ROOF);
    return SJ_HILL;
}

static void mill_weigh(sj_game_t *g)
{
    g->plate=g->far=g->bases=g->ready=0;
    for (unsigned i=0;i<g->count;++i) {
        const sj_player_t *base=stack_base(g,&g->players[i]);
        if (base->contact==SJ_GROUND && base->x>=UNIT(54)) g->plate|=BIT(i);
        if (base->contact==SJ_BRIDGE) g->bases|=BIT(i);
        if (base->contact==SJ_HILL) {
            g->ready|=BIT(i);
            if (base->x>=UNIT(SJ_MILL_BLUE)) g->far|=BIT(i);
        }
    }
}

static void mill_drive(sj_game_t *g, int speed)
{
    int travel=(int)g->meadow.travel;
    int next=limit(travel+speed,0,SJ_BASKET_RISE);
    int dy=UNIT(travel-next);
    if (!dy) return;
    /* Stop against a neighbour straddling the lip. Never push a rider
     * through a hat or squash a tall stack into the top of the screen. */
    for (unsigned i=0;i<g->count;++i) {
        if (!(g->bases&BIT(i))) continue;
        const sj_player_t *p=&g->players[i];
        if (p->y+dy<UNIT(55)) return;
        for (unsigned j=0;j<g->count;++j) {
            if (g->bases&BIT(j)) continue;
            const sj_player_t *q=&g->players[j];
            if (abs(q->x-p->x)<UNIT(SJ_BODY) && abs(q->y-p->y-dy)<UNIT(SJ_HAT)) return;
        }
    }
    g->meadow.travel=(unsigned)next;
    for (unsigned i=0;i<g->count;++i)
        if (g->bases&BIT(i)) g->players[i].y+=dy;
}

/* Honor the sleeve the pair saw at takeoff. At the end of a gust,
 * defer the turn only while a hat is rising under the envelope. */
static bool mill_turn_pending(const sj_game_t *g)
{
    unsigned t=g->meadow.timer;
    if ((t+1)%(SJ_MAIL_WIND/2)) return false;
    int x=UNIT(sj_letter_x(t));
    for (unsigned i=0;i<g->count;++i) {
        const sj_player_t *p=&g->players[i];
        if (p->contact==SJ_AIR && p->vy<0 && p->y<=UNIT(SJ_MILL_TOP-SJ_HAT) &&
            abs(p->x-x)<=UNIT(SJ_BODY)) return true;
    }
    return false;
}

static void mill_roof(sj_game_t *g)
{
    sj_meadow_t *m=&g->meadow;
    if (m->phase==SJ_MILL_SEEK) {
        if (!mill_turn_pending(g)) m->timer=(m->timer+1)%SJ_MAIL_WIND;
        int x=UNIT(sj_letter_x(m->timer));
        for (unsigned i=0;i<g->count;++i) {
            const sj_player_t *p=&g->players[i];
            /* Above a solo jump. A parked tower must still launch. */
            if (p->contact==SJ_AIR && p->vy<0 && p->y<=UNIT(MILL_REACH) &&
                abs(p->x-x)<=UNIT(SJ_BODY)) {
                m->carrier=i+1;
                m->phase=SJ_MILL_FLY;
                break;
            }
        }
    } else if (m->phase==SJ_MILL_FLY) {
        sj_player_t *p=&g->players[m->carrier-1];
        /* An airborne hat can meet the rider early, but only a hat with
         * weight on the roof can stamp the letter. Keep both bodies solid
         * while the wind slides the rider across a jumping teammate. */
        if (p->contact==SJ_SHOULDER && stack_base(g,p)->contact==SJ_AIR) {
            p->contact=SJ_AIR;
            p->support=-1;
            p->landing=p->grace=0;
        }
        if (p->contact!=SJ_AIR) {
            /* Use the normal swept hat collision, including a late stand-in. */
            m->carrier=m->travel=0;
            if (p->contact==SJ_SHOULDER) {
                m->phase=SJ_MILL_SEALED;
                g->lift=SJ_LIFT;
            } else {
                m->phase=SJ_MILL_LOST;
                /* Give the pair a full opposite gust to regroup. */
                m->timer=m->timer<SJ_MAIL_WIND/2 ? SJ_MAIL_WIND/2 : 0;
            }
        } else if (m->travel<SJ_MILL_GLIDE) ++m->travel;
    } else if (m->phase==SJ_MILL_LOST && ++m->travel>=SJ_MILL_MISS) {
        m->phase=SJ_MILL_SEEK;
        m->travel=0;
    }
    g->ready=0;
    for (unsigned i=0;i<g->count;++i) {
        const sj_player_t *p=&g->players[i];
        const sj_player_t *base=stack_base(g,p);
        if (base->contact==SJ_HILL && p->x>=UNIT(g->exit) && base->x>=UNIT(g->exit))
            g->ready|=BIT(i);
    }
    if (g->lift && g->ready==squad(g)) g->won=true;
}

static void mill_step(sj_game_t *g)
{
    sj_meadow_t *m=&g->meadow;
    if (m->stage==2) {
        mill_roof(g);
        return;
    }
    unsigned keep=g->count/2, send=g->count-keep;
    mill_weigh(g);
    splash(g);
    if (g->retry) return;
    unsigned basket=sj_total(g->bases);
    bool orange=sj_total(g->plate)>=keep;
    bool blue=sj_total(g->far)>=send;
    unsigned upper=g->ready;
    /* Recover a pilot who fell back into the moving basket. Wait for
     * a landing so a brief jump on the brake only pauses the motor. */
    bool settled=(upper|g->bases|g->plate)==squad(g);
    if ((m->phase==MILL_RETURN || m->phase==MILL_BOARD) &&
        settled && sj_total(upper)<send) {
        m->phase=MILL_OUT;
        g->charge=0;
    }
    if (m->phase==MILL_OUT) {
        bool loaded=settled && basket && orange && sj_total(upper)+basket==send;
        if (!m->travel) {
            if (!loaded || stationary(g,g->bases|g->plate)!=(g->bases|g->plate)) g->charge=0;
            else if (g->charge<SJ_CHARGE) ++g->charge;
        }
        if (m->travel || g->charge==SJ_CHARGE)
            mill_drive(g,orange ? 2 : -2);
        if (m->travel==SJ_BASKET_RISE && blue) m->phase=MILL_RETURN;
    } else if (m->phase==MILL_RETURN) {
        if (blue) mill_drive(g,-2);
        if (!m->travel) m->phase=MILL_BOARD;
    } else if (m->phase==MILL_BOARD) {
        if (!blue && (m->travel || (basket>=keep && (upper|g->bases)==squad(g))))
            mill_drive(g,2);
        if (m->travel==SJ_BASKET_RISE) {
            m->phase=MILL_HOME;
            g->lift=SJ_LIFT;
        }
    }
    if (g->lift && g->ready==squad(g)) g->won=true;
}
