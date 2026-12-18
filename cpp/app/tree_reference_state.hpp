#pragma once
#include <QDialog>
#include <QPainter>
#include <QStyledItemDelegate>
#include <QTreeWidgetItem>
#include <string>

namespace zima::app {
inline constexpr int model_group_start_role=Qt::UserRole+71;
inline constexpr int model_group_gap=5;
inline constexpr int missing_reference_role=Qt::UserRole+40;
// Transient Tree diagnostics, never persisted or inferred from translated labels.
inline constexpr int reference_document_role=Qt::UserRole+41;
inline constexpr int reference_object_role=Qt::UserRole+42;
inline constexpr int reference_issue_role=Qt::UserRole+43;
inline QColor missing_reference_color() {return QColor(164,45,45);}
class ReferenceTreeDelegate final : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    QSize sizeHint(const QStyleOptionViewItem& option,const QModelIndex& index) const override {
        auto size=QStyledItemDelegate::sizeHint(option,index);
        if(index.data(model_group_start_role).toBool())size.rheight()+=model_group_gap;
        return size;
    }
    void paint(QPainter* painter,const QStyleOptionViewItem& option,
            const QModelIndex& index) const override {
        if (!index.data(missing_reference_role).toBool()) {
            QStyledItemDelegate::paint(painter,option,index);return;
        }
        auto marked=option;
        const bool selected=marked.state & QStyle::State_Selected;
        marked.state &= ~(QStyle::State_Selected|QStyle::State_MouseOver);
        marked.backgroundBrush=missing_reference_color();
        marked.palette.setColor(QPalette::Text,Qt::white);
        QStyledItemDelegate::paint(painter,marked,index);
        if (selected) {
            painter->save();painter->setPen(option.palette.color(QPalette::Highlight));
            painter->setBrush(Qt::NoBrush);painter->drawRect(option.rect.adjusted(0,0,-1,-1));painter->restore();
        }
    }
};

// An unresolved reference remains an error until it is actually repaired.
class TreeReferenceState {
public:
    void apply(QTreeWidgetItem* item,const std::string& document,
            const std::string& object,const std::string& issue) {
        const bool missing=!issue.empty();
        item->setData(0,reference_document_role,QString::fromStdString(document));
        item->setData(0,reference_object_role,QString::fromStdString(object));
        item->setData(0,reference_issue_role,missing
            ? QObject::tr("Prvek ztratil referenci. Zkontrolujte jeho Vlastnosti.") : QString{});
        item->setData(0,missing_reference_role,missing);
        item->setBackground(0,missing ? QBrush(missing_reference_color()) : QBrush{});
        item->setToolTip(0,missing ? QObject::tr("Prvek ztratil referenci. Zkontrolujte jeho Vlastnosti.") : QString{});
    }
};
}
