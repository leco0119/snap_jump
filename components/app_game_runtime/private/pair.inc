// SPDX-License-Identifier: Apache-2.0
/* All state here is confined to the game thread. Radio callbacks only copy
 * complete messages. Each heartbeat supersedes every older snapshot. */
#include <string.h>
#ifdef ESP_PLATFORM
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_random.h"
#define pair_now esp_timer_get_time
#define pair_id esp_random
#define PAIR_LOG(...) ESP_LOGI("sj_link", __VA_ARGS__)
#else
int64_t sj_sim_us(void);
uint32_t sj_sim_id(void);
#define pair_now sj_sim_us
#define pair_id sj_sim_id
#define PAIR_LOG(...) ((void)0)
#endif

static void pair_enable(session_t *s)
{
    sj_pair_t *p=&s->pair;
    p->id=pair_id();
    if (!p->id) p->id=1;
    p->peer=p->received=p->echo=p->edge=p->applied_edge=0;
    p->request=0;
    p->claim=p->other_claim=p->drawn_at=0;
    p->granting=false;
    p->input=p->applied=p->painted=p->confirmed=0;
    p->arrival=p->last_send=0;
    ++p->epoch;
    s->ui.offline=false;
}

static void pair_init(session_t *s)
{
    title_open(s);
    if (!sj_radio_start()) return;
    s->pair.node=s->pair.role=sj_radio_role();
    pair_enable(s);
}

static void pair_leave(session_t *s)
{
    bool lobby=s->ui.page==UI_LOBBY;
    clear_keys(s);
    s->ui.role=0;
    s->ui.offline=true;
    s->ui.host_menu=s->ui.waiting=false;
    /* Preserve the last complete position, including a retry or a win. */
    pause_game(s,true);
    if (lobby) s->ui.page=UI_LEVELS;
}

/* Retire the old world and its input epoch together. Keep a paused, fresh
 * room behind the picker so even a disconnect cannot restore the old run. */
static void pair_end_round(session_t *s)
{
    start(s,SJ_MIN,s->game.level);
    sj_pause(&s->game,true);
    s->ui.page=UI_LOBBY;
}

#include "pair_title.inc"

static void pair_note(sj_pair_metric_t *m,uint32_t us)
{
    if (us>1000000u) return;
    if (m->count>=50000 || UINT32_MAX-m->total<us) *m=(sj_pair_metric_t){0};
    m->count++;
    m->total+=us;
    if (us>m->peak) m->peak=us;
}

static void pair_report(session_t *s,int64_t now)
{
#ifdef ESP_PLATFORM
    sj_pair_t *p=&s->pair;
    if (now-p->logged<3000000) return;
    p->logged=now;
    const sj_game_t *g=&s->game;
    PAIR_LOG("node=%d seat=%d term=%u page=%u pose=%u top=%u sync=%u/%u/%u",
             p->node,s->ui.role,(unsigned)p->term,s->ui.page,s->ui.title.frame,
             s->ui.title.climber+1,(unsigned)p->comparisons,
             (unsigned)(p->comparisons?p->skew_total*100/p->comparisons:0),(unsigned)p->skew_peak);
    PAIR_LOG("p=%d live=%d room=%u tick=%u checked=%u bad=%u gaps=%u stalls=%u busy=%u "
             "rtt_us=%u/%u remote_us=%u/%u/%u local_us=%u/%u/%u",
             p->role,!!s->ui.role && !s->ui.waiting,g->level,(unsigned)g->tick,
             (unsigned)p->frames,(unsigned)p->bad,(unsigned)p->gaps,(unsigned)p->stalls,(unsigned)p->busy,
             (unsigned)(p->rtt.count?p->rtt.total/p->rtt.count:0),(unsigned)p->rtt.peak,
             (unsigned)p->remote.count,(unsigned)(p->remote.count?p->remote.total/p->remote.count:0),
             (unsigned)p->remote.peak,(unsigned)p->local.count,
             (unsigned)(p->local.count?p->local.total/p->local.count:0),(unsigned)p->local.peak);
#else
    (void)s;
    (void)now;
#endif
}

/* Peer render latency is measured entirely in the input console's clock:
 * subtract the peer's delay from EndDrawing to its next outgoing frame.
 * The reported upper bound still includes one radio return hop. */
static void pair_measure(sj_pair_t *p,const sj_pair_header_t *h,uint32_t arrival)
{
    if (h->echo) pair_note(&p->rtt,arrival-h->echo-h->turnaround);
    if (h->painted && h->painted==p->input && h->painted!=p->returned) {
        uint32_t us=arrival-h->painted-h->paint_wait;
        p->returned=h->painted;
        pair_note(&p->remote,us);
        PAIR_LOG("p=%d input=%u peer_draw_us=%u",p->role,(unsigned)p->returned,(unsigned)us);
    }
    if (h->applied==p->input) p->confirmed=h->applied;
}

static void pair_painted(session_t *s)
{
    sj_pair_t *p=&s->pair;
    uint32_t now=(uint32_t)pair_now();
    if (s->ui.page==UI_TITLE) {
        p->drawn_at=pair_now();
        p->drawn_frame=s->ui.title.frame;
    }
    if (p->applied!=p->painted) {
        p->painted=p->applied;
        p->paint_at=now;
    }
    /* Guest waits for a snapshot that reflects the actual host decision.
     * A local pad highlight alone does not count. */
    if (p->input && p->input!=p->displayed && (p->role==1 || p->confirmed==p->input)) {
        p->displayed=p->input;
        pair_note(&p->local,now-p->input);
        PAIR_LOG("p=%d input=%u local_draw_us=%u",p->role,(unsigned)p->input,(unsigned)(now-p->input));
    }
}

static void pair_send(session_t *s)
{
    sj_pair_t *p=&s->pair;
    if (!p->role || s->ui.offline) return;
    int64_t now=pair_now();
    pair_report(s,now);
    if (!s->ui.role && p->last_send && now-p->last_send<PAIR_DISCOVER_US) return;
    sj_pair_header_t *h=&p->tx.h;
    *h=(sj_pair_header_t){
        .magic=PAIR_MAGIC,.sender=p->id,.target=p->peer,.seq=p->seq+1,.epoch=p->epoch,
        .stamp=(uint32_t)now,.echo=p->echo,.turnaround=(uint32_t)(now-p->arrival),
        .input=p->input,.applied=p->applied,.painted=p->painted,.paint_wait=(uint32_t)now-p->paint_at,
        .request=p->request,.edge=p->edge,.role=p->role,.term=p->term,.draw_age=255,
        .wipe=s->ui.title.wipe
    };
    size_t len=sizeof(*h);
    if (s->ui.page==UI_TITLE) {
        h->menu=PAIR_MENU_TITLE;
        h->title_frame=s->ui.title.frame;
        h->climber=s->ui.title.climber;
        h->gesture=p->gesture;
        if (p->claim) h->claim_age=(uint32_t)(now-p->claim)+1;
        if (p->drawn_at && now-p->drawn_at<255000) {
            h->drawn_frame=p->drawn_frame;
            h->draw_age=(now-p->drawn_at)/1000;
        }
    }
    if (p->role==1 && s->ui.role) {
        switch (s->ui.page) {
        case UI_TITLE: break;
        case UI_LOBBY: h->menu=PAIR_MENU_LOBBY; break;
        case UI_LEVELS: h->menu=PAIR_MENU_BROWSE; break;
        case UI_CONFIRM: case UI_END_CONFIRM: case UI_LAYOUT:
            h->menu=PAIR_MENU_BUSY;
            break;
        default: h->menu=PAIR_MENU_NONE; break;
        }
        h->cleared=s->cleared[2];
        if (s->ui.tap>=UI_ROOM) h->pick=s->ui.tap-UI_ROOM+1;
        p->tx.world=s->game;
        h->hash=sj_hash(&p->tx.world);
        len=sizeof(p->tx);
    } else if (p->role==2) {
        if (p->granting) {
            h->menu=PAIR_MENU_GRANT;
            h->cleared=s->cleared[2];
        }
        if (s->ui.waiting || !s->ui.role) h->epoch=0;
        if (s->ui.waiting) h->request=PAIR_WAIT;
        memcpy(h->history,p->history,sizeof(h->history));
    }
    if (sj_radio_send(&p->tx,len)) {
        p->last_send=now;
        ++p->seq;
    } else ++p->busy;
}

static void pair_input(session_t *s,unsigned keys)
{
    sj_pair_t *p=&s->pair;
    p->input=(uint32_t)pair_now();
    if (p->role==1) sj_keys(&s->game,0,keys);
    else {
        /* Repeat recent changes until superseded. This preserves a tap or
         * a post-office release even if its first datagram never arrives. */
        ++p->edge;
        p->history[p->edge%PAIR_EDGES]=keys;
        pair_send(s);
    }
}

static void pair_host_input(session_t *s,const sj_pair_header_t *h)
{
    sj_pair_t *p=&s->pair;
    if (!h->epoch || h->epoch!=p->epoch) return;
    if (h->request==PAIR_PAUSE && s->ui.page==UI_GAME && !s->game.retry) {
        pause_game(s,true);
        return;
    }
    if (h->request==PAIR_RESUME && s->ui.page==UI_PAUSE) {
        pause_game(s,false);
        return;
    }
    if (s->game.paused || s->game.won || s->game.retry) return;
    if (p->last_epoch!=p->epoch) {
        p->last_epoch=p->epoch;
        p->applied_edge=0;
    }
    if ((int32_t)(h->edge-p->applied_edge)<0) return;
    if (h->edge-p->applied_edge>PAIR_EDGES) p->applied_edge=h->edge-PAIR_EDGES;
    while (p->applied_edge!=h->edge) {
        ++p->applied_edge;
        sj_keys(&s->game,1,h->history[p->applied_edge%PAIR_EDGES]);
    }
    p->applied=h->input;
}

static void pair_guest_world(session_t *s,const sj_pair_frame_t *frame)
{
    sj_pair_t *p=&s->pair;
    const sj_pair_header_t *h=&frame->h;
    const sj_game_t *world=&frame->world;
    bool reset=!s->ui.role || s->ui.waiting || p->epoch!=h->epoch || p->granting;
    p->granting=false;
    if (reset) {
        bool same_title=s->ui.page==UI_TITLE && h->menu==PAIR_MENU_TITLE;
        if (!same_title) {
            pair_clear_title(s);
            clear_keys(s);
        }
        s->mine_practice=s->factory_practice=s->slow_practice=false;
        p->edge=p->request=0;
        p->epoch=h->epoch;
        s->ui.page=h->menu==PAIR_MENU_LOBBY ? UI_LOBBY :
                   world->won ? UI_WIN : world->paused ? UI_PAUSE : UI_GAME;
    }
    if (h->menu==PAIR_MENU_TITLE) {
        s->ui.page=UI_TITLE;
        s->ui.title.frame=h->title_frame;
        s->ui.title.climber=h->climber;
    } else if (h->menu==PAIR_MENU_BROWSE && s->ui.page!=UI_WATCH_PICK) {
        clear_keys(s);
        s->ui.page=UI_WATCH_PICK;
    } else if (h->menu!=PAIR_MENU_BROWSE && s->ui.page==UI_WATCH_PICK) {
        clear_keys(s);
        s->ui.page=UI_PAUSE;
    }
    s->ui.remote_pick=h->pick;
    s->ui.title.wipe=h->wipe;
    if (!s->game.won && world->won) sj_feedback_play(&s->feedback,SJ_FX_WIN);
    else if (!s->game.retry && world->retry) sj_feedback_play(&s->feedback,SJ_FX_RETRY);
    s->ui.host_menu=h->menu!=PAIR_MENU_NONE;
    /* Do not replay a pending resume after the host cancels a dialog. */
    if (s->ui.host_menu) p->request=0;
    s->ui.role=2;
    s->ui.waiting=false;
    s->game=*world;
    s->cleared[2]|=h->cleared;
    /* The shared state has already passed the hash check. Only local HUD,
     * controller and private mine cards use this seat. Never simulate here. */
    s->game.active=1;
    p->applied=h->input;
}

/* Freeze the simulation, including retries and the mine clock. Never turn
 * a stale held net into a deliberate key-up. Require fresh contacts. */
static void pair_freeze(session_t *s)
{
    sj_pair_t *p=&s->pair;
    ++p->stalls;
    if (s->ui.page==UI_TITLE) {
        s->ui.role=0;
        s->ui.title.wipe=0;
        p->other_claim=0;
        p->seen_gesture=p->gesture=0;
        return;
    }
    s->ui.waiting=true;
    clear_keys(s);
    if (p->role==1) {
        sj_pause(&s->game,s->game.paused);
        ++p->epoch;
    } else {
        p->request=p->edge=0;
    }
}

static void pair_receive(session_t *s,size_t len,int64_t arrival)
{
    sj_pair_t *p=&s->pair;
    const sj_pair_header_t *h=&p->rx.h;
    bool snapshot=len==sizeof(p->rx);
    if ((len!=sizeof(*h) && !snapshot) || h->magic!=PAIR_MAGIC || !h->sender ||
        h->role<1 || h->role>2 || (snapshot && h->role!=1) ||
        h->title_frame>=SJ_TITLE_TICKS || h->climber>1 || h->wipe>6) return;
    if (h->target && h->target!=p->id) return;
    if (p->peer!=h->sender) {
        if (s->ui.role && !s->ui.waiting) pair_freeze(s);
        p->peer=h->sender;
        p->received=0;
        p->last_send=0;
    }
    if (p->received && (int32_t)(h->seq-p->received)<=0) return;
    if (snapshot) {
        const sj_game_t *g=&p->rx.world;
        if (g->count!=2 || g->active!=0 || g->level<SJ_MEADOW || g->level>SJ_FREIGHT ||
            sj_hash(g)!=h->hash) {
            p->bad++;
            return;
        }
    }
    if (p->received) p->gaps+=h->seq-p->received-1;
    p->received=h->seq;
    p->arrival=arrival;
    p->echo=h->stamp;
    /* A live return path matters too. Hearing our peer while none of our
     * own packets are getting through is still a disconnection. */
    if (h->target!=p->id || !h->echo) return;
    if ((uint32_t)arrival-h->echo>PAIR_TIMEOUT_US) {
        if (s->ui.role && !s->ui.waiting) pair_freeze(s);
        return;
    }
    /* Only a live peer can change authority. A rebooting node starts at
     * term zero. Two independent solo owners resolve equal terms by index. */
    if (h->term>p->term || (h->term==p->term && h->role==p->role && p->node==2)) {
        pair_new_term(s,h->term,3-h->role);
        if (h->menu==PAIR_MENU_GRANT && p->role==1) {
            s->ui.role=1;
            s->cleared[2]|=h->cleared;
            p->epoch=h->epoch;
            pair_end_round(s);
            s->ui.title.wipe=h->wipe;
        }
    }
    if (h->term<p->term || h->role==p->role) return;
    if (p->role==2 && !snapshot) return;
    p->healthy=arrival;
    ++p->frames;
    pair_measure(p,h,(uint32_t)arrival);
    if (s->ui.page==UI_TITLE && h->menu==PAIR_MENU_TITLE)
        pair_title_metrics(p,h,arrival);
    if (p->role==2) {
        pair_guest_world(s,&p->rx);
    } else {
        if (!s->ui.role) {
            if (s->ui.page!=UI_TITLE) clear_keys(s);
            s->ui.role=1;
            s->game.active=0;
            if (s->ui.page==UI_TITLE) {
                ++p->epoch;
            } else if (s->ui.page==UI_FIRST_PICK || s->ui.first_pick) {
                pair_end_round(s);
            } else if (s->game.count!=2 || s->mine_practice || s->factory_practice) {
                s->mine_practice=s->factory_practice=false;
                start(s,2,s->game.level);
            } else {
                pause_game(s,s->game.paused);
            }
        }
        if (s->ui.page==UI_TITLE) {
            pair_title_input(s,h,arrival);
            return;
        }
        if (h->request==PAIR_WAIT) {
            if (!s->ui.waiting) pair_freeze(s);
            return;
        }
        s->ui.waiting=false;
        pair_host_input(s,h);
    }
}

static bool pair_poll(session_t *s)
{
    sj_pair_t *p=&s->pair;
    if (!p->role) return true;
    if (s->ui.role==2 && s->ui.page==UI_TITLE) title_tick(&s->ui.title);
    int64_t arrival=0;
    for (int i=0;i<SJ_RADIO_RX_SLOTS;i++) {
        size_t len=sj_radio_recv(&p->rx,sizeof(p->rx),&arrival);
        if (!len) break;
        if (!s->ui.offline && pair_now()-arrival<PAIR_TIMEOUT_US)
            pair_receive(s,len,arrival);
    }
    if (s->ui.role && !s->ui.waiting && pair_now()-p->healthy>PAIR_TIMEOUT_US)
        pair_freeze(s);
    /* Even when a solo practice stops its clock to teach a jump, continue
     * exchanging discovery headers with a newly powered-up partner. */
    if (!s->ui.role) pair_send(s);
    if (s->ui.role==2 || s->ui.waiting) {
        pair_send(s);
        return false;
    }
    return true;
}
