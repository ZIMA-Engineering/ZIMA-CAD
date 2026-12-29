#pragma once
#include <zima/ui/properties_subwindow.hpp>
#include <zima/ui/reference_cell.hpp>
#include <zima/ui/unit_spin_box.hpp>
#include <zima/ui/numeric_value_lock.hpp>
#include <zima/document/surface_thicken.hpp>
#include <zima/kernel/panel_hem.hpp>
#include <QTableWidget>
#include <QVBoxLayout>
#include <QHeaderView>
#include <QLineEdit>
#include <QLabel>
#include <QFormLayout>
#include <QComboBox>
#include <QToolButton>
#include <QPushButton>
#include <QPainter>
#include <QPainterPath>
#include <QMouseEvent>
#include <QSignalBlocker>

namespace zima::app {
inline QStringList panel_hem_stages() {
    return {QObject::tr("1 · Open"),QObject::tr("2 · Pre-hem"),QObject::tr("3 · Closed")};
}

// Section-only draft. A change of stage never builds a temporary solid.
class HemSections final:public QWidget {
public:
    HemSections(const document::SurfaceThickenParameters& input,QComboBox* stage,QWidget* parent)
        :QWidget(parent),input_(input),stage_(stage) {
        setObjectName("panelHemSections");
        setFixedHeight(118);
        setEnabled(stage_->isEnabled());
        if(isEnabled())setCursor(Qt::PointingHandCursor);
    }
private:
    const document::SurfaceThickenParameters& input_;
    QComboBox* stage_;
    int pressed_=-1;
    int section_at(QPointF p)const {
        if(width()<84||!QRectF(rect()).contains(p))return -1;
        return std::min(2,static_cast<int>(3.*p.x()/width()));
    }
    void mousePressEvent(QMouseEvent* event)override{
        if(event->button()!=Qt::LeftButton)return QWidget::mousePressEvent(event);
        pressed_=section_at(event->position());
    }
    void mouseReleaseEvent(QMouseEvent* event)override{
        if(event->button()!=Qt::LeftButton)return QWidget::mouseReleaseEvent(event);
        const int chosen=pressed_;
        pressed_=-1;
        if(chosen>=0&&stage_->isEnabled()&&chosen==section_at(event->position()))
            stage_->setCurrentIndex(chosen);
    }
    static QPainterPath outline(const std::vector<kernel::HemSpan>& spans) {
        QPainterPath path;
        path.moveTo(spans.front().first.x,-spans.front().first.y);
        for(const auto& s:spans){
            if(!s.arc_mid){path.lineTo(s.last.x,-s.last.y);continue;}
            const auto a=s.first,b=*s.arc_mid,c=s.last;
            const double x=b.x-a.x,y=b.y-a.y,u=c.x-a.x,v=c.y-a.y;
            const double det=2*(x*v-y*u);
            if(std::abs(det)<1.e-14){path.lineTo(c.x,-c.y);continue;}
            const double X=a.x+((x*x+y*y)*v-(u*u+v*v)*y)/det;
            const double Y=a.y+((u*u+v*v)*x-(x*x+y*y)*u)/det;
            const double r=std::hypot(a.x-X,a.y-Y);
            const auto angle=[&](auto p){return std::atan2(p.y-Y,p.x-X)*180/std::numbers::pi;};
            double sweep=angle(c)-angle(a);
            if(sweep*det<0)sweep+=std::copysign(360.,det);
            path.arcTo(X-r,-Y-r,2*r,2*r,angle(a),sweep);
        }
        return path;
    }
    void paintEvent(QPaintEvent*)override{
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        const double cell=width()/3.;
        if(cell<28.)return;
        auto h=*input_.hem;
        for(int i=1;i<=3;++i) {
            const QRectF box((i-1)*cell+2.,2.,cell-4.,height()-4.);
            const auto color=palette().color(i==h.stage?QPalette::Highlight:QPalette::Text);
            painter.setPen(color);
            if(i==h.stage)painter.drawRoundedRect(box,4.,4.);
            painter.drawText(box.adjusted(0,0,0,-3),Qt::AlignHCenter|Qt::AlignBottom,QString::number(i));
            auto variant=h;variant.stage=i;
            try {
                auto path=outline(kernel::panel_hem_section(variant,input_.thickness));
                path.addRect(0.,-input_.thickness,1.1*h.developed,input_.thickness);
                const auto bounds=path.boundingRect();
                const double ratio=std::min((cell-24)/bounds.width(),(height()-44)/bounds.height());
                painter.save();
                painter.translate(box.center().x(),box.center().y()-9);
                painter.scale(ratio,ratio);painter.translate(-bounds.center());
                painter.setPen(QPen(color,0));painter.drawPath(path);
                painter.restore();
            }catch(const std::invalid_argument&){painter.drawText(box,Qt::AlignCenter,QStringLiteral("×"));}
        }
    }
};

class PanelHemDialog final:public ui::PropertiesSubWindow {
public:
    document::HistoryContainer pending;
    std::function<void()> changed;
    std::function<QString(int)> label;
    PanelHemDialog(document::HistoryContainer initial,std::function<void(document::HistoryContainer)> commit,QWidget* parent)
        :PropertiesSubWindow(tr("Panel hem"),parent),pending(std::move(initial)),commit_(std::move(commit)) {
        setObjectName("panelHemDialog");setAttribute(Qt::WA_DeleteOnClose);setProperty("originSelectionBound",true);
        auto& input=pending.surface_thicken;
        auto& hem=*input.hem;
        auto* name=new QLineEdit(QString::fromStdString(pending.name),this);
        auto* top=new QFormLayout;content_layout()->addLayout(top);
        top->addRow(tr("Název"),name);
        connect(name,&QLineEdit::textChanged,this,[this](const auto& text){pending.name=text.toStdString();});
        table_=new QTableWidget(2,5,this);table_->setObjectName("panelHemReferences");
        table_->setHorizontalHeaderLabels({{},{},{},tr("Reference"),{}});
        table_->verticalHeader()->hide();table_->setSelectionMode(QAbstractItemView::NoSelection);
        table_->setEditTriggers(QAbstractItemView::NoEditTriggers);ui::install_reference_cell_delegate(table_);
        for(int col:{0,1,4}){
            table_->horizontalHeader()->setSectionResizeMode(col,QHeaderView::Fixed);
            table_->setColumnWidth(col,col==0?28:34);
        }
        table_->horizontalHeader()->setSectionResizeMode(2,QHeaderView::ResizeToContents);
        table_->horizontalHeader()->setSectionResizeMode(3,QHeaderView::Stretch);
        for(int i=0;i<2;++i){
            table_->setRowHeight(i,34);
            auto* number=new QTableWidgetItem(QString::number(i+1));number->setTextAlignment(Qt::AlignCenter);
            table_->setItem(i,0,number);
            auto* indicator=ui::build_reference_row_indicator([this,i]{
                auto& input=pending.surface_thicken;
                if(i==0){input.face={};inspect_[0]=false;}
                // The rail is only defined on the selected skin.
                input.hem->edge={};inspect_[1]=false;
                active_=input.face.valid()?1:0;
                notify();
            });
            if(auto* remove=indicator->findChild<QPushButton*>())
                remove->setToolTip(i?tr("Odebrat vybranou hranu"):tr("Clear the selected face and its boundary edge"));
            table_->setCellWidget(i,1,indicator);
            table_->setItem(i,2,new QTableWidgetItem(i?tr("Hrana"):tr("Plocha")));
            table_->setItem(i,3,new ui::ReferenceCellItem);
            eyes_[i]=ui::build_reference_inspection_button(false,false,[this,i](bool on){inspect_[i]=on;notify();});
            table_->setCellWidget(i,4,ui::centered_cell_widget(eyes_[i]));
        }
        connect(table_,&QTableWidget::cellClicked,this,[this](int i,int col){
            if(col==3&&(i==0||pending.surface_thicken.face.valid())){active_=i;notify();}
        });
        table_->setFixedHeight(table_->horizontalHeader()->sizeHint().height()+2*table_->frameWidth()+68);
        content_layout()->addWidget(table_);
        auto* form=new QFormLayout;content_layout()->addLayout(form);
        auto* profile=new QComboBox(this);profile->setObjectName("panelHemProfile");
        profile->addItems({tr("Flat hem"),tr("Wedge hem"),tr("Rope hem")});
        profile->setCurrentIndex(static_cast<int>(hem.profile));form->addRow(tr("Hem section"),profile);
        auto* stage=new QComboBox(this);stage->setObjectName("panelHemStage");
        stage->addItems(panel_hem_stages());
        stage->setEnabled(!pending.value_locks.contains("hem_stage"));
        stage->setCurrentIndex(hem.stage-1);form->addRow(tr("Hem stage"),stage);
        preview_=new HemSections(input,stage,this);
        const auto numeric=[&](const QString& text,const char* key,double& value,bool angle=false){
            auto* spin=new ui::UnitDoubleSpinBox(angle?ui::InputQuantity::Angle:ui::InputQuantity::Length,this);
            spin->setObjectName(key);spin->setRange(.001,angle?134.999:1.e9);
            spin->setValue(value);form->addRow(text,spin);
            connect(spin,&QDoubleSpinBox::valueChanged,this,[this,destination=&value](double v){*destination=v;preview_->update();});
            return spin;
        };
        auto* gauge=numeric(tr("Tloušťka"),"panelHemThickness",input.thickness);
        ui::bind_numeric_value_lock(gauge,"thickness",pending.value_locks,[this]{notify();});
        numeric(tr("Developed hem length"),"hem_length",hem.developed);
        numeric(tr("Closed inside gap"),"hem_clearance",hem.clearance);
        auto* angle=numeric(tr("Opening angle"),"hem_angle",hem.opening,true);
        angle->setEnabled(hem.stage==1);
        connect(profile,&QComboBox::currentIndexChanged,this,[this](int index){
            pending.surface_thicken.hem->profile=static_cast<kernel::PanelHem::Profile>(index);preview_->update();
        });
        connect(stage,&QComboBox::currentIndexChanged,this,[this,angle](int index){
            pending.surface_thicken.hem->stage=index+1;angle->setEnabled(index==0);preview_->update();
        });
        content_layout()->addWidget(preview_);
        status_=new QLabel(this);status_->setWordWrap(true);content_layout()->addWidget(status_);
        if(input.face.valid())active_=hem.edge.valid()?-1:1;
        set_initial_size({580,0});refresh();
    }
    int active_row()const{return active_;}
    bool inspected(int row)const{return inspect_[row];}
    void set_face(const kernel::FaceReference& face){
        if(active_!=0||!face.valid())return;
        auto& input=pending.surface_thicken;
        if(input.face!=face){input.hem->edge={};inspect_[1]=false;}
        input.face=face;inspect_[0]=true;active_=input.hem->edge.valid()?-1:1;notify();
    }
    void set_edge(const kernel::EdgeReference& edge){
        if(active_!=1||!edge.valid())return;
        pending.surface_thicken.hem->edge=edge;inspect_[1]=true;active_=-1;notify();
    }
    void end_entry(){active_=-1;notify();}
    void refresh(){
        const auto& input=pending.surface_thicken;
        const auto show=[&](int i,const auto& reference){
            ui::set_reference_row_populated(table_->cellWidget(i,1),reference.valid());
            auto* item=static_cast<ui::ReferenceCellItem*>(table_->item(i,3));
            if(reference.valid()){
                item->set_reference(QString::fromStdString(reference.owner_id+":"+reference.semantic_key));
                item->setText(label?label(i):QString::fromStdString(reference.semantic_key));
                item->setToolTip(QString::fromStdString(reference.semantic_key));
            }else {item->clear_reference();item->setText(i?tr("Select a boundary edge…"):tr("Vyberte plochu…"));item->setToolTip({});}
            item->set_active_input(active_==i);item->set_inspected(inspect_[i]);
            const QSignalBlocker block(eyes_[i]);eyes_[i]->setEnabled(reference.valid());eyes_[i]->setChecked(inspect_[i]);
        };
        show(0,input.face);show(1,input.hem->edge);table_->viewport()->update();
        status_->setText(active_>=0?tr("Select the outer skin and one of its boundary edges."):QString{});
    }
private:
    bool submit()override{
        try{
            for(auto* spin:findChildren<QDoubleSpinBox*>())spin->interpretText();
            document::validate_surface_thicken_parameters(pending.surface_thicken);
            commit_(pending);
            return true;
        }catch(const std::exception& e){status_->setText(tr(e.what()));return false;}
    }
    void notify(){refresh();if(changed)changed();}
    std::function<void(document::HistoryContainer)> commit_;
    QTableWidget* table_{};QToolButton* eyes_[2]{};bool inspect_[2]{};
    QLabel* status_{};HemSections* preview_{};int active_{};
};
}
