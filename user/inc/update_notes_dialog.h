/**
 * @file        update_notes_dialog.h
 * @brief       「更新说明」窗口：非模态显示 docs/README.zh_CN.md 中的「更新记录」章节
 * @author      lch (fantasylch@foxmail.com)
 * @version     1.0
 * @date        20261116
 * @note        内容来源为编译进 Qt 资源的 docs/README.zh_CN.md，修改记录后需重新构建
 *
 * @copyright   Copyright (c) 2026 by OLE, All Rights Reserved.
 *
 * @par         修改日志:
 * <table>
 * <tr><th>Date        <th>Version   <th>Author    <th>Description
 * <tr><td>20261116    <td>1.0       <td>lch       <td>创建
 * </table>
 */
#ifndef UPDATENOTESDIALOG_H
#define UPDATENOTESDIALOG_H

#include <QWidget>

class QTextBrowser;

// 「更新说明」窗口：非模态显示 README.md 中的「更新记录」章节。
// 以主窗口为父窗口，主窗口销毁时随之销毁；重复打开时由调用方前置已有窗口。
class UpdateNotesDialog : public QWidget {
    Q_OBJECT
  public:
    /** 构造更新说明窗口并加载 README 变更记录 */
    explicit UpdateNotesDialog(QWidget *parent = nullptr);
    /** 析构函数，界面控件由 Qt 父子关系自动释放 */
    ~UpdateNotesDialog();

  private:
    // 读取资源中的 README 并截取「更新记录」章节，返回原始 Markdown 文本。
    /**
     * @brief       读取资源中的 README 并截取「更新记录」章节，返回原始 Markdown 文本
     *
     */
    static QString load_update_notes();
    // 把「更新记录」片段转换为 QTextBrowser 可显示的简单 HTML。
    /**
     * @brief       把「更新记录」片段转换为 QTextBrowser 可显示的简单 HTML
     *
     */
    static QString notes_to_html(const QString &markdown);

    QTextBrowser *m_browser;
};

#endif // UPDATENOTESDIALOG_H
