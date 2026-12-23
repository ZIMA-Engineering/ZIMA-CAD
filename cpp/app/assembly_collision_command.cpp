#include "workspace/workspace_internal.hpp"
#include <zima/ui/properties_subwindow.hpp>
#include <zima/workspace/assembly_collisions.hpp>
#include <QFutureWatcher>
#include <QHeaderView>
#include <QLabel>
#include <QPromise>
#include <QTableWidget>
#include <QThreadPool>
#include <QVBoxLayout>

namespace zima::app {
namespace {
class CollisionDialog final : public ui::PropertiesSubWindow {
    using Report=workspace::CollisionReport;
    std::shared_ptr<std::atomic_bool> stop_=std::make_shared<std::atomic_bool>(false);
    QLabel* status_;
    QTableWidget* table_;
    bool submit() override {return true;}

    void display(const Report& result) {
        const auto text=tr("Components checked: %1. Collisions: %2.")
            .arg(result.objects).arg(result.overlaps.size());
        status_->setText(result.unavailable.empty()?text:text+" "+tr("Incomplete check. Unresolved items: %1.").arg(result.unavailable.size()));
        table_->setRowCount(static_cast<int>(result.overlaps.size()+result.unavailable.size()));
        int row=0;
        const auto cell=[&](int column,const QString& value){
            auto* item=new QTableWidgetItem(value);
            item->setToolTip(value);
            table_->setItem(row,column,item);
        };
        for(const auto& hit:result.overlaps) {
            cell(0,QString::fromStdString(hit.first));
            cell(1,QString::fromStdString(hit.second));
            cell(2,locale().toString(hit.volume_mm3,'g',9));
            table_->item(row,2)->setTextAlignment(Qt::AlignRight|Qt::AlignVCenter);
            ++row;
        }
        for(const auto& issue:result.unavailable) {
            cell(0,QString::fromStdString(issue));
            table_->setSpan(row,0,1,2);
            cell(2,tr("Not checked"));
            ++row;
        }
        setProperty("checkFinished",true);
    }
public:
    CollisionDialog(QWidget* parent,workspace::CollisionInput input)
        :PropertiesSubWindow(tr("Collision detection"),parent) {
        setObjectName("assemblyCollisionDialog");
        setAttribute(Qt::WA_DeleteOnClose);
        set_initial_size({790,400});
        setProperty("expandBottomTable",true);
        auto* scope=new QLabel(tr("Last calculated assembly, including hidden components. Suppressed components and mere contact are excluded."),this);
        scope->setWordWrap(true);
        content_layout()->addWidget(scope);
        status_=new QLabel(tr("Checking intersections…"),this);
        status_->setWordWrap(true);
        content_layout()->addWidget(status_);
        table_=new QTableWidget(0,3,this);
        table_->setObjectName("collisionResults");
        table_->setHorizontalHeaderLabels({tr("First component"),tr("Second component"),tr("Overlap [mm³]")});
        table_->setSelectionBehavior(QAbstractItemView::SelectRows);
        table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
        table_->setAlternatingRowColors(true);
        table_->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
        table_->horizontalHeader()->setSectionResizeMode(2,QHeaderView::ResizeToContents);
        content_layout()->addWidget(table_,1);
        auto* watcher=new QFutureWatcher<Report>(this);
        connect(this,&QDialog::finished,this,[this]{*stop_=true;});
        connect(watcher,&QFutureWatcher<Report>::finished,this,[this,watcher]{
            if(*stop_)return;
            if(watcher->future().resultCount()==0) {
                status_->setText(tr("Collision check failed."));
                return;
            }
            display(watcher->result());
        });
        QPromise<Report> promise;
        promise.start();
        watcher->setFuture(promise.future());
        QThreadPool::globalInstance()->start([promise=std::move(promise),input=std::move(input),stop=stop_]() mutable {
            try {
                auto report=workspace::check_collisions(input,*stop);
                if(!*stop)promise.addResult(std::move(report));
            }catch(...){ /* No result means failure, never a clean check. */ }
            promise.finish();
        });
    }
    ~CollisionDialog() override {*stop_=true;}
};
}

void AssemblyWorkspaceWindow::show_assembly_collisions() {
    if(properties_dialog_||!active_sketch_id_.empty()||!section_dialog_.isNull())return;
    const auto* state=workspace_.open_assembly(workspace_.active_document_id());
    if(!state)return;
    auto* dialog=new CollisionDialog(this,workspace::collision_input(state->session.document()));
    properties_dialog_=dialog;
    connect(dialog,&QDialog::finished,this,[this,dialog]{
        if(properties_dialog_==dialog)properties_dialog_=nullptr;
        update_application_actions();rebuild_application_toolbar();
    });
    update_application_actions();rebuild_application_toolbar();
    dialog->show();
}
}
