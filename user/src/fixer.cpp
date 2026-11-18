/**
 * @file        fixer.cpp
 * @brief       一键修复流程状态机实现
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
#include "fixer.h"

#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>
#include <QUrl>

#include "downloader.h"
#include "ssh_runner.h"
#include "vscode_env.h"

namespace
{
// 微软官方下载地址模板：commit 后的段为产物名（cli-alpine-x64 / server-linux-x64）
const char *kUpdateUrlTemplate = "https://update.code.visualstudio.com/commit:%1/%2/stable";

// 远程脚本超时：体检/复核要快，安装要解 228 MB 的包，给足时间
const int kProbeTimeoutMs   = 30000;
const int kInstallTimeoutMs = 240000;
const int kVerifyTimeoutMs  = 40000;

// 进度区间划分（百分比），与 set_stage 的文案配套
const int kPercentDetect       = 3;
const int kPercentProbe        = 12;
const int kPercentCliStart     = 18;
const int kPercentCliEnd       = 35;
const int kPercentServerStart  = 35;
const int kPercentServerEnd    = 62;
const int kPercentUploadStart  = 62;
const int kPercentUploadEnd    = 88;
const int kPercentInstall      = 90;
const int kPercentVerify       = 96;
} // namespace

/**
 * @brief       构造：创建 SSH 执行器与下载器并连接信号
 *
 * @param[in]   {parent} 父对象
 * @doxygen_sig_fp addb4bb34f106173
 */
Fixer::Fixer(QObject *parent)
    : QObject(parent)
    , m_ssh(new SshRunner(this))
    , m_downloader(new Downloader(this))
{
    connect(m_ssh, &SshRunner::script_finished, this, &Fixer::on_script_finished);
    connect(m_ssh, &SshRunner::upload_finished, this, &Fixer::on_upload_finished);
    connect(m_ssh, &SshRunner::upload_progress_changed, this, &Fixer::on_upload_progress);
    connect(m_downloader, &Downloader::progress_changed, this, &Fixer::on_download_progress);
    connect(m_downloader, &Downloader::finished, this, &Fixer::on_download_finished);
}

/**
 * @brief       析构：中止仍在进行的子任务
 * @doxygen_sig_fp 80274c75639c52c0
 */
Fixer::~Fixer()
{
    if (m_downloader->check_busy())
        m_downloader->abort();
    if (m_ssh->check_busy())
        m_ssh->abort();
}

/**
 * @brief       设置本次运行参数
 *
 * @param[in]   {options} 参数集合
 * @details     同时把 ssh 路径与主机下发给执行器，避免每次调用重复设置。
 * @return      none
 * @doxygen_sig_fp f96dd3633655a732
 */
void Fixer::set_options(const Options &options)
{
    m_options = options;
    m_ssh->set_ssh_path(options.ssh_path);
    m_ssh->set_host(options.host);
}

/**
 * @brief       取当前参数
 *
 * @return      参数副本
 * @doxygen_sig_fp ac14b89d92458c8b
 */
Fixer::Options Fixer::get_options() const
{
    return m_options;
}

/**
 * @brief       仅执行「检测 commit」
 *
 * @details     读完日志即回报结果，不发任何远程命令。
 * @return      none
 * @doxygen_sig_fp 6a1070afae0a5b99
 */
void Fixer::detect_commit()
{
    if (check_busy())
        return;
    m_repair_mode = false;
    m_aborting    = false;

    if (!step_detect())
        return;

    set_stage(FixStage::Done, QStringLiteral("已检测到 commit"));
    emit_progress(100);
    emit finished(true, QStringLiteral("已检测到 commit %1").arg(m_state.commit));
}

/**
 * @brief       仅执行「远程体检」
 *
 * @details     没有 commit 时先自动检测，再走一次 SSH 探测。
 * @return      none
 * @doxygen_sig_fp 409244fd8431e5c6
 */
void Fixer::probe_remote()
{
    if (check_busy())
        return;
    m_repair_mode = false;
    m_aborting    = false;

    if (!step_detect())
        return;                    // 没有 commit 就无从体检

    step_probe();
}

/**
 * @brief       一键修复：检测 → 体检 → 下载 → 上传 → 安装 → 复核
 * @return      none
 * @doxygen_sig_fp 92cff3de1cd03eae
 */
void Fixer::start_repair()
{
    if (check_busy())
        return;
    m_repair_mode   = true;
    m_aborting      = false;
    m_need_cli      = false;
    m_need_server   = false;
    m_uploaded_cli  = false;
    m_uploaded_server = false;
    m_state = RemoteState();

    // 缓存目录必须先能建，否则后续下载全部失败
    if (!ensure_work_dir())
    {
        fail(QStringLiteral("无法创建缓存目录：%1").arg(m_options.work_dir));
        return;
    }

    if (!step_detect())
        return;

    step_probe();
}

/**
 * @brief       中止当前流程
 *
 * @details     先置标记再中止子任务，使异步回调中的失败信号被识别为「用户取消」。
 * @return      none
 * @doxygen_sig_fp 6cee7fcf17f1e918
 */
void Fixer::abort()
{
    if (!check_busy())
        return;

    m_aborting = true;
    m_step     = StepNone;

    if (m_downloader->check_busy())
        m_downloader->abort();
    if (m_ssh->check_busy())
        m_ssh->abort();

    emit_log(QStringLiteral("已中止"), LogLevel::Warn);
    set_stage(FixStage::Idle, QStringLiteral("已中止"));
    emit finished(false, QStringLiteral("用户中止"));
}

/**
 * @brief       是否正在执行
 *
 * @return      true=有流程在跑
 * @doxygen_sig_fp a9455f1a50dd8e01
 */
bool Fixer::check_busy() const
{
    return m_step != StepNone;
}

/**
 * @brief       第一步：确定目标 commit
 *
 * @details     commit 可以来自界面手填，也可以从最新的 Remote-SSH 日志里解析。
 *              两者都没有就无法继续——没有 commit 就不知道该装哪个版本的 server。
 * @return      none
 * @doxygen_sig_fp 7475467a1a578b2c
 */
bool Fixer::step_detect()
{
    m_step = StepNone;
    m_state.host = m_options.host;

    set_stage(FixStage::DetectCommit, QStringLiteral("解析 VS Code 日志…"));
    emit_progress(kPercentDetect);

    // 手填优先：40 位十六进制视为有效
    const QRegularExpression commit_re(QStringLiteral("^[0-9a-fA-F]{40}$"));
    if (commit_re.match(m_options.commit).hasMatch())
    {
        m_state.commit = m_options.commit.toLower();
        emit_log(QStringLiteral("使用手填 commit：%1").arg(m_state.commit), LogLevel::Info);
        emit state_changed(m_state);
    }
    else
    {
        QString log_path;
        const QStringList roots = VscodeEnv::get_log_roots();
        for (const QString &root : roots)
        {
            log_path = VscodeEnv::find_latest_ssh_log(root);
            if (!log_path.isEmpty())
                break;
        }

        if (log_path.isEmpty())
        {
            fail(QStringLiteral("没找到 Remote-SSH 日志。请在 VS Code 里先尝试连接一次"
                                "（哪怕失败），或直接手填 40 位 commit。"));
            return false;
        }

        VscodeEnv::LogInfo info;
        if (!VscodeEnv::read_log_info(log_path, &info))
        {
            fail(QStringLiteral("日志里没有 commit 记录：%1").arg(log_path));
            return false;
        }

        m_state.commit = info.commit.toLower();
        emit_log(QStringLiteral("日志：%1").arg(QDir::toNativeSeparators(log_path)), LogLevel::Info);
        emit_log(QStringLiteral("目标版本：VS Code %1 / %2 / commit %3")
                     .arg(info.vscode_version.isEmpty() ? QStringLiteral("?") : info.vscode_version,
                          info.remote_ssh_version.isEmpty() ? QStringLiteral("?") : info.remote_ssh_version,
                          m_state.commit),
                 LogLevel::Ok);
        emit state_changed(m_state);
    }

    if (m_options.host.isEmpty())
    {
        fail(QStringLiteral("没有指定 SSH 主机"));
        return false;
    }
    return true;
}

/**
 * @brief       第二步：SSH 体检，判断远程缺哪一半
 *
 * @details     VS Code 远程运行需要两样东西：CLI 二进制与 server 目录。
 *              体检脚本用 key=value 输出，便于稳定解析（不受本地语言环境影响）。
 * @return      none
 * @doxygen_sig_fp 83dd27581f17d329
 */
void Fixer::step_probe()
{
    set_stage(FixStage::ProbeRemote,
              QStringLiteral("连接 %1 检查远程组件…").arg(m_options.host));
    emit_progress(kPercentProbe);

    m_step = StepProbe;
    if (!m_ssh->run_script(build_probe_script(), kProbeTimeoutMs))
    {
        fail(QStringLiteral("无法启动 ssh，请检查 ssh.exe 路径与主机名"));
    }
}

/**
 * @brief       第三步：下载 CLI 包（约 13 MB）
 * @return      none
 * @doxygen_sig_fp bf443554504b77df
 */
void Fixer::step_download_cli()
{
    const QString path = get_cache_path(QStringLiteral("cli-%1.tar.gz").arg(m_state.commit));

    // 已有完整缓存就直接用，省一次 13 MB 下载
    if (QFileInfo(path).size() > 1024 * 1024)
    {
        emit_log(QStringLiteral("本机已有 CLI 包缓存：%1").arg(QDir::toNativeSeparators(path)),
                 LogLevel::Info);
        step_download_server();
        return;
    }

    set_stage(FixStage::DownloadCli, QStringLiteral("下载 CLI 包（约 13 MB）…"));
    m_step = StepDownloadCli;

    const QString url = QString::fromLatin1(kUpdateUrlTemplate)
                            .arg(m_state.commit, QStringLiteral("cli-alpine-x64"));
    emit_log(QStringLiteral("下载 %1").arg(url), LogLevel::Info);
    m_downloader->start(QUrl(url), path);
}

/**
 * @brief       第四步：下载 server 包（约 228 MB，可关闭）
 * @return      none
 * @doxygen_sig_fp cfbb13239deb6e35
 */
void Fixer::step_download_server()
{
    if (!m_need_server || !m_options.fetch_server)
    {
        step_upload_next();
        return;
    }

    const QString path = get_cache_path(QStringLiteral("server-%1.tar.gz").arg(m_state.commit));
    if (QFileInfo(path).size() > 100 * 1024 * 1024)
    {
        emit_log(QStringLiteral("本机已有 server 包缓存：%1").arg(QDir::toNativeSeparators(path)),
                 LogLevel::Info);
        step_upload_next();
        return;
    }

    set_stage(FixStage::DownloadServer, QStringLiteral("下载 server 包（约 228 MB）…"));
    m_step = StepDownloadServer;

    const QString url = QString::fromLatin1(kUpdateUrlTemplate)
                            .arg(m_state.commit, QStringLiteral("server-linux-x64"));
    emit_log(QStringLiteral("下载 %1").arg(url), LogLevel::Info);
    m_downloader->start(QUrl(url), path);
}

/**
 * @brief       第五步：按需上传安装包
 *
 * @details     两个包分别上传，任一失败即终止；上传顺序固定为 CLI → server。
 * @return      none
 * @doxygen_sig_fp 4308d9fa7853759a
 */
void Fixer::step_upload_next()
{
    if (m_need_cli && !m_uploaded_cli)
    {
        set_stage(FixStage::Upload, QStringLiteral("上传 CLI 包到远程…"));
        m_step = StepUploadCli;
        const QString local = get_cache_path(QStringLiteral("cli-%1.tar.gz").arg(m_state.commit));
        if (!m_ssh->upload_file(local, get_remote_tmp_cli()))
            fail(QStringLiteral("CLI 包上传启动失败：%1").arg(QDir::toNativeSeparators(local)));
        return;
    }

    if (m_need_server && !m_uploaded_server)
    {
        set_stage(FixStage::Upload, QStringLiteral("上传 server 包到远程（约 228 MB）…"));
        m_step = StepUploadServer;
        const QString local = get_cache_path(QStringLiteral("server-%1.tar.gz").arg(m_state.commit));
        if (!m_ssh->upload_file(local, get_remote_tmp_server()))
            fail(QStringLiteral("server 包上传启动失败：%1").arg(QDir::toNativeSeparators(local)));
        return;
    }

    step_install();
}

/**
 * @brief       第六步：远程解包、落位、赋权
 * @return      none
 * @doxygen_sig_fp f15bf084da2c91ee
 */
void Fixer::step_install()
{
    set_stage(FixStage::Install, QStringLiteral("远程解包安装…"));
    emit_progress(kPercentInstall);

    m_step = StepInstall;
    if (!m_ssh->run_script(build_install_script(), kInstallTimeoutMs))
        fail(QStringLiteral("无法启动安装脚本"));
}

/**
 * @brief       第七步：复核远程版本
 * @return      none
 * @doxygen_sig_fp 3c636bb2e58e60d7
 */
void Fixer::step_verify()
{
    set_stage(FixStage::Verify, QStringLiteral("复核远程版本…"));
    emit_progress(kPercentVerify);

    m_step = StepVerify;
    if (!m_ssh->run_script(build_verify_script(), kVerifyTimeoutMs))
        fail(QStringLiteral("无法启动复核脚本"));
}

/**
 * @brief       收尾：全部成功后回报
 * @return      none
 * @doxygen_sig_fp 6dfa1bc213ec42dd
 */
void Fixer::step_finish_ok()
{
    m_step = StepNone;
    emit_progress(100);
    set_stage(FixStage::Done, QStringLiteral("修复完成"));

    const QString summary = QStringLiteral(
        "远程已就绪（commit %1）。回到 VS Code 重新连接 %2 即可。")
        .arg(m_state.commit, m_options.host);
    emit_log(summary, LogLevel::Ok);
    emit finished(true, summary);
}

/**
 * @brief       终止流程并回报失败
 *
 * @param[in]   {reason} 面向用户的原因描述
 * @return      none
 * @doxygen_sig_fp 7a7e664b4a8ca405
 */
void Fixer::fail(const QString &reason)
{
    m_step = StepNone;
    emit_log(reason, LogLevel::Error);
    set_stage(FixStage::Failed, reason);
    emit finished(false, reason);
}

/**
 * @brief       切换阶段并广播
 *
 * @param[in]   {stage} 阶段枚举
 * @param[in]   {text} 界面显示文案
 * @return      none
 * @doxygen_sig_fp 78c22089660a8529
 */
void Fixer::set_stage(FixStage stage, const QString &text)
{
    emit stage_changed(stage, text);
}

/**
 * @brief       输出一条日志
 *
 * @param[in]   {text} 内容
 * @param[in]   {level} 级别
 * @return      none
 * @doxygen_sig_fp eeebbc03a6a1d1f3
 */
void Fixer::emit_log(const QString &text, LogLevel level)
{
    emit log_message(text, level);
}

/**
 * @brief       更新进度
 *
 * @param[in]   {percent} 0-100
 * @return      none
 * @doxygen_sig_fp b88264d937cc603b
 */
void Fixer::emit_progress(int percent)
{
    emit progress_changed(qBound(0, percent, 100));
}

/**
 * @brief       生成体检脚本
 *
 * @return      POSIX sh 脚本
 * @details     只读探测：判断 CLI 与 server 是否就位，并顺带带回归发行版/架构/剩余空间，
 *              便于在日志里判断「是不是磁盘满了」这类环境问题。
 * @doxygen_sig_fp 573ae59c6a9a6d49
 */
QString Fixer::build_probe_script() const
{
    return QStringLiteral(
        "C=%1\n"
        "A=\"$HOME/.vscode-server\"\n"
        "if [ -x \"$A/code-$C\" ]; then CLI=yes; else CLI=no; fi\n"
        "if [ -x \"$A/cli/servers/Stable-$C/server/bin/code-server\" ]; then SRV=yes; else SRV=no; fi\n"
        "OS=$(sed -n 's/^PRETTY_NAME=//p' /etc/os-release 2>/dev/null | tr -d '\"')\n"
        "FREE=$(df -Pk \"$HOME\" 2>/dev/null | awk 'NR==2 {print $4}')\n"
        "echo \"cli=$CLI\"\n"
        "echo \"server=$SRV\"\n"
        "echo \"os=$OS\"\n"
        "echo \"arch=$(uname -m)\"\n"
        "echo \"free_mb=$FREE\"\n")
        .arg(m_state.commit);
}

/**
 * @brief       生成安装脚本
 *
 * @return      POSIX sh 脚本
 * @details     安装逻辑与 VS Code 官方脚本产出的目录结构完全一致：
 *              CLI 落到 ~/.vscode-server/code-<commit>，
 *              server 落到 ~/.vscode-server/cli/servers/Stable-<commit>/server。
 *              用 cp/mv 而非软链，避免远程 $HOME 不支持符号链接的情况。
 * @doxygen_sig_fp b4c86c574d47d5ff
 */
QString Fixer::build_install_script() const
{
    QString script = QStringLiteral(
        "set -e\n"
        "C=%1\n"
        "A=\"$HOME/.vscode-server\"\n"
        "mkdir -p \"$A/cli/servers\"\n"
        "T=$(mktemp -d)\n"
        "echo \"install_start=1\"\n")
        .arg(m_state.commit);

    if (m_need_cli)
    {
        script += QStringLiteral(
            "tar -xzf \"%1\" -C \"$T\"\n"
            "if [ ! -f \"$T/code\" ]; then echo \"bad_cli_archive=1\"; exit 21; fi\n"
            "mv -f \"$T/code\" \"$A/code-$C\"\n"
            "chmod 755 \"$A/code-$C\"\n"
            "echo \"cli_installed=1\"\n")
            .arg(get_remote_tmp_cli());
    }

    if (m_need_server)
    {
        script += QStringLiteral(
            "mkdir -p \"$T/srv\"\n"
            "tar -xzf \"%1\" -C \"$T/srv\" --strip-components=1\n"
            "D=\"$A/cli/servers/Stable-$C\"\n"
            "rm -rf \"$D/server\"\n"
            "mkdir -p \"$D\"\n"
            "mv \"$T/srv\" \"$D/server\"\n"
            "echo \"server_installed=1\"\n")
            .arg(get_remote_tmp_server());
    }

    script += QStringLiteral(
        "rm -rf \"$T\"\n"
        "rm -f \"%1\" \"%2\"\n"
        "echo \"install_ok=1\"\n")
        .arg(get_remote_tmp_cli(), get_remote_tmp_server());

    return script;
}

/**
 * @brief       生成复核脚本
 *
 * @return      POSIX sh 脚本
 * @details     直接跑两个二进制取版本行，比看文件大小更能证明「装的东西真能运行」。
 * @doxygen_sig_fp 8fd675b187851ebd
 */
QString Fixer::build_verify_script() const
{
    return QStringLiteral(
        "C=%1\n"
        "A=\"$HOME/.vscode-server\"\n"
        "CLI_OUT=$(\"$A/code-$C\" --version 2>&1 | head -2 | tr '\\n' '|')\n"
        "SRV_OUT=$(\"$A/cli/servers/Stable-$C/server/bin/code-server\" --version 2>&1 | head -1)\n"
        "echo \"cli=$CLI_OUT\"\n"
        "echo \"server=$SRV_OUT\"\n")
        .arg(m_state.commit);
}

/**
 * @brief       本机缓存文件路径
 *
 * @param[in]   {name} 文件名
 * @return      工作目录下的完整路径
 * @doxygen_sig_fp d84faddad7f368cb
 */
QString Fixer::get_cache_path(const QString &name) const
{
    return m_options.work_dir + QLatin1Char('/') + name;
}

/**
 * @brief       远程 CLI 包暂存路径
 *
 * @return      /tmp 下的固定命名（不含空格，便于 ssh 直接拼命令）
 * @doxygen_sig_fp 7e698474aa9a43a9
 */
QString Fixer::get_remote_tmp_cli() const
{
    return QStringLiteral("/tmp/vscode_remote_fixer_cli_%1.tar.gz").arg(m_state.commit);
}

/**
 * @brief       远程 server 包暂存路径
 *
 * @return      /tmp 下的固定命名
 * @doxygen_sig_fp 80a1659fc7137945
 */
QString Fixer::get_remote_tmp_server() const
{
    return QStringLiteral("/tmp/vscode_remote_fixer_server_%1.tar.gz").arg(m_state.commit);
}

/**
 * @brief       确保本机缓存目录存在
 *
 * @return      true=目录可用
 * @doxygen_sig_fp 5e8987ec8f44017c
 */
bool Fixer::ensure_work_dir()
{
    if (m_options.work_dir.isEmpty())
        return false;
    QDir dir;
    return dir.mkpath(m_options.work_dir);
}

/**
 * @brief       从 key=value 输出里取某个键的值
 *
 * @param[in]   {output} 脚本输出全文
 * @param[in]   {key} 键名
 * @return      值；没有该键时返回空串
 * @details     只认形如 `key=value` 的行，避免远端 shell 提示串污染解析结果。
 * @doxygen_sig_fp 92c662cffaac7101
 */
QString Fixer::parse_kv(const QString &output, const QString &key)
{
    const QString prefix = key + QLatin1Char('=');
    const QStringList lines = output.split(QLatin1Char('\n'));
    for (const QString &line : lines)
    {
        const QString trimmed = line.trimmed();
        if (trimmed.startsWith(prefix))
            return trimmed.mid(prefix.length());
    }
    return QString();
}

/**
 * @brief       远程脚本结束：按当前步骤推进状态机
 *
 * @param[in]   {ok} 退出码是否为 0
 * @param[in]   {exit_code} 退出码
 * @param[in]   {output} stdout+stderr 合并输出
 * @details     这是整个流程的主干分支，四个步骤（体检/安装/复核）在此汇合。
 * @return      none
 * @doxygen_sig_fp b437c2c9935dfb8d
 */
void Fixer::on_script_finished(bool ok, int exit_code, const QString &output)
{
    if (m_aborting || m_step == StepNone)
        return;

    const Step step = m_step;

    if (!ok && step != StepVerify)
    {
        fail(QStringLiteral("远程命令失败（退出码 %1）：\n%2")
                 .arg(exit_code)
                 .arg(output.trimmed().right(500)));
        return;
    }

    if (step == StepProbe)
    {
        // 体检结果：把远程事实填进 state，界面据此刷新三张卡
        m_state.reachable  = true;
        m_state.cli_ok     = (parse_kv(output, QStringLiteral("cli")) == QStringLiteral("yes"));
        m_state.server_ok  = (parse_kv(output, QStringLiteral("server")) == QStringLiteral("yes"));
        m_state.os_name    = parse_kv(output, QStringLiteral("os"));
        m_state.arch       = parse_kv(output, QStringLiteral("arch"));
        // 远端 df -Pk 给的是 KB，统一换算成 MB 供界面显示
        m_state.free_mb    = parse_kv(output, QStringLiteral("free_mb")).toLongLong() / 1024;
        emit state_changed(m_state);

        emit_log(QStringLiteral("远程：%1 %2，剩余空间 %3 MB")
                     .arg(m_state.os_name.isEmpty() ? QStringLiteral("?") : m_state.os_name,
                          m_state.arch,
                          QString::number(m_state.free_mb)),
                 LogLevel::Info);
        emit_log(QStringLiteral("CLI 二进制：%1　server 目录：%2")
                     .arg(m_state.cli_ok ? QStringLiteral("已就位") : QStringLiteral("缺失"),
                          m_state.server_ok ? QStringLiteral("已就位") : QStringLiteral("缺失")),
                 (m_state.cli_ok && m_state.server_ok) ? LogLevel::Ok : LogLevel::Warn);

        m_need_cli    = !m_state.cli_ok;
        m_need_server = !m_state.server_ok;

        if (!m_repair_mode)
        {
            m_step = StepNone;
            emit_progress(100);
            set_stage(FixStage::Done, QStringLiteral("体检完成"));
            const QString summary = (m_need_cli || m_need_server)
                ? QStringLiteral("远程缺：%1%2")
                      .arg(m_need_cli ? QStringLiteral("CLI") : QString(),
                           m_need_server ? QStringLiteral(" server") : QString())
                : QStringLiteral("远程组件齐全，无需修复");
            emit finished(true, summary);
            return;
        }

        if (!m_need_cli && !m_need_server)
        {
            emit_log(QStringLiteral("远程组件已齐全，跳过下载安装"), LogLevel::Ok);
            step_verify();
            return;
        }

        // 缺哪一半先补哪一半：CLI 只有 13 MB，优先
        if (m_need_cli)
            step_download_cli();
        else
            step_download_server();
        return;
    }

    if (step == StepInstall)
    {
        if (!output.contains(QStringLiteral("install_ok=1")))
        {
            fail(QStringLiteral("安装脚本未正常结束：\n%1").arg(output.trimmed().right(500)));
            return;
        }
        emit_log(QStringLiteral("安装完成：%1")
                     .arg(output.split(QLatin1Char('\n'), QString::SkipEmptyParts)
                              .filter(QStringLiteral("_installed=1"))
                              .join(QStringLiteral("、"))),
                 LogLevel::Ok);
        step_verify();
        return;
    }

    if (step == StepVerify)
    {
        const QString cli_out = parse_kv(output, QStringLiteral("cli"));
        const QString srv_out = parse_kv(output, QStringLiteral("server"));
        m_state.cli_version    = cli_out.section(QLatin1Char('|'), 0, 0).trimmed();
        m_state.server_version = srv_out.trimmed();

        const bool cli_good = cli_out.contains(m_state.commit);
        const bool srv_good = !srv_out.trimmed().isEmpty() && srv_out.contains(m_state.commit);

        emit_log(QStringLiteral("远程 CLI：%1")
                     .arg(cli_out.isEmpty() ? QStringLiteral("(无输出)") : cli_out),
                 cli_good ? LogLevel::Ok : LogLevel::Warn);
        emit_log(QStringLiteral("远程 server：%1")
                     .arg(srv_out.isEmpty() ? QStringLiteral("(无输出)") : srv_out),
                 srv_good ? LogLevel::Ok : LogLevel::Warn);

        m_state.cli_ok    = cli_good;
        m_state.server_ok = srv_good;
        emit state_changed(m_state);

        if (!cli_good || !srv_good)
        {
            fail(QStringLiteral("复核未通过：远程组件版本与 commit 不一致，请重试一次"));
            return;
        }
        step_finish_ok();
    }
}

/**
 * @brief       上传结束：记录进度并继续
 *
 * @param[in]   {ok} 是否成功
 * @param[in]   {error_text} 失败原因
 * @return      none
 * @doxygen_sig_fp 6e726cd218b28e7b
 */
void Fixer::on_upload_finished(bool ok, const QString &error_text)
{
    if (m_aborting)
        return;

    if (!ok)
    {
        fail(QStringLiteral("上传失败：%1").arg(error_text));
        return;
    }

    if (m_step == StepUploadCli)
    {
        m_uploaded_cli = true;
        emit_log(QStringLiteral("CLI 包已上传"), LogLevel::Info);
    }
    else if (m_step == StepUploadServer)
    {
        m_uploaded_server = true;
        emit_log(QStringLiteral("server 包已上传"), LogLevel::Info);
    }

    step_upload_next();
}

/**
 * @brief       上传进度回调
 *
 * @param[in]   {sent} 已发送字节
 * @param[in]   {total} 总字节
 * @details     把 0-100% 的上传进度映射到整体进度条的上传区间，
 *              两个包分别占用区间的一半。
 * @return      none
 * @doxygen_sig_fp 9477d9a4f7d08b1e
 */
void Fixer::on_upload_progress(qint64 sent, qint64 total)
{
    if (total <= 0)
        return;

    const int span = kPercentUploadEnd - kPercentUploadStart;
    const int seg = (m_need_cli && m_need_server) ? span / 2 : span;
    const int base = kPercentUploadStart
                     + ((m_step == StepUploadServer && m_need_cli) ? seg : 0);

    const double ratio = static_cast<double>(sent) / static_cast<double>(total);
    emit_progress(base + static_cast<int>(ratio * seg));
}

/**
 * @brief       下载进度回调
 *
 * @param[in]   {received} 已下载字节
 * @param[in]   {total} 总字节（-1 表示未知）
 * @return      none
 * @doxygen_sig_fp c9ae6a99146afd1f
 */
void Fixer::on_download_progress(qint64 received, qint64 total)
{
    if (total <= 0)
        return;

    const double ratio = static_cast<double>(received) / static_cast<double>(total);
    if (m_step == StepDownloadCli)
    {
        emit_progress(kPercentCliStart
                      + static_cast<int>(ratio * (kPercentCliEnd - kPercentCliStart)));
    }
    else if (m_step == StepDownloadServer)
    {
        emit_progress(kPercentServerStart
                      + static_cast<int>(ratio * (kPercentServerEnd - kPercentServerStart)));
    }
}

/**
 * @brief       下载结束：校验并推进
 *
 * @param[in]   {ok} 是否成功
 * @param[in]   {error_text} 失败原因
 * @param[in]   {bytes} 落盘字节数
 * @return      none
 * @doxygen_sig_fp 6b244c648cfd1020
 */
void Fixer::on_download_finished(bool ok, const QString &error_text, qint64 bytes)
{
    if (m_aborting)
        return;

    if (!ok)
    {
        fail(QStringLiteral("下载失败：%1").arg(error_text));
        return;
    }

    emit_log(QStringLiteral("下载完成：%1").arg(Downloader::format_size(bytes)), LogLevel::Info);

    if (m_step == StepDownloadCli)
        step_download_server();
    else if (m_step == StepDownloadServer)
        step_upload_next();
}
