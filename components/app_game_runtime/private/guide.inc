// SPDX-License-Identifier: Apache-2.0
/* Short captions for the shared 480 px display. Each line fits twelve
 * full-width cells. Only the last tier gives a sequence of actions. */
static const char *sj_ui_name(unsigned level)
{
    static const char *const names[]={
        "", "等我一下", "最后一个怎么办？", "先别松脚", "风车开门",
        "第一封信", "请到下一站", "加急邮件", "邮局大忙日",
        "第一次出发", "小心脑袋", "别一起跳", "失控矿车",
        "你下我上", "比箱子快一步", "先下两层", "最后一班货梯"
    };
    return level<=SJ_FREIGHT ? names[level] : "";
}

static const char *guide_pick(unsigned tier,const char *goal,const char *clue,const char *detail)
{
    return tier==0 ? goal : tier==1 ? clue : detail;
}

static const char *guide_finish(unsigned tier)
{
    return guide_pick(tier,"全员到右边旗子下集合","看看谁还没过线",
                      "前排走到最右边\n给后面的人留位置");
}

static const char *guide_river(const sj_game_t *g,unsigned tier)
{
    const sj_meadow_t *m=&g->meadow;
    bool crew=(m->team&(1u<<g->active))!=0;
    if (m->stage==1) {
        if (m->phase==3) return m->hook==SJ_GOLD ? "金铃响了\n船员去右岸接手绞盘" : "青铃响了\n等船回来接大家";
        if (m->timer) return "两只铃同时响了\n等灯停闪再选一只";
        if (m->phase>=1)
            return guide_pick(tier,"金铃拉船抓环\n青铃同船借力","看铃上方的预演\n想好怎么配合再敲",
                              "船停后走到铃下\n白框亮起再跳");
        if (g->bases!=m->team || g->plate!=(((1u<<g->count)-1)^m->team))
            return guide_pick(tier,"送守桥的队友先上船","船和左岸写着帽号\n站对了就会变绿",
                              crew ? "你来乘船\n向右跳过队友登船" : "你留在左岸\n往左站稳给船员让路");
        return guide_pick(tier,"让船驶向河心","哪一头连着缆绳？\n试试让它震一下",
                          m->rig==SJ_GOLD ? "岸上一人原地跳\n落地后全员站稳" : "船上一人原地跳\n落地后全员站稳");
    }
    if (m->hook==SJ_GOLD) {
        switch (m->phase) {
        case SJ_WINCH_LAND: return "船员上右岸接手绞盘\n左岸等空船回来";
        case SJ_WINCH_REWIND: return guide_pick(tier,"送空船回左岸","留意绞盘上的帽号","轮到你就按住左键\n换号时交给下一人");
        case SJ_WINCH_BOARD: return "左岸全员向右跳上船\n前排让出落脚处";
        case SJ_WINCH_SLIDE: return "吊环带人过闸\n等船跟上再落下";
        case SJ_WINCH_HOME: return "看绞盘帽号轮流向右拉\n把同伴送到码头";
        case SJ_WINCH_EXIT: return "走下船，到右岸集合";
        default: break;
        }
        bool grab=m->phase==SJ_WINCH_HOOK;
        int dir=sj_winch_direction(g);
        const char *detail=grab ? "船停稳后\n乘客原地跳抓环" : "等船停在脚下\n再点一次跳落回船上";
        if (dir && crew)
            detail=g->active!=sj_winch_driver(g,dir) ? "看绞盘帽号交班\n拉过头可以反向拉" :
                   dir<0 ? "轮到你向左拉船\n对准吊环就松手" : "轮到你向右拉船\n对准吊环就松手";
        return guide_pick(tier,grab ? "乘客抓齐吊环开闸" : "把环上的队友接回船",
                          "让船对准吊环\n绞盘松手就能停",detail);
    }
    if (m->phase==SJ_BAL_RETURN) return "等船掉头接大家";
    if (m->phase==SJ_BAL_BOARD) return "船员向右让位\n等大家上船，船板展开";
    if (m->phase==SJ_BAL_DOCK) return "船头靠岸了\n站稳等船身回平";
    if (sj_balance_fork(g)) {
        unsigned left=0;
        for (unsigned i=0;i<g->count;++i)
            left+=g->players[i].x<(sj_balance_mid(g)-16)*SJ_SUB;
        if (!left) return "越过树杈后往右让位\n全员到船头集合";
        if (left>1)
            return guide_pick(tier,"谁先去船头接应？","树杈太高了\n谁的帽子能当台阶？",
                              "船尾轮流借肩向右跳\n最后一人等船头接应");
        return guide_pick(tier,"接应船尾最后一人","压下船头试试\n船尾会翘起来吗？",
                          "船头往右压或跳起落下\n船尾趁翘起向右跳");
    }
    bool stern=m->phase==SJ_BAL_STERN;
    return guide_pick(tier,stern ? "抬起船头越过浮木" : "抬起船尾越过浮木",
                      "看重心标记\n试试压低另一头",
                      stern ? "全员靠左站稳\n让出船板中间的缝" : "全员靠右站稳\n保持到靠岸");
}

static const char *guide_mill(const sj_game_t *g,unsigned tier)
{
    const sj_meadow_t *m=&g->meadow;
    if (m->stage==1) {
        if (!m->phase)
            return guide_pick(tier,"送首班队友到蓝板","橙板和吊篮分开计重\n谁留在下面？",
                              "按方格分站橙板和吊篮\n升到顶后向右跳上蓝板");
        if (m->phase==1) return "上方踩稳蓝板\n等空篮降到底";
        if (m->phase==2) return guide_pick(tier,"接回留守的队友","看看风车还在反转吗？",
                                            "下方全员上篮\n蓝板撤一人留在高台");
        return "到右上方集合\n给后来的队友留位置";
    }
    if (m->phase==SJ_MILL_SEALED) return guide_finish(tier);
    if (m->phase==SJ_MILL_LOST) return "信飞回去了\n留在屋顶再试一次";
    if (m->phase==SJ_MILL_FLY)
        return guide_pick(tier,"接住带信的队友","谁离地上的落点最近？",
                          m->carrier==g->active+1 ? "你带着信\n左右微调落到队友帽上" : "跟着落点跑\n用帽子接住队友");
    return guide_pick(tier,"取下信，再接住队友","看看风向袋\n起跳后会落在哪里？",
                      "在信下搭肩，上面的人跳\n下面的人跟着落点接");
}

static const char *guide_grass(const sj_game_t *g,unsigned tier)
{
    const sj_meadow_t *m=&g->meadow;
    unsigned me=1u<<g->active;
    if (g->level==SJ_MEADOW) {
        if (g->lift) return guide_finish(tier);
        if (g->bells&me) return "你的风铃亮了\n往右让出落脚处";
        return guide_pick(tier,"每人跳过两道沟\n点亮自己的风铃","要从岸上亲自起跳\n被队友背过去不算",
                          g->crossed&me ? "向右跑上斜坡\n接近坡顶再点跳" : "按住右键跑到岸边\n另一指点跳，落地再停");
    }
    if (g->level==SJ_SHOULDER_ROOM) {
        if (m->stage) {
            if (g->lift) return guide_finish(tier);
            if (!m->phase)
                return guide_pick(tier,"让两只铃依次响起","铃认得谁的帽子？\n刚才托人的换到上面",
                                  m->team&me ? "跳上队友的帽子\n让他背你去碰低铃" : "背起和铃同色的队友\n向右走过低铃下方");
            return guide_pick(tier,"敲响高铃","绿板越重，铃越低",
                              "其余人踩稳绿板\n乘客在高铃下从肩上跳");
        }
        if (g->lift) {
            for (unsigned i=0;i<g->count;++i)
                if (g->players[i].x<SJ_WALL*SJ_SUB) return "最后一人跳上矮阶\n再向右跳上长板";
            return guide_finish(tier);
        }
        return guide_pick(tier,"让最后一人也翻过墙","帽子能当台阶\n墙上长板还差几格？",
                          "一人在墙脚站稳托人\n其余人借肩跳上长板");
    }
    bool mill=g->level==SJ_MILL;
    if (m->stage) return mill ? guide_mill(g,tier) : guide_river(g,tier);
    if (g->lift) {
        if (mill && g->upper==g->crew) return guide_finish(tier);
        if (!mill) {
            unsigned i=0;
            while (i<g->count && g->players[i].x>=SJ_EAST*SJ_SUB) ++i;
            if (i==g->count) return "全员沿缆绳往右去码头\n守左板的人先上船";
        }
        return mill ? "下组踩住右板\n等上组过桥落稳再走" : "右板撑桥，左岸过河\n全员向右去码头";
    }
    if (mill)
        return guide_pick(tier,"上下两组一起过河","两座桥各由谁控制？",
                          sj_total(g->plate)<g->count/2 ? "左岸标记处搭肩\n乘客原地再跳上高台" : "高台踩稳，下组过桥\n压住右板接应上组");
    return guide_pick(tier,"点亮两岸的灯\n选缆绳，去码头","左板重心会选缆绳\n两岸要同时够重",
                      "左板踩够格，其余人过桥\n两边站稳，等右板接手");
}

static const char *guide_parcel(const sj_game_t *g,unsigned tier)
{
    const sj_parcel_t *b=&g->mail.parcel;
    bool base=g->active==sj_parcel_base(g,b->leg);
    if (b->mode==SJ_BOX_DROP) return "底座去包裹旁\n搭档重新跳上肩";
    if (b->mode==SJ_BOX_WAIT) return guide_pick(tier,"按黄框里的帽号搭肩","在包裹旁搭肩\n看看谁的帽子在上面",
                                                base ? "你是底座\n靠近包裹站稳等人上肩" : "上面的人跳到底座帽上\n其余人让出落脚处");
    if (b->gate)
        return b->leg+1u==sj_parcel_legs(g) ? "搭肩向左走\n把包裹送回A垫" :
               sj_parcel_top(g,b->leg)==sj_parcel_top(g,b->leg+1) ?
               "靠近下一位底座交包\n乘客跳到新底座肩上" : "下一组在杆右搭肩\n靠近交包";
    if (b->mode==SJ_BOX_SETTLE) return "接到了，松方向键\n等红白杆打勾再走";
    if (b->mode==SJ_BOX_AIR) return "底座在影子里站稳\n接住后等杆打勾";
    if (b->mode==SJ_BOX_HOOK) {
        if (sj_parcel_hook(g).aligned) return "底座别动，乘客再点跳\n等杆打勾再向左走";
        return guide_pick(tier,"底座到杆左站稳\n牌变绿，乘客再点跳",
                          "站稳等钩停，也能跑着接\n让下一组先让出落点",
                          base ? "站在杆左等影子靠近\n接住等杆打勾再走" : "先松跳键，等顶牌变绿\n再点一次跳落回搭档头上");
    }
    if (b->mode==SJ_BOX_BOARD) return "等挂上钩再约落点\n松开跳键不会脱钩";
    return guide_pick(tier,"把包裹送过红白杆","原来的底座还得接住人\n先约好在哪接",
                      "等钩靠近，乘客在杆右跳\n挂上后再点跳才会脱钩");
}

static const char *guide_cross(const sj_game_t *g,unsigned tier)
{
    const sj_mail_t *m=&g->mail;
    enum { west=1u, east=1u<<(SJ_MAX-1) };
    if ((m->seals&(west|east))!=(west|east))
        return guide_pick(tier,m->seals&west ? "右边再点亮一盏灯" :
                          m->seals&east ? "左边再点亮一盏灯" : "两头各点亮一盏灯\n把红蓝两封信送到中间",
                          "用两端的弹簧送人上去\n搭档的帽子要叠齐",
                          "搭肩后底座按住跳\n箭头变绿再松手弹人");
    if (!m->high) {
        if (m->pos[0]!=3 || m->pos[1]!=4)
            return guide_pick(tier,"红信到C，蓝信到D","送完信的人先商量\n哪一头准备高网？",
                              g->count<6 ? "中间能存信\n从B和E发信后跟去中间" : "两边都按住跳张网\n接手人网满，上家松手");
        return guide_pick(tier,"中间商量哪封信飞高","中间搭肩，乘客的信飞高\n红信飞向F，蓝信飞向A",
                          g->count==4 ? "一端贴外沿张高网\n中间底座蓄满再松手" :
                          g->count==5 ? "三号在接高信一端搭肩\n中间底座蓄满再松手" :
                          "一端搭肩张网，另一端分开\n中间底座蓄满再松手");
    }
    unsigned high=m->high-1;
    if (m->pos[high]==3+high)
        return guide_pick(tier,high ? "在A接住蓝色高信" : "在F接住红色高信",
                          "高网要保持到接稳\n另一边可以继续传信",
                          m->flight[high] ? "高网别松，接稳再投箱" : "先重新架好高网\n中间原垫张满网再松手");
    return guide_pick(tier,"两封信都要投进邮筒","低信要用普通网接\n高信接稳就能投箱",
                      "接低信的人分开张网\n末棒收到信再松手投箱");
}

static const char *guide_mail(const sj_game_t *g,unsigned tier)
{
    const sj_mail_t *m=&g->mail;
    if (g->lift) return "投妥了，回到普通邮垫\n一人一格站稳";
    if (g->level==SJ_MAIL_RETURN) {
        sj_reel_t reel=sj_parcel_reel(g);
        if (reel.visible && !reel.gear &&
            (m->returning || reel.base==g->active || reel.top==g->active))
            return guide_pick(tier,"选好绳长，送出空钩","绳扣旁找帽号\n左青扣放长，右黄扣收短",
                              reel.base==reel.top ? "控绳人往一侧挪一点\n站稳后跳起碰扣" : "控绳组搭肩，底座选边\n站稳后上面的人跳起碰扣");
        if (m->returning) return guide_parcel(g,tier);
    }
    if (g->level==SJ_MAIL_LINE) {
        if (sj_mail_cross(g)) return guide_cross(g,tier);
        if (m->launched) return "乘客松开方向键\n落回垫上接信";
        if (sj_mail_spring(g))
            return guide_pick(tier,"借力点亮空中开关","看看上面的两顶帽子\n搭档站稳了吗？",
                              "在信下搭肩，底座按住跳\n等箭头变绿再松手");
        if (g->count==3 && (m->pos[0]==1 || m->pos[0]==3))
            return guide_pick(tier,"把信送到下一盏灯","近垫和远垫都能接\n两边都张网时近垫优先",
                              "直送就让近垫收网\n远垫张满网，上家再松手");
    }
    if (g->level==SJ_MAIL) {
        if (m->swap==1) {
            static const char *const targets[]={"按新帽号站稳","你去A垫","你去B垫","你去C垫","你去D垫","你去E垫","你去F垫"};
            return guide_pick(tier,m->round==1 ? "第一次换位，按帽号站稳" :
                              m->round==2 ? "第二次换位，认准新搭档" : "最后换位，别漏了留守人",
                              "交叉时一个人先跳起来\n另一个从下面走过去",
                              targets[sj_mail_target(g,g->active)]);
        }
        if (m->bounce) return "急件弹起来了\nC或D跳向两垫中间接信";
        if (sj_mail_express(g))
            return guide_pick(tier,"带翅膀的信要送到D","谁救到急件\n下一轮就换谁接手D",
                              "等D张网再发能直送\n提前发就要跳起救信");
        if (m->round==3) return "最后一棒，从E传到F\n接稳后松手投箱";
    }
    int pad=sj_mail_pad(g,g->active);
    if (pad)
        for (unsigned i=0;i<SJ_LETTERS;++i)
            if (m->pos[i]==pad && !m->flight[i] && sj_mail_end(g,i)==(unsigned)pad)
                return guide_pick(tier,"把手中的信投进邮筒","看看正上方的邮筒","站稳按住跳键\n等网张满，松手投箱");
    const char *goal=g->level==SJ_FIRST_MAIL ? "每组把信送进亮起的邮筒" :
                     g->level==SJ_MAIL_RETURN ? "把信送到F投箱\n再送大包裹回A" :
                     g->level==SJ_MAIL ? "传到邮戳下标出的垫子\n等信到齐再换位" : "把信传到F投箱";
    return guide_pick(tier,goal,"按脚下帽号站稳\n按住跳键张网，松手发信",
                      "收发双方都按住跳键\n两张网都满，上家再松手");
}

static const char *guide_mine(const sj_game_t *g,unsigned tier)
{
    const sj_mine_t *m=&g->mine;
    if (sj_mine_transfer(g)) {
        unsigned keys=sj_mine_link_keys(g,g->active);
        if (!keys) return "这组交接完成了\n看看谁还需要帮忙";
        const char *goal=m->section==1 ? "同一根横梁下换手\n谁先接钩会改变车序" :
                                        g->count>=4 ? "各组共用一根吊轴\n一起压稳才会亮绿灯" :
                                        "认准新搭档\n每组左边的车先接钩";
        if ((keys&3)==3) return "你在中间，选一边压住\n两边回压时你再跳";
        if (sj_mine_link_ready(g,g->active))
            return keys&3 ? "可以点跳先接钩\n也可以朝搭档压让他先跳" : "队友压稳了\n松开跳键再点一次";
        if (m->section==2 && g->count>=4)
            return guide_pick(tier,goal,"左车先跳，接好就回压\n等各组都接好再跳第二轮",
                              keys==SJ_JUMP ? "等各组压稳再点跳\n三人组接中车要两端压" :
                              keys&SJ_LEFT ? "向左压住，等各组压齐" : "向右压住，等各组压齐");
        if (keys==SJ_JUMP) return guide_pick(tier,goal,"等吊钩亮起\n提前点跳不会保留",
                                            "请邻车朝你压住\n绿灯亮起再点跳");
        return guide_pick(tier,goal,"朝搭档压住，等他跳\n接过钩的人要回压",
                          keys&SJ_LEFT ? "向左压住，等搭档点跳" : "向右压住，等搭档点跳");
    }
    if (!m->step)
        return guide_pick(tier,g->level==SJ_FIRST_RIDE ? "点跳发车\n让整列车安全通过" : "按方向键发车\n车尾过线才点亮矿灯",
                          g->level==SJ_FIRST_RIDE ? "看自己前轮和黄线\n轮到你再点跳" : "低头能压动邻车的弹簧\n先问邻车要过什么",
                          g->level==SJ_FIRST_RIDE ? "点跳发车\n金箭头亮起再点跳" : "按方向键发车\n过低梁要按住方向键");
    if (g->level==SJ_FIRST_RIDE) {
        int due,beat=sj_mine_beat(g,&due);
        if (sj_mine_rail(g,beat,due)&(1u<<g->active))
            return "你的车要压住青轨\n保持落地，等队友通过";
        return guide_pick(tier,m->section==1 ? "每辆车都要跳过木头" :
                          m->section==2 ? "越过两块木头\n中间的青轨也要踩到" : "整列越过短沟\n前车接应后车",
                          m->section==1 ? "看自己前轮和黄线\n等前车跳完再起跳" : "前车压轨，后车点跳\n每人看自己的黄线",
                          "轮到你时金箭头亮起\n点跳一次，落回轨道");
    }
    if (m->hung) {
        if (m->resuming) return "救回来了，看清邻车\n三盏灯亮完继续";
        return guide_pick(tier,"拉回挂在钩上的队友","邻车能压住挂钩\n被挂住的人还得自己跳",
                          "邻车朝挂钩按住方向\n挂钩亮起，悬空的人点跳");
    }
    if (m->rotating) return g->level==SJ_RUNAWAY ? "吊钩换位\n和新搭档对一下帽号" :
                                                   "尾车换到最前面\n先和新邻居打声招呼";
    if (m->swing) return "吊灯晃过来了\n下一辆车按住右键扶正";
    if (sj_mine_lesson_stop(g))
        return guide_pick(tier,"轮流帮邻车高跳","先让弹簧蓄满六格\n再等邻车起跳",
                          m->step<SJ_APPROACH+SJ_PITCH ? "二号按住右键\n一号等双箭头亮起再跳" : "一号按住左键\n二号等双箭头亮起再跳");
    if (g->level==SJ_HEADROOM && m->section==1)
        return guide_pick(tier,"低头通过吊灯和低梁","吊灯能扶正\n碰上低梁就要重试","按住右键低头\n等完全过梁再松手");
    return guide_pick(tier,g->level==SJ_RUNAWAY && m->section==3 ? "越过断轨\n全队共用一次保险钩" :
                      g->level==SJ_RUNAWAY ? "到矿灯下换手接钩\n先商量谁压谁跳" :
                      "整列通过，点亮矿灯\n看好车序和帽号",
                      "邻车前面是高石还是矮棚？\n想好要不要帮他跳高",
                      "高跳朝邻车压，矮棚反向压\n过完低梁再松手");
}

static const char *guide_brake(const sj_game_t *g,unsigned tier)
{
    const sj_works_t *w=&g->works;
    if (w->stage==BK_ENTER)
        return guide_pick(tier,"全队先下两层\n再过齿轮，登上屋顶","先找右边的井口\n看看上方的集合灯","按住右键走下井口\n靠墙等全员落地再转向");
    if (w->stage==BK_DESCEND) return "全员靠左再下一层\n到齐后往右上楼";
    if (w->stage==BK_ROOF) return "往左走到旗子下\n给后面的人留位置";
    if (w->timer) return "升层中，松手站稳\n下一层换方向";
    if (w->tension || w->speed<0)
        return w->stage==BK_SEND ? "刹车松了\n补踩中台或回踩黄板" :
               w->stage%2 ? "蓝板缺重，赶快回踩" : "先踩稳黄板刹车\n等皮带停下再跳";
    if (w->stage==BK_SEND) {
        if (!w->middle) return guide_pick(tier,"把刹车交给中台","谁先去中台站稳？\n右边的黄板别急着松",
                                        "黄板踩稳，先派一人\n向左跳上齿轮旁的中台");
        if (w->flap<BK_OPEN) return guide_pick(tier,"放平左边的挡板","中台有人接手了\n哪块板还拉着钢索？",
                                                "中台踩稳，黄板松脚\n等挡板放平再过");
        return guide_pick(tier,"中台交班，接通左岸","借肩还是并排换脚？\n看两人脚下的高度",
                          "高处的人向左跳压蓝板\n中台留人等锁扣合上");
    }
    if (w->stage==BK_RECEIVE) return "左边踩稳蓝板别松脚\n中台和右边的人向左跳";
    bool guard=(w->team&(1u<<g->active))!=0;
    if (w->stage%2) return guard ? "你在蓝板接班\n靠右压稳等全员到齐" : "蓝板已接手\n向右跳到队友身边";
    return guide_pick(tier,"越过齿轮，接手刹车","黄板和蓝板轮流刹车\n哪边现在能松脚？",
                      guard ? "你留在左边压黄板\n等对面踩齐蓝板再走" :
                      w->stage==BK_FIRST ? "向右跳过齿轮\n靠右踩蓝板接班" : "向右跳，落稳再跳一次\n靠右踩蓝板接班");
}

static const char *guide_factory(const sj_game_t *g,unsigned tier)
{
    const sj_works_t *w=&g->works;
    const sj_factory_t *f=&g->factory;
    unsigned me=1u<<g->active;
    if (g->level==SJ_BRAKE) return guide_brake(g,tier);
    if (sj_stacked_on_pad(g,g->active)) return "这里要每个人自己踩\n从帽上下来，站到空位";
    if (g->level==SJ_FACTORY) {
        if (f->phase==SJ_EXCHANGE) return "两台正在换层\n站稳，等吊台停下";
        if (f->phase==SJ_HAUL)
            return guide_pick(tier,"把下层的队友接上来","上层踏板只认脚印\n看看谁还在队友帽子上",
                              f->left&me ? "留在斜车上\n到顶后向左跳上楼梯" : "向右走到踏板上\n每人踩一块，等斜车到顶");
        if (f->phase==SJ_ROOF) return "向左跳上楼梯\n登上屋顶集合";
        if (fg_return_spring(g)) return "蓝台超员，借弹簧回来\n一人在蓝台左半边向左跳";
        if (f->box_x==FG_SLOT)
            return guide_pick(tier,"两组分乘橙台和蓝台","方格计重，搭肩也算\n两边都站稳了吗？",
                              "按方格分组，橙台留人\n其余人向右跳过箱上蓝台");
        if (f->slip_ticks) return guide_pick(tier,"快稳住箱子","前后贴紧，后排也能推",
                                              "贴住队友，按住右键\n有人跳起就会断开");
        return guide_pick(tier,"把箱子推上坡\n一起登上屋顶","箭头旁的数字是推力\n看看坡上还差几人",
                          "从后面贴紧箱子或队友\n一起按住右键推上坡");
    }
    if (g->level==SJ_SWITCH) {
        bool lower=(w->team&me)!=0;
        if (w->stage==SW_SWAP) return "松手，等换层结束\n第二趟往左送货";
        if (w->stage==SW_RETURN || (w->stage==SW_WAIT && w->misses))
            return lower ? "货箱错轨了\n回黄色回收板踩齐重发" : "下层正在回收货箱\n留在蓝台等重发";
        if (w->stage==SW_WAIT)
            return guide_pick(tier,"上层换轨，下层发货\n两趟都要送到","看发货板旁的帽号\n抢发还是等上层先过？",
                              lower ? "踩齐黄板就会发货\n发货后追到黄台松手" : "跑到黄线跳过电网\n踩齐蓝台等货箱过岔口");
        return guide_pick(tier,"两组踩齐黄台和蓝台\n保持到货箱通过岔口",
                          "旗子只标边缘\n越过红边会掉下去",
                          (w->held|w->done)&me ? "你已到位，站稳别跳\n等队友踩齐，两灯全亮" :
                          "遇黄线就跑跳过电网\n上台后在小旗前松手");
    }
    bool guard=(w->team&me)!=0;
    switch (w->stage) {
    case FR_LOAD: return guide_pick(tier,"装好配重\n让全员搭货梯上楼","看看谁在箱子另一侧\n两边的力会抵消",
                                    "从左边贴紧队友\n一起按住右键把箱推入槽");
    case FR_ENGINE: return "全员登上橙台\n到站后分组往左";
    case FR_RETURN: return guard ? "等空梯到底再出发" : "楼上踩稳黄板\n把空梯送回楼下";
    case FR_PICKUP:
        if (!guard) return "楼上守住黄板\n等末班车到顶再走";
        return w->done&me ? "留在梯上，松手别跳" : "向右跳过齿轮\n落到蓝梯上就松手";
    case FR_ROOF: return "向右跳上两级平台\n在旗子下集合";
    default: break;
    }
    if (guard)
        return guide_pick(tier,"在下层守住闸门","行驶中松脚，梯底会打开",
                          w->held&me ? "踩稳黄板\n等乘客上楼接班" : "向左跳过齿轮\n到最左边踩稳黄板");
    if (w->travel==FR_RISE) return "向右走出蓝梯\n踩齐楼上黄板接班";
    return w->done&me ? "蓝梯上松手，别跳\n到顶后向右走" : "向左走到蓝梯中间\n松手站稳，别碰齿轮";
}

static const char *sj_ui_hint(const sj_game_t *g,unsigned tier,bool paired)
{
    if (g->won) return "全员到齐，过关了";
    if (paired && sj_mine_transfer(g))
        return guide_pick(tier,"帮队友接钩，再换手","压住箭头，看队友的绿灯\n亮了就喊他的帽号",
                          "听到自己的帽号再点跳\n接好后朝队友压住");
    if (g->level<SJ_FIRST_MAIL) return guide_grass(g,tier);
    if (sj_is_mail(g->level)) return guide_mail(g,tier);
    if (sj_is_mine(g->level)) return guide_mine(g,tier);
    return guide_factory(g,tier);
}

/* Keep each explanation paired with the hats it describes. A cart hitting
 * a rock and a neighbour mistiming the pedal may be different players. */
typedef struct {
    unsigned hats;
    const char *reason;
} guide_failure_t;

static guide_failure_t guide_failure(const sj_game_t *g)
{
    if (!sj_is_mine(g->level)) {
        const char *reason="落水了";
        if (g->level==SJ_FACTORY) reason="掉进熔岩";
        else if (g->level==SJ_SWITCH) reason="碰到电网";
        else if (g->level==SJ_BRAKE) reason="卷进齿轮";
        else if (g->level==SJ_FREIGHT) reason=g->works.flags&FR_FOLD ? "梯底打开，坠落" : "碰到齿轮";
        else if (g->falling&g->wet) return (guide_failure_t){g->falling&g->wet,"桥断了，落水"};
        return (guide_failure_t){g->wet,reason};
    }
    const sj_mine_t *m=&g->mine;
    int due,beat=sj_mine_beat(g,&due);
    if (g->level==SJ_FIRST_RIDE) {
        unsigned lifted=m->rock&sj_mine_rail(g,beat,due);
        if (lifted) return (guide_failure_t){lifted,"车轮离开青轨"};
        return (guide_failure_t){m->rock,m->section==3 ? "掉进短沟" : "撞到木头"};
    }
    sj_mine_feedback_t f=sj_mine_feedback(g,beat,due);
    if (m->blame) return (guide_failure_t){m->blame,"踏板压反了"};
    if (f.late) return (guide_failure_t){f.late,"踏板压晚了"};
    if (f.early_jump) return (guide_failure_t){f.early_jump,"跳早了"};
    if (f.late_jump) return (guide_failure_t){f.late_jump,"跳晚了"};
    if (m->beam) return (guide_failure_t){m->beam,"没低头过梁"};
    if (m->roof) return (guide_failure_t){m->roof,"跳太高撞棚"};
    if (g->level==SJ_RUNAWAY && m->section==3) {
        for (int pos=0;pos<beat && pos<(int)g->count;++pos) {
            unsigned bit=1u<<sj_mine_seat(g,pos);
            if ((m->rock&bit) && sj_mine_tile(g,m->section,beat-pos-1)==SJ_MINE_RAMP)
                return (guide_failure_t){bit,"没越过断轨"};
        }
    }
    if (f.missed) return (guide_failure_t){f.missed,"错过黄线起跳"};
    if (f.failed&m->rock) return (guide_failure_t){f.failed&m->rock,"没借到力"};
    return (guide_failure_t){m->rock,"撞上障碍"};
}
