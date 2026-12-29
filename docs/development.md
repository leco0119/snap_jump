# 开发与复现

建议先通读[当前规则](design.md)，再打开 [1-3 的四人回放](../tools/sim/replays/1-3-4p.json)和[关卡判定](../components/app_game/rooms.c)对照。仓库只包含 `snap_jump` 应用。引擎、板级支持和 CLI 由 ESP-Mosaico 工作区提供。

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

## 一帧怎样运行

1. [试玩页](../tools/sim/play.html)把按键、触屏和角色选择转成动作。浏览器显示 Host 返回的原生画面、状态提示，并播放短音效。
2. [原生适配层](../components/app_game_runtime/README.md)按席位合并输入，管理当前人数、选关、暂停和各人数的通关标记。席位从 0 开始，界面编号从 1 开始。一个实例拥有一局游戏状态。
3. [游戏模型](../components/app_game/README.md)每步推进 1/60 秒。坐标单位为 1/16 像素，原点位于屏幕左上方，角色坐标锚定在双脚中点。[motion.c](../components/app_game/motion.c)解算水平移动和碰撞，再处理起跳、下降与落点。搭车只继承支撑者实际移动的距离。
4. [rooms.c](../components/app_game/rooms.c)按本步落点统计压板重量，再判定桥、门、落水和通关。[app_game.c](../components/app_game/app_game.c)更新摄像机并生成回放校验值。[view.c](../components/app_game_runtime/view.c)把游戏画到 480 × 480 的 RGB565 帧缓冲。

一位角色在一个集合里只占一位。例如四人局 `plate = 3` 表示 1、2 号在左板，`far = 12` 表示 3、4 号在右板，两边都贡献两份重量。每位乘客沿 `support` 找到底座，底座离板则整塔卸重。接触式触发点仍读角色本人的脚下表面。判断是否站稳还要检查整条支撑链，因为乘客的水平速度相对于下方队友。

| 字段 | 调试用途 |
| --- | --- |
| `players[].floor` 与 `support` | 接触面枚举和支撑席位，−1 表示无人托举 |
| `plate` 与 `far` | 当前近侧和远侧木板上的成员位集合 |
| `bridge` 与 `deck` | 下桥和上桥是否存在，0 表示消失 |
| `charge`、`lift`、`unlocked` | 站稳计时、机关进度和出口解锁状态 |
| `crew` 与 `upper` | 1-4 风车启动时的上组成员和已通过上桥的成员 |
| `falling`、`wet`、`retry` | 断桥失足、触水成员和全队重开剩余步数 |
| `ready` 与 `cleared` | 本关已到终点的队员和当前人数的四关完成标记 |

查看 `/api/v1/state` 可只读检查一局。开多个标签页会共享同一个实例。自动化测试使用独立 Host，避免覆盖试玩中的队伍。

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
