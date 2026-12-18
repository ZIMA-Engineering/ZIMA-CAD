#include "motion_program_dialog.hpp"
#include <zima/assembly/mechanism_point_attachment.hpp>
#include <zima/kernel/placement_route.hpp>
#include <zima/ui/reference_cell.hpp>
#include <QComboBox>
#include <QCheckBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QSpinBox>
#include <QGridLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>

namespace zima::app {
namespace {
using namespace assembly;
using Commit=std::function<void(std::optional<MechanismProgram>)>;
using Choices=std::vector<std::pair<QString,std::string>>;
class ProgramDialog final : public ui::PropertiesSubWindow {
    MechanismProgram value;
    const bool had_program;
    Commit commit;
    Choices fixed;
    std::map<std::string,Choices> positions;
    QTableWidget* grid{};
    QComboBox *point{},*start{},*target{},*path{},*curve{},*units{},*arrival{};
    QDoubleSpinBox *timing{},*dwell{},*tolerance{},*x{},*y{},*z{};
    QSpinBox* laps{};
    QCheckBox *reverse{},*hold{};
    QPushButton *up{},*down{},*remove{};
    QWidget* details{};
    bool loading{};
    int active=-1,ordered=-1;

    static void select(QComboBox* box,const std::string& id) {
        const auto key=QString::fromStdString(id);
        int i=box->findData(key);
        if(i<0&&!id.empty()) {
            i=box->count();
            box->addItem(tr("Unresolved connection"),key);
        }
        box->setCurrentIndex(i);
    }
    static std::string key(QComboBox* box) {return box->currentData().toString().toStdString();}
    QString caption(const std::string& id) const {
        const auto i=start->findData(QString::fromStdString(id));
        return i<0?tr("Unresolved connection"):start->itemText(i);
    }
    void targets() {
        loading=true;
        start->clear();target->clear();
        start->addItem(tr("Construction position"),QString(""));
        for(const auto* values:{&fixed,&positions[value.point_id]})
            for(const auto& [label,id]:*values)for(auto* box:{start,target})
                box->addItem(label,QString::fromStdString(id));
        select(start,value.start_id);
        loading=false;
    }
    void buttons_state() {
        const int n=int(value.steps.size());
        up->setEnabled(ordered>0);
        down->setEnabled(ordered>=0&&ordered+1<n);
        remove->setEnabled(active>=0);
        details->setEnabled(active>=0);
        // Removing the final step of an existing program is a pending deletion.
        buttons()->button(QDialogButtonBox::Ok)->setEnabled(n>0||had_program);
    }
    void summary(int row) {
        if(row<0||row>=int(value.steps.size()))return;
        const auto& s=value.steps[row];
        const QString values[]={caption(row?value.steps[row-1].target_id:value.start_id),caption(s.target_id),
            path->itemText(path->findData(QString::fromStdString(s.path))),
            locale().toString(s.timing,'g',8)+(s.by_speed?" mm/s":" s"),
            arrival->itemText(arrival->findData(QString::fromStdString(s.arrival)))};
        for(int i=0;i<5;++i)grid->item(row,i+1)->setText(values[i]);
    }
    void enabled() {
        const bool route=key(path)=="curve",stop=key(arrival)=="stop";
        curve->setEnabled(route);reverse->setEnabled(route);laps->setEnabled(route);
        units->setEnabled(key(path)!="joints");
        dwell->setEnabled(stop);
        tolerance->setEnabled(key(arrival)=="blend");
    }
    void load(int i) {
        if(loading)return;
        active=i;
        buttons_state();
        if(i<0)return;
        loading=true;
        const auto& s=value.steps.at(i);
        select(target,s.target_id);select(path,s.path);
        select(curve,s.curve_id.empty()?std::string{}:s.curve_id+"\n"+s.sketch_entity_id);
        laps->setValue(s.laps);reverse->setChecked(s.reverse);
        units->setCurrentIndex(s.by_speed?1:0);timing->setValue(s.timing);
        select(arrival,s.arrival);dwell->setValue(s.dwell);tolerance->setValue(s.tolerance);
        hold->setChecked(s.keep_orientation);x->setValue(s.offset.x);y->setValue(s.offset.y);z->setValue(s.offset.z);
        enabled();
        loading=false;
    }
    void changed() {
        if(loading||active<0)return;
        loading=true;
        auto& s=value.steps[active];
        s.target_id=key(target);s.path=key(path);
        if(s.path=="joints")units->setCurrentIndex(0);
        s.by_speed=units->currentIndex()==1;s.timing=timing->value();
        s.arrival=key(arrival);
        s.dwell=s.arrival=="stop"?dwell->value():0.;
        s.tolerance=s.arrival=="blend"?tolerance->value():0.;
        s.keep_orientation=hold->isChecked();s.offset={x->value(),y->value(),z->value()};
        s.curve_id.clear();s.sketch_entity_id.clear();s.reverse=false;s.laps=0;
        if(s.path=="curve") {
            if(curve->currentIndex()<0&&curve->count())curve->setCurrentIndex(0);
            const auto v=key(curve);const auto sep=v.find('\n');
            s.curve_id=v.substr(0,sep);
            if(sep!=std::string::npos)s.sketch_entity_id=v.substr(sep+1);
            s.reverse=reverse->isChecked();s.laps=laps->value();
        }
        enabled();summary(active);summary(active+1);
        loading=false;
    }
    void rebuild(int focus) {
        loading=true;
        grid->setRowCount(0);grid->setRowCount(int(value.steps.size()));
        for(int i=0;i<grid->rowCount();++i) {
            auto* order=new QCheckBox(grid);order->setChecked(i==ordered);
            grid->setCellWidget(i,0,order);
            connect(order,&QCheckBox::clicked,this,[this,i](bool checked) {
                if(ordered>=0&&ordered!=i)static_cast<QCheckBox*>(grid->cellWidget(ordered,0))->setChecked(false);
                ordered=checked?i:-1;buttons_state();
            });
            for(int j=1;j<6;++j)grid->setItem(i,j,new QTableWidgetItem);
            summary(i);
        }
        if(focus>=0)grid->setCurrentCell(focus,2);
        loading=false;load(focus);
    }
    void move_row(int offset) {
        if(ordered<0||ordered+offset<0||ordered+offset>=int(value.steps.size()))return;
        std::swap(value.steps[ordered],value.steps[ordered+offset]);
        ordered+=offset;rebuild(ordered);
    }
    bool submit() override {
        try {
            if(value.steps.empty())commit(std::nullopt);
            else {validate_motion_program(value);commit(value);}
            return true;
        }catch(const std::exception&){show_submission_error(tr("Check the program targets, path and timing."));return false;}
    }
public:
    ProgramDialog(QWidget* parent,const AssemblyDocument& doc,const PlanarMechanismDefinition& m,Commit save)
        :PropertiesSubWindow(tr("Motion program"),parent),value(m.program.value_or(MechanismProgram{})),
         had_program(m.program.has_value()),commit(std::move(save)) {
        setAttribute(Qt::WA_DeleteOnClose);setObjectName("motionProgramDialog");
        setProperty("expandBottomTable",true);
        auto* top=new QGridLayout;
        content_layout()->addLayout(top);
        point=new QComboBox(this);point->setObjectName("programPoint");
        start=new QComboBox(this);start->setObjectName("programStart");
        top->addWidget(new QLabel(tr("Tracked point"),this),0,0);top->addWidget(point,0,1);
        top->addWidget(new QLabel(tr("Start target"),this),0,2);top->addWidget(start,0,3);
        top->setColumnStretch(1,1);top->setColumnStretch(3,1);
        details=new QWidget(this);
        auto* form=new QGridLayout(details);
        form->setContentsMargins(0,0,0,0);
        const auto combo=[&](const QString& name,int row,int col,const char* object) {
            auto* box=new QComboBox(details);box->setObjectName(object);
            box->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
            form->addWidget(new QLabel(name,details),row,col);form->addWidget(box,row,col+1);
            return box;
        };
        target=combo(tr("Cíl"),0,0,"programTarget");path=combo(tr("Dráha"),0,2,"programPath");
        path->addItem(tr("Úsečka"),"line");path->addItem(tr("Coordinated joints"),"joints");path->addItem(tr("Křivka"),"curve");
        curve=combo(tr("Křivka"),1,0,"programCurve");
        for(const auto& c:doc.constructions) {
            if(c.suppressed||!c.reference_valid)continue;
            const auto label=QString::fromStdString(c.name);
            if(c.kind==document::ConstructionKind::Curve3D)curve->addItem(label,QString::fromStdString(c.id+"\n"));
            if(c.kind!=document::ConstructionKind::Point)continue;
            if(mechanism_contains_point(m,c)) {
                point->addItem(label,QString::fromStdString(c.id));
                const auto* part=doc.find_occurrence(*mechanism_point_occurrence(c));
                if(part)for(const auto& p:part->positions)
                    positions[c.id].emplace_back(QString::fromStdString(part->name+" / "+p.name),"position:"+p.id);
            } else fixed.emplace_back(label,c.id);
        }
        for(const auto& sketch:doc.sketches) {
            const auto* owner=doc.find_sketch_container(sketch.owner_container_id);
            if(sketch.suppressed||!owner||owner->suppressed||!owner->placement.reference_valid)continue;
            try {
                const auto geometry=sketch.placement_reference_geometry();
                std::set<std::string> seen;
                int n=0;
                for(const auto& e:geometry.edges) {
                    const auto& member=e.reference.semantic_key;
                    if(!kernel::is_placement_route_member(member)||seen.contains(member))continue;
                    const auto route=kernel::placement_route_key(member);
                    const auto pieces=kernel::placement_route_pieces(geometry.edges,sketch.id,route,{});
                    if(pieces.empty())continue;
                    for(const auto& piece:pieces) {
                        auto name=piece.edge->reference.semantic_key;
                        if(name.starts_with(kernel::placement_evaluated_prefix))name.erase(0,kernel::placement_evaluated_prefix.size());
                        seen.insert(name);
                    }
                    curve->addItem(QString::fromStdString(sketch.name)+" / "+tr("Celá dráha")+" "+QString::number(++n),
                        QString::fromStdString(sketch.id+"\n"+route));
                }
            }catch(const std::exception&){continue;}
        }
        if(!point->count()) {
            auto* hint=new QLabel(tr("Create a Point attached to one arm, then evaluate constraints to use it as a drag handle."),this);
            hint->setWordWrap(true);
            top->addWidget(hint,1,0,1,4);
        }
        if(value.point_id.empty())value.point_id=key(point);
        select(point,value.point_id);targets();
        reverse=new QCheckBox(tr("Obrátit"),details);form->addWidget(reverse,1,2);
        laps=new QSpinBox(details);laps->setRange(0,1000);form->addWidget(laps,1,3);
        form->addWidget(new QLabel(tr("Extra turns"),details),1,4);
        const auto number=[&](int row,int col,double min,const char* object) {
            auto* box=new QDoubleSpinBox(details);box->setObjectName(object);box->setDecimals(8);box->setRange(min,1e9);
            box->setKeyboardTracking(false);form->addWidget(box,row,col);return box;
        };
        units=combo(tr("Timing"),2,0,"programUnits");units->addItems({tr("Duration (s)"),tr("Speed (mm/s)")});
        timing=number(2,2,1e-8,"programTiming");
        arrival=combo(tr("Arrival"),3,0,"programArrival");
        arrival->addItem(tr("Exact stop"),"stop");arrival->addItem(tr("Pass through"),"pass");arrival->addItem(tr("Blend"),"blend");
        form->addWidget(new QLabel(tr("Wait (s)"),details),3,2);dwell=number(3,3,0,"programWait");
        form->addWidget(new QLabel(tr("Tolerance (mm)"),details),3,4);tolerance=number(3,5,0,"programTolerance");
        hold=new QCheckBox(tr("Keep orientation"),details);form->addWidget(hold,0,4,1,2);
        form->addWidget(new QLabel(tr("Target offset XYZ (mm)"),details),4,0);
        x=number(4,1,-1e9,"programX");y=number(4,2,-1e9,"programY");z=number(4,3,-1e9,"programZ");
        content_layout()->addWidget(details);
        grid=new QTableWidget(0,6,this);grid->setObjectName("programSteps");
        grid->setHorizontalHeaderLabels({"",tr("From target"),tr("Cíl"),tr("Dráha"),tr("Timing"),tr("Arrival")});
        grid->setSelectionBehavior(QAbstractItemView::SelectRows);
        grid->setSelectionMode(QAbstractItemView::SingleSelection);
        grid->setEditTriggers(QAbstractItemView::NoEditTriggers);
        grid->verticalHeader()->setSectionResizeMode(QHeaderView::Fixed);
        grid->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
        grid->horizontalHeader()->setSectionResizeMode(0,QHeaderView::Fixed);grid->setColumnWidth(0,32);
        content_layout()->addWidget(grid,1);
        auto* actions=new QHBoxLayout;
        auto* add=new QPushButton(tr("Add step"),this);add->setObjectName("programAdd");
        add->setEnabled(point->count()>0&&target->count()>0);
        remove=new QPushButton(tr("Remove"),this);remove->setObjectName("programRemove");
        up=new QPushButton(ui::reference_arrow_icon(Qt::UpArrow),tr("Nahoru"),this);
        down=new QPushButton(ui::reference_arrow_icon(Qt::DownArrow),tr("Dolů"),this);
        actions->addWidget(add);actions->addWidget(remove);actions->addStretch();actions->addWidget(up);actions->addWidget(down);
        content_layout()->addLayout(actions);
        connect(up,&QPushButton::clicked,this,[this]{move_row(-1);});
        connect(down,&QPushButton::clicked,this,[this]{move_row(1);});
        connect(add,&QPushButton::clicked,this,[this] {
            auto& step=value.steps.emplace_back();
            if(target->count())step.target_id=target->itemData(0).toString().toStdString();
            rebuild(int(value.steps.size())-1);
        });
        connect(remove,&QPushButton::clicked,this,[this] {
            if(active<0)return;
            value.steps.erase(value.steps.begin()+active);ordered=-1;
            rebuild(std::min(active,int(value.steps.size())-1));
        });
        connect(grid,&QTableWidget::currentCellChanged,this,[this](int row,int,int,int){load(row);});
        connect(point,&QComboBox::currentIndexChanged,this,[this,add] {
            value.point_id=key(point);targets();add->setEnabled(target->count()>0);rebuild(active);
        });
        connect(start,&QComboBox::currentIndexChanged,this,[this] {
            if(!loading){value.start_id=key(start);summary(0);}
        });
        for(auto* box:{target,path,curve,units,arrival})connect(box,&QComboBox::currentIndexChanged,this,[this]{changed();});
        for(auto* box:{timing,dwell,tolerance,x,y,z})connect(box,&QDoubleSpinBox::valueChanged,this,[this]{changed();});
        for(auto* box:{reverse,hold})connect(box,&QCheckBox::toggled,this,[this]{changed();});
        connect(laps,&QSpinBox::valueChanged,this,[this]{changed();});
        rebuild(value.steps.empty()?-1:0);
        set_initial_size({930,700});
    }
};
}
ui::PropertiesSubWindow* make_motion_program_dialog(QWidget* parent,const AssemblyDocument& doc,
    const PlanarMechanismDefinition& m,Commit commit) {
    return new ProgramDialog(parent,doc,m,std::move(commit));
}
}
