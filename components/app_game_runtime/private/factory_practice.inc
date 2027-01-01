// SPDX-License-Identifier: Apache-2.0
/* Practice only supplies normal controls to unselected seats. Distances are
 * in world pixels so the drivers never depend on a screen or render rate. */
static unsigned factory_steer(int x, int target)
{
    return x<target-5 ? SJ_RIGHT : x>target+5 ? SJ_LEFT : 0;
}

static unsigned factory_jump(const sj_player_t *p)
{
    if (p->contact==SJ_AIR) return p->vy<0 ? SJ_JUMP : 0;
    return p->keys&SJ_JUMP ? 0 : SJ_JUMP;
}

/* If a loader has already jumped over the cargo, their partner loads
 * instead. At the exchange the two real car positions take over. */
static bool factory_across(const sj_game_t *g, unsigned i)
{
    const sj_factory_t *f=&g->factory;
    unsigned half=g->count/2;
    if (f->phase>=SJ_EXCHANGE) return g->players[i].x/SJ_SUB>=FG_RIGHT;
    if (i>=2*half) return true;
    /* A foot over the centre can still be standing on the lid. Only swap
     * after the entire body clears it, and never recall a partner already
     * across the crate: the shaft is too deep to jump straight back. */
    unsigned loader=i%half;
    int clear=(f->box_x+FG_PUSH)*SJ_SUB;
    bool swapped=f->box_x>=FG_FLAT && g->players[loader].x>=clear &&
                 g->players[loader+half].x<clear;
    return (i>=half)!=swapped;
}

/* The front workers take the load. Leave a small gap to the waiting
 * runners: just holding Right on every robot would push without the player.
 * Count physical order again after each jump or change of seat. */
static unsigned factory_push_input(const sj_game_t *g, unsigned i)
{
    const sj_player_t *p=&g->players[i], *human=&g->players[g->active];
    int front=g->factory.box_x*SJ_SUB;
    unsigned rank=0, needed=fg_required(g);
    bool player_ahead=false, touching=false;
    for (unsigned j=0; j<g->count; ++j) {
        const sj_player_t *q=&g->players[j];
        if (q->contact==SJ_GROUND && q->x>human->x &&
            q->x-human->x<=(SJ_BODY+FG_REACH)*SJ_SUB) touching=true;
        if (q->x<=p->x || q->x>=g->factory.box_x*SJ_SUB) continue;
        if (q->x<front) front=q->x;
        if (j==g->active) player_ahead=true;
        ++rank;
    }
    /* A runner pushing from behind brings the people ahead into the line.
     * When they let go or jump, leave their share of the force missing. */
    if (g->factory.box_x<FG_FLAT && !player_ahead) {
        if (human->x<p->x && touching && human->contact==SJ_GROUND && !human->queued &&
            (human->keys&(SJ_RIGHT|SJ_LEFT))==SJ_RIGHT) return SJ_RIGHT;
        if (human->x<g->factory.box_x*SJ_SUB || human->contact!=SJ_GROUND) --needed;
    }
    if (rank<needed) return SJ_RIGHT;
    /* Helpers keep resisting. Waiting runners yield to the retreating line
     * instead of accidentally adding force as the gaps close. */
    if (g->factory.slip_ticks) return 0;
    return front-p->x>(SJ_BODY+FG_REACH+12)*SJ_SUB ? SJ_RIGHT : 0;
}

static unsigned factory_driver(const sj_game_t *g, unsigned i)
{
    const sj_factory_t *f=&g->factory;
    const sj_player_t *p=&g->players[i], *human=&g->players[g->active];
    int x=p->x/SJ_SUB, y=p->y/SJ_SUB;
    bool across=factory_across(g,i);
    if (f->phase==SJ_LOAD) {
        if (f->box_x<FG_SLOT && x<f->box_x) {
            return factory_push_input(g,i);
        }
        if (across) {
            if (x<FG_RIGHT) {
                /* Walking off an airborne team-mate already clears the
                 * crate. Another takeoff there pulls the camera off the pit. */
                bool launch=x<FG_SLOT && x>=FG_LOAD-100 &&
                            (p->contact==SJ_AIR || y>=FG_HIGH-SJ_HAT);
                return SJ_RIGHT|(launch ? factory_jump(p) : 0);
            }
            return factory_steer(x,FG_PADS-22);
        }
        if (x>FG_SLOT) return SJ_LEFT|factory_jump(p);
        return factory_steer(x,FG_SLOT-FG_PUSH-(int)(i%(g->count/2))*SJ_BODY);
    }
    if (f->phase==SJ_EXCHANGE) return 0;
    if (f->phase==SJ_HAUL) {
        if (across) {
            /* A carried worker contributes to the lift but not a pedal.
             * Walk off the stack towards the next vacant switch. */
            if (p->contact==SJ_SHOULDER || (y<FG_HIGH && p->vx<0)) {
                /* A third rider takes longer to fall. Brake before the lip
                 * instead of continuing left until the boots touch down. */
                return x>FG_RIGHT+SJ_BODY/2 ? SJ_LEFT : 0;
            }
            /* Let a human riding on the stack step onto the floor ahead
             * of the bots, before the line reaches the end of the wall. */
            if (human->x/SJ_SUB>=FG_RIGHT && human->y/SJ_SUB<FG_HIGH && x>FG_RIGHT+SJ_BODY)
                return SJ_LEFT;
            return SJ_RIGHT;
        }
        if (f->left&(1u<<i)) return 0;
        return factory_steer(x,fg_car_x(f)+FG_CAR_WIDTH/2)|(y>fg_car_y(f)?factory_jump(p):0);
    }
    if (x<FG_EXIT) return x<=SJ_EDGE ? 0 : SJ_LEFT;
    if (x+140<human->x/SJ_SUB && p->contact!=SJ_AIR) return 0;
    int edge=FG_FIRST;
    while (edge>x && edge>FG_EXIT) edge-=FG_TREAD;
    bool jump=x>=FG_EXIT && (x-edge<66 || p->still>=3 || p->contact==SJ_SHOULDER);
    return SJ_LEFT|(jump || p->contact==SJ_AIR?factory_jump(p):0);
}

static void factory_inputs(sj_game_t *g)
{
    if (g->paused || g->won || g->retry) return;
    for (unsigned i=0; i<g->count; ++i) {
        if (i==g->active) continue;
        unsigned keys=g->level==SJ_FACTORY ? factory_driver(g,i) : sj_works_room(g)->keys(g,i);
        sj_keys(g,i,keys);
    }
}
