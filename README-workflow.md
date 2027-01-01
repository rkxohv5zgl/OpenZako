# 迷你世界微端直启测试（GitHub Actions）

目标：在 GitHub 托管的 Windows runner 上，下载游戏 → 替换 `MiniGameAppBase.dll` → 带默认参数直接启动 `MiniGameApp.exe`。

## 目录

```text
.github/workflows/launch.yml   工作流
scripts/prepare.ps1            下载 + 校验 + 解压 + 替换 DLL
scripts/launch.ps1             带参数启动 + 收集日志/截图
dll/MiniGameAppBase.dll        干净 loader（忠实版，89,810 字节）
src/clean_loader.c             干净 loader 源码
src/clean_loader.def           导出表（Entry @1 NONAME）
launcher/launcher.c            自写启动器源码
launcher/launcher.exe          自写启动器（32 位）
Makefile                       编译脚本（make / make dll / make launcher）
```

## 编译

```bash
make            # 同时编译 dll/MiniGameAppBase.dll 和 launcher/launcher.exe
make dll        # 只编译干净 loader
make launcher   # 只编译启动器
make clean      # 清理产物
```

工具链：`i686-w64-mingw32-gcc`（mingw-w64，32 位）。

## 干净 loader（忠实版）

- `src/clean_loader.c` → `i686-w64-mingw32-gcc -shared -O2 -o MiniGameAppBase.dll clean_loader.c clean_loader.def`
- 复刻原壳交还宿主前的三件事：
  1. 把宿主 `.text`（RVA `0x1000`）的压缩段换成解压后的 `0xE00` 字节（内嵌在源码里，等价于壳的 LZMA 解压）
  2. 把宿主 `.data`（RVA `0x3000`）的压缩段换成解压后的 `0x394` 字节（**不能漏**，否则进程活着但游戏起不来）
  3. 解析宿主原始 IAT：8 个 DLL、40 个导入，写进 `E+0x2000..0x20C0`
  4. 跳到宿主原始入口 `E+0x125C`（CRT → WinMain → `[0x4020B8]` → libiworld）
- `libiworld.dll` 的导出名表**没有排序**，`GetProcAddress` 按名字二分查找会失败；那一项按**序号 4173** 取（`ttHRnhbN71NODmuH`，RVA `0x759420`）。
- 上一版（83,174 字节）是直接调 libiworld 入口；这一版是忠实版（89,810 字节）。

## 自写启动器

- `launcher/launcher.c` → `i686-w64-mingw32-gcc -O2 -o launcher.exe launcher.c`
- 放在游戏目录里运行，默认带 `parenthwnd=0&baseinfo=YWNjb3VudD1NTldQQyZvcGVuc3RyaW5nPSZhcGlpZD0xMTA*` 启动同目录 `MiniGameApp.exe`；带参数时原样透传。


## skipcheck.txt（跳过检查的文件名）

`start.mnw` 的补丁会在本地 MD5 比较处插入一段 stub（新节 `.code2`，VA `0x100FE000`）：

- 先调用原比较函数 `0x100035A0`，相等就照常通过
- 不相等时读工作目录下的 `skipcheck.txt`，每行一个文件名（大小写不敏感，可写路径或 basename）
- 命中则把结果当"相等"（跳过该项检查），未命中走原来的下载流程
- 补丁同时清掉 `DYNAMICBASE`，因为 stub 用绝对地址

CI 里 `skipcheck.txt` 写的是 `minigameappbase.dll`；64 位路由需要 `md5filesdata64.dat`，测试脚本用 32 位清单复制了一份。

## 启动器链测试（start.mnw）

`launcher-test/` 里是自写的 harness 和打过补丁的 `start.mnw`：

- `harness.exe`：`LoadLibrary("start.mnw")` → `GameStart(hwnd, "")` → `ReGameStart("baseinfo=…")` → 循环 `MsgHandle(hwnd)`，等 `iworldpc.exe` / `MiniGameApp.exe` 出现
- `start.mnw`：在 `0x1002F68A`（本地 MD5 比较）之外，再加 `0x1001685B`（补丁向量非空 → 走更新路径）改 NOP，强制走“无补丁项 → 扫描器”分支
- 结果写到 `out/launcher.txt`、`out/screen_launcher.png`

## 触发方式

- **只有 push 触发**：推到 `main` 且改动落在 `scripts/**`、`dll/**`、`.github/workflows/launch.yml` 时运行。
- 没有 `workflow_dispatch`，也不通过 API 手动 dispatch：push 多次没事，API 手动触发多次才容易被 shadowban。
- 改参数就改 `scripts/launch.ps1`（或设 repo variable `WAIT_SECONDS` / `GAME_ARGS`），push 一次跑一次。
- `concurrency` 固定一组、`cancel-in-progress`，避免重复触发叠跑。

## 流程

1. `prepare.ps1`
   - 从 `https://mdownload.mini1.cn/zhengshibeta1620-12-21/firstpatch-3.2.6.2.7z` 下载首包（备站 `ww-mdownload.mini1.cn`）
   - 校验 SHA-256 `237f15a52a4d01cc9416fbde60e610a5cd8ddbaa97ee44407df9ecfe85bd60c9`
   - 7z 解压到 `game/`
   - 用仓库里的 `dll/MiniGameAppBase.dll` 覆盖 `game/MiniGameAppBase.dll`
2. `launch.ps1`
   - `Start-Process game\MiniGameApp.exe -ArgumentList "<默认参数>"`
   - 默认参数：`parenthwnd=0&baseinfo=YWNjb3VudD1NTldQQyZvcGVuc3RyaW5nPSZhcGlpZD0xMTA*`
     （即 `account=MNWPC&openstring=&apiid=110` 的 Base64，`=` 换成 `*`）
   - 等 60 秒，记录退出码 / 存活 / 相关进程
   - 收集 `GameApp.log`、尝试截图
   - `taskkill /T /F` 收尾
3. 上传 `out/` 作为 artifact

## 说明

- `MiniGameApp.exe` 不带参数会崩，所以必须传参数；默认参数就是启动器在无账号时算出的那组。
- 不做“原版 DLL 对照”：ACE 在 CI/VM 环境里不可用，原版路径没有参考价值。
- 旧链是 `start.mnw → iworldpc.exe → MiniGameApp.exe`，其中 `start.mnw` 会走更新流程；直启可以绕开。
- `MiniGameAppBase.dll` 是干净 loader：加载 `libiworld.dll`，取 `ttHRnhbN71NODmuH`，用 `(hInstance, NULL, lpCmdLine, nCmdShow)` 调用。

## 已知限制

- GitHub `windows-latest` 是非交互会话，没有真实桌面/GPU；游戏可能因为渲染或显示初始化失败。
- 日志和截图能给出失败原因；如果进程存活但无画面，说明至少加载链跑通了。
- 需要能访问 `mdownload.mini1.cn`；runner 在海外，下载可能慢。
