// SPDX-License-Identifier: Apache-2.0
/* The relief crew chooses a bumper with an actual jump. The hook runs
 * locally from that action, not from the time spent sending the letters. */
bool sj_reel_enabled(const sj_game_t *g)
{
    return g->level==SJ_MAIL_RETURN && g->count>=3;
}

bool sj_reel_ready(const sj_game_t *g)
{
    return sj_reel_enabled(g) && (g->mail.returning || (g->count==6 && g->mail.pos[2]>=3));
}

static int left_reach(const sj_game_t *g,bool shortened)
{
    if (shortened) return g->mail.parcel.leg==2 ? 32 : 40;
    return g->count==2 ? 152 : g->mail.parcel.leg==2 ? 68 : 112;
}

int sj_reel_stop(const sj_game_t *g,unsigned gear)
{
    return sj_parcel_bar(g,g->mail.parcel.leg)-left_reach(g,gear==1);
}

static int right_reach(const sj_game_t *g)
{
    return g->count==2 ? 176 : g->mail.parcel.leg==0 ? 68 : 108;
}

unsigned sj_parcel_period(const sj_game_t *g)
{
    return 2*((left_reach(g,false)+right_reach(g))/RAIL_SPEED+TURN);
}

sj_reel_t sj_parcel_reel(const sj_game_t *g)
{
    sj_reel_t r={0};
    const sj_parcel_t *b=&g->mail.parcel;
    if (!sj_reel_ready(g) || b->gate || b->swing || b->mode==SJ_BOX_SETTLE ||
        b->leg>=sj_parcel_legs(g)) return r;
    unsigned crew=b->leg ? b->leg-1 : sj_parcel_legs(g)-1;
    r.base=sj_parcel_base(g,crew);
    r.top=sj_parcel_top(g,crew);
    /* Odd teams share a jumper on the last transfer. Never ask that
     * player to operate a winch while they are carrying the parcel. */
    if (r.top==sj_parcel_top(g,b->leg) || (g->count==5 && b->leg==0)) r.top=r.base;
    unsigned station=b->leg==0 ? (g->count<=4 ? 3 : 1) : b->leg==1 ? 4 : 2;
    r.x=SJ_MAIL_FIRST+station*SJ_MAIL_STEP;
    r.y=r.top==r.base ? 228 : 180;
    r.visible=true;
    r.gear=b->gear;
    const sj_player_t *p=&g->players[r.base];
    int dx=p->x/SJ_SUB-r.x;
    bool solo_jump=r.top==r.base && p->contact==SJ_AIR && p->vy<0;
    if (((p->contact==SJ_GROUND && !p->vx) || solo_jump) && abs(dx)>=6 && abs(dx)<=38)
        r.side=dx<0 ? 2 : 1;
    return r;
}

/* Keep the same position when changing length mid-pass. Short rope uses
 * the long cycle with the extra excursion removed. The inner bumper
 * already points home during its pause, giving a visible catch window. */
void sj_reel_step(sj_game_t *g)
{
    sj_parcel_t *b=&g->mail.parcel;
    if (b->gate || b->swing || b->mode==SJ_BOX_SETTLE) return;
    /* Hold the projected landing for a waiting carrier. Neither a slow
     * conversation nor a solo seat switch should close the window. */
    if (b->mode==SJ_BOX_HOOK && sj_parcel_hook(g).aligned) return;
    if (!sj_reel_enabled(g)) {
        b->clock=(b->clock+1)%sj_parcel_period(g);
        return;
    }
    sj_reel_t r=sj_parcel_reel(g);
    if (!r.visible) return;
    int period=sj_parcel_period(g);
    int stop=(right_reach(g)+left_reach(g,true))/RAIL_SPEED;
    int resume=period-TURN-stop; /* First return tick at the short bumper. */
    const sj_player_t *top=&g->players[r.top];
    int target=r.x+(r.side==1 ? 20 : -20);
    bool hit=r.side && top->contact==SJ_AIR && top->vy<0 &&
             abs(top->x-UNIT(target))<=UNIT(20) &&
             abs(top->y-UNIT(SJ_HAT+r.y))<=UNIT(10);
    if (hit && b->gear!=r.side) {
        if (!b->gear) {
            b->clock=g->mail.returning ? period/2 : 0;
            if (g->mail.returning && r.side==1) b->clock=resume;
        } else if (b->gear==1 && b->clock>=stop && b->clock<period/2) {
            b->clock=resume;
        } else if (b->gear==2 && b->clock>stop && b->clock<period/2) {
            int limit_tick=period/2-TURN;
            b->clock=period-TURN-(b->clock<limit_tick ? b->clock : limit_tick);
        }
        b->gear=r.side;
    }
    if (!g->mail.returning || !b->gear) return;
    if (b->gear==1 && b->clock==stop+TURN-1) b->clock=resume+1;
    else b->clock=(b->clock+1)%period;
}
