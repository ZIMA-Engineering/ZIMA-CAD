#pragma once
#include <zima/document/engineering_metadata.hpp>
#include <zima/ui/close_button.hpp>
#include <zima/ui/reference_cell.hpp>
#include <QComboBox>
#include <QListView>
#include <QStyledItemDelegate>
#include <functional>
#include <optional>

namespace zima::app {
class BodyMaterialCombo final : public QComboBox {
    using Material=document::MaterialData;
    class Rows final : public QStyledItemDelegate {
    public:
        using QStyledItemDelegate::QStyledItemDelegate;
        void paint(QPainter* painter,const QStyleOptionViewItem& option,const QModelIndex& index) const override {
            auto rect=option;
            if(index.data(Qt::UserRole).toBool())rect.rect.adjust(0,0,-28,0);
            QStyledItemDelegate::paint(painter,rect,index);
        }
        QSize sizeHint(const QStyleOptionViewItem& opt,const QModelIndex& index) const override {
            return QStyledItemDelegate::sizeHint(opt,index).expandedTo({0,28});
        }
    };
    QString inherited_;
    std::optional<Material> custom_;
    std::function<std::optional<Material>()> pick_;
    ui::CloseButton* remove_;
    static QString label(const Material& m) {
        const auto it=m.properties.find("MATERIAL_NAME");
        return it==m.properties.end()||it->second.empty()?tr("Unassigned"):QString::fromStdString(it->second);
    }
    void populate() {
        QSignalBlocker block(this);
        clear();
        addItem(inherited_);
        if(custom_)addItem(label(*custom_),true);
        addItem(ui::reference_arrow_icon(Qt::RightArrow),tr("Add material…"));
        setCurrentIndex(custom_?1:0);
    }
public:
    explicit BodyMaterialCombo(QWidget* parent):QComboBox(parent) {
        setObjectName("bodyMaterial");
        setAccessibleName(tr("Body material"));
        setSizeAdjustPolicy(AdjustToMinimumContentsLengthWithIcon);
        setMinimumContentsLength(22);
        setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Fixed);
        setView(new QListView(this));
        setItemDelegate(new Rows(this));
        remove_=new ui::CloseButton(view()->viewport());
        remove_->setObjectName("bodyMaterialRemove");
        remove_->setToolTip(tr("Remove the override and use the Part material."));
        remove_->setAccessibleName(remove_->toolTip());
        connect(remove_,&QPushButton::clicked,this,[this]{hidePopup();custom_.reset();populate();});
        connect(this,&QComboBox::activated,this,[this](int index){
            if(index!=count()-1)return;
            setCurrentIndex(custom_?1:0);
            if(auto chosen=pick_()){custom_=std::move(chosen);populate();}
        });
    }
    void initialize(const Material& standard,std::optional<Material> custom,bool locked,
                    std::function<std::optional<Material>()> pick) {
        inherited_=tr("Default — %1").arg(label(standard));
        custom_=std::move(custom);pick_=std::move(pick);
        populate();
        setEnabled(!locked);
        setToolTip(locked?tr("This Body is used in a Boolean operation and must use the Part material."):tr("Body material"));
    }
    std::optional<Material> value() const {return currentIndex()==1?custom_:std::nullopt;}
    void showPopup() override {
        remove_->hide();
        QComboBox::showPopup();
        if(!custom_)return;
        const auto rect=view()->visualRect(model()->index(1,0));
        remove_->setGeometry(rect.right()-24,rect.center().y()-10,22,22);
        remove_->raise();remove_->show();
    }
};
}
