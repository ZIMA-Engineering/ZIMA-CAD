#pragma once

#include "command_feedback.hpp"
#include "resource_icon.hpp"
#include "tool_button_style.hpp"
#include <QAction>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QToolButton>
#include <QTreeWidget>

namespace zima::app {

// Two presentations of the existing actions, never a second editing session.
class SketchViewActionButton final : public QToolButton {
public:
    SketchViewActionButton(QAction* action, bool confirm, QWidget* parent)
        : QToolButton(parent), confirm_(confirm) {
        setDefaultAction(action);
        setFixedSize(64, 64);
        setIconSize(QSize(48, 48));
        setAutoRaise(true);
        setAttribute(Qt::WA_NoSystemBackground);
        setAccessibleName(action->text());
    }
protected:
    void paintEvent(QPaintEvent*) override {
        const bool dark = palette().color(QPalette::Window).lightness() < 128;
        const QColor color(confirm_ ? (dark ? "#7edb4a" : "#27821d")
                                    : (dark ? "#ff6d79" : "#c53645"));
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        if (isEnabled() && (underMouse() || hasFocus())) {
            auto halo = color; halo.setAlpha(isDown() ? 42 : 22);
            painter.setBrush(halo); painter.setPen(Qt::NoPen);
            painter.drawRoundedRect(rect().adjusted(2, 2, -2, -2), 14, 14);
        }
        auto glyph = icon().pixmap(QSize(48, 48), devicePixelRatioF());
        QPainter tint(&glyph);
        tint.setCompositionMode(QPainter::CompositionMode_SourceIn);
        tint.fillRect(glyph.rect(), color); tint.end();
        painter.setOpacity(isEnabled() ? 1.0 : 0.3);
        painter.drawPixmap(QRect(8, 8, 48, 48), glyph);
    }
private:
    bool confirm_{};
};

class SketchConfirmationControls final : public QObject {
public:
    SketchConfirmationControls(QTreeWidget* tree, QWidget* view, QAction* finish,
            QAction* cancel, CommandGuidance* guidance, QObject* parent)
        : QObject(parent), tree_(tree), view_(view), guidance_(guidance) {
        row_ = new QWidget(tree->header());
        row_->setObjectName("sketchTreeConfirmation");
        row_->setAutoFillBackground(true);
        row_->setBackgroundRole(QPalette::Button);
        auto* layout = new QHBoxLayout(row_);
        layout->setContentsMargins(6, 3, 5, 3); layout->setSpacing(4);
        icon_ = new QLabel(row_); icon_->setFixedWidth(20);
        layout->addWidget(icon_);
        title_ = new QLabel(row_);
        title_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        layout->addWidget(title_, 1);
        for (auto* action : {finish, cancel}) {
            auto* button = new QToolButton(row_);
            button->setObjectName(action == finish ? "sketchTreeOk" : "sketchTreeCancel");
            button->setDefaultAction(action); button->setAutoRaise(true);
            button->setIconSize(QSize(20, 20));
            button->setStyleSheet(command_button_style());
            layout->addWidget(button); header_buttons_.push_back(button);
        }
        ok_ = new SketchViewActionButton(finish, true, view);
        ok_->setObjectName("sketchViewOk");
        cancel_ = new SketchViewActionButton(cancel, false, view);
        cancel_->setObjectName("sketchViewCancel");
        tree->header()->installEventFilter(this);
        view->installEventFilter(this);
        row_->hide(); ok_->hide(); cancel_->hide();
    }
    void set_editing(bool editing, bool overlay_enabled) {
        editing_ = editing; overlay_enabled_ = overlay_enabled; place();
    }
    void set_overlay_enabled(bool enabled) { overlay_enabled_ = enabled; place(); }
protected:
    bool eventFilter(QObject*, QEvent* event) override {
        if (event->type() == QEvent::Resize || event->type() == QEvent::Show ||
            event->type() == QEvent::PaletteChange || event->type() == QEvent::FontChange)
            place();
        return false;
    }
private:
    void place() {
        row_->setVisible(editing_);
        if (editing_) {
            row_->setGeometry(tree_->header()->rect());
            const auto title = tree_->headerItem()->text(0);
            title_->setText(title); title_->setToolTip(title);
            icon_->setPixmap(tree_->headerItem()->icon(0).pixmap(18, 18));
            int labels_width = 100;
            for (auto* button : header_buttons_)
                labels_width += button->fontMetrics().horizontalAdvance(button->text()) + 38;
            for (auto* button : header_buttons_)
                button->setToolButtonStyle(row_->width() >= labels_width
                    ? Qt::ToolButtonTextBesideIcon : Qt::ToolButtonIconOnly);
            row_->raise();
        }
        const bool overlay = editing_ && overlay_enabled_ && view_->width() >= 210 && view_->height() >= 110;
        ok_->setVisible(overlay); cancel_->setVisible(overlay);
        if (overlay) {
            ok_->move(view_->width() - 22 - 140, 22);
            cancel_->move(view_->width() - 22 - 64, 22);
            ok_->raise(); cancel_->raise();
        }
        if (guidance_) guidance_->set_right_clearance(overlay ? 174 : 0);
    }
    QTreeWidget* tree_{};
    QWidget* view_{};
    CommandGuidance* guidance_{};
    QWidget* row_{};
    QLabel* icon_{};
    QLabel* title_{};
    QList<QToolButton*> header_buttons_;
    SketchViewActionButton* ok_{};
    SketchViewActionButton* cancel_{};
    bool editing_{};
    bool overlay_enabled_{true};
};

} // namespace zima::app
