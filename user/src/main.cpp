/**
 * @file        main.cpp
 * @brief       程序入口：GUI 主窗口与 --selftest 命令行自检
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
#include <QApplication>
#include <QDir>
#include <QFile>
#include <QTimer>
#include <cstdio>

#include "fixer.h"
#include "main_window.h"
#include "repair_types.h"
#include "theme.h"
#include "update_applier.h"
#include "vscode_env.h"

#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace
{
// 自检日志文件：程序是 GUI 子系统（-subsystem,windows），stdout 默认无处可去，
// 因此把自检输出同时写进文件，任何情况下都能复盘
QFile *g_selftest_log = nullptr;

/**
 * @brief       自检输出：同时写 stdout 与日志文件
 *
 * @param[in]   {line} 一行文本
 * @return      none
 * @doxygen_sig_fp 42a3093bf0196343
 */
void print_selftest_line(const QString &line)
{
    if (g_selftest_log != nullptr && g_selftest_log->isOpen())
    {
        g_selftest_log->write(line.toUtf8());
        g_selftest_log->write("\n");
        g_selftest_log->flush();
    }
    std::fprintf(stdout, "%s\n", line.toLocal8Bit().constData());
    std::fflush(stdout);
}
} // namespace

/**
 * @brief       命令行自检：不弹窗，直接跑一次「检测 + 远程体检」
 *
 * @param[in]   {host} 目标主机
 * @return      0=体检成功；1=任一步失败
 * @details     用于无人值守验证（构建后确认日志解析与 SSH 探测都正常），
 *              与图形界面走同一套 Fixer 逻辑，因此自检通过即代表核心链路可用。
 * @doxygen_sig_fp 28b7031c316d9b8d
 */
static int run_selftest(const QString &host)
{
    const QString log_path =
        QDir::temp().absolutePath() + QStringLiteral("/vscode_remote_fixer_selftest.log");
    g_selftest_log = new QFile(log_path);
    g_selftest_log->open(QIODevice::WriteOnly | QIODevice::Truncate);

#ifdef Q_OS_WIN
    // 从控制台启动时把 stdout 接回父窗口，方便直接看输出；失败不影响文件日志
    if (AttachConsole(ATTACH_PARENT_PROCESS) != 0)
    {
        std::freopen("CONOUT$", "w", stdout);
        std::freopen("CONOUT$", "w", stderr);
    }
#endif

    Fixer fixer;
    Fixer::Options options;
    options.ssh_path     = VscodeEnv::get_ssh_path_from_settings();
    options.host         = host;
    options.work_dir     = QDir::temp().absolutePath() + QStringLiteral("/vscode_remote_fixer");
    options.fetch_server = false;
    fixer.set_options(options);

    int exit_code = 1;

    QObject::connect(&fixer, &Fixer::log_message,
                     [](const QString &text, LogLevel level)
                     {
                         const char *tag = "INFO";
                         if (level == LogLevel::Ok)
                             tag = " OK ";
                         else if (level == LogLevel::Warn)
                             tag = "WARN";
                         else if (level == LogLevel::Error)
                             tag = "FAIL";
                         print_selftest_line(QStringLiteral("[%1] %2").arg(QLatin1String(tag), text));
                     });

    QObject::connect(&fixer, &Fixer::state_changed,
                     [](const RemoteState &state)
                     {
                         print_selftest_line(QStringLiteral(
                             "[STATE] commit=%1 cli=%2 server=%3 os=%4 arch=%5 free=%6MB")
                             .arg(state.commit,
                                  state.cli_ok ? QStringLiteral("ok") : QStringLiteral("missing"),
                                  state.server_ok ? QStringLiteral("ok") : QStringLiteral("missing"),
                                  state.os_name, state.arch,
                                  QString::number(state.free_mb)));
                     });

    QObject::connect(&fixer, &Fixer::finished,
                     [&exit_code](bool ok, const QString &summary)
                     {
                         print_selftest_line(QStringLiteral("[DONE] %1 -> %2")
                                          .arg(ok ? QStringLiteral("ok") : QStringLiteral("failed"),
                                               summary));
                         exit_code = ok ? 0 : 1;
                         QCoreApplication::quit();
                     });

    // 兜底：自检最长 60 秒，避免命令一直挂着
    QTimer::singleShot(60000, &fixer, []() { QCoreApplication::quit(); });

    print_selftest_line(QStringLiteral("selftest: ssh=%1 host=%2")
                     .arg(QDir::toNativeSeparators(options.ssh_path), host));

    fixer.probe_remote();
    QCoreApplication::exec();

    print_selftest_line(QStringLiteral("日志：%1").arg(QDir::toNativeSeparators(log_path)));
    g_selftest_log->close();
    delete g_selftest_log;
    g_selftest_log = nullptr;
    return exit_code;
}

/**
 * @brief       程序入口
 *
 * @param[in]   {argc} 参数个数
 * @param[in]   {argv} 参数数组
 * @return      进程退出码
 * @details     带 --selftest [host] 时走命令行自检，否则打开主窗口。
 * @doxygen_sig_fp f4b9f73e14950a17
 */
int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    // 主题：先换兜底 style（手绘 QSS 画不好的 sub-control），再挂应用级样式表
    QApplication::setStyle(new ThemeStyle);
    app.setStyleSheet(Theme::get_style_sheet());

    // 信号里用到的自定义类型需要注册，跨线程队列连接才能正确封包
    qRegisterMetaType<RemoteState>("RemoteState");

    const QStringList args = app.arguments();
    const int selftest_index = args.indexOf(QStringLiteral("--selftest"));
    if (selftest_index >= 0)
    {
        QString host;
        if (selftest_index + 1 < args.size()
            && !args.at(selftest_index + 1).startsWith(QLatin1Char('-')))
        {
            host = args.at(selftest_index + 1);
        }
        else
        {
            host = VscodeEnv::pick_default_host();
        }
        return run_selftest(host);
    }

    // 先清理上次在线更新留下的 .old / .new 残留，须在建窗口之前
    UpdateApplier::cleanup_leftovers();

    MainWindow window;
    window.show();

    // --screenshot <文件>：把窗口渲染成 PNG 后退出，便于无人值守检查界面排版
    const int shot_index = args.indexOf(QStringLiteral("--screenshot"));
    if (shot_index >= 0)
    {
        const QString path = args.value(shot_index + 1);
        QTimer::singleShot(900, &window, [&window, path]()
        {
            if (!path.isEmpty())
                window.grab().save(path);
            QCoreApplication::quit();
        });
    }

    return app.exec();
}
