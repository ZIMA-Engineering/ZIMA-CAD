#include "pipe_study.hpp"
#include <zima/assembly/scene_reference_geometry.hpp>
#include <map>
#include <zima/ui/properties_subwindow.hpp>
#include <zima/workspace/pipe_route.hpp>
#include <QComboBox>
#include <QCheckBox>
#include <zima/workspace/assembly_fem_sources.hpp>
#include <QDoubleSpinBox>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>
#include <QSignalBlocker>
#include <format>

namespace zima::app {
namespace {
namespace hydraulic=workspace::pipe;
class PipeDialog final:public ui::PropertiesSubWindow {
    const workspace::Workspace& live;
    const std::string owner;
    QComboBox *source=new QComboBox,*fluid=new QComboBox;
    QDoubleSpinBox *rho{},*viscosity{},*roughness{};
    QTableWidget* table=new QTableWidget;
    QLabel* status=new QLabel;
    hydraulic::Model model;
    hydraulic::Result solution;
    QCheckBox* fem=new QCheckBox(tr("Create FEM study with mean wall pressure per straight tube"));
    std::vector<std::size_t> ends;
    bool solved=false;
    using Error=hydraulic::Error;
    using Boundary=hydraulic::Boundary;
    using Study=document::CfdStudy;
    Study initial;
    bool restored=false;
    std::string id()const{return source->currentData().toString().toStdString();}
    QString number(double value)const{return locale().toString(value,'g',7);}
    QComboBox* kind(int r)const{return static_cast<QComboBox*>(table->cellWidget(r,1));}
    QDoubleSpinBox* value(int r)const{return static_cast<QDoubleSpinBox*>(table->cellWidget(r,2));}
    void invalidate(){
        if(!solved)return;
        solved=false;status->clear();
        for(int i=0;i<table->rowCount();++i)for(int j=3;j<7;++j)delete table->takeItem(i,j);
    }
    void explain(Error e){
        invalidate();
        status->setText(e==Error::Boundary?tr("Set at least one pressure per connected network. Check all ends."):
            e==Error::Characteristic?tr("Check FLOW_ZETA or FLOW_KV on fittings. Air requires FLOW_ZETA."):
            e==Error::AirRange?tr("Air outside the model range. Use |p| ≤ 5.066 kPa and speed below 103 m/s."):
            e==Error::Convergence?tr("The pipe network did not converge. Check conditions and units."):
            tr("Select a resolved route with round tubes and free ends. Check the fitting ports."));
    }
    void populate(){
        invalidate();table->setRowCount(0);ends.clear();model={};status->clear();
        try{
            const auto* state=live.open_assembly(owner);
            if(!state||id().empty())throw Error::Geometry;
            const auto& doc=state->session.document();
            const auto row=std::ranges::find(doc.frames,id(),&assembly::FrameDefinition::id);
            if(row==doc.frames.end())throw Error::Geometry;
            model=hydraulic::route_model(live,doc,*row,roughness->value());
            ends=model.ends();
            if(ends.size()<2)throw Error::Boundary;
        }catch(Error e){explain(e);return;}catch(const std::exception&){explain(Error::Geometry);return;}
        table->setRowCount(int(ends.size()));
        for(int i=0;i<table->rowCount();++i){
            const auto p=model.points[ends[i]];
            const auto coord=QStringLiteral("%1, %2, %3").arg(number(p.x),number(p.y),number(p.z));
            table->setItem(i,0,new QTableWidgetItem(coord));
            auto* mode=new QComboBox;
            mode->addItems({tr("Total pressure [Pa]"),tr("Flow [m³/h]"),tr("Speed [m/s]"),tr("Open to atmosphere")});
            table->setCellWidget(i,1,mode);
            auto* v=new QDoubleSpinBox;v->setRange(-1.e9,1.e9);v->setDecimals(6);
            if(i>0)mode->setCurrentIndex(3);
            v->setValue(i==0?100.:0.);v->setEnabled(!i);
            table->setCellWidget(i,2,v);
            connect(mode,&QComboBox::currentIndexChanged,this,[this,v](int type){v->setValue(0.);v->setEnabled(type!=3);invalidate();});
            connect(v,&QDoubleSpinBox::valueChanged,this,[this]{invalidate();});
        }
    }
    bool calculate(){
        if(solved)return true;
        if(ends.size()<2)return false;
        try{
            auto& net=model.net;
            for(int i=0;i<table->rowCount();++i){
                const auto type=static_cast<Boundary::Kind>(1+kind(i)->currentIndex());
                net.nodes.at(ends[i]).condition={type,value(i)->value()/(type==Boundary::Flow?3600.:1.)};
            }
            for(auto& e:net.edges)e.roughness=roughness->value()*.001;
            const hydraulic::Fluid medium{rho->value(),viscosity->value()*.001,fluid->currentIndex()==1};
            solution=hydraulic::solve(net,medium);
            const auto& result=solution;
            std::vector<double> flow(net.nodes.size()),area(net.nodes.size());
            double net_flow=0.;
            for(std::size_t j=0;j<net.edges.size();++j){
                const auto& e=net.edges[j];
                flow[e.a]+=result.flow[j];flow[e.b]-=result.flow[j];area[e.a]=area[e.b]=e.area();
            }
            for(int i=0;i<table->rowCount();++i){
                const auto end=ends[i];
                const auto q=flow[end],speed=q/area[end],total=result.total[end];
                net_flow+=q;
                int col=3;
                for(auto x:{total,total-.5*medium.density*speed*speed,q*3600.,speed}){
                    auto* cell=new QTableWidgetItem(number(x));cell->setTextAlignment(Qt::AlignRight|Qt::AlignVCenter);
                    table->setItem(i,col++,cell);
                }
            }
            solved=true;
            status->setText(tr("Flow balance: %1 m³/h · %2 iterations").arg(number(net_flow*3600.)).arg(result.iterations));
            return true;
        }catch(Error e){explain(e);}catch(const std::exception&){explain(Error::Geometry);}
        return false;
    }
    // Transfer only a frozen pressure load. Supports, bonds and subsequent
    // hydraulic changes remain explicit decisions of the structural engineer.
    assembly::FemStudy pressure_snapshot()const{
        using namespace kernel;
        const auto& doc=live.open_assembly(owner)->session.document();
        const auto route=std::ranges::find(doc.frames,id(),&assembly::FrameDefinition::id);
        if(route==doc.frames.end()||!route->route)throw Error::Geometry;
        const auto& runs=route->route->runs;
        const auto bodies=workspace::assembly_fem_published_bodies(live,owner);
        // FEM publishes the occurrence path on each reference but keeps its
        // analytic surface in Part coordinates. Transform only Route supports.
        std::map<std::string,const workspace::AssemblyFemPublishedBody*> selected;
        for(const auto& part:route->positions)
            selected.emplace(assembly::InstancePath{}.child(part.occurrence).encoded(),nullptr);
        ViewerReferenceGeometry local;
        for(const auto& body:bodies){
            const auto slot=selected.find(body.source.instance_path);
            if(slot==selected.end())continue;
            if(slot->second)throw Error::Geometry;
            slot->second=&body;
            local.triangle_references.append_transformed(body.geometry->mesh.triangle_references,[](auto&){});
        }
        auto supports=assembly::scene_reference_geometry(doc,std::move(local));
        std::map<std::string,std::vector<FaceReference>> cylinders;
        supports.triangle_references.transform_records([&](const FaceReference& ref){
            if(ref.surface&&ref.valid()&&ref.surface->kind==SurfaceGeometry::Kind::Cylinder)
                cylinders[ref.instance_path].push_back(ref);
        });
        assembly::FemStudy study;
        study.name=(source->currentText()+" · "+tr("Pressure")).toStdString();
        int serial=1;
        const auto base=study.name;
        while(std::ranges::find(doc.fem_studies,study.name,&assembly::FemStudy::name)!=doc.fem_studies.end())
            study.name=base+" "+std::to_string(++serial);
        for(const auto& part:route->positions){
            const auto run=std::ranges::find_if(runs,[&](const auto& r){return part.segment.starts_with(r.occurrence+"/");});
            if(run==runs.end()||run->arc.sweep!=0.)throw Error::Geometry;
            const auto axis=dimension_unit(dimension_sub(run->last,run->first));
            const auto station=[&](auto v){return dimension_dot(axis,dimension_sub(v,run->first));};
            const double a=station(part.first),b=station(part.last);
            double sum=0.,length=0.;
            for(std::size_t j=0;j<model.spans.size();++j){
                const auto& span=model.spans[j];
                if(span.run!=std::size_t(run-runs.begin()))continue;
                const auto& e=model.net.edges[j];
                const auto lo=std::max(a,span.start_mm),hi=std::min(b,span.start_mm+1000*e.length);
                if(hi<=lo)continue;
                const double x=((lo+hi)*.5-span.start_mm)*.001;
                const auto q=solution.flow.at(j),speed=q/e.area();
                const hydraulic::Fluid fluid_data{rho->value(),viscosity->value()*.001,fluid->currentIndex()==1};
                const auto entry=hydraulic::loss({0,1,0.,e.bore,0.,span.zeta,span.kv},fluid_data,q);
                const auto friction=hydraulic::loss({0,1,x,e.bore,e.roughness},fluid_data,q);
                const auto z=.001*run->first.z+(.001*span.start_mm+x)*axis.z;
                const auto p=solution.total[e.a]+fluid_data.density*(9.80665*(model.net.nodes[e.a].elevation-z)-.5*speed*speed)
                    -entry-friction;
                sum+=(hi-lo)*p;length+=hi-lo;
            }
            if(!(length>0.))throw Error::Geometry;
            const auto path=assembly::InstancePath{}.child(part.occurrence).encoded();
            const auto* body=selected.at(path);
            if(!body)throw Error::Geometry;
            study.sources.push_back(body->source);
            const auto radius=500.*hydraulic::tube_bore(*run);
            auto& condition=study.conditions.emplace_back();
            condition.targets={body->source};
            auto& c=condition.definition;
            c.id=make_stable_id();c.name=(tr("Pressure")+" "+QString::number(study.conditions.size())).toStdString();
            c.pressure_MPa=std::abs(sum/length)*1.e-6;c.pressure_reversed=sum<0.;
            c.kind=document::FemConditionKind::Pressure;c.region=document::FemRegionKind::Surface;
            c.placement.reference_valid=true;
            for(const auto& ref:cylinders[path]){
                const auto& s=*ref.surface;
                if(s.kind!=SurfaceGeometry::Kind::Cylinder||std::abs(s.radius-radius)>1.e-6||
                    std::abs(dimension_dot(axis,s.axis))<1.-1.e-10)continue;
                const auto off=dimension_cross(dimension_sub(s.origin,run->first),axis);
                if(dimension_dot(off,off)>1.e-10)continue;
                document::FemRegionReference r{ref.owner_id,ref.semantic_key,path};
                if(std::ranges::find(c.references,r)==c.references.end())c.references.push_back(r);
            }
            if(c.references.empty())throw Error::Geometry;
        }
        assembly::validate_fem_study(study);
        return study;
    }
    bool submit() override {
        if(restored&&!fem->isChecked()){
            auto next=initial;store(next);
            if(next==initial&&source->currentIndex()>=0)return true;
        }
        if(!calculate())return false;
        if(fem->isChecked()){
            try{snapshot=pressure_snapshot();}
            catch(...){
                status->setText(tr("FEM transfer requires straight tubes with identifiable inner cylindrical faces."));
                return false;
            }
        }
        return true;
    }
public:
    std::optional<assembly::FemStudy> snapshot;
    PipeDialog(QWidget* parent,const workspace::Workspace& ws)
        :PropertiesSubWindow(tr("Pipe network (1D)"),parent),live(ws),owner(ws.active_document_id()){
        setObjectName("pipeNetworkDialog");setAttribute(Qt::WA_DeleteOnClose);
        setProperty("expandBottomTable",true);set_initial_size({1040,480});
        auto* body=content_layout();
        auto* top=new QHBoxLayout;body->addLayout(top);
        source->setObjectName("pipeRoute");fluid->setObjectName("pipeFluid");
        const auto& doc=live.open_assembly(owner)->session.document();
        int i=0;
        for(const auto& route:doc.frames){
            ++i;if(route.route)source->addItem(tr("Route %1").arg(i),QString::fromStdString(route.id));
        }
        top->addWidget(new QLabel(tr("Route")));top->addWidget(source,1);
        fluid->addItems({tr("Liquid"),tr("Air")});top->addWidget(fluid);
        auto* props=new QHBoxLayout;body->addLayout(props);
        const auto spin=[&](const QString& name,const QString& unit,double minimum,double value){
            auto* box=new QDoubleSpinBox;box->setObjectName(name);
            box->setDecimals(6);box->setRange(minimum,1.e6);box->setValue(value);
            props->addWidget(new QLabel(unit));props->addWidget(box,1);
            connect(box,&QDoubleSpinBox::valueChanged,this,[this]{invalidate();});
            return box;
        };
        rho=spin("pipeDensity",tr("Density [kg/m³]"),1.e-6,998.2);
        viscosity=spin("pipeViscosity",tr("Viscosity [mPa·s]"),1.e-6,1.002);
        roughness=spin("pipeRoughness",tr("Roughness [mm]"),0.,.01);
        auto* help=new QLabel(tr("Steady flow, constant density. Pressures relative to atmosphere. Positive values enter the route. Z points up."));
        help->setWordWrap(true);body->addWidget(help);
        table->setObjectName("pipeEnds");table->setColumnCount(7);
        table->setHorizontalHeaderLabels({QStringLiteral("XYZ [mm]"),tr("Boundary condition"),tr("Value"),
            tr("Total [Pa]"),tr("Static [Pa]"),tr("Flow [m³/h]"),tr("Speed [m/s]")});
        table->setEditTriggers(QAbstractItemView::NoEditTriggers);
        table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
        table->horizontalHeader()->setSectionResizeMode(1,QHeaderView::ResizeToContents);
        table->horizontalHeader()->setMinimumSectionSize(108);
        table->verticalHeader()->setDefaultSectionSize(33);
        body->addWidget(table,1);
        fem->setObjectName("pipeFem");body->addWidget(fem);
        auto* row=new QHBoxLayout;body->addLayout(row);
        auto* solve=new QPushButton(tr("Calculate"));solve->setObjectName("pipeCalculate");
        row->addWidget(solve);status->setWordWrap(true);status->setObjectName("pipeStatus");row->addWidget(status,1);
        connect(solve,&QPushButton::clicked,this,[this]{calculate();});
        connect(fluid,&QComboBox::currentIndexChanged,this,[this](int index){
            invalidate();rho->setValue(index?1.204:998.2);viscosity->setValue(index?.0181:1.002);
        });
        connect(source,&QComboBox::currentIndexChanged,this,[this]{populate();});
        populate();
    }
    void store(Study& study)const{
        study.source=id();
        auto& settings=study.settings;
        settings.clear();settings["medium"]=fluid->currentIndex()?"air":"liquid";
        for(auto* field:{rho,viscosity,roughness})settings[field->objectName().toStdString()]=std::format("{}",field->value());
        for(int i=0;i<table->rowCount();++i){
            const auto& key=model.keys.at(ends.at(i));
            settings[key+"/type"]=std::to_string(kind(i)->currentIndex());
            settings[key+"/value"]=std::format("{}",value(i)->value());
        }
    }
    void restore(const Study& study){
        const auto& settings=study.settings;
        source->setCurrentIndex(source->findData(QString::fromStdString(study.source)));
        if(source->currentIndex()<0)return;
        try{
            const auto read=[&](const std::string& key){
                bool ok=false;const auto v=QString::fromStdString(settings.at(key)).toDouble(&ok);
                if(!ok||!std::isfinite(v))throw Error::Boundary;
                return v;
            };
            fluid->setCurrentIndex(settings.at("medium")=="air"?1:0);
            for(auto* field:{rho,viscosity,roughness})field->setValue(read(field->objectName().toStdString()));
            for(int i=0;i<table->rowCount();++i){
                const auto& key=model.keys.at(ends.at(i));
                kind(i)->setCurrentIndex(int(read(key+"/type")));
                value(i)->setValue(read(key+"/value"));
            }
            initial=study;restored=true;
        }catch(...){explain(Error::Boundary);}
    }
};
}
const assembly::FemStudy* pipe_pressure_study(QDialog* dialog){
    auto* pipe=dynamic_cast<PipeDialog*>(dialog);
    return pipe&&pipe->snapshot?&*pipe->snapshot:nullptr;
}
QDialog* make_pipe_study(QWidget* parent,const workspace::Workspace& live){return new PipeDialog(parent,live);}
void pipe_settings(QDialog& dialog,document::CfdStudy& study,bool restore){
    auto& pipe=dynamic_cast<PipeDialog&>(dialog);
    if(restore)pipe.restore(study);else pipe.store(study);
}
} // namespace zima::app
