#include <zima/interchange/model_import.hpp>
#include <zima/interchange/external_step.hpp>
#include <zima/workspace/assembly_import_operations.hpp>
#include <zima/workspace/import_job.hpp>
#include <QCoreApplication>
#include <QTemporaryDir>
#include <QFileInfo>
#include <zima/interchange/freecad.hpp>
#include <zima/interchange/neu.hpp>
#include <zima/document/document_session.hpp>
#include <numbers>
#include <QtCore/private/qzipwriter_p.h>
#include <BRepTools.hxx>
#include <STEPControl_Writer.hxx>
#include <BRep_Builder.hxx>
#include <TopoDS_Iterator.hxx>
#include <TopoDS_Solid.hxx>
#include <sstream>
#include <zima/interchange/step_model.hpp>
#include <zima/interchange/step.hpp>
#include <zima/interchange/interchange.hpp>
#include <zima/kernel/occt_kernel.hpp>
#include <zima/kernel/step_source_document.hpp>
#include <zima/kernel/iges_import.hpp>
#include <zima/kernel/calculation_diagnostics.hpp>
#include <zima/kernel/figure_mesh.hpp>
#include <zima/assembly/physical_properties.hpp>
#include <zima/kernel/import_face_edit.hpp>
#include <zima/document/file_path.hpp>
#include <zima/document/viewer_packet_json.hpp>
#include <nlohmann/json.hpp>
#include <QCryptographicHash>
#include <zima/workspace/workspace.hpp>
#include <zima/workspace/import_face_edit.hpp>
#include <zima/workspace/import_operations.hpp>
#include <IGESControl_Writer.hxx>
#include <IGESData_IGESModel.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <algorithm>
#include <cmath>
#include <fstream>
#include <iostream>
#include <set>
#include <chrono>
#include <iomanip>
#include "profile_solid_fixture.hpp"
#include "import_origin_contract.hpp"
using namespace zima;
void require(bool value,const char* message) { if(!value)throw std::runtime_error(message); }
static void blender_contract(const std::filesystem::path& temp,const std::filesystem::path& step) {
    const kernel::Vec3 vertices[]={{0,0,0},{1,0,0},{1,1,0},{0,1,0}};
    const std::uint32_t indices[]={0,1,2,2,3,0};
    const std::size_t counts[]={3,3};
    kernel::StepRequest rig;
    rig.source_path=std::string(kernel::figure::glbPrefix)+"AA==";
    rig.translation={10,20,30};
    rig.frozen_brep=kernel::figure::freeze(vertices,indices,counts);
    auto posed=kernel::OcctKernel{}.evaluate_history({kernel::HistoryOperation{"rig",rig}});
    const auto& visual=posed.back();
    require(visual.kernel_shape.empty() && visual.volume==0 && visual.surface_area==0 &&
        visual.mesh.triangles.size()==6 && visual.mesh.edges.empty() && visual.mesh.points.empty() &&
        visual.mesh.vertices.front().x==10 && visual.mesh.vertices.front().z==30 &&
        visual.mesh.triangle_references.size()==2 &&
        kernel::figure::display_only(visual.mesh.triangle_references[1].semantic_key),
        "Rig must publish only the placed display mesh");
    const auto fixture=std::filesystem::path(ZIMA_IMPORT_FIXTURES).parent_path().parent_path().parent_path().parent_path()
        /"config/lib/01-ZIMA-CAD/02-NATIVE/01-FIGURES/Man-1800.prtz";
    std::vector<kernel::BodyResult> boundaries;
    auto figure=document::PartDocument::load(fixture,&boundaries);
    const auto id=figure.document_id;
    const auto owner=figure.history.front().id;
    workspace::Workspace live;
    live.add_part(std::move(figure),std::move(boundaries),temp/"rig.prtz");
    const auto revision=live.open_part(id)->session.revision();
    bool blocked=false;
    try {
        static_cast<void>(workspace::delete_imported_faces(live,kernel::OcctKernel{},id,owner,{"face"}));
    } catch(const workspace::ImportOperationError& error) {
        blocked=std::string_view(error.code)=="unavailable_body";
    }
    require(blocked&&live.open_part(id)->session.revision()==revision,"Figure face edit must fail before changing the rig");
    auto doc=document::PartDocument::create_default();
    doc.physical_parameters["MASS_DENSITY"]="7850";
    doc.physical_parameter_units["MASS_DENSITY"]="kg/m^3";
    const auto source=temp/"template.BLEND";
    auto ref=interchange::import_step_part(doc,{},step,{},false,{},source);
    const auto output=temp/"blender-reference.prtz";
    ref.document.save(output,ref.calculated);
    auto saved=document::PartDocument::load(output);
    auto calculated=kernel::OcctKernel{}.evaluate_history(saved.kernel_operations());
    const auto values=document::physical_values(saved,calculated);
    require(std::abs(values.at("model.volume")-6000)<1e-6 && values.at("model.mass")==0,
        "Reference volume must survive reopening without contributing mass");
    auto mixed=interchange::import_step_part(saved,calculated,step);
    const auto combined=document::physical_values(mixed.document,mixed.calculated);
    require(std::abs(combined.at("model.volume")-12000)<1e-6 &&
            std::abs(combined.at("model.mass")-0.0471)<1e-10,
        "Only the independent manufactured Body should contribute mass");
    const auto mixedPath=temp/"two-bodies.prtz";
    mixed.document.save(mixedPath,mixed.calculated);
    auto parent=assembly::AssemblyDocument::create_default();
    parent.components.push_back(assembly::AssemblyDocument::create_part_occurrence(
        "Manufactured",mixed.document.document_id,mixedPath,mixed.calculated.back()));
    assembly::capture_part_mass(parent.components.front(),mixed.document);
    require(std::abs(assembly::physical_values(parent).at("model.mass")-0.0471)<1e-10,
        "An inserted mixed Part must only contribute its manufactured mass");
    const auto parentPath=temp/"two-bodies.asmz";
    parent.save(parentPath);
    const auto reopened=assembly::AssemblyDocument::load(parentPath);
    require(std::abs(assembly::physical_values(reopened).at("model.mass")-0.0471)<1e-10,
        "Mixed mass must survive Assembly rehydration");
    const auto assemblyImport=interchange::import_step_assembly(step,temp,doc.document_precision,{},false,{},source);
    require(assembly::occurrence_mass_kg(assemblyImport.root_occurrence)==0,
        "An imported Blender assembly must have zero mass");
}

static void freecad_contract(const std::filesystem::path& temp) {
    using namespace interchange;
    for(const auto& [file,format]:std::vector<std::pair<std::string,Format>>{
            {"Box.NEU.18",Format::Neu},{"Box.neu",Format::Neu},{"Box.FCStd",Format::FreeCad},
            {"Box.SLDPRT",Format::SolidWorks},{"Box.sldAsm",Format::SolidWorks}}) {
        require(format_from_path(file)==format && exchange_stem(file)=="Box","Import filename");
        require(supports(format,Direction::Import,Context::Part) &&
                supports(format,Direction::Import,Context::Assembly) &&
                !supports(format,Direction::Import,Context::Sketch) &&
                !supports(format,Direction::Export,Context::Part),"Import contexts");
    }
    require(format_from_path("Box.neu.bak")==Format::Unknown,"NEU nonnumeric revision");
    auto file=temp/"test.FCStd";
    const QByteArray xml=R"(<Document SchemaVersion="4">
      <Objects Count="2"><Object type="PartDesign::Body" name="Body"/>
        <Object type="PartDesign::Pad" name="Pad"/></Objects>
      <ObjectData><Object name="Body"><Properties>
        <Property name="Shape" type="Part::PropertyPartShape"><Part file="Final.brp"/></Property>
        <Property name="Visibility"><Bool value="true"/></Property>
        <Property name="Tip"><Link value="Pad"/></Property>
        <Property name="Group"><LinkList><Link value="Pad"/></LinkList></Property>
      </Properties></Object><Object name="Pad"><Properties>
        <Property name="Shape" type="Part::PropertyPartShape"><Part file="Other.brp"/></Property>
        <Property name="Visibility"><Bool value="true"/></Property>
      </Properties></Object></ObjectData></Document>)";
    auto write=[&](QByteArray data) {
        QZipWriter zip(QString::fromStdString(document::path_to_utf8(file)));
        zip.addFile("Document.xml",data);
        std::ostringstream stream;
        // The global position of each face is a composition absent from
        // the input archive's table of relative locations.
        auto box=BRepPrimAPI_MakeBox(10,20,30).Shape();
        BRep_Builder builder;
        TopoDS_Solid body;
        builder.MakeSolid(body);
        gp_Trsf local,parent;
        local.SetTranslation(gp_Vec(1,2,3));
        parent.SetTranslation(gp_Vec(7,8,9));
        builder.Add(body,TopoDS_Iterator(box).Value().Moved(TopLoc_Location(local)));
        body.Move(TopLoc_Location(parent));
        BRepTools::Write(body,stream);
        zip.addFile("Final.brp",QByteArray::fromStdString(stream.str()));
        zip.close();
        require(zip.status()==QZipWriter::NoError,"FreeCAD test archive");
    };
    auto read=[&]{return import_freecad_part(document::PartDocument::create_default(),{},file,0.25);};
    write(xml);
    auto imported=read();
    require(std::abs(imported.calculated.back().volume-6000)<1e-6,"FreeCAD volume");
    const auto identities=imported.document.history.front().imported_step.topology;
    require(identities.size()==26 && identities==read().document.history.front().imported_step.topology,
            "FreeCAD source identities");
    for(const auto& id:identities)require(id.semantic_key.starts_with("fcstd:Body:"),"FreeCAD identity");
    auto output=temp/"freecad.prtz";
    imported.document.save(output,imported.calculated);
    std::filesystem::remove(file);
    auto saved=document::PartDocument::load(output);
    require(saved.history.front().imported_step.topology==identities &&
            saved.kernel_operations().front().mesh_deflection==0.25,"FreeCAD persistence");
    auto evaluated=kernel::OcctKernel{}.evaluate_history(saved.kernel_operations());
    require(std::abs(evaluated.back().volume-6000)<1e-6,"FreeCAD regeneration");
    const auto step=temp/"freecad.step";
    kernel::OcctKernel{}.export_step({kernel::PlacedBody{evaluated.back(),{},{},{}}},document::path_to_utf8(step));
    auto roundtrip=import_step_part(document::PartDocument::create_default(),{},step);
    // The converter is optional. Verify recovery against an independent,
    // translated solid without requiring a third-party executable in CI.
    const auto transfer=temp/"transfer.step";
    STEPControl_Writer writer;
    require(writer.Transfer(BRepPrimAPI_MakeBox(gp_Pnt(8,10,12),10,20,30).Shape(),STEPControl_AsIs)==IFSelect_RetDone &&
        writer.Write(document::path_to_utf8(transfer).c_str())==IFSelect_RetDone,"Independent STEP prism fixture");
    HistoryRecovery inferred;
    auto prism=import_step_part(document::PartDocument::create_default(),{},transfer,{},false,{},temp/"stock.sldprt",&inferred);
    require(inferred.inferred && inferred.features==1 && inferred.sketches==1 &&
            prism.document.history.size()==1 && prism.document.history.front().feature_kind==document::FeatureKind::Feature &&
            prism.document.sketches.size()==1 && prism.document.sketches.front().dimensions.size()==2 &&
            std::abs(prism.calculated.back().volume-6000)<1e-6,"Editable extrusion from a converted prism");
    require(roundtrip.document.history.front().feature_kind==document::FeatureKind::ImportedStep,
            "Ordinary STEP must retain the saved body");
    const auto converted=temp/"stock.prtz";
    prism.document.save(converted,prism.calculated);
    auto stock=document::PartDocument::load(converted);
    stock.history.front().feature.sides[0].length*=2;
    auto resized=kernel::OcctKernel{}.evaluate_history(stock.kernel_operations());
    require(!resized.empty() && std::abs(resized.back().volume-12000)<1e-6,"Recovered extrusion is not editable after reopen");
    blender_contract(temp,step);
    require(std::abs(roundtrip.calculated.back().volume-6000)<1e-6,"FreeCAD STEP round trip");
    for(const auto& bad:{QByteArray(xml).replace("Final.brp","../Final.brp"),
            QByteArray(xml).replace("Final.brp","Missing.brp"),
            QByteArray(xml).replace("PartDesign::Pad","App::Link"),
            QByteArray(xml).replace("value=\"true\"","value=\"false\""),
            QByteArray(xml).replace("PartDesign::Body","Part::Box"),xml.left(30)}) {
        write(bad);
        bool failed=false;
        try { (void)read(); } catch(const std::runtime_error&) {failed=true;}
        require(failed,"Unsupported FreeCAD model was accepted");
    }
    // A translated, one-Pad document with four independently stored lines,
    // a closed point graph, origin coincidence and two driving dimensions.
    QByteArray profile=xml;
    profile.replace("Count=\"2\"","Count=\"3\"");
    profile.replace("</Objects>",R"(<Object type="Sketcher::SketchObject" name="Sketch"/></Objects>)");
    profile.replace("<LinkList>","<LinkList><Link value=\"Sketch\"/>");
    profile.replace("<Object name=\"Pad\"><Properties>",R"(<Object name="Pad"><Properties>
        <Property name="Length"><Float value="30"/></Property>
        <Property name="Profile"><LinkSub value="Sketch"/></Property>)");
    QByteArray data=R"(<Object name="Sketch"><Properties>
        <Property name="Placement"><PropertyPlacement Px="8" Py="10" Pz="12" Q0="0" Q1="0" Q2="0" Q3="1"/></Property>
        <Property name="Geometry"><GeometryList count="4">)";
    const int x[]={0,10,10,0,0},y[]={0,0,20,20,0};
    for(int i=0;i<4;++i)
        data+=QString(R"(<Geometry><LineSegment StartX="%1" StartY="%2" StartZ="0" EndX="%3" EndY="%4" EndZ="0"/></Geometry>)")
            .arg(x[i]).arg(y[i]).arg(x[i+1]).arg(y[i+1]).toUtf8();
    data+="</GeometryList></Property><Property name=\"Constraints\"><ConstraintList count=\"11\">";
    auto add=[&](int type,int a,int pa,int b=-2000,int pb=0,int value=0) {
        data+=QString(R"(<Constrain Type="%1" First="%2" FirstPos="%3" Second="%4" SecondPos="%5" Third="-2000" ThirdPos="0" Value="%6"/>)")
            .arg(type).arg(a).arg(pa).arg(b).arg(pb).arg(value).toUtf8();
    };
    for(int i=0;i<4;++i) {
        add(1,i,2,(i+1)%4,1);
        add(i%2?3:2,i,0);
    }
    add(1,0,1,-1,1);
    add(7,0,1,0,2,10);
    add(8,1,1,1,2,20);
    data+="</ConstraintList></Property></Properties></Object>";
    profile.replace("</ObjectData>",data+"</ObjectData>");
    HistoryRecovery report;
    auto recover=[&]{return import_freecad_part(document::PartDocument::create_default(),{},file,0.25,{},&report);};
    write(profile);
    auto part=recover();
    require(report.features==1 && report.sketches==1 && report.relations==11 && report.skipped.empty(),
        "FreeCAD native profile and constraints");
    const auto native=temp/"editable.prtz";
    part.document.save(native,part.calculated);
    std::filesystem::remove(file);
    auto editable=document::PartDocument::load(native);
    require(editable.history.size()==1 && editable.history.front().feature_kind==document::FeatureKind::Feature &&
            editable.history.front().feature.sides[0].operation==document::FeatureSideOperation::Extrusion &&
            editable.sketches.size()==1,"FreeCAD history persistence");
    auto& s=editable.sketches.front();
    require(s.owner_container_id==editable.history.front().id && s.points.size()==4 && s.dimensions.size()==2 &&
        s.solve().status==sketcher::SolveStatus::Solved,"Closed, fully driven Sketch");
    const auto point=s.segments[1].second_point_id,dim=s.dimensions[0].id;
    for(double width:{12.,7.,15.}) {
        require(s.set_dimension_value(dim,width),"Edit imported dimension");
        (void)s.move_point(point,25,25);
        require(std::abs(s.find_point(point)->x-width)<1e-7 && std::abs(s.find_point(point)->y-20)<1e-7,
            "Edited corner coordinates");
        const auto bodies=kernel::OcctKernel{}.evaluate_history(editable.kernel_operations());
        require(std::abs(bodies.back().volume-width*600)<1e-5,"Regenerate edited profile");
    }
    for(auto invalid:{QByteArray(profile).replace("Px=\"8\"","Px=\"9\""),
                      QByteArray(profile).replace("value=\"30\"","value=\"31\""),
                      QByteArray(profile).replace("LineSegment","Unsupported")}) {
        write(invalid);
        auto exact=recover();
        require(!report.features && exact.document.sketches.empty() &&
            exact.document.history.front().imported_step.topology==identities,"Exact fallback on mismatched history");
    }
}

// Optional real-export fixture. One rectangular extrusion owns all holes
// and four tangent corner rounds. No customer files are distributed.
static void neutral_plate_contract(const std::filesystem::path& file) {
    auto initial=document::PartDocument::create_default();
    interchange::HistoryRecovery report;
    auto r=interchange::import_neu_part(initial,{},file,0.1,{},&report);
    require(report.inferred && report.features==1 && report.sketches==1,"NEU plate recovery");
    document::DocumentSession session(initial);
    session.commit(r.document,r.calculated);
    require(session.undo() && session.document().history.empty() && session.redo(),"Plate undo/redo");
    auto path=std::filesystem::temp_directory_path()/(r.document.document_id+".prtz");
    r.document.save(path,r.calculated);
    auto part=document::PartDocument::load(path);
    std::filesystem::remove(path);
    auto& first=part.sketches.at(0);
    require(first.circles.size()==9 && first.corner_radii.size()==4 && first.segments.size()==4 &&
        first.dimensions.size()==33 && first.solve().remaining_degrees_of_freedom==0,"Plate drivers");
    const auto id=first.circles.front().center_point_id;
    const auto circle=first.circles.front().id, corner=first.corner_radii.front().id;
    const auto p=*first.find_point(id);
    const auto dims=first.dimensions;
    require(dims[2].geometry_id==corner && dims[6].first_point_id==id &&
        dims[7].first_point_id==id && dims[8].geometry_id==circle,"Plate identities");
    for(double delta:{1.,-1.,2.}) {
        const double width=200+delta, height=200-delta, radius=10+delta/2, d=12+delta;
        const double x=p.x+delta, y=p.y-delta;
        auto& s=part.sketches.at(0);
        require(s.set_dimension_value(dims[0].id,width),"Plate width");
        require(s.set_dimension_value(dims[1].id,height),"Plate height");
        require(s.set_dimension_value(dims[2].id,radius),"Plate corner");
        require(s.set_dimension_value(dims[6].id,x),"Plate bore X");
        require(s.set_dimension_value(dims[7].id,y),"Plate bore Y");
        require(s.set_dimension_value(dims[8].id,d),"Plate diameter");
        (void)s.move_point(id,x+15,y+25);
        require(std::abs(s.find_point(id)->x-x)<1e-7 && std::abs(s.find_point(id)->y-y)<1e-7 &&
            std::abs(s.circles.front().radius-d/2)<1e-7 && s.circles.front().id==circle &&
            std::abs(s.corner_radii.front().radius-radius)<1e-7 && s.corner_radii.front().id==corner,
            "Edited plate equation and locked drag");
        require(!s.set_dimension_value(dims[8].id,0.) && std::abs(s.circles.front().radius-d/2)<1e-7,
            "Zero bore diameter must be rejected");
        const auto depth=10.+delta;
        part.history.at(0).feature.sides[0].length=depth;
        part.resolve_constructions();
        auto calc=kernel::OcctKernel{}.evaluate_history(part.kernel_operations());
        constexpr double pi=std::numbers::pi;
        double volume=depth*(width*height-(1-pi/4)*(3*100+radius*radius)-pi*(8*36+d*d/4));
        require(calc.back().calculation_errors.empty() && std::abs(calc.back().volume-volume)<1e-5,
            "Plate hole and round volume");
        session.commit(part,calc);
        require(session.undo() && session.redo() && session.document().sketches.at(0).circles.front().id==circle,
            "Plate edit undo/redo");
        std::cout<<"NEU plate "<<delta<<" volume "<<std::setprecision(14)<<calc.back().volume<<"\n";
    }
}

// Opt in to running installed converters with local fixtures. IFC is the
// two-product, millimetre fixture in tests/fixtures/import.
static void converter_contract(const QString& path) {
    namespace adapter=interchange::external_step;
    const auto suffix=QFileInfo(path).suffix().toLower();
    const auto program=adapter::executable(suffix);
    require(!program.isEmpty(),"Missing external converter");
    QTemporaryDir staging,output;
    require(output.isValid(),"Temporary directory");
    const auto transfer=adapter::convert(program,path,staging);
    require(!transfer.isEmpty(),"Conversion did not produce STEP");
    const std::filesystem::path original(path.toStdU16String()),source(transfer.toStdU16String());
    const std::filesystem::path dir(output.path().toStdU16String());
    if(suffix=="ifc") {
        workspace::Workspace live;
        auto owner=assembly::AssemblyDocument::create_default();
        live.add_assembly(owner,dir/"owner.asmz");
        workspace::AssemblyImportOptions options;
        options.working_directory=dir;
        options.geometry.transfer_source=original;
        auto imported=workspace::import_assembly(live,owner.document_id,source,options);
        require(imported.part_ids.size()==1 && imported.files.size()==1,"IFC split into multiple files");
        std::vector<kernel::BodyResult> bodies;
        auto doc=document::PartDocument::load(imported.files.front(),&bodies);
        require(doc.history.size()==2 && bodies.size()==2,"IFC lost products");
        require(doc.body_history.bodies().size()==2,"IFC product grouping");
        std::set<std::string> ids;
        for(std::size_t i=0;i<2;++i) {
            require(doc.history[i].imported_step.source_path==document::path_to_utf8(original) &&
                    bodies[i].has_solid(),"IFC source or solid missing");
            const auto& label=doc.history[i].name;
            ids.insert(label.substr(0,22));
            require(label.find("Building A / L1 / Ifc")!=std::string::npos,"Missing IFC spatial label");
            std::cout<<doc.history[i].name<<" "<<doc.history[i].imported_step.component_path<<'\n';
        }
        require(ids==std::set<std::string>{"0ZIMA_1DEMO00000000007","0ZIMA_1DEMO00000000008"},"IFC product identifiers");
        doc.physical_parameters["MASS_DENSITY"]="7850";
        doc.physical_parameter_units["MASS_DENSITY"]="kg/m^3";
        // Calculated boundaries are cumulative snapshots of the same Part.
        auto calculated=kernel::OcctKernel{}.evaluate_history(doc.kernel_operations());
        const auto values=document::physical_values(doc,calculated);
        const auto expected=60.*100.*1200.+std::numbers::pi*(30.*30.-27.*27.)*1000.;
        require(std::abs(values.at("model.volume")-expected)<1.e-4,"IFC units or volume changed");
        require(values.at("model.mass")==0.,"IFC reference added building mass to the product");
    } else {
        interchange::HistoryRecovery report;
        auto result=interchange::import_step_part(document::PartDocument::create_default(),{},source,{},false,{},original,&report);
        require(!result.calculated.empty() && result.calculated.back().has_solid(),"Missing imported solid");
        result.document.save(dir/"converted.prtz",result.calculated);
        auto loaded=document::PartDocument::load(dir/"converted.prtz");
        auto again=kernel::OcctKernel{}.evaluate_history(loaded.kernel_operations());
        require(!again.empty() && again.back().has_solid() &&
                std::abs(again.back().volume-result.calculated.back().volume)<1.e-5,"Converted file regeneration");
        std::cout<<"converted "<<result.calculated.size()<<" steps, inferred "<<report.inferred<<'\n';
    }
}

int main(int argc,char** argv) {
 try {
    if(argc==3 && std::string_view(argv[1])=="--check-converter") {
        QCoreApplication app(argc,argv);
        converter_contract(QFileInfo(app.arguments().at(2)).absoluteFilePath());
        return 0;
    }
    if(argc==3 && std::string_view(argv[1])=="--check-neutral-plate") {
        neutral_plate_contract(std::filesystem::u8path(argv[2]));
        return 0;
    }
    if(argc==3 && std::string_view(argv[1])=="--check-neutral-profile") {
        using namespace interchange;
        auto initial=document::PartDocument::create_default();
        HistoryRecovery report;
        auto r=import_neu_part(initial,{},std::filesystem::u8path(argv[2]),0.1,{},&report);
        require(report.inferred && report.features==3 && report.sketches==2,"NEU profile");
        document::DocumentSession session(initial);
        session.commit(r.document,r.calculated);
        require(session.undo() && session.document().history.empty() && session.redo(),"NEU Undo/Redo");
        auto path=std::filesystem::temp_directory_path()/(r.document.document_id+".prtz");
        r.document.save(path,r.calculated);
        auto part=document::PartDocument::load(path);
        std::filesystem::remove(path);
        const auto routes=part.history.back().edge_treatment.routes;
        require(!routes.empty(),"Fillet identity");
        auto& a=part.sketches.at(0);
        auto& b=part.sketches.at(1);
        require(a.solve().remaining_degrees_of_freedom==0 && b.solve().remaining_degrees_of_freedom==0,
            "NEU profiles not fully constrained");
        auto width=a.dimensions[0].id,diameter=b.dimensions[2].id;
        for(int i=1;i<=3;i++) {
            double length=60+i,depth=20+i,radius=3+0.25*i,d=10+i;
            auto& rectangle=part.sketches.at(0);
            auto& circle=part.sketches.at(1);
            require(rectangle.set_dimension_value(width,length),"NEU width");
            require(circle.set_dimension_value(diameter,d),"NEU diameter");
            require(std::abs(circle.circles.front().radius-d/2)<1e-8,"NEU circle");
            part.history[0].feature.sides[0].length=depth;
            part.history[2].edge_treatment.primary_size=radius;
            part.resolve_constructions();
            auto calc=kernel::OcctKernel{}.evaluate_history(part.kernel_operations());
            auto volume=depth*(length*40-std::numbers::pi*d*d/4-(1-std::numbers::pi/4)*radius*radius);
            require(calc.back().calculation_errors.empty() && std::abs(calc.back().volume-volume)<1e-5,
                "Updated NEU volume");
            require(part.history.back().edge_treatment.routes==routes,"Fillet reference drift");
            std::cout<<"NEU "<<i<<" volume "<<std::setprecision(14)<<calc.back().volume<<"\n";
        }
        return 0;
    }
    if(argc==3&&std::string_view(argv[1])=="--normalization-fixture") {
        const auto output=std::filesystem::u8path(argv[2]);
        const auto source=output.parent_path()/"normalization-source.step";
        kernel::OcctKernel fixture_kernel;
        fixture_kernel.export_step({kernel::PlacedBody{test::profile_body(fixture_kernel,{17,19,23}),{},{},{}}},document::path_to_utf8(source));
        auto imported=interchange::import_step_part(document::PartDocument::create_default(),{},source);
        auto& p=imported.document.history.front().placement;
        p.x=40;p.y=-875;p.rotation_x=p.rotation_offset_x=17;p.rotation_z=p.rotation_offset_z=83;
        auto calculated=workspace::calculate_part_with_resolved_references(fixture_kernel,imported.document);
        imported.document.save(output,calculated);
        std::filesystem::remove(source);
        return 0;
    }
    if(argc==4&&std::string_view(argv[1])=="--normalize-file") {
        std::vector<kernel::BodyResult> saved;
        auto part=document::PartDocument::load(std::filesystem::u8path(argv[2]),&saved);
        import_origin_test::exercise(std::move(part),std::move(saved),std::filesystem::u8path(argv[3]));
        return 0;
    }
    if((argc==3||argc==4)&&std::string_view(argv[1])=="--capture-file") {
        const auto path=std::filesystem::u8path(argv[2]);
        require(interchange::format_from_path(path)==interchange::Format::Iges,"Expected IGES input");
        kernel::OcctKernel kernel;
        const auto start=std::chrono::steady_clock::now();
        const auto body=kernel.import_iges(document::path_to_utf8(path),"iges-probe",.1);
        std::cout<<"IGES capture ms="<<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count()<<std::endl;
        const auto bytes=QByteArray::fromStdString(document::serialize_body_result(body).dump());
        if(argc==4) { std::ofstream output(std::filesystem::u8path(argv[3]),std::ios::binary); output.write(bytes.constData(),bytes.size()); require(bool(output),"Capture output write failed"); }
        std::cout<<"Body sha256="<<QCryptographicHash::hash(bytes,QCryptographicHash::Sha256).toHex().constData()<<std::endl;
        return 0;
    }
    if(argc==3&&std::string_view(argv[1])=="--profile-file") {
        const auto path=std::filesystem::u8path(argv[2]);
        const auto format=interchange::format_from_path(path);
        require(format==interchange::Format::Step||format==interchange::Format::Iges,"Expected STEP or IGES input");
        const auto elapsed=[](auto start){return std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();};
        std::cout<<std::fixed<<std::setprecision(3)<<"Import profile bytes="<<std::filesystem::file_size(path)<<std::endl;
        if(format==interchange::Format::Step) {
            const auto start=std::chrono::steady_clock::now();
            const auto nodes=interchange::inspect_step_parts(path);
            std::cout<<"Separate STEP inspection ms="<<elapsed(start)<<" nodes="<<nodes.size()<<std::endl;
        }
        const auto start=std::chrono::steady_clock::now();
        auto result=format==interchange::Format::Step?
            interchange::import_step_part(document::PartDocument::create_default(),{},path):
            interchange::import_iges_part(document::PartDocument::create_default(),{},path);
        const auto ms=elapsed(start);
        result.document.validate_body_ownership();
        require(!result.calculated.empty(),"Import has no calculated boundary");
        const auto& body=result.calculated.back();
        require(std::isfinite(body.volume)&&std::isfinite(body.surface_area),"Import has non-finite physical properties");
        std::cout<<"Complete import ms="<<ms<<" bodies="<<result.document.body_history.bodies().size()
            <<" triangles="<<body.mesh.triangles.size()/3<<" edges="<<body.mesh.edges.size()
            <<" volume="<<body.volume<<" area="<<body.surface_area<<std::endl;
        return 0; // Read-only probe: no user file or native document is written.
    }
    const auto temp=std::filesystem::temp_directory_path()/("zima-import-"+document::PartDocument::create_default().document_id);
    std::filesystem::create_directories(temp);
    freecad_contract(temp);
    const auto fixtures=std::filesystem::path(ZIMA_IMPORT_FIXTURES);
    require(interchange::format_from_path("part.IGES")==interchange::Format::Iges,"IGES extension");
    require(interchange::supports(interchange::Format::Iges,interchange::Direction::Import,interchange::Context::Assembly),"IGES assembly support");
    require(!interchange::supports(interchange::Format::Iges,interchange::Direction::Import,interchange::Context::Sketch),"IGES inside sketch");
    require(interchange::supports(interchange::Format::Iges,interchange::Direction::Export,interchange::Context::Part),"IGES Part export unavailable");
    require(interchange::supports(interchange::Format::Iges,interchange::Direction::Export,interchange::Context::Assembly),"IGES Assembly export unavailable");
    require(!interchange::supports(interchange::Format::Iges,interchange::Direction::Export,interchange::Context::Sketch),"IGES Sketch export incorrectly enabled");
    require(interchange::supports(interchange::Format::Stl,
        interchange::Direction::Import,interchange::Context::Part),
        "STL Part import unavailable");
    require(interchange::supports(interchange::Format::Stl,
        interchange::Direction::Import,interchange::Context::Assembly),
        "STL Assembly import unavailable");
    require(!interchange::supports(interchange::Format::Stl,
        interchange::Direction::Import,interchange::Context::Sketch),
        "STL import incorrectly enabled inside Sketcher");
    auto source=sketcher::Sketch::create_default();
    source.add_segment(0,0,20,0);source.add_segment(20,0,20,10);source.add_segment(20,10,0,10);source.add_segment(0,10,0,0);
    interchange::export_dxf(temp/"rectangle.dxf",source);
    auto first=interchange::import_dxf_part(document::PartDocument::create_default(),{},temp/"rectangle.dxf");
    auto& doc=first.part.document;
    require(doc.body_history.bodies().size()==1 && doc.history.size()==1 && doc.sketches.size()==1,"DXF must create Body/Sketch");
    require(doc.history.front().feature_kind==document::FeatureKind::Sketch &&
        doc.sketches.front().owner_container_id==doc.history.front().id && doc.sketches.front().import_blocks.size()==1,"DXF block ownership");
    doc.validate_body_ownership();
    const auto body_id=doc.body_history.active_body_id();
    auto second=interchange::import_dxf_part(doc,{},temp/"rectangle.dxf");
    require(second.part.document.body_history.bodies().size()==1 && second.part.document.history.size()==2,"Active Body must receive new Sketch");
    auto graph=doc.body_history;graph.activate({});doc.set_body_history(std::move(graph));
    auto third=interchange::import_dxf_part(doc,{},temp/"rectangle.dxf");
    require(third.part.document.body_history.bodies().size()==2,"No active Body must create one");
    auto active=interchange::import_dxf_part(doc,{},temp/"rectangle.dxf",first.sketch_id);
    require(active.part.document.history.size()==1 && active.part.document.sketches.front().import_blocks.size()==2,"Active Sketch import");
    const auto& blocks=active.part.document.sketches.front().import_blocks;
    for(const auto& id:blocks[0].point_ids)require(std::ranges::find(blocks[1].point_ids,id)==blocks[1].point_ids.end(),
        "Independent DXF blocks share writable points");
    auto extruded=first.part.document;
    auto& extrusion=extruded.history.front();extrusion.feature_kind=document::FeatureKind::Extrusion;
    extrusion.extrusion.sketch_id=extruded.sketches.front().id;
    extrusion.extrusion.length_forward=5;extrusion.extrusion.height=5;
    kernel::OcctKernel extrusion_kernel;
    auto extrusion_result=extrusion_kernel.evaluate_history(extruded.kernel_operations());
    require(std::abs(extrusion_result.back().volume-1000)<1e-5,"DXF rectangle must form a usable extrusion profile");
    doc.save(temp/"profile.prtz",{});
    auto loaded=document::PartDocument::load(temp/"profile.prtz");
    require(loaded.sketches.front().import_blocks==doc.sketches.front().import_blocks,"DXF persistence");
    const auto online=interchange::import_dxf_part(document::PartDocument::create_default(),{},fixtures/"ac1003-line.dxf");
    require(online.report.imported_entities>0 && online.report.warnings.empty(),"Online DXF did not import fully");
    std::cout<<"Online DXF: "<<online.report.imported_entities<<" entities\n";
    // Header units and both polyline encodings, including clockwise bulges.
    const auto write=[&](const char* name,const std::string& data){std::ofstream(temp/name)<<data;};
    const std::string header="0\nSECTION\n2\nHEADER\n9\n$INSUNITS\n70\n1\n0\nENDSEC\n0\nSECTION\n2\nENTITIES\n";
    const std::string end="0\nENDSEC\n0\nEOF\n";
    write("poly.dxf",header+"0\nLWPOLYLINE\n90\n2\n70\n0\n10\n0\n20\n0\n42\n-1\n10\n2\n20\n0\n"+end);
    auto poly=sketcher::Sketch::create_default();interchange::import_dxf(temp/"poly.dxf",poly);
    require(poly.arcs.size()==1 && std::abs(poly.find_point(poly.arcs[0].center_point_id)->x-25.4)<1e-9,"Polyline bulge or inch conversion");
    write("oldpoly.dxf",header+"0\nPOLYLINE\n70\n1\n0\nVERTEX\n10\n0\n20\n0\n0\nVERTEX\n10\n2\n20\n0\n0\nVERTEX\n10\n0\n20\n1\n0\nSEQEND\n"+end);
    auto oldpoly=sketcher::Sketch::create_default();interchange::import_dxf(temp/"oldpoly.dxf",oldpoly);
    require(oldpoly.segments.size()==3,"Closed R12 polyline");
    for(const auto& bad : {std::string("0\nSECTION\n2"),header+"0\nLINE\n10\nnan\n20\n0\n11\n1\n21\n0\n"+end,
            header+"0\nLINE\n10\n0\n20\n0\n30\n5\n11\n1\n21\n0\n"+end}) {
        write("bad.dxf",bad);const auto before=poly.serialized();bool rejected=false;
        try{interchange::import_dxf(temp/"bad.dxf",poly);}catch(const std::exception&){rejected=true;}
        require(rejected && poly.serialized()==before,"Invalid DXF changed target");
    }
    // Sketch-only Part must be a visible, selectable Assembly occurrence and
    // dependency changes are pulled only by explicit Regenerate.
    workspace::Workspace workspace;
    auto assembly=assembly::AssemblyDocument::create_default();const auto asm_id=assembly.document_id;
    const auto part_id=doc.document_id;
    workspace.add_assembly(assembly,temp/"owner.asmz"); workspace.add_part(doc,{},temp/"profile.prtz");
    const auto occurrence=workspace.insert_open_part(asm_id,part_id,"DXF");
    const auto sum_x=[](const kernel::ViewerMesh& mesh){double sum=0;for(const auto& edge:mesh.edges)for(const auto& p:edge.points)sum+=p.x;return sum;};
    const auto before_scene=workspace.open_assembly(asm_id)->session.document().build_scene();
    require(!before_scene.edges.empty(),"DXF Part invisible in Assembly");
    require(std::ranges::any_of(before_scene.edges,[&](const auto& edge){return !edge.reference.instance_path.empty();}),"DXF occurrence identity missing");
    auto changed=workspace.open_part(part_id)->session.document();
    changed.sketches.front().transform_import_block(changed.sketches.front().import_blocks.front().id,5,0,0);
    workspace.open_part(part_id)->session.commit(changed,{});
    require(workspace.open_assembly(asm_id)->session.document().build_scene().edges.front().points.front().x==before_scene.edges.front().points.front().x,"Implicit dependent regeneration");
    workspace.regenerate_assembly_from_open_dependencies(asm_id);
    require(sum_x(workspace.open_assembly(asm_id)->session.document().build_scene())!=sum_x(before_scene),"Explicit regeneration missed DXF");
    auto top=assembly::AssemblyDocument::create_default();const auto top_id=top.document_id;
    workspace.add_assembly(top,temp/"top.asmz");
    workspace.insert_open_assembly(top_id,asm_id,"Nested");
    workspace.display_top_level(top_id);workspace.activate(asm_id);
    const auto online_id=online.part.document.document_id;
    workspace.add_part(online.part.document,{},temp/"online.prtz");
    workspace.insert_open_part(asm_id,online_id,"Online DXF");
    require(workspace.open_assembly(top_id)->session.document().components.size()==1 &&
        workspace.open_assembly(asm_id)->session.document().components.size()==2 && workspace.displayed_document_id()==top_id,"Nested ownership or display changed");
    // External IGES plus a known closed solid. Persist source identities and
    // regenerate successfully after deleting the source IGES.
    kernel::OcctKernel kernel;
    auto cube=interchange::import_iges_part(document::PartDocument::create_default(),{},fixtures/"cube-10mm.igs");
    require(!cube.calculated.empty() && !cube.calculated.back().mesh.triangles.empty(),"Online IGES empty");
    std::cout<<"Online IGES: volume="<<cube.calculated.back().volume<<", topology="<<cube.document.history[0].imported_step.topology.size()<<"\n";
    require(std::abs(cube.calculated.back().volume-1000)<1e-4,"Online 10mm cube scale");
    IGESControl_Writer writer("MM",1);writer.AddShape(BRepPrimAPI_MakeBox(10,20,30).Shape());
    require(writer.Write((temp/"box.igs").string().c_str()),"IGES fixture write");
    auto solid=interchange::import_iges_part(document::PartDocument::create_default(),{},temp/"box.igs",1.5);
    require(solid.document.kernel_operations().front().mesh_deflection==1.5,"IGES selected mesh deflection lost");
    require(std::abs(solid.calculated.back().volume-6000)<1e-5,"IGES solid volume");
    // Build a real inch-unit IGES independently of ZIMA's import pipeline.
    IGESControl_Writer inch_writer("INCH",1);
    require(inch_writer.AddShape(BRepPrimAPI_MakeBox(25.4,50.8,76.2).Shape()),"Cannot prepare inch IGES fixture");
    require(inch_writer.Model()->GlobalSection().UnitFlag()==1,"IGES fixture is not authored in inches");
    require(inch_writer.Write((temp/"inch.igs").string().c_str()),"Cannot write inch IGES fixture");
    for(const auto unit:{"mm","cm","m","in"}) {
        auto destination=document::PartDocument::create_default();destination.document_units["Length"]=unit;
        auto imported=interchange::import_iges_part(destination,{},temp/"inch.igs");
        require(imported.document.document_units.at("Length")==unit,"IGES replaced destination document units");
        const auto check_extent=[&](const kernel::BodyResult& body) {
            kernel::Vec3 lo{1e100,1e100,1e100},hi{-1e100,-1e100,-1e100};
            for(const auto p:body.mesh.vertices){lo={std::min(lo.x,p.x),std::min(lo.y,p.y),std::min(lo.z,p.z)};hi={std::max(hi.x,p.x),std::max(hi.y,p.y),std::max(hi.z,p.z)};}
            require(std::abs(hi.x-lo.x-25.4)<1e-6&&std::abs(hi.y-lo.y-50.8)<1e-6&&std::abs(hi.z-lo.z-76.2)<1e-6,"Inch IGES was not converted to canonical millimetres");
            require(std::abs(body.volume-25.4*50.8*76.2)<1e-4,"Inch IGES has incorrect physical volume");
        };
        check_extent(imported.calculated.back());
        const auto native=temp/(std::string("inch-in-")+unit+".prtz");imported.document.save(native,imported.calculated);
        auto reopened=document::PartDocument::load(native);
        require(reopened.document_units==imported.document.document_units,"Native persistence changed IGES units");
        const auto regenerated_inch=kernel.evaluate_history(reopened.kernel_operations());check_extent(regenerated_inch.back());
    }
    const auto identities=solid.document.history.front().imported_step.topology;
    require(identities.size()==26,"IGES box needs six faces, twelve edges and eight vertices");
    for(const auto& identity:identities)require(identity.semantic_key.starts_with("iges:") && identity.semantic_key.find(":de:")!=std::string::npos,"IGES identity lacks source parent");
    solid.document.save(temp/"box.prtz",solid.calculated);std::filesystem::remove(temp/"box.igs");
    std::vector<kernel::BodyResult> snapshots;auto saved=document::PartDocument::load(temp/"box.prtz",&snapshots);
    require(saved.history.front().imported_step.topology==identities,"IGES topology persistence");
    require(saved.kernel_operations().front().mesh_deflection==1.5,"IGES mesh setting did not survive persistence");
    auto regenerated=kernel.evaluate_history(saved.kernel_operations());
    require(std::abs(regenerated.back().volume-6000)<1e-5,"Frozen IGES regeneration");
    require(!regenerated.back().mesh.original_references.edges.empty(),"IGES references lost on regeneration");
    auto added=interchange::import_iges_part(saved,regenerated,fixtures/"cube-10mm.igs");
    require(added.document.body_history.bodies().size()==2,"IGES import overwrote existing Part");
    const auto solid_id=saved.document_id;workspace.add_part(saved,regenerated,temp/"box.prtz");
    workspace.insert_open_part(asm_id,solid_id,"IGES");
    require(workspace.open_assembly(asm_id)->session.document().components.back().calculated_source->volume>5999,"IGES Assembly snapshot");
    IGESControl_Writer wire_writer("MM",0);
    wire_writer.AddShape(BRepBuilderAPI_MakeEdge(gp_Pnt(0,0,0),gp_Pnt(12,0,0)).Shape());
    require(wire_writer.Write((temp/"wire.igs").string().c_str()),"Wire IGES write");
    auto wire=interchange::import_iges_part(document::PartDocument::create_default(),{},temp/"wire.igs");
    require(wire.calculated.back().mesh.triangles.empty() && !wire.calculated.back().mesh.edges.empty(),"Wire IGES lost or fabricated a solid");
    // STEP and IGES carry XCAF body/face styles. Binary STL has no official
    // color standard, so ZIMA writes the common Magics extension and accepts
    // both Magics and VisCAM/SolidView colors on import.
    auto colored_body=test::profile_body(kernel,{17,19,23});
    require(!colored_body.mesh.original_references.triangle_references.empty(),
        "Colored exchange fixture has no stable face");
    kernel::Appearance colored;
    colored.body.color="#123456";
    const auto& colored_face=
        colored_body.mesh.original_references.triangle_references.front();
    colored.groups.push_back({"exchange-face","Exchange face",{},
        kernel::SurfaceStyle{"#E04020",.55,0},
        {colored_face.owner_id+"::"+colored_face.semantic_key}});
    const kernel::PlacedBody placed{colored_body,{11,-7,3},{9,-13,27},
        colored};
    const auto has_style=[](const document::PartDocument& imported,
            const std::string& expected_body,bool exact_face) {
        const bool body=std::ranges::any_of(imported.appearance.bodies,
            [&](const auto& value) {
                return value.second.color==expected_body;
            });
        const bool face=std::ranges::any_of(imported.appearance.groups,
            [&](const auto& group) {
                return !group.faces.empty()&&(!exact_face||
                    group.style.color=="#E04020");
            });
        return body&&face;
    };
    const auto colored_step=temp/"colored.step";
    kernel.export_step(std::vector<kernel::PlacedBody>{placed},
        document::path_to_utf8(colored_step));
    auto step_colors=interchange::import_step_part(
        document::PartDocument::create_default(),{},colored_step);
    require(has_style(step_colors.document,"#123456",true),
        "STEP body or exact face color did not round-trip");
    // Two placements share a frozen definition but must never share the
    // imported feature owner in their exact face styles.
    {
        kernel::StepProduct leaf;
        leaf.name="Colored part";leaf.definition_id="colored";
        leaf.body=colored_body;leaf.appearance=colored;
        auto second=leaf;
        second.name="Second placement";second.translation={55,11,0};
        second.rotation_degrees={5,10,20};
        kernel::StepProduct pair;
        pair.definition_id="pair";pair.name="Pair";pair.children={leaf,second};
        const auto repeated=temp/"repeated-colored.step";
        kernel.export_step(pair,document::path_to_utf8(repeated));
        // The large-assembly path shares the document's color lookup.
        // Compare with independent single-definition lookups, including
        // repeated placements and another transfer with different styles.
        for(const auto& color:{"#E04020","#2040E0"}) {
            const auto path=temp/"batch-colored.step";
            auto styles=pair;
            for(auto& child:styles.children)
                child.appearance.groups.front().style.color=color;
            // Another definition has an identical local face locator but
            // a distinct explicit override. It must keep its own style.
            auto other=leaf;
            other.name="Other colour";
            other.definition_id="other-style";
            other.translation={80,22,10};
            other.appearance.groups.front().style.color="#40A060";
            styles.children.push_back(std::move(other));
            kernel.export_step(styles,document::path_to_utf8(path));
            kernel::StepSourceDocument shared(document::path_to_utf8(path));
            kernel::StepSourceDocument separate(document::path_to_utf8(path));
            std::vector<kernel::StepRequest> requests;
            for(const auto& node:interchange::inspect_step_parts(shared))
                if(!node.assembly)requests.push_back({document::path_to_utf8(path),
                    node.definition_id,{},{},"style-"+std::to_string(requests.size())});
            const auto batch=kernel.freeze_step_components(requests,&shared);
            require(batch.size()==3,"Colored STEP batch lacks a placement");
            for(std::size_t n=0;n<batch.size();++n) {
                const auto single=kernel.freeze_step_components({requests[n]},&separate).front();
                require(single.appearance==batch[n].appearance&&
                        std::ranges::any_of(single.appearance.groups,[&](const auto& group) {
                            return group.style.color==(n==2?"#40A060":color)&&!group.faces.empty();
                        }),"Batch STEP style changed across placements or source transfers");
            }
        }
        using Progress=kernel::StepImportProgress;
        workspace::Workspace progressWorkspace;
        auto owner=assembly::AssemblyDocument::create_default();
        progressWorkspace.add_assembly(owner,temp/"progress.asmz");
        workspace::AssemblyImportOptions options;
        options.output_directory=temp/"progress-files";
        options.geometry.step_progress=std::make_shared<Progress>();
        auto job=workspace::prepare_assembly_import(progressWorkspace,owner.document_id,repeated,options);
        job.calculate();
        require(options.geometry.step_progress->snapshot().phase==Progress::Phase::Preparing,
                "STEP assembly preparation phase");
        job.prepare_write(progressWorkspace);
        job.write();
        require(options.geometry.step_progress->snapshot().phase==Progress::Phase::Publishing,
                "STEP assembly publish phase");
        const auto report=job.commit(progressWorkspace);
        require(report.part_ids.size()==1&&report.files.size()==report.part_ids.size()+report.assembly_ids.size(),
                "Repeated STEP product counted as multiple native parts");
        Progress progress;
        auto result=interchange::import_step_part(
            document::PartDocument::create_default(),{},repeated,{},false,{},{},nullptr,&progress);
        require(progress.snapshot().phase==Progress::Phase::Evaluating,"STEP Part evaluation phase");
        const auto& doc=result.document;
        const auto& bodies=doc.body_history.bodies();
        require(bodies.size()==2&&doc.history.size()==2&&
            doc.history[0].id!=doc.history[1].id&&
            doc.history[0].imported_step.frozen_brep&&
            doc.history[0].imported_step.frozen_brep==doc.history[1].imported_step.frozen_brep,
            "Repeated STEP occurrence did not reuse its definition");
        const auto& first_frame=bodies[0].scope.placement;
        const auto& second_frame=bodies[1].scope.placement;
        require(std::abs(std::abs(second_frame.x-first_frame.x)-55.)<1e-7&&
                std::abs(std::abs(second_frame.y-first_frame.y)-11.)<1e-7,
            "Repeated STEP occurrences lost their distinct placements");
        for(std::size_t n=0;n<2;++n) {
            const auto prefix=doc.history[n].id+"::";
            require(std::ranges::any_of(doc.appearance.groups,[&](const auto& group) {
                return group.body_id==bodies[n].scope.id&&group.style.color=="#E04020"&&
                    !group.faces.empty()&&std::ranges::all_of(group.faces,
                        [&](const auto& face){return face.starts_with(prefix);});
            }),"Repeated STEP face color points to the wrong occurrence");
        }
    }
    for (const auto offset : {kernel::Vec3{40,-875,0},kernel::Vec3{-13,23,9}}) {
        auto candidate=step_colors.document;
        auto& placement=candidate.history.front().placement;
        placement.x=offset.x;placement.y=offset.y;placement.z=offset.z;
        placement.rotation_offset_x=placement.rotation_x=17;
        placement.rotation_offset_y=placement.rotation_y=-29;
        placement.rotation_offset_z=placement.rotation_z=83;
        auto body=*candidate.body_history.find(candidate.body_history.active_body_id());
        body.scope.placement.x=123;body.scope.placement.y=-45;
        body.scope.placement.rotation_offset_z=body.scope.placement.rotation_z=41;
        candidate.body_history.update_body(body);
        auto calculated=workspace::calculate_part_with_resolved_references(kernel,candidate);
        import_origin_test::exercise(std::move(candidate),std::move(calculated),temp/"normalized.prtz");
    }
    // A verified, freshly rebound document key can outlive a local
    // fingerprint from another build. Simulate both a normal packet and
    // the diagnostic retained by an explicitly accepted invalid import.
    for(bool diagnostic:{false,true}) {
        auto source=step_colors.document.kernel_operations().front();
        std::get<kernel::StepRequest>(source.primitive).allow_invalid_geometry=diagnostic;
        auto previous=kernel.evaluate_history({source});
        auto& branch=previous.back().body_boundaries.at(source.body.id);
        auto local=branch.get();
        local.front().source_fingerprint="prior-build";
        if(diagnostic) {
            local.front().invalid_imported_geometry=true;
            local.front().physical_properties_current=false;
            local.front().calculation_errors[source.owner_id]="accepted STEP diagnostic";
        }
        branch=std::move(local);
        kernel::FeatureGroupRequest group;
        group.allow_empty=true;
        group.reference_points.push_back({{2,3,4},{"datum","point"}});
        kernel::HistoryOperation datum{"datum",group};
        datum.body=source.body;
        const auto start=kernel::history_operation_calculation_count.load();
        const auto result=kernel::OcctKernel{}.evaluate_history_incremental({source,datum},previous);
        const auto& output=result.back().body_boundaries.at(source.body.id).back();
        const auto& input=branch.front();
        require(kernel::history_operation_calculation_count.load()==start+1 &&
            output.kernel_shape==input.kernel_shape && output.mesh.vertices==input.mesh.vertices &&
            output.mesh.triangles==input.mesh.triangles &&
            std::ranges::equal(output.mesh.triangle_references,input.mesh.triangle_references),
            "Datum replayed or changed the frozen STEP material");
        require(output.calculation_errors==input.calculation_errors &&
            output.invalid_imported_geometry==diagnostic &&
            (!diagnostic||!output.physical_properties_current),
            "Datum lost the accepted import diagnostic");
        require(std::ranges::any_of(output.mesh.original_references.points,[](const auto& point){
            return point.reference.owner_id=="datum" && point.position==kernel::Vec3{2,3,4};
        }),"Retaining STEP input skipped the new reference");
        auto moved=source;
        std::get<kernel::StepRequest>(moved.primitive).translation.x+=7.;
        const auto changed=kernel::OcctKernel{}.evaluate_history_incremental({moved,datum},previous);
        const auto& mesh=changed.back().body_boundaries.at(source.body.id).back().mesh;
        const auto min_x=[](const auto& geometry) {
            return std::ranges::min(geometry.vertices,{},&kernel::Vec3::x).x;
        };
        require(!mesh.vertices.empty()&&std::abs(min_x(mesh)-min_x(input.mesh)-7.)<1e-8,
            "Datum reused the frozen STEP after its transform changed");
        if(!diagnostic) {
            kernel::HistoryOutputPolicy policy;
            policy.reference_output_owners[source.owner_id].insert(
                {source.owner_id,"missing:face",{}});
            const auto before=kernel::history_operation_calculation_count.load();
            const auto rebuilt=kernel::OcctKernel{}.evaluate_history_recovering(
                {source,datum},previous,policy);
            require(kernel::history_operation_calculation_count.load()>=before+2 &&
                rebuilt.back().calculation_errors.empty(),
                "Missing reference coverage did not replay the import");
            auto material=source;
            material.owner_id="additional-material";
            auto& step=std::get<kernel::StepRequest>(material.primitive);
            step.reference_owner_id=material.owner_id;
            step.translation.x+=100.;
            const auto prior=kernel::history_operation_calculation_count.load();
            const auto added=kernel::OcctKernel{}.evaluate_history_incremental({source,material},previous);
            require(kernel::history_operation_calculation_count.load()>=prior+2 &&
                added.back().mesh.triangles.size()>input.mesh.triangles.size(),
                "Material suffix used a datum-only import proof");
        }
    }
    // A standalone imported operand bypasses the ordinary publication path.
    // It must still provide exact boundary references for dependent features,
    // including after movement and a cold native reload.
    {
        auto moving=step_colors.document;
        const auto owner=moving.history.front().id;
        const auto& original=step_colors.calculated.back().body_boundaries.begin()->second.front().mesh.original_references;
        require(!original.edges.empty()&&!original.triangle_references.empty(),"STEP reference fixture is empty");
        const auto edge=original.edges.front();
        const auto face=original.triangle_references.front();
        kernel::HistoryOutputPolicy policy;
        const kernel::HistoryReferenceIdentity edge_id{edge.reference.owner_id,edge.reference.semantic_key,edge.reference.instance_path};
        const kernel::HistoryReferenceIdentity face_id{face.owner_id,face.semantic_key,face.instance_path};
        policy.reference_output_owners[owner]={edge_id,face_id};
        std::vector<kernel::BodyResult> previous;
        for(bool compact:{false,true}) {
          previous.clear();
          for(double y:{0.,5.,-3.,0.}) {
            policy.final_boundary_first=compact;
            moving.history.front().placement.y=y;
            const auto result=kernel.evaluate_history_recovering(moving.kernel_operations(),previous,policy);
            require(result.back().calculation_errors.empty(),"Moved STEP boundary failed");
            const auto& boundary=result.back().body_boundaries.begin()->second.front();
            std::cout<<"STEP boundary compact="<<compact<<" y="<<y
                <<" coverage="<<boundary.history_reference_coverage.size()<<std::endl;
            require(boundary.history_reference_coverage.contains(edge_id)&&boundary.history_reference_coverage.contains(face_id),
                "Fresh standalone STEP omitted exact history reference coverage");
            const auto& edges=boundary.mesh.original_references.edges;
            const auto found=std::ranges::find_if(edges,[&](const auto& value){return value.reference==edge.reference;});
            require(found!=edges.end()&&found->points.size()==edge.points.size(),"Moved STEP lost its exact edge identity");
            for(std::size_t p=0;p<edge.points.size();++p)
                require(std::abs(found->points[p].x-edge.points[p].x)<1e-8&&
                    std::abs(found->points[p].y-edge.points[p].y-y)<1e-8&&
                    std::abs(found->points[p].z-edge.points[p].z)<1e-8,"STEP edge retained its old placement");
            moving.save(temp/"moving-step.prtz",result);
            previous.clear();moving=document::PartDocument::load(temp/"moving-step.prtz",&previous);
          }
        }
    }
    const auto colored_iges=temp/"colored.iges";
    kernel.export_iges(std::vector<kernel::PlacedBody>{placed},
        document::path_to_utf8(colored_iges));
    {
        const auto path=document::path_to_utf8(colored_iges);
        const auto ready=kernel.import_iges_model(path,"colored",0.125);
        const auto calls=kernel::body_property_integration_count.load();
        const auto frozen=kernel::freeze_iges_component(path,"colored",0.125);
        require(kernel::body_property_integration_count.load()==calls,
            "IGES capture integrated a discarded body");
        require(frozen.brep&&*frozen.brep==ready.body.kernel_shape&&
            frozen.topology==ready.body.imported_step_topology&&frozen.appearance==ready.appearance,
            "IGES history input differs from the direct kernel archive, topology or colors");
    }
    auto iges_colors=interchange::import_iges_part(
        document::PartDocument::create_default(),{},colored_iges);
    require(has_style(iges_colors.document,"#123456",true),
        "IGES body or exact face color did not round-trip");
    const auto colored_stl=temp/"colored.stl";
    kernel.export_stl(std::vector<kernel::PlacedBody>{placed},
        document::path_to_utf8(colored_stl));
    auto stl_colors=interchange::import_stl_part(
        document::PartDocument::create_default(),{},colored_stl);
    require(has_style(stl_colors.document,"#123456",false),
        "Binary STL body or facet color did not round-trip");
    stl_colors.document.save(temp/"colored-stl.prtz",
        stl_colors.calculated);
    const auto reopened_colors=document::PartDocument::load(
        temp/"colored-stl.prtz");
    require(reopened_colors.appearance==stl_colors.document.appearance,
        "Imported STL colors did not survive native save/reopen");
    // Give every triangle of the rotated fixture an explicit VisCAM color.
    // Shell sewing may reorient or replace faces, including coplanar pairs.
    {
        const auto all_facets=temp/"all-facets.stl";
        std::filesystem::copy_file(colored_stl,all_facets);
        const auto count=(std::filesystem::file_size(all_facets)-84)/50;
        std::fstream output(all_facets,std::ios::in|std::ios::out|std::ios::binary);
        output.write(std::string(80,' ').data(),80);
        for(std::size_t i=0;i<count;++i) {
            output.seekp(std::streamoff(84+i*50+48));
            output.put(char(0));output.put(char(0xfc));
        }
        output.close();
        require(bool(output),"Could not write facet colors");
        const auto result=kernel.import_stl_model(document::path_to_utf8(all_facets),"facets",.1);
        require(count>1 && result.appearance.groups.size()==1 &&
                result.appearance.groups.front().style.color=="#FF0000" &&
                result.appearance.groups.front().faces.size()==count,
                "Sewing lost the color of a rotated STL triangle");
    }
    const auto& stl=stl_colors.document.history.front();
    const auto& src=stl.imported_step;
    const auto& triangles=stl_colors.calculated.back().mesh.triangle_references;
    require(triangles.size()>1,"No STL facets to edit");
    auto opened=stl_colors.document;
    auto& edit=opened.history.front().imported_step;
    const auto deleted=triangles[0].semantic_key;
    const auto frozen=kernel::remove_imported_faces(
        {src.source_path,src.component_path,src.frozen_brep,{},stl.id,src.topology},{deleted});
    edit.frozen_brep=frozen.brep;edit.topology=frozen.topology;
    const auto surfaces=kernel.evaluate_history_incremental(opened.kernel_operations(),stl_colors.calculated);
    const auto& after=surfaces.back().mesh.triangle_references;
    require(after.size()+1==triangles.size()&&!surfaces.back().has_solid()&&
        std::ranges::none_of(after,[&](const auto& face){return face.semantic_key==deleted;}),
        "STL face edit kept the removed triangle or closed solid");
    opened.save(temp/"open-stl.prtz",surfaces);
    const auto recovered=document::PartDocument::load(temp/"open-stl.prtz");
    const auto again=kernel.evaluate_history(recovered.kernel_operations());
    require(!again.back().has_solid()&&again.back().mesh.triangle_references.size()==after.size(),
        "Edited STL lost its open surface on reopen");
    // Invalid IGES never changes the input transaction.
    write("bad.igs","invalid IGES");bool rejected_iges=false;
    try{interchange::import_iges_part(saved,regenerated,temp/"bad.igs");}catch(const std::exception&){rejected_iges=true;}
    require(rejected_iges && saved.history.size()==1,"Invalid IGES mutated target");
    std::filesystem::remove_all(temp);
    std::cout<<"STEP/IGES/STL color and model import contracts passed\n";return 0;
 } catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
