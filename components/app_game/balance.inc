// SPDX-License-Identifier: Apache-2.0
/* Teal bell: come back in the same skiff, then roll it over a floating log. */
static void balance_start(sj_game_t *g)
{
    g->meadow.phase=SJ_BAL_RETURN;
    g->meadow.travel=SJ_STROKE;
    int bow=SJ_PIER+SJ_STROKE+SJ_BOAT-12, pier=SJ_PIER-20;
    for (unsigned i=0;i<g->count;++i) {
        sj_player_t *p=&g->players[i];
        if (g->meadow.team&BIT(i)) {
            p->x=UNIT(bow);
            p->contact=SJ_BRIDGE;
            bow-=SJ_BODY;
        } else {
            p->x=UNIT(pier);
            p->contact=SJ_GROUND;
            pier-=SJ_BODY;
        }
    }
}

static int balance_edge(const sj_game_t *g,const sj_player_t *p)
{
    const sj_meadow_t *r=&g->meadow;
    if (r->phase==SJ_BAL_RETURN && !(r->team&BIT(p-g->players))) return SJ_PIER;
    if (sj_balance_fork(g) && p->y>UNIT(SJ_BAL_TOP) && p->x<UNIT(sj_balance_mid(g)))
        return sj_balance_mid(g)-SJ_BAL_SLOT;
    int rail=r->phase==SJ_BAL_BOARD ? (int)r->timer*SJ_BAL_RAIL/(2*SJ_BAL_LEVEL) :
             r->phase==SJ_BAL_RETURN ? 0 : SJ_BAL_RAIL;
    return sj_balance_x(g)+sj_balance_width(g)-rail;
}

static sj_contact_t balance_floor(const sj_game_t *g,const sj_player_t *p,int *y)
{
    const sj_meadow_t *r=&g->meadow;
    *y=UNIT(SJ_LOW);
    if (r->phase==SJ_BAL_RETURN) return (r->team&BIT(p-g->players)) ? SJ_BRIDGE : SJ_GROUND;
    if (r->phase==SJ_BAL_BOARD && !r->timer && p->x<UNIT(SJ_PIER+5)) return SJ_GROUND;
    if (sj_balance_fork(g) && abs(p->x-UNIT(sj_balance_mid(g)))<UNIT(SJ_BAL_SLOT)) {
        *y=UNIT(SJ_BAL_TOP);
        return SJ_STAIR;
    }
    /* Walking actors are fitted to the final slope after horizontal
     * movement and tilt. A jumping actor must cross the actual surface. */
    *y=p->contact==SJ_BRIDGE ? p->y : UNIT(sj_balance_y(g,p->x/SJ_SUB));
    return SJ_BRIDGE;
}

/* Update feet bottom-up. A hat straddling two towers rests on the higher
 * one, including on the tick the skiff changes the sign of its slope. */
static void balance_fit(sj_game_t *g)
{
    unsigned done=0;
    while (done!=squad(g)) {
        int low=-1;
        for (unsigned i=0;i<g->count;++i)
            if (!(done&BIT(i)) && (low<0 || g->players[i].y>g->players[low].y)) low=(int)i;
        sj_player_t *p=&g->players[low];
        int feet=UNIT(sj_balance_y(g,p->x/SJ_SUB)), support=-1;
        bool branch=sj_balance_fork(g) && abs(p->x-UNIT(sj_balance_mid(g)))<UNIT(SJ_BAL_SLOT);
        if (branch) feet=UNIT(SJ_BAL_TOP);
        for (unsigned i=0;i<g->count;++i) {
            const sj_player_t *q=&g->players[i];
            if (!(done&BIT(i)) || abs(p->x-q->x)>=UNIT(SJ_BODY)) continue;
            if (q->y-UNIT(SJ_HAT)<feet) {
                feet=q->y-UNIT(SJ_HAT);
                support=(int)i;
            }
        }
        /* Unloading several bow seats at once can raise the planks
         * faster than a jumper ascends. Lift their boots with the deck
         * without turning an upward jump into a second landing. */
        if (sj_balance_fork(g) && p->contact==SJ_AIR && p->vy<0 &&
            support<0 && !branch && p->y>=feet) {
            p->y=feet-1;
        } else if (p->contact!=SJ_AIR || p->y>=feet) {
            if (p->contact==SJ_AIR && sj_balance_fork(g)) p->landing=SJ_LANDING_TICKS;
            p->support=support;
            p->contact=support>=0 ? SJ_SHOULDER : branch ? SJ_STAIR : SJ_BRIDGE;
            p->y=feet;
            p->vy=0;
        }
        done|=BIT(low);
    }
}

static void balance_load(sj_game_t *g)
{
    int mid=UNIT(sj_balance_x(g)+sj_balance_width(g)/2);
    g->bases=g->plate=g->far=0;
    for (unsigned i=0;i<g->count;++i) {
        const sj_player_t *base=stack_base(g,&g->players[i]);
        if (base->contact!=SJ_BRIDGE) continue;
        /* The rail still has to close behind every hat. Don't light a
         * ticket while a rider overhangs the quay. */
        if (g->meadow.phase==SJ_BAL_BOARD && !g->meadow.timer &&
            g->players[i].x<UNIT(SJ_PIER)) continue;
        g->bases|=BIT(i);
        if (base->x<mid) g->plate|=BIT(i);
        if (base->x>mid) g->far|=BIT(i);
    }
}

/* Check every foot, including passengers hanging over a carrier's hat.
 * Never raise the branch through a player, or retract it under a jumper. */
static bool balance_clear(const sj_game_t *g,int side)
{
    int mid=UNIT(sj_balance_mid(g));
    if (g->bases!=squad(g)) return false;
    for (unsigned i=0;i<g->count;++i)
        if (side*(g->players[i].x-mid)<UNIT(SJ_BAL_SLOT)) return false;
    return true;
}

static void balance_pivot(sj_game_t *g)
{
    sj_meadow_t *r=&g->meadow;
    int mid=UNIT(sj_balance_mid(g));
    /* The landing compresses the deck quickly. Let it spring back over
     * two ticks per notch, enough to react to the ripple on a shared screen. */
    if (g->charge && (g->tick&1u)) --g->charge;
    for (unsigned i=0;i<g->count;++i) {
        sj_player_t *p=&g->players[i];
        if (p->contact==SJ_AIR) continue;
        /* Only a fresh jump from the bow can supply a landing impulse.
         * The first rider dropping off the branch cannot do it for free. */
        if (p->takeoff==1 && p->landing && p->contact==SJ_BRIDGE &&
            p->x>=mid+UNIT(SJ_BAL_STOMP) && g->plate) g->charge=SJ_CHARGE;
        p->takeoff=0;
    }
    int angle=(int)r->timer-SJ_BAL_LEVEL;
    int torque=sj_balance_weight(g)*9/16;
    int kick=g->charge>3 ? 16 : 5*(int)g->charge;
    int lean=limit(torque+kick,-SJ_BAL_LEVEL,SJ_BAL_LEVEL);
    int speed=g->charge ? 8 : 3;
    r->timer=(unsigned)(SJ_BAL_LEVEL+angle+limit(lean-angle,-speed,speed));
    if (balance_clear(g,1)) {
        ++r->travel;
        g->charge=0;
    }
}

static void balance_roll(sj_game_t *g)
{
    sj_meadow_t *r=&g->meadow;
    if (sj_balance_fork(g)) {
        balance_pivot(g);
        return;
    }
    int target=sj_balance_target(g), weight=sj_balance_weight(g);
    int side=r->phase==SJ_BAL_STERN ? -1 : 1;
    int lean=limit(weight*14/target,-SJ_BAL_LEVEL,SJ_BAL_LEVEL);
    if (r->phase==SJ_BAL_DOCK) lean=0;
    int angle=(int)r->timer-SJ_BAL_LEVEL;
    r->timer=(unsigned)(SJ_BAL_LEVEL+angle+limit(lean-angle,-1,1));
    if (r->phase==SJ_BAL_DOCK) {
        if (r->timer==SJ_BAL_LEVEL && g->bases==squad(g)) {
            g->lift=SJ_LIFT;
            g->ready=squad(g);
            g->won=true;
        }
        return;
    }
    unsigned stop=side<0 ? 0 : SJ_STROKE;
    /* A full crew first tips the bow up. At the centre the log catches
     * in the keel: let players take turns without a transfer deadline. */
    if (g->bases==squad(g) && side*weight>=target && side*angle>=13) {
        if (g->charge<SJ_CHARGE) ++g->charge;
        if (g->charge==SJ_CHARGE && r->travel<stop+SJ_STROKE &&
            (side>0 || r->travel<SJ_STROKE-1 || balance_clear(g,-1))) ++r->travel;
        if (r->travel==stop+SJ_STROKE) {
            ++r->phase;
            g->charge=0;
        }
    } else {
        if (g->charge) --g->charge;
        else if (r->travel>stop+(side>0)) --r->travel;
    }
}

static void balance_step(sj_game_t *g)
{
    sj_meadow_t *r=&g->meadow;
    if (sj_balance_fork(g)) {
        int mid=UNIT(sj_balance_mid(g));
        for (unsigned i=0;i<g->count;++i) {
            sj_player_t *p=&g->players[i];
            if (p->contact==SJ_BRIDGE && p->queued) {
                if (p->x>=mid+UNIT(SJ_BAL_STOMP)) p->takeoff=1;
                else if (p->x<mid && g->charge) p->takeoff=2;
            }
        }
    }
    sj_motion(g);
    int old=sj_balance_x(g);
    if (r->phase==SJ_BAL_RETURN) {
        int rail=old+SJ_BODY*(SJ_STROKE-(int)r->travel)/SJ_STROKE;
        r->travel=r->travel>2 ? r->travel-2 : 0;
        int next=sj_balance_x(g)+SJ_BODY*(SJ_STROKE-(int)r->travel)/SJ_STROKE;
        for (unsigned i=0;i<g->count;++i)
            if (r->team&BIT(i)) g->players[i].x+=UNIT(next-rail);
        if (!r->travel) r->phase=SJ_BAL_BOARD;
    } else if (r->phase==SJ_BAL_BOARD) {
        balance_load(g);
        if (!r->timer) {
            g->charge=g->bases==squad(g) ? g->charge+1 : 0;
            if (g->charge>=SJ_CHARGE) {
                r->timer=1;
                g->charge=0;
            }
        } else if (++r->timer>=2*SJ_BAL_LEVEL) {
            r->phase=SJ_BAL_STERN;
            r->timer=SJ_BAL_LEVEL;
        }
    } else {
        balance_load(g);
        balance_roll(g);
        int shift=UNIT(sj_balance_x(g)-old);
        for (unsigned i=0;i<g->count;++i) g->players[i].x+=shift;
        balance_fit(g);
    }
    balance_load(g);
}
