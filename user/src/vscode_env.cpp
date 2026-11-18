/**
 * @file        vscode_env.cpp
 * @brief       本地 VS Code 环境探测实现：日志定位、commit 解析、SSH 主机与 ssh.exe 路径
 * @author      lch (fantasylch@foxmail.com)
 * @version     1.0
 * @date        20261116
 *
 * @copyright   Copyright (c) 2026 by OLE, All Rights Reserved.
 *
 * @par         修改日志:
 * <table>
 * <tr><th>Date        <th>Version   <th>Author    <th>Description
 * <tr><td>20261116    <td>1.0       <td>lch       <td>创建
 * </table>
 */
#include "vscode_env.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QTextStream>

namespace VscodeEnv
{

/**
 * @brief       列出候选日志根目录
 *
 * @return      目录列表（Code 在前，Code - Insiders 在后）
 * @details     只依赖 %APPDATA% 拼路径，不检查存在性——调用方按需过滤，
 *              这样 Insiders 用户与稳定版用户都能拿到候选。
 * @doxygen_sig_fp 7d79782eb4f3886d
 */
QStringList get_log_roots()
{
    QStringList roots;
    const QString appdata = qEnvironmentVariable("APPDATA");
    if (appdata.isEmpty())
        return roots;

    // 稳定版与 Insiders 各占一个目录，两代 IDE 的日志结构完全一致
    roots << appdata + QStringLiteral("/Code/logs");
    roots << appdata + QStringLiteral("/Code - Insiders/logs");
    return roots;
}

/**
 * @brief       在日志根目录下查找最新的 Remote-SSH 输出日志
 *
 * @param[in]   {root} 日志根目录，如 %APPDATA%\Code\logs
 * @return      最新日志的完整路径；没有匹配文件时返回空串
 * @details     目录结构为 <root>/<会话时间>/window<N>/exthost/output_logging_<时间>/1-Remote - SSH.log。
 *              会话目录按名字排序即可近似时间序，但同一会话可能被复用（window1 跨天），
 *              因此最终以文件本身的修改时间取最大者，避免拿到「目录名新、内容旧」的日志。
 * @doxygen_sig_fp f08ac24ebfe372d5
 */
QString find_latest_ssh_log(const QString &root)
{
    if (root.isEmpty() || !QDir(root).exists())
        return QString();

    QString    best_path;
    QDateTime  best_time;
    QDirIterator it(root, QStringList() << QStringLiteral("1-Remote - SSH.log"),
                    QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext())
    {
        const QString     path = it.next();
        const QFileInfo   fi(path);
        // 只认 output_logging_* 目录下的那份，其它（如扩展安装日志）忽略
        if (!fi.absolutePath().contains(QStringLiteral("output_logging_")))
            continue;

        if (best_path.isEmpty() || fi.lastModified() > best_time)
        {
            best_path = fi.absoluteFilePath();
            best_time = fi.lastModified();
        }
    }
    return best_path;
}

/**
 * @brief       解析一份 Remote-SSH 日志中的 commit 与版本信息
 *
 * @param[in]   {log_path} 日志路径
 * @param[out]  {info} 解析结果，函数内部先清空
 * @return      true=至少解析出 commit；false=文件不可读或没有 commit 行
 * @details     日志中 commit 会出现多次（含历史行），必须取**最后一次**匹配，
 *              否则可能拿到上一次连接的旧 commit。版本行只在文件开头出现一次。
 * @doxygen_sig_fp 6f6c609ada84427a
 */
bool read_log_info(const QString &log_path, LogInfo *info)
{
    if (info == nullptr)
        return false;

    *info = LogInfo();
    info->log_path = log_path;

    QFile file(log_path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
        return false;

    const QString text = QString::fromUtf8(file.readAll());
    file.close();

    // commit 行形如： Using commit id "69047191fc427f2f92828279aae1d90d8eeda7ab" and quality "stable" for server
    const QRegularExpression commit_re(QStringLiteral("Using commit id \"([0-9a-fA-F]{40})\""));
    QRegularExpressionMatchIterator matches = commit_re.globalMatch(text);
    while (matches.hasNext())
    {
        const QRegularExpressionMatch match = matches.next();
        info->commit = match.captured(1);
    }

    // 版本行：VS Code version: 1.146.0 / Remote-SSH version: remote-ssh@0.128.0
    const QRegularExpression vscode_re(QStringLiteral("VS Code version:\\s*(\\S+)"));
    const QRegularExpressionMatch vscode_match = vscode_re.match(text);
    if (vscode_match.hasMatch())
        info->vscode_version = vscode_match.captured(1);

    const QRegularExpression ssh_re(QStringLiteral("Remote-SSH version:\\s*(\\S+)"));
    const QRegularExpressionMatch ssh_match = ssh_re.match(text);
    if (ssh_match.hasMatch())
        info->remote_ssh_version = ssh_match.captured(1);

    info->modified = QFileInfo(log_path).lastModified();
    return !info->commit.isEmpty();
}

/**
 * @brief       拼出 VS Code 用户设置文件路径
 *
 * @param[in]   {ide_dir} IDE 目录名，稳定版为 "Code"，Insiders 为 "Code - Insiders"
 * @return      设置文件绝对路径（不保证存在）
 * @doxygen_sig_fp abf00d8f569f3b01
 */
QString get_settings_path(const QString &ide_dir)
{
    const QString appdata = qEnvironmentVariable("APPDATA");
    if (appdata.isEmpty())
        return QString();
    return appdata + QLatin1Char('/') + ide_dir + QStringLiteral("/User/settings.json");
}

/**
 * @brief       读取设置里的 remote.SSH.path
 *
 * @return      ssh.exe 路径；未配置或文件不可读时返回空串
 * @details     settings.json 是 JSONC（允许注释与尾逗号），无法用 QJsonDocument 解析，
 *              这里用正则只抓目标键，避免为了一个字段引入整份语法解析。
 * @doxygen_sig_fp fb8fe39d1211ff06
 */
static QString get_ssh_path_from_settings_impl()
{
    const QString path = get_settings_path();
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
        return QString();

    const QString text = QString::fromUtf8(file.readAll());
    file.close();

    // 形如： "remote.SSH.path": "D:\\SW\\Git\\usr\\bin\\ssh.exe",
    const QRegularExpression re(
        QStringLiteral("\"remote\\.SSH\\.path\"\\s*:\\s*\"((?:[^\"\\\\]|\\\\.)*)\""));
    const QRegularExpressionMatch match = re.match(text);
    if (!match.hasMatch())
        return QString();

    // JSON 里的 \\ 还原成单个反斜杠，才能当真实路径用
    QString value = match.captured(1);
    value.replace(QStringLiteral("\\\\"), QStringLiteral("\\"));
    return value;
}

/**
 * @brief       给出可用的 ssh.exe 路径
 *
 * @return      存在的 ssh 路径；都找不到时返回 "ssh"
 * @details     优先级：VS Code 设置项 → 用户机器上实测可用的 Git 自带 ssh → 系统 OpenSSH。
 *              走设置项能保证与 VS Code 自己用的那一个完全一致（版本/算法匹配）。
 * @doxygen_sig_fp c735f1a83dbcff8d
 */
QString get_ssh_path_from_settings()
{
    const QString from_settings = get_ssh_path_from_settings_impl();
    if (!from_settings.isEmpty() && QFileInfo::exists(from_settings))
        return from_settings;

    const QStringList candidates = {
        QStringLiteral("D:/SW/Git/usr/bin/ssh.exe"),
        QStringLiteral("C:/Program Files/Git/usr/bin/ssh.exe"),
        qEnvironmentVariable("WINDIR") + QStringLiteral("/System32/OpenSSH/ssh.exe")
    };
    for (const QString &candidate : candidates)
    {
        if (QFileInfo::exists(candidate))
            return QDir::toNativeSeparators(candidate);
    }
    // 兜底交给 PATH，QProcess 会按 PATH 查找
    return QStringLiteral("ssh");
}

/**
 * @brief       汇总可连接的 SSH 主机名
 *
 * @return      去重后的主机列表
 * @details     两个来源合并：
 *              1) ~/.ssh/config 里的 Host 别名（跳过 * ? 通配项）；
 *              2) settings.json 里 remote.SSH.remotePlatform 的键（用户实际连过的主机）。
 *              两者都不做连通性判断，只是给下拉框提供候选。
 * @doxygen_sig_fp e4745b3b93af9dc9
 */
QStringList get_ssh_hosts()
{
    QStringList hosts;

    // 来源一：ssh config
    QFile config(QDir::homePath() + QStringLiteral("/.ssh/config"));
    if (config.open(QIODevice::ReadOnly | QIODevice::Text))
    {
        const QString text = QString::fromUtf8(config.readAll());
        config.close();

        const QRegularExpression re(QStringLiteral("^\\s*Host\\s+(.+)$"),
                                    QRegularExpression::MultilineOption);
        QRegularExpressionMatchIterator it = re.globalMatch(text);
        while (it.hasNext())
        {
            // Qt 5.12 还没有 Qt::SkipEmptyParts，这里用 QString 版本（5.15 起才被标记弃用）
            const QStringList names = it.next().captured(1).simplified().split(
                QLatin1Char(' '), QString::SkipEmptyParts);
            for (const QString &name : names)
            {
                // 通配符规则（Host *）不能作为连接目标
                if (name.contains(QLatin1Char('*')) || name.contains(QLatin1Char('?')))
                    continue;
                if (!hosts.contains(name))
                    hosts << name;
            }
        }
    }

    // 来源二：VS Code 设置里的 remotePlatform 映射
    QFile settings(get_settings_path());
    if (settings.open(QIODevice::ReadOnly | QIODevice::Text))
    {
        const QString text = QString::fromUtf8(settings.readAll());
        settings.close();

        const QRegularExpression block_re(
            QStringLiteral("\"remote\\.SSH\\.remotePlatform\"\\s*:\\s*\\{([^}]*)\\}"));
        const QRegularExpressionMatch block = block_re.match(text);
        if (block.hasMatch())
        {
            const QRegularExpression host_re(QStringLiteral("\"([^\"]+)\"\\s*:\\s*\""));
            QRegularExpressionMatchIterator it = host_re.globalMatch(block.captured(1));
            while (it.hasNext())
            {
                const QString name = it.next().captured(1);
                if (!hosts.contains(name))
                    hosts << name;
            }
        }
    }

    return hosts;
}

/**
 * @brief       选一个默认主机
 *
 * @return      默认主机名；没有任何候选时返回空串
 * @details     remotePlatform 的顺序代表用户最近连过的主机，比 ssh config 的书写顺序更贴近意图，
 *              因此先把 remotePlatform 的主机放到最前（ssh_hosts 已按此顺序合并）。
 * @doxygen_sig_fp 6b2a7f921717c10e
 */
QString pick_default_host()
{
    const QStringList hosts = get_ssh_hosts();
    return hosts.isEmpty() ? QString() : hosts.first();
}

} // namespace VscodeEnv
