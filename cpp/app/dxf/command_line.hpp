#pragma once
#include "../resource_icon.hpp"
#include <algorithm>
#include <functional>
#include <QAction>
#include <QKeyEvent>
#include <QLineEdit>
#include <QMap>
#include <QMenu>
#include <QRegularExpression>
#include <QToolButton>

namespace zima::app::dxf {

// Use the same buttons as mouse input. Only this DXF tab owns its history.
class CommandLine final : public QLineEdit {
public:
    std::function<void()> escape;
    CommandLine(){
        setObjectName("dxfCoordinates");
        setPlaceholderText(tr("Command, X ; Y or @ΔX ; ΔY"));
        setMaximumWidth(360);setMinimumWidth(235);
        setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Fixed);
        auto* history=addAction(resource_icon("terminal"),QLineEdit::LeadingPosition);
        history->setToolTip(tr("Command history (↑ / ↓)"));
        connect(history,&QAction::triggered,this,[this]{
            auto* menu=new QMenu(this);menu->setAttribute(Qt::WA_DeleteOnClose);
            menu->addSection(tr("Command history (↑ / ↓)"));
            for(auto it=history_.crbegin();it!=history_.crend();++it){
                auto* action=menu->addAction(QString(*it).replace('&',"&&"));
                connect(action,&QAction::triggered,this,[this,value=*it]{setText(value);setFocus();selectAll();});
            }
            menu->popup(mapToGlobal(QPoint(0,-menu->sizeHint().height())));
        });
    }
    void bind(QToolButton* button,const QString& aliases){
        if(!button)return;
        const auto keys=aliases.split(' ',Qt::SkipEmptyParts);
        for(const auto& key:keys)commands_.insert(normalize(key),button);
        commands_.insert(normalize(button->text()),button);
        button->setToolTip(button->toolTip()+"  ("+keys.first()+")");
    }
    bool invoke(const QString& input){
        auto* button=commands_.value(normalize(input));
        if(!button||!button->isEnabled())return false;
        remember(input);button->click();return true;
    }
    void remember(const QString& value){
        if(!value.isEmpty()&&(history_.empty()||history_.last()!=value)){
            history_.append(value);
            if(history_.size()>80)history_.removeFirst();
        }
        cursor_=int(history_.size());draft_.clear();clear();
    }
protected:
    void keyPressEvent(QKeyEvent* event)override{
        const int key=event->key();
        if(key==Qt::Key_Up||key==Qt::Key_Down){
            if(history_.empty())return;
            if(cursor_==history_.size())draft_=text();
            cursor_=std::clamp(cursor_+(key==Qt::Key_Up?-1:1),0,int(history_.size()));
            setText(cursor_==history_.size()?draft_:history_[cursor_]);selectAll();return;
        }
        if(key==Qt::Key_Escape){clear();cursor_=int(history_.size());if(escape)escape();return;}
        QLineEdit::keyPressEvent(event);
    }
private:
    static QString normalize(QString text){
        static const QRegularExpression marks(QStringLiteral("[\\p{Mn}\\s_\\-]"));
        return text.normalized(QString::NormalizationForm_D).toCaseFolded().remove(marks);
    }
    QMap<QString,QToolButton*> commands_;
    QStringList history_;
    QString draft_;
    int cursor_{};
};
}
