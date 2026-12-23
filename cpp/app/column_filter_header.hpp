#pragma once

#include <QAbstractItemView>
#include <QHeaderView>
#include <QLineEdit>
#include <QScrollBar>
#include <algorithm>
#include <functional>

namespace zima::app {
// Keep the filter row attached to the logical columns during scroll and resize.
class ColumnFilterHeader final : public QHeaderView {
public:
    explicit ColumnFilterHeader(QAbstractItemView* view) : QHeaderView(Qt::Horizontal,view) {
        setDefaultAlignment(Qt::AlignTop|Qt::AlignHCenter);
        connect(this,&QHeaderView::sectionResized,this,[this]{layout_fields();});
        connect(this,&QHeaderView::sectionMoved,this,[this]{layout_fields();});
        connect(this,&QHeaderView::geometriesChanged,this,[this]{layout_fields();});
        connect(view->horizontalScrollBar(),&QScrollBar::valueChanged,this,[this]{layout_fields();});
    }
    std::function<void()> filters_changed;
    void configure(const QStringList& headers,const QString& prefix,int skip=-1) {
        if(headers_==headers)return;
        headers_=headers;
        for(auto* edit:fields_)delete edit;
        fields_.clear();
        fields_.resize(headers.size());
        filters_.clear();
        filters_.resize(headers.size());
        for(int column=0;column<headers.size();++column) {
            if(column==skip)continue;
            auto* edit=new QLineEdit(this);
            fields_[column]=edit;
            edit->setObjectName(prefix+QString::number(column));
            edit->setAccessibleName(headers.at(column));
            edit->setPlaceholderText(tr("Filtrovat…"));
            edit->setClearButtonEnabled(true);
            connect(edit,&QLineEdit::textChanged,this,[this,column](const QString& text){
                filters_[column]=text.trimmed();
                if(filters_changed)filters_changed();
            });
        }
        updateGeometry();
        layout_fields();
    }
    [[nodiscard]] QString filter(int column) const {
        return filters_.value(column);
    }
    QSize sizeHint() const override {
        auto size=QHeaderView::sizeHint();
        size.setHeight(size.height()+28);
        return size;
    }
protected:
    void showEvent(QShowEvent* event) override {QHeaderView::showEvent(event);layout_fields();}
private:
    QStringList headers_,filters_;
    QVector<QLineEdit*> fields_;
    void layout_fields() {
        const int top=QHeaderView::sizeHint().height();
        for(int column=0;column<fields_.size();++column)if(auto* edit=fields_[column]) {
            edit->setGeometry(sectionViewportPosition(column)+2,top,
                std::max(12,sectionSize(column)-4),std::max(22,height()-top-2));
            edit->setVisible(!isSectionHidden(column));
        }
    }
};
} // namespace zima::app
