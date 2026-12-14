# 用 VS2026 构建 L4D2 泄露源码的 `client.dll`

> 目标：验证 `game/client`（Left 4 Dead 2 客户端模块）能否用现代 MSVC 从这份 2020 年
> 泄露的源码编译出来，并尽量链接成与零售引擎可对接的 DLL。

## 结论摘要

| 项目 | 结果 |
| --- | --- |
| 编译 | 689 个源文件，MSVC 14.51 / toolset `v145`，**0 error**（只剩历史代码的 /W4 警告） |
| 链接 | **成功**，产物 `game/client/Release_left4dead2/client.dll`，7,273,472 字节 |
| 导入表 | `steam_api.dll`、`tier0.dll`、`vstdlib.dll` + 系统库，与零售 `client.dll` 同类 |
| 接口 | 导出 `CreateInterface`；内含 `VClient016`、`VEngineClient013`、`VEngineCvar007`、`VFileSystem018` 等版本串，与零售 `engine.dll` 请求的接口版本一致 |
| 快速验证 | `LoadLibrary` + `CreateInterface("VClient016")` 返回非空对象且 vtable 正常 |
| 已知问题 | 进程退出（DLL 卸载）阶段访问违例；尚未做进游戏实测 |

## 环境

- Visual Studio 2026 Community 18.11.4（`E:\Programs\Microsoft Visual Studio\2026\Community`）
- MSVC 14.51.36231 / `cl` 19.51.36260，x86 工具集，PlatformToolset `v145`
- Windows SDK 10.0.22621.0 / 10.0.26100.0
- 本机没有 v100（VS2010）工具集，`devtools\bin\vpc.exe` 默认生成 `v100` 工程，因此需要改 toolset

## 一键构建

```powershell
pwsh -File build\build_client_vs2026.ps1
# 干净重建：
pwsh -File build\build_client_vs2026.ps1 -Clean
```

脚本做四件事：

1. `vpc.exe /f /define:VS2012 +client /left4dead2 /mksln client_vs2026.sln`
   生成 `game/client/client_left4dead2.vcxproj`（VPC 里 VS2012 模板对应 `v110`）。
2. 修补生成的工程：toolset 改 `v145`，去掉缺失的 CEG/DRM、Chrome HTML、mingle 步骤，
   关闭 `/SAFESEH`，补 `legacy_stdio_definitions.lib`。
3. 把 VC10 预编译库复制到 `game/client/_libs_patched/`，只把
   `/FAILIFMISMATCH:"_MSC_VER=1600"` 这 31 字节原地替换成空格（其余字节不动），
   让新链接器接受旧库。
4. MSBuild 编译、链接，输出 `client.dll`。

## 为让源码通过编译所做的修改（本次提交）

1. **`public/tier0/memoverride.cpp`：适配 UCRT**
   - `_calloc_base` / `_recalloc_base` 签名按现代 CRT 改；
   - `_msize_base` 加 `throw()`；
   - `_CRTNOALIAS` / `_CRTRESTRICT` 缺失时给空回退；
   - 用 `#if _MSC_VER < 1900` 包住已被 UCRT 删除的调试堆钩子（`_crtDbgFlag`、
     `__p__crtDbgFlag`、`_crtBreakAlloc`）和旧 CRT 内部结构
     （`_setloc_struct`、`_tiddata`、`_LocaleUpdate`，约 1269–1426 行）。
2. **`<typeinfo.h>` → `<typeinfo>`**（9 处，VS2015 起 `typeinfo.h` 已删除）：
   `engine/zone.h`、`public/tier0/memalloc.h`、`external/vpc/public/tier0/memalloc.h`、
   `game/client/particlemgr.h`、`game/client/c_baseentity.cpp`、
   `game/client/physics_main_client.cpp`、`game/shared/predictioncopy*.cpp`。
3. **`game/client/lerp_functions.h`**：`abs( p1 - p0 ) > 0.5` → `fabs(...) > 0.5f`，
   消除现代 C++ 下 `abs(float)` 的重载歧义。

## 链接期兼容处理（脚本里，不改仓库二进制）

- **SAFESEH**：`bitmap.lib` 里两个 VC10 目标文件没有 `.sxdata`，链接加 `/SAFESEH:NO`。
- **`_MSC_VER=1600`**：`libprotobuf.lib`、`vgui_controls.lib`、`particles.lib`、
  `mathlib.lib` 里带 VC10 的 fail-if-mismatch 记录，新编译器写入的是 `_MSC_VER=1900`，
  链接器直接报 LNK2038。脚本在影子库里把该指令原地抹成空格（长度不变，COFF 结构不变）。
- **`legacy_stdio_definitions.lib`**：VC10 库引用 `_printf`、`_snprintf`、`__vsnprintf`、
  `__vsnwprintf`，这些在 UCRT 里已移到 legacy 库。
- **去掉 `ENABLE_CHROMEHTMLWINDOW` 与 `libprotobuf.lib`**：VC10 版 `libprotobuf` 引用
  已被移除的 `std::exception(char const* const&)` 构造函数与 `__iob_func`，
  禁用 Chrome HTML 控件后这些成员不会被拉入。

## 已知缺口

- **CEG**：`devtools\bin\ceg\`、`ceglib.lib` 在泄露中被清掉（README 也提到），
  所以必须去 `USE_CEG`；零售版早已移除 CEG，不影响运行。
- **资产**：仓库 0 个 `vpk/bsp/mdl/vmt/vtx/wav/mp3`，要真正进游戏必须用零售安装的
  `left4dead2\*.vpk`。
- **vphysics**：只有 `public/vphysics` 接口头，无 Havok/IPION 源码，物理引擎无法从本仓库构建。
- **独立加载器退出崩溃**：单独用 `LoadLibrary` + `CreateInterface` 测试时，进程退出阶段
  client.dll 卸载会访问违例；整套游戏启动时不出现，属于测试脚手架层面的现象。

## 完整自编译 bin（2026-12 追加）

`client.dll` 之后，本目录又补齐了整套可玩模块，脚本都在 `build\`：

- `build_module.ps1`：通用构建器（VPC 生成 → 打补丁 → MSBuild），对 26 个自编译 DLL 逐模块生效；
- `run_sandbox.ps1`：按 `sandbox.json` 搭沙箱并从零售目录启动，零售安装只读（junction + 拷贝）；
- `SANDBOX.md`：沙箱原理、启动参数、排障与已知限制。

已构建的 26 个 DLL 包括 `client`、`server`、`engine`、`tier0`、`tier1`、`vstdlib`、
`materialsystem`、`shaderapidx9`、`shaderapiempty`、`stdshader_dx9`、`stdshader_dbg`、
`studiorender`、`datacache`、`filesystem_stdio`、`inputsystem`、`launcher`、`vgui2`、
`vgui_controls`、`vguimatsurface`、`gameui`、`vscript`、`matchmaking`、`serverbrowser`、
`soundsystem`、`vaudio_speex`、`valve_avi` 等（以 `build\selfbin` 为准）。

实测结果：全部自编译 DLL + 零售资产，可进主菜单、播放 Bink 主菜单影片并载入
`c1m1_hotel`（含声音、第三人称机器人、中文字幕）。`valve_avi` 已按 `public\avi\ibik.h`
接口自行实现（`avi\valve_avi.vpc`，见 `SANDBOX.md` 第 8.8 节），不再需要 `-nomenuvid`。

## 仍未覆盖的模块

- `vphysics`：无源码（Havok/IPION），继续用零售 DLL；
- `mdllib`、`unitlib`、`chromehtml`、`shaderapivk`/`shaderapidx10`：源码无对应实现，
  用零售 DLL 或保持不加载。
