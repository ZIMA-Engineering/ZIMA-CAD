#pragma once
#include <zima/ui/close_button.hpp>
#include <zima/ui/numeric_value_lock.hpp>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <functional>

namespace zima::ui {
// Leave space for three user entries after the presets without imposing a
// minimum height on the scrollable list.
class NamedPresetList final : public QListWidget {
public:
    NamedPresetList(int preset_count, QWidget* parent)
        : QListWidget(parent), preset_count_(preset_count) {}

    QSize sizeHint() const override {
        auto hint = QListWidget::sizeHint();
        if (const auto* row = item(0); row && preset_count_ > 0)
            hint.setHeight((preset_count_ + 3) * row->sizeHint().height() + 2 * frameWidth());
        return hint;
    }

private:
    int preset_count_;
};

// Passive status for a permanent entry. Selecting its row remains available.
inline QLabel* non_removable_indicator(QWidget* parent) {
    auto* lock=new QLabel(parent);
    lock->setObjectName("nonRemovableIndicator");
    lock->setAlignment(Qt::AlignCenter);
    lock->setFixedSize(24,24);
    lock->setPixmap(value_lock_icon(true).pixmap(20,20,QIcon::Disabled));
    lock->setToolTip(QObject::tr("This item cannot be removed."));
    lock->setAccessibleName(lock->toolTip());
    return lock;
}

inline QListWidgetItem* append_named_list_row(QListWidget* list,const QString& name,
        const QString& remove_name={},const QString& remove_tip={},
        std::function<void(QListWidgetItem*)> remove={}) {
    auto* item=new QListWidgetItem(list);
    item->setData(Qt::UserRole,bool(remove));
    item->setData(Qt::AccessibleTextRole,name);
    auto* row=new QWidget(list);
    auto* layout=new QHBoxLayout(row);
    layout->setContentsMargins(4,2,4,2);
    layout->setSpacing(6);
    if(remove){
        auto* button=new CloseButton(row);
        button->setFixedSize(24,24);
        button->setObjectName(remove_name);
        button->setToolTip(remove_tip);
        button->setAccessibleName(remove_tip);
        QObject::connect(button,&QPushButton::clicked,row,[item,remove=std::move(remove)]{remove(item);});
        layout->addWidget(button);
    }else layout->addWidget(non_removable_indicator(row));
    auto* text=new QLabel(row);
    text->setTextFormat(Qt::PlainText);
    text->setText(name);
    text->setAttribute(Qt::WA_TransparentForMouseEvents);
    layout->addWidget(text,1);
    item->setSizeHint(row->sizeHint());
    list->setItemWidget(item,row);
    return item;
}
} // namespace zima::ui
