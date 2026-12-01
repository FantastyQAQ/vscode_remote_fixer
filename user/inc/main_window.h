#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>
#include <QString>

#include "repair_types.h"

class Fixer;
class UpdateNotesDialog;

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPoint;
class QProgressBar;
class QPushButton;

/**
 * @file        main_window.h
 * @brief       主窗口：参数输入、状态展示与操作入口
 * @author      lch (fantasylch@foxmail.com)
 * @version     1.0
 * @date        20261116
 * @note        所有远程动作由 Fixer 异步完成，本类只负责收集参数与呈现结果
 */

/** 主窗口：界面搭建、状态三卡、日志输出与操作入口 */
class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    /** 构造：搭建界面、加载上次输入、连接修复器信号 */
    explicit MainWindow(QWidget *parent = nullptr);
    /** 析构：落盘界面输入 */
    ~MainWindow() override;

private slots:
    /**
     * @brief       重新扫描主机/日志/commit
     *
     */
    void on_refresh_env();                          // 重新扫描主机/日志/commit
    /**
     * @brief       只检测 commit
     *
     */
    void on_detect();                               // 只检测 commit
    /**
     * @brief       只检查远程状态
     *
     */
    void on_probe();                                // 只检查远程状态
    /**
     * @brief       一键修复
     *
     */
    void on_repair();                               // 一键修复
    /**
     * @brief       中止当前流程
     *
     */
    void on_stop();                                 // 中止当前流程
    /**
     * @brief       打开本机缓存目录
     *
     */
    void on_open_cache();                           // 打开本机缓存目录
    /**
     * @brief       弹出「关于」对话框
     *
     */
    void on_about();                                // 弹出「关于」对话框
    /**
     * @brief       打开「更新说明」窗口
     *
     */
    void on_update_notes();                         // 打开「更新说明」窗口
    /**
     * @brief       打开「在线更新」窗口
     *
     */
    void on_online_update();                        // 打开「在线更新」窗口
    /**
     * @brief       退出程序
     *
     */
    void on_exit();                                 // 退出程序
    /**
     * @brief       追加一条日志
     *
     */
    void on_log(const QString &text, LogLevel level);       // 追加一条日志
    /**
     * @brief       日志窗口右键菜单
     *
     * @param[in]   {pos} 菜单弹出位置（相对日志控件）
     */
    void on_log_context_menu(const QPoint &pos);            // 日志窗口右键菜单
    /**
     * @brief       阶段变化
     *
     */
    void on_stage(FixStage stage, const QString &text);     // 阶段变化
    /**
     * @brief       进度变化
     *
     */
    void on_progress(int percent);                          // 进度变化
    /**
     * @brief       远程状态刷新
     *
     */
    void on_state(const RemoteState &state);                // 远程状态刷新
    /**
     * @brief       流程结束
     *
     */
    void on_finished(bool ok, const QString &summary);      // 流程结束

private:
    /**
     * @brief       搭建界面
     *
     */
    void setup_ui();          // 搭建界面
    /**
     * @brief       读取上次的输入
     *
     */
    void load_settings();     // 读取上次的输入
    /**
     * @brief       保存本次输入
     *
     */
    void save_settings();     // 保存本次输入
    /**
     * @brief       切换按钮可用状态
     *
     */
    void set_busy(bool busy); // 切换按钮可用状态
    /** 实际写日志 */
    void append_log(const QString &text, LogLevel level);
    /** 按状态填充三张卡 */
    void fill_cards(const RemoteState &state);
    /** 更新单张卡片的圆点与文字 */
    void update_card(QLabel *dot, QLabel *value, const QString &text, const QString &color);
    /**
     * @brief       按界面输入构造 Fixer 参数
     *
     */
    Fixer *build_fixer();     // 按界面输入构造 Fixer 参数
    /** 修复流程是否在跑（在线更新据此拒绝切换版本） */
    bool check_update_busy() const;

    Fixer *m_fixer = nullptr;

    QComboBox      *m_host_combo = nullptr;
    QLineEdit      *m_commit_edit = nullptr;
    QLineEdit      *m_log_edit = nullptr;
    QCheckBox      *m_server_check = nullptr;
    QPushButton    *m_detect_button = nullptr;
    QPushButton    *m_probe_button = nullptr;
    QPushButton    *m_repair_button = nullptr;
    QPushButton    *m_stop_button = nullptr;
    QLabel         *m_stage_label = nullptr;
    QProgressBar   *m_progress = nullptr;
    QPlainTextEdit *m_log_view = nullptr;

    QLabel *m_commit_dot = nullptr;
    QLabel *m_commit_value = nullptr;
    QLabel *m_cli_dot = nullptr;
    QLabel *m_cli_value = nullptr;
    QLabel *m_server_dot = nullptr;
    QLabel *m_server_value = nullptr;
    QLabel *m_footer_label = nullptr;

    UpdateNotesDialog *m_update_notes_wnd = nullptr; // 更新说明窗口（非模态，重复打开前置）

    QString m_work_dir;       // 本机缓存目录
    QString m_ssh_path;       // 当前使用的 ssh.exe
    QString m_latest_log;     // 最近一次命中的 Remote-SSH 日志
};

#endif // MAINWINDOW_H
