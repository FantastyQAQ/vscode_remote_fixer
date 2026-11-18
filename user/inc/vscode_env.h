#ifndef VSCODEENV_H
#define VSCODEENV_H

#include <QDateTime>
#include <QString>
#include <QStringList>

/**
 * @file        vscode_env.h
 * @brief       本地 VS Code 环境探测：日志定位、commit 解析、SSH 主机与 ssh.exe 路径
 * @author      lch (fantasylch@foxmail.com)
 * @version     1.0
 * @date        20261116
 * @note        只读本地文件，不修改任何 VS Code 配置；解析失败一律返回空值由调用方兜底
 */

namespace VscodeEnv
{

/** 从 Remote-SSH 输出日志里解析出的关键信息 */
struct LogInfo
{
    QString   commit;               // 目标 server commit（40 位十六进制）
    QString   vscode_version;       // 本机 VS Code 版本，如 1.146.0
    QString   remote_ssh_version;   // Remote-SSH 扩展版本，如 remote-ssh@0.128.0
    QString   log_path;             // 命中的日志完整路径
    QDateTime modified;             // 日志最后修改时间
};

/** 候选日志根目录（依次为 Code、Code - Insiders），不存在的也返回，由调用方过滤 */
QStringList get_log_roots();

/** 在指定日志根目录下找最新的 Remote-SSH 输出日志，找不到返回空串 */
QString find_latest_ssh_log(const QString &root);

/** 读取一份 Remote-SSH 日志并解析 commit / 版本号，成功返回 true */
bool read_log_info(const QString &log_path, LogInfo *info);

/** 指定 IDE 的用户设置文件路径（默认 Code，可传 "Code - Insiders"） */
QString get_settings_path(const QString &ide_dir = QStringLiteral("Code"));

/** 取 VS Code 设置里的 remote.SSH.path；未配置则回退到常见 ssh.exe 位置 */
QString get_ssh_path_from_settings();

/** 汇总可连接的 SSH 主机：~/.ssh/config 的 Host 别名 + 设置里的 remotePlatform 主机 */
QStringList get_ssh_hosts();

/** 选一个默认主机：优先设置里的 remotePlatform，其次 ssh config 第一条 */
QString pick_default_host();

} // namespace VscodeEnv

#endif // VSCODEENV_H
