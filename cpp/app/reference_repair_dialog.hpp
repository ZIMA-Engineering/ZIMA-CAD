#pragma once

#include <zima/ui/properties_subwindow.hpp>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QSignalBlocker>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>
#include <QVBoxLayout>
#include <functional>
#include <algorithm>
#include <optional>
#include <vector>

namespace zima::app {

enum class RepairAction { Properties, Locate, Replace, Suppress };
enum class RepairSuppression { None, History, Body, Component, Cut };

struct ReferenceRepairItem {
    QString object;
    QString path;
    QString kind;
    QString label;
    QString issue;
    QIcon icon;
    QPersistentModelIndex index;
    bool missing_source{};
    RepairSuppression suppression{};
    bool same_identity(const ReferenceRepairItem& other) const {
        return object==other.object && path==other.path && kind==other.kind;
    }
};

// The repair cursor is a presentation of the current step. Moving the actual
// history boundary would suppress dependencies and change the document.
class RepairCursor {
public:
    void clear(QTreeWidget* tree) {
        if(marker_.isValid())delete tree->itemFromIndex(marker_);
        if(original_.isValid())tree->itemFromIndex(original_)->setHidden(false);
        marker_=QPersistentModelIndex{};
    }
    void show_before(QTreeWidget* tree,QTreeWidgetItem* item) {
        clear(tree);
        auto* parent=item->parent();
        if(!parent)return;
        // The current Body can differ from the owner of the failed feature.
        // Cache the real marker until the next Tree rebuild.
        if(!original_.isValid())for(QTreeWidgetItemIterator it(tree);*it;++it) {
            auto* row=*it;
            const auto role=row->data(0,Qt::UserRole+3).toString();
            if((role=="part-insert-here"||role=="assembly-insert-here"||role=="part-body-insert-here")&&!row->isHidden()) {
                original_=tree->indexFromItem(row);
                break;
            }
        }
        if(original_.isValid())tree->itemFromIndex(original_)->setHidden(true);
        auto* marker=new QTreeWidgetItem({QObject::tr("← Vložit zde")});
        marker->setFlags(Qt::ItemIsEnabled);
        marker->setData(0,Qt::UserRole+3,"repair-insert-here");
        auto font=marker->font(0);font.setBold(true);marker->setFont(0,font);
        marker->setForeground(0,QBrush(QColor("#00D1FF")));
        parent->insertChild(parent->indexOfChild(item),marker);
        marker_=tree->indexFromItem(marker);
    }
private:
    QPersistentModelIndex marker_,original_;
};

// Let the shared Properties layout size the window from the actual issue
// rows and the wrapped description. Manual enlargement still grows the list.
class ReferenceRepairList final : public QListWidget {
public:
    using QListWidget::QListWidget;
    QSize minimumSizeHint() const override {
        return {QListWidget::minimumSizeHint().width(),row_height()+2*frameWidth()};
    }
    QSize sizeHint() const override {
        return {QListWidget::sizeHint().width(),std::clamp(count(),1,6)*row_height()+2*frameWidth()};
    }
private:
    int row_height() const {
        return count()?std::max(1,sizeHintForRow(0)):fontMetrics().height();
    }
};

class ReferenceRepairDialog final : public ui::PropertiesSubWindow {
public:
    explicit ReferenceRepairDialog(QWidget* parent,bool continuing=false)
        : PropertiesSubWindow(tr("Oprava referencí"),parent) {
        setObjectName("referenceRepairDialog");
        setAttribute(Qt::WA_DeleteOnClose);
        setProperty("expandBottomTable",true);
        set_initial_size({620,0});
        count_=new QLabel(this);
        content_layout()->addWidget(count_);
        list_=new ReferenceRepairList(this);list_->setObjectName("referenceRepairItems");
        list_->setUniformItemSizes(true);
        list_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        list_->setTextElideMode(Qt::ElideMiddle);
        list_->setSelectionMode(QAbstractItemView::SingleSelection);
        content_layout()->addWidget(list_,1);
        detail_=new QLabel(this);detail_->setWordWrap(true);
        detail_->setObjectName("referenceRepairIssue");
        detail_->setTextInteractionFlags(Qt::TextSelectableByMouse);
        detail_->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
        detail_->setTextFormat(Qt::PlainText);
        content_layout()->addWidget(detail_);
        solutions_=new QLabel(tr("Možnosti řešení"),this);
        auto font=solutions_->font();font.setBold(true);solutions_->setFont(font);
        content_layout()->addWidget(solutions_);
        auto* actions=new QHBoxLayout;
        repair_=new QPushButton(this);
        repair_->setObjectName("referenceRepairEdit");
        replace_=new QPushButton(tr("Nahradit komponentu…"),this);
        replace_->setObjectName("referenceRepairReplace");
        replace_->setToolTip(tr("Změní zdroj pouze u vybraného výskytu. Po přepočtu zkontrolujte vazby."));
        suppress_=new QPushButton(tr("Potlačit"),this);
        suppress_->setObjectName("referenceRepairSuppress");
        next_=new QPushButton(tr("Přeskočit"),this);
        next_->setObjectName("referenceRepairSkip");
        actions->addWidget(repair_);actions->addWidget(replace_);actions->addWidget(suppress_);
        actions->addStretch();actions->addWidget(next_);
        content_layout()->addLayout(actions);
        if(continuing) {
            auto* hint=new QLabel(tr("Po potvrzení opravy bude regenerace pokračovat."),this);
            hint->setWordWrap(true);
            content_layout()->addWidget(hint);
        }
        connect(list_,&QListWidget::currentRowChanged,this,[this](int row) {
            const bool valid=row>=0&&static_cast<std::size_t>(row)<items_.size();
            const bool missing=valid&&items_[row].missing_source;
            repair_->setText(missing?tr("Najít původní soubor…"):tr("Vlastnosti…"));
            repair_->setToolTip(missing?tr("Obnoví cestu ke stejnému dokumentu u všech jeho výskytů v této sestavě."):QString{});
            replace_->setVisible(missing);
            suppress_->setVisible(valid&&items_[row].suppression!=RepairSuppression::None);
            repair_->setEnabled(valid);next_->setEnabled(valid&&row+1<list_->count());
            detail_->setText(valid?items_[row].issue:tr("Žádné nevyřešené prvky."));
            if(valid&&select_item)select_item(items_[row]);
        });
        connect(repair_,&QPushButton::clicked,this,[this]{dispatch(RepairAction::Properties);});
        connect(replace_,&QPushButton::clicked,this,[this]{dispatch(RepairAction::Replace);});
        connect(suppress_,&QPushButton::clicked,this,[this]{dispatch(RepairAction::Suppress);});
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
                entry->setToolTip(item.label+QStringLiteral("\n")+item.issue);
                if(selected&&item.same_identity(*selected))next=static_cast<int>(i);
            }
        }
        count_->setText(tr("Nevyřešené prvky: %1").arg(static_cast<qulonglong>(items_.size())));
        list_->updateGeometry();
        solutions_->setVisible(next>=0);
        list_->setCurrentRow(next);
        if(next<0) {
            suppress_->hide();replace_->hide();
            repair_->setEnabled(false);next_->setEnabled(false);
            detail_->setText(tr("Žádné nevyřešené prvky."));
        }
    }
    std::function<void(const ReferenceRepairItem&)> select_item;
    std::function<void(const ReferenceRepairItem&,RepairAction)> edit_item;
    RepairCursor step_cursor;
protected:
    bool submit() override {return true;}
private:
    void dispatch(RepairAction action) {
        const int row=list_->currentRow();
        if(row<0||static_cast<std::size_t>(row)>=items_.size()||!edit_item)return;
        const auto item=items_[row];
        if(action==RepairAction::Properties&&item.missing_source)action=RepairAction::Locate;
        edit_item(item,action);
    }
    std::vector<ReferenceRepairItem> items_;
    QListWidget* list_{};
    QLabel* count_{};
    QLabel* detail_{};
    QLabel* solutions_{};
    QPushButton* repair_{};
    QPushButton* replace_{};
    QPushButton* suppress_{};
    QPushButton* next_{};
};
}
