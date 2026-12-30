#pragma once

#include <QPainter>
#include <QProgressBar>
#include <QStyleOptionProgressBar>

namespace zima::app::workspace_detail {

class StatusOperationProgressBar final : public QProgressBar {
public:
    using QProgressBar::QProgressBar;
    bool bubble_text_only{};

protected:
    void paintEvent(QPaintEvent*) override {
        if(bubble_text_only){
            // Preserve the accessible busy state and literal file names
            // while using the shared bubble for the entire background.
            QPainter painter(this);
            painter.setPen(palette().color(QPalette::WindowText));
            painter.drawText(rect(),Qt::AlignCenter|Qt::TextSingleLine,format());
            return;
        }
        QStyleOptionProgressBar option;
        initStyleOption(&option);
        // Native styles commonly suppress text for an indeterminate 0..0
        // progress bar. The status contract always shows the current phase.
        if(minimum()==0&&maximum()==0)option.text = format();
        option.textVisible = true;
        QPainter painter(this);
        style()->drawControl(
            QStyle::CE_ProgressBar, &option, &painter, this);
    }
};

} // namespace zima::app::workspace_detail
