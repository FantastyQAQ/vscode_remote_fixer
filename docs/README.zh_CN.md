# VS Code 远程连接修复器

解决 VS Code 升级后 Remote-SSH 一直卡在「正在下载 VS Code 服务器」的 Windows 桌面小工具。
基于 Qt 5.12 Widgets，单 exe、免安装。把「本机下载 → 上传 → 解包落位 → 跑 version 复核」
做成人能看懂的流程，绕开远端那条不稳定的下载链路。工程介绍见根目录 `README.md`，
完整修改记录见本文件「更新记录」一节。

主要功能：

- 检测版本：只读本地 Remote-SSH 日志，解析出 VS Code 版本、Remote-SSH 版本与目标 commit
- 检查远程：SSH 体检，输出远端缺 CLI 还是缺 server，以及发行版、架构、剩余空间
- 一键修复：检测 → 体检 → 下载 → 上传 → 安装 → 复核一条龙
- 下载支持 Range 断点续传，连续 60 秒无字节判定链路卡死；完整包缓存可复用
- 命令行支持 `--selftest` 无人值守自检与 `--screenshot` 界面渲染

# 更新记录

## 202611(16-22)
01. 新增 : 首个版本：日志解析 commit、SSH 体检、断点续传下载、上传安装与版本复核
02. 新增 : 关于/更新说明/退出三个按钮与对应窗口；
03. 修改 : 柔和浅色主题，配色与字体统一收敛到 theme.cpp，字号 pt 化随 DPI 缩放
04. 修改 : 变更记录固定在 docs/README.zh_CN.md，AGENTS.md 工作流同步更正，删除根目录误建副本
05. 修复 : 主窗口标题栏乱码，窗口内重复标题移除只留标题栏
06. 修改 : 全量补齐 Doxygen 注释：源文件补签名指纹，头文件补单行简注
07. 修改 : .gitignore 重写，只保留源码/资源/文档，构建产物与本地文件全部忽略
08. 修改 : .gitignore 补充忽略 .qoder-credits/、vibe_images/ 等 AI 工具产物
08. 修改 : 应用图标换为 VS Code 丝带加扳手链路徽章造型
09. 新增 : 初始化 git 仓库，代码推送 Gitee 与 GitHub 双远端
10. 新增 : 发布首个版本 SV01.001，附带单文件可执行包
11. 修改 : 函数命名统一 snake_case，判断/取值类加 check_/get_ 前缀；
12. 修改 : 源码文件名统一 snake_case；
13. 修改 : docs/README.zh_CN.md 拆分工程说明与更新记录；
14. 新增 : 补齐 46 处头文件声明的 Doxygen 注释块；
15. 修改 : .gitignore 补充 .codebuddy、.workbuddy 等助手目录；
16. 新增 : 新增在线更新功能（可检查并下载新版本）；
