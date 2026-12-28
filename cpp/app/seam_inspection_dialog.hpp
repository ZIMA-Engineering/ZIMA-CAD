#pragma once
#include <zima/kernel/seam_inspection.hpp>
#include <zima/ui/properties_subwindow.hpp>
#include <zima/ui/reference_cell.hpp>
#include <zima/ui/unit_spin_box.hpp>
#include <QTableWidget>
#include <QVBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QToolButton>
#include <QSignalBlocker>

namespace zima::app {
// A read-only inspector. A confirmed edge runs the measurement once.
// No scene publication, B-Rep construction or history transaction.
class SeamInspectionDialog final:public ui::PropertiesSubWindow {
    QTableWidget *input_{},*results_{};
    QToolButton* eye_{};
    QLabel* status_{};
    bool active_{true};
    bool submit()override{return true;}
    void refresh(){
        auto* field=static_cast<ui::ReferenceCellItem*>(input_->item(0,2));
        field->set_active_input(active_);
        field->set_inspected(eye_->isChecked());
        input_->viewport()->update();
        if(changed)changed();
    }
public:
    kernel::EdgeReference edge;
    std::function<void()> changed;
    std::function<kernel::SeamInspection(const kernel::EdgeReference&)> measure;
    explicit SeamInspectionDialog(QWidget* parent):PropertiesSubWindow(tr("Inspect continuity"),parent){
        setObjectName("seamInspectionDialog");setAttribute(Qt::WA_DeleteOnClose);
        setProperty("originSelectionBound",true);
        input_=new QTableWidget(1,4,this);
        input_->setSelectionMode(QAbstractItemView::NoSelection);
        input_->setEditTriggers(QAbstractItemView::NoEditTriggers);
        input_->setHorizontalHeaderLabels({{},{},tr("Hrana"),{}});
        input_->verticalHeader()->hide();ui::install_reference_cell_delegate(input_);
        for(int col:{0,1,3}){
            input_->horizontalHeader()->setSectionResizeMode(col,QHeaderView::Fixed);
            input_->setColumnWidth(col,col?34:28);
        }
        input_->horizontalHeader()->setSectionResizeMode(2,QHeaderView::Stretch);input_->setRowHeight(0,34);
        auto* number=new QTableWidgetItem("1");number->setTextAlignment(Qt::AlignCenter);input_->setItem(0,0,number);
        input_->setCellWidget(0,1,ui::build_reference_row_indicator({}));
        auto* field=new ui::ReferenceCellItem;input_->setItem(0,2,field);field->setText(tr("Select a boundary edge…"));
        eye_=ui::build_reference_inspection_button(false,false,[this](bool){refresh();});
        input_->setCellWidget(0,3,ui::centered_cell_widget(eye_));
        connect(input_,&QTableWidget::cellClicked,this,[this](int,int col){if(col==2){active_=true;refresh();}});
        input_->setFixedHeight(input_->horizontalHeader()->sizeHint().height()+2*input_->frameWidth()+34);
        content_layout()->addWidget(input_);
        results_=new QTableWidget(5,3,this);results_->setObjectName("seamInspectionResults");
        results_->setHorizontalHeaderLabels({tr("Návaznost"),tr("Maximum difference"),tr("Edge parameter")});
        results_->setEditTriggers(QAbstractItemView::NoEditTriggers);
        results_->verticalHeader()->hide();
        results_->horizontalHeader()->setSectionResizeMode(0,QHeaderView::Stretch);
        results_->horizontalHeader()->setSectionResizeMode(1,QHeaderView::ResizeToContents);
        results_->horizontalHeader()->setSectionResizeMode(2,QHeaderView::ResizeToContents);
        const QStringList labels{tr("G0 · Position"),tr("G1 · Tangent plane"),tr("G2 · Curvature"),
            QStringLiteral("G3 · dκ/ds"),QStringLiteral("G4 · d²κ/ds²")};
        for(int i=0;i<5;++i){
            results_->setRowHeight(i,32);results_->setItem(i,0,new QTableWidgetItem(labels[i]));
            for(int j:{1,2}){auto* cell=new QTableWidgetItem(QStringLiteral("—"));
                cell->setTextAlignment(Qt::AlignRight|Qt::AlignVCenter);results_->setItem(i,j,cell);}
        }
        results_->setFixedHeight(results_->horizontalHeader()->sizeHint().height()+2*results_->frameWidth()+160);
        content_layout()->addWidget(results_);
        auto* hint=new QLabel(tr("Samples at %1 edge parameters. Check lower orders first. Peaks between samples may be larger.")
            .arg(kernel::SeamInspection::station_count),this);
        hint->setWordWrap(true);content_layout()->addWidget(hint);
        status_=new QLabel(tr("Select a single edge shared by two faces of the active body."),this);
        status_->setWordWrap(true);content_layout()->addWidget(status_);
        set_initial_size({660,0});refresh();
    }
    bool active()const{return active_;}
    bool inspected()const{return edge.valid()&&eye_->isChecked();}
    void end_entry(){active_=false;refresh();}
    void select_edge(const kernel::EdgeReference& ref,const QString& label) {
        if(!active_)return;
        edge=ref;active_=false;
        auto* cell=static_cast<ui::ReferenceCellItem*>(input_->item(0,2));
        cell->set_reference(QString::fromStdString(ref.owner_id+":"+ref.semantic_key));cell->setText(label);
        {const QSignalBlocker block(eye_);eye_->setEnabled(true);eye_->setChecked(true);}
        refresh();
        for(int i=0;i<5;++i)for(int j:{1,2})results_->item(i,j)->setText(QStringLiteral("—"));
        try{
            const auto report=measure(edge);
            const auto unit=ui::document_unit(this,"Length","mm");
            const auto scale=document::length_unit_mm(unit.toStdString());
            const QStringList suffix{unit,QStringLiteral("°"),unit+"⁻¹",unit+"⁻²",unit+"⁻³"};
            for(int i=0;i<5;++i){
                const auto& item=report.maxima[i];
                results_->item(i,1)->setText(QLocale().toString(item.difference*std::pow(scale,i-1),'g',6)+" "+suffix[i]);
                results_->item(i,2)->setText(QLocale().toString(100.*item.fraction,'f',3)+" %");
            }
            status_->clear();
        }catch(const std::exception& e){status_->setText(tr(e.what()));}
    }
};
}
