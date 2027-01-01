// SPDX-License-Identifier: Apache-2.0
#include "rules.h"
#include "include/factory.h"
#include <stdlib.h>

enum { PUSH_SPEED=2, CABLE_SPEED=2, HAUL_SPEED=2, VIEW_SPEED=4, VIEW_FEET=354 };
enum {
    BRAKE_TICKS=3*SJ_HZ/10, NORMAL_PCT=100, EXTRA_PCT=10, MAX_EXTRA_PCT=20,
    SLIP_PCT=20, SLIP_ACCEL=2 /* Percentage points per tick. */
};

static int edge_length(int dx, int dy)
{
    /* Here 0 <= dy < dx. Three integer Newton steps suffice at SJ_SUB. */
    int length=dx;
    for (int i=0;i<3;++i) length=(length+(dx*dx+dy*dy)/length)/2;
    return length;
}

/* Rotate a rigid rectangle around its centre. During transitions the
 * soles/corners straddle two planes. At the crest the belt's corner is
 * a third possible support between them. Coordinates use SJ_SUB units. */
static fg_pose_t belt_pose(int x, int hw, int hh)
{
    if (x+hw<=UNIT(FG_RAMP) || x-hw>=UNIT(FG_LANDING))
        return (fg_pose_t){x,fg_ramp_units(x)-hh,FG_AXIS,0};

    int dx=UNIT(FG_LANDING-FG_RAMP), dy=UNIT(FG_RISE);
    /* Roll from heel to toe over a stride. Pivoting a tall worker on
     * just the two bottom corners would snap their centre at the toe. */
    int approach=hw<hh ? UNIT(22) : hw+(hw*dx-hh*dy)/edge_length(dx,dy);
    int entered=limit(x+hw-UNIT(FG_RAMP),0,approach);
    int remaining=limit(UNIT(FG_LANDING)+hw-x,0,2*hw);
    dy=dy*entered/approach*remaining/(2*hw);
    int length=edge_length(dx,dy);
    int c=(FG_AXIS*dx+length/2)/length, s=(FG_AXIS*dy+length/2)/length;
    int bottom=x+hh*s/FG_AXIS, span=hw*c/FG_AXIS;
    int rear=bottom-span, front=bottom+span;
    int down=hh*c/FG_AXIS, tilt=hw*s/FG_AXIS;
    int y=fg_ramp_units(rear)-down-tilt;
    int y_front=fg_ramp_units(front)-down+tilt;
    if (y_front<y) y=y_front;
    if (rear<UNIT(FG_LANDING) && front>UNIT(FG_LANDING)) {
        int crest=UNIT(FG_HIGH)-down-tilt+(UNIT(FG_LANDING)-rear)*s/c;
        if (crest<y) y=crest;
    }
    return (fg_pose_t){x,y,c,s};
}

fg_pose_t fg_crate_pose(const sj_factory_t *f)
{
    fg_pose_t b=belt_pose(UNIT(f->box_x),FG_AXIS,FG_AXIS);
    b.y+=UNIT(f->drop);
    return b;
}

static fg_pose_t standing_pose(int x)
{
    return belt_pose(x,UNIT(SJ_BODY/2),UNIT(FG_TORSO));
}

/* Clip the side against the height of the worker, not the entire bounding
 * rectangle. Downhill workers can reach under the overhanging top corner. */
static int rear_limit(fg_pose_t b, int feet)
{
    int below=limit(feet-UNIT(SJ_HAT)-(b.y-b.run+b.rise),0,2*b.run);
    return b.x-b.run-b.rise-UNIT(SJ_BODY/2)+below*b.rise/b.run;
}

/* Project each rigid body onto both side normals. Where the belt changes
 * pitch the two bodies can be at different angles. Find the first clear
 * ground pixel on either side, including the uphill face. */
static int ground_limit(fg_pose_t b, int side)
{
    if (b.x>=UNIT(FG_FLAT+FG_PUSH)) return b.x+side*UNIT(FG_PUSH);
    const int hw=UNIT(SJ_BODY/2), hh=UNIT(FG_TORSO);
    int lo=0, hi=FG_CRATE+SJ_BODY;
    while (lo<hi) {
        int mid=(lo+hi)/2;
        fg_pose_t p=standing_pose(b.x+side*UNIT(mid));
        int dx=side*(p.x-b.x), dy=side*(p.y-b.y);
        int dot=b.run*p.run+b.rise*p.rise;
        int cross=abs(b.run*p.rise-b.rise*p.run);
        bool clear=dx*b.run-dy*b.rise >= FG_AXIS*FG_AXIS+(hw*dot+hh*cross)/FG_AXIS ||
                   dx*p.run-dy*p.rise >= hw*FG_AXIS+dot+cross;
        if (clear) hi=mid;
        else lo=mid+1;
    }
    return b.x+side*UNIT(lo);
}

static int lid_height(fg_pose_t b, int x)
{
    int along=limit(x-(b.x-b.run-b.rise),0,2*b.run);
    return b.y-b.run+b.rise-along*b.rise/b.run;
}

static bool on_lid(fg_pose_t b, int x)
{
    return abs(x-(b.x-b.rise))<b.run+UNIT(SJ_BODY/2);
}

fg_pose_t fg_worker_pose(const sj_factory_t *f, const sj_player_t *p)
{
    if (p->contact==SJ_GROUND) return standing_pose(p->x);
    if (p->contact==SJ_STAIR && f->phase==SJ_LOAD) {
        fg_pose_t b=fg_crate_pose(f);
        if (on_lid(b,p->x) && abs(p->y-lid_height(b,p->x))<=UNIT(3))
            return (fg_pose_t){p->x,p->y-UNIT(FG_TORSO)*FG_AXIS/b.run,b.run,b.rise};
    }
    return (fg_pose_t){p->x,p->y-UNIT(FG_TORSO),FG_AXIS,0};
}

/* Airborne bodies stay upright. Clip the leading face at the feet and
 * the trailing face at the helmet. Grounded boots follow the belt. */
static int side_limit(fg_pose_t b, const sj_player_t *p, int side)
{
    if (p->contact==SJ_GROUND || p->contact==SJ_DECK) return ground_limit(b,side);
    if (side<0) return rear_limit(b,p->y);
    int above=limit(b.y+b.run-b.rise-p->y,0,2*b.run);
    return b.x+b.run+b.rise+UNIT(SJ_BODY/2)-above*b.rise/b.run;
}

/* The folded stairs open above the return route. You can still come back
 * from underneath, or drop down a step by walking off its right side. */
void sj_factory_bounds(const sj_game_t *g, const sj_player_t *p, int *left, int *right)
{
    const sj_factory_t *f=&g->factory;
    if (p->y>UNIT(FG_HIGH) && p->x>=UNIT(FG_LOAD)) {
        if (*left<UNIT(FG_LOAD)) *left=UNIT(FG_LOAD);
        if (f->phase<=SJ_EXCHANGE &&
            *right>UNIT(FG_PADS-SJ_BODY/2)) *right=UNIT(FG_PADS-SJ_BODY/2);
    }
    if (f->phase<=SJ_EXCHANGE) {
        fg_pose_t b=fg_crate_pose(f);
        int top=lid_height(b,p->x);
        if (b.rise && p->contact==SJ_AIR && p->y<=top && p->y>b.y-b.run-b.rise) {
            /* Horizontal motion runs first. Do not let the foot cross
             * through a rising lid before the vertical sweep can land. */
            int until=b.x-b.run-b.rise+(b.y-b.run+b.rise-p->y)*b.run/b.rise;
            if (*right>until) *right=until;
        } else if (p->y>top && p->y<b.y+b.run+b.rise+UNIT(SJ_HAT)) {
            int edge=side_limit(b,p,p->x<b.x?-1:1);
            if (p->x<b.x && *right>edge) *right=edge;
            if (p->x>=b.x && *left<edge) *left=edge;
        }
    }
    if (f->phase!=SJ_ROOF || p->y>UNIT(FG_HIGH)) return;
    for (int i=0; i<FG_STEPS; ++i) {
        int edge=UNIT(FG_FIRST-i*FG_TREAD);
        if (p->x>=edge && p->y>UNIT(FG_HIGH-(i+1)*FG_HEIGHT_STEP)) {
            if (*left<edge) *left=edge;
            break;
        }
    }
}

/* Pick the first surface crossed downwards. The belt and tilted lid can
 * be walked uphill. Only the visible cars can catch a fall in the shaft. */
sj_contact_t sj_factory_floor(const sj_game_t *g, const sj_player_t *p, int *y)
{
    const sj_factory_t *f=&g->factory;
    int x=p->x/SJ_SUB;
    if (f->phase==SJ_ROOF) {
        for (int i=FG_STEPS; i>0; --i) {
            int top=UNIT(FG_HIGH-i*FG_HEIGHT_STEP);
            if (x<FG_FIRST-(i-1)*FG_TREAD && p->y<=top) {
                *y=top;
                return SJ_STAIR;
            }
        }
        if (p->y<=UNIT(FG_HIGH)) {
            *y=UNIT(FG_HIGH);
            return SJ_DECK;
        }
    }
    if (f->phase<=SJ_EXCHANGE) {
        fg_pose_t b=fg_crate_pose(f);
        int top=lid_height(b,p->x);
        if (on_lid(b,p->x) && (p->y<=top || (p->contact==SJ_STAIR && p->y<=top+UNIT(3)))) {
            *y=top;
            return SJ_STAIR;
        }
    }
    int car_end=f->phase<=SJ_EXCHANGE ? FG_END : fg_car_x(f)+FG_CAR_WIDTH;
    if (x>=fg_car_x(f) && x<car_end && p->y<=UNIT(fg_car_y(f))) {
        *y=UNIT(fg_car_y(f));
        return SJ_DECK;
    }
    if (x>=FG_RIGHT && x<FG_PADS && p->y<=UNIT(fg_right_y(f))) {
        *y=UNIT(fg_right_y(f));
        return SJ_BRIDGE;
    }
    if (x>=FG_PADS && p->y<=UNIT(FG_HIGH)) {
        *y=UNIT(FG_HIGH);
        return SJ_HILL;
    }
    if (x<FG_LOAD) {
        *y=UNIT(fg_ramp(x));
        return SJ_GROUND;
    }
    return SJ_AIR;
}

/* Walk outwards from either face. Only boots driving into the box add
 * force. A stationary neighbour can transmit it, a gap or a hat cannot. */
unsigned sj_pushers(const sj_game_t *g, int edge, int side)
{
    unsigned toward=side<0 ? SJ_RIGHT : SJ_LEFT;
    unsigned mask=0;
    for (unsigned k=0; k<g->count; ++k) {
        /* At the foot the rear face pivots faster than the boots move.
         * The front worker can still reach it with outstretched hands. */
        int reach=k ? FG_REACH : FG_HAND-SJ_BODY/2;
        int best=reach+1, seat=-1;
        for (unsigned i=0; i<g->count; ++i) {
            const sj_player_t *p=&g->players[i];
            /* Round both ends of the grip alike while a stationary worker
             * accelerates into a line that is already leaning forward. */
            int x=(p->x+SJ_SUB/2)/SJ_SUB;
            if ((p->contact!=SJ_GROUND && p->contact!=SJ_DECK) || p->queued) continue;
            int gap=side*(x-edge);
            if (gap>=-1 && gap<best) {
                best=gap;
                seat=(int)i;
            }
        }
        if (seat<0) break;
        if ((g->players[seat].keys&(SJ_RIGHT|SJ_LEFT))==toward) mask|=BIT(seat);
        edge+=side*(best+SJ_BODY);
    }
    return mask;
}

fg_force_t fg_forces(const sj_game_t *g)
{
    if (!fg_required(g)) return (fg_force_t){0,0};
    fg_pose_t b=fg_crate_pose(&g->factory);
    return (fg_force_t){sj_pushers(g,ground_limit(b,-1)/SJ_SUB,-1),
                        sj_pushers(g,ground_limit(b,1)/SJ_SUB,1)};
}

static sj_contact_t base(const sj_game_t *g, const sj_player_t *p)
{
    for (unsigned i=0; i<g->count && p->support>=0; ++i) p=&g->players[p->support];
    return p->contact;
}

static void stop_crate(sj_factory_t *f)
{
    f->slip_ticks=0;
    f->speed_pct=f->box_fraction=0;
}

/* Drive the belt in hundredths of a pixel. Even a 3/4 crew can slow a
 * retreat to 0.4 px/tick. A fresh grip cancels all downhill momentum. */
static void drive_crate(sj_game_t *g, int net)
{
    sj_factory_t *f=&g->factory;
    int required=(int)fg_required(g);
    if (!required) return;
    int margin=net-required;
    bool uphill=f->box_x<FG_FLAT;
    if (net<=-(int)(g->count/2) && f->box_x>FG_START) {
        /* A deliberate downhill shove only has to overcome rolling
         * resistance. The same effort moves the box left on the landing. */
        if (f->speed_pct>=0 || f->slip_ticks) stop_crate(f);
        f->speed_pct=-NORMAL_PCT;
    } else if (margin>=0) {
        if (f->slip_ticks || f->speed_pct<0) stop_crate(f);
        int bonus=uphill ? limit(margin*EXTRA_PCT,0,MAX_EXTRA_PCT) : 0;
        f->speed_pct=NORMAL_PCT+bonus;
    } else if (!uphill || f->box_x+FG_HALF<=FG_RAMP) {
        stop_crate(f);
        return;
    } else if (f->speed_pct>=0 && f->slip_ticks<BRAKE_TICKS) {
        ++f->slip_ticks;
        f->speed_pct=f->box_fraction=0;
        return;
    } else {
        /* More hands slow the box immediately, losing hands takes time. */
        f->slip_ticks=BRAKE_TICKS;
        int terminal=limit(margin*SLIP_PCT,-NORMAL_PCT,0);
        f->speed_pct=limit(f->speed_pct-SLIP_ACCEL,terminal,0);
    }
    f->box_fraction+=PUSH_SPEED*f->speed_pct;
    f->box_x+=f->box_fraction/NORMAL_PCT;
    f->box_fraction%=NORMAL_PCT;
    if (f->box_x+FG_HALF<=FG_RAMP || f->box_x>=FG_SLOT) {
        f->box_x=f->box_x>=FG_SLOT ? FG_SLOT : FG_START;
        stop_crate(f);
    }
}

/* A moving wall carries the bodies it reaches on either side. Propagate
 * the displacement through touching neighbours and up each stack. */
static void displace_line(sj_game_t *g, fg_pose_t box, int side, unsigned gripping, int roll, int travel)
{
    int shift[SJ_MAX]={0};
    bool hit=false;
    /* A pusher can only grip through an unbroken row. A resting worker
     * between the last active pair of hands and the crate transmits that
     * push. Keep those boots with the moving face without adding force. */
    int rear=0;
    if (travel>0) {
        for (unsigned i=0; i<g->count; ++i) {
            const sj_player_t *p=&g->players[i];
            int distance=side*(p->x-box.x);
            if ((gripping&BIT(i)) && distance<rear) rear=distance;
        }
    }
    for (unsigned i=0; i<g->count; ++i) {
        const sj_player_t *p=&g->players[i];
        int distance=side*(p->x-box.x);
        if (roll>0 && (gripping&BIT(i))) {
            shift[i]=roll;
            hit=true;
        } else if (distance>rear && distance<0 && !p->queued && !(p->keys&(SJ_LEFT|SJ_RIGHT)) &&
                   (p->contact==SJ_GROUND || p->contact==SJ_DECK)) {
            shift[i]=travel;
            hit=true;
        }
        if (distance<0 || distance>UNIT(FG_CRATE+SJ_BODY/2) || base(g,p)==SJ_STAIR ||
            p->y<=lid_height(box,p->x) || p->y>=box.y+box.run+box.rise+UNIT(SJ_HAT)) continue;
        int overlap=side*(side_limit(box,p,side)-p->x);
        if (overlap>0) {
            shift[i]=overlap;
            hit=true;
        }
    }
    if (!hit) return;
    sj_push_line(g,side,shift);
    /* The same displacement changes elevation only on the ramp. */
    for (unsigned i=0; i<g->count; ++i) {
        sj_player_t *p=&g->players[i];
        if (!shift[i]) continue;
        const sj_player_t *q=p;
        int height=0;
        while (q->support>=0 && height<(int)g->count) {
            q=&g->players[q->support];
            ++height;
        }
        if (q->contact==SJ_GROUND) p->y=UNIT(fg_ramp(q->x/SJ_SUB)-height*SJ_HAT);
    }
}

void sj_push_line(sj_game_t *g, int side, int shift[SJ_MAX])
{
    /* The line can face any seat order after a jump. One pass per body
     * covers even a reversed line, without moving anyone twice. */
    for (unsigned pass=1; pass<g->count; ++pass) {
        bool changed=false;
        for (unsigned i=0; i<g->count; ++i) {
            const sj_player_t *p=&g->players[i];
            int move=shift[i];
            if (p->support>=0 && move<shift[p->support]) move=shift[p->support];
            for (unsigned j=0; j<g->count; ++j) {
                const sj_player_t *q=&g->players[j];
                int gap=side*(p->x-q->x);
                if (!shift[j] || gap<=0 || abs(q->y-p->y)>=UNIT(SJ_HAT)) continue;
                int overlap=shift[j]+UNIT(SJ_BODY)-gap;
                if (overlap>move) move=overlap;
            }
            if (move>shift[i]) {
                shift[i]=move;
                changed=true;
            }
        }
        if (!changed) break;
    }
    for (unsigned i=0; i<g->count; ++i) g->players[i].x+=side*shift[i];
}

/* If a trailing teammate pins the shared camera, stop the belt with the
 * front worker. Otherwise a stationary grip loses contact with the box. */
static bool room_to_push(const sj_game_t *g, int center, int side, int travel)
{
    int edge=UNIT(g->camera+(side>0 ? SJ_SIZE-SJ_EDGE : SJ_EDGE));
    for (unsigned i=0; i<g->count; ++i) {
        const sj_player_t *p=&g->players[i];
        if (p->contact!=SJ_GROUND && p->contact!=SJ_DECK) continue;
        if (side*(p->x-center)<0 && side*(edge-p->x)<travel) return false;
    }
    return true;
}

static void move_machines(sj_game_t *g)
{
    sj_factory_t *f=&g->factory;
    int x=fg_car_x(f), y=fg_car_y(f), right=fg_right_y(f);
    int origin=f->box_x;
    fg_pose_t before=fg_crate_pose(f);
    fg_force_t force=fg_forces(g);
    if (f->phase==SJ_LOAD) {
        drive_crate(g,fg_net(force));
    } else if (f->phase==SJ_EXCHANGE) {
        f->drop=limit(f->drop+CABLE_SPEED,0,FG_RISE);
    } else if (f->phase==SJ_HAUL) {
        bool powered=sj_total(f->buttons)==fg_pads(g);
        f->haul=limit(f->haul+(powered?HAUL_SPEED:-1),0,FG_RISE);
    }
    fg_pose_t after=fg_crate_pose(f);
    if (after.x!=before.x) {
        int side=after.x>before.x ? 1 : -1;
        /* A rotating contact face can advance farther than the belt.
         * Give that extra displacement only to an already engaged line.
         * Normal walking supplies the belt travel itself. */
        int travel=side*(ground_limit(after,-side)-ground_limit(before,-side));
        if (!f->slip_ticks && travel>0 && !room_to_push(g,before.x,side,travel)) {
            f->box_x=origin;
            stop_crate(f);
            return;
        }
        int roll=travel-abs(after.x-before.x);
        displace_line(g,after,side,side>0?force.pushers:force.opposing,roll,f->slip_ticks?0:travel);
    }
    for (unsigned i=0; i<g->count; ++i) {
        sj_player_t *p=&g->players[i];
        sj_contact_t floor=base(g,p);
        if (floor==SJ_DECK) {
            p->x+=UNIT(fg_car_x(f)-x);
            p->y+=UNIT(fg_car_y(f)-y);
        } else if (floor==SJ_BRIDGE) {
            p->y+=UNIT(fg_right_y(f)-right);
        } else if (floor==SJ_STAIR && f->phase<=SJ_EXCHANGE &&
                   on_lid(before,p->x) && p->y<=lid_height(before,p->x)) {
            int top=lid_height(before,p->x);
            p->x+=after.x-before.x+before.rise-after.rise;
            p->y+=lid_height(after,p->x)-top;
        }
    }
}

static void read_stations(sj_game_t *g)
{
    sj_factory_t *f=&g->factory;
    f->left=f->right=f->buttons=g->ready=0;
    for (unsigned i=0; i<g->count; ++i) {
        const sj_player_t *p=&g->players[i];
        sj_contact_t floor=base(g,p);
        int x=p->x/SJ_SUB;
        if (floor==SJ_DECK && f->phase!=SJ_ROOF) f->left|=BIT(i);
        if (floor==SJ_BRIDGE) f->right|=BIT(i);
        if (p->contact==SJ_HILL && p->y==UNIT(FG_HIGH) && x>=FG_PADS) {
            int slot=(FG_PAD_LAST-x+SJ_BODY/2)/SJ_BODY;
            if (slot>=0 && (unsigned)slot<fg_pads(g)) f->buttons|=BIT(slot);
        }
        if (f->phase==SJ_ROOF && x<FG_EXIT && p->y<=UNIT(FG_TOP) && floor==SJ_STAIR)
            g->ready|=BIT(i);
    }
    if (f->phase==SJ_LOAD) {
        if (f->box_x==FG_SLOT && sj_total(f->left)==g->count/2 && sj_total(f->right)==fg_pads(g)) {
            if (++g->charge>=FG_SETTLE) f->phase=SJ_EXCHANGE;
        } else g->charge=0;
    } else if (f->phase==SJ_EXCHANGE && f->drop==FG_RISE) {
        f->phase=SJ_HAUL;
    } else if (f->phase==SJ_HAUL && f->haul==FG_RISE) {
        f->phase=SJ_ROOF;
        g->lift=SJ_LIFT;
    } else if (f->phase==SJ_ROOF && g->ready==squad(g)) {
        g->won=true;
    }
}

/* Look down into the shaft before the first drop. Follow the lowest
 * landing on the return journey; a normal jump never scrolls the room. */
static void follow_team(sj_game_t *g)
{
    sj_factory_t *f=&g->factory;
    int west=FG_WIDTH, east=0, lowest=0, top=FG_BOTTOM;
    for (unsigned i=0; i<g->count; ++i) {
        const sj_player_t *p=&g->players[i];
        int x=p->x/SJ_SUB, y=p->y/SJ_SUB;
        int overhang=0;
        if (f->phase==SJ_LOAD && p->contact==SJ_GROUND)
            overhang=FG_TORSO*fg_worker_pose(f,p).rise/FG_AXIS;
        if (x-overhang<west) west=x-overhang;
        if (x>east) east=x;
        if (y<top) top=y;
        int ground=y;
        if (f->phase==SJ_LOAD) ground=x<FG_LOAD?fg_ramp(x):FG_HIGH;
        if (f->phase==SJ_ROOF && y<=FG_HIGH) {
            int steps=limit((FG_FIRST-x+FG_TREAD-1)/FG_TREAD,0,FG_STEPS);
            ground=FG_HIGH-steps*FG_HEIGHT_STEP;
        }
        if (ground>lowest) lowest=ground;
    }
    int goal=f->phase==SJ_ROOF ? west-148 : east-236;
    if (f->phase==SJ_LOAD) goal+=limit(f->box_x-730,0,112);
    int max_x=limit(west-SJ_EDGE,0,FG_WIDTH-SJ_SIZE);
    int min_x=limit(east+SJ_EDGE-SJ_SIZE,0,max_x);
    g->camera+=limit(goal-g->camera,-VIEW_SPEED,VIEW_SPEED);
    g->camera=limit(g->camera,min_x,max_x);
    int target=FG_BOTTOM-VIEW_FEET;
    if (f->phase==SJ_LOAD) {
        int peek=FG_HIGH+limit(f->box_x-582,0,FG_RISE);
        target=(lowest>peek?lowest:peek)-VIEW_FEET;
    } else if (f->phase==SJ_ROOF) target=lowest-312;
    target=limit(target,0,FG_HEIGHT-SJ_SIZE);
    f->camera_y+=limit(target-f->camera_y,-VIEW_SPEED,VIEW_SPEED);
    f->camera_y=limit(f->camera_y,0,limit(top-SJ_HAT-4,0,FG_HEIGHT-SJ_SIZE));
}

void sj_factory_step(sj_game_t *g)
{
    move_machines(g);
    sj_motion(g);
    /* Takeoff and landing change the angle of the body. Check the newly
     * exposed corners even when neither the belt nor the feet moved in x. */
    if (g->factory.phase==SJ_LOAD) {
        fg_pose_t box=fg_crate_pose(&g->factory);
        displace_line(g,box,-1,0,0,0);
        displace_line(g,box,1,0,0,0);
    }
    for (unsigned i=0;i<g->count;++i) {
        if (g->players[i].y>=UNIT(FG_LAVA)) sj_factory_hit(g,i);
    }
    if (!g->retry) read_stations(g);
    follow_team(g);
}
