// SPDX-License-Identifier: Apache-2.0
/* Single-screen controls. A menu tap commits on release, while a movement
 * contact takes effect immediately and stays on its original key. */
static bool panel_solo(const session_t *s)
{
#if defined(RAYLIB_LITE_HOST_SIMULATION)
    return !s->local_view;
#else
    (void)s;
    return true;
#endif
}

static void panel_tier(session_t *s,unsigned tier)
{
    s->ui.tier=tier;
    s->walkthrough=tier==2;
}

static void panel_sound(session_t *s)
{
    s->ui.muted=!s->ui.muted;
    sj_feedback_mute(&s->feedback,s->ui.muted);
}

static bool panel_action(session_t *s,int code)
{
    if (code==ACTION_TITLE && panel_solo(s)) {
        if (!s->ui.enabled) title_open(s);
        return true;
    }
    if (code==ACTION_BRIEF || code==ACTION_CLUE || code==ACTION_WALKTHROUGH) {
        panel_tier(s,code==ACTION_BRIEF?0:code==ACTION_CLUE?1:2);
        return true;
    }
    if (code<ACTION_POCKET || code>ACTION_SOUND || !panel_solo(s)) return false;
    sj_pocket_t *u=&s->ui;
    if (code==ACTION_POCKET) u->enabled=true;
    if (code==ACTION_SOUND) panel_sound(s);
    if (code==ACTION_CLEAR_TOUCH) {
        u->tap=UI_NONE;
        bool held=sj_touch_mask(&s->touch)!=0;
        sj_touch_reset(&s->touch);
        if (held) {
            if (sj_is_mail(s->game.level)) sj_mail_cancel(&s->game,s->game.active);
            sync_keys(s,s->game.active);
        }
    }
    return true;
}

static void panel_start(session_t *s,unsigned level,unsigned count,bool assisted)
{
    s->mine_practice=sj_is_mine(level) && assisted;
    s->factory_practice=level>=SJ_FACTORY && assisted;
    start(s,count,level);
}

static void panel_seat(session_t *s,unsigned seat)
{
    sj_game_t *g=&s->game;
    if (seat>=g->count || g->mine.rotating || g->retry || g->won) return;
    if (g->paused) pause_game(s,false);
    if (seat==g->active) return;
    /* Hold fully open nets across quick switches. Only the next deliberate
     * jump press/release from their owner should send a waiting letter. */
    unsigned kept=0;
    if (sj_is_mail(g->level) && !g->mail.returning && !g->lift)
        for (unsigned i=0;i<g->count;++i)
            if (g->mail.net[i]==SJ_NET_TICKS) kept|=1u<<i;
    clear_keys(s);
    s->ui.kept=kept;
    for (unsigned i=0;i<g->count;++i) {
        if (kept&(1u<<i)) continue;
        if (sj_is_mail(g->level)) sj_mail_cancel(g,i);
        else {
            g->players[i].keys=g->players[i].queued=0;
            g->mine.lean[i]=g->mine.press[i]=0;
        }
    }
    g->mine.depart=0;
    g->active=seat;
}

/* All menu targets use the same rectangles as the painter. */
static int panel_hit(const session_t *s,int x,int y)
{
    const sj_game_t *g=&s->game;
    const sj_pocket_t *u=&s->ui;
    if ((unsigned)x>=SJ_SIZE || (unsigned)y>=SJ_SIZE) return UI_NONE;
    #define HIT(key) sj_inside(sj_button((key),u),x,y)
    if (u->page==UI_TITLE) return sj_title_hit(u,x,y);
    if (u->title.wipe) return UI_NONE;
    if (u->waiting) return HIT(UI_SWITCH) ? UI_SWITCH : UI_NONE;
    if (g->retry) return UI_NONE;
    if (u->page==UI_GAME) {
        int pad_y=g->level==SJ_SWITCH ? 450 : 430;
        if (x>=299 && x<362 && y>=pad_y-36 && y<pad_y+36) return UI_MENU;
        if (u->role || g->mine.rotating) return UI_NONE;
        if (x>=118 && x<181 && y>=pad_y-36 && y<pad_y+36) return UI_CYCLE;
        if (y>=377) return UI_NONE;
        int near=32*32, pick=UI_NONE;
        for (unsigned i=0;i<g->count;++i) {
            int dx=x+g->camera-g->players[i].x/SJ_SUB;
            int dy=y-sj_screen_feet(g,i)+SJ_HAT/2;
            if (dx*dx+dy*dy<near) { near=dx*dx+dy*dy; pick=UI_SEAT+(int)i; }
        }
        return pick;
    }
    if (u->page==UI_WATCH_PICK) return HIT(UI_SWITCH) ? UI_SWITCH : UI_NONE;
    if (u->page!=UI_PAUSE && u->page!=UI_WIN && u->page!=UI_LOBBY && HIT(UI_BACK)) return UI_BACK;
    switch (u->page) {
    case UI_PAUSE:
        if (HIT(UI_SOUND)) return UI_SOUND;
        if (HIT(UI_BACK)) return UI_RESUME;
        if (u->role==1 && HIT(UI_END)) return UI_END;
        if (!u->role && g->mine.rotating && HIT(UI_SWITCH)) return UI_NONE;
        for (int k=UI_HINT;k<UI_HINT+3;k++) if (HIT(k)) return k;
        for (int k=UI_RESUME;k<=UI_OPTIONS;k++) if (HIT(k)) return k;
        break;
    case UI_SEATS:
        for (unsigned i=0;i<g->count;i++) if (HIT(UI_SEAT+i)) return UI_SEAT+i;
        break;
    case UI_LOBBY:
        if (HIT(UI_SWITCH)) return UI_SWITCH;
        if (u->role!=1) break;
        if (HIT(UI_HOME)) return UI_HOME;
        /* fall through */
    case UI_FIRST_PICK: case UI_LEVELS:
        for (int k=UI_ROOM;k<UI_ROOM+SJ_FREIGHT;k++) if (HIT(k)) return k;
        break;
    case UI_TEAM:
        for (int k=UI_SIZE;k<=UI_SIZE+SJ_MAX-SJ_MIN;k++) if (HIT(k)) return k;
        if (u->level>=SJ_FIRST_RIDE && HIT(UI_MANUAL)) return UI_MANUAL;
        if (u->level>=SJ_FIRST_RIDE && HIT(UI_PRACTICE)) return UI_PRACTICE;
        if (HIT(UI_START)) return UI_START;
        break;
    case UI_LAYOUT:
        if (s->mine_practice && HIT(UI_SPEED)) return UI_SPEED;
        if (HIT(UI_START)) return UI_START;
        break;
    case UI_CONFIRM:
        if (HIT(UI_RESTART)) return UI_RESTART;
        if (HIT(UI_RESUME)) return UI_RESUME;
        break;
    case UI_END_CONFIRM:
        if (HIT(UI_END)) return UI_END;
        if (HIT(UI_RESUME)) return UI_BACK;
        break;
    case UI_WIN:
        if (u->role==2) break;
        if (HIT(UI_CHOOSE)) return UI_CHOOSE;
        if (HIT(UI_NEXT)) return UI_NEXT;
        break;
    }
    #undef HIT
    return UI_NONE;
}

static void panel_open(session_t *s,int key)
{
    sj_game_t *g=&s->game;
    sj_pocket_t *u=&s->ui;
    if (u->page==UI_TITLE) {
        sj_feedback_play(&s->feedback,key==UI_BEGIN?SJ_FX_TAP:SJ_FX_JUMP);
#ifdef SJ_BOARD_PAIR
        if (pair_title_press(s,key)) return;
#endif
        if (key==UI_BEGIN) u->page=UI_FIRST_PICK;
        else title_jump(&u->title,key==UI_HAT_ORANGE);
        return;
    }
#ifdef SJ_BOARD_PAIR
    if (u->role==1 && key==UI_HOME) {
        pair_home(s);
        return;
    }
    if (u->role==2 && (key==UI_RESTART || key==UI_CHOOSE ||
        (key==UI_RESUME && u->host_menu))) return;
    if (u->role && key==UI_SWITCH) {
        pair_leave(s);
        return;
    }
    if (u->role==1 && (key==UI_END || (key==UI_CHOOSE && u->page==UI_WIN))) {
        if (u->page==UI_PAUSE) u->page=UI_END_CONFIRM;
        else pair_end_round(s);
        sj_feedback_play(&s->feedback,SJ_FX_TAP);
        return;
    }
    if (u->offline && u->page==UI_LAYOUT && key==UI_START) {
        pair_enable(s);
        u->page=UI_PAUSE;
        return;
    }
#endif
    if (key>=UI_ROOM) {
        if (u->role==1) {
            panel_start(s,key-UI_ROOM+1,SJ_MIN,false);
            return;
        }
        u->first_pick=u->page==UI_FIRST_PICK;
        u->page=UI_TEAM;
        u->level=key-UI_ROOM+1;
        u->count=g->count;
        bool same=sj_is_mine(u->level) ? sj_is_mine(g->level) : g->level>=SJ_FACTORY;
        u->practice=u->level>=SJ_FIRST_RIDE && (!same || s->mine_practice || s->factory_practice);
    } else if (key>=UI_SEAT) panel_seat(s,key-UI_SEAT);
    else if (key>=UI_SIZE) u->count=key-UI_SIZE+SJ_MIN;
    else if (key>=UI_HINT) panel_tier(s,key-UI_HINT);
    else switch (key) {
    case UI_MENU: pause_game(s,true); break;
    case UI_CYCLE: panel_seat(s,(g->active+1)%g->count); break;
    case UI_SOUND: panel_sound(s); break;
    case UI_RESUME: pause_game(s,false); break;
    case UI_RESTART:
        if (u->page==UI_CONFIRM) reset(s,g->count);
        else u->page=UI_CONFIRM;
        break;
    case UI_BACK:
        if (u->page==UI_FIRST_PICK) title_open(s);
        else if (u->page==UI_TEAM) u->page=u->first_pick?UI_FIRST_PICK:UI_LEVELS;
        else u->page=g->won ? UI_WIN : UI_PAUSE;
        break;
    case UI_CHOOSE: u->page=UI_LEVELS; break;
    case UI_SWITCH: u->count=g->count; u->page=UI_SEATS; break;
    case UI_OPTIONS: u->page=UI_LAYOUT; break;
    case UI_SPEED: s->slow_practice=!s->slow_practice; s->practice_frame=0; break;
    case UI_MANUAL: case UI_PRACTICE: u->practice=key==UI_PRACTICE; break;
    case UI_START:
        if (u->page==UI_TEAM) panel_start(s,u->level,u->count,u->practice);
        else u->page=UI_PAUSE;
        break;
    case UI_NEXT:
        panel_start(s,g->level==SJ_FREIGHT?SJ_MEADOW:g->level+1,g->count,
                    s->mine_practice || s->factory_practice);
        break;
    }
    sj_feedback_play(&s->feedback,SJ_FX_TAP);
}

static void panel_pointer(session_t *s,const raylib_lite_game_input_v1_t *e)
{
    if (!panel_solo(s)) return;
    sj_pocket_t *u=&s->ui;
    u->enabled=true;
    sj_game_t *g=&s->game;
    int id=e->track_id;
    bool known=sj_touch_has(&s->touch,id);
    unsigned before=sj_touch_mask(&s->touch);
    bool game=u->page==UI_GAME && !g->retry && !u->waiting;
    bool intro=g->level==SJ_FIRST_RIDE;
    unsigned now=sj_touch_update(&s->touch,id,game?e->x:-1,e->y,e->pressed,intro);
    if (game && before!=now) {
#ifdef SJ_BOARD_PAIR
        if (u->role) pair_input(s,now);
        else
#endif
            sync_keys(s,g->active);
        if ((now&~before)&SJ_JUMP) sj_feedback_play(&s->feedback,SJ_FX_JUMP);
    }
    if (e->pressed && !known && !u->tap && sj_touch_has(&s->touch,id) &&
        (!game || !sj_pad_at(e->x,e->y,intro))) {
        u->tap=panel_hit(s,e->x,e->y);
        u->track=id;
    }
    if (u->tap && u->track==id) {
        int key=u->tap;
        if (e->pressed) {
            /* Ignore repeat samples on a moving hat. Dragging off a menu
             * control cancels it even if the finger comes back. */
            if (key!=UI_HAT_BLUE && key!=UI_HAT_ORANGE && (u->page!=UI_GAME || key<UI_SEAT) &&
                panel_hit(s,e->x,e->y)!=key) u->tap=UI_NONE;
        } else {
            u->tap=UI_NONE;
            if (known && (!g->retry || u->waiting)) panel_open(s,key);
        }
    }
}

static void panel_paint(const session_t *s,uint16_t *pixels,size_t stride,bool cue)
{
    const sj_game_t *g=&s->game;
    const sj_pocket_t *u=&s->ui;
    unsigned level=u->page==UI_TEAM ? u->level : g->level;
    guide_failure_t fail=g->retry?guide_failure(g):(guide_failure_t){0};
    sj_overlay_t o={
        .ui=u, .title=sj_ui_name(level),
        .held=s->primary|s->seats[g->active]|sj_touch_mask(&s->touch),
        .jump_sides=sj_jump_sides(&s->touch),
        .message=g->retry?fail.reason:u->page==UI_PAUSE?sj_ui_hint(g,u->tier,u->role!=0):"",
        .failed=fail.hats, .cleared=s->cleared[g->count],
        .practice=s->mine_practice || s->factory_practice, .slow=s->slow_practice,
        .cue=cue || (g->level==SJ_FIRST_RIDE && !g->mine.step)
    };
    sj_paint_overlay(g,&o,pixels,stride);
}
