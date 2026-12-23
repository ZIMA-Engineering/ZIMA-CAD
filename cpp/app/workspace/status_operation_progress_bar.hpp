#pragma once

#include <QPainter>
#include <QProgressBar>
#include <QStyleOptionProgressBar>

namespace zima::app::workspace_detail {

class StatusOperationProgressBar final : public QProgressBar {
public:
    using QProgressBar::QProgressBar;

protected:
    void paintEvent(QPaintEvent*) override {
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
