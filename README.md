# 咔嗒一起跳 · Snap & Jump

**初遇草原 · 0.1.0 电脑试玩版**　一个人站在队友的帽子上，两人一起给木板加重。乘客突然起跳，桥上的队友可能就掉进河里了。

这是一个基于 ESP-Mosaico 和 Raylib Lite Engine 的合作平台游戏。四个小关、2～6 个角色，共用同一张地图和一个 480 × 480 视野。机关按人数调整，全员到达方格终点才能过关。当前可单人换角色，也可两人共用键盘。多台设备各自操控一个角色是后续计划。

| 1-3　先别松脚 · 四人 | 1-4　风车开门 · 六人 |
| --- | --- |
| ![两岸各有一座双人塔，同时压满两块板](docs/screens/relay.png) | ![三人在下方守住右板，队友正从上层过桥](docs/screens/mill.png) |

[游戏设计与人数表](docs/design.md) · [开发与复现](docs/development.md) · [测试记录](docs/testing.md) · [初版方案与地图](docs/initial-plan/plan.md)

## 第一次运行

以下命令用于 Windows x64、Git 和 Python 3.14。已有配套 ESP-Mosaico 工作区时，从工作区根目录执行克隆游戏的那一行及后续命令即可。已有游戏源码时跳过克隆。

```powershell
git clone https://github.com/esp-mosaico/esp-mosaico-vibe.git Mosaico
Set-Location Mosaico
git checkout 1872fd88c01d7807556d01fd2a19864e40a307c9
git submodule update --init submodule/esp-mosaico-utils submodule/esp-mosaico-bsp submodule/raylib-lite-engine
git clone https://github.com/leco0119/snap_jump.git projects/snap_jump
python -m venv projects/snap_jump/.venv
.\projects\snap_jump\.venv\Scripts\python.exe -m pip install -r projects/snap_jump/tools/sim/requirements-win.txt
.\projects\snap_jump\Play.cmd
```

游戏放在工作区的 `projects/snap_jump`。模拟器从父工作区加载引擎和 CLI。首次启动会编译 C 代码。默认端口是 8486。

## 操作

双击 [Play.cmd](Play.cmd)，等待浏览器打开[本地模拟器](http://127.0.0.1:8486/)。旧版试玩页如果一直开着，按 F5 刷新一次。右侧可以选关、换人数、隐藏提示。关闭网页会保留当前局，双击 [Stop.cmd](Stop.cmd) 可以退出本地服务。通关标记按人数分别保存到本次模拟器进程结束。

| 操作 | 按键 |
| --- | --- |
| 左右移动 | A、D 或 ←、→ |
| 跳跃 | 空格、W 或 ↑，落稳后再按可继续跳 |
| 换人 | 1～6、Tab、Shift + Tab 或点角色和头像 |
| 同键盘的第二人 | J、L 移动，I 跳，控制当前编号的下一位，最后一个编号之后回到 1 号 |
| 暂停、重开 | P 或 Esc 暂停，R 重开当前关 |
| 过关后 | Enter 下一关，1-4 结束后再按回到 1-1 |
| 选关、切换人数 | 点击上方的关卡或人数。会重新开始所选关卡 |
| 音效 | 点击顶部扬声器切换 |

**搭肩和搭车。** 小人之间不能互穿，走到身边会停下，想换位置就跳过去。站到队友头上后松开方向键，队友往前走、往回走或停下，你都会跟着。自己移动或起跳就能下车。两对队员还能搭出三层人塔。

**承重木板按整座人塔计重。** 1-2 的长板、1-3 的两岸木板和 1-4 的高台与右板都按每人一份重量计算。底下的人踩板，头顶的乘客也算。乘客跳起就减重，落回就恢复。底下的人离板，整座人塔的重量一起移走。独立按钮只认直接接触，搭车不会多按一个按钮。

**过桥时看两边的勾。** 1-3 两块板控制同一座桥，任一边满勾就有桥，两边都缺重才断桥。1-4 两块板各管一座桥。两岸都没有护栏，没桥时独自走出岸边也会落水。只要有人落水，全队都会在约 0.8 秒后从本小关起点重开，已过关卡的标记保留。

<details>
<summary>展开查看四关的过法</summary>

| 小关 | 关键配合 |
| --- | --- |
| 1-1 等我一下 | 在两块箭头牌附近按住向右起跳。第一人先到坡上，再把后面的伙伴带过第一道沟。每个人都要从岸上亲自跳过两次。被驮过河不能代替自己起跳 |
| 1-2 最后一个怎么办 | 一人先去墙脚。队友靠紧，按住向右跳上帽子。落稳再向右跳上长板，走到最右给下一人腾位置。除留守者外所有人站稳，台阶升起。最后一人跳上矮阶，再跳上高台 |
| 1-3 先别松脚 | 四人局可以先让三人挤上左板，一人过桥，后面再补位。也可以搭人梯送两人跳到对岸。只要右板踩满两人，桥就会伸出来，站稳后出口打开。守板人等队友上岸再走。过桥时挨到守板人，可以按住 D 跳过去 |
| 1-4 风车开门 | 一人站在左岸黄色标记上托举。队友靠紧，起跳后轻点 D 落到帽子上，再原地跳穿木板，先上去的人往左站紧。高台撑下桥，下组过河压住右板。右板撑上桥，上组先走到风车旁的固定平台，下组再离开右板去终点，最后上组落下来集合。信封预告下一章「云端邮局」，无需拾取 |

| 队伍 | 1-2 上层 | 1-3 左／右 | 1-4 上／下 |
| --- | --- | --- | --- |
| 2 | 1 | 1／1 | 1／1 |
| 3 | 2 | 1／2 | 1／2 |
| 4 | 3 | 2／2 | 2／2 |
| 5 | 4 | 2／3 | 2／3 |
| 6 | 5 | 3／3 | 3／3 |

</details>

## 运行和回放

这是单台电脑上的一局原生游戏，可以单人轮换或双人共用键盘。浏览器只转发原生画面、处理输入、显示控制面板和播放本地短音效。多开标签页共享同一个游戏和操控编号。本版不含多板无线联机或实机触控。

启动器优先使用项目内的 `.venv`，日志与缓存放在 `.codex-runs`。若默认端口被占用，可用 `Play.cmd -Port 8487`，退出时用 `Stop.cmd -Port 8487`。

在工作区根目录运行以下命令。交互模拟器占用前台终端，测试可另开终端并重新设置 PATH。

```powershell
$game = (Resolve-Path projects/snap_jump).Path
$env:PATH = "$game\.venv\Scripts;$game\tools\sim\win;$env:PATH"
python mosaico.py game sim --project projects/snap_jump --listen 127.0.0.1 --port 8486
python projects/snap_jump/tools/sim/check.py
python mosaico.py game sim --project projects/snap_jump --headless --scenario projects/snap_jump/tools/sim/replays/1-4-6p.json --frames 1776
```

[检查脚本](tools/sim/check.py) 通过 Host 动作接口逐帧验证四关五种人数，检查队伍没有离开画面、身体没有重叠、全员通关、下一关、重开、实时计重、断桥落水和全队重开。还会逐人撤去操作，检查 80 种缺席情况。[碰撞测试](tools/sim/contact_checks.py) 验证拦截、跳过、搭肩、驮运、人塔、暂停与随机输入。20 条通关回放存放在 [replays](tools/sim/replays/) 与保留原路径的 [1-2 六人回放](tools/sim/replay6.json)。文件内的 frames 是回放帧数。改动玩法并核对过结果后，可用 `check.py --record` 更新回放。

## 设计存档

下载源码后可以直接用浏览器打开以下 HTML。GitHub 文件页展示源码。早期原型中的碰撞、承重和重试规则已有调整，以[现行设计](docs/design.md)为准。

- [初版图文方案](docs/initial-plan/index.html)包含四关地图、风车分工演示、八章规划和多板联机设想。
- [共享镜头](docs/concepts/shared-camera.html)演示队尾如何影响横向和纵向移动。
- [三种合作机关](docs/concepts/coop-rooms.html)按人数对比弹射、接力和矿车玩法。
- [人力电梯](docs/concepts/snap-lift.html)记录早期拼屏构想。

标有 `SPDX-License-Identifier: Apache-2.0` 的文件对应[许可全文](licenses/Apache-2.0.txt)。

玩法在 [app_game](components/app_game/README.md)，图像和输入映射在 [app_game_runtime](components/app_game_runtime/README.md)。[原画源](tools/art/bake.cjs) 使用 Node.js 和 sharp 将原创静态素材打包到 [art.inc](components/app_game_runtime/private/art.inc)。日常运行不需要 Node.js。改动组件后重启模拟器，确保使用新的原生模块。
