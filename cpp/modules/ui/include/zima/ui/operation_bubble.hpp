#pragma once

#include <QHBoxLayout>
#include <QWidget>

namespace zima::ui {

// Only presentation is shared. Each owner controls its lifetime, timing,
// input policy and any action beside the message.
class OperationBubble : public QWidget {
public:
    explicit OperationBubble(QWidget* parent,bool compact=false):QWidget(parent),row(new QHBoxLayout(this)){
        row->setSpacing(10);
        if(compact){
            row->setContentsMargins(0,0,6,0);
            return;
        }
        row->setContentsMargins(18,14,18,14);
        setProperty("operationBubble",true);
        setAttribute(Qt::WA_StyledBackground);
        setStyleSheet("QWidget[operationBubble=true] { background:#243448;"
                      "border:1px solid #54718e;border-radius:10px; }"
                      "QLabel, QProgressBar { color:#edf5ff;font-weight:600; }");
    }
    QHBoxLayout* const row;
};

} // namespace zima::ui
