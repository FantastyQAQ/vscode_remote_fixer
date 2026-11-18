/**
 * @file        ssh_runner.cpp
 * @brief       SSH 命令执行与文件上传的异步封装实现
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
#include "ssh_runner.h"

#include <QFile>
#include <QFileInfo>
#include <QTimer>

namespace
{
// 脚本输出缓冲上限：安装脚本会打印大量进度点，超过就只保留尾部
const int kMaxOutputBytes = 256 * 1024;

// 上传分块大小：太小会频繁触发信号，太大则首块等待过久
const qint64 kUploadChunkBytes = 128 * 1024;

// QProcess 写缓冲高水位：超过就暂停喂数据，等 bytesWritten 再继续，避免 228 MB 一次性驻留内存
const qint64 kUploadHighWater = 4 * 1024 * 1024;
} // namespace

/**
 * @brief       构造：创建子进程与超时定时器并完成信号连接
 *
 * @param[in]   {parent} 父对象
 * @details     stdout/stderr 合并为单通道，简化调用方解析；进程对象全程复用，避免反复创建。
 * @doxygen_sig_fp 3a120e8117f84b6c
 */
SshRunner::SshRunner(QObject *parent)
    : QObject(parent)
    , m_process(new QProcess(this))
    , m_timeout_timer(new QTimer(this))
{
    m_process->setProcessChannelMode(QProcess::MergedChannels);
    connect(m_process, &QProcess::started, this, &SshRunner::on_process_started);
    connect(m_process, &QProcess::readyRead, this, &SshRunner::on_ready_read);
    connect(m_process, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this, &SshRunner::on_process_finished);
    connect(m_process, &QProcess::errorOccurred, this, &SshRunner::on_process_error);
    connect(m_process, &QProcess::bytesWritten, this, &SshRunner::on_upload_bytes_written);

    m_timeout_timer->setSingleShot(true);
    connect(m_timeout_timer, &QTimer::timeout, this, &SshRunner::on_timeout);
}

/**
 * @brief       析构：确保子进程被终止，避免关窗后残留 ssh 进程
 * @doxygen_sig_fp c32fbf6fd14307ad
 */
SshRunner::~SshRunner()
{
    m_timeout_timer->stop();
    if (m_process->state() != QProcess::NotRunning)
    {
        m_aborting = true;
        m_process->kill();
        m_process->waitForFinished(3000);
    }
    if (m_upload_file != nullptr)
    {
        m_upload_file->close();
        delete m_upload_file;
        m_upload_file = nullptr;
    }
}

/**
 * @brief       设置 ssh.exe 路径
 *
 * @param[in]   {path} 可执行文件路径或 "ssh"（走 PATH）
 * @return      none
 * @doxygen_sig_fp 199e26a9ea43813b
 */
void SshRunner::set_ssh_path(const QString &path)
{
    m_ssh_path = path.isEmpty() ? QStringLiteral("ssh") : path;
}

/**
 * @brief       设置目标主机
 *
 * @param[in]   {host} ssh config 别名或 IP
 * @return      none
 * @doxygen_sig_fp ce2a3b8fe3675497
 */
void SshRunner::set_host(const QString &host)
{
    m_host = host;
}

/**
 * @brief       异步执行一段远程 shell 脚本
 *
 * @param[in]   {script} POSIX sh 脚本内容（多行即可，不加引号处理）
 * @param[in]   {timeout_ms} 超时毫秒数，超时后强制 kill 并回报失败
 * @return      true=任务已启动；false=当前正忙或参数缺失
 * @details     脚本不拼进命令行，而是写入子进程 stdin 后关闭写端，由远端 `sh` 读取执行。
 *              这样脚本里的 $ / " / ; 全部原样保留，不受 Windows 命令行转义影响。
 * @doxygen_sig_fp e5dd07c5e1a6abdb
 */
bool SshRunner::run_script(const QString &script, int timeout_ms)
{
    if (check_busy())
        return false;
    if (m_host.isEmpty())
        return false;

    m_task_kind    = TaskScript;
    m_aborting     = false;
    m_output.clear();
    m_script_bytes = script.toUtf8();

    m_timeout_timer->start(timeout_ms);

    QStringList args = build_common_args();
    args << m_host << QStringLiteral("sh");
    m_process->start(m_ssh_path, args);
    return true;
}

/**
 * @brief       异步上传本地文件到远端路径
 *
 * @param[in]   {local_path} 本机文件
 * @param[in]   {remote_path} 远端绝对路径（调用方保证不含空格与特殊字符）
 * @return      true=任务已启动；false=忙碌、文件不可读或参数缺失
 * @details     用 `ssh host cat > remote` 走 stdin 传输，省掉 scp 对路径/引号的处理，
 *              并可按写入字节数提供精确进度（scp 无法在 QProcess 里取进度）。
 * @doxygen_sig_fp 73b7bbb33135b09b
 */
bool SshRunner::upload_file(const QString &local_path, const QString &remote_path)
{
    if (check_busy())
        return false;
    if (m_host.isEmpty() || remote_path.isEmpty())
        return false;

    QFileInfo info(local_path);
    if (!info.exists() || info.size() <= 0)
        return false;

    m_upload_file = new QFile(local_path);
    if (!m_upload_file->open(QIODevice::ReadOnly))
    {
        delete m_upload_file;
        m_upload_file = nullptr;
        return false;
    }

    m_task_kind    = TaskUpload;
    m_aborting     = false;
    m_output.clear();
    m_upload_total = info.size();
    m_upload_sent  = 0;

    QStringList args = build_common_args();
    args << m_host << (QStringLiteral("cat > ") + remote_path);
    m_process->start(m_ssh_path, args);
    return true;
}

/**
 * @brief       终止当前任务
 *
 * @details     只做 kill，真正的 finished 回报由 on_process_finished 统一发出，
 *              保证上层状态机只走一条「结束」通路。
 * @return      none
 * @doxygen_sig_fp 6d0e5df9ca778b71
 */
void SshRunner::abort()
{
    if (!check_busy())
        return;

    m_aborting = true;
    m_timeout_timer->stop();
    if (m_process->state() != QProcess::NotRunning)
        m_process->kill();
}

/**
 * @brief       是否有任务在跑
 *
 * @return      true=忙碌
 * @doxygen_sig_fp 357cf641e62db0ff
 */
bool SshRunner::check_busy() const
{
    return m_task_kind != TaskNone;
}

/**
 * @brief       组装 ssh 公共参数
 *
 * @return      参数列表（不含主机与远程命令）
 * @details     全部使用非交互参数：BatchMode 禁掉口令询问（避免窗口卡死在无输入的等待上），
 *              accept-new 首次连接自动接受指纹，ConnectTimeout 限制握手时间。
 * @doxygen_sig_fp 9c97d65867bc9d0d
 */
QStringList SshRunner::build_common_args() const
{
    return QStringList()
           << QStringLiteral("-T")
           << QStringLiteral("-o") << QStringLiteral("BatchMode=yes")
           << QStringLiteral("-o") << QStringLiteral("StrictHostKeyChecking=accept-new")
           << QStringLiteral("-o") << QStringLiteral("ConnectTimeout=10")
           << QStringLiteral("-o") << QStringLiteral("ServerAliveInterval=15")
           << QStringLiteral("-o") << QStringLiteral("ServerAliveCountMax=4");
}

/**
 * @brief       子进程就绪后投喂数据
 *
 * @details     脚本任务一次性写完并关闭写端；上传任务开始喂第一块。
 * @return      none
 * @doxygen_sig_fp ecf5bf7676e15c25
 */
void SshRunner::on_process_started()
{
    if (m_task_kind == TaskScript)
    {
        m_process->write(m_script_bytes);
        m_process->closeWriteChannel();
        m_script_bytes.clear();
    }
    else if (m_task_kind == TaskUpload)
    {
        write_next_chunk();
    }
}

/**
 * @brief       读取子进程输出
 *
 * @details     输出可能很长（安装脚本会刷进度点），超过上限时只保留尾部，
 *              因为调用方关心的 key=value 结果总在末尾。
 * @return      none
 * @doxygen_sig_fp 464a4205e651f6e2
 */
void SshRunner::on_ready_read()
{
    m_output += m_process->readAll();
    if (m_output.size() > kMaxOutputBytes)
        m_output = QByteArrayLiteral("...(输出过长，已截断)\n") + m_output.right(kMaxOutputBytes / 2);
}

/**
 * @brief       子进程结束：按任务类型回报结果
 *
 * @param[in]   {exit_code} 退出码
 * @param[in]   {status} 退出状态（正常/崩溃）
 * @details     上传任务额外要求「已发送字节数等于文件大小」，否则视为半截文件。
 * @return      none
 * @doxygen_sig_fp d4233ab3f2ca6270
 */
void SshRunner::on_process_finished(int exit_code, QProcess::ExitStatus status)
{
    const TaskKind kind = m_task_kind;
    if (kind == TaskNone)
        return;

    // 关闭前把残留输出读干净，避免丢掉最后几行关键结果
    m_output += m_process->readAll();

    if (kind == TaskScript)
    {
        m_timeout_timer->stop();
        const bool ok = (status == QProcess::NormalExit) && (exit_code == 0);
        finish_script(ok, exit_code, QString::fromUtf8(m_output));
    }
    else
    {
        const bool complete = (m_upload_sent >= m_upload_total);
        const bool ok = (status == QProcess::NormalExit) && (exit_code == 0) && complete;
        QString error_text;
        if (!ok)
        {
            error_text = complete
                ? QString::fromUtf8(m_output).trimmed()
                : QStringLiteral("传输中断：已发送 %1 / %2 字节").arg(m_upload_sent).arg(m_upload_total);
        }
        finish_upload(ok, error_text);
    }
}

/**
 * @brief       子进程报错
 *
 * @param[in]   {error} 错误类型
 * @details     只有 FailedToStart 不会再有 finished 信号，必须在这里直接回报；
 *              其余错误（Crashed 等）交给 finished 统一处理，避免重复结束。
 * @return      none
 * @doxygen_sig_fp 40631837ce9f465b
 */
void SshRunner::on_process_error(QProcess::ProcessError error)
{
    if (error != QProcess::FailedToStart)
        return;

    const QString text = QStringLiteral("无法启动 %1：%2")
                         .arg(m_ssh_path, m_process->errorString());
    if (m_task_kind == TaskScript)
        finish_script(false, -1, text);
    else if (m_task_kind == TaskUpload)
        finish_upload(false, text);
}

/**
 * @brief       脚本超时处理
 *
 * @details     常见于 ssh 握手卡住或远端命令等待输入；直接 kill 并给出可读原因。
 * @return      none
 * @doxygen_sig_fp cbac3185483297f6
 */
void SshRunner::on_timeout()
{
    if (m_task_kind != TaskScript)
        return;

    m_aborting = true;
    if (m_process->state() != QProcess::NotRunning)
        m_process->kill();

    finish_script(false, -1, QStringLiteral("远程命令执行超时，已终止"));
}

/**
 * @brief       上传过程中继续喂数据
 *
 * @param[in]   {written} 本次已写入 stdin 的字节数（未使用，仅作触发）
 * @details     仅在还有剩余数据时继续，避免无意义的循环。
 * @return      none
 * @doxygen_sig_fp 6109344b7a6f8428
 */
void SshRunner::on_upload_bytes_written(qint64 written)
{
    Q_UNUSED(written)
    if (m_task_kind == TaskUpload && m_upload_sent < m_upload_total)
        write_next_chunk();
}

/**
 * @brief       从本地文件读一块数据写入 ssh 的 stdin
 *
 * @details     用 bytesToWrite 做背压：未落盘的写缓冲超过高水位就暂停，
 *              等下一次 bytesWritten 回调再继续，从而把内存占用控制在常量级。
 * @return      none
 * @doxygen_sig_fp a4f7fdd7e953a7c1
 */
void SshRunner::write_next_chunk()
{
    if (m_upload_file == nullptr || m_task_kind != TaskUpload)
        return;

    while (m_upload_sent < m_upload_total)
    {
        const QByteArray chunk = m_upload_file->read(kUploadChunkBytes);
        if (chunk.isEmpty())
            break;                       // 读失败或提前 EOF，交给 finished 判定

        m_process->write(chunk);
        m_upload_sent += chunk.size();
        emit upload_progress_changed(m_upload_sent, m_upload_total);

        if (m_process->bytesToWrite() > kUploadHighWater)
            return;                      // 达到高水位，等 bytesWritten 再继续
    }

    if (m_upload_sent >= m_upload_total)
        m_process->closeWriteChannel();  // 数据发完，主动发送 EOF 让远端 cat 收尾
}

/**
 * @brief       收尾脚本任务并上报
 *
 * @param[in]   {ok} 是否成功
 * @param[in]   {exit_code} 退出码
 * @param[in]   {output} 输出文本
 * @return      none
 * @doxygen_sig_fp 51f9042f8ddf1a6a
 */
void SshRunner::finish_script(bool ok, int exit_code, const QString &output)
{
    release_process();
    emit script_finished(ok, exit_code, output);
}

/**
 * @brief       收尾上传任务并上报
 *
 * @param[in]   {ok} 是否成功
 * @param[in]   {error_text} 失败原因
 * @return      none
 * @doxygen_sig_fp 8400a44776b66511
 */
void SshRunner::finish_upload(bool ok, const QString &error_text)
{
    release_process();
    emit upload_finished(ok, error_text);
}

/**
 * @brief       清理任务状态
 *
 * @details     置空闲、关闭并释放上传文件句柄；子进程对象保留复用。
 * @return      none
 * @doxygen_sig_fp 39e089edc415db9f
 */
void SshRunner::release_process()
{
    m_task_kind = TaskNone;
    m_timeout_timer->stop();

    if (m_upload_file != nullptr)
    {
        m_upload_file->close();
        delete m_upload_file;
        m_upload_file = nullptr;
    }

    m_upload_total = 0;
    m_upload_sent  = 0;
}
