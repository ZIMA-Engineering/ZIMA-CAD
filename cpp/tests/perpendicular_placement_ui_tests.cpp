#include <zima/ui/container_placement_section.hpp>
#include <zima/document/placement_surface.hpp>
#include <zima/document/placement_json.hpp>
#include <QApplication>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QTableWidget>
#include <QVBoxLayout>
#include <QTranslator>
#include <QJsonDocument>
#include <QJsonObject>
#include <QFile>
#include <QToolButton>
#include <iostream>
#include <filesystem>
using namespace zima;
namespace {
void check(bool value,const char* text){if(!value)throw std::runtime_error(text);}
void near(double a,double b){check(std::abs(a-b)<1e-8,"Widget distance equation failed");}
class Catalog final:public QTranslator {
public:
    QJsonObject rows;
    QString translate(const char*,const char* text,const char*,int) const override{return rows.value(QString::fromUtf8(text)).toString();}
    bool isEmpty()const override{return false;}
};
void verify(QApplication& application,const QString& language,bool dark) {
    std::cout<<"UI "<<language.toStdString()<<" dark="<<dark<<" setup\n";
    Catalog translator;const auto path=std::filesystem::path(__FILE__).parent_path().parent_path().parent_path()/"config/localization";
    QFile file(QString::fromStdWString((path/(language.toStdString()+".qt.json")).wstring()));
    check(file.open(QIODevice::ReadOnly),"Translation catalog missing");translator.rows=QJsonDocument::fromJson(file.readAll()).object();
    application.installTranslator(&translator);
    QPalette palette=application.palette();palette.setColor(QPalette::Window,dark?QColor(30,35,40):Qt::white);
    palette.setColor(QPalette::WindowText,dark?Qt::white:Qt::black);application.setPalette(palette);
    kernel::ViewerReferenceGeometry geometry;
    auto support=std::make_shared<kernel::SurfaceGeometry>();support->axis={0,0,1};
    geometry.triangle_references.push_back({"plane","face",{},support});
    for(unsigned i=0;i<3;++i) {
        kernel::ViewerEdge edge;edge.reference={i==0?"x":i==1?"y":"replacement","edge",{}};
        edge.exact_spline=kernel::BSplineGeometry{1,i==0?std::vector<kernel::Vec3>{{-100,0,0},{100,0,0}}:
            std::vector<kernel::Vec3>{{0,-100,0},{0,100,0}},{0,0,1,1},{1,1}};
        edge.points=edge.exact_spline->poles;geometry.edges.push_back(edge);
    }
    document::Placement resolved;
    resolved.references={{{},"plane","face",0,true},{{},"x","edge"},{{},"y","edge"}};
    for(auto& r:resolved.references)r.orientation_role="position_only";
    QWidget owner;owner.setAttribute(Qt::WA_DontShowOnScreen);auto* layout=new QVBoxLayout(&owner);
    ui::ContainerPlacementSection section(&owner,layout,true);
    section.set_surface_resolver([&](const auto& ref){return document::placement_surface(ref,geometry);});
    section.set_branch_geometry_resolver([&]() -> const auto& {return geometry;});
    section.initialize_from_references(resolved.references,{});section.initialize_numeric_values(resolved);
    section.set_translation_constraint_state(document::point_constraint_state(resolved.references,geometry,{}),{});
    unsigned updates=0;
    section.set_changed_callback([&] {
        auto p=section.numeric_placement();p.references=section.combined_references(3);
        check(document::resolve_placement(p,geometry),"Widget pending placement is invalid");resolved=p;++updates;
        section.set_translation_constraint_state(document::point_constraint_state(p.references,geometry,{p.x,p.y,p.z}),{p.x,p.y,p.z});
    });
    const auto type=[&](unsigned row){auto* widget=qobject_cast<QComboBox*>(section.reference_table()->cellWidget(row,2));check(widget,"Placement type widget missing");return widget;};
    const auto value=[&](unsigned row){auto* widget=qobject_cast<QDoubleSpinBox*>(section.reference_table()->cellWidget(row,3));check(widget,"Placement offset widget missing");return widget;};
    owner.resize(900,700);owner.show();application.processEvents();
    check(type(0)->currentText()==translator.rows.value("Vzdálenost").toString(),"Face type did not become Distance");
    for(unsigned i:{1u,2u}) {
        check(type(i)->currentText()==translator.rows.value("Na geometrii").toString(),"Direct edge type lost translation");
        check(type(i)->findData(5)>=0,"Exact edge does not offer Distance");
        type(i)->setCurrentIndex(type(i)->findData(5));application.processEvents();
        check(type(i)->currentText()==translator.rows.value("Vzdálenost").toString(),"Distance type lost translation");
        check(value(i)->isEnabled() && value(i)->suffix().contains("mm"),"Edge distance field unavailable or wrong units");
    }
    value(2)->setValue(-4.);
    std::cout<<"UI values\n";
    for(double d:{5.,0.,-3.,7.,0.,5.}) {value(1)->setValue(d);near(resolved.x,4);near(resolved.y,d);near(resolved.z,0);}
    const auto before=resolved;
    std::cout<<"UI inspection\n";
    auto* eye=section.reference_table()->cellWidget(1,4)->findChild<QToolButton*>();check(eye,"Shared inspection eye missing");
    const auto revision=updates;eye->click();eye->click();check(updates==revision&&resolved==before,"Inspection modified the pending placement");
    owner.resize(1100,1000);application.processEvents();near(value(1)->value(),5);near(value(2)->value(),-4);
    auto replacement=section.prepare_reference(2,{{},"replacement","edge"});
    std::cout<<"UI replacement\n";
    check(replacement.perpendicular_distance.has_value(),"Replacement lost perpendicular mode");
    check(section.set_reference(2,replacement,"Replacement",nullptr,false),"Distance replacement rejected");
    check(section.references()[2].perpendicular_distance.has_value(),"Assigned replacement lost perpendicular mode");
    type(2)->setCurrentIndex(type(2)->findData(4));near(resolved.x,0);near(resolved.y,5);
    check(!section.references()[2].perpendicular_distance && !value(2)->isEnabled(),"On-geometry mode retained an offset");
    check(updates>=10,"Distance edits did not publish the draft");
    geometry.points.push_back({{12,13,14},{"point","point",{}},"Point"});
    section.set_changed_callback({});
    section.initialize_from_references({{{},"point","point"}},{});
    section.set_remaining_translation_dof(0);
    check(type(0)->currentText()==translator.rows.value("Na geometrii").toString() && type(0)->count()==1,
        "Direct point reference has an empty or misleading placement type");
    owner.hide();application.removeTranslator(&translator);
}
}
int main(int argc,char** argv){QApplication application(argc,argv);std::cout.setf(std::ios::unitbuf);try{
    for(const auto* language:{"cs","en","de","fr","ru"})for(bool dark:{false,true})verify(application,language,dark);
    std::cout<<"PASS shared Distance controls: five languages, two themes, repeated signed edits, replacement, inspection and resizing.\n";
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
