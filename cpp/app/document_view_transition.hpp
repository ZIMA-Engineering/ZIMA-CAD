#pragma once

#include <QImage>
#include <QEvent>
#include <QPainter>
#include <QWidget>
#include <utility>

namespace zima::app {

// A transient presentation of the destination tab's last completed frame.
// Never used for picking, model references, export or document persistence.
// The ordinary native scene replaces it after its first completed paint.
class DocumentViewTransition final : public QWidget {
public:
    DocumentViewTransition(QWidget* parent, QImage frame)
        : QWidget(parent), frame_(std::move(frame)) {
        setObjectName("documentViewTransition");
        setAttribute(Qt::WA_OpaquePaintEvent);
        setGeometry(parent->rect());
        parent->installEventFilter(this);
    }
protected:
    bool eventFilter(QObject* object, QEvent* event) override {
        if(object==parentWidget()&&event->type()==QEvent::Resize)
            setGeometry(parentWidget()->rect());
        return QWidget::eventFilter(object,event);
    }
    void paintEvent(QPaintEvent*) override {
        QPainter painter(this);
        painter.fillRect(rect(),palette().window());
        if(frame_.isNull())return;
        // A resized window must not distort the last camera's aspect ratio.
        const auto size=frame_.size().scaled(this->size(),Qt::KeepAspectRatio);
        const QRect target(QPoint((width()-size.width())/2,(height()-size.height())/2),size);
        painter.drawImage(target,frame_);
    }
private:
    QImage frame_;
};

} // namespace zima::app
