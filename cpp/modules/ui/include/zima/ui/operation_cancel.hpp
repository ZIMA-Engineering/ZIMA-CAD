#pragma once

#include <zima/ui/operation_activity.hpp>
#include <QDialogButtonBox>
#include <QLayout>
#include <QPushButton>

namespace zima::ui {

// Only a cancellable phase makes the otherwise passive elapsed timer interactive.
class OperationCancel final : public QDialogButtonBox {
public:
    OperationCancel(OperationActivity& activity,const QString& name,const QString& text)
        : QDialogButtonBox(QDialogButtonBox::Cancel,activity.overlay()),
          transparent_(parentWidget()->testAttribute(Qt::WA_TransparentForMouseEvents)) {
        parentWidget()->setAttribute(Qt::WA_TransparentForMouseEvents,false);
        cancel()->setObjectName(name);
        cancel()->setFocusPolicy(Qt::NoFocus);
        cancel()->setText(text);
        parentWidget()->layout()->addWidget(this);
        show();
        parentWidget()->adjustSize();
    }
    ~OperationCancel() override {
        parentWidget()->layout()->removeWidget(this);
        parentWidget()->setAttribute(Qt::WA_TransparentForMouseEvents,transparent_);
        parentWidget()->adjustSize();
    }
    QPushButton* cancel() const { return button(QDialogButtonBox::Cancel); }
private:
    bool transparent_;
};

} // namespace zima::ui
