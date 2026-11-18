#ifndef DOWNLOADER_H
#define DOWNLOADER_H

#include <QObject>
#include <QString>
#include <QUrl>

class QFile;
class QNetworkAccessManager;
class QNetworkReply;
class QTimer;

/**
 * @file        downloader.h
 * @brief       HTTP(S) 大文件下载器（断点续传、无进展超时、进度回报）
 * @author      lch (fantasylch@foxmail.com)
 * @version     1.0
 * @date        20261116
 * @note        下载先写 <目标>.part，完成后再改名，失败时保留残片供下次续传
 */

/** 支持断点续传的文件下载器 */
class Downloader : public QObject
{
    Q_OBJECT

public:
    explicit Downloader(QObject *parent = nullptr);
    /** 析构：确保网络请求与文件句柄被释放 */
    ~Downloader() override;

    /** 开始下载；若目标 .part 已存在则从断点续传 */
    void start(const QUrl &url, const QString &dest_path);
    /** 取消下载（保留 .part 以便续传） */
    void abort();
    /** 是否有下载在进行 */
    bool check_busy() const;

    /** 字节数转人类可读文本，界面复用 */
    static QString format_size(qint64 bytes);

signals:
    /** 进度：received 已下载字节（含续传前已有部分），total 总字节（未知时为 -1） */
    void progress_changed(qint64 received, qint64 total);
    /** 结束：ok=true 表示文件已落盘完整 */
    void finished(bool ok, const QString &error_text, qint64 bytes);

private slots:
    /**
     * @brief       收数据写盘
     *
     */
    void on_ready_read();                                  // 收数据写盘
    /**
     * @brief       收尾判定
     *
     */
    void on_reply_finished();                              // 收尾判定
    /** 由 Content-Length 推算总字节数 */
    void on_download_progress(qint64 received, qint64 total);
    /**
     * @brief       长时间无数据，判定为卡死
     *
     */
    void on_stall_timeout();                               // 长时间无数据，判定为卡死

private:
    /** 结束本次会话 */
    void close_session(bool ok, const QString &error_text);

    QNetworkAccessManager *m_manager = nullptr;   // 网络管理器
    QNetworkReply         *m_reply = nullptr;     // 当前请求
    QTimer                *m_stall_timer = nullptr; // 无进展超时
    QFile                 *m_file = nullptr;      // 正在写入的 .part 文件
    QString                m_dest_path;           // 最终文件路径
    QString                m_part_path;           // 临时文件路径（.part）
    qint64                 m_received = 0;        // 已写入字节
    qint64                 m_total = -1;          // 服务端声明总字节（-1 未知）
    qint64                 m_resume_from = 0;     // 本次续传起点
    bool                   m_aborted = false;     // 主动取消标记
    bool                   m_done = false;        // 已上报过结果，防止重复
};

#endif // DOWNLOADER_H
