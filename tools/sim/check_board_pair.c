// SPDX-License-Identifier: Apache-2.0
/* Two independent Board sessions. Use the actual pointer, update, packet,
 * menu and painting paths. Only the HW radio, timers and LCD are replaced. */
#include <assert.h>
#include <string.h>
#include "../../components/app_game_runtime/app_game_runtime.c"

enum { HOST, GUEST, NODES, QUEUE=SJ_RADIO_RX_SLOTS, FRAME_US=16667, GUEST_OFFSET_US=3000 };
typedef struct {
    uint8_t bytes[SJ_RADIO_MTU];
    size_t n;
    int64_t at;
} packet_t;

typedef struct {
    session_t session;
    packet_t queue[QUEUE];
    unsigned head, size, drop;
    uint32_t boot;
} node_t;
static node_t nodes[NODES];
static unsigned current;
static int64_t now=1000000;
static bool offline, save_frames;
static uint16_t lcd[SJ_SIZE*SJ_SIZE];
static uint32_t noise, simulated_drops;

static unsigned jitter(void)
{
    noise=noise*1664525u+1013904223u;
    return noise>>8;
}

void InitWindow(int w,int h,const char *title) { (void)w; (void)h; (void)title; }
void SetTargetFPS(int hz) { (void)hz; }
void BeginDrawing(void) {}
void EndDrawing(void) {}
bool raylib_lite_raylib_frame_available(void) { return true; }
uint16_t *raylib_lite_raylib_get_framebuffer(int *w,int *h,size_t *stride)
{
    *w=*h=*stride=SJ_SIZE;
    return lcd;
}

bool sj_radio_start(void) { return true; }
void sj_radio_stop(void) {}
int sj_radio_role(void) { return (int)current+1; }
uint32_t sj_sim_id(void) { return nodes[current].boot; }
int64_t sj_sim_us(void)
{
    /* The clocks have unrelated origins. */
    return now + (current==GUEST ? 90000000 : 0);
}

static packet_t *enqueue(unsigned i)
{
    node_t *to=&nodes[i];
    assert(to->size<QUEUE);
    return &to->queue[(to->head+to->size++)%QUEUE];
}

bool sj_radio_send(const void *data,size_t length)
{
    assert(length && length<=SJ_RADIO_MTU);
    if (offline) return true;
    node_t *from=&nodes[current];
    if (from->drop) {
        --from->drop;
        return true;
    }
    /* Reproducible stress mode with variable transit time and 1 in 8
     * datagrams discarded on average. The regular timing test is exact. */
    if (noise && !(jitter()%8)) {
        ++simulated_drops;
        return true;
    }
    packet_t *p=enqueue(1-current);
    memcpy(p->bytes,data,length);
    p->n=length;
    p->at=now+500+(noise?jitter()%14000:0);
    return true;
}

size_t sj_radio_recv(void *data,size_t capacity,int64_t *arrival_us)
{
    node_t *me=&nodes[current];
    packet_t *p=&me->queue[me->head];
    if (!me->size || p->at>now) return 0;
    me->head=(me->head+1)%QUEUE;
    --me->size;
    assert(p->n<=capacity);
    memcpy(data,p->bytes,p->n);
    if (arrival_us) *arrival_us=sj_sim_us()-(now-p->at);
    return p->n;
}

static void boot(unsigned i)
{
    current=i;
    node_t *n=&nodes[i];
    n->boot+=100+i;
    n->head=n->size=n->drop=0;
    session_t *s=&n->session;
    memset(s,0,sizeof *s);
    start(s,SJ_MIN,SJ_MEADOW);
    s->ui.enabled=true;
    pair_init(s);
}

static void frames(unsigned count)
{
    while (count--) {
        current=HOST;
        update(&nodes[HOST].session);
        now+=GUEST_OFFSET_US;
        current=GUEST;
        update(&nodes[GUEST].session);
        now+=FRAME_US-GUEST_OFFSET_US;
    }
}

static void finger(unsigned i,unsigned track,int x,int y,bool down)
{
    current=i;
    raylib_lite_game_input_v1_t ev={
        .type=RAYLIB_LITE_GAME_INPUT_POINTER,.track_id=(int)track,.x=x,.y=y,.pressed=down,
    };
    input(&nodes[i].session,&ev);
}

static void tap(unsigned i,int x,int y)
{
    finger(i,8,x,y,true);
    finger(i,8,x,y,false);
}

static void shot(const char *label)
{
    for (unsigned i=0;i<NODES;++i) {
        current=i;
        assert(render(&nodes[i].session)==0);
        if (!save_frames) continue;
        char path[80];
        snprintf(path,sizeof path,"%s-%u.rgb",label,i+1);
        FILE *file=fopen(path,"wb");
        assert(file);
        for (unsigned k=0;k<SJ_SIZE*SJ_SIZE;++k) {
            uint16_t v=lcd[k];
            fputc((v>>11)*255/31,file);
            fputc(((v>>5)&63)*255/63,file);
            fputc((v&31)*255/31,file);
        }
        assert(!ferror(file));
        assert(!fclose(file));
    }
}

static session_t *const host=&nodes[HOST].session;
static session_t *const guest=&nodes[GUEST].session;

static void owner_synced(unsigned who)
{
    session_t *owner=&nodes[who].session,*peer=&nodes[1-who].session;
    assert(owner->ui.role==1 && peer->ui.role==2);
    assert(owner->pair.role==1 && peer->pair.role==2 && owner->pair.term==peer->pair.term);
    assert(!owner->ui.waiting && !peer->ui.waiting);
    assert(owner->game.active==0 && peer->game.active==1);
    assert(owner->game.count==SJ_MIN && peer->game.count==SJ_MIN);
    sj_game_t mirror=peer->game;
    mirror.active=HOST;
    if (who==HOST || owner->game.paused)
        assert(sj_hash(&owner->game)==sj_hash(&mirror));
    else assert(owner->game.tick==mirror.tick+1 && owner->game.level==mirror.level);
    assert(owner->game.paused==mirror.paused && owner->game.won==mirror.won);
}

static void synced(void) { owner_synced(HOST); }

static void shared_page(unsigned page)
{
    assert(host->ui.page==page && guest->ui.page==page);
}

static void play_from_home(void)
{
    shared_page(UI_TITLE);
    tap(HOST,240,415);
    frames(18);
    shared_page(UI_LOBBY);
    synced();
    tap(HOST,84,136);
    frames(6);
    shared_page(UI_GAME);
    synced();
}

static void title_checks(void)
{
    shared_page(UI_TITLE);
    assert(!host->game.tick && !guest->game.tick);
    shot("title");
    frames(211);
    nodes[GUEST].drop=2;
    tap(GUEST,164,309);
    frames(78);
    assert(!host->ui.title.climber && !guest->ui.title.climber);
    assert(host->ui.title.frame==guest->ui.title.frame);
    shot("blue-rider");
    for (int i=0;i<SJ_TITLE_TICKS;i++) {
        frames(1);
        assert(host->ui.title.frame==guest->ui.title.frame);
        if (host->ui.title.frame==134) shot("title-bell");
    }
    assert(!host->game.tick && !guest->game.tick);
    /* Node 2 taps first, losing both its first requests and the first
     * grant. The two clocks have different origins. */
    nodes[GUEST].drop=2;
    tap(GUEST,240,415);
    frames(1);
    tap(HOST,240,415);
    nodes[HOST].drop=3;
    frames(16);
    owner_synced(GUEST);
    shared_page(UI_LOBBY);
    shot("reverse-picker");
    tap(HOST,84,136);
    frames(6);
    shared_page(UI_LOBBY);
    finger(GUEST,3,396,136,true);
    frames(4);
    assert(host->ui.remote_pick==SJ_MILL);
    shot("reverse-press");
    finger(GUEST,3,396,136,false);
    frames(8);
    owner_synced(GUEST);
    assert(guest->game.level==SJ_MILL && host->game.level==SJ_MILL);
    finger(HOST,0,418,430,true);
    finger(GUEST,0,52,50,true);
    frames(6);
    assert(guest->game.players[1].keys==SJ_RIGHT && guest->game.players[0].keys==SJ_JUMP);
    finger(HOST,0,418,430,false);
    finger(GUEST,0,52,50,false);
    tap(HOST,330,430);
    frames(6);
    owner_synced(GUEST);
    shared_page(UI_PAUSE);
    tap(GUEST,240,300);
    frames(4);
    assert(host->ui.page==UI_WATCH_PICK && guest->ui.page==UI_LEVELS);
    tap(GUEST,55,53);
    frames(4);
    shared_page(UI_PAUSE);
    tap(GUEST,229,403);
    tap(GUEST,240,300);
    frames(8);
    owner_synced(GUEST);
    shared_page(UI_LOBBY);
    boot(HOST);
    frames(SJ_HZ);
    owner_synced(GUEST);
    shared_page(UI_LOBBY);
    tap(GUEST,70,49);
    frames(6);
    shared_page(UI_TITLE);
    tap(GUEST,240,415);
    tap(HOST,240,415);
    frames(15);
    shared_page(UI_LOBBY);
    synced();
    tap(HOST,70,49);
    frames(8);
    shared_page(UI_TITLE);
    tap(HOST,240,415);
    frames(1);
    tap(GUEST,240,415);
    frames(3);
    shot("start-wipe");
    frames(14);
    shared_page(UI_LOBBY);
    synced();
    tap(HOST,70,49);
    frames(5);
    shared_page(UI_TITLE);
    printf("PASS title loop, remote hat tap, launch race, grant loss, reverse controls, rejoin, tie and re-election (%zu bytes)\n",
           sizeof(sj_pair_frame_t));
}

static void late_join(void)
{
    for (unsigned i=0;i<NODES;i++) {
        offline=true;
        boot(HOST);
        boot(GUEST);
        frames(SJ_HZ);
        tap(i,240,415);
        frames(40);
        assert(nodes[i].session.ui.page==UI_FIRST_PICK);
        offline=false;
        frames(SJ_HZ);
        shared_page(UI_LOBBY);
        owner_synced(i);
        tap(i,70,49);
        frames(8);
        shared_page(UI_TITLE);
        offline=true;
        frames(25);
        shared_page(UI_TITLE);
        assert(!host->ui.role && !guest->ui.role);
        offline=false;
        frames(SJ_HZ);
        shared_page(UI_TITLE);
        owner_synced(i);
        tap(1-i,240,415);
        frames(24);
        owner_synced(1-i);
        shared_page(UI_LOBBY);
        boot(1-i);
        frames(SJ_HZ);
        shared_page(UI_TITLE);
        owner_synced(1-i);
    }
    puts("PASS solo launch on either radio, late join, title timeout and owner reboot");
}

static void choose(unsigned level)
{
    int tile=(int)level-1;
    tap(HOST,330,430);
    frames(4);
    assert(host->ui.page==UI_PAUSE && guest->ui.page==UI_PAUSE);
    tap(HOST,240,300);
    frames(4);
    assert(host->ui.page==UI_LEVELS && guest->ui.host_menu);
    tap(GUEST,328,403);
    frames(4);
    assert(host->game.paused && host->ui.page==UI_LEVELS);
    tap(HOST,84+tile%4*104,136+tile/4*86);
    frames(6);
    synced();
    assert(host->game.level==level && host->ui.page==UI_GAME && guest->ui.page==UI_GAME);
    assert(!host->mine_practice && !host->factory_practice);
}

/* The synthetic clock has a 90 s inter-board offset. Simulate a half-
 * millisecond flight each way and a known drawing schedule. Check that
 * turnaround time isn't included, and a guest pad flash isn't counted. */
static void timing(void)
{
    assert(host->pair.rtt.count && host->pair.rtt.peak==1000);
    assert(guest->pair.rtt.count && guest->pair.rtt.peak==1000);
    finger(GUEST,0,52,50,true);
    assert(render(guest)==0 && !guest->pair.local.count);
    now+=1000;
    current=HOST;
    update(host);
    now+=2000;
    assert(render(host)==0);
    now+=4000;
    current=GUEST;
    update(guest);
    assert(render(guest)==0 && guest->pair.local.count==1);
    assert(guest->pair.local.total==7000);
    frames(4);
    assert(guest->pair.remote.count==1 && guest->pair.remote.total==3500);
    finger(GUEST,0,52,50,false);
    frames(SJ_HZ);
    synced();
}

/* One busy board resumes with more than eight radio callbacks queued.
 * Both ends must recover before the watchdog, including a short tap. */
static void burst(void)
{
    unsigned stalls=host->pair.stalls+guest->pair.stalls;
    for (int i=0;i<10;i++) {
        current=GUEST;
        if (i==8) tap(GUEST,52,50);
        update(guest);
        now+=FRAME_US;
    }
    assert(nodes[HOST].size>=10);
    frames(3);
    synced();
    assert(host->game.players[GUEST].contact==SJ_AIR);
    assert(!host->game.players[GUEST].keys);
    frames(SJ_HZ);
    for (int i=0;i<10;i++) {
        current=HOST;
        update(host);
        now+=FRAME_US;
    }
    assert(nodes[GUEST].size>=10);
    frames(3);
    synced();
    assert(stalls==host->pair.stalls+guest->pair.stalls);
}

static void controls(void)
{
    /* No switching other people's seats. A jump and a direction can be
     * held independently, even after a packet in each direction is lost. */
    tap(HOST,149,430);
    tap(GUEST,149,430);
    nodes[GUEST].drop=nodes[HOST].drop=1;
    finger(HOST,0,418,430,true);
    finger(GUEST,0,418,430,true);
    finger(GUEST,1,52,50,true);
    frames(5);
    synced();
    assert(host->game.players[HOST].keys==SJ_RIGHT);
    assert(host->game.players[GUEST].keys==(SJ_RIGHT|SJ_JUMP));
    assert(host->game.players[GUEST].contact==SJ_AIR);
    shot("run-jump");
    /* Save an old held packet. Receiving it after a newer release must
     * neither relatch the direction nor trigger a second takeoff. */
    node_t *receiver=&nodes[HOST];
    assert(receiver->size);
    packet_t old=receiver->queue[receiver->head];
    finger(GUEST,1,52,50,false);
    finger(HOST,0,418,430,false);
    finger(GUEST,0,418,430,false);
    frames(6);
    *enqueue(HOST)=old;
    frames(1);
    synced();
    assert(!host->game.players[HOST].keys && !host->game.players[GUEST].keys);
    frames(52);
    assert(host->game.players[GUEST].contact!=SJ_AIR);
    /* A complete tap between two sends must survive loss and release. */
    nodes[GUEST].drop=2;
    tap(GUEST,428,50);
    frames(6);
    synced();
    assert(host->game.players[GUEST].contact==SJ_AIR);
    assert(!host->game.players[GUEST].keys);
    frames(52);
    nodes[GUEST].drop=1;
    tap(GUEST,330,430);
    frames(6);
    synced();
    assert(host->game.paused && guest->ui.page==UI_PAUSE);
    shot("pause");
    uint32_t paused_tick=host->game.tick;
    tap(GUEST,122,403);
    tap(GUEST,240,300);
    frames(10);
    assert(host->game.tick==paused_tick && guest->ui.page==UI_PAUSE);
    tap(GUEST,328,403);
    frames(6);
    synced();
    assert(!host->game.paused && host->game.tick>paused_tick);
}

static void retry(void)
{
    choose(SJ_MEADOW);
    finger(HOST,0,418,430,true);
    finger(GUEST,0,418,430,true);
    for (int k=0;k<130 && !host->game.retry;++k) frames(1);
    assert(host->game.retry);
    frames(4);
    synced();
    shot("retry");
    frames(SJ_RETRY+10);
    synced();
    assert(!host->game.retry);
    for (unsigned i=0;i<NODES;++i) {
        assert(!host->game.players[i].keys);
        finger(i,0,418,430,false);
    }
}

static void nets(bool open)
{
    finger(HOST,0,52,230,open);
    finger(GUEST,0,428,230,open);
    frames(SJ_NET_TICKS+5);
    if (open) assert(host->game.mail.armed==3);
}

static void mail(void)
{
    choose(SJ_FIRST_MAIL);
    nets(true);
    offline=true;
    frames(35);
    assert(host->ui.waiting && guest->ui.waiting);
    uint32_t tick=host->game.tick;
    shot("waiting");
    nets(false);
    assert(host->game.tick==tick);
    offline=false;
    frames(SJ_HZ);
    synced();
    if (host->game.paused) {
        tap(HOST,328,403);
        frames(6);
    }
    /* Losing a signal while holding a net isn't a deliberate release. */
    assert(!host->game.paused && !host->game.mail.armed);
    assert(host->game.mail.pos[0]==1 && !host->game.mail.flight[0]);
    nets(true);
    finger(HOST,0,52,50,false);
    frames(SJ_FLIGHT+4);
    synced();
    assert(host->game.mail.pos[0]==2);
    nodes[GUEST].drop=2;
    finger(GUEST,0,428,50,false);
    frames(SJ_FLIGHT+SJ_CHARGE+10);
    synced();
    assert(host->game.won && guest->ui.page==UI_WIN);
    shot("won");
    tap(GUEST,340,424);
    frames(6);
    assert(host->game.won && guest->ui.page==UI_WIN);
    tap(HOST,340,424);
    frames(6);
    synced();
    assert(host->game.level==SJ_MAIL_LINE && guest->ui.page==UI_GAME);
}

static void in_lobby(void)
{
    synced();
    assert(host->ui.page==UI_LOBBY && guest->ui.page==UI_LOBBY);
    assert(host->game.paused && !host->game.tick && !host->game.won);
    unsigned mark=1u<<(SJ_FIRST_MAIL-1);
    assert((host->cleared[2]&mark) && (guest->cleared[2]&mark));
}

static void end_round(void)
{
    choose(SJ_MILL);
    finger(GUEST,0,418,430,true);
    frames(8);
    tap(HOST,330,430);
    frames(4);
    uint32_t paused=host->game.tick;
    assert(paused && host->game.paused);
    tap(GUEST,200,403);
    frames(3);
    assert(guest->ui.page==UI_PAUSE && host->game.paused);
    tap(HOST,229,403);
    frames(4);
    assert(host->ui.page==UI_END_CONFIRM && guest->ui.host_menu);
    shot("end-confirm");
    tap(GUEST,328,403);
    frames(4);
    assert(host->ui.page==UI_END_CONFIRM && host->game.tick==paused);
    tap(HOST,328,403);
    frames(4);
    assert(host->ui.page==UI_PAUSE && !guest->ui.host_menu && host->game.tick==paused);
    tap(HOST,229,403);
    tap(HOST,55,53);
    assert(host->ui.page==UI_PAUSE && host->game.tick==paused);
    tap(HOST,170,403);
    tap(HOST,170,403);
    assert(host->ui.page==UI_PAUSE && host->game.tick==paused);
    /* A resume already on the wire, or a finger on a guest submenu, must
     * not escape the lobby when the first host snapshots disappear. */
    tap(GUEST,328,403);
    frames(1);
    tap(HOST,229,403);
    nodes[HOST].drop=3;
    tap(HOST,240,300);
    frames(8);
    in_lobby();
    shot("lobby");
    tap(GUEST,55,53);
    tap(GUEST,188,136);
    tap(GUEST,328,403);
    frames(SJ_HZ);
    in_lobby();
    tap(HOST,396,136);
    frames(5);
    synced();
    assert(host->game.level==SJ_MILL && host->game.tick<paused);
    assert(!host->game.players[GUEST].keys && !host->game.paused);
    finger(GUEST,0,418,430,false);

    for (unsigned level=SJ_MEADOW;level<=SJ_FREIGHT;level++) {
        tap(HOST,330,430);
        frames(4);
        tap(GUEST,376,300);
        assert(guest->ui.page==UI_LAYOUT);
        tap(HOST,229,403);
        tap(HOST,240,300);
        frames(4);
        in_lobby();
        if (level==SJ_FIRST_RIDE) {
            offline=true;
            frames(30);
            assert(host->ui.waiting && guest->ui.waiting);
            offline=false;
            frames(SJ_HZ);
            in_lobby();
            boot(GUEST);
            frames(SJ_HZ);
            in_lobby();
        }
        int k=(int)level-1;
        tap(HOST,84+k%4*104,136+k/4*86);
        frames(5);
        synced();
        assert(host->game.level==level && !host->game.paused);
        assert(host->ui.page==UI_GAME && guest->ui.page==UI_GAME);
    }
    /* A completed room can go straight to the same picker. Leaving it for
     * solo play must not revive the result or an old checkpoint. */
    choose(SJ_FIRST_MAIL);
    nets(true);
    finger(HOST,0,52,50,false);
    frames(SJ_FLIGHT+4);
    finger(GUEST,0,428,50,false);
    frames(SJ_FLIGHT+SJ_CHARGE+10);
    assert(host->game.won && guest->ui.page==UI_WIN);
    tap(HOST,105,424);
    frames(6);
    in_lobby();
    tap(GUEST,403,48);
    frames(30);
    assert(guest->ui.offline && guest->ui.page==UI_LEVELS && host->ui.waiting);
    tap(GUEST,55,53);
    tap(GUEST,376,300);
    tap(GUEST,240,402);
    frames(SJ_HZ);
    in_lobby();
    tap(HOST,84,136);
    frames(6);
    synced();
    assert(host->game.level==SJ_MEADOW && !host->game.paused);
    puts("PASS host-only end, cancel, delayed resume, shared lobby, reconnect, marks and 16 fresh starts");
}

static void reconnect(void)
{
    choose(SJ_FIRST_MAIL);
    for (unsigned i=HOST;i<NODES;i++) {
        nets(true);
        nodes[i].drop=40;
        frames(22);
        assert(host->ui.waiting && guest->ui.waiting);
        nets(false);
        nodes[i].drop=0;
        frames(30);
        synced();
        assert(!host->game.mail.armed && host->game.mail.pos[0]==1);
        assert(!host->game.mail.flight[0]);
    }
    boot(GUEST);
    frames(SJ_HZ);
    synced();
    assert(guest->game.level==SJ_FIRST_MAIL);
    tap(GUEST,330,430);
    frames(6);
    tap(GUEST,104,300);
    frames(30);
    assert(host->ui.waiting && guest->ui.offline);
    tap(GUEST,376,300);
    shot("solo-layout");
    tap(GUEST,240,402);
    frames(SJ_HZ);
    synced();
    boot(HOST);
    frames(SJ_HZ);
    synced();
    assert(guest->game.level==SJ_MEADOW);
    play_from_home();
}

static void stress(void)
{
    choose(SJ_MEADOW);
    /* Independent schedules, bounded jitter and two 32-bit timer wraps at
     * different instants. Dropping both the press and the release must not
     * lose a jump or turn it into two jumps. */
    now=((int64_t)1<<32)-100000000;
    frames(40);
    synced();
    unsigned stalls=host->pair.stalls+guest->pair.stalls;
    unsigned jumps=0;
    int64_t next[2]={now,now+3700}, first=now+100000, button=first;
    const int64_t finish=first+80*1500000;
    noise=713;
    while (now<finish) {
        current=next[0]<next[1]?HOST:GUEST;
        now=next[current];
        if (current==GUEST && now>=button && button<finish) {
            tap(GUEST,428,50);
            button+=1500000;
        }
        const sj_player_t *p=&host->game.players[GUEST];
        bool grounded=p->contact!=SJ_AIR;
        update(&nodes[current].session);
        if (current==HOST && grounded && p->contact==SJ_AIR) ++jumps;
        next[current]+=14000+jitter()%6000;
    }
    noise=0;
    frames(10);
    synced();
    assert(simulated_drops && jumps==80 && !host->game.players[GUEST].keys);
    assert(stalls==host->pair.stalls+guest->pair.stalls);
    assert(!guest->pair.bad);
    printf("PASS simulated jitter, %u dropped packets, %u short jumps, no stuck key or extra jump\n",
           (unsigned)simulated_drops,jumps);
}

int main(int argc,char **argv)
{
    save_frames=argc==2 && !strcmp(argv[1],"--frames");
    boot(HOST);
    boot(GUEST);
    frames(SJ_HZ);
    synced();
    title_checks();
    play_from_home();
    timing();
    burst();
    controls();
    retry();
    mail();
    end_round();
    reconnect();
    for (unsigned level=SJ_MEADOW;level<=SJ_FREIGHT;++level) {
        choose(level);
        char label[24];
        snprintf(label,sizeof label,"level-%u-%u",1+(level-1)/4,1+(level-1)%4);
        shot(label);
    }
    stress();
    late_join();
    puts("PASS two board sessions, 16 rooms, synthetic timing, bursts, loss, stale input, jumps, "
         "pause, retry, one-way loss, peer reboot, solo rejoin, catch, win and next");
}
