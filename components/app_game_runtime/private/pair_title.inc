// SPDX-License-Identifier: Apache-2.0
/* At the title one console drives the clock. Its only other privilege is
 * settling the two launches. A new term transfers the actual world simulation,
 * seat one and all menu authority together. A grant repeats until a snapshot
 * from the new owner arrives. No shared real-time clock is required. */
static void pair_send(session_t *s);

static void pair_clear_title(session_t *s)
{
    sj_pair_t *p=&s->pair;
    p->claim=p->other_claim=p->drawn_at=0;
    p->gesture=p->seen_gesture=0;
    s->ui.title.starting=false;
    s->ui.title.wipe=0;
}

static void pair_home(session_t *s)
{
    pair_clear_title(s);
    title_open(s);
    sj_feedback_play(&s->feedback,SJ_FX_TAP);
}

static bool pair_title_press(session_t *s,int key)
{
    sj_pair_t *p=&s->pair;
    if (!p->node || s->ui.offline) return false;
    if (key==UI_BEGIN) {
        if (!p->claim) p->claim=pair_now();
        s->ui.title.starting=true;
    } else if (s->ui.role==2) {
        p->gesture=(uint16_t)(((p->gesture+2)&0xfffeu)|(key==UI_HAT_ORANGE));
        if (!p->gesture) p->gesture=2;
    } else title_jump(&s->ui.title,key==UI_HAT_ORANGE);
    if (s->ui.role==2) pair_send(s);
    return true;
}

static void pair_title_input(session_t *s,const sj_pair_header_t *h,int64_t arrival)
{
    sj_pair_t *p=&s->pair;
    if (h->epoch!=p->epoch || h->menu!=PAIR_MENU_TITLE) return;
    if (h->gesture && h->gesture!=p->seen_gesture) {
        p->seen_gesture=h->gesture;
        title_jump(&s->ui.title,h->gesture&1);
        sj_feedback_play(&s->feedback,SJ_FX_JUMP);
    }
    if (h->claim_age && !p->other_claim) {
        /* The original touch age survives packet loss. Subtract a measured
         * one-way flight estimate, never compare raw times across devices. */
        uint32_t flight=p->rtt.count?p->rtt.total/p->rtt.count/2:0;
        p->other_claim=arrival-(h->claim_age-1)-flight;
    }
}

static void pair_new_term(session_t *s,uint32_t term,int role)
{
    sj_pair_t *p=&s->pair;
    p->term=term;
    p->role=role;
    p->request=p->edge=p->applied_edge=p->last_epoch=0;
    p->input=p->applied=p->painted=p->confirmed=0;
    p->granting=false;
    s->ui.role=0;
    s->ui.host_menu=s->ui.waiting=false;
    pair_clear_title(s);
    clear_keys(s);
}

static void pair_title_tick(session_t *s)
{
    sj_pair_t *p=&s->pair;
    if (!p->node || s->ui.offline) return;
    int64_t now=pair_now();
    if (!s->ui.role) {
        /* A lone board can pick a team and play. If the partner powers up
         * later, keep the first board as owner, regardless of radio index. */
        if (p->claim && now-p->claim>=PAIR_SOLO_US) {
            pair_new_term(s,p->term+1,1);
            s->ui.page=UI_FIRST_PICK;
            s->ui.title.wipe=6;
        }
        return;
    }
    int64_t first=p->claim;
    if (p->other_claim && (!first || p->other_claim<first)) first=p->other_claim;
    if (first && now-first<PAIR_DECIDE_US)
        s->ui.title.wipe=1+(now-first)*5/PAIR_DECIDE_US;
    if (first && now-first>=PAIR_DECIDE_US) {
        bool remote=!p->claim;
        if (p->other_claim && p->claim) {
            int64_t delta=p->other_claim-p->claim;
            remote=delta < -PAIR_TIE_US || (delta<=PAIR_TIE_US && p->node==2);
        }
        pair_new_term(s,p->term+1,remote?2:1);
        s->ui.role=p->role;
        pair_end_round(s);
        s->ui.title.wipe=6;
        if (remote) {
            p->granting=true;
            s->game.active=1;
        }
        PAIR_LOG("launch term=%u node=%d host=%d",(unsigned)p->term,p->node,remote?3-p->node:p->node);
    }
    pair_send(s);
}

static void pair_title_metrics(sj_pair_t *p,const sj_pair_header_t *h,int64_t arrival)
{
    /* Compare the two most recently submitted poses, correcting for their
     * different ages. A tap restarting the jump can cross the sample. */
    if (!p->drawn_at || h->draw_age==255 || h->drawn_frame>=SJ_TITLE_TICKS) return;
    int64_t dt=arrival-p->drawn_at;
    if (dt<0 || dt>150000) return;
    int local=p->drawn_frame+(int)((dt*SJ_HZ+500000)/1000000);
    int peer=h->drawn_frame+(h->draw_age*SJ_HZ+500)/1000;
    int diff=local-peer;
    if (diff<0) diff=-diff;
    if (diff>SJ_TITLE_TICKS/2) diff=SJ_TITLE_TICKS-diff;
    if (diff<0) diff=-diff;
    p->comparisons++;
    p->skew_total+=diff;
    if ((unsigned)diff>p->skew_peak) p->skew_peak=diff;
}
