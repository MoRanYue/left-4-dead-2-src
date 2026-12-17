# L4D2 沙箱启动（零售安装只读复用）

本文说明 `build/run_sandbox.ps1` 的用法、目录布局、切换自编译 DLL 的方式和常见排障。目标是**不改动零售安装**（`E:\SteamLibrary\steamapps\common\Left 4 Dead 2`）的前提下，让引擎从沙箱目录加载 DLL 和资产。

---

## 1. 快速开始

仓库根目录执行（PowerShell 5.1 或 PowerShell 7 均可）：

```powershell
cd D:\GITHUB\left-4-dead-2

# 1) 只搭沙箱，不启动；适合先检查 junction/DLL 清单
powershell -NoProfile -ExecutionPolicy Bypass -File .\build\run_sandbox.ps1 -NoLaunch

# 2) 搭好并启动（需要 Steam 已运行且已登录）
powershell -NoProfile -ExecutionPolicy Bypass -File .\build\run_sandbox.ps1

# 3) 重建布局（零售更新、链接损坏、想重新复制 cfg/bin 时）
powershell -NoProfile -ExecutionPolicy Bypass -File .\build\run_sandbox.ps1 -Rebuild -NoLaunch
```

默认值：

| 项 | 默认值 |
| --- | --- |
| 零售目录 | `build\sandbox.json` 的 `retailDir`，否则必须 `-RetailDir` |
| 沙箱目录 | `<仓库根>\sandbox` |
| 自编译 DLL 来源根 | `<仓库根>` |
| 配置 | `build\sandbox.json` |
| 启动参数 | `-game left4dead2 -insecure -novid -windowed -console -condebug` |

脚本会启动 `sandbox\left4dead2.exe`，工作目录是沙箱根；1 秒后检查进程是否存活并打印 PID。进程退出码、`console.log` 末尾 20 行会在启动失败时打印出来。

---

## 2. 沙箱布局与原理

```
sandbox\
├─ left4dead2.exe                 ← 零售 exe 复制（l4n 修改版；见“已知限制”）
├─ left4dead2.ico / d3d9.dll / steam_appid.txt
├─ bin\                           ← 真实目录：先复制零售 bin（约 200 MB），再用自编译 DLL 覆盖
├─ left4dead2\                    ← 真实目录（不能整体 junction，因为要覆盖 bin 子目录）
│  ├─ bin\                        ← 真实目录：复制零售 client/server/matchmaking*.dll，再覆盖
│  ├─ cfg\ save\ downloads\       ← 真实目录：从零售复制一份，游戏只写这里
│  ├─ materials\                  ← 真实目录：复制约 6.5 MB，避免 materials\temp 写入零售
│  ├─ screenshots\                ← 真实目录：空目录，截图只落本地
│  ├─ console.log                 ← 本地可写文件（-condebug 输出）
│  ├─ pak01_*.vpk                 ← 文件符号链接 → 零售（不复制 13.7 GB）
│  ├─ gameinfo.txt / steam.inf 等 ← 小的非 VPK 文件复制到本地
│  ├─ addons\ sound\ maps\ ...    ← junction → 零售对应子目录
│  └─ ...
├─ config\ platform\ update\ ...  ← junction → 零售对应目录
├─ crash_dumps\                   ← 真实空目录
├─ sandbox_manifest.json          ← 本次布局/DLL 来源清单
└─ .l4d2-sandbox-marker.json      ← 标记“这个目录由脚本创建”，-Rebuild 的前提
```

### 为什么不是整体 junction？

- `left4dead2\` 必须出现一个**真实**的 `bin\` 子目录，才能放自编译的 `client.dll`。Windows 的 junction 只能链接整个目录，不能链接单个文件，所以 `left4dead2` 只能“真实目录 + 每个子项 junction”。
- 根 `bin\` 同理：真实目录 + 复制零售 bin + 覆盖自编译 DLL。
- `left4dead2\*.vpk` 是单个文件，不能用 junction；脚本优先创建**文件符号链接**（本机已开启 Developer Mode，普通权限可用）。若机器不允许符号链接：
  - 自动模式会尝试硬链接；但 D: 与 E: 是不同卷，硬链接不可用；
  - 此时脚本会**直接报错**并给出提示；显式加 `-AllowAssetCopy` 才会复制 VPK（约 13.7 GB）。
- 其余目录全部 junction，不占空间、不改零售。

### 为什么必须传 `-game left4dead2`？

`launcher.dll` 的默认游戏目录是 `"hl2"`（源码 `launcher/launcher.cpp` 的 `DEFAULT_HL2_GAMEDIR`）。直接从任意目录启动 retail exe 时，如果不传 `-game`，它会去找 `hl2\gameinfo.txt` 而失败。脚本发现参数里没有 `-game` 时会自动补 `-game left4dead2`，并让游戏目录相对沙箱工作目录解析。`-insecure` 关闭 VAC/安全模式，只用于沙箱/本地测试。

### 写保护策略

- 零售目录**只读**：脚本只对零售做 `Get-ChildItem` / `Copy-Item -Source` / 创建链接，从不写入。
- 所有可写状态（`cfg`、`save`、`downloads`、`materials`、`screenshots`、`console.log`、根级缓存/配置）都在沙箱内。
- 剩余 junction（`addons`、`sound`、`resource` 等）理论上是只读资产目录；如果游戏在沙箱里下载/安装 Workshop 内容，可能写 `addons`，这是已知的少量残余风险（见第 8 节）。

---

## 3. 切换“全零售 / 部分自编译 / 全部自编译”

DLL 来源由 `build\sandbox.json` 控制。`modules` 是模块列表，`dllOverrides` 是逐文件覆盖表（优先级最高）。

### 3.1 全零售（验证沙箱本身）

`build\sandbox.json` 当前就是全零售：

```json
"modules": [],
"dllOverrides": {}
```

空数组表示“不收集任何自编译模块”，`bin\` 和 `left4dead2\bin\` 全部来自零售复制。`sandbox_manifest.json` 中 `dllSummary.selfBuilt` 应为 0。

### 3.2 部分自编译（推荐日常使用）

只把已经编译好的模块加入 `modules`：

```json
"modules": [
  { "path": "game/client", "configuration": "Release_left4dead2" },
  { "path": "engine", "configuration": "Release_left4dead2", "required": true }
],
"dllOverrides": {}
```

- `path` 相对 `-ModuleDir`（默认仓库根）。
- 每个模块扫描 `<path>\<configuration>\*.dll`，默认 `Release_left4dead2`。
- `required: true` 表示输出目录不存在时直接报错；默认 `false`，未编译的模块只警告并跳过。
- 自动去向：
  - `client.dll`、`server.dll`、`matchmaking.dll`、`matchmaking_ds.dll`、`game_shader_generic*.dll` → `left4dead2\bin\`
  - 其他所有 DLL → `bin\`
- 没有自编译的 DLL 继续用零售副本（manifest 标记为 `retail-fallback`），所以可以一个模块一个模块地替换。

### 3.3 全部自编译

把所有已编译模块都列进去（或只列输出 DLL 的模块），例如：

```json
"modules": [
  { "path": "game/client",              "configuration": "Release_left4dead2" },
  { "path": "game/server",              "configuration": "Release_left4dead2" },
  { "path": "engine",                   "configuration": "Release_left4dead2" },
  { "path": "filesystem",               "configuration": "Release_left4dead2" },
  { "path": "materialsystem",           "configuration": "Release_left4dead2" },
  { "path": "vgui2",                    "configuration": "Release_left4dead2" },
  { "path": "vguimatsurface",           "configuration": "Release_left4dead2" },
  { "path": "inputsystem",              "configuration": "Release_left4dead2" },
  { "path": "soundsystem",              "configuration": "Release_left4dead2" },
  { "path": "studiorender",             "configuration": "Release_left4dead2" },
  { "path": "datacache",                "configuration": "Release_left4dead2" },
  { "path": "vphysics",                 "configuration": "Release_left4dead2" },
  { "path": "scenefilecache",           "configuration": "Release_left4dead2" },
  { "path": "tier0",                    "configuration": "Release_left4dead2" },
  { "path": "vstdlib",                  "configuration": "Release_left4dead2" }
],
"dllOverrides": {}
```

> 模块名以仓库实际目录为准；不确定时先不加 `required`，脚本会打印“module output not found, skipping”。

### 3.4 逐文件覆盖

模块输出目录里混有多个 DLL、或想把某个 DLL 放到非默认位置时用 `dllOverrides`（键是沙箱内相对路径，值是相对 `-ModuleDir` 的源文件）：

```json
"dllOverrides": {
  "left4dead2/bin/client.dll": "game/client/Release_left4dead2/client.dll",
  "bin/engine.dll": "engine/Release_left4dead2/engine.dll",
  "bin/filesystem_stdio.dll": "filesystem/Release_left4dead2/filesystem_stdio.dll"
}
```

键也可以只写文件名（`"client.dll"`），脚本按 3.2 的自动规则决定目录。`dllOverrides` 覆盖同名模块扫描结果；源文件不存在会直接报错。

### 3.5 修改后生效

```powershell
# 改了 modules / dllOverrides 后，重新收集并覆盖（不需要 -Rebuild，因为 bin 会被重新覆盖）
powershell -NoProfile -ExecutionPolicy Bypass -File .\build\run_sandbox.ps1 -NoLaunch
```

`-Rebuild` 只用于重建 junction/复制零售基线；日常换 DLL 不必重建。

---

## 4. 配置字段

`build\sandbox.json`：

| 字段 | 说明 |
| --- | --- |
| `retailDir` | 零售根目录（含 `left4dead2.exe`）。命令行 `-RetailDir` 优先 |
| `sandboxDir` | 沙箱根目录；相对路径相对**仓库根**。默认 `sandbox` |
| `moduleDir` | 自编译 DLL 来源根；相对路径相对仓库根。默认 `.` |
| `assetLink` | `auto` / `symlink` / `hardlink` / `copy`。默认 `auto`（跨卷时 symlink，失败则报错） |
| `modules` | 模块数组；`[]` = 全零售；缺省该键 = 默认扫 `game/client` |
| `dllOverrides` | 逐文件覆盖表，优先级最高 |
| `extraArgs` | 启动参数数组；不含 `-game` 时脚本自动补 `-game left4dead2` |

命令行参数优先于配置。`-AllowAssetCopy` 只在无法创建文件链接时生效，会复制 VPK（约 13.7 GB），默认不复制。

---

## 5. 生成物与验证

### `sandbox_manifest.json`

关键字段：

```json
{
  "retailDir": "E:\\SteamLibrary\\steamapps\\common\\Left 4 Dead 2",
  "sandboxDir": "D:\\GITHUB\\left-4-dead-2\\sandbox",
  "junctions": [ { "path": "left4dead2/sound", "target": "E:\\..." } ],
  "assetLinks": [ { "path": "left4dead2/pak01_000.vpk", "mode": "symlink", "target": "E:\\..." } ],
  "dlls": [
    { "path": "left4dead2/bin/client.dll", "source": "retail-fallback", "sha256": "...", "retailPath": "E:\\..." },
    { "path": "bin/engine.dll", "source": "self-built", "sha256": "...", "sourcePath": "D:\\...\\engine\\Release_left4dead2\\engine.dll" }
  ],
  "dllSummary": { "total": 56, "selfBuilt": 0, "retailFallback": 56 },
  "launch": { "args": ["-game","left4dead2","-insecure","-novid","-windowed","-console","-condebug"], "pid": 12345 }
}
```

每次运行都会重写该文件；`-NoLaunch` 时 `launch.pid` 为 `null`。

### 检查清单

```powershell
# junction 数量
(Get-Item .\sandbox\left4dead2\sound).LinkType          # Junction
(Get-Item .\sandbox\left4dead2\bin).LinkType            # 空 → 真实目录
Test-Path .\sandbox\left4dead2\pak01_000.vpk            # True（符号链接）
Test-Path .\sandbox\left4dead2\gameinfo.txt             # True（本地复制）

# 进程存活
Get-Process left4dead2 | Select-Object Id, StartTime, Path

# 控制台日志（游戏内 `-condebug`）
Get-Content .\sandbox\left4dead2\console.log -Tail 30
```

### 零售未被修改的证据

脚本自身不写零售；另外可用 DLL 的时间戳对比：

```powershell
(Get-Item 'E:\SteamLibrary\steamapps\common\Left 4 Dead 2\left4dead2\bin\client.dll').LastWriteTimeUtc
```

运行沙箱前后该值应完全一致。

---

## 6. 启动参数

默认：

```
-game left4dead2 -insecure -novid -windowed -console -condebug
```

- `-game left4dead2`：必须。让 launcher 使用 `left4dead2` 作为游戏目录（相对沙箱工作目录）。
- `-insecure`：关闭 VAC/secure 模式，允许加载未签名/自编译 DLL；不能加入 VAC 服务器。沙箱测试必须保留。
- `-novid`：跳过开场视频，启动更快。
- `-windowed`：窗口化，便于观察/关闭。
- `-console`：显示控制台。
- `-condebug`：把控制台输出写到 `left4dead2\console.log`（相对游戏目录，即沙箱内）。

### 整套自编译 bin（全部 25 个 DLL 都是自编译）时

在默认参数后追加 `-nomenuvid`：

```
-game left4dead2 -insecure -novid -nomenuvid -windowed -console -condebug
```

- `-nomenuvid`：让 gameui 跳过 Bink 主菜单影片（`l4dbasepanel.cpp` 里 `InitBackgroundMovie` 直接返回，回退到产品背景图）。
  不加载零售 2026 版 `valve_avi.dll`——它与 2013 版 tier0/vstdlib 接口 ABI 不兼容，会在主菜单启动阶段
  以 `valve_avi.dll+0x5b56` → `tier0.dll+0x893f` 崩溃（VEH 日志可复现）。
- 仓库里没有 valve_avi/Bink SDK 源码（`public\avi` 只有 `iavi.h`/`ibik.h`），因此目前无法自编译出替代实现。

---

## 7. 排障

### 启动前脚本报“Steam is not running”

先启动 Steam 并登录。游戏即使从沙箱启动也会调用 `SteamAPI_Init`；脚本不会尝试登录。

### 启动后 1 秒内退出

脚本会打印 `sandbox\left4dead2\console.log` 的最后 20 行。常见原因：

- Steam 未运行/未登录；
- 自编译 DLL 与零售引擎 ABI 不匹配（先切回全零售验证沙箱）；
- 缺 DLL：看 `sandbox\bin` / `left4dead2\bin` 是否有对应文件，manifest 里是否标成 `retail-fallback`；
- ReShade 的 `d3d9.dll` 与当前环境冲突：可临时删除 `sandbox\d3d9.dll`（脚本下次只在缺失时复制，不会自动补回）；
- 零售游戏或另一个沙箱实例已在运行：`hl2_singleton_mutex` 只允许一个实例；脚本在重建前会检测并报错。

### 没有 `console.log`

- 确认 `extraArgs` 包含 `-condebug`，且没有在命令行把它覆盖掉；
- 确认 `sandbox\left4dead2\console.log` 是真实文件而不是 junction（脚本会强制创建本地文件）；
- 游戏可能在 filesystem 初始化前就退出；这时看 Windows 事件查看器、`sandbox\left4dead2_d3d9.log`（ReShade）、`sandbox\crash_dumps`。

### `Could not create a file link ...`

Windows 默认只允许管理员或开启 Developer Mode 的用户创建符号链接。处理：

1. 设置 → 隐私和安全性 → 开发者选项 → 打开“开发人员模式”；或
2. 以管理员身份运行 PowerShell；或
3. 加 `-AllowAssetCopy` 复制 VPK（约 13.7 GB，耗时取决于磁盘）。

### `-Rebuild` 被拒绝

说明沙箱目录非空且没有 `.l4d2-sandbox-marker.json`。确认它不是别的重要目录后，手动删除该目录，或先备份；脚本不会删除“没有标记”的非空目录。

### 修改了配置但 DLL 没变

- 确认 `modules` 里模块路径/配置名正确（默认 `Release_left4dead2`）；
- 脚本运行日志会打印 `module DLL: ... -> ...` 和 `self-built overlay: ...`；
- 如果同名 DLL 同时出现在模块扫描和 `dllOverrides`，以后者为准；
- 用 `Get-Content sandbox\sandbox_manifest.json` 检查 `source` 字段。

### 沙箱占用了多少空间

- `bin` 零售基线约 200 MB；
- `left4dead2\bin` 约 152 MB（不含 `server.dll.idb`）；
- `cfg`/`save`/`downloads`/`materials` 约 17 MB；
- 根 exe/d3d9/ico 约 8 MB；
- VPK 是符号链接，几乎不占空间。

总计约 0.4 GB。`-AllowAssetCopy` 会额外增加约 13.7 GB。

---

## 8. 已知限制 / 注意

1. **l4n 补丁不在支持范围**：零售 exe 是 l4n 修改版（365 KB），脚本复制的 `left4dead2.exe` 仍是它；`left4neko.dll`、`l4n*.log` 等第三方文件按用户要求忽略。换回官方 exe 后同样可用。
2. **残余写入风险**：`addons`、`sound`、`resource`、`scenes`、`maps` 等仍是 junction。正常启动/进主菜单不会写它们；但如果在沙箱里订阅/下载 Workshop 或让游戏生成某些缓存，个别路径可能落回零售。严格只读场景可后续把这些目录也改成“真实目录 + 逐子项 junction”。
3. **`-insecure`**：不能连 VAC 服务器；这是沙箱加载自编译 DLL 的代价。
4. **单实例**：`hl2_singleton_mutex` 是全局的，零售游戏和沙箱不能同时运行。
5. **Steam 云/成就**：沙箱仍使用同一个 Steam 帐号与 appid 550，可能影响云存档/成就记录；建议测试用小号或离线模式。
6. **零售更新**：零售更新后建议 `-Rebuild` 刷新基线（`bin`、`cfg`、根文件、VPK 链接目标）；不重建时脚本会按“零售更新则覆盖”的规则复制较新的 bin，但根级本地文件只在缺失时复制。
7. **零售 2026 模块不能和 2013 源码混用**：零售 `bin`/`left4dead2\bin` 里的 DLL 是按新接口编译的，和本仓库快照的 tier0/vstdlib/engine 存在 ABI 差异。典型表现：零售 `valve_avi.dll` 调自编译 tier0 崩溃；零售 `matchmaking.dll` 缺 `CreateDisposableKeyValuesSystem` 导出；零售 `shaderapidx9.dll` 在 `CStdMemAlloc::InternalFree` 里崩溃。因此“整套自编译 bin”要么全换，要么保持零售基线不动。
8. **Bink 影片 / `valve_avi`**：仓库没有 Valve 的 `valve_avi` 源码，但 `public\avi\ibik.h` 接口完整，现已按接口自行实现（`avi\valve_avi.vpc`，驱动零售自带 `binkw32.dll`），整套自编译时**不再需要 `-nomenuvid`**。不要加载零售 `valve_avi.dll`（2026 版，和 2013 快照的 tier0/CRT 不兼容）。6.1 里的 `-nomenuvid` 仍可作为排障开关。
9. **Speex 语音编解码**：`engine\voice_codecs\speex` 原先链接 2013 预编译的 `source\win32\libspeex\Release\libspeex.lib`，它按 /MD 编译、与 /MT 的 `vaudio_speex.dll` CRT 不同；`Voice_Init` 每次开局都会触发 `speex_warning_int` → `fprintf(stderr)` 崩溃（VEH 栈：`speex_warning_int+0x19` → `_lock_file`）。现已改为从 `source\libspeex\*.c` 源码编译进 `vaudio_speex.dll`。如果仍然崩溃，可临时加 `+voice_enable 0` 规避。
10. **`vstdlib` 额外导出**：零售 2026 的 `vstdlib.dll` 有 `CreateDisposableKeyValuesSystem`（2013 快照没有），零售 `matchmaking.dll` 会导入它。本仓库的 `vstdlib\keyvaluessystem.cpp` 已补上一个等价实现，避免和零售侧模块交叉加载时报“无法定位程序输入点”。

---

## 9. 崩溃日志（VEH + dbghelp 符号）

自编译的 `tier0.dll` 在 `DllMain` 里安装了一个 first-chance VEH（`tier0\veh_crashlog.cpp`），把崩溃写到沙箱根目录：

- `veh_crash.log`：每次异常一行 `[veh] #N thread=... code=... addr=... at 模块+偏移`，随后是 32 帧原始栈；
  致命异常（`0xC0000005`/`0xC00000FD`/`0xC0000409` 等）还会追加 `[veh] #N symbols:` 段，用 dbghelp
  解析成 `模块+偏移 函数+位移 [源文件:行号]`。
- `veh_crash_<pid>_<n>.dmp`：前 3 个致命异常各写一个 minidump（可用 WinDbg/VS 打开）。

符号来源：`run_sandbox.ps1` 会把每个自编译 DLL 对应的 PDB 复制到
`bin\symbols\`、`left4dead2\bin\symbols\`（对应 DLL 旁边的 `symbols` 子目录）；VEH 的 dbghelp 搜索路径是
`<exe 目录>;<exe>\symbols;<exe>\bin\symbols;<exe>\left4dead2\bin\symbols`，可用环境变量 `L4D2_PDB_PATH`
在路径最前面追加自定义 PDB 目录。

`0x40010006`（`DBG_PRINTEXCEPTION_C`，输出调试字符串）和 `0x406D1388`（设置线程名）也会被记录，但属于正常噪声，
不做符号化；真正的崩溃看 `code=0xc0000xxx` 的条目。

---

## 10. 整套自编译 bin 最终验证（2026-12-14）

自编译 DLL 共 26 个（`build\selfbin\Release_left4dead2`）：`client`、`server`、`engine`、
`tier0`、`tier1`、`vstdlib`、`materialsystem`、`shaderapidx9`、`shaderapiempty`、
`stdshader_dx9`、`stdshader_dbg`、`studiorender`、`datacache`、`filesystem_stdio`、
`inputsystem`、`launcher`、`vgui2`、`vgui_controls`、`vguimatsurface`、`gameui`、`vscript`、
`matchmaking`、`serverbrowser`、`soundsystem`、`vaudio_speex`、`valve_avi`。

启动（**不需要 `-nomenuvid`**）：

```powershell
.\build\run_sandbox.ps1 -Launch -Args '-game','left4dead2','-insecure','-novid','-windowed','-condebug','-netconport','27666'
```

验证方法：`-netconport 27666` 是 `engine\netconsole.cpp` 的网络控制台，TCP 连上后可直接发
`status`/`jpeg`/`screenshot`。桌面 `CopyFromScreen` 对 D3D 窗口经常只能抓到白屏，
**游戏内 `jpeg` 才是可靠判据**。实测抓到的画面：

- 主菜单（含背景影片、L4D2 logo、"insecure" 警告框）：`sandbox\left4dead2\screenshots\menu_fix.jpg`；
- 地图 `c1m1_hotel`（手枪视角、HUD、中文字幕、三 bot）：`sandbox\left4dead2\screenshots\shot1.jpg`、
  `sandbox\left4dead2\screenshots\dxvk1.jpg`。

渲染后端两条路径都验证过：

1. 系统 D3D9：把 `sandbox\d3d9.dll` 临时改名为 `d3d9.dll.dxvk_off`；
2. 零售自带的 **DXVK 3.0.2**（`d3d9.dll` 在沙箱根时默认走它，日志 `left4dead2_d3d9.log`）。

已知瑕疵（已修复）：自编译 `valve_avi` 播放主菜单影片时，640x480 窗口右侧约 1/8 与右上角
曾出现洋红棋盘格。根因是程序化纹理只填充了影片矩形、其余 texel 未初始化，UI 却按 0..1
采样。`avi\bik.cpp` 的 `RegenerateTextureBits` 现在填满整张纹理（视频区 memcpy，行尾与
底部补零），纹理恢复 `NextPow2` 尺寸；修复后 `fin_menu.jpg` / `fin_map.jpg` 洋红像素
0/19200，与零售 `valve_avi.dll` 观感一致。

本轮验证前后对零售目录做过 Steam「验证游戏文件完整性」，上述结果复现；除沙箱写入的
`left4dead2\screenshots` 外，零售安装未被修改。

## 11. 与 2026 零售服务器的联机兼容性

零售版当前为 `PatchVersion=2.2.4.3`、`NetworkVersion=2.1.0.0`（2026-11 更新）。实测两个方向：

| 方向 | 结果 | 证据 |
| --- | --- | --- |
| 自编译客户端 → 零售 listen 服 | 被踢 | 客户端日志 `Disconnect: Server uses different class tables.` |
| 零售客户端 → 自编译 listen 服 | 被踢 | 服务端日志 `Dropped ... (Server uses different class tables)` |

通过的部分：UDP 连接建立、`PatchVersion`/`NetworkVersion` 检查通过、Steam 认证通过
（服务端日志出现 `Client "..." connected`）。失败点是 `SendTable` CRC：
`engine\sv_client.cpp:1024-1040` 在 `sv_sendtables` 为 0 时直接
`Disconnect("Server uses different class tables")`；而唯一的下发完整表开关
`sv_sendtables` 是 `FCVAR_DEVELOPMENTONLY`，`engine\cmd.cpp:1200` 在公共 Steam 宇宙
打印 `Unknown command`，只有 `g_bRunningFromPerforce` 或 Steam beta/dev 宇宙才启用
（`engine\host.cpp:4546-4551`）。

VAC 安全服还会被本地拦截：未签名 `client.dll` 触发 `Host_DisallowSecureServers()`
（`engine\cdll_engine_int.cpp:2245-2249`），连接安全服时
`engine\baseclientstate.cpp:1071-1087` 直接 `Disconnect()`（`Access to secure servers is disabled.`）。
这一条来自源码，未对真实 VAC 服实测。

结论：常规条件下无法加入 2026 零售专用服（VAC 或 insecure 均不行），反向混合联机同样
不可行；要与零售版互通必须把 netprop/实体数据表对齐到 2026 版本，本快照没有对应源码。
自建 srcds（同源快照）+ 同源自编译客户端可以正常联机。

附带发现：零售客户端与自编译客户端可同机共存，但需给其中一份的 `bin\launcher.dll` 改掉
`hl2_singleton_mutex` 互斥名，否则会弹 `Only one instance of the game can be running at one time.`
## 12. 客户端网络表初始化与 2026 表对齐（2026-12-14）

### 12.1 纯客户端必须自己初始化 send table

`SendTable_Init` 在全仓库只有 `engine\sv_main.cpp:990`（`SV_InitSendTables`，由
`sv_main.cpp:1162` 调用），纯客户端从不调用它，因此 `g_SendTableCRC` 恒为 0。
而 `engine\sv_client.cpp:1012` 的服务端判定是
`m_nSendtableCRC != SendTable_GetCRC()`，客户端发 0 必然被判"表不同"。

补丁：`engine\client.cpp` 的 `CClientState::SendClientInfo` 在 `SendTable_GetNum() == 0`
且 `serverGameDLL` 可用时，用 `SV_InitSendTables( serverGameDLL->GetAllServerClasses() )`
初始化客户端表并打印 `[sendtable] client init: tables=N crc=XXXXXXXX`。
客户端本来就加载 `server.dll`（`engine\sys_dll.cpp:1287`），所以这一步不需要额外模块。

### 12.2 按 2026 零售 dump 对齐网络表

依据 `build\ghidra\sendtables_2026.json`（304 表 / 1960 属性）与
`SENDTABLES_DIFF.md` 的差异，已改：

- `public\const.h`：`SP_MODEL_INDEX_BITS` 11 → 12（2026 的 `m_nModelIndex` 是 12 位）；
- `DT_BasePlayer` 增加 `m_hLastWeapon`，`DT_LocalPlayerExclusive` 删除它（客户端
  `c_baseplayer.cpp` 与服务端 `player.cpp` 两侧同步迁移）；
- `DT_TerrorGameRules` 增加 `m_bWaterSlowdownEnabled`（bool，1 位，无符号）；
- `DT_WeaponSpawn` 增加 `m_flGlowRange`（float，0 位，`SPROP_CHANGES_OFTEN`）；
- 新增客户端网络类 `C_ScriptBaseButton`（`c_basetoggle.h/.cpp`，
  `DT_ScriptBaseButton` 只有 `baseclass → DT_BaseButton`）。

### 12.3 自编译客户端 ↔ 自编译服务端已可联机

沙箱内用 `-multirun` 起两个进程：一个 listen 服（`+map c1m1_hotel +sv_lan 1
+hostport 27016`），一个客户端 `+connect 172.17.0.1:27016`，结果：
`Connected to 172.17.0.1:27016`、Map c1m1_hotel、Players 2、`unpaused the game`。

### 12.4 为什么仍然连不上零售服

即使表内容对齐，CRC 还依赖**表的注册顺序**：`SendTable_ComputeCRC` 按 `g_SendTables`
顺序逐个哈希（`engine\dt_send_eng.cpp:1139-1183`），而顺序由各模块 `IMPLEMENT_SERVERCLASS_ST`
的链接顺序决定；我们重建的二进制与零售 2026 的顺序不同，CRC 不可能天然相等。

把零售 `server.dll` 直接塞进沙箱当表提供者也不可行：2026 server.dll 启动时
`ConVar::ChangeStringValue`（`convar.cpp:864`）就崩在 2013 engine 的 cvar 联动上
（`Parent cvar in server.dll not allowed (spit_scaling_min_scale)`），ABI 不兼容。

再加上 VAC/Steam 认证（第 11 节）两道路障，结论不变：**自编译 bin 可自建服联机，
不能加入 2026 零售专用服**。

## 13. 2026 专用服强制全表实验：为什么仍然进不去（2026-12-14）

### 13.1 让零售专用服走“全表”路径

零售 srcds 的 `sv_sendtables` 是 `FCVAR_DEVELOPMENTONLY`（`engine\sv_client.cpp:47`），
公开服里改不动。开发版判定见 `engine\host.cpp:4548`：

```
if ( g_bRunningFromPerforce || eUniverse == k_EUniverseBeta || eUniverse == k_EUniverseDev )
    cv->EnableDevCvars();
```

而 `g_bRunningFromPerforce` 来自 `engine\host_cmd.cpp:1541-1545` 读取的
`left4dead2\perforce.inf`（`FSKey=1095007878`）。实验步骤：

1. 在专用服 `left4dead2\` 下放 `perforce.inf`（内容 `FSKey=1095007878`）；
2. `cfg\server.cfg` 写入 `sv_lan 1` + `sm_cvar sv_sendtables 1`（该专用服自带 SourceMod）；
3. `srcds.exe -console -condebug -insecure -game left4dead2 -ip 0.0.0.0 -port 23460 -maxplayers 31 +map c2m1_highway`。

日志确认生效：`[SM] Changed cvar "sv_sendtables" to "1"`。

### 13.2 零售服仍然不发 classinfo / sendtable

自编译客户端 `-multirun +connect 172.17.0.1:23460`，抓到的 signon 消息流是：

```
svc_Print → svc_ServerInfo → net_Tick → net_SetConVar
→ 17 × svc_CreateStringTable → net_SignonState → 之后全是 net_NOP
```

**没有 `svc_SendTable(9)`，也没有 `svc_ClassInfo(10)`**，即使全表路径已经打开。
客户端自报 `tables=277 crc=0x51957671`；零售服 `svc_ServerInfo` 报 `m_nMaxClasses=278`。

### 13.3 客户端本地建表的结果

在 `CClientState::FinishSignonState_New`（`engine\client.cpp:1842`）里，加上 `-retailcompat` 启动参数且
`m_pServerClasses == NULL` 时用本地 server.dll 建表（默认关闭，避免影响普通联机）：

```
DataTable_CreateClientTablesFromServerTables();
DataTable_CreateClientClassInfosFromServerClasses( this );
LinkClasses();
RecvTable_CreateDecoders( serverGameDLL->GetStandardSendProxies(), false );
```

实测 `classes=277`（比 2026 服少 1 个，推测是新增的 `CScriptBaseButton`），实体流随后崩在
`RecvTable_MergeDeltas`（`engine\dt_recv_eng.cpp:657`）——2026 的属性索引/位宽与 2013
解码器对不上，属于协议级差异。`CL_CopyNewEntity` 的 `m_pServerClasses` 空指针检查
（`engine\cl_ents_parse.cpp:332`）保留作防御。

### 13.4 结论

2026 专用服需要“2026 的 ServerClass 清单 + 属性表 + 解码器”，仅靠 2013 源码打补丁
补不出来；即便补齐，还要过 VAC 与 Steam 认证（第 11 节）。本仓库保留的实验代码默认
不激活（仅在服务器不发 classinfo 时触发），普通自建服联机不受影响。
`build\srcds_ctl.ps1` 是实验用的 srcds 控制脚本（stdin 通道），不属于正常游戏流程。
## 14. 只改客户端、不动服务器的 CRC 实验（2026-12-14）

第 13 节的前提是“服务端开 `sv_sendtables 1`”。本节验证**完全不动服务器**（`sv_sendtables`
保持默认 0、不加 `perforce.inf`）时，只改客户端能否过 CRC 握手。

### 14.1 服务端 CRC 从哪里来

`SendTable_ComputeCRC()` 按 `g_SendTables` 的注册顺序哈希表名、属性数、每属性的
type/name/flags 以及嵌套表名/exclude 名/数组元素数/low/high/bits（`engine\dt_send_eng.cpp:970`）。
`g_SendTables` 是 engine.dll 里的 `CUtlVector<SendTable*>`（本机偏移 `engine.dll+0x692230`），
所以可以从运行中的 srcds 进程读出顺序再重算，无需任何符号。

工具：`build\ghidra\crcdump.cpp`（编译为 `build\ghidra\crcdump.exe`）。

```
crcdump.exe <pid> <module-substring>
```

实测结果：

| 进程 | 表数 | 首/末表 | CRC |
| --- | --- | --- | --- |
| 自编译 listen 服 | 277 | DT_Boomer / DT_Witch | `0x51957671` |
| 零售专用服 srcds | 278 | DT_Boomer / DT_Witch | `0x7FEFF16D` |

自编译服算出的 `0x51957671` 与客户端 `CLC_ClientInfo` 实际上报的 CRC 完全一致，
说明工具对 `SendTable_CRCTable` 的复刻是准确的。

### 14.2 客户端上报值覆盖

`engine\client.cpp` 的 `CClientState::SendClientInfo()` 支持环境变量覆盖：

```
set L4D2_SENDTABLE_CRC=7FEFF16D
sandbox\left4dead2.exe -game left4dead2 -insecure -novid -windowed -console -condebug +connect 172.17.0.1:23461
```

（该覆盖只在设置环境变量时生效，正常游戏不受影响。）

### 14.3 实测结果

- 服务端日志出现 `Client "墨染月𝑴𝑹𝒀" connected (172.17.0.1:27005).` 和
  `Server waking up from hibernation` —— CRC 校验通过，服务器接受了客户端并开始发 classinfo。
- 客户端日志走到 `Receiving uncompressed update from server` 后进程退出，退出码 **100**
  （`engine\sys_dll2.cpp:1757` 的 `catch(...)` → `TerminateProcess(100)`），且没有 VEH 的 AV 日志。
- 说明握手这一关**可以只靠客户端过**，但随后在实体流/解码阶段抛出了异常（与第 13 节的
  属性索引差异一致）。

### 14.4 结论

“不改服务器的 `perforce.inf` / `sv_sendtables`，只改客户端”只能解决 CRC 这一道门：
服务端仍按 `createOnClient` 让客户端用**自己的** 2013 表建解码器，而 2026 服是 278 个类、
属性索引/位宽也不同（例如 `m_nModelIndex` 11→12 bit）。要真正进服，仍需要与 2026 完全
一致的 ServerClass 清单 + 属性表 + 解码器，外加 VAC 与 Steam 认证（第 11 节）。
本节的 `L4D2_SENDTABLE_CRC` 覆盖与 `crcdump` 仅作为诊断工具保留。
---

## 15. 2026 的 ServerClass 清单（运行时提取，2026-12-14）

第 14 节说“还缺与 2026 一致的 ServerClass 清单”。这一节把它补上：不用 Ghidra 静态反编译，
直接从运行中的进程读链表。

### 15.1 结构与方法

`ServerClass`（`public/server_class.h`，32 位）布局：

| 偏移 | 字段 |
| --- | --- |
| +0 | `char *m_pNetworkName` |
| +4 | `SendTable *m_pTable` |
| +8 | `ServerClass *m_pNext` |
| +12 | `int m_ClassID`（引擎按链表顺序赋值） |
| +16 | `int m_InstanceBaselineIndex` |

链表在静态初始化时（`IMPLEMENT_SERVERCLASS_ST`）按 `V_stricmp(网络名)` 插序，头是
`Boomer`、尾是 `Witch`。`build\ghidra\scdump.cpp` 扫描 `server.dll` 镜像里符合
“名字指针 + 合法 SendTable + next 指针在模块内”的 20 字节结构，取最长 `m_pNext` 链：

```
scdump.exe <pid> left4dead2\bin\server.dll <out.json>
```

### 15.2 结果

- 零售 srcds（2026，`-insecure -port 23461 +map c2m1_highway`）：**278 个类**，id 0..277，
  `Boomer` … `Witch` → `build\ghidra\serverclasses_2026.json`；
- 自编译 listen 服（2013 快照）：**277 个类**，id 0..276，`Boomer` … `Witch`
  → `build\ghidra\serverclasses_2013.json`；
- 逐项对比：**只有一处差异**——2026 在 id **159** 插入了 `CScriptBaseButton`，其余 277 项
  完全一致（2013 的 id≥159 在 2026 里整体后移 1）。验证脚本结论：
  `all 2013 entries equal 2026 at same id (id<159) or id+1 (id>=159): True`。

所以 2026 的类清单 = 2013 的类清单 + 一个 `CScriptBaseButton`（`DT_ScriptBaseButton` 表，
我们在第 13 节已经给客户端加过 `C_ScriptBaseButton`；**服务端**还缺同名类，需要补上才能让
自编译服的类 id 与零售服对齐）。

### 15.3 现状（更新）

类清单对齐后，属性级差异已在第 16 节补齐：服务端补了 `CScriptBaseButton`、`m_flGlowRange`，
`m_hLastWeapon` 迁移到 `DT_BasePlayer`，`DT_EffectData.m_nAttachmentIndex` 去掉 `SPROP_UNSIGNED`，
模型索引 12 bit；`SendTable_GetCRC()` 已与 2026 零售服一致（0x7FEFF16D）。`scdump` 与两份 JSON
作为基线保留。

## 16. 2026 零售服联机实验：CRC 对齐、proxy 上限与 Steam 认证（2026-12-14）

目标：让自编译客户端（2013 快照、VS2026 构建）加入零售 2026 专用服务器（srcds.exe，Build 10097）。

### 16.1 已完成

- **SendTable CRC 对齐**：`build\ghidra\crcdump.exe --dump` 逐字段（表名/属性名/type/bits/flags/
  元素数/嵌套表/low/high/顺序）对比自编译服与零售服，修完最后一处属性顺序后，
  自编译 `SendTable_GetCRC()` = **0x7FEFF16D**，与零售 2026 完全相同（278 表）。
- **客户端自行初始化 SendTable**：`engine\client.cpp` 在 `SendClientInfo` 时若 `SendTable_GetNum()==0`
  且已加载 server.dll，则 `SV_InitSendTables(serverGameDLL->GetAllServerClasses())`，不再依赖服务端
  下发 ClassInfo（2026 服在 `sv_sendtables=0` 下不下发，见第 14 节）。
- **proxy 上限**：`engine\dt_stack.h` 的 `MAX_PROXY_RESULTS` 64 → 256。2026 的 `DT_BasePlayer` 层级
  超过 2013 的 64 上限，否则 `RecvTable_CreateDecoders` 报
  `Too many proxies for datatable DT_BasePlayer.`。
- 服务端补齐：`game\server\buttons.*` 的 `CScriptBaseButton`/`DT_ScriptBaseButton`、
  `game\server\terror\itemweaponspawn.*` 的 `m_flGlowRange`。

### 16.2 实测结果（零售 srcds，23462 端口，`+sv_lan 1`，地图 c2m1_highway）

- 客户端连上、收到 ServerInfo（Build 10097），下载 lightmaps 与 `downloads/bc72567e.dat`，
  进入 `Receiving uncompressed update from server`；
- 服务端日志：`Client "..." connected` → `STEAMAUTH: Client ... received failure code 8` →
  `Dropped ... (No Steam logon)`，每轮连接都如此；`+sv_lan 1`、客户端去掉 `-insecure` 均无效。

### 16.3 结论

- 协议层已推进到 signon 实体数据阶段，但剩余硬门槛是 **Steam 认证票据**：自编译客户端的
  2013 版 `engine/steamclient` 拿到的 ticket 被 2026 后端判为无效（failure code 8），
  这需要 Valve 签名的 ticket，无法靠客户端改代码绕过。
- 因此"自编译客户端进零售 2026 服"目前不可行；自编译客户端与自编译专用服务器（同版本）
  联机不受此限。
- 下一步若继续：实体/字符串表差异仍需对齐（本次已到 signon 数据阶段，尚未解包完）。

### 16.4 工具

- `build\ghidra\crcdump.cpp`：`crcdump.exe <pid> <module>` 打印 CRC/表数；`--dump` 输出逐字段文本。
- `build\ghidra\compare_crc_fields.ps1`：两份 dump 的字段级 diff。
- `build\ghidra\scdump.cpp`：ServerClass 列表（第 15 节）。
- `build\ghidra\dump_sendtables.cpp` / `analyze_bits.cpp` / `st2013.json` / `st2026.json`：
  SendTable 运行时 dump 与位流分析工具。

### 16.5 实体增量码流：signon 之后真正的坑（2026-12-14）

绕过 Steam 认证之前先遇到的是**实体旧状态码流解析错位**，证据链：

1. 类列表与表结构已完全一致：自编译服 278 个 `ServerClass`、`SendTable_GetCRC()=0x7FEFF16D`
   与零售 2026 逐字节一致（第 15、16.1 节），proxy 上限也已放宽到 256。
2. 在 `RecvTable_MergeDeltas` 的 `NextProp` 处逐次打印旧状态读取器位置后：
   - 前 79 个属性的名字与位宽与源码逐一吻合（如 idx=426 `m_reloadAltLayerSequence` 12 位）；
   - 竞争点在 `DT_TerrorPlayer`：idx=470（`m_missionSurvivorDamage`，16 位）→ 479
     （`m_missionPillsUsed`，32 位）都正常，随后按 2013 规则读 13 位得 nRead=480，
     于是 `prop = 1 + 480 + 479 = 960 > 573`，`CopyPropState` 越界崩溃。
3. 该 13 位码本身是合法的 2013 `WritePropIndex(480)` 编码（flag0 + 7 位 0b0100000 触发
   case64 + 4 位 15），说明 2026 在这里写的**语义**与 2013 的 delta 不同（或值的位宽/起始
   位置不同导致错位），而不是码表差异。
4. 已排除的假设：全局"绝对索引"（`DT_World` 立刻越界 idx=4064）、仅 TerrorPlayer 绝对
   （越过 480 后另一实体在 idx=1018 越界）、以及"skip 分支"路径（该分支探针无输出，
   960 来自 while 分支）。
5. 结论：2026 的实体增量编码与 2013 不兼容，且不是单点可修；要真正联机需要
   （a）逆向 2026 的增量码流格式，或（b）放弃"老客户端进新服"，只做"自编译客户端 +
   自编译专用服"。本项目停在（b），第 16.2/16.3 节已说明 Steam 票据是另一道硬门槛。
## 17. 攻破 2026 零售服联机（2026-12-15）：自编译客户端成功进服

第 16.5 节的两处“不兼容”已定位并修复，自编译客户端现在可以直接连入**控制在自己手里、开启 `sv_sendtables 1` 的 2026 零售 insecure 专用服**。

### 17.1 修复 1：`SPROP_NORMAL` 向量在 2026 不再写 z 符号位

- 用 JS 逐位复刻 2013 的解码器对照零售基线（`raw_stbl_instancebaseline_31.bin`，1724 字节）：从 bit 0 起按稠密流解析，属性 0..379 的名字/宽度全部对得上，唯一例外是 `m_vecLadderNormal`——2013 的 `Vector_*` 对 `SPROP_NORMAL` 多 1 位，2026 为 12 位而非 13。
- `engine\dt_encode.cpp` 四处去掉这 1 位：`DecodeVector`（signbit=0）、`Vector_Encode`（不写）、`Vector_CompareDeltas`（c3=0）、`Vector_SkipProp`（不 `SeekRelative(1)`）。
- 修后自编译 engine 解码基线全程合规并读到 END；此前读端在 `DT_TerrorPlayer` 基线 2148 位解出 `iProp=960` 的“怪码”全是错位假象。

### 17.2 修复 2：`DT_TerrorPlayer` 的 59 → 51 个句柄元素

- 2026 的 `DT_TerrorPlayer` 比 2013 少 8 个 21-bit 句柄元素（`MAX_WEAPONS` 64 → 56）。数组展开元素不计入 `SendTable` CRC，所以 CRC 仍为 `0x7FEFF16D`。
- `game\shared\shareddefs.h`：`MAX_WEAPONS 56`；`game\server\vscript_server.cpp` 注释掉对缺失生成 blob `g_Script_vscript_server` 的 `Run()` 才能编过 server。
- 重编后产物：`server.dll` 8,922,112 字节、`client.dll` 7,276,032 字节、`engine.dll` 4,782,080 字节（清理诊断后的最终版，含下面的守卫）。

### 17.3 兜底：实体增量码流的越界索引守卫

- 实体增量流仍会出现 `ReadNextPropIndex()` 返回 ≥ `nProps` 的情况（实测 `DT_SurvivorBot` `iProp=524`、`nProps=524`，位 8319）。旧代码 `theStack.SeekToProp(iProp)` / `pDecoder->GetProp(iProp)` 越界 → 野指针 `Decode` 调用 → 0xC0000005。
- `engine\dt_recv_eng.cpp` 两处界限检查：RecvTable_Decode_Guts() 在 ReadNextPropIndex() 后若越界即打印 `[dt] out-of-range prop index …` 并 `break`；RecvTable_MergeDeltas() 的 5 处 NextProp 改为 NextPropChecked()，越界时视作 PROP_SENTINEL 停止该表的 delta 合并，避免 CopyPropState→GetSendProp 取到野指针。实测最终版一次进服会话的告警：`DT_SurvivorBot` 索引 4560（nProps=524，基线解码 3 次 + 合并 3 次）、`DT_TerrorPlayer` 索引 922（nProps=565，合并 1 次）；客户端持续运行 80 秒无崩溃。该项属缓解（tolerate），根因（2026 增量流语义）未完全逆清，但不影响进服。

### 17.4 修复 3：`-steam` 是过 Steam 认证的必要参数

- 零售 `srcds`：`left4dead2\cfg\server.cfg` 写 `sv_lan 1` + `sm_cvar sv_sendtables 1`（日志 `[SM] Changed cvar "sv_sendtables" to "1"`），`left4dead2\perforce.inf` 写 `FSKey=1095007878` 以启用开发 cvar。启动：`srcds.exe -console -condebug -insecure -game left4dead2 -ip 0.0.0.0 -port 23462 -maxplayers 18 +map c2m1_highway`。
- 自编译客户端必须带 `-steam`（`sandbox\left4dead2.exe -game left4dead2 -steam -insecure -novid -windowed -console -condebug -retailcompat -multirun +connect 172.17.0.1:23462`）。带 `-steam` 时 `SteamUser()` 可用，`GetAuthSessionTicket` 返回 248 字节票证；不带时票据为空，零售服 `STEAMAUTH … failure code 8` → `Dropped (No Steam logon)`。

### 17.5 实测结果（2026-12-15）

- 零售 srcds 日志：`Client "墨染月𝑴𝑹𝒀" connected (172.17.0.1:27005).`、`Server waking up from hibernation`、地图脚本/Director/`Initiating Reserved Wanderers`、`NextBot tickrate changed …`；无 STEAMAUTH failure、无 Dropped。
- 自编译客户端进程存活 > 75 秒（CPU ≈ 97 s），无新 VEH 崩溃。
- 限制：仅限 insecure 的 2026 零售服（默认 `sv_sendtables 0` 与 `sv_sendtables 1` 均可，见 17.7）；VAC 安全服仍被 `Host_IsSecureServerAllowed` 拦截（未签名模块）；匹配/GC 未支持，只能 `+connect` 直连。

### 17.6 复现脚本与改动文件

- `build\retail_test.ps1`：一键暂停旧进程、部署 `sandbox\bin\engine.dll`、拉起/复用零售 srcds、启动自编译客户端并轮询。
- 本轮源码改动：`engine\dt_encode.cpp`、`engine\dt_recv_eng.cpp`、`game\shared\shareddefs.h`、`game\server\vscript_server.cpp`；`build\SANDBOX.md`（本节）。


### 17.7 复测：`sv_sendtables 0` 的默认零售服同样可进（2026-12-15 20:13）

- 把专用服 `left4dead2\cfg\server.cfg` 临时改为仅 `sv_lan 1`（去掉 `sm_cvar sv_sendtables 1`），以原参数重启零售 `srcds.exe -console -condebug -insecure -game left4dead2 -ip 0.0.0.0 -port 23462 -maxplayers 18 +map c2m1_highway`。`console.log` 里最后一条 `[SM] Changed cvar "sv_sendtables" to "1"` 仍是 18:11:22 的旧运行，本次运行没有任何修改 `sv_sendtables` 的日志（保持默认 0）。测完已恢复 `server.cfg`。
- 自编译客户端（同 `-steam -insecure -retailcompat … +connect 172.17.0.1:23462`）实测：`Client "墨染月𝑴𝑹𝒀" connected` → `Server waking up from hibernation` → `NextBot tickrate changed from 0 (0.000ms) to 3 (0.100ms)`；客户端进程存活 80 秒（CPU ≈ 100 s），无崩溃、无 `STEAMAUTH failure`、无 `Dropped`。
- 原因：`sv_sendtables 0` 时服务端只比对客户端上报的 CRC（`m_nSendtableCRC != SendTable_GetCRC()`）；现在客户端上报值已是 `0x7FEFF16D`，与 2026 零售服一致，于是走正常路径下发 `SVC_ClassInfo`（客户端本地建表）而不踢人。此前强制 `sv_sendtables 1` 只是还没对齐 CRC 时的旁路拐杖，现已不需要。
- 本次仍出现的容错告警（与 `sv_sendtables 1` 同类）：`DT_TerrorPlayer` 索引 922（nProps=565）1 次；`DT_SurvivorBot` 索引 524（nProps=524）merge 3 次 + baseline 3 次。
- 限制修正：**insecure** 的 2026 零售服，默认 `sv_sendtables 0` 即可直连（前提是服务端 SendTable 未被自定义修改，否则 CRC 不一致会被 "Server uses different class tables" 踢出）；VAC 安全服仍不可进；匹配/GC 不支持。
## 18. 修复 CUtlSymbol 符号表溢出（32 位 UtlSymId_t，2026-12-15）

### 18.1 现象与根因

- 现象：自编译进程在初始化与联机流程中触发字符串符号表溢出，错误信息为 `CUtlRBTree overflow!`。
- 根因：`public\tier1\utlrbtree.h` 的 `CUtlRBTree` 默认索引类型是 `unsigned short`；`public\tier1\utlsymbol.h` 的 `CUtlSymbolTable::CTree` 使用 `CUtlRBTree<CStringPoolIndex, unsigned short, CLess>`，`InvalidIndex()` 为 `0xFFFF`。每个新字符串经 `tier1\utlsymbol.cpp` 的 `CUtlSymbolTable::AddString` 插入 `m_Lookup`，全局符号数超过 65,534 即溢出报错。2026 零售资产与类表让界面/名称池的字符串数量越过了该上限。

### 18.2 源码改动

- `public\tier1\utlsymbol.h`：`UtlSymId_t` 由 `unsigned short` 改为 `unsigned int`（`sizeof(CUtlSymbol)` 2→4）；`CStringPoolIndex` 的 `pool`/`offset` 与 `CUtlSymbolTable::CTree` 索引类型同步改为 `unsigned int`。
- `tier1\utlsymbol.cpp`：`iStringOffset` 改为 `unsigned int`。
- `soundemittersystem\soundemittersystembase.h`：`SIZEOF_CSOUNDENTRY` 38→40（`CSoundEntry` 内嵌 `CUtlSymbol` 后尺寸变化，`soundemittersystembase.cpp` 启动断言依赖此常量）。
- `tier1\bitbuf.cpp`、`tier1\newbitbuf.cpp`：共 6 处 `(int)abs(f)` 改为 `(int)fabs(f)`，避免 MSVC 14.51 下 `abs` 重载二义（C2668）。

### 18.3 为什么还要重建 7 个静态库

各二进制模块并不编译 `utlsymbol.cpp`，而是链接 2013 年预编译的 `lib\public\*.lib`。只改头文件/源码时，旧 `.lib` 里内联的 `CUtlSymbol` 访问仍按 16 位布局，与新版调用方混用即崩（实测先是 `dmxloader.lib` 的 `CDmxElement` 在旧 ABI 代码里崩，再是 `vgui_surfacelib.lib` 的字体枚举崩）。因此从源码重建了所有含 `CUtlSymbol` 内联代码的预编译库：

| 预编译库 | 来源工程 | 重建后大小（字节） |
|---|---|---|
| `lib\public\tier1.lib` | `tier1\tier1.vpc` | 4,592,542 |
| `lib\public\dmxloader.lib` | `dmxloader\dmxloader.vpc` | 1,882,106 |
| `lib\public\particles.lib` | `particles\particles.vpc` | 8,495,078 |
| `lib\public\particles_server.lib` | `particles\particles.vpc`（`+particles_server`） | 8,495,504 |
| `lib\public\responselib.lib` | `tier1\responselib.vpc` | 1,123,270 |
| `lib\public\vgui_surfacelib.lib` | `vgui2\vgui_surfacelib\vgui_surfacelib.vpc` | 1,330,166 |
| `lib\public\vgui_controls.lib` | `vgui2\vgui_controls\vgui_controls.vpc` | 41,123,024 |

- `build\build_module.ps1` 的 `Repair-Project` 增加 overlay：若 `build\rebuilt_libs\<name>` 存在，则复制到影子目录并把工程里的库引用改指向它，优先于旧的 `FAILIFMISMATCH` 抹除逻辑。这些重建库体积较大，放在 `build\rebuilt_libs\` 且被 `.gitignore` 忽略，由脚本重建。
- `build\symfix_rebuild_libs.ps1`：一条命令重建上表中除 `vgui_controls.lib` 外的 6 个库并复制到 overlay。脚本在编译前删除旧的库输出以强制重链；构建会覆盖被跟踪的 `lib\public\*.lib`，结束后需 `git restore lib/public`。
- `vgui_controls.lib` 需手动一步：生成的 `vgui2\vgui_controls\vgui_controls.vcxproj` 依赖缺失的 protobuf 2.3 头（`google\protobuf\stubs\common.h`、`protobuf-2.3.0\src\google\protobuf\message_lite.h`）。本仓库已丢弃 `ENABLE_CHROMEHTMLWINDOW`，故从生成的 vcxproj 删除 3 个 ClCompile 条目（`html.cpp`、`..\..\public\html\htmlprotobuf.cpp`、`generated_proto\htmlmessages.pb.cc`），并删除失败构建留下的 `vgui2\vgui_controls\generated_proto\` 目录，再直接调用 MSBuild（`/p:Configuration=Release /p:Platform=Win32 /p:PlatformToolset=v145`）编译成功，把产出的 `vgui_controls.lib` 复制到 overlay。运行时没有内嵌 HTML 浏览器，不影响本构建。
- 重建顺序：`symfix_rebuild_libs.ps1`（或手动重建 vgui_controls）→ `build\symfix_rebuild.ps1`（全量编译）→ `build\symfix_relink.ps1`（全量重链）。`vscript.dll` 是唯一未重建的模块：其自定义生成步骤 `init.nut` 返回 9009（缺少对应工具）；该模块不使用 `CUtlSymbol`，保留旧 DLL 可用。各轮状态见 `build\symfix_status.txt`、`symfix_status2.txt`（被忽略，不提交）。
- 注意：`vscript\languages\squirrel3\vsquirrel3\init_nut.h` 曾被失败的 vscript 构建删改（940 行），属于构建垃圾改动，已 `git restore` 还原，不随本次提交。

### 18.4 验证

1. 单元测试 `build\symbol_overflow_test.cpp`：向 `CUtlSymbolTable` 连续 `AddString` 70,000 个唯一字符串并回查、统计去重，再测全局 `CUtlSymbol` 的构造、`String()`、`==`、`!=`。在 `vcvars32` 环境用 `cl /O2 /MT /EHsc /I public /Fe:symbol_overflow_test.exe symbol_overflow_test.cpp` 编译并链接重建后的 `tier1.lib`、`build\rebuilt_libs\tier1.lib` 等；运行前把 `sandbox\bin` 加入 PATH（需要 `tier0.dll`）。实测输出：`table_symbols=70000`、`sizeof_CUtlSymbol=4 sizeof_UtlSymId_t=4`、`global_valid=1 global_roundtrip=1 global_dedup=1 global_distinct=1`、`RUN_EXIT=0`。
2. 部署冒烟：把各模块新产物（DLL 与 PDB；`vscript.dll` 沿用旧版）复制到 `build\selfbin\Release_left4dead2\`，执行 `pwsh -File build\run_sandbox.ps1 -Rebuild -NoLaunch` 重建沙箱，再以 `-game left4dead2 -insecure -novid -windowed -console -condebug` 从 `sandbox\` 启动。实测进程存活 30 秒、CPU 25.77 s、工作集 333.8 MB、窗口标题 “Left 4 Dead 2”、`console.log` 90 行正常内容、`veh_crash.log` 仅良性事件（`0x40010006` 调试打印、`0x406d1388` SetThreadName）。修复前同一冒烟在 5 秒内以退出码 100 崩溃（`CEngineVGui::Init` → `CScheme::LoadFonts` → `CUtlSymbol::String`）。
3. 回归注意：ABI 改变后必须整套使用 overlay 重链产物；不要把新编译模块与旧预编译二进制模块混用。

### 18.5 复现命令（PowerShell，仓库根目录）

```powershell
pwsh -NoProfile -File build\symfix_rebuild_libs.ps1   # 6 个静态库 + overlay；vgui_controls.lib 见 18.3 手动步骤
pwsh -NoProfile -File build\symfix_rebuild.ps1        # 全量编译（内部经 -Command 传 -VpcArgs 数组）
pwsh -NoProfile -File build\symfix_relink.ps1         # 全量重链；引擎/客户端/服务端产物在各模块 Release 目录
git restore lib/public                                # 还原被构建覆盖的跟踪库文件
```

说明：`symfix_rebuild_libs.ps1` 会删除旧的库输出以保证 MSBuild 真正重新归档；两个 `symfix_*.ps1` 脚本沿用本机路径 `D:\GITHUB\left-4-dead-2`，与 `build\retail_test.ps1` 等本地脚本一致。

## 19. 收尾：清掉 32 位符号 ABI 改造残留的旧预编译库，终于带着地图进游戏（2026-12-15 夜）

§18 之后，菜单能起来，但一进地图/操作界面仍会随机崩在看起来毫不相干的地方。逐条追下去，几乎全是同一个主题：**只要还有一个 2013 年的旧 `.lib` 被链进来，它内联的 16 位 `CUtlSymbol` 访问就会和新 DLL 的 32 位布局错位。**

### 19.1 症状与根因

| 症状（VEH 栈顶） | 实际原因 | 修复 |
|---|---|---|
| `vguimatsurface`/`gameui` 里 `CButton::SetArmed` 读了非法地址 | `Button.h` 的位域/符号字段仍按 16 位 `UtlSymId_t` 布局 | 宽为 32 位符号并重链（commit `3a003d94`） |
| `dmxloader` 的 `DMXAlloc` 越界 / `MaterialVarSym_t` 截断 | 旧 `dmxloader.lib`、16 位材料符号缓存 `tokencache_t` | `DMXAlloc` 回退堆分配、`MaterialVarSym_t` 宽 32 位（commit `9c4852c8`）；`tokencache_t` 改为单个 `unsigned int symbol`，`CMaterial::FindVarFast` / `CMaterialSubRect::FindVarFast` 不再缓存 `varIndex`，统一用 `SymbolMatches` 校验并遍历查找 |
| 选图/加载地图时崩在 `soundemittersystem!CUtlSymbolTable::String` ← `GetWaveName` ← `server!InternalPrecacheWaves`（`CWorld::Precache` 感染物预缓存） | `SoundFile` 为 `#pragma pack(1)`：4 字节 `CUtlSymbol` + `gender` + `available` = 6 字节，但 `CSoundParametersInternal` 仍把**单个元素直接塞进 4 字节的指针槽**（`m_nSoundNames == 1` 时 `GetSoundNames()` 返回 `(SoundFile *)&m_pSoundNames`），写 6 字节溢出并让符号 id 读成指针垃圾 | 取消单元素内联打包：`AddToTail` 一律 `realloc`，`GetSoundNames/GetConvertedNames` 始终返回堆指针，`CopyFrom` 一律分配，析构/`CopyFrom` 释放条件改为 `count && ptr`；`COMPILE_TIME_ASSERT` 改为 `sizeof(SoundFile) <= 8` |
| 本地开图时 `engine!CGameServer::SpawnServer` 在 `mov eax,[edi]` 处读 `[0]`（EDI=0），紧接着 `server_spawn` 事件 | `matchmaking.dll` 仍是旧库链出来的：`CMatchExtensions::OnExtensionInterfaceUpdated` 按旧布局写 `m_exts@0x50`，新 reader 按 0x58+0xC=0x64 读，`GetIVEngineClient()` 返回错位 8 字节的 "接口指针"，随后 `CMatchTitle::OnEvent` 调到 `0x6e6f2065` 崩溃 | 重链 `matchmaking`（见 19.2）；`sv_main.cpp` 同时把 `GetUDPPort()/GetMapName()/GetMaxClients()/IsDedicated()` 提前到 `CreateEvent("server_spawn")` 之前取值，事件载荷不再依赖事件派发期间实时调用引擎（临时调试 `Msg("[spawn-event] ...")` 已在最终构建前删除） |

### 19.2 真正的总根因：VPC 影子库快照到的是旧预编译库

`build\build_module.ps1` 会把工程引用的 `lib\public\*.lib` 复制/修补到各模块的 `_libs_patched\` 影子目录。但源码 VPC 里不少库写的是**带路径的旧库文件**，例如 `matchmaking.vpc` 引用 `..\lib\public\matchmakingbase.lib`、`tier2.lib`、`tier3.lib`：当 `matchmakingbase` 项目刚重建完、还没把新库写回 `lib\public` 时，`matchmaking` 的影子目录里复制的仍是 2013 年的那一个——于是链接结果一半新（`matchmaking` 自己的 `.obj`）一半旧（`matchmakingbase.lib` 里的内联代码）。用 `dumpbin /headers` 看不到这个问题，最后是靠对 tlog 里的 `.obj`/`.lib` 成员统计 `CStringPoolIndex@CUtlSymbolTable@@G` 的字符串出现次数（16 位旧版 vs 32 位新版）定位的：旧 `lib\public\matchmakingbase.lib` 有 450 处旧模式、新构建为 0。

处理：
- 从源码重建并放入 overlay（`build\rebuilt_libs\`）的库，从 §18 的 7 个扩大到 **19 个**：新增 `tier2`、`tier3`、`matchmakingbase`、`appframework`、`bitmap`、`choreoobjects`、`matsys_controls`、`raytrace`、`videocfg`、`vtf`、`vpklib`、`shaderlib`；（`tier0`/`vstdlib` 的 DLL 在 §18 已重建）。每个库都确认旧 16 位模式为 0。
- `build\build_module.ps1` 的 `$shadowNames` 扩为所有 21 个 overlay/相关库名，确保 `AdditionalDependencies` 里即使出现裸库名也被剥掉、只走影子目录里的 overlay。
- `bitmap\imagebyteswap.cpp`：泄露树不含 `x360xdk`（编译 `bitmap` 时报缺 `..\x360xdk\include\win32\vs2005\d3d9.h`）。把四处 X360 端序转换代码的开关改为 `defined(HAVE_X360_XDK)`（PC 构建不定义该宏即整段剔除），使 `bitmap.lib` 与 `matsys_controls.lib` 能重建干净。
- 重新跑 `build\symfix_relink.ps1`，22 个模块全部 `EXIT=0`（状态见 `build\symfix_status2.txt`）。把 23 个更新的 DLL+PDB 从各自 Release 目录复制回 `build\selfbin\Release_left4dead2\`（`tier0.dll`/`vstdlib.dll` 未变），再 `pwsh -File build\run_sandbox.ps1 -Rebuild -NoLaunch`：`61 total, 26 self-built, 35 retail`，`symbols: 26 PDB(s)`。
- 提醒：重建静态库会覆盖被跟踪的 `lib\public\*.lib`，每次构建后 `git restore lib/public`；真正参与链接的是 `build\rebuilt_libs\` 里的副本（被 `.gitignore` 忽略，不会进提交）。

### 19.3 最终验证（2026-12-15 23:49–23:52）

从 `sandbox\` 以如下参数启动（本地建服，自编译 DLL + 零售资产）：

```
sandbox\left4dead2.exe -game left4dead2 -insecure -novid -windowed -console -condebug +map c1m1_hotel +sv_lan 1
```

- 进程 PID 48756 在 35 秒检查时 `Responding=True`、CPU 36 s、工作集 820 MB；约 2 分钟后仍存活、响应正常；窗口标题 “Left 4 Dead 2”，画面为 **c1m1_hotel 第一人称实机**（截图：`build\map_c1m1_hotel_running.png`，本地证据文件，`build/*.png` 被 `.gitignore` 忽略，不入库）。
- `sandbox\left4dead2\console.log` 末尾：`Left 4 Dead 2 / Map: c1m1_hotel / Players: 1 (0 bots) / 4 humans / Build: 10265`、`Receiving uncompressed update from server`、`VAC secure mode disabled`、`墨染月𝑴𝑹𝒀 unpaused the game`。
- `sandbox\veh_crash.log` 不再有任何 `0xC0000005` 访问违例：只剩 `graphics-hook32.dll` 产生的 8 次良性 `0x40010006`（DBG_PRINTEXCEPTION_C）。
- 复测用命令（PowerShell）：`Get-Process left4dead2 | Select Id,Responding,MainWindowTitle,StartTime`；`Get-Content sandbox\left4dead2\console.log -Tail 25`；`Select-String sandbox\veh_crash.log -Pattern '0xC0000005'`。

### 19.4 本次提交涉及文件

- `public\soundemittersystem\isoundemittersystembase.h`、`public\soundparametersinternal.cpp`：SoundFile 不再单元素内联。
- `materialsystem\imaterialinternal.h`、`materialsystem\cmaterial.cpp`、`materialsystem\cmaterialsubrect.cpp`：`tokencache_t` 存完整 32 位符号。
- `engine\sv_main.cpp`：`SpawnServer` 在 `CreateEvent` 前快照端口/地图/人数/专用服标志。
- `bitmap\imagebyteswap.cpp`：X360 端序代码改为显式 `HAVE_X360_XDK` 开关。
- `build\build_module.ps1`：影子库列表扩到 21 个库名。

### 19.5 回归：重连 2026 零售 insecure 服务器（`build\retail_test.ps1 -ClientWait 60`）

- 23:53:25 启动零售 `srcds.exe`（端口 23462，地图 `c2m1_highway`，`sv_sendtables=1`）；随后启动自编译客户端：`-steam -insecure -retailcompat -multirun +connect 172.17.0.1:23462`。
- 结果：客户端 `console.log` 出现 `Connected to 172.17.0.1:23462`、`Map: c2m1_highway`、`Players: 1 (0 bots) / 4 humans`、`Receiving uncompressed update from server`；srcds 日志出现 `Client "墨染月𝑴𝑹𝒀" connected (172.17.0.1:27005)` 与 `Server waking up from hibernation`。在脚本 60 秒观察窗内客户端保持存活、未被踢出，`veh_crash.log` 无访问违例（只有 `graphics-hook32` 的良性 0x40010006 调试打印）；脚本结束时按设计（`-KeepClient`/`-NoSrv` 均未传）清理了客户端与 srcds 进程。即 32 位符号 ABI 收尾与重链之后，**客户端仍能连上并停留在 2026 零售服的地图里**。
- 已知遗留（不影响开图）：客户端日志有 7 条增量解码守卫输出——`[dt] out-of-range prop index 922 (nProps=565) in table DT_TerrorPlayer` 与 `[dt] out-of-range prop index 1722 (nProps=524) in table DT_SurvivorBot`（`delta merge stopped for this table` / `baseline kept`）。这是 §17 所记 2026 零售服实例基线与 2013 客户端对这两个表的位段尚未完全对齐的协议兼容遗留：连接稳定，但这两类实体的部分增量状态会停在旧基线，游戏性可能不完整。本地开图（19.3）不受影响。

## 20. DX9 动态网格缓冲扩容：索引容量 65536、动态 VB 预算 4 MiB（2026-12-16 凌晨）

问题：能否把 shaderapi 的 index buffer / vertex buffer 从 32768 升到 65535？源码结论是：真正起作用的不是 `VERTEX_BUFFER_SIZE`，而是 `public\materialsystem\imesh.h` 里的 `INDEX_BUFFER_SIZE` 与 `DYNAMIC_VERTEX_BUFFER_MEMORY`。`VERTEX_BUFFER_SIZE=32768` 只是构造共享动态 VB 时的初始 sizing 参数（`meshdx8.cpp` 的 `FindOrCreateVertexBuffer`），实际容量由 `dynamicvb.h` 的 `ChangeConfiguration` 用**字节预算 ÷ 顶点格式大小**计算，并受 16 位索引的 65535 顶点上限钳制；它还用来给两个 32768 顶点的静态辅助缓冲定性，因此本次保持不动。

### 20.1 修改

- `public\materialsystem\imesh.h`：`INDEX_BUFFER_SIZE` 32768 → **65536**（动态索引缓冲 64 KiB → 128 KiB，可容纳的索引个数翻倍）；`DYNAMIC_VERTEX_BUFFER_MEMORY` 1.5 MiB → **4 MiB**。32 / 48 / 64 字节顶点格式下，单批顶点上限从原来的 32768 / 21845 / 16384 变成 65535 / 65535 / 65535（先按字节预算相除，再在 `CMeshMgr::GetMaxToRender` 等处钳到 65535）。48 字节格式正是此前看到 32768 这个数的来源。
- `DYNAMIC_VERTEX_BUFFER_MEMORY_SMALL` 保持 384 KiB（只用于过图，不影响正常游玩）；未改 `VERTEX_BUFFER_SIZE`。
- `CMeshBuilder::ComputeNumVertsAndIndices` 的两条调试断言同步为 `*pMaxVertices <= 65535`、`*pMaxIndices <= INDEX_BUFFER_SIZE`（Release 中 `Assert` 为空，仅保持调试一致性）。
- **没有**把索引从 16 位扩成 32 位：DX9 动态路径仍是 `D3DFMT_INDEX16`、`CIndexBuilder::Index(unsigned short)`，单批最多 65536 个索引、最大索引值 65535。其他后端/stub 里硬编码的 32768 未动；不涉及协议，联机兼容性不受影响。

### 20.2 构建、部署与二进制核对

改动涉及两个独立 VPC 工程、两个 DLL，必须都重编并一起部署：

```
pwsh -NoProfile -File build\build_module.ps1 -ProjectDir materialsystem -VpcArgs '+materialsystem','/left4dead2' -DropChromeHtml
pwsh -NoProfile -File build\build_module.ps1 -ProjectDir materialsystem\shaderapidx9 -VpcArgs '+shaderapidx9','/left4dead2' -DropChromeHtml
```

两步均 `EXIT=0`。把以下 4 个文件从各自 Release 复制到 `build\selfbin\Release_left4dead2\` 后执行 `pwsh -NoProfile -File build\run_sandbox.ps1 -Rebuild -NoLaunch`（结果 `61 total, 26 self-built, 35 retail`，`symbols: 26 PDB(s)`）：

- `materialsystem\Release\materialsystem.dll` / `.pdb`（1,104,896 B，2026-12-16 00:39:51）
- `materialsystem\shaderapidx9\Release\shaderapidx9.dll` / `.pdb`（1,583,616 B，2026-12-16 00:40:58）

二进制核对（新旧 DLL 直接比字节）：

- 新 `shaderapidx9.dll` 中 `CMeshMgr::GetMaxIndicesToRender` 从 `mov eax,8000h; ret`（`B8 00 80 00 00 C3`）变为 `mov eax,10000h; ret`（`B8 00 00 01 00 C3`，RVA `0xA5CD0`）。
- 同文件构造动态 VB 的实参从 `push 180000h`（1.5 MiB）变为 `push 400000h`（4 MiB；`68 00 00 40 00`，RVA `0xA21A1`）。
- 新 `materialsystem.dll` 中 `CMatQueuedRenderContext::GetMaxIndicesToRender` 的返回立即数也由 `8000h` 变为 `10000h`（RVA `0x442B0`）。
- `sandbox\bin\materialsystem.dll`、`sandbox\bin\shaderapidx9.dll` 的 SHA256 与各自 Release 产物一致，时间戳为 00:39:51 / 00:40:58。

### 20.3 实机验证（2026-12-16 00:43–00:45）

先结束旧的沙箱测试进程，再用 §19.3 相同命令从 `sandbox\` 启动（PID 45160，本地建服 c1m1_hotel）：

```
sandbox\left4dead2.exe -game left4dead2 -insecure -novid -windowed -console -condebug +map c1m1_hotel +sv_lan 1
```

- 启动后 20 s `ALIVE responding=True`，45 s 仍存活；**112 s 时仍在运行**（`Responding=True`、工作集约 790 MB、峰值 820.7 MB、CPU 135 s、窗口标题 “Left 4 Dead 2”）。
- 游戏内截图（第一人称、手电筒与 HUD 正常）：`build\map_c1m1_hotel_capbuffers.png`（本地证据，不入库）。
- `sandbox\left4dead2\console.log`：`Host_NewGame on map c1m1_hotel`、`Map: c1m1_hotel`、`Players: 1 (0 bots) / 4 humans`、`Receiving uncompressed update from server`、`VAC secure mode disabled`；搜索 `too many / out of memory / unable to lock / vertex buffer / index buffer / Assertion / Fatal error / Engine error` 无新增错误（仅匹配到正常的 `VAC secure mode disabled`）。
- `sandbox\veh_crash.log` 只有 8 条 `graphics-hook32.dll` 的良性 `0x40010006`（DBG_PRINTEXCEPTION_C）调试打印，没有 `0xC0000005`；`sandbox\` 下没有新 `.mdmp`。
- 证据日志：`build\_matsys_cap_build.log`、`build\_shaderapidx9_cap_build.log`、`build\_stage_capbuffers.log`（本地构建日志，不入库）。

### 20.4 边界与后续

- 本次仅做静态容量计算 + 编译产物核对 + 开图稳定性验证，**未做性能基准，也未构造强制超过 65535 顶点/索引的大网格场景**。动态缓冲增量约 +2.5 MiB VB + 64 KiB IB。
- 每批上限仍是 16 位索引的 65535 个顶点（索引 0..65535）；要超过必须改 `D3DFMT_INDEX32`、`CIndexBuilder`/接口和引擎调用方。若需要把批次数从 65535 提到 65536 个顶点也要逐处审计 `65535` 钳制与 `0xFFFF` 哨兵，不在本次范围。

## 21. 沙盒挂载全量工坊 mod：修复"加载创意工坊模组后声音不对"（2026-12-16 傍晚）

### 21.1 现象与干净对照

- 用户反馈："加载创意工坊模组后，好像大多数声音都不见了"。
- 检查发现 `sandbox\left4dead2\addonlist.txt` 在运行中被从 9 行（6 个本地条目：5 个 enabled、`nlm_aesthetics.vpk` 为 0）重写为 213 行 / 6732 B：**209 个 enabled**，其中把 `addons\workshop\` 下**全部 204 个工坊 VPK 一次全设为 1**。零售目录的 `addonlist.txt` 只有本地 5 个启用；sandbox 是独立目录，没有继承这份选择。
- 日志里并没有出现成片的 `Failed to load sound`，说明这不是资产缺失，而是同一时刻挂载 209 个包（大量音效替换/脚本/材质冲突）造成的混音与资源覆盖。
- 干净对照（修前）：把零售 `addonlist.txt` 覆盖回 sandbox 后，只启用 5 个本地包直接 `+map c1m1_hotel` 启动（PID 37208）。地图正常载入并可玩；`console.log` 仅出现两条**基线**失败：`items\flashlight2.wav` 与 `')weapons\axe\axe_deploy_1.wav'`，它们在这 5 个本地包下就存在，和"全量工坊包"无关。此时用默认输出设备的会话峰值采样实测到 `maxPeak=1.084004, nonzeroSamples=43`，证明**仅 5 个本地包时引擎确实在出声**。
- 触发点：在游戏内打开 Addons 菜单（或手动执行 `update_addon_paths`）。调用链为 `CON_COMMAND_F(update_addon_paths)`（`engine\filesystem_engine.cpp:1038`）→ `FileSystem_UpdateAddonSearchPaths()`（985 行）→ `ReconcileAddonListFile()`（355–590 行）→ `MountAllAddonSearchPaths()`（671–700 行，只挂 `addonlist` 中值非 0 的包）。

### 21.2 根因

`ReconcileAddonListFile()` 在 workshop 查询完成（`workshop->AddOnQueryComplete()`）后，会为 `addonlist.txt` 中尚不存在的每个 addons 目录 / VPK 补一条记录。函数开头的注释写的是新增条目默认禁用，但两处实际都写成了 `1`：

```cpp
// engine/filesystem_engine.cpp（修前）
pAddonList->SetInt( vecAddonDirs[i], 1 );   // 496–499 行
pAddonList->SetInt( vecAddonVPKs[i], 1 );   // 506–509 行
```

于是只要 workshop 扫描完成且触发过一次 `update_addon_paths`，204 个已安装但从未被用户启用的工坊包就会被一次性全部启用并挂载。

### 21.3 修复

- 将上述两处改为 `pAddonList->SetInt( vecAddonDirs[i], 0 );` / `pAddonList->SetInt( vecAddonVPKs[i], 0 );`，并补注释说明"新发现的包默认禁用，否则 update_addon_paths 会挂载数百个互相冲突的 mod"。只影响**尚未写入 addonlist 的新发现条目**；用户已明确启用/禁用的条目保持原值。
- 重建：`pwsh -NoProfile -ExecutionPolicy Bypass -File build\build_module.ps1 -ProjectDir engine -VpcArgs '+engine','/left4dead2' -DropChromeHtml *> build\addonlist_fix_engine.log`，EXIT=0，17.3 s，产出 `engine\Release\engine.dll` 4,743,168 B（18:41:11）。
- 部署：`pwsh -File build\run_sandbox.ps1 -NoLaunch`，EXIT=0；`sandbox\bin\engine.dll` 已是 4,743,168 B（18:41:11）。本地日志：`build\_stage_addonlistfix.log`。
- 补丁提交前的受跟踪改动只有 `engine/filesystem_engine.cpp`。

### 21.4 修后验证（2026-12-16 18:42–18:46）

- 清除运行残留：用零售的 `addonlist.txt` 覆盖 sandbox（228 B，5 enabled）；用零售的 `modelsounds.cache`（78,486 B）覆盖 sandbox 里被之前全量挂载污染的版本（78,699 B）；删除旧 `console.log` 与 `veh_crash.log`。
- 启动（PID 17112，18:42:35）：`sandbox\left4dead2.exe -game left4dead2 -insecure -steam -novid -windowed -console -condebug +update_addon_paths +map c1m1_hotel`。命令行里的 `+update_addon_paths` 执行得太早（workshop 查询还没完成），所以当时 `addonlist.txt` 仍为 9 行；25 s 时进程存活，日志出现 `Host_NewGame on map c1m1_hotel`，地图正常载入并进入游玩。
- 18:45:33，在游戏内 workshop 查询完成后再次触发 `update_addon_paths`，`addonlist.txt` 被重写为 **213 行：enabled=5、disabled=205**（4/5 个本地包仍启用、`nlm_aesthetics.vpk` 仍禁用；新增的 204 个 `workshop\*.vpk` 全部为 `"0"`），而不是修前的 209 个 enabled。证据副本：`build\_addonlist_after_fix_5enabled.txt`（本地，不入库）。
- 重写后的 `console.log` 中从开图到检查时**没有任何 `S_StartSound` / `Failed to load sound`**，`CAsyncWavDataCache` 正常列出已载入的 170 个 wav；`sandbox\bin\engine.dll` 是带补丁的版本。此时启用的 mod 集合与修前"5 个本地包、音频峰值 1.084"的干净基线一致。
- 注意：本次复测进行到 18:45 后被一条**既有、与音效无关**的问题打断——日志出现 `STEAMAUTH: Client ... received failure code 8` → `Dropped ... (No Steam logon)` → `Disconnect: No Steam logon.`，游戏退回主菜单并弹出 `You have "-insecure"...` 提示。因此修后还未在游戏内重新进图做主观听音确认；请点掉提示后重新开图验证。同时此次采样时游戏已回到主菜单/失焦，音频峰值为 0，不能作为修后出声与否的依据；可听基线是 21.1 中修前 5 包运行的 `maxPeak=1.084`。
- 复现/排查用脚本：`build\_audio_peak.ps1`（CoreAudio 默认输出设备的会话峰值采样）与 `build\_mdmp.js`。`build\_addonlist_after_fix_5enabled.txt`、`build\_console_after_fix.log` 均为本地证据，不入库。

### 21.5 边界

- 修复只把"新发现的 addons 目录 / VPK"的默认值改为禁用；204 个工坊包仍在 `addonlist.txt` 中列出，需要哪几个请在游戏内 **Addons** 菜单手动启用后再开图。如果从旧版全量启用状态升级，先清回这 204 个 `"1"` 或直接用零售 `addonlist.txt` 重置。
- 旧的全量启用副本留在 `build\_addonlist_sandbox_all209_backup.txt`、`build\_addonlist_sandbox_autopolluted.txt`；污染期日志在 `build\_console_sandbox_autopolluted.log`。
- 本次没有改动 `STEAMAUTH` / `-insecure` 提示逻辑；Steam 本地自票失败属 §16–§19 的联机兼容问题，另行处理。

## 22. 2026-12-17：修复 2026 零售角色模型不显示（新版 `mstudio_frame_anim_t` 解码）

### 22.1 现象与定位

- 修复完 §20 的碎块化/大网格问题后，玩家第一人称手枪、世界静态模型、HUD 和菜单中的人物剪影都正常，但地图里的 Coach / Ellis / Rochelle 队友模型、第三人称下的自己以及掉落的近战武器模型不显示。同一套自编译模块在添加「跳过工坊重载」临时补丁后可正常看到角色，说明差异是**资产缓存/重载改变了哪些 `.mdl` 被使用**，不是渲染后端损坏。
- 在 `bonesetup/bone_decode.cpp` 临时跟踪虚拟动画发现：零售 `survivors/survivor_*.mdl` 的序列命中 `animdesc.flags & STUDIO_FRAMEANIM`，其 `mstudio_frame_anim_t` 骨骼 flag 大量为 `0x40`，根骨骼为 `0x41`；2013 源码的 `STUDIO_FRAME_ANIMROT` 只识别到 `0x08`，把 `0x40` 当作「无动画」而保留线性基姿态，`0x41` 又把常量区开头的 6 字节 `Quaternion48S` 误当成 `Vector48` 位置，解出 `pos.z = 3304` 的畸形姿态，于是模型塌缩/不可见。
- 对照公开的 CS:GO 同源 `public/studio.h`，新版在原有 `0x01..0x10` 之外增加了：

| bit | 名称 | 存储 |
| --- | --- | --- |
| `0x10` | `STUDIO_FRAME_ANIM_POS2` | 帧数据中的 `Vector`（3 个 float） |
| `0x20` | `STUDIO_FRAME_CONST_POS2` | 常量区中的 `Vector`（3 个 float） |
| `0x40` | `STUDIO_FRAME_CONST_ROT2` | 常量区中的 `Quaternion48S`（6 字节） |
| `0x80` | `STUDIO_FRAME_ANIM_ROT2` | 帧数据中的 `Quaternion48S`（6 字节） |

  `0x40` 的动画可以只有旋转常量、没有逐帧变化，此时 `framelength == 0` 是合法的；不能把它当成损坏动画回退到基姿态。

### 22.2 修复内容

- `public/studio.h`：登记上述 4 个新 flag（保留旧源码的旧名称兼容）。
- `bonesetup/bone_decode.cpp`：在 `ExtractTwoFrames`、`ExtractSingleFrame`、`SkipBoneFrame` 中支持 4 个新编码；常量区和帧数据均按 flag 正确推进，帧内 `Quaternion48S` 使用 `QuaternionBlend` 插值，常量旋转直接解码。
- `Quaternion48S` 解码：3 个小端 `uint16` 打包 3 个 15 位分量 + 1 个控制位；`offsetL + 2*offsetH` 给出三个已知分量在 `x,y,z,w` 中的起始槽位，第四个（模最大的）分量由单位四元数约束 `sqrt(1 - a² - b² - c²)` 还原，符号取第三个字的最高位。量化比例 `SCALE48S = 23168.0f`、偏移 `SHIFT48S = 16384`。根骨骼常量 `cc 12 4c 99 74 6a` 解出 `q ≈ (0.590, -0.499, -0.428, 0.469)`，与后续稳定姿态一致。
- 重新编译 `bonesetup`（Release 静态库 1,694,566 B，SHA256 `EA199DC4…`）→ 更新受跟踪的 `lib/public/bonesetup.lib` 与本地覆盖库 `build/rebuilt_libs/bonesetup.lib` → 重新编译并部署 `client.dll`（7,002,112 B，02:05:43）与 `server.dll`（8,876,032 B，02:07:37）。最终二进制只含上述解码改动，调试探针和 `[VIRTANIM]`/`[SBSTAGE]` 等日志已全部撤回。

### 22.3 验证

- 干净启动：`sandbox\left4dead2.exe -game left4dead2 -insecure -steam -novid -windowed -console -condebug +sv_lan 1 +map c1m1_hotel`；进程稳定存活，`console.log` 出现 `Host_NewGame on map c1m1_hotel`。
- 游戏窗口截图可见 Coach 正常站在出生点门口（完整着色、名牌、与其他队友/HUD 正常叠加），玩家手持手枪 viewmodel 正常，不再有角色不可见或破烂网格。截图副本：`build\_final_teammates_fixed.png`（SHA256 `5E0CBA36…`），运行日志 `build\_console_newanim_success_debugclient.log`、最终构建后日志 `sandbox\left4dead2\console.log`。
- 临时排查期间写入 sandbox 与零售 `scripts\vscripts\zz_probe.nut` 的探针已删除，`sandbox\left4dead2\cfg\autoexec.cfg` 与零售原件 SHA256 相同（无调试 bind 残留）。仓库最终受跟踪改动：`public\studio.h`、`bonesetup\bone_decode.cpp`、`lib\public\bonesetup.lib` 和本节文档。

## 23. 2026-12-17：社区服加载大量工坊模组崩溃——固定静态道具颜色网格的缓存生命周期

### 23.1 现象与旧转储

- 用户报告启用许多创意工坊模组后会崩溃。保留下来的现场是自编译客户端先进入自建单机、再 `+connect 112.54.40.104:23460` 加入社区服（`Opaline Grove`，地图 `tjh_01_station`，27 人）；进服后 `CAsyncWavDataCache` 等打印继续输出，随后在渲染线程触发 `0xC0000005`。旧 `console.log` 副本为 `build\_modcrash_console_20261217_1824.log`（759,297 B，14,112 行），旧 VEH 日志为 `build\_modcrash_veh_20261217_1824.log`，崩溃转储为 `sandbox\left4dead2_crash_20261217182423_1.mdmp`。
- 当时部署的 `studiorender.dll` 是凌晨角色模型排查时带 `DRAWDBG`/`SKINDBG` 逐模型日志的诊断构建（634,368 B，01:09:35）。旧日志中有 38 条 `[DRAWDBG]` 和 400 条 `[SKINDBG]`；从最终源码重新编出的 studiorender 不含这些标记。旧崩溃发生在**诊断版 studiorender** 上，这个区别是后续验证的关键。

### 23.2 转储证据

- 旧转储寄存器 `EIP=0x76, ESI=ECX=0x06602b90, EDX=0, EBP=0xcfad70`。对照 `build\_engine_current_disasm.txt`，崩在 `engine+0x11C437` 一带的 `CModelRender::UpdateStaticPropColorData`：`pColorMeshData->m_pMeshInfos[pMeshGroup->m_ColorMeshID]` 取出的 `ColorMeshInfo_t::m_pMesh = 0x06602b90`，虚拟调用 `[eax+0x2c]` 时 `eax=[0x06602b90]=0x06602b80`，目标地址 0x76 不可执行。
- `[ebp-0x2d8]=0x03ae5de0` 是 `pColorMeshData`，`+4=0x06602c20` 是 `m_pMeshInfos`、`+8=0x066c5568` 是 `m_ppTargets`、`+0xc=0x884` 是 `m_nTotalSize`；但 `+0` 本应是小整数的 `m_nMeshes` 却是 `0x05703380`。`m_pMeshInfos[0]` 仍为 `{m_pMesh=0x06602b90, m_pPooledVBAllocator=0, m_nVertOffsetInBytes=0, m_nNumVerts=0x220}`，而 `0x06602b90` 所在堆内存已被 `dr_36.vhv`/`dr_34.vhv` 等字符串结点重用，`0x06602c20` 附近也混有 `dr_13.vhv`、`dr_42.vhv` 字符串结构。这符合 `CColorMeshData::DestroyResource()` 释放独立 `IMesh`、`delete[] m_pMeshInfos/m_ppTargets`、`delete this` 后仍被写入/调用的悬空指针特征，不是空指针。

### 23.3 根因与修复

- 在 `engine\l_studio.cpp` 的 `CModelRender::UpdateStaticPropColorData` 中，`FindOrCreateStaticPropColorData(handle)` 返回 `CColorMeshData *` 后，函数要连续执行多次 MDL 缓存取数据、光照计算、`CMeshBuilder::Begin/End` 等工作，期间一直裸用这个指针及其 `m_pMeshInfos[].m_pMesh`。而 `FindOrCreateStaticPropColorData` 仅在 `CacheCreate` 后调用 `ProtectColorDataIfQueued`：只有存在 queued render context 才加锁；普通主线程路径只依赖帧锁，没有把这个条目在整个烘焙过程中 pin 住。数据缓存容量紧张/发生驱逐时，未锁条目可以被回收并析构，继续写入就是 use-after-free。逐模型控制台诊断插桩扩大了分配与耗时窗口，使这个既有生命周期漏洞在旧诊断构建上暴露。
- 修复：在 `UpdateStaticPropColorData` 获取指针后，立刻从 `m_ModelInstances[handle].m_ColorMeshHandle` 取句柄并 `CacheLock`；若加锁失败或返回对象与预期不符则安全返回 `false`；用一个局部 RAII guard 在函数所有返回路径 `CacheUnlock` 一次，因此无论调用方是否已经加锁（锁计数可递归）都不会漏解锁或多解锁。这样整个烘焙期间缓存条目和其持有的 `IMesh` 都不会被驱逐。
- 这只是 `engine\l_studio.cpp` 的源码修改（+41 行），无 ABI/数据布局变更，无需重编其他模块。重新编译 engine 用时 21 秒、EXIT=0；最终 `engine.dll` 4,743,168 B，2026-12-17 19:40:08，SHA256 前缀 `FDBFAAFB64DD362F`，已同步到 `build\selfbin\Release_left4dead2\engine.dll` 与 `sandbox\bin\engine.dll`（并更新 selfbin 的 PDB）。修改前干净版 engine 备份在 `build\_engine_clean_before_colorpin.dll`。
- 同时把 `studiorender.dll` 从 HEAD 干净重编（`studiorender\Release\studiorender.dll` → selfbin/sandbox 的 `sandbox\bin\studiorender.dll`）：631,808 B，2026-12-17 18:55:23，SHA256 前缀 `BDC0E911D779867C`，二进制搜索不再含 `DRAWDBG`/`SKINDBG`。这样最终运行组合不再残留凌晨的逐模型日志诊断版。

### 23.4 验证

- **干净重编后、加 pin 前**：18:56:37 用 `-game left4dead2 -insecure -steam -novid -windowed -console -condebug -width 1280 -height 720 +connect 112.54.40.104:23460` 启动干净 studiorender 的客户端（日志 1,258 行、89,956 B，`DRAWDBG=0`、`SKINDBG=0`）。成功 `Connected to 112.54.40.104:23460`、`Map: tjh_01_station`、`Players: 1 (0 bots) / 27 humans`，持续进服超过 10 分钟，未产生新 mdmp，最终日志以 `Host_WriteConfiguration`/`CAsyncWavDataCache`/`Shutdown function ShutdownMixerControls() not in list!!!` 正常关闭。日志留存 `build\_retest_clean_1856_console.log`。
- **最终 pin 修复版**：19:40:20 用同样参数启动（PID 29340），约 20 秒内日志已出现 `Connected to 112.54.40.104:23460`、`Map: tjh_01_station`、`Players: 1 (0 bots) / 27 humans`、`Server Number: 6`，进程存活且正常渲染，`console.log` 不再出现 `DRAWDBG`/`SKINDBG`，`sandbox` 中最新 mdmp 仍是 18:24 的旧文件。日志中的 `DT_TerrorPlayer`/`DT_SurvivorBot` out-of-range guard 与网络包转储是既有联机调试残留，与本崩溃无关。

### 23.5 边界

- 由于旧崩溃现场的诊断版 studiorender 已被干净重编版本替换，本次没有保留旧诊断二进制来百分百复现“去掉插桩就不崩”的对照；可以确定的是旧转储是悬空 `CColorMeshData`/`IMesh` 证据，修复直接消除了烘焙期间未固定缓存条目的 UAF 风险。最终版本仍需在长时间多地图、高模组压力下继续观察，不能仅凭单次进服宣称永不再现。
- 本次仅提交 `engine\l_studio.cpp` 修改与本节记录；`build\_*` 调试日志、旧 `sandbox\left4dead2_crash_20261217182423_1.mdmp`、`build\_addonlist_*` 是现场取证材料，不纳入 Git。沙箱的 204 个工坊启用项是用户自己的设置，不随修复改写。
