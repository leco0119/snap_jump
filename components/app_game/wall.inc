// SPDX-License-Identifier: Apache-2.0
/* The last player up the wall now rides. Both bells keep that player's color.
 * Keep the first note after a dismount, so the team can rebuild at the gate. */
enum {
    WALL_PAD_L=114, WALL_PAD_R=290, WALL_STOP=282, WALL_LOW_X=165,
    WALL_HIGH_X=270, WALL_HIGH_Y=176, WALL_DROP=24, WALL_CHIME=30
};

void wall_start(sj_game_t *g)
{
    /* Start side by side. Leave a possible carrier in front of the rider,
     * so a big group does not need to untangle a queue before mounting. */
    unsigned rider=0;
    while (rider+1<g->count && !(g->meadow.team&BIT(rider))) ++rider;
    g->meadow.team=BIT(rider);
    unsigned lead=rider==0 ? 1 : 0, next=2;
    for (unsigned i=0;i<g->count;++i) {
        unsigned slot=i==lead ? 0 : i==rider ? 1 : next++;
        g->players[i].x=UNIT(SJ_EDGE+(int)(g->count-1-slot)*SJ_BODY);
    }
}

int wall_edge(const sj_game_t *g, const sj_player_t *p)
{
    (void)p;
    return g->lift ? SJ_SIZE-SJ_EDGE : WALL_STOP;
}

sj_contact_t wall_floor(const sj_game_t *g, const sj_player_t *p, int *y)
{
    *y=UNIT(SJ_LOW);
    return g->lift && p->x>=UNIT(g->exit) ? SJ_HILL : SJ_GROUND;
}

void wall_step(sj_game_t *g)
{
    g->plate=g->bases=g->ready=0;
    if (g->meadow.timer) --g->meadow.timer;
    const sj_player_t *rider=NULL;
    for (unsigned i=0;i<g->count;++i) {
        const sj_player_t *p=&g->players[i], *base=stack_base(g,p);
        int x=base->x/SJ_SUB;
        if (g->meadow.team&BIT(i)) {
            rider=p;
            if (p!=base && base->contact==SJ_GROUND) g->bases=BIT(base-g->players);
        } else if (base->contact==SJ_GROUND && x>=WALL_PAD_L && x<=WALL_PAD_R) {
            g->plate|=BIT(i);
        }
        if (base->contact==SJ_HILL && p->x>=UNIT(g->exit)) g->ready|=BIT(i);
    }
    if (!rider) return;
    if (!g->meadow.phase) {
        if (g->bases && abs(rider->x-UNIT(WALL_LOW_X))<=UNIT(30)) {
            g->meadow.phase=1;
            g->meadow.timer=WALL_CHIME;
        }
    } else if (g->meadow.phase==1) {
        /* Every extra helper visibly lowers the second bell. The ceiling
         * stays above a solo jump, even with the entire pad lit. */
        unsigned target=WALL_DROP*sj_total(g->plate)/(g->count-1);
        if (g->meadow.travel<target) ++g->meadow.travel;
        else if (g->meadow.travel>target) --g->meadow.travel;
        if (g->meadow.travel==WALL_DROP && rider->contact==SJ_AIR && rider->vy<0 &&
            abs(rider->x-UNIT(WALL_HIGH_X))<=UNIT(33) && rider->y<=UNIT(WALL_HIGH_Y+SJ_HAT)) {
            g->meadow.phase=2;
            g->meadow.timer=WALL_CHIME;
            g->lift=SJ_LIFT;
        }
    } else if (g->ready==squad(g)) g->won=true;
}
