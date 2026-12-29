// SPDX-License-Identifier: Apache-2.0
#include "rules.h"
#include <string.h>

enum { BUFFER = 8 };

unsigned sj_total(unsigned mask)
{
    unsigned result = 0;
    for (; mask; mask >>= 1) result += mask & 1U;
    return result;
}

void sj_start(sj_game_t *g, unsigned count, unsigned level)
{
    memset(g,0,sizeof(*g));
    g->count = count>=SJ_MIN && count<=SJ_MAX ? count : SJ_MIN;
    g->level = ((level>=SJ_MEADOW && level<=SJ_MAIL_RETURN) || level==SJ_MINE) ? level : SJ_MEADOW;
    if (g->level==SJ_MINE) {
        g->width = SJ_SIZE;
        g->mine.section = 1;
    } else if (sj_is_mail(g->level)) {
        g->width = SJ_SIZE;
        sj_mail_init(g);
    } else {
        g->exit = g->level==SJ_MEADOW ? 722 : g->level==SJ_SHOULDER_ROOM ? SJ_EXIT :
                  g->level==SJ_RELAY ? 532 : 580;
        g->width = g->exit + (SJ_WIDTH-SJ_EXIT);
    }
    for (unsigned i = 0; i < g->count; ++i) {
        sj_player_t *p = &g->players[i];
        p->x = sj_is_mail(g->level) ? UNIT(SJ_MAIL_FIRST + (int)i*SJ_MAIL_STEP) :
               UNIT(SJ_EDGE + (int)(g->count-1-i)*SJ_BODY);
        p->y = UNIT(g->level>=SJ_RELAY ? SJ_LOW : SJ_FLOOR);
        if (g->level==SJ_MINE) {
            p->x = UNIT(SJ_LEAD-(int)i*SJ_PITCH);
            p->y = UNIT(SJ_RAIL);
        }
        p->face = 1;
        p->contact = SJ_GROUND;
        p->support = -1;
    }
}

void sj_keys(sj_game_t *g, unsigned seat, unsigned mask)
{
    if (seat >= g->count || g->paused || g->won || g->retry || (g->falling&BIT(seat))) return;
    sj_player_t *p = &g->players[seat];
    mask &= SJ_LEFT | SJ_RIGHT | SJ_JUMP;
    if (g->level==SJ_MINE && !g->mine.step && mask) g->mine.depart|=BIT(seat);
    if (sj_is_mail(g->level)) sj_mail_keys(g,seat,mask);
    if ((mask & SJ_JUMP) && !(p->keys & SJ_JUMP) && !(g->mail.armed & BIT(seat)))
        p->queued = g->level==SJ_MINE ? 1 : BUFFER;
    p->keys = mask;
}

void sj_pause(sj_game_t *g, bool pause)
{
    if (g->won || g->retry) return;
    g->paused = pause;
    g->mine.depart=0;
    for (unsigned i = 0; i < g->count; ++i) {
        if (sj_is_mail(g->level)) sj_mail_cancel(g,i);
        else g->players[i].keys = g->players[i].queued = 0;
        if (g->level==SJ_MINE) g->mine.lean[i]=g->mine.press[i]=0;
    }
}

static void follow(sj_game_t *g)
{
    int first=g->width, last=0;
    for (unsigned i=0; i<g->count; ++i) {
        int x = g->players[i].x/SJ_SUB;
        if (first>x) first=x;
        if (last<x) last=x;
    }
    int max_camera = limit(first-SJ_EDGE,0,g->width-SJ_SIZE);
    /* Keep a dry landing point inside the window even if the last player
     * is being carried beyond a creek without having jumped yet. */
    if (g->level==SJ_MEADOW && g->crossed!=squad(g) && max_camera>SJ_CREEK-62)
        max_camera=SJ_CREEK-62;
    int goal = limit(last-364,0,max_camera);
    if (g->level!=SJ_MEADOW && g->lift!=SJ_LIFT) goal=0;
    if (g->level==SJ_MILL && (first<SJ_EAST || g->upper!=g->crew)) goal=0;
    if (g->won) goal=g->width-SJ_SIZE;
    g->camera += limit(goal-g->camera,-4,4);
    g->camera = limit(g->camera,last+SJ_EDGE-SJ_SIZE,max_camera);
}

void sj_update(sj_game_t *g)
{
    if (g->paused) return;
    if (g->retry) {
        if (!--g->retry) {
            if (g->level==SJ_MINE) sj_mine_checkpoint(g,g->mine.section);
            else sj_start(g,g->count,g->level);
        }
        return;
    }
    ++g->tick;
    if (g->won) {
        if (g->celebration < SJ_HZ*3) ++g->celebration;
    } else if (g->level==SJ_MINE) {
        sj_mine_step(g);
        if (g->mine.step) ++g->elapsed;
    } else {
        ++g->elapsed;
        sj_motion(g);
        if (sj_is_mail(g->level)) sj_mail_step(g);
        else sj_room(g);
    }
    if (!sj_is_mail(g->level) && g->level!=SJ_MINE) follow(g);
}

uint32_t sj_hash(const sj_game_t *g)
{
    uint32_t h = 5381;
#define ADD(v) h = h*33U + (uint32_t)(v)
    ADD(g->level); ADD(g->far); ADD(g->bridge); ADD(g->deck); ADD(g->bells);
    if (g->falling || g->retry) { ADD(g->falling); ADD(g->retry); }
    ADD(g->crossed); ADD(g->wet); ADD(g->upper); ADD(g->crew);
    ADD(g->count); ADD(g->tick); ADD(g->active); ADD(g->camera);
    ADD(g->plate); ADD(g->ready); ADD(g->bases); ADD(g->charge);
    ADD(g->lift); ADD(g->won); ADD(g->paused); ADD(g->celebration); ADD(g->elapsed);
    if (g->level==SJ_MINE) {
        const sj_mine_t *m=&g->mine;
        ADD(m->section); ADD(m->step); ADD(m->beam); ADD(m->rock); ADD(m->roof); ADD(m->blame);
        if (m->depart) ADD(m->depart);
        for (unsigned i=0; i<g->count; ++i) {
            ADD(m->lean[i]); ADD(m->press[i]); ADD(m->air[i]); ADD(m->source[i]); ADD(m->wrong[i]);
        }
    }
    if (sj_is_mail(g->level)) {
        if (g->level==SJ_MAIL_LINE) { ADD(g->mail.launched); ADD(g->mail.seals); }
        if (g->level==SJ_MAIL) { ADD(g->mail.swap); ADD(g->mail.round); }
        if (g->level==SJ_MAIL_RETURN) {
            ADD(g->mail.returning);
            if (g->mail.returning) {
                const sj_parcel_t *box=&g->mail.parcel;
                ADD(box->x); ADD(box->leg); ADD(box->mode); ADD(box->gate); ADD(box->drops);
            }
        }
        ADD(g->mail.armed); ADD(g->mail.release);
        for (unsigned i=0; i<SJ_MAX; ++i) ADD(g->mail.net[i]);
        for (unsigned i=0; i<SJ_LETTERS; ++i) {
            ADD(g->mail.pos[i]); ADD(g->mail.flight[i]);
        }
    }
    for (unsigned i = 0; i < g->count; ++i) {
        const sj_player_t *p = &g->players[i];
        ADD(p->x); ADD(p->y); ADD(p->vx); ADD(p->vy); ADD(p->face);
        ADD(p->contact); ADD(p->support); ADD(p->queued); ADD(p->grace);
        ADD(p->keys); ADD(p->still); ADD(p->landing); ADD(p->short_jump); ADD(p->takeoff); ADD(p->splash);
    }
#undef ADD
    return h;
}
