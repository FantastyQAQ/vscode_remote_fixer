/**
 * @file        downloader.cpp
 * @brief       HTTP(S) 大文件下载器实现（断点续传、无进展超时、进度回报）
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
#include "downloader.h"

#include <QFile>
#include <QFileInfo>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QTimer>

namespace
{
// 连续这么久收不到任何字节就判定链路卡死（VS Code 服务端下载曾在 53 MB 处静默停住）
const int kStallTimeoutMs = 60000;
} // namespace

/**
 * @brief       构造：创建网络管理器与卡死检测定时器
 *
 * @param[in]   {parent} 父对象
 * @doxygen_sig_fp 74b1c01a8476863f
 */
Downloader::Downloader(QObject *parent)
    : QObject(parent)
    , m_manager(new QNetworkAccessManager(this))
    , m_stall_timer(new QTimer(this))
{
    m_stall_timer->setSingleShot(true);
    m_stall_timer->setInterval(kStallTimeoutMs);
    connect(m_stall_timer, &QTimer::timeout, this, &Downloader::on_stall_timeout);
}

/**
 * @brief       析构：确保网络请求与文件句柄被释放
 * @doxygen_sig_fp 77301e4d56290afe
 */
Downloader::~Downloader()
{
    if (m_reply != nullptr)
    {
        m_reply->disconnect(this);
        m_reply->abort();
        m_reply->deleteLater();
        m_reply = nullptr;
    }
    if (m_file != nullptr)
    {
        m_file->close();
        delete m_file;
        m_file = nullptr;
    }
}

/**
 * @brief       开始下载（自动续传）
 *
 * @param[in]   {url} 下载地址（允许 302 跳转）
 * @param[in]   {dest_path} 最终落盘路径
 * @details     目标同目录下的 <文件>.part 会被视为未完成残片，用 Range 从末尾续传；
 *              服务端若忽略 Range 返回 200，则清空残片从头下载。
 * @return      none
 * @doxygen_sig_fp 0f0b5638793d16b9
 */
void Downloader::start(const QUrl &url, const QString &dest_path)
{
    if (check_busy() || dest_path.isEmpty())
        return;

    m_dest_path   = dest_path;
    m_part_path   = dest_path + QStringLiteral(".part");
    m_received    = 0;
    m_total       = -1;
    m_resume_from = 0;
    m_aborted     = false;
    m_done        = false;

    // 已有残片则续传
    const QFileInfo part_info(m_part_path);
    if (part_info.exists() && part_info.size() > 0)
        m_resume_from = part_info.size();

    QNetworkRequest request(url);
    // 微软 CDN 一定会 302 跳到 vscode.download.prss.microsoft.com，必须跟随
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setHeader(QNetworkRequest::UserAgentHeader,
                      QStringLiteral("vscode-remote-fixer/1.0"));
    if (m_resume_from > 0)
    {
        request.setRawHeader("Range",
                             QStringLiteral("bytes=%1-").arg(m_resume_from).toUtf8());
    }

    m_reply = m_manager->get(request);
    connect(m_reply, &QNetworkReply::readyRead, this, &Downloader::on_ready_read);
    connect(m_reply, &QNetworkReply::finished, this, &Downloader::on_reply_finished);
    connect(m_reply, &QNetworkReply::downloadProgress, this, &Downloader::on_download_progress);

    m_stall_timer->start();
}

/**
 * @brief       取消下载
 *
 * @details     保留 .part 残片，下次 start 时自动续传。
 * @return      none
 * @doxygen_sig_fp 7d05fb5b2695c277
 */
void Downloader::abort()
{
    if (!check_busy())
        return;

    m_aborted = true;
    m_stall_timer->stop();
    if (m_reply != nullptr)
        m_reply->abort();
}

/**
 * @brief       是否有下载在进行
 *
 * @return      true=进行中
 * @doxygen_sig_fp c42c47e1d4c7d151
 */
bool Downloader::check_busy() const
{
    return m_reply != nullptr;
}

/**
 * @brief       接收数据并写盘
 *
 * @details     首块数据到达时按 HTTP 状态码决定「追加」还是「重写」：
 *              206 表示服务端接受了 Range，可以接在残片后面；
 *              200 表示服务端给了完整文件，必须截断重来，否则会拼出损坏的包。
 * @return      none
 * @doxygen_sig_fp 052491cb0500f86a
 */
void Downloader::on_ready_read()
{
    if (m_reply == nullptr)
        return;

    const QByteArray chunk = m_reply->readAll();
    if (chunk.isEmpty())
        return;

    if (m_file == nullptr)
    {
        const int status = m_reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const bool append = (status == 206) && (m_resume_from > 0);

        m_file = new QFile(m_part_path);
        const QIODevice::OpenMode mode = append
            ? (QIODevice::WriteOnly | QIODevice::Append)
            : (QIODevice::WriteOnly | QIODevice::Truncate);
        if (!m_file->open(mode))
        {
            const QString err = QStringLiteral("无法写入临时文件：%1").arg(m_file->errorString());
            close_session(false, err);
            return;
        }

        // 服务端不支持续传时，已下载计数必须归零，进度条才不会跳变
        m_received = append ? m_resume_from : 0;
    }

    if (m_file->write(chunk) != chunk.size())
    {
        const QString err = QStringLiteral("写入磁盘失败（剩余空间不足？）：%1")
                                .arg(m_file->errorString());
        close_session(false, err);
        return;
    }

    m_received += chunk.size();
    m_stall_timer->start();          // 有数据流动，重置卡死计时
    emit progress_changed(m_received, m_total);
}

/**
 * @brief       由 Content-Length 推算总字节数
 *
 * @param[in]   {received} 本次会话已接收字节
 * @param[in]   {total} 本次会话声明的总字节（剩余量或总量，视状态码而定）
 * @details     续传时服务端给的 Content-Length 是「剩余量」，需要加上续传起点。
 * @return      none
 * @doxygen_sig_fp fa1ad26de2b8d619
 */
void Downloader::on_download_progress(qint64 received, qint64 total)
{
    Q_UNUSED(received)

    if (total <= 0)
        return;

    const int status = m_reply != nullptr
        ? m_reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt()
        : 0;
    m_total = (status == 206 && m_resume_from > 0) ? (m_resume_from + total) : total;
}

/**
 * @brief       请求结束：校验完整性并落位
 *
 * @details     只有「无错误 + 已收字节数等于声明总字节」才改名成正式文件；
 *              否则保留 .part，界面提示重试即可续传。
 * @return      none
 * @doxygen_sig_fp 1ae96eec1d0f4d47
 */
void Downloader::on_reply_finished()
{
    if (m_reply == nullptr || m_done)
        return;

    m_stall_timer->stop();

    const QString url_text = m_reply->url().toString();
    if (m_aborted)
    {
        close_session(false, QStringLiteral("已取消下载，已保留 %1 供续传")
                                 .arg(format_size(QFileInfo(m_part_path).size())));
        return;
    }

    if (m_reply->error() != QNetworkReply::NoError)
    {
        const QString err = QStringLiteral("下载失败：%1（%2）")
                                .arg(m_reply->errorString(), url_text);
        close_session(false, err);
        return;
    }

    if (m_total > 0 && m_received < m_total)
    {
        const QString err = QStringLiteral("下载不完整：%1 / %2")
                                .arg(format_size(m_received), format_size(m_total));
        close_session(false, err);
        return;
    }

    // 关闭并落位
    m_file->close();
    delete m_file;
    m_file = nullptr;

    QFile::remove(m_dest_path);
    if (!QFile::rename(m_part_path, m_dest_path))
    {
        close_session(false, QStringLiteral("重命名临时文件失败：%1").arg(m_dest_path));
        return;
    }

    const qint64 bytes = QFileInfo(m_dest_path).size();
    close_session(true, QString());
    emit finished(true, QString(), bytes);
}

/**
 * @brief       长时间无数据：判定链路卡死并中止
 *
 * @details     保留残片，上层可直接重试续传；提示语指出「可续传」避免用户以为白下了。
 * @return      none
 * @doxygen_sig_fp b6d7d45cbb4613a3
 */
void Downloader::on_stall_timeout()
{
    if (m_reply == nullptr)
        return;

    const QString err = QStringLiteral("超过 %1 秒没有收到数据，已中止（可重试续传）")
                            .arg(kStallTimeoutMs / 1000);

    // 先置 m_done，避免 abort() 同步触发 on_reply_finished 时重复上报结果
    m_done = true;
    m_reply->abort();
    close_session(false, err);
    emit finished(false, err, m_received);
}

/**
 * @brief       结束本次会话
 *
 * @param[in]   {ok} 是否成功（成功时由调用方另行 emit finished）
 * @param[in]   {error_text} 失败原因
 * @details     统一清理 reply / 文件句柄；失败时补发 finished，避免上层状态机卡住。
 * @return      none
 * @doxygen_sig_fp 816f38dbfa9c7f09
 */
void Downloader::close_session(bool ok, const QString &error_text)
{
    m_stall_timer->stop();

    if (m_file != nullptr)
    {
        m_file->close();
        delete m_file;
        m_file = nullptr;
    }

    if (m_reply != nullptr)
    {
        m_reply->disconnect(this);
        m_reply->deleteLater();
        m_reply = nullptr;
    }

    const qint64 bytes = m_received;
    if (!ok && !m_done)
    {
        m_done = true;
        emit finished(false, error_text, bytes);
    }
}

/**
 * @brief       字节数格式化为人类可读文本
 *
 * @param[in]   {bytes} 字节数
 * @return      形如 "13.0 MB" / "228.5 MB" 的字符串
 * @doxygen_sig_fp b1e13addf812cc1f
 */
QString Downloader::format_size(qint64 bytes)
{
    const double kb = 1024.0;
    if (bytes < kb)
        return QStringLiteral("%1 B").arg(bytes);
    if (bytes < kb * kb)
        return QStringLiteral("%1 KB").arg(bytes / kb, 0, 'f', 1);
    if (bytes < kb * kb * kb)
        return QStringLiteral("%1 MB").arg(bytes / (kb * kb), 0, 'f', 1);
    return QStringLiteral("%1 GB").arg(bytes / (kb * kb * kb), 0, 'f', 2);
}
