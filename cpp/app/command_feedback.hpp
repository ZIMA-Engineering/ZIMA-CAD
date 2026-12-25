#pragma once

#include <QEvent>
#include <QLabel>
#include <QPainter>
#include <QPointer>
#include <QTextDocument>
#include <zima/viewer/view_theme.hpp>
#include <algorithm>
#include <cmath>
#include <functional>

namespace zima::app {

// Keep the established status channel, with synchronous presentation feedback.
// No polling, viewer packet publication or model evaluation is involved.
class CommandStatusLabel final : public QLabel {
public:
    using QLabel::QLabel;
    std::function<void(const QString&)> message_changed;
    void setText(const QString& message) {
        if (message == text()) return;
        QLabel::setText(message);
        if (message_changed) message_changed(message);
    }
};

// UI-only child of the active canvas: excluded from GL/export geometry and
// transparent to all mouse input. It deliberately paints no background panel.
class CommandGuidance final : public QWidget {
public:
    explicit CommandGuidance(QWidget* view) : QWidget(view) {
        setObjectName("vladimirGuidanceOverlay");
        setAttribute(Qt::WA_TransparentForMouseEvents);
        setAttribute(Qt::WA_NoSystemBackground);
        setFocusPolicy(Qt::NoFocus);
        document_.setDocumentMargin(0);
        notice_ = new QLabel(view);
        notice_->setObjectName("updateAvailableNotice");
        notice_->setTextInteractionFlags(Qt::LinksAccessibleByMouse | Qt::LinksAccessibleByKeyboard);
        notice_->setWordWrap(true);
        notice_->hide();
        set_view(view);
    }
    ~CommandGuidance() override { delete notice_.data(); }
    QLabel* notice_label() const { return notice_; }
    void set_notice(const QString& text) { notice_->setText(text); place(); }
    void set_view(QWidget* view) {
        if (view_ == view) return;
        if (view_ != view) {
            if (view_) view_->removeEventFilter(this);
            view_ = view;
            setParent(view);
            if (notice_) notice_->setParent(view);
            if (view_) view_->installEventFilter(this);
        }
        // Canvas and header can share a Qt palette but have different backgrounds.
        rebuild_text();
    }
    void set_guidance_enabled(bool enabled) {
        enabled_ = enabled;
        place();
    }
    void set_context_visible(bool visible) {
        context_visible_ = visible;
        place();
    }
    void set_right_clearance(int width) {
        if (right_clearance_ == width) return;
        right_clearance_ = width; place();
    }
    void set_message(const QString& message, bool required = false) {
        if (message_ == message && required_ == required) return;
        message_ = message;
        required_ = required;
        setProperty("guidanceText", message);
        setAccessibleName(QStringLiteral("Vladimír"));
        setAccessibleDescription(message);
        rebuild_text();
    }
    [[nodiscard]] const QString& message() const { return message_; }
protected:
    bool eventFilter(QObject* watched, QEvent* event) override {
        if (watched == view_ && (event->type() == QEvent::Resize ||
            event->type() == QEvent::Show)) place();
        return QWidget::eventFilter(watched, event);
    }
    void changeEvent(QEvent* event) override {
        QWidget::changeEvent(event);
        if (event->type() == QEvent::PaletteChange || event->type() == QEvent::FontChange)
            rebuild_text();
    }
    void paintEvent(QPaintEvent*) override {
        QPainter painter(this);
        document_.drawContents(&painter);
    }
private:
    void rebuild_text() {
        document_.setDefaultFont(font());
        const bool canvas = view_ && (view_->inherits("QOpenGLWidget") ||
            view_->objectName()==QStringLiteral("drawingCanvas"));
        const bool dark = canvas || palette().color(QPalette::Window).lightness() < 128;
        const auto text_color = (canvas ? zima::viewer::view_theme(palette()).foreground
                                        : palette().color(QPalette::WindowText)).name();
        document_.setHtml(QStringLiteral("<span style=\"color:%1\"><b>Vladimír:</b></span> "
            "<span style=\"color:%2\">%3</span>")
            .arg(dark ? "#4dd811" : "#28730a", text_color,
                 message_.toHtmlEscaped().replace('\n', QStringLiteral("<br>"))));
        place();
        update();
    }
    void place() {
        const bool header = view_ && view_->property("zimaFeedbackHeader").toBool();
        if (!view_ || view_->width() <= 32 || (!header && view_->height() <= 32)) {
            hide();
            if (notice_) notice_->hide();
            return;
        }
        const int available = std::max(1, view_->width() - 24 - right_clearance_);
        document_.setTextWidth(std::min(620, available));
        const int text_height = static_cast<int>(std::ceil(document_.size().height()));
        setGeometry(12, 12, std::min(620, available),
            header ? text_height : std::min(view_->height() - 24, text_height));
        setVisible(context_visible_ && (enabled_ || required_) && !message_.isEmpty());
        raise();
        if (notice_) {
            notice_->setVisible(!notice_->text().isEmpty());
            notice_->setFixedWidth(std::min(620, available));
            notice_->adjustSize();
            notice_->move(12, isHidden() ? 12 : geometry().bottom() + 6);
            notice_->raise();
        }
    }
    QPointer<QWidget> view_;
    QPointer<QLabel> notice_;
    QTextDocument document_;
    QString message_;
    bool enabled_{true};
    bool context_visible_{true};
    bool required_{};
    int right_clearance_{};
};

} // namespace zima::app
