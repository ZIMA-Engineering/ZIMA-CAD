#pragma once
#include <zima/ui/reference_cell.hpp>
#include <zima/workspace/routing_ports.hpp>
#include "resource_icon.hpp"
#include <QHeaderView>
#include <QLineEdit>
#include <QMenu>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTableWidget>
#include <QTextBlock>
#include <QToolButton>
#include <QVBoxLayout>

namespace zima::app {
// One private draft inside Relations. Only the outer OK writes the document.
class RoutingPortPanel final : public QWidget {
    using Port=document::RoutingPort;
    using Reference=document::PortReference;
    QPlainTextEdit* editor_;
    QLineEdit* name_;
    QTableWidget* table_;
    QPushButton* button_;
    Port draft_;
    int active_{-1};
    std::set<int> inspected_;
    void refresh() {
        for(int i=0;i<3;++i) {
            const auto& ref=draft_.references[i];
            const bool present=!ref.kind.empty();
            const auto support=present&&lookup?lookup(ref):std::nullopt;
            auto* indicator=ui::build_reference_row_indicator([this,i] {
                draft_.references[i]={};inspected_.erase(i);active_=i;refresh();
            });
            ui::set_reference_row_populated(indicator,present);
            table_->setCellWidget(i,1,indicator);
            auto* item=new ui::ReferenceCellItem(present&&label?label(ref):QStringLiteral("…"));
            if(present) {
                const auto identity=QString::fromStdString(ref.instance_path+" / "+ref.owner_id+" / "+ref.semantic_key);
                item->set_reference(identity);item->setToolTip(identity);
                item->set_missing(!support||!workspace::port_support_allowed(i,*support));
            }
            item->set_active_input(active_==i);item->set_inspected(inspected_.contains(i));
            table_->setItem(i,2,item);
            auto* eye=ui::build_reference_inspection_button(support.has_value(),inspected_.contains(i),[this,i](bool on) {
                if(on)inspected_.insert(i);else inspected_.erase(i);
                refresh();
            });
            table_->setCellWidget(i,3,ui::centered_cell_widget(eye));
        }
        if(changed)changed();
    }
    void begin(Port port) {
        draft_=std::move(port);inspected_.clear();active_=draft_.line?-1:0;
        name_->setText(QString::fromStdString(draft_.name));
        editor_->setReadOnly(true);button_->setEnabled(false);show();refresh();name_->setFocus();
    }
    void discard() {
        active_=-1;inspected_.clear();hide();editor_->setReadOnly(false);button_->setEnabled(true);
        if(changed)changed();
    }
public:
    std::function<std::optional<workspace::PortSupport>(const Reference&)> lookup;
    std::function<QString(const Reference&)> label;
    std::function<bool(const Port&)> valid;
    std::function<void()> changed;
    std::function<void(const QString&)> report;
    int active_row() const {return active_;}
    void end_entry(){if(active_>=0){active_=-1;refresh();}}
    void pick(Reference reference) {
        if(active_<0||!lookup)return;
        const auto support=lookup(reference);
        if(!support||!workspace::port_support_allowed(active_,*support))return;
        inspected_.erase(active_);draft_.references[active_]=std::move(reference);
        active_=active_==0&&draft_.references[1].kind.empty()?1:-1;
        refresh();
    }
    std::vector<Reference> inspected() const {
        std::vector<Reference> refs;
        for(int row:inspected_)refs.push_back(draft_.references[row]);
        return refs;
    }
    void write_draft() {
        if(isHidden())return;
        draft_.name=name_->text().trimmed().toStdString();
        if(draft_.name.empty()||!valid||!valid(draft_))
            throw std::invalid_argument("Check the port name, seating face, perpendicular axis and optional direction.");
        const auto statement=QString::fromStdString(document::routing_port_statement(draft_));
        QTextCursor cursor(editor_->document());
        if(draft_.line) {
            const auto block=editor_->document()->findBlockByNumber(draft_.line-1);
            cursor.setPosition(block.position());cursor.movePosition(QTextCursor::EndOfBlock,QTextCursor::KeepAnchor);
        } else cursor.movePosition(QTextCursor::End);
        const auto insertion=(!draft_.line&&!cursor.atBlockStart()?QStringLiteral("\n"):QString{})+statement;
        auto text=editor_->toPlainText();
        text.replace(cursor.selectionStart(),cursor.selectionEnd()-cursor.selectionStart(),insertion);
        static_cast<void>(document::RelationProgram(text.toStdString()));
        cursor.insertText(insertion);
        editor_->setTextCursor(cursor);discard();editor_->setFocus();
    }
    RoutingPortPanel(QPlainTextEdit* editor,QPushButton* button,QWidget* parent)
        :QWidget(parent),editor_(editor),button_(button) {
        setObjectName("routingPortPanel");hide();
        auto* menu=new QMenu(button);button->setMenu(menu);
        connect(menu,&QMenu::aboutToShow,this,[this,menu] {
            menu->clear();
            menu->addAction(tr("New routing port"),this,[this]{begin({});});
            try {
                const document::RelationProgram program(editor_->toPlainText().toStdString());
                for(const auto& port:program.routing_ports())
                    menu->addAction(QString::fromStdString(port.name),this,[this,port]{begin(port);});
            }catch(const document::RelationError&){/* The editor reports invalid draft lines. */}
        });
        auto* layout=new QVBoxLayout(this);layout->setContentsMargins(0,0,0,0);
        auto* actions=new QHBoxLayout;
        name_=new QLineEdit(this);name_->setObjectName("routingPortName");name_->setPlaceholderText(tr("Port name"));
        actions->addWidget(name_,1);
        auto* insert=new QPushButton(resource_icon("relations"),tr("Insert into Relations"),this);
        insert->setObjectName("routingPortInsert");actions->addWidget(insert);
        auto* close=new QToolButton(this);close->setIcon(resource_icon("close"));
        close->setToolTip(tr("Discard port changes"));actions->addWidget(close);
        connect(close,&QToolButton::clicked,this,[this]{discard();});
        connect(insert,&QPushButton::clicked,this,[this] {
            try {write_draft();}
            catch(const document::RelationError& error){if(report)report(tr(error.message.c_str()));}
            catch(const std::exception& error){if(report)report(tr(error.what()));}
        });
        layout->addLayout(actions);
        table_=new QTableWidget(3,4,this);table_->setObjectName("routingPortReferences");
        table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
        table_->setSelectionMode(QAbstractItemView::NoSelection);
        ui::install_reference_cell_delegate(table_);
        table_->horizontalHeader()->hide();
        table_->verticalHeader()->setVisible(true);
        table_->verticalHeader()->setSectionResizeMode(QHeaderView::Fixed);
        table_->verticalHeader()->setDefaultSectionSize(30);
        table_->horizontalHeader()->setMinimumSectionSize(26);
        table_->horizontalHeader()->setSectionResizeMode(QHeaderView::Fixed);
        table_->horizontalHeader()->setSectionResizeMode(0,QHeaderView::ResizeToContents);
        table_->horizontalHeader()->setSectionResizeMode(2,QHeaderView::Stretch);
        table_->setColumnWidth(1,30);table_->setColumnWidth(3,30);
        table_->setItem(0,0,new QTableWidgetItem(tr("Seating face")));
        table_->setItem(1,0,new QTableWidgetItem(tr("Axis or cylindrical face")));
        table_->setItem(2,0,new QTableWidgetItem(tr("Clocking direction (optional)")));
        table_->setFixedHeight(3*table_->verticalHeader()->defaultSectionSize()+2*table_->frameWidth());
        connect(table_,&QTableWidget::cellClicked,this,[this](int row,int column) {
            if(column==2){active_=row;refresh();}
        });
        layout->addWidget(table_);
    }
};
} // namespace zima::app
