# VS Code 远程连接修复器

解决 **VS Code 升级后 Remote-SSH 一直卡在「正在下载 VS Code 服务器」** 的 Windows 桌面小工具。基于 Qt 5.12 Widgets，单 exe，无安装。界面为柔和浅色主题，配色与字体统一由 `user/src/theme.cpp` 管理；各项变更记录见 [README.zh_CN.md](docs/README.zh_CN.md)。

## 它修的是什么

Remote-SSH 要求远端存在两样东西，版本必须与本地 VS Code 的 commit 完全一致：

| 部件 | 远端位置 | 体积 |
| --- | --- | --- |
| CLI 二进制 | `~/.vscode-server/code-<commit>` | 约 13 MB |
| server 目录 | `~/.vscode-server/cli/servers/Stable-<commit>/server` | 约 228 MB |

本地 VS Code 每次升级，commit 就变了，远端就得重新补一套。而 remote-ssh 的安装脚本拉取这两件时很容易在慢速/抖动链路上半途中断：228 MB 的大包停在半路、13 MB 的 CLI 下载不完就被掐掉，界面上就永远停在「正在下载 VS Code 服务器」或报 `EmptyOutput` / `BadInstallScriptResult`。

本工具把这件事做成人能看懂的流程：**本机下载 → 传过去 → 解包落位 → 跑 version 复核**，全程有进度和日志，不依赖远端那条不稳定的下载链路。

## 使用

1. 启动 `vscode_remote_fixer.exe`（或 `pack\vscode_remote_fixer.exe`）。
2. 确认 **SSH 主机**；**提交号**留空即自动从最新的 Remote-SSH 日志解析。
3. 点 **一键修复**。完成后回 VS Code 重新连接即可。

三个按钮的分工：

- **检测版本**：只读本地日志，解析出 VS Code 版本、Remote-SSH 版本与目标 commit，不发任何远程命令。
- **检查远程**：SSH 体检，告诉你远端到底缺 CLI 还是缺 server，以及发行版、架构、剩余空间。
- **一键修复**：检测 → 体检 → 下载 → 上传 → 安装 → 复核，一条龙。

三张状态卡的颜色：绿=已就位，红=缺失，灰=还没查。

## 命令行模式（无人值守）

```bat
rem 只做「日志解析 + SSH 体检」，退出码 0 表示通过
vscode_remote_fixer.exe --selftest 192.168.5.2

rem 把界面渲染成 PNG 后退出（检查排版用）
vscode_remote_fixer.exe --screenshot %TEMP%\shot.png
```

程序是 GUI 子系统，`--selftest` 的控制台输出实测拿不到，结果写在同一目录的
`%TEMP%\vscode_remote_fixer_selftest.log`。

## 下载与缓存

- 下载源：`https://update.code.visualstudio.com/commit:<commit>/<产物>/stable`（自动跟随 302 到微软 CDN）。
- 下载先写 `*.part`，中断后**下次自动续传**（Range）。
- 连续 60 秒收不到任何字节会被判定链路卡死并中止，残片保留。
- 缓存目录：`%TEMP%\vscode_remote_fixer`。已存在的完整包会直接复用，重复修复不再重新下载。

「缺 server 时一并下载（约 228 MB）」可关掉：只想补 13 MB 的 CLI 时取消勾选。

## 构建

```bat
set PATH=D:\sw\Qt5.12.8\Tools\mingw730_32\bin;D:\sw\Qt5.12.8\5.12.8\mingw73_32\bin;%PATH%
qmake vscode_remote_fixer.pro -spec win32-g++
mingw32-make
windeployqt --release --no-translations --no-system-d3d-compiler --no-opengl-sw pack\vscode_remote_fixer.exe
```

注意必须用 Qt 自带的 MinGW 7.3（32 位），系统 PATH 里的 `D:\sw\mingw64` 是 64 位，混用会链接失败。

## 变更记录

变更记录已移至 [README.zh_CN.md](docs/README.zh_CN.md)。

