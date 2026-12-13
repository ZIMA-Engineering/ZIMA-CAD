#pragma once

#include "command_feedback.hpp"

namespace zima::app {

// Non-canvas pages reserve room for the same feedback instead of painting it
// over File Manager rows, browser navigation or rendered document controls.
class FeedbackHeader final : public QWidget {
public:
    FeedbackHeader(QWidget* parent, CommandGuidance* guidance)
        : QWidget(parent), guidance_(guidance) {
        setObjectName("workspaceFeedbackHeader");
        setProperty("zimaFeedbackHeader", true);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        guidance->installEventFilter(this);
        guidance->notice_label()->installEventFilter(this);
        hide();
    }
protected:
    bool eventFilter(QObject*, QEvent* event) override {
        switch (event->type()) {
        case QEvent::Resize: case QEvent::Move: case QEvent::Show:
        // Qt sends ShowToParent even when the header is currently collapsed.
        case QEvent::ShowToParent: case QEvent::HideToParent:
        case QEvent::Hide: case QEvent::ParentChange:
            sync_height(); break;
        default: break;
        }
        return false;
    }
private:
    void sync_height() {
        if (!guidance_ || guidance_->parentWidget() != this) { hide(); return; }
        int bottom = 0;
        if (!guidance_->isHidden()) bottom = guidance_->geometry().bottom() + 1;
        auto* notice = guidance_->notice_label();
        if (notice && !notice->isHidden()) bottom = std::max(bottom, notice->geometry().bottom() + 1);
        const int height = bottom ? bottom + 12 : 0;
        if (minimumHeight() != height) setFixedHeight(height);
        setVisible(height > 0);
    }
    QPointer<CommandGuidance> guidance_;
};

} // namespace zima::app
