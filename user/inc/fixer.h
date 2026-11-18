#ifndef FIXER_H
#define FIXER_H

#include <QObject>
#include <QString>
#include <QStringList>

#include "repair_types.h"

class Downloader;
class SshRunner;

/**
 * @file        fixer.h
 * @brief       一键修复流程状态机：检测 commit → 远程体检 → 下载 → 上传 → 安装 → 复核
 * @author      lch (fantasylch@foxmail.com)
 * @version     1.0
 * @date        20261116
 * @note        所有远程动作异步串行执行，任一环节失败即终止并回报原因；
 *              本类不直接操作界面，只通过信号驱动 MainWindow
 */

/** 修复流程编排器 */
class Fixer : public QObject
{
    Q_OBJECT

public:
    /** 一次修复所需的参数 */
    struct Options
    {
        QString ssh_path;              // ssh.exe 路径
        QString host;                  // 目标主机
        QString commit;                // 目标 commit；留空表示从 VS Code 日志自动检测
        QString work_dir;              // 本机缓存目录（放下载好的 tar.gz）
        bool    fetch_server = true;   // 远程缺 server 时是否连 228 MB 的包一起补
    };

    /** 构造：创建 SSH 执行器与下载器并连接信号 */
    explicit Fixer(QObject *parent = nullptr);
    /** 析构：中止仍在进行的子任务 */
    ~Fixer() override;

    /** 设置本次运行参数 */
    void    set_options(const Options &options);
    /** 取当前参数 */
    Options get_options() const;

    /**
     * @brief       仅检测：从日志解析 commit
     *
     */
    void detect_commit();   // 仅检测：从日志解析 commit
    /**
     * @brief       仅体检：SSH 查远程 CLI / server 是否存在
     *
     */
    void probe_remote();    // 仅体检：SSH 查远程 CLI / server 是否存在
    /**
     * @brief       一键修复（内部先自动检测与体检）
     *
     */
    void start_repair();    // 一键修复（内部先自动检测与体检）
    /**
     * @brief       中止当前流程
     *
     */
    void abort();           // 中止当前流程
    /**
     * @brief       是否有流程正在执行
     *
     */
    bool check_busy() const;

signals:
    /** 日志输出（带等级） */
    void log_message(const QString &text, LogLevel level);
    /** 阶段切换：stage 当前阶段，text 展示文字 */
    void stage_changed(FixStage stage, const QString &text);
    /** 进度更新（percent 百分比） */
    void progress_changed(int percent);
    /** 远程状态刷新（三张卡的数据源） */
    void state_changed(const RemoteState &state);
    /** 流程结束：ok 是否成功，summary 汇总文字 */
    void finished(bool ok, const QString &summary);

private slots:
    /** 远程脚本结束：按当前步骤推进状态机 */
    void on_script_finished(bool ok, int exit_code, const QString &output);
    /** 上传结束：记录进度并继续 */
    void on_upload_finished(bool ok, const QString &error_text);
    /** 上传进度回调 */
    void on_upload_progress(qint64 sent, qint64 total);
    /** 下载进度回调 */
    void on_download_progress(qint64 received, qint64 total);
    /** 下载结束：校验并推进 */
    void on_download_finished(bool ok, const QString &error_text, qint64 bytes);

private:
    /** 流程步骤，决定 on_script_finished 等回调该往哪走 */
    enum Step
    {
        StepNone,
        StepDetect,        // 解析日志
        StepProbe,         // 远程体检
        StepDownloadCli,   // 下载 CLI 包
        StepDownloadServer,// 下载 server 包
        StepUploadCli,     // 上传 CLI 包
        StepUploadServer,  // 上传 server 包
        StepInstall,       // 远程解包落位
        StepVerify         // 远程复核版本
    };

    /**
     * @brief       true=已确定 commit
     *
     */
    bool step_detect();                // true=已确定 commit
    /** 第二步：SSH 体检，判断远程缺哪一半 */
    void step_probe();
    /** 第三步：下载 CLI 包（约 13 MB） */
    void step_download_cli();
    /** 第四步：下载 server 包（约 228 MB，可关闭） */
    void step_download_server();
    /** 第五步：按需上传安装包 */
    void step_upload_next();
    /** 第六步：远程解包、落位、赋权 */
    void step_install();
    /** 第七步：复核远程版本 */
    void step_verify();
    /** 收尾：全部成功后回报 */
    void step_finish_ok();

    /**
     * @brief       终止并回报失败
     *
     */
    void fail(const QString &reason);              // 终止并回报失败
    /** 切换阶段并广播 */
    void set_stage(FixStage stage, const QString &text);
    /** 输出一条日志 */
    void emit_log(const QString &text, LogLevel level);
    /** 更新进度 */
    void emit_progress(int percent);

    /** 生成体检脚本 */
    QString build_probe_script() const;
    /** 生成安装脚本 */
    QString build_install_script() const;
    /** 生成复核脚本 */
    QString build_verify_script() const;
    /** 本机缓存文件路径 */
    QString get_cache_path(const QString &name) const;
    /** 远程 CLI 包暂存路径 */
    QString get_remote_tmp_cli() const;
    /** 远程 server 包暂存路径 */
    QString get_remote_tmp_server() const;
    /** 确保本机缓存目录存在 */
    bool    ensure_work_dir();

    /** 从 key=value 输出里取某个键的值 */
    static QString parse_kv(const QString &output, const QString &key);

    Options      m_options;                 // 本次参数
    RemoteState  m_state;                   // 远程状态
    SshRunner   *m_ssh = nullptr;           // SSH 执行器
    Downloader  *m_downloader = nullptr;    // 下载器
    Step         m_step = StepNone;         // 当前步骤
    bool         m_need_cli = false;        // 远程缺 CLI
    bool         m_need_server = false;     // 远程缺 server
    bool         m_uploaded_cli = false;    // CLI 包已上传
    bool         m_uploaded_server = false; // server 包已上传
    bool         m_repair_mode = false;     // true=一键修复，false=只检测/体检
    bool         m_aborting = false;        // 用户中止标记
    int          m_upload_percent_base = 0; // 上传阶段的进度基点
};

#endif // FIXER_H
