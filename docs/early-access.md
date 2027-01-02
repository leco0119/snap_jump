# 咔嗒一起跳 · EA 2 试玩指南

[下载 v0.1.0-ea.2](https://github.com/leco0119/snap_jump/releases/tag/v0.1.0-ea.2)　选下文对应的 ZIP。GitHub 自动生成的 Source code 留给开发者。两个 ZIP 的 SHA-256 值见同一页的 `SHA256SUMS.txt`。

## EA 2 试玩提示

- [在线试玩](https://leco-snap-jump-0119.alightalgae512.chatgpt.site/)和 Web 离线包都能从草原主页进入全部 16 关。点任一顶帽子，看谁能借肩敲响铃铛。
- 在板子上，左右两侧从顶边到屏幕中线都能跳。下方两角控制方向，按住方向时可以用另一只手跳。
- **2-4 双人**　上面的人挂上钩就松开跳键。下面的人从杆下穿过去，在左侧 B 或 C 停稳。顶牌变绿后，下面的人保持不动，上面的人再按一次跳。杆上打勾就可以一起向左走。
- **3-3、3-4**　看队友的牌，喊出这一拍该跳的帽号。每次只有一人需要跳，人数越多，报号的时间越长。

## 电脑直接玩

解压名称以 `Web.zip` 结尾的文件，用支持 WebAssembly 的桌面浏览器打开 `SnapJump.html`。点小人看借肩起跳，再点「一起出发」，选关和人数。关卡和画面都在本地运行，无需服务器。刷新或关闭页面会清掉本次进度。

- 自己玩用 A / D 移动，W 或空格跳。点击小人、按数字键或按 Tab 可以换人。
- 两人共用键盘，第二人用 J / L 移动，I 跳。更多角色的按键见游戏页面。多人同时按键受键盘冲突限制。
- 按 P 暂停，按 R 从本关开头重来。卡住时先看「目标」，再按需展开「线索」和「详解」。
- 此包只提供本地同屏玩法。开发用的 [Duo.cmd](../Duo.cmd) 和 [Six.cmd](../Six.cmd) 需要从源码运行，在本机模拟多屏联机，覆盖前三章。

## Mosaico 单板

解压名称以 `Mosaico.zip` 结尾的文件，里面的 `.irisfw` 用于 **ESP-Mosaico、ESP32-S31、16 MiB Flash、兼容 Vibe Mode 0.2 及保留分区布局**。包中仅有应用和分区表，固件清单的基础版本为 `0.1.0`。这是单板包，安装在两块板上也不会自动配对。更新会替换当前应用并重启，先保存需要保留的进度和数据。

在[配套 ESP-Mosaico 工作区](https://github.com/esp-mosaico/esp-mosaico-vibe/tree/1872fd88c01d7807556d01fd2a19864e40a307c9)按[项目说明](../README.md)放置游戏源码。将解压出的 `snap_jump-system-update.irisfw` 放在工作区根目录，在该目录列出设备，核对目标后替换下面的设备 ID。

```powershell
python mosaico.py iris list --project projects/snap_jump
python mosaico.py iris system-update --project projects/snap_jump --device-id YOUR_DEVICE_ID --bundle ./snap_jump-system-update.irisfw
```

让工具执行兼容性检查，确认重启后出现游戏主页。若设备或布局不符，请停下并查阅[官方更新方式](https://github.com/esp-mosaico/esp-mosaico-vibe/blob/1872fd88c01d7807556d01fd2a19864e40a307c9/docs/mosaico-cli.md#select-an-update-method)。已装有自用双板版的玩家要保留无线功能，请继续使用自己的配对构建。

## 自己配对两块板

1. 在游戏源码根目录将 [radio_pair.example.h](../radio_pair.example.h) 复制为 `radio_pair.local.h`。将 A 和 B 分别替换为两块不同板子的出厂 MAC，各按原顺序填写 6 个十六进制字节。示例地址仅说明格式。
2. 只构建一次，将生成的**同一个私有固件包**分别装到两块板上。构建目录首次生成随机联机密钥，另开一个构建目录会得到不同的密钥。请保管好配对文件、构建目录和私有固件，勿上传到公开仓库。
3. 当「一起出发」两边亮起绿色信号格时，谁先有效点按并松手，谁就成为蓝帽 1 号主机。估计相差 4 毫秒以内时由 A 板担任。橙帽 2 号能看到 1 号正在按的关卡。回到主页即可再选主机。

| 1 号按住 1-4 | 2 号看到同一关高亮 |
| --- | --- |
| ![主机选关](screens/lobby-host.png) | ![队友等待](screens/lobby-guest.png) |

## 从源码复现

**离线包**使用与模拟器相同的 C 源码及 Raylib Lite Engine Host。按 [README](../README.md) 准备好工作区和虚拟环境，在游戏源码根目录运行以下命令。最后一行是可选的离线冒烟测试，需要 Node.js、Playwright 和 Chromium，也可以设置 `BROWSER_CHANNEL=msedge`。

```powershell
.\.venv\Scripts\python.exe tools/release/browser.py --zig .\.venv\Lib\site-packages\ziglang\zig.exe --output build-host/SnapJump.html
node tools/release/check_browser.cjs build-host/SnapJump.html
```

**板端构建**使用 ESP-IDF `7b9cc1ac79f865983f59bb8ff3ff43eb74ff1dbe`。在工作区根目录激活该 SDK，运行 `python mosaico.py doctor`，然后运行 `python mosaico.py game build --project projects/snap_jump`。新工作区首次解析依赖后，如果提示缺少 `gen_bmgr_codes`，按[板级配置说明](https://github.com/esp-mosaico/esp-mosaico-vibe/blob/1872fd88c01d7807556d01fd2a19864e40a307c9/docs/game-development_CN.md)生成配置后再构建。

```powershell
$project = (Resolve-Path projects/snap_jump).Path
$env:IDF_EXTRA_ACTIONS_PATH = "$project/managed_components/espressif__esp_board_manager"
idf.py -C "$project" bmgr -c "$PWD/submodule/raylib-lite-engine/examples/boards/esp-mosaico/bmgr" -b esp_mosaico
Remove-Item Env:IDF_EXTRA_ACTIONS_PATH
python mosaico.py game build --project projects/snap_jump
```

保持配对配置不变。已配置配套 ESP-Iris 主机环境时，运行 `cmake --build projects/snap_jump/build --target system-update-bundle` 可在 `build` 中得到 `snap_jump-system-update.irisfw`。安装时按上文对每台设备明确指定同一份包。无配对文件时构建日志应显示 `single board (public)`，有配对文件时应显示 `local wireless pair (private image)`。

[测试范围](testing.md) · [双板操作与恢复联机](../README.md#双板无线试玩) · [提交试玩反馈](https://github.com/leco0119/snap_jump/issues)
