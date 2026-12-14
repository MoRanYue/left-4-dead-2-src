# Left 4 Dead 2 Source

![splash](https://cdn.hackclub.com/01a246b2-f860-74f3-836f-7c239849a89a/l4d2.png)

An archival mirror of the leaked Left 4 Dead 2 / Source engine development tree. This archive contains 12,923 files, approximately 2.33 GB uncompressed.

## What's in here

- Left 4 Dead 2 client, server, and shared gameplay code under `game/`, in the `terror` directories ("Terror" was the internal codename for Left 4 Dead). This covers the survivors, survivor bots, common infected, the Witch, the HUD, and game modes like Realism.
- Source engine components, including rendering, networking, audio, particles, and scripting.
- Hammer editor source, Valve Project Creator (VPC) scripts, development tools, and precompiled libraries.
- Code directories for some other projects, including `ep3`, `cstrike2`, `infested`, `portal2`, `tf2`, and `dod`.

The presence of another project's directory does not establish that its complete source is included. This snapshot has not been built or verified as complete by this repository's maintainer.

## Known gaps

The Windows client project ([`game/client/client_left4dead2.vpc`](game/client/client_left4dead2.vpc)) links against `ceglib.lib`, Steam's CEG (Custom Executable Generation) DRM library, from `devtools/bin/ceg/A4ABE88C-9326-44d8-9CB7-B010AA12644F/`. That library is not in this archive, so the Windows client target will fail to link as shipped with `LNK1181: cannot open input file 'ceglib.lib'`.

The CEG calls in the game code are all wrapped in `#if defined(USE_CEG)`, with [empty fallbacks in `game/client/cdll_client_int.h`](game/client/cdll_client_int.h#L57-L62), so a build without CEG should be possible by editing the client VPC:

- Drop `USE_CEG` from [`$PreprocessorDefinitions`](game/client/client_left4dead2.vpc#L52).
- Drop `ceglib.lib` from [`$AdditionalDependencies`](game/client/client_left4dead2.vpc#L57).
- Remove the three `$PreLinkEvent` blocks that run [`mingle.exe`](devtools/bin/mingle.exe) ([Debug](game/client/client_left4dead2.vpc#L15-L20), [Release](game/client/client_left4dead2.vpc#L30-L35), and [all configurations](game/client/client_left4dead2.vpc#L71-L76)).
- Remove the [`$FunctionOrder`](game/client/client_left4dead2.vpc#L58) line, which reads the `functionorder.txt` that mingle generates.

## 中文：如何编译并运行（Windows + Visual Studio 2026）

> 这一节是实测整理的中文构建/运行教程；上面的英文说明保留原样。
> 目标：把这份 2013 年的源码树在 VS2026 下编出可运行的 DLL，并用**零售版资产**启动，零售安装本身保持只读。

### 0. 前置条件

- Windows 10/11 x64；
- Visual Studio 2026（或任意带 **MSVC v145（x86/x64）** 与 Windows SDK 的 VS，安装“使用 C++ 的桌面开发”）；
- PowerShell 7（`pwsh`）；
- Git + Git LFS（`git lfs install`）；
- Steam 已登录，并已安装零售版 Left 4 Dead 2（只复用它的资产，不修改它）。

### 1. 克隆

```powershell
git lfs install
git clone https://github.com/MoRanYue/left-4-dead-2-src.git
cd left-4-dead-2-src
```

### 2. 先编客户端（最快跑通）

```powershell
pwsh -File build\build_client_vs2026.ps1
```

脚本会：用 VPC 重新生成 `game/client/client_left4dead2.vcxproj` → 切到 v145 工具集 →
去掉仓库缺失的 CEG/DRM 与 mingle 步骤 → 给 2013 年的预编译库打 `_MSC_VER=1600` 兼容补丁（只改副本，不动仓库二进制）→ MSBuild 编译链接。

产物：`game\client\Release_left4dead2\client.dll`（约 7 MB）。

### 3. 编译整套 26 个模块（可选，得到完整自编译 bin）

通用构建器（对每个模块做 VPC 生成、项目补丁、预编译库阴影副本、MSBuild）：

```powershell
pwsh build\build_module.ps1 -ProjectDir <模块目录> -VpcArgs '+<项目名>','/left4dead2' -DropChromeHtml
```

| 模块（DLL） | 目录 | VPC 项目 |
| --- | --- | --- |
| client | `game\client` | `+client`（用第 2 步的脚本） |
| server | `game\server` | `+server` |
| engine | `engine` | `+engine` |
| tier0 / tier1 / vstdlib | `tier0` / `tier1` / `vstdlib` | `+tier0` / `+tier1` / `+vstdlib` |
| materialsystem | `materialsystem` | `+materialsystem` |
| shaderapidx9 | `materialsystem\shaderapidx9` | `+shaderapidx9` |
| shaderapiempty | `materialsystem\shaderapiempty` | `+shaderapiempty` |
| stdshader_dx9 / stdshader_dbg | `materialsystem\stdshaders` | `+stdshader_dx9`（该目录一次生成两个项目） |
| studiorender | `studiorender` | `+studiorender` |
| datacache | `datacache` | `+datacache` |
| filesystem_stdio | `filesystem` | `+filesystem_stdio` |
| inputsystem | `inputsystem` | `+inputsystem` |
| launcher | `launcher` | `+launcher` |
| vgui2 | `vgui2\src` | `+vgui_dll` |
| vgui_controls | `vgui2\vgui_controls` | `+vgui_controls` |
| vguimatsurface | `vguimatsurface` | `+vguimatsurface` |
| gameui | `gameui` | `+gameui` |
| vscript | `vscript` | `+vscript` |
| matchmaking | `matchmaking` | `+matchmaking` |
| serverbrowser | `serverbrowser` | `+serverbrowser` |
| soundsystem | `soundsystem` | `+soundsystem` |
| vaudio_speex | `engine\voice_codecs\speex` | `+vaudio_speex` |
| valve_avi | `avi` | `+valve_avi` |

示例：

```powershell
pwsh build\build_module.ps1 -ProjectDir engine -VpcArgs '+engine','/left4dead2' -DropChromeHtml
pwsh build\build_module.ps1 -ProjectDir game\server -VpcArgs '+server','/left4dead2' -DropChromeHtml
pwsh build\build_module.ps1 -ProjectDir vgui2\src -VpcArgs '+vgui_dll','/left4dead2' -DropChromeHtml
pwsh build\build_module.ps1 -ProjectDir avi -VpcArgs '+valve_avi','/left4dead2' -DropChromeHtml
```

> `valve_avi` 依赖仓库里的 `build\thirdparty\binkw32.lib`（已随仓库提供），运行期驱动零售自带的 `binkw32.dll`。

把各模块产物汇总到 `build\selfbin\Release_left4dead2`：

```powershell
$out = 'build\selfbin\Release_left4dead2'
New-Item -ItemType Directory -Force $out | Out-Null
$dirs = @(
  'game\client\Release_left4dead2','game\server\Release_left4dead2','engine\Release_left4dead2',
  'tier0\Release','tier1\Release','vstdlib\Release','materialsystem\Release',
  'materialsystem\shaderapidx9\Release','materialsystem\shaderapiempty\Release',
  'materialsystem\stdshaders\Release','studiorender\Release','datacache\Release',
  'filesystem\Release','inputsystem\Release','launcher\Release',
  'vgui2\src\Release','vgui2\vgui_controls\Release','vguimatsurface\Release','gameui\Release',
  'vscript\Release','matchmaking\Release','serverbrowser\Release','soundsystem\Release',
  'engine\voice_codecs\speex\Release','avi\Release')
foreach ($d in $dirs) { Copy-Item "$d\*.dll" $out -Force -ErrorAction SilentlyContinue }
```

### 4. 用零售资产运行（沙箱，零售只读）

```powershell
pwsh build\run_sandbox.ps1 -Launch -Args '-game','left4dead2','-insecure','-novid','-windowed'
```

- 脚本按 `build\sandbox.json` 用 junction 把零售目录链接进 `sandbox\`，再把 `build\selfbin` 里的 DLL 覆盖到沙箱的 `bin\`、`left4dead2\bin\`；**零售安装本身不被写入**；
- 零售不在默认 Steam 路径时，改 `build\sandbox.json` 的 `retailDir`；
- 第一次运行需要 Steam 已登录（appid 550）；`-insecure` 是加载自编译 DLL 的代价，不能连 VAC 服；
- 只换个别 DLL（如只换 `client.dll`）时，见 `build\SANDBOX.md` 第 3.2 节。

### 5. 已知问题 / 排障

- `LNK1181: cannot open input file 'ceglib.lib'`：仓库缺 CEG 库；第 2/3 步的脚本已自动去掉 `USE_CEG`、`ceglib.lib` 和 mingle 步骤，无需手改。
- 主菜单 Bink 影片右边缘有洋红棋盘格：自编译 `valve_avi` 的纹理未覆盖区域上屏，属观感问题，不影响进地图游玩。
- 零售 2026 的 DLL 不能和这套 2013 源码混用（tier0/vstdlib 的 ABI 不同）：整套自编译时不要加载零售的 `valve_avi.dll`、`shaderapidx9.dll`、`matchmaking.dll`。
- 崩溃排查：沙箱根目录的 `veh_crash.log`（含 dbghelp 符号）与 `left4dead2_crash_*.mdmp`。
- 沙箱原理/配置字段/排障详见 `build\SANDBOX.md`；单模块构建细节见 `build\VS2026_BUILD.md`。

## Where this came from

Details of the leak were [posted to Twitter by @gabefollower](https://x.com/gabefollower/status/2129216931857084711) which made me look into this matter. I found the actual files after looking in the VCC Discord and snagged a copy for myself. I verified that the contents of this repo match the screenshots posted by @gabefollower.

## Grab a copy yourself

One of the libraries is stored with [Git LFS](https://git-lfs.com/) due to its large size. With Git LFS installed:

```sh
git lfs install
git clone https://github.com/3kh0/left-4-dead-2.git
```

You can also use the [GitHub download ZIP](https://github.com/3kh0/left-4-dead-2/archive/refs/heads/main.zip) function to grab a copy.

## Legal

Original code and assets belong to Valve, Turtle Rock Studios, and their respective authors. This is an unofficial archive for educational purposes only. Any existing copyright and license notices are included.
