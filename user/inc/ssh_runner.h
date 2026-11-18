#ifndef SSHRUNNER_H
#define SSHRUNNER_H

#include <QByteArray>
#include <QObject>
#include <QProcess>
#include <QString>
#include <QStringList>

class QFile;
class QTimer;

/**
 * @file        ssh_runner.h
 * @brief       SSH 命令执行与文件上传的异步封装
 * @author      lch (fantasylch@foxmail.com)
 * @version     1.0
 * @date        20261116
 * @note        脚本通过 stdin 喂给远程 sh（与 VS Code 自身做法一致），
 *              彻底绕开 Windows 命令行对引号/分号的转义问题
 */

/** 通过本机 ssh.exe 执行远程脚本（stdin 传脚本）与大文件上传（stdin 传数据） */
class SshRunner : public QObject
{
    Q_OBJECT

public:
    /** 构造：创建子进程与超时定时器并完成信号连接 */
    explicit SshRunner(QObject *parent = nullptr);
    /** 析构：确保子进程被终止，避免关窗后残留 ssh 进程 */
    ~SshRunner() override;

    /**
     * @brief       设置 ssh.exe 路径
     *
     */
    void set_ssh_path(const QString &path);   // 设置 ssh.exe 路径
    /**
     * @brief       设置目标主机（ssh config 别名或 IP）
     *
     */
    void set_host(const QString &host);       // 设置目标主机（ssh config 别名或 IP）

    /**
     * @brief       异步执行脚本
     *
     */
    bool run_script(const QString &script, int timeout_ms);            // 异步执行脚本
    /**
     * @brief       异步上传
     *
     */
    bool upload_file(const QString &local_path, const QString &remote_path); // 异步上传

    /**
     * @brief       终止当前任务（不触发 finished 之外的额外信号）
     *
     */
    void abort();                             // 终止当前任务（不触发 finished 之外的额外信号）
    /**
     * @brief       是否有任务在跑
     *
     */
    bool check_busy() const;                        // 是否有任务在跑

signals:
    /** 脚本执行结束：ok=退出码为 0，output 为 stdout+stderr 合并内容 */
    void script_finished(bool ok, int exit_code, const QString &output);
    /** 上传进度（sent 已发送字节，total 文件总字节） */
    void upload_progress_changed(qint64 sent, qint64 total);
    /** 上传结束：ok=false 时 error_text 说明原因 */
    void upload_finished(bool ok, const QString &error_text);

private slots:
    /**
     * @brief       进程就绪：喂脚本/首块数据
     *
     */
    void on_process_started();                                  // 进程就绪：喂脚本/首块数据
    /** 子进程结束：按任务类型回报结果 */
    void on_process_finished(int exit_code, QProcess::ExitStatus status);
    /** 子进程报错 */
    void on_process_error(QProcess::ProcessError error);
    /**
     * @brief       脚本超时
     *
     */
    void on_timeout();                                          // 脚本超时
    /**
     * @brief       继续喂下一块
     *
     */
    void on_upload_bytes_written(qint64 written);               // 继续喂下一块
    /**
     * @brief       收集输出
     *
     */
    void on_ready_read();                                       // 收集输出

private:
    /** 当前任务类型：决定 stdin 投喂方式与结束时的回报信号 */
    enum TaskKind
    {
        TaskNone,     // 空闲
        TaskScript,   // 执行脚本（stdin 一次性写完）
        TaskUpload    // 上传文件（stdin 分块续写）
    };

    /**
     * @brief       ssh 公共参数
     *
     */
    QStringList build_common_args() const;   // ssh 公共参数
    /**
     * @brief       上传时写下一块数据
     *
     */
    void     write_next_chunk();             // 上传时写下一块数据
    /**
     * @brief       脚本执行的统一收尾
     *
     */
    void     finish_script(bool ok, int exit_code, const QString &output);
    /**
     * @brief       上传结束的统一收尾
     *
     */
    void     finish_upload(bool ok, const QString &error_text);
    /**
     * @brief       断开信号、清理临时状态
     *
     */
    void     release_process();              // 断开信号、清理临时状态

    QProcess   *m_process = nullptr;         // 复用的 ssh 子进程
    QTimer     *m_timeout_timer = nullptr;   // 脚本超时定时器
    QFile      *m_upload_file = nullptr;     // 正在上传的本地文件
    QString     m_ssh_path;                  // ssh.exe 路径
    QString     m_host;                      // 目标主机
    QByteArray  m_output;                    // 脚本输出缓冲
    QByteArray  m_script_bytes;              // 待写入 stdin 的脚本内容
    qint64      m_upload_total = 0;          // 上传文件总字节
    qint64      m_upload_sent = 0;           // 已写入 stdin 的字节数
    TaskKind    m_task_kind = TaskNone;      // 当前任务类型
    bool        m_aborting = false;          // 主动中止标记（区分超时/取消与远端失败）
};

#endif // SSHRUNNER_H
