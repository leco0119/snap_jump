// SPDX-License-Identifier: Apache-2.0
/* Native console layer. Draw after the world, before the Engine presents it. */
#include "pocket.h"
#include "touch.h"
#include "ui_bits.inc"

#define UI_RGB(v) ((((v)>>8)&0xf800) | (((v)>>5)&0x07e0) | (((v)>>3)&31))
enum {
    UI_PAPER=PO_PAPER, UI_INK=PO_INK, UI_GOLD=PO_GOLD, UI_MINT=PO_MINT,
    UI_RED=UI_RGB(0xff9277), UI_WHITE=UI_RGB(0xfffdf6), UI_BLUE=UI_RGB(0xaae1ff),
    UI_DIM=UI_RGB(0x455674), UI_LILAC=UI_RGB(0xddc9ff), UI_LINE=UI_RGB(0xdad5c2),
    UI_MILK=UI_RGB(0xf2ebd9)
};
#undef UI_RGB

/* The packed font covers the BMP subset used by this game's prompts. */
static unsigned ui_code(const char **str)
{
    const unsigned char *p=(const unsigned char *)*str;
    unsigned id=*p++;
    if (id>=0xe0) {
        id=((id&15)<<12)|((p[0]&63)<<6)|(p[1]&63);
        p+=2;
    } else if (id>=0xc0) id=((id&31)<<6)|(*p++&63);
    *str=(const char *)p;
    return id;
}

static void ui_glyph(canvas_t c,unsigned id,int x,int y,uint16_t color)
{
    unsigned lo=0,hi=sizeof ui_chars/sizeof ui_chars[0];
    while (lo<hi) {
        unsigned mid=(lo+hi)/2;
        if (ui_chars[mid]<id) lo=mid+1;
        else if (ui_chars[mid]>id) hi=mid;
        else {
            const uint8_t *p=ui_bits[mid];
            for (int j=-14;j<14;++j) {
                for (int i=-14;i<14;i+=4) {
                    unsigned bits=*p++;
                    for (int k=0;bits;k++,bits>>=2) {
                        int px=x+i+k, py=y+j;
                        unsigned a=bits&3;
                        if (!a || (unsigned)px>=SJ_SIZE || (unsigned)py>=SJ_SIZE) continue;
                        uint16_t *dst=c.data+py*c.pitch+px;
                        *dst=a==3 ? color : blend(color,*dst,5*a);
                    }
                }
            }
            return;
        }
    }
}

static int ui_width(unsigned ch)
{
    return ch<128 ? 17 : 29;
}

static void ui_label(canvas_t c,int x,int y,const char *line,uint16_t color)
{
    while (*line) {
        const char *p=line;
        int w=0;
        while (*p && *p!='\n') w+=ui_width(ui_code(&p));
        int left=x-w/2;
        while (line<p) {
            unsigned ch=ui_code(&line);
            ui_glyph(c,ch,left+ui_width(ch)/2,y,color);
            left+=ui_width(ch);
        }
        if (*line) line++;
        y+=37;
    }
}

static void ui_arrow(canvas_t c,int x,int y,int dir,uint16_t color)
{
    if (dir) {
        mail_line(c,x-dir*13,y,x+dir*13,y,3,color);
        for (int k=-1;k<=1;k+=2) mail_line(c,x+dir*13,y,x+dir*2,y+11*k,3,color);
    } else {
        mail_line(c,x,y-13,x,y+13,3,color);
        for (int k=-1;k<=1;k+=2) mail_line(c,x,y-13,x+11*k,y-2,3,color);
    }
}

static void ui_bars(canvas_t c,int x,int y,uint16_t color)
{
    for (int i=-1;i<=1;i+=2) mail_round(c,x+i*7-4,y-12,8,24,2,color);
}

/* Each sign is smaller than its touch area. Keep switch and pause recessed. */
static void ui_key(canvas_t c,int x,int y,int w,int h,bool down,uint16_t key)
{
    int left=x-w/2,top=y-h/2;
    if (down) {
        mail_round(c,left,top,w,h,12,UI_INK);
        mail_round(c,left+3,top+3,w-6,h-6,9,key);
        return;
    }
    for (int j=0;j<h;j++) {
        int dy=12-(j<h/2?j:h-1-j);
        for (int i=0;i<w;i++) {
            int dx=12-(i<w/2?i:w-1-i);
            int d=(dx>0?dx*dx:0)+(dy>0?dy*dy:0);
            if (d>144) continue;
            uint16_t *pixel=c.data+(top+j)*c.pitch+left+i;
            *pixel=blend(d>81?key:UI_INK,*pixel,12);
        }
    }
}

static void ui_controls(canvas_t c,const sj_game_t *g,const sj_overlay_t *o)
{
    const sj_pocket_t *u=o->ui;
    bool sorter=g->level==SJ_SWITCH;
    int y=sorter ? 450 : 430;
    for (int side=0;side<2;side++) {
        int x=side?SJ_SIZE-SJ_JUMP_INSET:SJ_JUMP_INSET;
        bool on=(o->held&SJ_JUMP) && (!o->jump_sides || (o->jump_sides&(1u<<side)));
        bool cue=o->cue && !(o->held&SJ_JUMP);
        if (cue) mail_round(c,x-40,SJ_JUMP_Y-33,80,66,16,UI_PAPER);
        ui_key(c,x,SJ_JUMP_Y,68,54,on||cue,on?mail_coats[g->active]:cue?UI_GOLD:UI_PAPER);
        ui_arrow(c,x,SJ_JUMP_Y,0,on||cue?UI_INK:UI_PAPER);
        if (g->level==SJ_FIRST_RIDE) continue;
        int dir=side?1:-1;
        x=240+178*dir;
        on=(o->held&(side?SJ_RIGHT:SJ_LEFT))!=0;
        ui_key(c,x,y,sorter?56:62,sorter?32:46,on,on?UI_GOLD:UI_PAPER);
        uint16_t ink=on?UI_INK:UI_PAPER;
        if (sorter) {
            mail_line(c,x-dir*10,y,x+dir*10,y,2,ink);
            for (int k=-1;k<=1;k+=2)
                mail_line(c,x+dir*10,y,x+2*dir,y+k*8,2,ink);
        } else ui_arrow(c,x,y,dir,ink);
    }
    if (u->role) {
        /* A fixed seat is a label, not the solo switch button. */
        mail_round(c,119,y-16,60,32,10,UI_INK);
        mail_round(c,122,y-13,27,26,7,mail_coats[g->active]);
        ui_glyph(c,'1'+g->active,135,y,UI_INK);
        for (int i=0;i<3;i++) mail_rect(c,154+7*i,y+3-6*i,5,6+6*i,UI_MINT);
    } else if (!g->mine.rotating) {
        ui_key(c,149,y,52,sorter?32:40,u->tap==UI_CYCLE,UI_DIM);
        mail_badge(c,g->active,142,y);
        if (u->kept&(1u<<g->active)) {
            mail_dot(c,131,y-10,6,UI_INK);
            mail_dot(c,131,y-10,4,UI_MINT);
        }
        mail_line(c,160,y-6,166,y,2,UI_PAPER);
        mail_line(c,166,y,160,y+6,2,UI_PAPER);
    }
    ui_key(c,330,y,44,sorter?32:40,u->tap==UI_MENU,UI_DIM);
    ui_bars(c,330,y,UI_PAPER);
}

static sj_button_t ui_face(canvas_t c,const sj_pocket_t *u,int id,uint16_t fill)
{
    sj_button_t b=sj_button(id,u);
    int left=b.x-b.w/2, top=b.y-b.h/2;
    bool held=u->tap==id;
    if (held) b.y+=4;
    mail_round(c,left,top+(held?4:0),b.w,b.h+(held?0:4),16,UI_INK);
    mail_round(c,left+3,top+3+(held?4:0),b.w-6,b.h-6,13,held?blend(UI_INK,fill,2):fill);
    return b;
}

static void ui_button_label(canvas_t c,const sj_pocket_t *u,int id,uint16_t fill,const char *label)
{
    sj_button_t b=ui_face(c,u,id,fill);
    ui_label(c,b.x,b.y,label,UI_INK);
}

static void ui_audio(canvas_t c,const sj_pocket_t *u)
{
    uint16_t ink=u->muted?UI_RED:UI_PAPER;
    int x=422, y=53;
    if (u->tap==UI_SOUND) mail_dot(c,x,y,28,UI_DIM);
    mail_round(c,x-20,y-7,11,15,2,ink);
    for (int i=0;i<13;i++) mail_rect(c,x-13+i,y-5-i,1,11+2*i,ink);
    if (u->muted) {
        mail_line(c,x+7,y-7,x+21,y+7,2,ink);
        mail_line(c,x+7,y+7,x+21,y-7,2,ink);
    } else {
        for (int i=0;i<2;i++) {
            int d=6+i*6;
            mail_line(c,x+6+i*7,y-d,x+9+i*10,y,2,ink);
            mail_line(c,x+6+i*7,y+d,x+9+i*10,y,2,ink);
        }
    }
}

#include "title_view.inc"

static void ui_paper(canvas_t c,const sj_pocket_t *u,const char *name,unsigned level)
{
    /* Narrow edge of the paused frame shows which room will resume. */
    for (int j=0;j<SJ_SIZE;++j) {
        int span=j<32 || j>450 ? SJ_SIZE/2 : 19;
        for (int i=0;i<span;++i) {
            uint16_t *p=c.data+j*c.pitch;
            p[i]=blend(UI_INK,p[i],9);
            p[SJ_SIZE-1-i]=blend(UI_INK,p[SJ_SIZE-1-i],9);
        }
    }
    mail_round(c,14,12,452,460,26,UI_INK);
    mail_round(c,19,18,442,445,21,UI_PAPER);
    mail_round(c,16,16,448,72,22,UI_INK);
    mail_rect(c,16,53,448,30,UI_INK);
    if (u->page==UI_PAUSE) {
        ui_bars(c,55,53,UI_GOLD);
        ui_audio(c,u);
    } else if (u->page==UI_LOBBY || u->page==UI_WATCH_PICK) {
        if (u->role==1) ui_button_label(c,u,UI_HOME,UI_BLUE,"主页");
        else mail_badge(c,u->role-1,61,52);
        ui_button_label(c,u,UI_SWITCH,UI_MILK,"单机");
        ui_label(c,u->role==1?236:214,53,name,UI_WHITE);
        return;
    } else ui_arrow(c,55,53,-1,u->tap==UI_BACK?UI_GOLD:UI_WHITE);
    if (level) room_tab(c,level,113,53);
    ui_label(c,level?275:240,53,name,UI_WHITE);
}

static void ui_pause_page(canvas_t c,const sj_game_t *g,const sj_overlay_t *o)
{
    const sj_pocket_t *u=o->ui;
    ui_paper(c,u,o->title,g->level);
    static const char *const names[]={"目标","线索","详解"};
    mail_round(c,40,96,400,51,12,UI_MILK);
    for (int k=0;k<3;k++) {
        sj_button_t b=sj_button(UI_HINT+k,u);
        bool selected=k==u->tier;
        if (selected || u->tap==UI_HINT+k)
            mail_round(c,b.x-64,96,128,51,12,selected?UI_MINT:UI_LINE);
        ui_label(c,b.x,121,names[k],selected?UI_INK:UI_DIM);
    }
    int y=202;
    for (const char *p=o->message;*p;p++) if (*p=='\n') y=184;
    ui_label(c,240,y,o->message,UI_INK);
    if (u->role) ui_button_label(c,u,UI_SWITCH,UI_MILK,"单机");
    else ui_button_label(c,u,UI_SWITCH,g->mine.rotating?UI_LINE:mail_coats[g->active],g->mine.rotating?"吊车中":"换人");
    ui_button_label(c,u,UI_OPTIONS,UI_WHITE,"按键");
    if (u->role==2) {
        sj_button_t choose=sj_button(UI_CHOOSE,u), restart=sj_button(UI_RESTART,u);
        ui_label(c,choose.x,choose.y,"1号选关",UI_DIM);
        ui_label(c,restart.x,restart.y,"1号重开",UI_DIM);
        if (u->host_menu) {
            sj_button_t resume=sj_button(UI_RESUME,u);
            ui_label(c,resume.x,resume.y,"等待1号",UI_DIM);
            return;
        }
    } else {
        ui_button_label(c,u,UI_CHOOSE,UI_WHITE,"选关");
        ui_button_label(c,u,UI_RESTART,UI_MILK,"重开");
        if (u->role==1) ui_button_label(c,u,UI_END,blend(UI_RED,UI_PAPER,7),"结束本局");
    }
    sj_button_t b=ui_face(c,u,UI_RESUME,UI_GOLD);
    ui_label(c,b.x-(u->role==1?0:22),b.y,"继续",UI_INK);
    if (u->role!=1) ui_arrow(c,b.x+44,b.y,1,UI_INK);
}

static void ui_levels(canvas_t c,const sj_game_t *g,const sj_overlay_t *o)
{
    const sj_pocket_t *u=o->ui;
    bool lobby=u->page==UI_LOBBY || u->page==UI_WATCH_PICK;
    ui_paper(c,u,u->role==2?"等待1号选关":u->page==UI_LOBBY?"1号选关":"选择关卡",0);
    if (!lobby) {
        ui_glyph(c,'0'+g->count,390,53,UI_GOLD);
        ui_label(c,419,53,"人",UI_GOLD);
    }
    static const uint16_t colors[]={UI_MINT,UI_GOLD,UI_LILAC,UI_BLUE};
    for (int k=0;k<SJ_FREIGHT;k++) {
        bool current=(u->page==UI_LEVELS || u->page==UI_WATCH_PICK) && g->level==(unsigned)k+1;
        if (u->role==2 && u->remote_pick) current=u->remote_pick==k+1;
        bool done=o->cleared&(1u<<k);
        sj_button_t b;
        if (u->role==2) {
            b=sj_button(UI_ROOM+k,u);
            mail_round(c,b.x-b.w/2,b.y-b.h/2,b.w,b.h,16,current?UI_INK:blend(colors[k/4],UI_PAPER,9));
        } else b=ui_face(c,u,UI_ROOM+k,current?UI_INK:colors[k/4]);
        int y=b.y;
        uint16_t color=current?UI_GOLD:UI_INK;
        ui_glyph(c,'1'+k/4,b.x-22,y,color);
        ui_glyph(c,'-',b.x,y,color);
        ui_glyph(c,'1'+k%4,b.x+22,y,color);
        if (current) mail_round(c,b.x-14,y+21,28,5,2,UI_GOLD);
        if (done) {
            mail_dot(c,b.x+36,y-27,13,UI_INK);
            mail_line(c,b.x+30,y-27,b.x+34,y-23,2,UI_MINT);
            mail_line(c,b.x+34,y-23,b.x+42,y-32,2,UI_MINT);
        }
    }
}

static void ui_team(canvas_t c,const sj_overlay_t *o)
{
    const sj_pocket_t *u=o->ui;
    ui_paper(c,u,o->title,u->level);
    ui_label(c,240,108,"队伍人数",UI_DIM);
    for (int n=SJ_MIN;n<=SJ_MAX;n++) {
        sj_button_t b=ui_face(c,u,UI_SIZE+n-SJ_MIN,n==u->count?UI_GOLD:UI_WHITE);
        ui_glyph(c,'0'+n,b.x,b.y,UI_INK);
    }
    if (u->level>=SJ_FIRST_RIDE) {
        ui_button_label(c,u,UI_MANUAL,u->practice?UI_WHITE:UI_MINT,"全手动");
        ui_button_label(c,u,UI_PRACTICE,u->practice?UI_MINT:UI_WHITE,"队友陪练");
        ui_label(c,240,337,u->practice?"陪练不记通关":"所有角色都要自己控制",UI_DIM);
    } else {
        for (unsigned i=0;i<u->count;i++) {
            int x=240+56*(int)i-28*((int)u->count-1);
            paint(c,ART_hero0_0+3*i,x-25,236);
            paint(c,ART_eyes,x-8,265);
        }
        ui_label(c,240,326,"点角色可以换人",UI_DIM);
    }
    ui_button_label(c,u,UI_START,UI_GOLD,u->practice?"开始练习":"从头开始");
}

static void ui_seats(canvas_t c,const sj_game_t *g,const sj_overlay_t *o)
{
    const sj_pocket_t *u=o->ui;
    ui_paper(c,u,"换人",0);
    for (unsigned i=0;i<g->count;i++) {
        sj_button_t b=ui_face(c,u,UI_SEAT+i,i==g->active?UI_GOLD:UI_WHITE);
        paint(c,ART_hero0_0+3*i+(i==g->active),b.x-25,b.y-44);
        paint(c,ART_eyes,b.x-8,b.y-15);
        ui_glyph(c,'1'+i,b.x-14,b.y+33,UI_INK);
        ui_label(c,b.x+10,b.y+33,"号",UI_INK);
    }
    ui_label(c,240,419,"点选帽号继续游戏",UI_DIM);
}

static void ui_layout(canvas_t c,const sj_game_t *g,const sj_overlay_t *o)
{
    const sj_pocket_t *u=o->ui;
    ui_paper(c,u,"按键布局",0);
    bool intro=g->level==SJ_FIRST_RIDE;
    mail_round(c,45,110,390,158,19,UI_INK);
    for (int dir=-1;dir<=1;dir+=2) {
        int x=240+151*dir;
        mail_dot(c,x,151,26,UI_GOLD);
        ui_arrow(c,x,151,0,UI_INK);
        if (!intro) {
            mail_dot(c,x,226,24,UI_WHITE);
            ui_arrow(c,x,226,dir,UI_INK);
        }
    }
    ui_label(c,240,151,"两边都能跳",UI_GOLD);
    ui_label(c,240,226,intro?"点跳发车":"左右移动",UI_WHITE);
    if (sj_is_mine(g->level) && o->practice)
        ui_button_label(c,u,UI_SPEED,o->slow?UI_MINT:UI_WHITE,o->slow?"慢速练习 75%":"正常速度 100%");
    else ui_label(c,240,322,"一手按方向，另一手跳",UI_DIM);
    ui_button_label(c,u,UI_START,u->offline?UI_MINT:UI_GOLD,u->offline?"恢复联机":"完成");
}

static void ui_confirm(canvas_t c,const sj_game_t *g,const sj_overlay_t *o)
{
    const sj_pocket_t *u=o->ui;
    if (u->page==UI_END_CONFIRM) {
        ui_paper(c,u,"结束本局？",g->level);
        ui_label(c,240,127,"两人一起回到选关页",UI_INK);
        ui_label(c,240,177,"本关进度会重置",UI_DIM);
        ui_label(c,240,218,"保持联机，保留通关记录",UI_DIM);
        ui_button_label(c,u,UI_END,UI_RED,"确认结束");
        ui_button_label(c,u,UI_RESUME,UI_GOLD,"取消");
        return;
    }
    ui_paper(c,u,"重新开始",0);
    room_tab(c,g->level,240,148);
    ui_label(c,240,210,o->title,UI_INK);
    ui_label(c,240,280,"本关进度会重置",UI_DIM);
    ui_button_label(c,u,UI_RESTART,UI_RED,"重开");
    ui_button_label(c,u,UI_RESUME,UI_GOLD,"继续游戏");
}

static void ui_result(canvas_t c,const sj_game_t *g,const sj_overlay_t *o)
{
    mail_round(c,13,362,454,114,23,UI_INK);
    mail_round(c,17,366,446,105,20,UI_PAPER);
    if (o->ui->role==2) {
        ui_label(c,240,420,"等待1号选关",UI_INK);
        return;
    }
    ui_button_label(c,o->ui,UI_CHOOSE,UI_WHITE,"选关");
    ui_button_label(c,o->ui,UI_NEXT,UI_GOLD,g->level==SJ_FREIGHT?"回到草原":
                    g->level==SJ_RUNAWAY?"前往工厂":"下一关");
}

static void ui_retry(canvas_t c,const sj_game_t *g,const sj_overlay_t *o)
{
    /* Keep the impact and the failed player visible throughout rewind. */
    int y=423;
    mail_round(c,29,y-37,422,79,20,UI_INK);
    mail_round(c,34,y-32,412,66,16,UI_PAPER);
    unsigned count=sj_total(o->failed), shown=0;
    int length=0;
    for (const char *p=o->message;*p;) length+=ui_width(ui_code(&p));
    int step=count>4?31:42;
    int width=count?step*(int)count+10:0;
    for (unsigned i=0;i<g->count;i++) if (o->failed&(1u<<i)) {
        int x=240-(width+length)/2+step/2+(int)shown++*step;
        mail_round(c,x-step/2,y-21,step-1,42,9,UI_INK);
        mail_round(c,x-step/2+2,y-19,step-5,38,7,mail_coats[i]);
        ui_glyph(c,'1'+i,x,y,UI_INK);
    }
    ui_label(c,240+width/2,y,o->message,UI_INK);
}

static void ui_waiting(canvas_t c,const sj_pocket_t *u)
{
    mail_round(c,20,130,440,230,24,UI_INK);
    mail_round(c,25,135,430,220,19,UI_PAPER);
    ui_label(c,240,181,"等待队友",UI_INK);
    ui_label(c,240,222,"正在自动重连",UI_DIM);
    ui_button_label(c,u,UI_SWITCH,UI_MILK,"单机");
    mail_badge(c,u->role-1,220,300);
    ui_label(c,316,300,u->role==1?"你是1号":"你是2号",UI_INK);
}

void sj_paint_overlay(const sj_game_t *g,const sj_overlay_t *o,uint16_t *pixels,size_t stride)
{
    canvas_t c={pixels,stride};
    if (o->ui->page==UI_TITLE) { ui_title(c,o->ui); return; }
    if (o->ui->role && o->ui->waiting) { ui_waiting(c,o->ui); return; }
    if (g->retry) { ui_retry(c,g,o); return; }
    switch (o->ui->page) {
    case UI_GAME: ui_controls(c,g,o); break;
    case UI_PAUSE: ui_pause_page(c,g,o); break;
    case UI_FIRST_PICK: case UI_WATCH_PICK: case UI_LEVELS: case UI_LOBBY: ui_levels(c,g,o); break;
    case UI_TEAM: ui_team(c,o); break;
    case UI_SEATS: ui_seats(c,g,o); break;
    case UI_LAYOUT: ui_layout(c,g,o); break;
    case UI_CONFIRM: case UI_END_CONFIRM: ui_confirm(c,g,o); break;
    case UI_WIN: ui_result(c,g,o); break;
    }
    if (o->ui->title.wipe) title_layer(c,TITLE_WIPE+o->ui->title.wipe-1,0,0);
}
