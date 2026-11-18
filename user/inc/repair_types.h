#ifndef REPAIRTYPES_H
#define REPAIRTYPES_H

#include <QMetaType>
#include <QString>

/**
 * @file        repair_types.h
 * @brief       修复流程共用的数据结构与枚举（RemoteState / LogLevel / FixStage）
 * @author      lch (fantasylch@foxmail.com)
 * @version     1.0
 * @date        20261116
 * @note        仅供 Fixer、MainWindow 之间传递状态，不含任何业务逻辑
 */

/** 日志分级：决定日志窗口中的着色 */
enum class LogLevel
{
    Info,   // 普通进度
    Ok,     // 成功
    Warn,   // 警告（可继续）
    Error   // 失败（流程终止）
};

/** 修复流程所处阶段，供界面切换按钮/进度显示 */
enum class FixStage
{
    Idle,             // 空闲
    DetectCommit,     // 解析 VS Code 日志里的 commit
    ProbeRemote,      // SSH 检查远程 CLI / server
    DownloadCli,      // 本机下载 CLI 包（约 13 MB）
    DownloadServer,   // 本机下载 server 包（约 228 MB）
    Upload,           // 上传安装包到远程 /tmp
    Install,          // 远程解包、落位、赋权
    Verify,           // 远程跑 --version 复核
    Done,             // 完成
    Failed            // 失败
};

/** 一次「远程体检」的结果，界面三张状态卡直接绑定它 */
struct RemoteState
{
    QString commit;                  // 目标 commit（40 位）
    QString host;                    // SSH 主机
    bool    reachable = false;       // SSH 是否连得上
    bool    cli_ok = false;          // ~/.vscode-server/code-<commit> 是否存在且可执行
    bool    server_ok = false;       // ~/.vscode-server/cli/servers/Stable-<commit>/server 是否完整
    QString cli_version;             // 远程 CLI 自报版本（探测阶段可能为空）
    QString server_version;          // 远程 server 自报版本（探测阶段可能为空）
    QString os_name;                 // 远程发行版（如 Deepin 20.9）
    QString arch;                    // 远程架构（如 x86_64）
    qint64  free_mb = 0;             // 远程 $HOME 所在分区剩余空间（MB）
    QString error;                   // 探测失败原因（reachable=false 时有效）
};

Q_DECLARE_METATYPE(RemoteState)

#endif // REPAIRTYPES_H
