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
        // Match a current framebuffer pixel-for-pixel. Scaling its integer
        // width and height independently back to logical pixels at fractional
        // DPI can shift thin wires and uncover one column of background.
        const auto dpr=devicePixelRatioF();
        if(qAbs(frame_.width()-width()*dpr)<1.&&qAbs(frame_.height()-height()*dpr)<1.) {
            painter.drawImage(QRectF(0.,0.,frame_.width()/dpr,frame_.height()/dpr),frame_);
            return;
        }
        // A resized window must not distort the last camera's aspect ratio.
        const auto size=frame_.size().scaled(this->size(),Qt::KeepAspectRatio);
        const QRect target(QPoint((width()-size.width())/2,(height()-size.height())/2),size);
        painter.drawImage(target,frame_);
    }
private:
    QImage frame_;
};

} // namespace zima::app
