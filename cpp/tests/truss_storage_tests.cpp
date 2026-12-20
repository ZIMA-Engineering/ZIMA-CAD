#include "sketch_truss_dialog.hpp"
#include <zima/workspace/sketch_operations.hpp>
#include <zima/kernel/calculation_diagnostics.hpp>
#include <zima/document/component_source.hpp>
#include <QApplication>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QTranslator>
#include <nlohmann/json.hpp>
#include <filesystem>
#include <iostream>

using namespace zima;
using namespace workspace::truss;
namespace fs=std::filesystem;
namespace {
void check(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
template<class Action> void rejected(Action action){
    try{action();}catch(const std::exception&){return;}
    throw std::runtime_error("Invalid inputs were accepted");
}
document::PartDocument bridge() {
    auto part=document::PartDocument::create_default();
    part.name="Warren 12 m";
    document::BodyHistoryGraph graph;
    auto body=graph.create_body("Warren");
    part.set_body_history(graph);
    for(int row=0;row<2;++row){
        auto sk=sketcher::Sketch::create_default();
        auto owner=document::PartDocument::create_sketch_container();
        sk.owner_container_id=owner.id;
        sk.name=row?"Diagonals":"Chords";
        for(int i=0;i<6;++i){
            const auto x=2000.*i;
            if(row){
                (void)sk.add_segment(x,0,x+1000,2000);
                (void)sk.add_segment(x+1000,2000,x+2000,0);
            }else{
                (void)sk.add_segment(x,0,x+2000,0);
                if(i<5)(void)sk.add_segment(x+1000,2000,x+3000,2000);
            }
        }
        workspace::insert_new_sketch(part,std::move(sk),std::move(owner));
    }
    part.resolve_constructions();
    check(part.body_owner_for_object(part.history.front().id)!=nullptr,"Missing bridge body");
    return part;
}
std::vector<Line> lines_of(const workspace::Workspace& live,const std::string& id) {
    auto candidates=occurrences(live,id);
    check(candidates.size()==1,"Expected one bridge");
    std::vector<Line> lines;
    for(const auto& sk:sketches(live,id,candidates.front()))lines.insert(lines.end(),sk.lines.begin(),sk.lines.end());
    return lines;
}
void solve_bridge(const Mesh& mesh,const Definition& d) {
    std::vector<Section> sections;
    std::vector<Condition> bc;
    for(const auto& m:d.sections)sections.push_back({m.young_MPa,m.area_mm2});
    for(const auto& j:d.joints)bc.push_back({j.fixed,j.force_N});
    const auto result=solve(mesh,sections,bc);
    unsigned supports=0;
    for(unsigned i=0;i<mesh.nodes.size();++i)if(bc[i].fixed[1]) {
        ++supports;
        check(std::abs(result.reaction_N[i][1]-25000)<1.e-6,"Incorrect support force");
    }
    check(supports==2,"Lost support");
    for(unsigned k=0;k<mesh.members.size();++k) {
        const auto a=mesh.nodes[mesh.members[k].a],b=mesh.nodes[mesh.members[k].b];
        if(a.x==0||b.x==0)check(std::abs(result.axial_N[k]-(a.y==b.y?12500.:-12500.*std::sqrt(5.)))<1.e-6,"End joint equilibrium");
    }
}
Definition setup(const std::vector<Line>& lines) {
    const auto mesh=split(lines);
    check(mesh.nodes.size()==13&&mesh.members.size()==23,"Incorrect Warren connectivity");
    auto d=bindings(lines,mesh,true);
    for(unsigned i=0;i<mesh.nodes.size();++i){
        auto& j=d.joints[i];
        const auto p=mesh.nodes[i];
        j.fixed={p.x==0,p.x==0||p.x==12000,true};
        if(p.y==0&&!j.fixed[1])j.force_N[1]=-10000;
        j.visible=p.y==0;
    }
    for(auto& m:d.sections)m.area_mm2=m.sketch?1800.:2400.;
    solve_bridge(mesh,d);return d;
}
void verify(const workspace::Workspace& live,const std::string& id){
    auto lines=lines_of(live,id);
    const auto d=prepare(live,id).initial.value();
    std::ranges::reverse(lines);
    const auto mesh=split(lines);
    solve_bridge(mesh,bindings(lines,mesh,true,&d));
    auto lost=lines;lost.front().source.segment="replaced";
    rejected([&]{(void)bindings(lost,split(lost),true,&d);});
    for(auto& line:lines){line.a.x+=300;line.b.x+=300;}
    check(bindings(lines,split(lines),true,&d).joints==bindings(lines,mesh,true,&d).joints,"Rigid translation lost inputs");
}
void windows(workspace::Workspace& live,const std::string& id){
    QWidget owner;owner.resize(1440,960);owner.show();
    int transactions=0;
    const auto display=[&]{
        auto* dialog=new app::wire_study::Dialog(live,&owner,[&]{++transactions;});
        dialog->show();QApplication::processEvents();
        return dialog;
    };
    auto* dialog=display();
    auto* nodes=dialog->findChild<QTableWidget*>("trussNodes");
    check(nodes&&nodes->rowCount()==13&&!nodes->item(0,9),"Reopen lost rows or retained a result");
    dialog->findChild<QPushButton*>("trussCalculate")->click();
    check(nodes->item(0,9)!=nullptr,"Dialog did not solve");
    check(dialog->findChild<QComboBox*>()->currentText()=="XY","Planar bridge should open face-on");
    nodes->item(0,15)->setCheckState(Qt::Unchecked);
    check(nodes->item(0,9)!=nullptr,"Symbol visibility cleared the solution");
    dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();
    check(!transactions&&prepare(live,id).initial->joints[0].visible,"Cancel changed inputs");
    dialog=display();
    dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
    check(!transactions&&!dialog->isVisible(),"Unchanged OK changed inputs");
    dialog=display();
    dialog->findChild<QTableWidget*>("trussNodes")->item(0,15)->setCheckState(Qt::Unchecked);
    dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
    check(transactions==1&&!prepare(live,id).initial->joints[0].visible,"OK lost symbol visibility");
}
void frame_window(workspace::Workspace& live,const std::string& id,const fs::path& output,bool assembly){
    QWidget owner;owner.resize(1440,960);owner.show();
    int edits=0;
    auto show=[&]{
        auto* dialog=new app::wire_study::Dialog(live,&owner,[&]{++edits;});
        dialog->show();QApplication::processEvents();
        return dialog;
    };
    const auto old=*prepare(live,id).initial;
    auto* dialog=show();
    auto* mode=dialog->findChild<QCheckBox*>("trussFrame");
    auto* nodes=dialog->findChild<QTableWidget*>("trussNodes");
    auto* moments=dialog->findChild<QTableWidget*>("trussMoments");
    auto* sections=dialog->findChild<QTableWidget*>("trussSections");
    auto* calc=dialog->findChild<QPushButton*>("trussCalculate");
    check(mode&&moments&&sections&&!mode->isChecked(),"Legacy mode changed");
    mode->click();
    moments->item(2,2)->setText("150000");
    moments->item(0,3)->setCheckState(Qt::Checked);
    moments->item(0,4)->setCheckState(Qt::Checked);
    moments->item(0,5)->setCheckState(Qt::Checked);
    sections->item(1,4)->setText("30");
    calc->click();
    check(nodes->item(0,9)&&moments->item(0,11)&&sections->item(1,9),"Frame solve failed");
    moments->item(2,2)->setText("-150000");
    check(!nodes->item(0,9)&&!moments->item(0,11)&&!sections->item(1,9),"Stale frame results");
    sections->item(0,3)->setText("0");
    calc->click();
    dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
    check(dialog->isVisible()&&!edits&&!moments->item(0,11),"Invalid torsion constant accepted");
    sections->item(0,3)->setText("1400");
    calc->click();check(moments->item(0,11),"Frame edit did not solve");
    dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
    check(edits==1,"Frame not committed");
    const auto saved=*prepare(live,id).initial;
    check(saved.frame&&saved.joints[2].rotation.moment_Nmm[2]==-150000&&saved.sections[1].bending.roll_deg==30,"Lost frame inputs");
    auto roundtrip=[&](auto& session){
        check(session.undo()&&session.document().sketch_truss==old&&
              session.redo()&&session.document().sketch_truss==saved,"Frame undo/redo");
        session.document().save(output);
    };
    if(assembly)roundtrip(live.open_assembly(id)->session);
    else roundtrip(live.open_part(id)->session);
    const auto after=assembly?zima::assembly::AssemblyDocument::load(output,{},false).sketch_truss:
        document::PartDocument::load(output).sketch_truss;
    check(after==saved,"Frame disk readback");
    auto lines=lines_of(live,id);
    std::ranges::reverse(lines);
    const auto mesh=split(lines);
    const auto rebound=bindings(lines,mesh,true,&saved);
    check(rebound.frame,"Lost frame on rebind");
    for(const auto& m:rebound.sections)for(const auto& source:saved.sections)
        if(m.segment==source.segment&&m.sketch==source.sketch)
            check(m.bending==source.bending,"Section rebound to wrong member");
    (void)solve_frame(mesh,rebound);
    dialog=show();
    check(dialog->findChild<QCheckBox*>("trussFrame")->isChecked()&&
          !dialog->findChild<QTableWidget*>("trussMoments")->item(0,11),"Restored mode or transient results");
    dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
    check(!dialog->isVisible()&&edits==1,"Unchanged frame made an edit");
    dialog=show();
    dialog->findChild<QCheckBox*>("trussFrame")->click();
    dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();
    check(edits==1&&prepare(live,id).initial==saved,"Cancelled switch changed inputs");
}
class Catalog final: public QTranslator {
public:
    QJsonObject messages;
    QString translate(const char*,const char* source,const char*,int) const override {
        return messages.value(QString::fromUtf8(source)).toString();
    }
    bool isEmpty() const override{return messages.isEmpty();}
};
void check_example() {
    const auto root=QFileInfo(__FILE__).absolutePath()+"/../../";
    const auto file=fs::path((root+"examples/fem/Warren-12m.prtz").toStdWString());
    auto part=document::PartDocument::load(file);
    workspace::Workspace live;
    live.add_part(part,{},file);
    verify(live,part.document_id);
    QWidget owner;owner.resize(1440,960);owner.show();
    for(const QString language:{"cs","en","de","fr","ru","it","pl"}){
        QFile catalog(root+"config/localization/"+language+".qt.json");
        check(catalog.open(QIODevice::ReadOnly),"Missing catalog");
        Catalog translator;
        translator.messages=QJsonDocument::fromJson(catalog.readAll()).object();
        QApplication::installTranslator(&translator);
        int edits=0;
        app::wire_study::Dialog dialog(live,&owner,[&]{++edits;});
        dialog.show();QApplication::processEvents();
        auto* nodes=dialog.findChild<QTableWidget*>("trussNodes");
        auto* button=dialog.findChild<QPushButton*>("trussCalculate");
        check(nodes&&nodes->rowCount()==13&&nodes->horizontalHeaderItem(15)->text()==
            translator.messages.value("Show symbols").toString(),"Missing symbol translation");
        check(button&&button->text()==translator.messages.value("Calculate truss").toString(),"Missing calculate translation");
        button->click();QApplication::processEvents();
        check(nodes->item(0,13)!=nullptr,"Example did not calculate");
        if(qEnvironmentVariableIsSet("ZIMA_TRUSS_PREVIEW"))
            check(dialog.grab().save(qEnvironmentVariable("ZIMA_TRUSS_PREVIEW").arg(language)),"Cannot capture truss dialog");
        auto* frame=dialog.findChild<QCheckBox*>("trussFrame");
        check(frame&&frame->text()==translator.messages.value("3D frame with rigid joints").toString(),"Missing frame translation");
        frame->click();
        auto* tabs=dialog.findChild<QTabWidget*>();
        tabs->setCurrentIndex(2);
        check(tabs->tabText(2)==translator.messages.value("Nodal moments").toString(),"Missing rotation tab");
        auto* moments=dialog.findChild<QTableWidget*>("trussMoments");
        nodes->item(2,15)->setCheckState(Qt::Checked);
        moments->item(2,2)->setText("100000");
        for(int i=3;i<6;++i)moments->item(0,i)->setCheckState(Qt::Checked);
        button->click();QApplication::processEvents();
        check(moments->item(0,11)!=nullptr,"Translated frame failed");
        if(qEnvironmentVariableIsSet("ZIMA_FRAME_PREVIEW"))
            check(dialog.grab().save(qEnvironmentVariable("ZIMA_FRAME_PREVIEW").arg(language)),"Cannot capture frame dialog");
        auto* actions=dialog.findChild<QDialogButtonBox*>();
        actions->button(QDialogButtonBox::Ok)->click();
        auto& session=live.open_part(part.document_id)->session;
        const auto d=prepare(live,part.document_id).initial.value();
        check(edits==1&&d.frame&&d.joints[2].rotation.moment_Nmm[2]==100000.,"Lost example moment");
        const auto lines=lines_of(live,part.document_id);
        const auto mesh=split(lines);
        const auto result=solve_frame(mesh,bindings(lines,mesh,true,&d));
        // Equilibrium about the global origin, including the five 10 kN loads.
        double ry=-50000.,mz=100000.-50000.*6000.;
        for(std::size_t i=0;i<mesh.nodes.size();++i){
            const auto p=mesh.nodes[i];
            const auto r=result.reaction_N[i];
            ry+=r[1];
            mz+=result.reaction_Nmm[i][2]+p.x*r[1]-p.y*r[0];
        }
        check(std::abs(ry)<1.e-5&&std::abs(mz)<0.01,"Unbalanced frame example");
        if(language=="cs"&&qEnvironmentVariableIsSet("ZIMA_FRAME_EXAMPLE")){
            const fs::path file_out(qEnvironmentVariable("ZIMA_FRAME_EXAMPLE").toStdWString());
            check(!fs::exists(file_out),"Frame example destination exists");
            session.document().save(file_out);
            check(document::PartDocument::load(file_out).sketch_truss==d,"Frame example readback");
        }
        check(session.undo()&&session.document().sketch_truss==part.sketch_truss,"Bridge inputs changed");
        QApplication::removeTranslator(&translator);
    }
}
void run(const fs::path& dir,const fs::path& example) {
    auto p=bridge();
    const auto id=p.document_id;
    workspace::Workspace live;live.add_part(p);
    auto draft=prepare(live,id);
    const auto data=setup(lines_of(live,id));
    check(commit(live,draft,data),"Initial commit failed");
    rejected([&]{commit(live,draft,data);});
    auto& session=live.open_part(id)->session;
    check(session.undo()&&!session.document().sketch_truss&&session.redo()&&session.document().sketch_truss==data,"Part Undo/Redo");
    p=session.document();
    const auto file=dir/"Warren.prtz";
    p.save(file);
    auto loaded=document::PartDocument::load(file);
    check(loaded.sketch_truss==data,"Part inputs changed");
    workspace::Workspace opened;opened.add_part(loaded);verify(opened,id);windows(opened,id);
    auto j=p.serialized();
    rejected([&]{auto bad=j;bad["sketch_truss"]["sections"][0]["area_mm2"]=0;(void)document::PartDocument::from_serialized(bad);});
    rejected([&]{auto bad=j;bad["sketch_truss"]["joints"][0]["anchors"][0]["source"]=999;(void)document::PartDocument::from_serialized(bad);});
    rejected([&]{auto bad=j;bad["format_version"]=86;(void)document::PartDocument::from_serialized(bad);});
    j["sketch_truss"].erase("frame");j["format_version"]=86;
    check(document::PartDocument::from_serialized(j).sketch_truss==data,"Legacy truss converted to frame");
    j.erase("sketch_truss");j["format_version"]=85;
    check(!document::PartDocument::from_serialized(j).sketch_truss,"Unexpected legacy inputs");
    auto a=assembly::AssemblyDocument::create_default();
    const auto aid=a.document_id;
    for(std::size_t i=0;i<2;++i)a.insert_sketch(p.sketches[i],p.history[i]);
    workspace::Workspace assembly;assembly.add_assembly(a);
    check(commit(assembly,prepare(assembly,aid),setup(lines_of(assembly,aid))),"Assembly commit failed");
    auto& as=assembly.open_assembly(aid)->session;
    check(as.undo()&&!as.document().sketch_truss&&as.redo(),"Assembly Undo/Redo");
    const auto asmfile=dir/"Warren.asmz";
    as.document().save(asmfile);
    workspace::Workspace reopened;reopened.add_assembly(assembly::AssemblyDocument::load(asmfile,{},false));
    verify(reopened,aid);windows(reopened,aid);
    auto legacy=as.document().serialized();
    legacy["format_version"]=68;legacy["sketch_truss"].erase("frame");
    check(assembly::AssemblyDocument::from_serialized(legacy).sketch_truss==as.document().sketch_truss,"Legacy Assembly truss");
    frame_window(opened,id,dir/"Frame.prtz",false);
    frame_window(reopened,aid,dir/"Frame.asmz",true);
    auto top=assembly::AssemblyDocument::create_default();
    top.components.push_back(assembly::AssemblyDocument::create_part_occurrence(
        p.name,id,file,document::component_source(p,{})));
    const auto top_id=top.document_id;
    workspace::Workspace from_part;from_part.add_part(p,{},file);from_part.add_assembly(top);
    const auto selected=setup(lines_of(from_part,top_id));
    check(!selected.sketches[0].occurrence.empty()&&selected.sketches[0].document==id,"Lost Part occurrence");
    check(commit(from_part,prepare(from_part,top_id),selected),"Occurrence commit");
    const auto placed=dir/"Placed.asmz";
    from_part.open_assembly(top_id)->session.document().save(placed);
    workspace::Workspace linked;
    linked.add_part(loaded,{},file);
    linked.add_assembly(assembly::AssemblyDocument::load(placed,{},false));
    verify(linked,top_id);
    check(linked.open_part(id)->session.document().sketch_truss==data,"Assembly changed source Part");
    if(!example.empty()){
        check(!fs::exists(example),"Example destination exists");
        fs::copy_file(file,example);
    }
}
}
int main(int argc,char** argv){
    QApplication app(argc,argv);
    try {
        QTemporaryDir tmp;check(tmp.isValid(),"Temporary directory");
        const auto count=kernel::body_calculation_count.load();
        run(fs::path(tmp.path().toStdWString()),argc==2?fs::u8path(argv[1]):fs::path{});
        check_example();
        check(count==kernel::body_calculation_count.load(),"Unexpected Body calculation");
        std::cout<<"Warren bridge, Part and Assembly, 13 joints, 23 members, reactions 25 kN, native and dialog checks passed\n";
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
