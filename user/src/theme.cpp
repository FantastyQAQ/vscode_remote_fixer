/**
 * @file        theme.cpp
 * @brief       应用级主题：柔和商务浅色配色 + 统一字体（pt）+ QProxyStyle 兜底手绘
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
#include "theme.h"

#include <QPainter>
#include <QPolygon>
#include <QStyleOption>
#include <QStyleOptionButton>

namespace
{
// 强调色与输入框边框同时被 QSS 和 QProxyStyle 手绘引用，单独抽出避免两处漂移
const char *kAccent      = "#4A6C8C"; // 雾蓝：焦点环 / 默认按钮 / 选中态
const char *kInputBorder = "#E0D8C8"; // 输入框 / 未选指示器描边

// 整段 QSS：用原始字符串，中文注释与字体名靠 fromUtf8 保证不被编码坑
// 配色心法：暖石灰底 + 米白卡片 + 单一低饱和雾蓝强调；字号一律 pt 随 DPI 缩放
const char *kThemeQss = R"QSS(
QWidget {
    font-family: "Microsoft YaHei UI", "Microsoft YaHei", "Segoe UI", sans-serif;
    font-size: 9pt;
    color: #3A352C;
}
QMainWindow, QDialog { background-color: #F0EBE2; }

QLabel#appSubtitle { color: #857B69; }
QLabel#cardTitle { color: #857B69; font-size: 8pt; }
QLabel#cardValue { font-size: 10pt; font-weight: 600; }
QLabel#cardDot { font-size: 10pt; }
QLabel#stageLabel { color: #857B69; }
QLabel#footerLabel { color: #B0A695; font-size: 8pt; }

QComboBox, QLineEdit {
    background: #FFFFFF;
    border: 1px solid #E0D8C8;
    border-radius: 6px;
    padding: 5px 9px;
    selection-background-color: #4A6C8C;
    selection-color: #FFFFFF;
}
QComboBox:focus, QLineEdit:focus { border: 1px solid #4A6C8C; }
QComboBox:disabled, QLineEdit:disabled { background: #F3EFE8; color: #B0A695; }
QComboBox QLineEdit { background: transparent; border: none; border-radius: 0; padding: 0; }
QComboBox::drop-down {
    border: none; width: 22px;
    subcontrol-origin: padding; subcontrol-position: center right;
}
QComboBox::down-arrow { image: url(:/theme/arrow_down.svg); width: 11px; height: 7px; }
QComboBox QAbstractItemView {
    background: #FFFFFF;
    border: 1px solid #E0D8C8;
    selection-background-color: #4A6C8C;
    selection-color: #FFFFFF;
    outline: none;
}

QPushButton {
    background: #FFFFFF;
    border: 1px solid #E0D8C8;
    border-radius: 6px;
    padding: 6px 16px;
    color: #3A352C;
}
QPushButton:hover { background: #FBF8F2; border-color: #D8CFBF; }
QPushButton:pressed { background: #F3EEE6; }
QPushButton:disabled { color: #B0A695; background: #F3EFE8; border-color: #E7DFD2; }

QPushButton#primaryButton {
    background: #4A6C8C;
    border: 1px solid #4A6C8C;
    color: #FFFFFF;
    font-weight: 600;
}
QPushButton#primaryButton:hover { background: #5B7FA0; border-color: #5B7FA0; }
QPushButton#primaryButton:pressed { background: #3F5D78; }
QPushButton#primaryButton:disabled { background: #C4CFDA; border-color: #C4CFDA; color: #F2F5F8; }

QPushButton#ghostButton { background: transparent; border: 1px solid #E0D8C8; }
QPushButton#ghostButton:hover { background: #FBF8F2; }

/* 右侧窗口操作按钮各自浅色底区分：
   关于=浅蓝（信息）、在线更新=浅橙（联网升级）、更新说明=浅绿（内容）、退出=浅红（结束程序） */
QPushButton#navAboutButton {
    background: #E7EEF5; border: 1px solid #C6D6E4; color: #3F5D78;
}
QPushButton#navAboutButton:hover { background: #D9E5F0; border-color: #9FB8CE; }
QPushButton#navOnlineUpdateButton {
    background: #FFF4E0; border: 1px solid #F5D9A8; color: #B36B00;
}
QPushButton#navOnlineUpdateButton:hover { background: #FFE9C2; border-color: #E8B766; }
QPushButton#navUpdateButton {
    background: #E5F0E8; border: 1px solid #C3DCC9; color: #4C7A5A;
}
QPushButton#navUpdateButton:hover { background: #D6E9DC; border-color: #9CC5A7; }
QPushButton#navExitButton {
    background: #F5E7E2; border: 1px solid #E0C2BA; color: #B4553F;
}
QPushButton#navExitButton:hover { background: #EFDAD3; border-color: #D49C8E; }

QWidget#card {
    background: #FCFAF6;
    border: 1px solid #E4DCCD;
    border-radius: 8px;
}

QProgressBar {
    background: #FFFFFF;
    border: 1px solid #E0D8C8;
    border-radius: 6px;
    height: 16px;
    text-align: center;
    color: #857B69;
    font-size: 8pt;
}
QProgressBar::chunk { background: #4A6C8C; border-radius: 5px; }

QPlainTextEdit#logView {
    background: #FCFAF6;
    border: 1px solid #E4DCCD;
    border-radius: 8px;
    padding: 8px;
    color: #3A352C;
}

QCheckBox { color: #3A352C; spacing: 8px; }
QCheckBox:disabled { color: #B0A695; }

QScrollBar:vertical { background: transparent; width: 12px; margin: 2px; }
QScrollBar::handle:vertical { background: #CBC2B2; border-radius: 5px; min-height: 28px; }
QScrollBar::handle:vertical:hover { background: #B0A695; }
QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }
QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical { background: transparent; }

QMenu { background: #FFFFFF; border: 1px solid #E0D8C8; padding: 4px; }
QMenu::item { padding: 5px 20px; color: #3A352C; }
QMenu::item:selected { background: #4A6C8C; color: #FFFFFF; }
QMenu::separator { height: 1px; background: #ECE6DA; margin: 4px 8px; }

QToolTip { background: #FFFFFF; color: #3A352C; border: 1px solid #E0D8C8; padding: 4px 8px; }
)QSS";
} // namespace

/**
 * @brief       返回应用级样式表
 *
 * @return      QSS 文本
 * @details     颜色与字体唯一出处，main.cpp 里 app 级挂载，统一所有窗口
 * @doxygen_sig_fp a672d11be5367ba8
 */
QString Theme::get_style_sheet()
{
    return QString::fromUtf8(kThemeQss);
}

/**
 * @brief       返回主题里某个日志等级的语义色
 *
 * @param[in]   {level} 日志等级
 * @return      色值
 * @note        与 QSS 里的常量一一对应，mainwindow 不再硬编码取色
 * @doxygen_sig_fp ca4609155cd05f68
 */
QString Theme::get_level_color(LogLevel level)
{
    switch (level)
    {
    case LogLevel::Ok:    return QLatin1String("#4C7A5A"); // 成功绿
    case LogLevel::Warn:  return QLatin1String("#B8860B"); // 暖黄，浅底上仍可读
    case LogLevel::Error: return QLatin1String("#B4553F"); // 失败红
    case LogLevel::Info:  return QLatin1String("#857B69"); // 普通信息用次文字色弱化
    }
    return QLatin1String("#857B69");
}

/**
 * @brief       构造：以传入 style 为基底，缺省用 Fusion
 *
 * @param[in]   {base} 基底 style，为空则用应用当前 style
 * @doxygen_sig_fp d66d910cb90f9d26
 */
ThemeStyle::ThemeStyle(QStyle *base)
    : QProxyStyle(base)
{
}

/**
 * @brief       手绘 QSS 画不出来的 sub-control
 *
 * @param[in]   {element} 待绘制的图元
 * @param[in]   {option}  绘制选项（含状态、矩形）
 * @param[in]   {painter} 画笔
 * @param[in]   {widget}  目标控件
 * @details     复选框圆角指示器 QSS 的 border-radius 不生效（会退化成方块），
 *              改在这里用 QPainter 画圆角矩形 + 勾。选中/未选中/半选都要手绘，
 *              因此 QSS 里不再写 QCheckBox::indicator 规则。
 * @return      none
 * @doxygen_sig_fp d801e62ce912acd5
 */
void ThemeStyle::drawPrimitive(PrimitiveElement element, const QStyleOption *option,
                               QPainter *painter, const QWidget *widget) const
{
    if (element == PE_IndicatorCheckBox && option != nullptr && painter != nullptr)
    {
        const QStyleOptionButton *btn = qstyleoption_cast<const QStyleOptionButton *>(option);
        if (btn == nullptr)
        {
            QProxyStyle::drawPrimitive(element, option, painter, widget);
            return;
        }

        painter->save();
        painter->setRenderHint(QPainter::Antialiasing, true);

        // 内缩 1px，让 1.2px 描边完整落在指示器矩形内
        const QRectF box = QRectF(option->rect).adjusted(1.0, 1.0, -1.0, -1.0);
        const bool checked = (option->state & QStyle::State_On) != 0;
        const bool partial = (option->state & QStyle::State_NoChange) != 0;

        if (checked)
        {
            // 选中：雾蓝实底 + 白色对勾
            painter->setPen(Qt::NoPen);
            painter->setBrush(QColor(QLatin1String(kAccent)));
            painter->drawRoundedRect(box, 4.0, 4.0);

            painter->setPen(QPen(Qt::white, 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            const QPointF p1(box.left() + box.width() * 0.27, box.center().y() + 0.5);
            const QPointF p2(box.left() + box.width() * 0.46, box.bottom() - box.height() * 0.30);
            const QPointF p3(box.right() - box.width() * 0.24, box.top() + box.height() * 0.30);
            painter->drawPolyline(QPolygonF() << p1 << p2 << p3);
        }
        else if (partial)
        {
            // 半选：白底 + 雾蓝横杠
            painter->setPen(QPen(QColor(QLatin1String(kInputBorder)), 1.2));
            painter->setBrush(Qt::white);
            painter->drawRoundedRect(box, 4.0, 4.0);
            painter->setPen(QPen(QColor(QLatin1String(kAccent)), 1.6, Qt::SolidLine, Qt::RoundCap));
            const qreal y = box.center().y();
            painter->drawLine(QPointF(box.left() + box.width() * 0.25, y),
                              QPointF(box.right() - box.width() * 0.25, y));
        }
        else
        {
            // 未选：白底 + 描边
            painter->setPen(QPen(QColor(QLatin1String(kInputBorder)), 1.2));
            painter->setBrush(Qt::white);
            painter->drawRoundedRect(box, 4.0, 4.0);
        }

        painter->restore();
        return;
    }

    QProxyStyle::drawPrimitive(element, option, painter, widget);
}

/**
 * @brief       统一指示器尺寸，给手绘的圆角矩形留出落笔空间
 *
 * @param[in]   {metric}  度量项
 * @param[in]   {option}  绘制选项
 * @param[in]   {widget}  目标控件
 * @return      像素值
 * @details     原生复选框指示器约 13px，手绘 1.2px 描边 + 对勾偏挤，
 *              放大到 18px 更清晰。QSS 里没有 indicator 规则，尺寸全由此控制。
 * @doxygen_sig_fp 32b0317da664f32e
 */
int ThemeStyle::pixelMetric(PixelMetric metric, const QStyleOption *option,
                            const QWidget *widget) const
{
    if (metric == PM_IndicatorWidth || metric == PM_IndicatorHeight)
        return 18;
    return QProxyStyle::pixelMetric(metric, option, widget);
}
