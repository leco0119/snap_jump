# 开发与复现

草原可对照[第一章规则](design.md)和 [1-3 的四人回放](../tools/sim/replays/1-3-4p.json)。邮局可对照[第二章路线](cloud-post-office.md)和[演示按键](../tools/sim/mail_demo.py)。仓库只包含 `snap_jump` 应用。引擎、板级支持和 CLI 由 ESP-Mosaico 工作区提供。

## 从另一台电脑接手

按[首页的安装步骤](../README.md#第一次运行)建立工作区。游戏是独立 Git 仓库，在 `projects/snap_jump` 中创建分支和提交。更新游戏时进入这个目录执行 `git pull --ff-only`。已有开发中的父工作区时先确认其版本，复现实验可另建工作区，保留原来的修改。

首版测试使用以下提交。父仓库的子模块指针记录了后三项。

| 目录 | 固定提交 | 在项目中的职责 |
| --- | --- | --- |
| 工作区根目录 | [esp-mosaico-vibe · 1872fd88](https://github.com/esp-mosaico/esp-mosaico-vibe/tree/1872fd88c01d7807556d01fd2a19864e40a307c9) | 提供 mosaico.py 和工程布局 |
| submodule/esp-mosaico-utils | [be151ae0](https://github.com/esp-mosaico/esp-mosaico-utils/tree/be151ae047014e79a9c7ae0092dd203844499003) | CLI 和质量检查工具 |
| submodule/raylib-lite-engine | [99acdc58](https://github.com/espressif2022/raylib-lite-engine/tree/99acdc58ee43380ef1c7f6eb215c06ee70af8dd8) | 原生游戏接口、主机编译和回放 |
| submodule/esp-mosaico-bsp | [5f88b91e](https://github.com/esp-mosaico/esp-mosaico-bsp/tree/5f88b91e1be055d1d3674364123b2779a1758377) | 目标板支持 |

Windows x64 的参考环境为 Python 3.14、Pillow 13.0.0 和 ziglang 0.13.0。双击 `Play.cmd` 会优先选择项目的 `.venv`。手工调用测试和编译命令时，在工作区根目录的 PowerShell 设置当前终端环境。

```powershell
$game = (Resolve-Path projects/snap_jump).Path
$env:PATH = "$game\.venv\Scripts;$game\tools\sim\win;$env:PATH"
$env:PYTHONUTF8 = "1"
python -m pip check
Get-Command python,cc
python projects/snap_jump/tools/sim/check.py
```

日常开发可用 `.\projects\snap_jump\Play.cmd -NoBrowser -Port 8487` 启动独立试玩局，打开 `http://127.0.0.1:8487/`。用 `.\projects\snap_jump\Stop.cmd -Port 8487` 停止该局。浏览器刷新会重新加载控制页。修改组件内的 C 文件或烘焙资源后，请重启用于测试的实例，以免继续使用旧模块。重启会清除该进程里的通关标记。

## 画面内触控测试

[单机页](../tools/sim/play.html)的 `touch-pad` 标记之间是三种模拟器共用的样式、模板和输入处理。[联机服务](../tools/sim/duo_http.py)在加载页面时嵌入该片段。触控层盖在画布上，原生帧、回放和快照不包含按钮。每个触点按下时确定动作，互斥的左右触点先按优先，跳跃可同时按住。

用新开的试玩局运行[触控回归](../tools/sim/check_glass.js)。需要可由 Node.js 加载的 `playwright` 包，Windows 使用 Edge。先启动对应模拟器，再从项目目录执行，可只传其中一个网址。测试会重开 1-1，请勿对正在游玩的房间运行。

```powershell
node tools/sim/check_glass.js http://127.0.0.1:8486/ http://127.0.0.1:8491/ http://127.0.0.1:8501/
```

检查浅三角和水平布局、间隙、拖动、反向冲突、手指分别抬起、取消、失焦及刷新。向右跑跳需要实际越过第一道沟，联机逐席检查客机起跳，单机丢弃一帧请求后检查输入归零。浏览器模拟触摸结果不能代替实机握持测试。

## 一帧怎样运行

1. [试玩页](../tools/sim/play.html)把按键、触屏和角色选择转成动作。浏览器显示 Host 返回的原生画面、状态提示，并播放短音效。
2. [原生适配层](../components/app_game_runtime/README.md)按席位合并输入，管理当前人数、选关、暂停和各人数的通关标记。席位从 0 开始，界面编号从 1 开始。一个实例拥有一局游戏状态。
3. [游戏模型](../components/app_game/README.md)每步推进 1/60 秒。坐标单位为 1/16 像素，原点位于屏幕左上方，角色坐标锚定在双脚中点。[motion.c](../components/app_game/motion.c)解算水平移动和碰撞，再处理起跳、下降与落点。搭车只继承支撑者实际移动的距离。
4. 草原由 [rooms.c](../components/app_game/rooms.c) 统计压板重量，判定桥、门、落水和通关。邮局由 [mail.c](../components/app_game/mail.c) 判定张网、交接、投箱和集合。[app_game.c](../components/app_game/app_game.c) 更新草原镜头并生成回放校验值。矿车由 [mine.c](../components/app_game/mine.c) 独立计算压杆、起跳、换手和同一步碰撞。邮局和矿山镜头固定。[view.c](../components/app_game_runtime/view.c) 把游戏画到 480 × 480 的 RGB565 帧缓冲。

一位角色在一个集合里只占一位。例如四人局 `plate = 3` 表示 1、2 号在左板，`far = 12` 表示 3、4 号在右板，两边都贡献两份重量。每位乘客沿 `support` 找到底座，底座离板则整塔卸重。接触式触发点仍读角色本人的脚下表面。判断是否站稳还要检查整条支撑链，因为乘客的水平速度相对于下方队友。

| 字段 | 调试用途 |
| --- | --- |
| `players[].floor` 与 `support` | 接触面枚举和支撑席位，−1 表示无人托举 |
| `plate` 与 `far` | 当前近侧和远侧木板上的成员位集合 |
| `bridge` 与 `deck` | 下桥和上桥是否存在，0 表示消失 |
| `charge`、`lift`、`unlocked` | 站稳计时、机关进度和出口解锁状态 |
| `crew` 与 `upper` | 1-4 风车启动时的上组成员和已通过上桥的成员 |
| `falling`、`wet`、`retry` | 断桥失足、触水成员和全队重开剩余步数 |
| `ready` 与 `cleared` | 本关已到终点的队员，以及当前人数的通关标记。草原占位 0～3，邮局占位 4～7，矿山 3-3占位 10 |
| `mail.pad`、`mail.net` | 每席站稳的所属垫号和张网步数。站在队友帽子上时垫号为 0 |
| `mail.armed`、`mail.release` | 选定张网和主动松手待处理的席位集合。网张满需连续静止 12 步 |
| `mail.start`、`mail.end`、`mail.returning` | 当前阶段各封信的起点、终点和回程标志。未启用的信起终点均为 0 |
| `mail.pos`、`mail.flight` | 各信位置和剩余飞行步数。0 待发或未启用，1～6 对应 A～F，在途时仍记出发垫，7 已盖戳 |
| `mail.spring`、`mail.launched`、`mail.seals` | 等待弹射的垫号，正在弹射的席位集合，已点亮的邮垫集合。A、C、E 对应 1、4、16 |
| `mail.swap`、`mail.owners` | 0 尚未换位，1 正在换位，2 本轮已完成。六个邮垫的负责席位从 0 起算，每轮按位置交换 |
| `mail.round`、`mail.stops`、`mail.targets` | 仅用于 2-3。轮次从 0 到 3。`stops` 表示每封信需停下的位置，7 需先投箱，0 无限制。`targets` 在换位中按席位给出必须站稳的实际垫号，其他时间为 0 |
| `mail.box` | 仅回程出现。模式 0 待取、1 搭肩、2 腾空、3 掉包、4 送达。`leg` 为从 0 起算的当前段，`gate` 表示本段已越杆，`drops` 为累计掉包次数 |
| `mail.box.base`、`top`、`next_base`、`next_top` | 底座和上层的席位，从 0 起算。下一组不存在时返回 −1。包裹横坐标 `x` 和横杆横坐标 `bar` 使用像素 |

查看 `/api/v1/state` 可只读检查一局。开多个标签页会共享同一个实例。自动化测试使用独立 Host，避免覆盖试玩中的队伍。

## 疯狂矿山 3-3

本关独立选关，关号 11、动作 93、进度位 `0x400`。3-3 的「联机演示」通过第一段，在第二段第六拍让 2 号压反，自动从第二盏矿灯重试，最后一路跑到终点。网页和 C 绘制共同使用 `sj_mine_action` 的建议，判定只看输入、实际高度和邻车压杆。每次发车后，`mine.step` 从 1 开始。段内第 n 拍的中心步为 `144 + (n - 1) × 54`。1 号最先过，后车每节落后一拍。

- `mine.section` 从 1 到 3。三段的障碍数分别为 5、7、9。段长为 `144 + (障碍数 + 车数 - 2) × 54 + 24` 步。`elapsed` 是前面各段长度之和加上本段 `step`。过段时清输入，并在下一步自动续跑。撞车后保留段号，清空本段进度与助力，停车等按键。R 重开整关。
- 原生 SJ v7 复用第 27 字节（从 0 起算）记录段号。解码时按人数和段号核对累计距离。客机过段时切换输入批次，跳过跨段插值。只有第三段全部通过才允许 `won`。
- `mine.beat / total` 是当前拍号和总拍数。`due` 是距本拍中心的有符号步数。`action` 依次为 0 无动作、1 向左、2 向右、3 小跳、4 高跳。
- `lean`、`press`、`air` 记录各席方向、连续压板步数和剩余滞空步数。`source` 和 `wrong` 保存起跳时压向本车和压向另一侧的邻居位集合。实际助力只需一人，两人同帮不会增高。
- `beam`、`rock`、`roof`、`blame` 分别记录撞低梁、撞石、撞棚和压反的席位。所有车辆同一步检查完才启动 96 步定格，重试清旧输入。

在项目目录执行以下命令。浏览器回归另需 Node、Playwright、Edge 和已启动的对应联机房。

```powershell
.\.venv\Scripts\python.exe tools/sim/check_mine_ride.py
.\.venv\Scripts\python.exe tools/sim/check_mine_codec.py
.\.venv\Scripts\python.exe tools/sim/check_mine_network.py
.\.venv\Scripts\python.exe tools/sim/check_mine_network.py --tail --seed 20261230
.\.venv\Scripts\python.exe tools/sim/check_mine_network.py --cut
# 另开终端运行 .\Six.cmd --level 11 --profile poor
node tools/sim/check_mine_keys.js http://127.0.0.1:8501/ --delay-ms 150
```

联机测试在每段故意压反一次再从该段续跑。`--tail` 改测六人第二段第七拍的车尾双撞，`--cut` 在第三段最后一辆车腾空时断开末席两秒。测试按每端的 HTTP 地址发键，房主不等回执。客机记录每个还原状态的步号、哈希和进度，关闭后在 `.codex-runs/mine-inputs/<时间戳>/` 核对。浏览器测试则按各席页面已显示的提示计时，独立延迟后发出键盘事件。详见[矿山三段联机测试](testing.md#矿山三段联机测试)。

## 云端邮局

在游戏目录执行 `.\Duo.cmd --level 5` 从双人第一封信开始，或用 `.\Six.cmd --level 8` 打开六人往返。两个启动器都接受内部关号 1～8 和 11。房主点「联机演示」发送控制码 86，启动器重开当前邮局关卡并播放[对应人数的按键路线](../tools/sim/mail_demo.py)。草原的演示固定进入 1-3。

| 关卡 | `--level` | 选关动作 | 通关位 | 路线 |
| --- | --- | --- | --- | --- |
| 2-1 第一封信 | 5 | 87 | `0x10` | 相邻两人一组，奇数人数时首组三人。各组独立投箱 |
| 2-2 请到下一站 | 6 | 88 | `0x20` | 一封信从 A 到 F，在 A、C、E 先弹起下一位队友，点亮高处开关 |
| 2-3 加急邮件 | 7 | 89 | `0x40` | [三轮交叉换位](cloud-post-office.md#六个邮垫怎么分)。双人依次交换 AB、CD、DE，六人等三封信都到位后改换中间搭档，最后一封到 E 再三对齐换 |
| 2-4 邮局大忙日 | 8 | 90 | `0x80` | 送一到三封 A→F，去信全部盖戳后，搭肩把大包裹从 F 运到 A |

草原仍用 81～84 选关。通关后动作 85 按内部关号顺序前进，1-4 接 2-1，2-4 接 1-1。每种人数独立记录八关进度，通关标记与游戏哈希分开核对。Host 热重载后，选择人数并在第一步前发送 `96 + (cleared & 15)` 和 `128 + (cleared >> 4)`，可合并此前两章的通关标记。

单机换人可夹住已张满的网。联机时向各席位的 `/api/v1/input` 发送 `{"mask":0}` 表示主动松手，发送 `{"cancel":true}` 会走动作 `120 + 席位`，撤销张网和待处理的松手。失焦、按住超时或手动操作时断线恢复都要走取消，已发出的信仍保留目的垫。每次交接或盖戳需 18 步。2-1 至 2-3 集齐邮戳后，全员在不同垫上直接落稳 12 步即可过关。2-4 在最后一组搭肩越杆、把包裹送回 A 时过关。

2-1 保留 [SJ v3](../components/app_game_runtime/private/duo_codec.inc)，2-2 和 2-4 使用 SJ v4，2-3 三轮换位使用 SJ v5。邮局镜头固定，2-2 借用镜头的两个字节传弹射席位与开关，2-3 的两个字节分别传换位阶段和轮次，按人数和轮次推导每席新目标。去程复用原机关的 9 字节存张网、到达席位和信。每封信高 3 位存位置，低 5 位存剩余飞行步数。双人状态体仍为 63 字节，六人为 92 字节，另加 4 字节 CRC。原生绘制直接读取当前机关。弹射、点灯、换位、掉包、越杆和交包时跳过跨状态插值。

2-4 最后一枚邮戳落下时，`flags` 的 `0x20` 位置位，`mail.returning` 变为真，清空信件和旧网。原来的 9 字节改存到达席位及[包裹](../components/app_game/parcel.c)位置、段号、模式、越杆位、掉落次数。分工与杆位由人数和段号推算。2-3 每轮开始换位、2-4 开始运包时刷新输入批次，防止旧的按住跳键变成起跳。回程演示只发[各席位方向和跳键](../tools/sim/parcel_demo.py)。

在游戏目录运行以下测试。先按上文配置 Python 和编译器，脚本会自行创建独立实例。

```powershell
.\.venv\Scripts\python.exe components/app_game/tests/check_mail.py
.\.venv\Scripts\python.exe tools/sim/check_post_routes.py
.\.venv\Scripts\python.exe tools/sim/check_post_network.py
```

- [输入测试](../components/app_game/tests/check_mail.py)覆盖提前松手、取消、暂停、分组、错人弹射、偏航、换位未齐和包裹回程。
- [路线测试](../tools/sim/check_post_routes.py)覆盖四关五档人数的 20 条路线，逐步还原快照，并逐人撤去原地跳键输入做 80 次检查。
- [联机测试](../tools/sim/check_post_network.py)在混合弱网下通过双人和六人各席位的 HTTP 端口操作，按步核对房主记录、客机还原日志与回执。可加 `--levels 8 --players 6` 单测六人往返。结果写入 `.codex-runs/post-network/<时间戳>/`。用 `--levels 7 --cuts` 验证信件在途和第三轮人物腾空时的断线恢复。只加 `--cuts` 则检查 2-4 投信前和掉包后的断线恢复，详见[测试记录](testing.md#云端邮局整章弱网测试)。

## 六模拟器联机

在游戏目录运行 `.\Six.cmd`，等同 `.\Duo.cmd --players 6 --port 8501`。控制页使用 8501～8506 六个连续端口，按进程分别请求原生画面和发送按键。默认仍可单独启动双人模式。两人和六人共用快照协议 6，旧锁步协议只支持两人。

1. [启动器](../tools/sim/duo.py) 依次编译原生模块，启动一个房主与五个独立客机进程。每个客机只连房主。各连接有独立的按键队列、确认进度、故障队列和随机数生成器。2～6 号的种子依次为指定种子到指定种子加 4。
2. 房主每步只计算一次与上一步的字节差异，按各端确认的进度发送最近最多 6 步。六人草原用 SJ v2，邮局用 SJ v3 至 v5，矿山用 SJ v7，均为 32 字节公共字段、每席 10 字节和 4 字节 CRC，共 96 字节。每个座位独立保存支撑编号，解码时拒绝越界和循环支撑。客机插值时沿支撑链计算叠塔高度。增量消息还包含确认、步号和最近历史。完整 JSON 对照模式另有 Base64 和 JSON 开销。
3. 任一客机发生断线，全队冻结并清空按键。健康连接先处理完前面的消息并确认冻结，随后等房主发送新的起始状态。只有故障连接重新建立 TCP。所有座位恢复同一份最新快照并通过校验后再推进。不支持客机进程退出后重新入局。
4. [网络面板的数据](../tools/sim/duo_stats.py) 来自房主的 `GET /api/v1/network`。在线时按最近约 1.5 秒计算 CPU 和总发送速率。CPU 100% 表示一个逻辑核，计入房主的原生处理和 HTTP 线程。发送速率按实际写入五个 TCP 流的快照消息字节计，包括冗余状态，排除握手、浏览器 HTTP 帧和底层网络头。步率指房主物理步率，不代表各屏刷新率。
5. 物理调度、插值和模拟网络延迟使用 `time.perf_counter()`。本机 Python 3.12 的 `time.monotonic()` 分辨率约 15.6 毫秒，无法准确计量子毫秒处理耗时。

在项目目录运行以下测试。前三条用自动端口，最后一组需要单独启动 `.\Six.cmd` 并安装 Playwright CLI 和 Edge。

```powershell
.\.venv\Scripts\python.exe tools/sim/check_six.py
.\.venv\Scripts\python.exe tools/sim/check_six_inputs.py
.\.venv\Scripts\python.exe tools/sim/check_duo_codec.py

playwright-cli -s=six open http://127.0.0.1:8501/ --browser=msedge
playwright-cli -s=six resize 1280 900
playwright-cli -s=six run-code --filename=tools/sim/measure_six.js
playwright-cli -s=six close
```

[固定路线](../tools/sim/check_six.py) 以真实 60 Hz 时钟跑四档网络和定点故障。`--quick` 只跑正常和定点故障。[六端输入测试](../tools/sim/check_six_inputs.py) 从各 HTTP 端口发送按键，动作边界等待输入确认，控制路线不漂移。这两项会各自保存 JSON 到 `.codex-runs/six-check/<时间戳>/`。[浏览器脚本](../tools/sim/measure_six.js) 每轮在新的 1-3 页面运行，轮换席位顺序让六人一起跳，重开后再重复，结果输出到终端。详见[测试记录](testing.md#六人独立模拟器)。

## 双模拟器联机

在游戏目录执行 `.\Duo.cmd --level 3`。可用 `--no-browser` 只启动服务，或用 `--port 8511` 指定一对连续的本机端口。修改源码后需重启双人进程。`Play.cmd` 和 `Stop.cmd` 仍只管理单机预览。

[duo.py](../tools/sim/duo.py) 顺序编译两份原生模块，用两个进程各自持有一份 GenericHostRuntime、C 游戏状态和 RGB565 帧缓冲。两台模拟器通过一条本机 TCP 连接交换消息。步号从零开始，暂停、落水、重开和选关时仍单调递增，与游戏内的 tick 分开。

默认走[房主快照模式](../tools/sim/duo_snapshot.py)，协议版本为 6。进度从 8 位扩为 16 位，帧和回执各多 1 字节。

1. [双屏控制页](../tools/sim/duo.html) 分别向两个 HTTP 端口的 `/api/v1/input` 发送各自的 `mask`，左、右、跳的权重为 1、2、4。端口决定席位。选关、重开、暂停等命令只由房主端口的 `/api/v1/control` 接收。持续按住时每 180 毫秒刷新一次，失焦或超过 600 毫秒未刷新时取消输入。
2. 客机将按下、松开和取消依次编号，未确认的变化约每 10 毫秒重发一次。房主按编号去重，按步消费，随下行快照确认已入队的编号。房主命令、重生、换位或转入运包和换连接会更新输入批次，旧按键不会进入新一轮。
3. 房主每秒推进 60 步，独自执行原生物理与机关判定。收发为非阻塞操作，延迟与丢弃在两个方向分开排队。每次发送最新状态，最多携带最近 6 步中尚未确认的状态，避免为一次丢包停步。客机忽略旧步号，在本地 C 模块还原每个新状态，独立计算并回传最近的 `state_hash` 和 `cleared`。两端核对失败会停止该局。
4. 双人[原生快照](../components/app_game_runtime/private/duo_codec.inc)在草原使用 SJ v1，在邮局使用 SJ v3 至 v5，矿山用 SJ v7，均为 63 字节状态加 4 字节 CRC。常规游戏消息以二进制传输，握手、重连或完整 JSON 对照时由 [Python 适配层](../tools/sim/duo_codec.py) 编成 92 个 Base64 字符。玩家位置、速度、支撑、输入锁存、场景机关和通关进度均可还原。箭头和风铃跟随本端席位，进程间不传画面。
5. [HTTP 适配层](../tools/sim/duo_http.py) 同时发布原生画面和对应的状态。网页独立读取两端最新帧，只在步号相同时比较校验值。客机在约 13 毫秒内对连续运动的位置和镜头插值，始终用原生绘制函数。起跳、换支撑、承重变化、断桥、落水、暂停和重置等边界直接使用当前快照。状态与哈希始终来自真实快照，`render_alpha` 表示显示进度。
6. 房主回放[草原](../tools/sim/duo_demo.py)、[邮局](../tools/sim/mail_demo.py)或[矿山 3-3](../tools/sim/mine_demo.py)的两席固定输入，客机走正常快照链路。重开或选关可以中止演示。上行验证另用实际 HTTP 按键完成。

加 `--lockstep` 可启动旧版协议 2 做对照。旧版每步征集客机输入，两端各推进一次，房主等到相同结果才发布。网页向客机的 `/api/v1/frame?seq=步号` 请求配对帧，超过最近 16 步返回 409。旧版回归命令为 `.\.venv\Scripts\python.exe tools/sim/check_duo.py` 和 `.\.venv\Scripts\python.exe tools/sim/check_network.py`。

### 快照传输与丢包恢复

双人和六人都默认用[增量传输](../tools/sim/duo_wire.py)。每秒仍发 60 次更新，物理、原生画面、插值和校验标准保持不变。用 `.\Six.cmd --full-snapshots` 可在同一份代码里对照原来的完整 JSON 消息。这个开关仅切换消息编码，`--lockstep` 仍是更早的双人锁步模式。

- 建房与重连先用 JSON 发送完整的 SJ 状态，恢复时清除旧输入、延迟队列和增量历史。其余游戏消息使用小端二进制。长度、类型和连接代数共 7 字节，末尾有 4 字节 CRC-32，控制消息可以与二进制消息在同一个 TCP 读取缓冲区连续出现。
- 下行包先写首步号和已接收的客机按键编号。每步写入输入批次、演示位置、游戏哈希、通关位、编码长度和完整 SJ 校验码，随后是变化的字节偏移与新值。无变化时只传元数据。如果差异不比完整状态小，直接传完整状态。房主为五条链路共用一次计算结果，发送时按各自确认步号选取连续后缀。
- 客机只需要已安装的最新状态。例子中，房主还只收到第 10 步的确认，客机已在第 13 步，收到第 11～16 步时直接以第 13 步为基准，还原第 14～16 步。整包过期就忽略。确认落后超过 6 步时，包内第一步用完整状态，其余步仍可用差异。收到首包即可恢复，可能跳过更早的中间画面。包和每个新状态的校验都通过后才开始载入。
- 上行同样使用二进制，连续按键变化用最新编号和未确认的按键序列表示。每条快照回执仍单独带步号、哈希和通关标记，允许中间跳步。统计的房主发送量只计下行。

固定路线、丢包恢复和格式校验可在游戏目录依次运行。

```powershell
.\.venv\Scripts\python.exe tools/sim/check_duo_wire.py
.\.venv\Scripts\python.exe tools/sim/check_six.py --full-snapshots
.\.venv\Scripts\python.exe tools/sim/check_six.py
.\.venv\Scripts\python.exe tools/sim/check_six_recovery.py
.\.venv\Scripts\python.exe tools/sim/check_six_inputs.py
```

### 弱网测试与恢复

```powershell
.\Duo.cmd --profile poor --seed 20261229
.\.venv\Scripts\python.exe tools/sim/check_snapshots.py
.\.venv\Scripts\python.exe tools/sim/check_snapshot_inputs.py
.\.venv\Scripts\python.exe tools/sim/check_duo_codec.py
```

首条命令打开试玩页，可通过「网络测试」切换配置。后三条命令会自动分配端口，可在另一个终端分别执行。固定路线覆盖四档网络和定点故障，`--quick` 只跑正常和定点故障。输入测试用两端真实 HTTP 请求走混合弱网路线。两种报告分别写入 `.codex-runs/snapshot-check/<时间戳>/`。编解码回归使用四条双人回放和断桥演示。

如已安装 Playwright CLI 和 Edge，可在新开的 1-3 控制页复测客机延迟。保持模拟器运行，在项目目录另开终端执行以下命令。脚本会操作当前房间，切换网络、起跳和重开。每轮用新页面启动。

```powershell
playwright-cli -s=sjmeasure open http://127.0.0.1:8491/ --browser=msedge
playwright-cli -s=sjmeasure resize 1280 900
playwright-cli -s=sjmeasure run-code --filename=tools/sim/measure_duo.js
playwright-cli -s=sjmeasure close
```

| 档位 | 单向延迟 | 游戏消息丢弃概率 |
| --- | --- | --- |
| normal | 0 | 0 |
| delay | 10 ± 3 ms | 0 |
| loss | 0 | 10% |
| poor | 25 ± 10 ms | 10% |

[网络模拟层](../tools/sim/duo_network.py) 对游戏消息施加均匀分布的延迟抖动和随机丢弃。下行在发送前处理，上行在房主读取后、应用前处理。模拟允许乱序，浏览器 HTTP 和操作系统网络不受影响。固定随机种子不能固定线程调度和消息数量。

点「断线 2 秒」会关闭 TCP 连接并冻结游戏，两个窗口各自停在已显示的最后一帧。房主检测到套接字故障或 4 秒未收到有效回传、快照确认持续停滞时，也会重新建连。自动测试的断开时间为 750 毫秒。重连清空等待发送的消息与输入，启动器仅通过本机管道通知新连接端口。两端核对房间标识、连接代数和进程号，客机载入房主最新的完整状态并回传步号、哈希和通关标记，确认后再继续。断线前未送达的中间帧可能跳过。仅支持两个进程仍存活时的短时断线。

## 修改和验证

- 改动地形时同步检查 [app_game.h](../components/app_game/include/app_game.h) 中的坐标、碰撞面、绘制位置和试玩提示。先跑双人和六人，再覆盖奇数人数。
- 变更承重规则时，同时测试塔顶起跳、底座离板、两岸各一座塔和上层搭车到岸。桥的存在逐步计算，出口解锁可以保持。
- 新增一关时，检查选关编号、过关标记宽度、下一关循环、视野边界、角色出生位置和重试。为每档人数添加一条确定的输入路线和至少一个明确失败的场景。
- 修改公开组件接口时更新组件 README。提交前参阅[工程质量指南](../tools/quality/README.md)，并在[测试记录](testing.md)中记录复现命令和覆盖范围。

## 美术资源

[bake.cjs](../tools/art/bake.cjs) 用矢量图形描述角色、地形和机关。通过 Sharp 光栅化后，按行压缩成 [art.inc](../components/app_game_runtime/private/art.inc)。仓库包含生成结果，普通试玩无需 Node.js。重绘素材时，在游戏仓库根目录运行以下命令。

```powershell
npm install --prefix tools/art --no-save --package-lock=false sharp@0.35.5
node tools/art/bake.cjs
git diff --stat -- components/app_game_runtime/private/art.inc
```

检查渲染效果后，将原画脚本和生成文件一起提交。不要手工修改压缩数组。

## 设备边界

这里验证的是电脑原生模拟器。多板无线同步、硬件输入、实际帧率和断线恢复仍需开发和单独验收。设备目标为 `esp32s31`，工作区要求 ESP-IDF 提交 `7b9cc1ac79f865983f59bb8ff3ff43eb74ff1dbe`。开始设备工作前按父工作区指南核对 SDK、Vibe Mode、分区与设备身份。电脑试玩不需要刷机。
