#ifndef THEME_H
#define THEME_H

#include <QProxyStyle>
#include <QString>

class QPainter;
class QStyleOption;
class QWidget;

#include "repair_types.h"

/**
 * @file        theme.h
 * @brief       应用级主题：配色与字体只在这里定义，别处禁止硬编码色值
 * @note        只暴露入口函数 + 一个 QProxyStyle 兜底类，实现见 theme.cpp
 */

/** 主题命名空间：QSS 与语义色都从这里取 */
namespace Theme
{
/** 应用级样式表：main.cpp 里 setStyleSheet 挂载 */
QString get_style_sheet();

/** 日志等级语义色：日志着色、卡片圆点等内联样式取色处 */
QString get_level_color(LogLevel level);
} // namespace Theme

/**
 * @brief   QSS 画不好的 sub-control 兜底 style（复选框圆角指示器等）
 * @note    不加 Q_OBJECT，省掉一次 moc；父对象内存由 Qt 回收
 */
class ThemeStyle : public QProxyStyle
{
public:
    /** 构造：以传入 style 为基底，缺省用 Fusion */
    explicit ThemeStyle(QStyle *base = nullptr);
    /** 手绘 QSS 画不出来的 sub-control */
    void drawPrimitive(PrimitiveElement element, const QStyleOption *option,
                       QPainter *painter, const QWidget *widget) const override;
    /** 统一指示器尺寸，给手绘的圆角矩形留出落笔空间 */
    int pixelMetric(PixelMetric metric, const QStyleOption *option,
                    const QWidget *widget) const override;
};

#endif // THEME_H
