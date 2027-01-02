// SPDX-License-Identifier: Apache-2.0
#include "private/view.h"

typedef struct { int w, h; unsigned offset; } sprite_t;
typedef struct { uint16_t *data; size_t pitch; } canvas_t;
#include "private/art.inc"

/* Each row is run-length encoded with 4-bit coverage and RGB565 colour.
 * Only the native runtime owns the framebuffer. No per-frame allocation. */
static uint16_t blend(uint16_t fg, uint16_t bg, unsigned a)
{
    unsigned b = 16u-a;
    unsigned rb = (fg & 0xf81fu)*a + (bg & 0xf81fu)*b;
    unsigned green = (fg & 0x07e0u)*a + (bg & 0x07e0u)*b;
    return (uint16_t)(((rb >> 4) & 0xf81fu) | ((green >> 4) & 0x07e0u));
}

static void paint_runs(canvas_t c,const sprite_t *s,const uint16_t *stream,int x,int y)
{
    if (x >= SJ_SIZE || y >= SJ_SIZE || x+s->w <= 0 || y+s->h <= 0) return;
    const uint16_t *data = stream + s->offset;
    for (int row=0; row<s->h && y+row<SJ_SIZE; ++row) {
        int col = x;
        while (col < x+s->w) {
            unsigned token = *data++, a = token>>12;
            uint16_t color = *data++;
            int end = col + (int)(token & 4095);
            if (a && row+y >= 0 && col < SJ_SIZE && end > 0) {
                uint16_t *line = c.data + (y+row)*c.pitch;
                int start = col < 0 ? 0 : col;
                int stop = end < SJ_SIZE ? end : SJ_SIZE;
                if (a == 15) {
                    for (int i=start; i<stop; ++i) line[i] = color;
                } else {
                    for (int i=start; i<stop; ++i) line[i] = blend(color,line[i],a);
                }
            }
            col = end;
        }
    }
}

static void paint(canvas_t c,unsigned id,int x,int y)
{
    paint_runs(c,&sprites[id],runs,x,y);
}

static int bob(unsigned t)
{
    static const int wave[] = {0,1,2,3,3,2,1,0,-1,-2,-3,-3,-2,-1};
    return wave[t%14];
}

static void landscape(canvas_t c, const sj_game_t *g)
{
    int x=g->level==SJ_RELAY && g->meadow.stage ? -SJ_RIVER_ORIGIN : -g->camera;
    unsigned t=g->tick;
    paint(c,ART_hills,g->level==SJ_SHOULDER_ROOM ? x/3 : x/7,0);
    paint(c,ART_cloud,(int)((t/8+162)%740)-118+x/4,45);
    paint(c,ART_puff,(int)((t/10+252)%655)-76+x/4,117);
    paint(c,ART_puff,(int)((t/11+512)%655)-76+x/4,74);
    if (g->level!=SJ_MILL) {
        int mill=g->level==SJ_RELAY ? 198+3*x/5 : 318+x/2;
        if (g->level!=SJ_SHOULDER_ROOM) paint(c,ART_knoll,mill-106,218);
        paint(c,ART_tower,mill-36,125);
        paint(c,ART_mill0+(t/6)%16,mill-57,91);
    }
}

static void mill_house(canvas_t c, const sj_game_t *g, int center, int y, bool spin)
{
    paint(c,ART_millHouse,center-75,y-216);
    paint(c,ART_mill0+(spin ? (g->tick/4)%16 : 3),center-57,y-217);
}

static void flag(canvas_t c, const sj_game_t *g, int y)
{
    int x=g->exit-g->camera;
    paint(c,ART_flowers,x+90,y-38);
    paint(c,ART_finish,x,y-2);
    paint(c,ART_flagpole,x+182,y-114);
    paint(c,ART_flag0+(g->tick/10)%3,x+130,y-105);
    if (g->lift==SJ_LIFT) {
        paint(c,ART_star,x+91,y-95+bob(g->tick/3));
        paint(c,ART_star,x+47,y-71-bob(g->tick/3));
    }
}

static void river(canvas_t c, const sj_game_t *g, int y)
{
    for (int x=-g->camera%64; x<SJ_SIZE; x+=64) {
        paint(c,ART_water,x,y);
        paint(c,ART_wave0+g->tick/9%4,x,y-7);
    }
}

static void ui_label(canvas_t c,int x,int y,const char *line,uint16_t color);
#include "private/mail_view.inc"

static void fg_weight_row(canvas_t c,int x,int y,unsigned need,unsigned lit,uint16_t color,bool reverse);

static void stream(canvas_t c, const sj_game_t *g, unsigned focus)
{
    int x=-g->camera, y=SJ_FLOOR, top=y-SJ_RISE;
    river(c,g,395);
    mill_house(c,g,x+812,top,true);
    paint(c,ART_flowers,x+30,y-38);
    paint(c,ART_signJump,x+140,y-51);
    paint(c,ART_turf,x-6,y-2);
    paint(c,ART_slope,x+SJ_BANK-2,top-2);
    paint(c,ART_signJump,x+452,top-35);
    paint(c,ART_flowers,x+330,y-38);
    paint(c,ART_ridge,x+SJ_BELL-2,top-2);
    /* Leave the soil below the jump signs clear for the touch controls. */
    paint(c,ART_bellArch,x+602,top-125);
    /* One moving clapper at the finish and a colour per personal crossing. */
    paint(c,(g->bells&(1u<<focus))?ART_bell0+focus:ART_bellOff,x+628,top-90+bob(g->tick/5));
    /* Each bell sits directly below its owner's hat between the jump keys. */
    if (x+602<SJ_SIZE || g->bells) {
        int left=SJ_SIZE/2-21*(int)g->count;
        mail_panel(c,left-4,9,42*(int)g->count+8,74,PO_PAPER);
        for (unsigned i=0;i<g->count;++i) {
            bool rung=(g->bells&(1u<<i))!=0;
            int at=left+21+42*(int)i;
            mail_badge(c,i,at,27);
            paint(c,rung?ART_bell0+i:ART_bellOff,at-13,43+(rung?bob(g->tick/4+i):0));
        }
    }
    flag(c,g,top);
}

static void wall(canvas_t c, const sj_game_t *g)
{
    int x=-g->camera;
    paint(c,ART_flowers,x+29,SJ_FLOOR-38);
    paint(c,ART_tuft,x+148,SJ_FLOOR-36);
    paint(c,ART_bank,x-4,SJ_FLOOR-2);
    paint(c,ART_ridge,x+SJ_WALL-2,SJ_TOP-2);
    paint(c,ART_trail,x+386,SJ_TOP+93);
    flag(c,g,SJ_TOP);
}

static void switchboard(canvas_t c, int x, int y, unsigned need, unsigned lit)
{
    paint(c,ART_shortPlate,x-55,y-2);
    fg_weight_row(c,x,y+22,need,lit,PO_GOLD,false);
}

static void relay_approach(canvas_t c,const sj_game_t *g,int dx);

static void crossing(canvas_t c, const sj_game_t *g)
{
    int x=-g->camera, y=SJ_LOW;
    bool high=g->level==SJ_MILL;
    unsigned near=g->count/2, far=g->count-near;
    river(c,g,392);
    if (high) {
        mill_house(c,g,x+407,y,g->deck || g->won);
        paint(c,ART_mailPost,x+628,y-61);
        if (g->lift) paint(c,ART_letter,x+613,y-140+bob(g->tick/4));
    } else {
        paint(c,ART_flowers,x+12,y-38);
        paint(c,ART_flowers,x+464,y-38);
    }
    paint(c,ART_turf,x-6,y-2);
    paint(c,high?ART_ridge:ART_turf,x+SJ_EAST-2,y-2);
    paint(c,ART_post,x+SJ_WEST-11,y+4);
    paint(c,ART_post,x+SJ_EAST-6,y+4);
    if (g->bridge)
        for (int i=SJ_WEST; i<SJ_EAST; i+=21) paint(c,ART_plank,x+i,y);
    if (high) {
        for (int i=0; i<8; ++i) paint(c,ART_deck,x+SJ_WEST-21*(i+1),SJ_HIGH);
        paint(c,ART_rim,x+SJ_LEDGE-2,SJ_HIGH-11);
        if (!g->lift) {
            paint(c,ART_gate,x+SJ_WEST-7,SJ_HIGH-63);
            paint(c,ART_pad,x+153,y-6);
            paint(c,ART_help,x+107,y+31);
        } else {
            int left=g->deck?SJ_WEST:SJ_EAST;
            for (int i=left; i<SJ_DECK_END; i+=21) paint(c,ART_deck,x+i,SJ_HIGH);
        }
    }
    if (!g->lift) paint(c,ART_gate,x+SJ_GATE-8,y-63);
    if (high) {
        paint(c,ART_shortPlate,x+SJ_LEDGE,SJ_HIGH-2);
        paint(c,ART_shortPlate,x+SJ_WEST-110,SJ_HIGH-2);
    }
    if (!high && g->lift) relay_approach(c,g,SJ_RIVER_ORIGIN-g->camera);
    switchboard(c,x+(high?132:155),high?SJ_HIGH:y,near,sj_total(g->plate));
    switchboard(c,x+402,y,far,sj_total(g->far));
    if (high) flag(c,g,y);
}

static void mechanism(canvas_t c, const sj_game_t *g)
{
    unsigned target = g->count-1, lit = g->lift ? target : sj_total(g->plate);
    int x = -g->camera;
    int y = SJ_TOP-2 + (g->charge ? 2 : 0);
    paint(c,ART_plate,x+231,y);
    fg_weight_row(c,x+341,y+27,target,lit,PO_GOLD,false);
    if (!g->lift) {
        paint(c,ART_fold,x+211,SJ_STEP-2);
        paint(c,ART_gate,x+440,SJ_TOP-63);
        paint(c,ART_pad,x+158,SJ_FLOOR-6);
        if (!g->bases) {
            paint(c,ART_chevron,x+173,SJ_FLOOR-73+bob(g->tick/4));
        } else {
            paint(c,ART_help,x+237,SJ_STEP-11);
        }
    } else {
        int offset = 3*(SJ_LIFT-(int)g->lift);
        paint(c,ART_step,x+SJ_STEP_X-2,SJ_STEP-2+offset);
        if (offset) {
            paint(c,ART_star,x+119,SJ_STEP+offset-9);
            paint(c,ART_star,x+443,SJ_TOP-70-offset);
        }
    }
}

static void player(canvas_t c, const sj_game_t *g, unsigned i)
{
    const sj_player_t *p = &g->players[i];
    unsigned t = g->tick;
    int x = p->x/SJ_SUB-g->camera, y = sj_screen_feet(g,i);
    bool airborne = p->contact == SJ_AIR, running = !airborne && p->vx;
    int kick = running ? bob(t/2)*2 : 0;
    int bounce = 0;
    if (g->won) {
        int phase = (int)((t+5*i)%49)-12;
        if (phase>-12 && phase<12) bounce = (144-phase*phase)/6;
    } else if (g->level==SJ_MAIL_LINE && p->contact==SJ_SHOULDER && p->recoil<=SJ_RECOIL) {
        int left=(int)p->recoil;
        bounce=left*(SJ_RECOIL+1-left)/4;
    }
    if (!airborne && p->contact!=SJ_SHOULDER) paint(c,ART_shadow,x-22,y-4);
    if (p->landing && !g->won) {
        int spread = 8-(int)p->landing;
        paint(c,ART_dust,x-24-spread,y-11-spread);
        paint(c,ART_dust,x+11+spread,y-11-spread);
    }
    y -= bounce;
    bool up = airborne || bounce;
    paint(c,ART_foot,x-15-(up?3:0),y-10-(kick>0?kick:0)-(up?3:0));
    paint(c,ART_foot,x+2+(up?3:0),y-10+(kick<0?kick:0));
    int dy = up ? -1 : p->landing>4 ? 2 : running ? -1 : (bob(t/6+i)>1);
    paint(c,ART_hero0_0+3*i+(up?1:running?2:0),x-25,y-54+dy);
    if (!g->meadow.stage && !g->lift && (g->bases & (1u<<i))) paint(c,ART_brim,x-25,y-57);
    if (p->splash && g->level!=SJ_MAIL_LINE) {
        paint(c,ART_drop,x-27,y-45+bob(t/2));
        paint(c,ART_drop,x+16,y-37-bob(t/2));
    }
    if (g->won) paint(c,ART_smile,x-10,y-24+dy);
    else if ((t+31*i)%201<6) paint(c,ART_blink,x-9,y-24+dy);
    else paint(c,ART_eyes,x-8+p->face,y-25+dy);
}

static void cheer(canvas_t c, const sj_game_t *g)
{
    if (g->celebration >= SJ_HZ*3) return;
    const uint16_t colors[] = {0xffeb,0xfa32,0x4e7e,0xffd9,0x474e,0xb47e};
    for (unsigned i=0; i<47; ++i) {
        int x = (int)(i*127%450)+13+bob(g->tick/3+i)*3;
        int y = (int)((g->celebration*4+i*157)%640)-180;
        if (y<0 || y>SJ_SIZE-9) continue;
        for (int j=0; j<8; ++j) {
            uint16_t *line = c.data+(y+j)*c.pitch + x + (i%2?j/3:-j/3);
            for (int k=0;k<4;++k) line[k] = colors[i%6];
        }
    }
}

#include "private/mine_view.inc"
#include "private/factory_view.inc"
#include "private/works_map.inc"
#include "private/switch_view.inc"
#include "private/brake_view.inc"
#include "private/freight_view.inc"
#include "private/wall_view.inc"
#include "private/relay_view.inc"
#include "private/mill_view.inc"

/* Two bank lamps and a shared latch. Keep the upper landing visible even
 * when it is unpowered so the lower team can step back and reconnect it. */
static void crossing_signal(canvas_t c, const sj_game_t *g)
{
    bool relay=g->level==SJ_RELAY;
    bool landed=g->upper==g->crew;
    if (!relay && !g->lift) return;
    bool locked=relay ? g->lift!=0 : landed;
    unsigned near=g->count/2;
    int x=(relay ? (SJ_WEST+SJ_EAST)/2 : SJ_EAST+50)-g->camera;
    int y=relay ? SJ_LOW+16 : SJ_HIGH+22;
    if (x< -50) return;
    unsigned progress=relay ? g->charge : sj_total(g->upper);
    unsigned total=relay ? SJ_CHARGE : near;
    mail_round(c,x-48,y-10,96,21,10,PO_INK);
    mail_dot(c,x-37,y,6,locked || (relay ? sj_total(g->plate)>=near : g->deck) ? PO_MINT : PO_GOLD);
    mail_dot(c,x+37,y,6,locked || sj_total(g->far)>=g->count-near ? PO_MINT : PO_GOLD);
    mail_round(c,x-25,y-3,50,7,3,PO_TEAL);
    if (progress) mail_rect(c,x-25,y-3,(int)(50*progress/total),7,PO_MINT);
    if (locked) {
        mail_dot(c,x,y,9,PO_INK);
        mail_line(c,x-5,y,x-1,y+4,1,PO_PAPER);
        mail_line(c,x-1,y+4,x+5,y-4,1,PO_PAPER);
    } else if (!relay && !g->deck) {
        mail_dot(c,x,y,9,PO_RED);
        mail_rect(c,x-1,y-6,3,8,PO_PAPER);
        mail_dot(c,x,y+5,1,PO_PAPER);
    }
}

/* The sorting belt reaches y=421, so keep its sign below the belt. */
static void room_sign(canvas_t c,const sj_game_t *g)
{
    int x=SJ_SIZE/2;
    int y=g->paused ? 112 : g->level==SJ_SWITCH ? 450 : 430;
    mail_round(c,x-41,y-23,82,48,11,PO_INK);
    mail_round(c,x-38,y-20,76,41,9,PO_PAPER);
    room_tab(c,g->level,x,y);
}

void sj_paint(const sj_game_t *g, unsigned focus, uint16_t *pixels, size_t stride,
              bool walkthrough, bool personal)
{
    canvas_t c = {pixels,stride};
    if (sj_is_mine(g->level)) {
        mine_view(c,g,focus,walkthrough,personal);
        return;
    }
    bool postal=sj_is_mail(g->level);
    fg_force_t force={0,0};
    if (g->level==SJ_FACTORY) {
        force=fg_forces(g);
        factory_view(c,g,force);
    }
    else if (g->level==SJ_SWITCH) switch_view(c,g);
    else if (g->level==SJ_BRAKE) brake_view(c,g);
    else if (g->level==SJ_FREIGHT) {
        freight_view(c,g);
        if (g->works.stage==FR_LOAD) force=(fg_force_t){g->works.held,g->works.done};
    }
    else if (postal) mail_view(c,g,focus);
    else {
        landscape(c,g);
        if (g->meadow.stage) {
            if (g->level==SJ_SHOULDER_ROOM) wall_view(c,g,focus);
            else if (g->level==SJ_RELAY) relay_view(c,g,focus,walkthrough);
            else mill_view(c,g,focus);
        } else if (g->level==SJ_MEADOW) stream(c,g,focus);
        else if (g->level==SJ_SHOULDER_ROOM) {
            wall(c,g);
            mechanism(c,g);
        } else {
            crossing(c,g);
            crossing_signal(c,g);
            if (g->level==SJ_RELAY) relay_selector(c,g);
        }
    }
    room_sign(c,g);
    for (unsigned pass=g->count+1;pass-- > 0;) {
        if (pass && pass-1==focus) continue;
        unsigned i=pass ? pass-1 : focus;
        if ((g->level==SJ_FACTORY || (g->level==SJ_FREIGHT && g->works.stage==FR_LOAD))
            && fg_worker(c,g,i,force)) continue;
        player(c,g,i);
    }
    if (postal && g->mail.bounce) mail_flying_express(c,g);
    if (g->won) {
        cheer(c,g);
        return;
    }
    if (g->retry || g->falling) {
        for (unsigned i=0; i<g->count; ++i) {
            if (!((g->falling|g->wet)&(1u<<i))) continue;
            int at=g->players[i].x/SJ_SUB-g->camera;
            if (g->level>=SJ_FACTORY) {
                int feet=g->players[i].y/SJ_SUB-g->factory.camera_y;
                int t=SJ_RETRY-(int)g->retry;
                for (int j=-2;j<=2;++j) {
                    int life=19+(j+2)%3*4;
                    if (t<life) mail_dot(c,at+j*(6+t),feet-6-t*(life-t)/3,
                                         t<10?4:2,j%2?FG_YELLOW:FG_ORANGE);
                }
                paint(c,ART_danger,at-14,feet-90+bob(t/3));
                continue;
            }
            if (g->wet&(1u<<i)) {
                int t=SJ_RETRY-(int)g->retry;
                for (int j=-2; j<=2; ++j) {
                    int d=24+(j+2)%3*6;
                    if (t<d) paint(c,ART_drop,at+j*(t/2+6)-5,SJ_WATER-14-t*(d-t)/5);
                }
            }
            paint(c,ART_danger,at-14,g->players[i].y/SJ_SUB-90);
        }
        return;
    }
    const sj_player_t *p = &g->players[focus];
    int x = p->x/SJ_SUB-g->camera;
    int y = sj_screen_feet(g,focus);
    if (g->level==SJ_FACTORY) {
        fg_pose_t pose=fg_worker_pose(&g->factory,p);
        x-=FG_TORSO*pose.rise/FG_AXIS;
        y=pose.y/SJ_SUB-g->factory.camera_y+FG_TORSO;
    }
    /* Leave the space above the riders, parcel and low bars unobstructed. */
    if (g->meadow.stage && p->y/SJ_SUB<=SJ_LOW-SJ_HAT &&
        (g->level==SJ_RELAY ||
         (g->level==SJ_MILL && g->meadow.stage==2) ||
         (g->level==SJ_SHOULDER_ROOM && (g->meadow.team&(1u<<focus))))) {
        mail_side_marker(c,g,x,y);
        return;
    }
    if (g->level==SJ_MAIL_RETURN && p->contact==SJ_AIR) {
        sj_reel_t reel=sj_parcel_reel(g);
        if (reel.visible && reel.top==focus) {
            /* The normal cursor would sit on top of the lit latch. */
            mail_round(c,x-14,y-2,29,7,3,PO_INK);
            mail_round(c,x-12,y,25,3,1,PO_GOLD);
            return;
        }
    }
    /* A cursor directly above the second landing would hide the clapper. */
    if ((g->level==SJ_MEADOW && p->x/SJ_SUB>=603 && p->x/SJ_SUB<=678 && y>243) ||
        (g->level>=SJ_FACTORY && (x<122 || x>358) && y<186)) {
        mail_side_marker(c,g,x,y);
        return;
    }
    if (postal && (p->contact==SJ_SHOULDER || (g->mail.launched&(1u<<focus)) ||
                   g->mail.returning || g->mail.bounce)) {
        mail_side_marker(c,g,x,y);
        return;
    }
    /* At a crowded pedal the side cursor can cover the next helmet,
     * and the overhead cursor can land inside a rider's face. */
    if (g->level>=SJ_FACTORY) {
        for (unsigned i=0;i<g->count;++i) {
            if (g->players[i].support!=(int)focus && !(i==focus && y<92)) continue;
            if (!sj_stacked_on_pad(g,i)) continue;
            mail_round(c,x-15,y-6,30,7,3,FG_INK);
            mail_round(c,x-13,y-4,26,3,1,FG_YELLOW);
            return;
        }
    }
    for (unsigned i=0; i<g->count; ++i) {
        if (g->players[i].support!=(int)focus) continue;
        if (postal) {
            mail_side_marker(c,g,x,y);
            return;
        }
        if (x>55) {
            paint(c,ART_beside,x-52+bob(g->tick/4),y-44);
            return;
        }
    }
    paint(c,ART_arrow,x-19,(y<92?4:y-85)+bob(g->tick/4));
}

#include "private/pocket_view.inc"
