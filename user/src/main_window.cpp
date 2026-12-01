/**
 * @file        main_window.cpp
 * @brief       主窗口实现：界面搭建、暗色主题、操作入口与状态呈现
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
#include "main_window.h"

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFontDatabase>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QSettings>
#include <QUrl>
#include <QVBoxLayout>

#include "app_info.h"
#include "about_dialog.h"
#include "fixer.h"
#include "online_update_dialog.h"
#include "theme.h"
#include "update_notes_dialog.h"
#include "vscode_env.h"

namespace
{
// 状态卡标题
const char *kCardCommitTitle = "目标 commit";
const char *kCardCliTitle    = "远程 CLI";
const char *kCardServerTitle = "远程 server";
} // namespace

/**
 * @brief       构造：搭建界面、加载上次输入、连接修复器信号
 *
 * @param[in]   {parent} 父窗口
 * @doxygen_sig_fp 755a2b28c15df9d3
 */
MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , m_fixer(new Fixer(this))
{
    m_work_dir = QDir::temp().absolutePath() + QStringLiteral("/vscode_remote_fixer");

    setup_ui();
    load_settings();
    on_refresh_env();

    // 修复器 → 界面：全部走信号，保证异步时界面不被阻塞
    connect(m_fixer, &Fixer::log_message, this, &MainWindow::on_log);
    connect(m_fixer, &Fixer::stage_changed, this, &MainWindow::on_stage);
    connect(m_fixer, &Fixer::progress_changed, this, &MainWindow::on_progress);
    connect(m_fixer, &Fixer::state_changed, this, &MainWindow::on_state);
    connect(m_fixer, &Fixer::finished, this, &MainWindow::on_finished);

    // APP_FULL_TITLE 含 UTF-8 中文，必须用 fromUtf8 解码（fromLatin1 会导致标题栏乱码）
    setWindowTitle(QString::fromUtf8(APP_FULL_TITLE));
    resize(1500, 800);
    setMinimumSize(1500, 800);
}

/**
 * @brief       析构：落盘界面输入
 * @doxygen_sig_fp a84ef10cd3716d34
 */
MainWindow::~MainWindow()
{
    save_settings();
}

/**
 * @brief       搭建界面
 *
 * @details     自上而下四段：标题区、参数表单、操作按钮与状态卡、进度与日志。
 *              配色与字体不在本函数设置，统一见 theme.cpp 的应用级样式表。
 * @return      none
 * @doxygen_sig_fp 86fc58ce8be6edb3
 */
void MainWindow::setup_ui()
{
    auto *central = new QWidget(this);
    auto *root    = new QVBoxLayout(central);
    root->setContentsMargins(18, 16, 18, 14);
    root->setSpacing(12);

    // ---- 标题区 ----
    // 应用名由窗口标题栏承担，窗口内只保留一行说明文字，避免同名标题出现两遍
    auto *subtitle = new QLabel(QStringLiteral(
        "连着一直停在「正在下载 VS Code 服务器」？"
        "本工具从日志识别版本，补齐远程缺失的 CLI 与 server。"));
    subtitle->setObjectName(QStringLiteral("appSubtitle"));
    subtitle->setWordWrap(true);
    root->addWidget(subtitle);

    // ---- 参数表单 ----
    auto *form = new QGridLayout();
    form->setHorizontalSpacing(10);
    form->setVerticalSpacing(8);
    form->setColumnStretch(1, 1);

    m_host_combo = new QComboBox();
    m_host_combo->setEditable(true);
    m_host_combo->setMinimumWidth(260);

    m_commit_edit = new QLineEdit();
    m_commit_edit->setPlaceholderText(
        QStringLiteral("留空则自动从最新 Remote-SSH 日志解析（40 位十六进制）"));

    m_log_edit = new QLineEdit();
    m_log_edit->setReadOnly(true);
    m_log_edit->setPlaceholderText(QStringLiteral("未找到 Remote-SSH 日志"));

    auto *refresh_button = new QPushButton(QStringLiteral("重新扫描"));
    refresh_button->setObjectName(QStringLiteral("ghostButton"));
    connect(refresh_button, &QPushButton::clicked, this, &MainWindow::on_refresh_env);

    form->addWidget(new QLabel(QStringLiteral("SSH 主机")), 0, 0);
    form->addWidget(m_host_combo, 0, 1);
    form->addWidget(refresh_button, 0, 2, 1, 1, Qt::AlignRight);

    form->addWidget(new QLabel(QStringLiteral("提交号")), 1, 0);
    form->addWidget(m_commit_edit, 1, 1, 1, 2);

    form->addWidget(new QLabel(QStringLiteral("日志")), 2, 0);
    form->addWidget(m_log_edit, 2, 1, 1, 2);

    root->addLayout(form);

    // ---- 操作按钮 ----
    auto *buttons = new QHBoxLayout();
    buttons->setSpacing(8);

    m_detect_button = new QPushButton(QStringLiteral("检测版本"));
    m_probe_button  = new QPushButton(QStringLiteral("检查远程"));
    m_repair_button = new QPushButton(QStringLiteral("一键修复"));
    m_stop_button   = new QPushButton(QStringLiteral("停止"));

    m_repair_button->setObjectName(QStringLiteral("primaryButton"));
    m_stop_button->setEnabled(false);

    connect(m_detect_button, &QPushButton::clicked, this, &MainWindow::on_detect);
    connect(m_probe_button, &QPushButton::clicked, this, &MainWindow::on_probe);
    connect(m_repair_button, &QPushButton::clicked, this, &MainWindow::on_repair);
    connect(m_stop_button, &QPushButton::clicked, this, &MainWindow::on_stop);

    m_server_check = new QCheckBox(QStringLiteral("缺 server 时一并下载（约 228 MB）"));
    m_server_check->setChecked(true);

    auto *cache_button = new QPushButton(QStringLiteral("打开缓存"));
    cache_button->setObjectName(QStringLiteral("ghostButton"));
    connect(cache_button, &QPushButton::clicked, this, &MainWindow::on_open_cache);

    // 右侧次要窗口操作：关于 / 在线更新 / 更新说明 / 退出，与左侧操作按钮拉开间距
    auto *about_btn = new QPushButton(QStringLiteral("关于"));
    about_btn->setObjectName(QStringLiteral("navAboutButton"));
    connect(about_btn, &QPushButton::clicked, this, &MainWindow::on_about);

    auto *online_update_btn = new QPushButton(QStringLiteral("在线更新"));
    online_update_btn->setObjectName(QStringLiteral("navOnlineUpdateButton"));
    online_update_btn->setCursor(Qt::PointingHandCursor);
    connect(online_update_btn, &QPushButton::clicked, this, &MainWindow::on_online_update);

    auto *update_btn = new QPushButton(QStringLiteral("更新说明"));
    update_btn->setObjectName(QStringLiteral("navUpdateButton"));
    connect(update_btn, &QPushButton::clicked, this, &MainWindow::on_update_notes);

    auto *exit_btn = new QPushButton(QStringLiteral("退出"));
    exit_btn->setObjectName(QStringLiteral("navExitButton"));
    connect(exit_btn, &QPushButton::clicked, this, &MainWindow::on_exit);

    buttons->addWidget(m_detect_button);
    buttons->addWidget(m_probe_button);
    buttons->addWidget(m_repair_button);
    buttons->addWidget(m_stop_button);
    buttons->addSpacing(8);
    buttons->addWidget(m_server_check);
    buttons->addStretch(1);
    buttons->addWidget(cache_button);
    buttons->addWidget(about_btn);
    buttons->addWidget(online_update_btn);
    buttons->addWidget(update_btn);
    buttons->addWidget(exit_btn);

    root->addLayout(buttons);

    // ---- 状态卡 ----
    auto *cards = new QHBoxLayout();
    cards->setSpacing(10);

    // 卡片结构：标题 + 值（值左侧一个着色圆点表示状态）
    auto make_card = [&](const char *card_title, QLabel *&dot, QLabel *&value) -> QWidget *
    {
        auto *card = new QWidget();
        card->setObjectName(QStringLiteral("card"));
        auto *card_layout = new QVBoxLayout(card);
        card_layout->setContentsMargins(14, 10, 14, 12);
        card_layout->setSpacing(6);

        auto *card_label = new QLabel(QString::fromUtf8(card_title));
        card_label->setObjectName(QStringLiteral("cardTitle"));

        auto *value_row = new QHBoxLayout();
        value_row->setSpacing(8);
        dot = new QLabel(QStringLiteral("●"));
        dot->setObjectName(QStringLiteral("cardDot"));
        value = new QLabel(QStringLiteral("未检查"));
        value->setObjectName(QStringLiteral("cardValue"));

        value_row->addWidget(dot);
        value_row->addWidget(value, 1);

        card_layout->addWidget(card_label);
        card_layout->addLayout(value_row);
        return card;
    };

    cards->addWidget(make_card(kCardCommitTitle, m_commit_dot, m_commit_value), 1);
    cards->addWidget(make_card(kCardCliTitle, m_cli_dot, m_cli_value), 1);
    cards->addWidget(make_card(kCardServerTitle, m_server_dot, m_server_value), 1);
    root->addLayout(cards);

    // ---- 进度 ----
    auto *progress_row = new QHBoxLayout();
    progress_row->setSpacing(10);
    m_progress = new QProgressBar();
    m_progress->setRange(0, 100);
    m_progress->setValue(0);
    m_progress->setTextVisible(true);
    m_progress->setFormat(QStringLiteral("%p%"));

    m_stage_label = new QLabel(QStringLiteral("就绪"));
    m_stage_label->setObjectName(QStringLiteral("stageLabel"));
    m_stage_label->setMinimumWidth(260);

    progress_row->addWidget(m_progress, 1);
    progress_row->addWidget(m_stage_label);
    root->addLayout(progress_row);

    // ---- 日志 ----
    m_log_view = new QPlainTextEdit();
    m_log_view->setReadOnly(true);
    m_log_view->setObjectName(QStringLiteral("logView"));
    m_log_view->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    m_log_view->setMaximumBlockCount(4000);
    m_log_view->setPlaceholderText(QStringLiteral("操作日志会显示在这里"));
    // 右键菜单：自建复制/全选/清除输出，Qt 默认菜单不含清除项
    m_log_view->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_log_view, &QPlainTextEdit::customContextMenuRequested,
            this, &MainWindow::on_log_context_menu);
    root->addWidget(m_log_view, 1);

    // ---- 底部信息 ----
    m_footer_label = new QLabel();
    m_footer_label->setObjectName(QStringLiteral("footerLabel"));
    m_footer_label->setWordWrap(true);
    root->addWidget(m_footer_label);

    setCentralWidget(central);
}

/**
 * @brief       读取上次使用的输入
 * @return      none
 * @doxygen_sig_fp 1302fd73883bb048
 */
void MainWindow::load_settings()
{
    QSettings settings(QStringLiteral("OLE"), QStringLiteral("vscode_remote_fixer"));
    const QString host   = settings.value(QStringLiteral("host")).toString();
    const QString commit = settings.value(QStringLiteral("commit")).toString();
    const bool    server = settings.value(QStringLiteral("fetch_server"), true).toBool();

    if (!host.isEmpty())
        m_host_combo->setCurrentText(host);
    m_commit_edit->setText(commit);
    m_server_check->setChecked(server);
}

/**
 * @brief       保存本次输入
 * @return      none
 * @doxygen_sig_fp e207d972b95dd305
 */
void MainWindow::save_settings()
{
    QSettings settings(QStringLiteral("OLE"), QStringLiteral("vscode_remote_fixer"));
    settings.setValue(QStringLiteral("host"), m_host_combo->currentText().trimmed());
    settings.setValue(QStringLiteral("commit"), m_commit_edit->text().trimmed());
    settings.setValue(QStringLiteral("fetch_server"), m_server_check->isChecked());
}

/**
 * @brief       重新扫描本地环境
 *
 * @details     刷新三样东西：SSH 主机候选、最新 Remote-SSH 日志、从日志里解析出的 commit。
 *              已是手填状态的 commit 不会被覆盖，避免打断用户输入。
 * @return      none
 * @doxygen_sig_fp 78ecc2c35fd02f9b
 */
void MainWindow::on_refresh_env()
{
    // 主机：保留当前输入，重新填充候选
    const QString current_host = m_host_combo->currentText().trimmed();
    m_host_combo->clear();
    const QStringList hosts = VscodeEnv::get_ssh_hosts();
    m_host_combo->addItems(hosts);
    if (!current_host.isEmpty())
        m_host_combo->setCurrentText(current_host);
    else if (!hosts.isEmpty())
        m_host_combo->setCurrentIndex(0);

    // 日志：取最新一份，同时把解析出的 commit 填进输入框
    m_latest_log.clear();
    const QStringList roots = VscodeEnv::get_log_roots();
    for (const QString &root : roots)
    {
        m_latest_log = VscodeEnv::find_latest_ssh_log(root);
        if (!m_latest_log.isEmpty())
            break;
    }

    if (m_latest_log.isEmpty())
    {
        m_log_edit->setText(QString());
        append_log(QStringLiteral("未找到 Remote-SSH 日志，请先在 VS Code 里连接一次"), LogLevel::Warn);
    }
    else
    {
        m_log_edit->setText(QDir::toNativeSeparators(m_latest_log));

        VscodeEnv::LogInfo info;
        if (VscodeEnv::read_log_info(m_latest_log, &info))
        {
            if (m_commit_edit->text().trimmed().isEmpty())
                m_commit_edit->setText(info.commit);
            append_log(QStringLiteral("最新日志：VS Code %1 / %2 / commit %3")
                           .arg(info.vscode_version.isEmpty() ? QStringLiteral("?") : info.vscode_version,
                                info.remote_ssh_version.isEmpty() ? QStringLiteral("?")
                                                                  : info.remote_ssh_version,
                                info.commit.left(8)),
                       LogLevel::Info);
        }
    }

    m_ssh_path = VscodeEnv::get_ssh_path_from_settings();
    m_footer_label->setText(QStringLiteral("ssh：%1\n缓存：%2")
                                .arg(QDir::toNativeSeparators(m_ssh_path),
                                     QDir::toNativeSeparators(m_work_dir)));

    // 让状态卡立即反映「已识别到哪个 commit」，避免启动时三卡全是「未检测」
    RemoteState initial;
    initial.commit = m_commit_edit->text().trimmed();
    fill_cards(initial);
}

/**
 * @brief       点击「检测版本」：只解析日志，不发远程命令
 * @return      none
 * @doxygen_sig_fp 384db7978b117549
 */
void MainWindow::on_detect()
{
    build_fixer();
    m_progress->setValue(0);
    set_busy(true);
    m_fixer->detect_commit();
}

/**
 * @brief       点击「检查远程」：SSH 体检，判断缺哪一半
 * @return      none
 * @doxygen_sig_fp 54366f5629c435dd
 */
void MainWindow::on_probe()
{
    build_fixer();
    m_progress->setValue(0);
    set_busy(true);
    m_fixer->probe_remote();
}

/**
 * @brief       点击「一键修复」
 * @return      none
 * @doxygen_sig_fp d10c073bf858d94a
 */
void MainWindow::on_repair()
{
    build_fixer();
    m_progress->setValue(0);
    append_log(QStringLiteral("──────── 开始一键修复 ────────"), LogLevel::Info);
    set_busy(true);
    m_fixer->start_repair();
}

/**
 * @brief       点击「停止」
 * @return      none
 * @doxygen_sig_fp 4580e21835f4d255
 */
void MainWindow::on_stop()
{
    m_fixer->abort();
}

/**
 * @brief       打开本机缓存目录
 * @return      none
 * @doxygen_sig_fp 190336f2adf599e2
 */
void MainWindow::on_open_cache()
{
    QDir().mkpath(m_work_dir);
    QDesktopServices::openUrl(QUrl::fromLocalFile(m_work_dir));
}

/**
 * @brief       弹出「关于」对话框
 *
 * @details     模态对话框，内容取自 app_info.h 宏与 Qt 运行时信息
 * @return      none
 * @doxygen_sig_fp e119773229ac67b1
 */
void MainWindow::on_about()
{
    AboutDialog dlg(this);
    dlg.exec();
}

/**
 * @brief       非模态打开「更新说明」窗口
 *
 * @details     窗口挂在本窗口下并 WA_DeleteOnClose，关闭即销毁；
 *              已打开过则直接前置，避免同一时刻弹出多个相同窗口
 * @return      none
 * @doxygen_sig_fp 5c3241c9b94a7b48
 */
void MainWindow::on_update_notes()
{
    // 已打开则前置已有窗口，避免重复弹出
    if (m_update_notes_wnd != nullptr)
    {
        m_update_notes_wnd->show();
        m_update_notes_wnd->raise();
        m_update_notes_wnd->activateWindow();
        return;
    }

    // 非模态独立窗口：弹出后主窗口仍可正常操作
    m_update_notes_wnd = new UpdateNotesDialog(this);
    m_update_notes_wnd->setAttribute(Qt::WA_DeleteOnClose);
    // 关闭时清空指针，下次点击可重新创建
    connect(m_update_notes_wnd, &QObject::destroyed, this, [this]()
            { m_update_notes_wnd = nullptr; });
    m_update_notes_wnd->show();
    m_update_notes_wnd->raise();
    m_update_notes_wnd->activateWindow();
}

/**
 * @brief       打开「在线更新」窗口
 *
 * @details     模态弹出，窗口内完成检查、下载、校验与启动新版本的全流程。
 *              修复流程进行中不允许切换版本，判定回调为 check_update_busy()。
 * @return      none
 * @doxygen_sig_fp d9a8748ef6d15878
 */
void MainWindow::on_online_update()
{
    // 忙碌判定以回调形式交给对话框，对话框在下载前与启动前各查一次
    OnlineUpdateDialog dlg([this]() { return check_update_busy(); }, this);
    dlg.exec();
}

/**
 * @brief       退出整个程序
 *
 * @details     连同所有已弹出的子窗口一起关闭
 * @return      none
 * @doxygen_sig_fp 6ac6ca72c74e2d7b
 */
void MainWindow::on_exit()
{
    qApp->quit();
}

/**
 * @brief       追加一条日志
 *
 * @param[in]   {text} 内容
 * @param[in]   {level} 级别，决定颜色
 * @details     用 appendHtml 着色，正文做 HTML 转义，避免远程输出里的尖括号破坏排版。
 * @return      none
 * @doxygen_sig_fp bc6173aa15806ab9
 */
void MainWindow::on_log(const QString &text, LogLevel level)
{
    append_log(text, level);
}

/**
 * @brief       实际写日志
 *
 * @param[in]   {text} 内容
 * @param[in]   {level} 级别
 * @return      none
 * @doxygen_sig_fp 6d460b72c8294f65
 */
void MainWindow::append_log(const QString &text, LogLevel level)
{
    // 着色交给主题模块：正文按级别，时间戳固定用 Info 级的次文字色
    const QString color = Theme::get_level_color(level);

    const QString stamp = QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss"));
    const QString body  = text.toHtmlEscaped().replace(QLatin1Char('\n'), QStringLiteral("<br/>"));

    m_log_view->appendHtml(QStringLiteral(
        "<span style=\"color:%1;\">[%2]</span> "
        "<span style=\"color:%3;\">%4</span>")
        .arg(Theme::get_level_color(LogLevel::Info), stamp, color, body));
}

/**
 * @brief       日志窗口右键菜单
 *
 * @param[in]   {pos} 菜单弹出位置（相对日志控件）
 * @details     只读日志框的 Qt 默认菜单不含清除项，这里自建菜单补齐常用操作：
 *              复制（有选中文本才可用）、全选、清除输出。清除只影响当前已打印
 *              内容，之后的日志仍照常追加。
 * @return      none
 * @retval      none
 * @doxygen_sig_fp ea26fb57254b8cdd
 */
void MainWindow::on_log_context_menu(const QPoint &pos)
{
    QMenu menu(this);

    // 复制：与 Qt 默认菜单一致，未选中文本时置灰
    QAction *copy_action = menu.addAction(QStringLiteral("复制"), m_log_view,
                                          &QPlainTextEdit::copy, QKeySequence::Copy);
    copy_action->setEnabled(m_log_view->textCursor().hasSelection());

    // 全选：日志只读，全选后可直接复制整段输出
    menu.addAction(QStringLiteral("全选"), m_log_view,
                   &QPlainTextEdit::selectAll, QKeySequence::SelectAll);

    menu.addSeparator();

    // 清除输出：一键清空当前打印内容
    menu.addAction(QStringLiteral("清除输出"), m_log_view, &QPlainTextEdit::clear);

    menu.exec(m_log_view->mapToGlobal(pos));
}

/**
 * @brief       阶段变化：更新文字与按钮状态
 *
 * @param[in]   {stage} 阶段
 * @param[in]   {text} 说明
 * @return      none
 * @doxygen_sig_fp 6ab3529dcf57b65d
 */
void MainWindow::on_stage(FixStage stage, const QString &text)
{
    m_stage_label->setText(text);

    if (stage == FixStage::Done || stage == FixStage::Failed || stage == FixStage::Idle)
        set_busy(false);
}

/**
 * @brief       进度变化
 *
 * @param[in]   {percent} 0-100
 * @return      none
 * @doxygen_sig_fp 2266e9ccfa3a08fd
 */
void MainWindow::on_progress(int percent)
{
    m_progress->setValue(percent);
}

/**
 * @brief       远程状态刷新：填三张卡
 *
 * @param[in]   {state} 状态
 * @return      none
 * @doxygen_sig_fp b47229866a5f661b
 */
void MainWindow::on_state(const RemoteState &state)
{
    fill_cards(state);
}

/**
 * @brief       流程结束
 *
 * @param[in]   {ok} 是否成功
 * @param[in]   {summary} 摘要
 * @return      none
 * @doxygen_sig_fp 37ecbe7113b38137
 */
void MainWindow::on_finished(bool ok, const QString &summary)
{
    set_busy(false);
    if (ok)
        m_stage_label->setText(QStringLiteral("完成"));
    else
        m_stage_label->setText(QStringLiteral("失败"));
    append_log(summary, ok ? LogLevel::Ok : LogLevel::Error);
}

/**
 * @brief       按状态填充三张卡
 *
 * @param[in]   {state} 远程状态
 * @details     颜色语义：绿=就位、红=缺失、灰=还没查。
 * @return      none
 * @doxygen_sig_fp 78bf7b02adbec780
 */
void MainWindow::fill_cards(const RemoteState &state)
{
    // 颜色语义：绿=就位、红=缺失、灰=还没查；色值统一从主题取
    const QString muted = Theme::get_level_color(LogLevel::Info);
    const QString ok_color = Theme::get_level_color(LogLevel::Ok);
    const QString error_color = Theme::get_level_color(LogLevel::Error);

    if (state.commit.isEmpty())
        update_card(m_commit_dot, m_commit_value, QStringLiteral("未检测"), muted);
    else
        update_card(m_commit_dot, m_commit_value, state.commit.left(8) + QStringLiteral("…"),
                    ok_color);

    auto side_text = [](bool ok_value, bool reachable) -> QString
    {
        if (!reachable)
            return QStringLiteral("未检查");
        return ok_value ? QStringLiteral("已就位") : QStringLiteral("缺失");
    };
    auto side_color = [&](bool ok_value, bool reachable) -> const QString &
    {
        if (!reachable)
            return muted;
        return ok_value ? ok_color : error_color;
    };

    update_card(m_cli_dot, m_cli_value, side_text(state.cli_ok, state.reachable),
                side_color(state.cli_ok, state.reachable));
    update_card(m_server_dot, m_server_value, side_text(state.server_ok, state.reachable),
                side_color(state.server_ok, state.reachable));
}

/**
 * @brief       更新单张卡片的圆点与文字
 *
 * @param[in]   {dot} 圆点标签
 * @param[in]   {value} 数值标签
 * @param[in]   {text} 显示文本
 * @param[in]   {color} 颜色（CSS 色值）
 * @return      none
 * @doxygen_sig_fp 88c60841bef34a6e
 */
void MainWindow::update_card(QLabel *dot, QLabel *value, const QString &text, const QString &color)
{
    // 内联样式只做状态变色（圆点/数值），底色与边框由主题 QSS 管
    if (dot != nullptr)
        dot->setStyleSheet(QStringLiteral("color:%1;").arg(color));
    if (value != nullptr)
    {
        value->setText(text);
        value->setStyleSheet(QStringLiteral("color:%1;").arg(color));
    }
}

/**
 * @brief       切换忙碌状态
 *
 * @param[in]   {busy} true=有流程在跑，只允许「停止」
 * @return      none
 * @doxygen_sig_fp a712d8eead556657
 */
void MainWindow::set_busy(bool busy)
{
    m_detect_button->setEnabled(!busy);
    m_probe_button->setEnabled(!busy);
    m_repair_button->setEnabled(!busy);
    m_stop_button->setEnabled(busy);
    m_host_combo->setEnabled(!busy);
    m_commit_edit->setEnabled(!busy);
    m_server_check->setEnabled(!busy);
}

/**
 * @brief       把界面输入整理成 Fixer 参数
 * @return      none
 * @doxygen_sig_fp 3c0aee087edf409e
 */
Fixer *MainWindow::build_fixer()
{
    Fixer::Options options;
    options.ssh_path     = m_ssh_path;
    options.host         = m_host_combo->currentText().trimmed();
    options.commit       = m_commit_edit->text().trimmed();
    options.work_dir     = m_work_dir;
    options.fetch_server = m_server_check->isChecked();
    m_fixer->set_options(options);
    return m_fixer;
}

/**
 * @brief       判断修复流程是否在跑
 *
 * @details     修复流程（检测 → 体检 → 下载 → 上传 → 安装 → 复核）任一环节未结束即视为忙：
 *              此时换成新版本会打断远端的解包或落位，留下半截状态。
 *              判定直接取 Fixer::check_busy()，即内部状态机不处于空闲步骤。
 * @return      true=修复流程正在执行
 * @doxygen_sig_fp b1fff1aad07299e2
 */
bool MainWindow::check_update_busy() const
{
    return m_fixer->check_busy();
}
