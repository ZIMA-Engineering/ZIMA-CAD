#pragma once

#include <zima/ui/properties_subwindow.hpp>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QSignalBlocker>
#include <QVBoxLayout>
#include <functional>
#include <algorithm>
#include <optional>
#include <vector>

namespace zima::app {

struct ReferenceRepairItem {
    QString object;
    QString path;
    QString kind;
    QString label;
    QString issue;
    QIcon icon;
    bool same_identity(const ReferenceRepairItem& other) const {
        return object==other.object && path==other.path && kind==other.kind;
    }
};

// Navigation only. The existing feature editor owns every actual repair.
class ReferenceRepairDialog final : public ui::PropertiesSubWindow {
public:
    explicit ReferenceRepairDialog(QWidget* parent)
        : PropertiesSubWindow(tr("Oprava referencí"),parent) {
        setObjectName("referenceRepairDialog");
        setAttribute(Qt::WA_DeleteOnClose);
        set_initial_size({540,410});
        count_=new QLabel(this);
        content_layout()->addWidget(count_);
        list_=new QListWidget(this);list_->setObjectName("referenceRepairItems");
        list_->setSelectionMode(QAbstractItemView::SingleSelection);
        content_layout()->addWidget(list_,1);
        detail_=new QLabel(this);detail_->setWordWrap(true);
        detail_->setTextFormat(Qt::PlainText);
        content_layout()->addWidget(detail_);
        auto* actions=new QHBoxLayout;
        repair_=new QPushButton(tr("Opravit…"),this);
        repair_->setObjectName("referenceRepairEdit");
        next_=new QPushButton(tr("Přeskočit"),this);
        next_->setObjectName("referenceRepairSkip");
        actions->addWidget(repair_);actions->addWidget(next_);actions->addStretch();
        content_layout()->addLayout(actions);
        connect(list_,&QListWidget::currentRowChanged,this,[this](int row) {
            const bool valid=row>=0&&static_cast<std::size_t>(row)<items_.size();
            repair_->setEnabled(valid);next_->setEnabled(valid&&row+1<list_->count());
            detail_->setText(valid?items_[row].issue:tr("Žádné nevyřešené prvky."));
            if(valid&&select_item)select_item(items_[row]);
        });
        connect(repair_,&QPushButton::clicked,this,[this] {
            const int row=list_->currentRow();
            if(row>=0&&static_cast<std::size_t>(row)<items_.size()&&edit_item) {
                const auto item=items_[row];edit_item(item);
            }
        });
        connect(next_,&QPushButton::clicked,this,[this] {
            if(list_->currentRow()+1<list_->count())list_->setCurrentRow(list_->currentRow()+1);
        });
    }

    void set_items(std::vector<ReferenceRepairItem> items) {
        const int row=list_->currentRow();
        std::optional<ReferenceRepairItem> selected;
        if(row>=0&&static_cast<std::size_t>(row)<items_.size())selected=items_[row];
        items_=std::move(items);
        int next=items_.empty()?-1:std::clamp(row,0,static_cast<int>(items_.size())-1);
        {
            QSignalBlocker block(list_);list_->clear();
            for(std::size_t i=0;i<items_.size();++i) {
                const auto& item=items_[i];
                auto* entry=new QListWidgetItem(item.icon,item.label,list_);
                entry->setData(Qt::UserRole,item.object);
                entry->setToolTip(item.issue);
                if(selected&&item.same_identity(*selected))next=static_cast<int>(i);
            }
        }
        count_->setText(tr("Nevyřešené prvky: %1").arg(static_cast<qulonglong>(items_.size())));
        list_->setCurrentRow(next);
        if(next<0) {
            repair_->setEnabled(false);next_->setEnabled(false);
            detail_->setText(tr("Žádné nevyřešené prvky."));
        }
    }
    std::function<void(const ReferenceRepairItem&)> select_item;
    std::function<void(const ReferenceRepairItem&)> edit_item;
protected:
    bool submit() override {return true;}
private:
    std::vector<ReferenceRepairItem> items_;
    QListWidget* list_{};
    QLabel* count_{};
    QLabel* detail_{};
    QPushButton* repair_{};
    QPushButton* next_{};
};
}
