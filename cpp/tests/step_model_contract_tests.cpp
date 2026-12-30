#include "profile_solid_fixture.hpp"
#include "../modules/kernel_occt/src/periodic_step_volume.hpp"
#include <Geom_CylindricalSurface.hxx>
#include <Geom_RectangularTrimmedSurface.hxx>
#include <numbers>
#include "extrusion_volume_by_parts_oracle.hpp"
#include <zima/document/body_origin_attachment.hpp>
#include <zima/document/file_path.hpp>
#include <zima/interchange/step_model.hpp>
#include <zima/interchange/step.hpp>
#include <zima/kernel/occt_kernel.hpp>
#include <zima/kernel/step_source_document.hpp>
#include <zima/kernel/calculated_body_shape.hpp>
#include <BRepPrimAPI_MakeBox.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <BRepPrimAPI_MakeTorus.hxx>
#include <BRepAlgoAPI_Cut.hxx>
#include <BRepAlgoAPI_Common.hxx>
#include <BRepBndLib.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <Bnd_Box.hxx>
#include <gp_Cylinder.hxx>
#include <STEPControl_Reader.hxx>
#include <STEPControl_Writer.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_MakeWire.hxx>
#include <BRepBuilderAPI_MakePolygon.hxx>
#include <BRepBuilderAPI_Transform.hxx>
#include <BRepPrimAPI_MakePrism.hxx>
#include <GeomConvert.hxx>
#include <Geom_Circle.hxx>
#include <Geom_BezierCurve.hxx>
#include <Geom_BSplineCurve.hxx>
#include <Geom_BSplineSurface.hxx>
#include <Geom_SurfaceOfLinearExtrusion.hxx>
#include <Geom2d_BezierCurve.hxx>
#include <GCE2d_MakeSegment.hxx>
#include <BRep_Builder.hxx>
#include <BRepTools.hxx>
#include <BRepTools_ShapeSet.hxx>
#include <BRep_Tool.hxx>
#include <BRepGProp_Face.hxx>
#include <BRepGProp.hxx>
#include <BRepGProp_Domain.hxx>
#include <BRepGProp_VinertGK.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <BRepAdaptor_Curve2d.hxx>
#include <GeomTools.hxx>
#include <math_Function.hxx>
#include <math_KronrodSingleIntegration.hxx>
#include <math_GaussSingleIntegration.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Compound.hxx>
#include <NCollection_List.hxx>
#include <TopoDS_Shape.hxx>
#include <TopExp_Explorer.hxx>
#include <gp_Pln.hxx>
#include <sstream>
#include <STEPCAFControl_Writer.hxx>
#include <DESTEP_Parameters.hxx>
#include <TDocStd_Document.hxx>
#include <XCAFApp_Application.hxx>
#include <XCAFDoc_DocumentTool.hxx>
#include <XCAFDoc_ShapeTool.hxx>
#include <TDataStd_Name.hxx>
#include <bit>
#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>
#include <set>
#include <chrono>
#include <zima/document/viewer_packet_json.hpp>
#include <zima/document/cache_storage.hpp>
#include <nlohmann/json.hpp>
#include <QCryptographicHash>
#include <fstream>
#include <iomanip>
#include <numeric>
#include <unordered_map>
namespace {
using namespace zima;
void require(bool test,const char* message){if(!test)throw std::runtime_error(message);}
#include "step_extrusion_volume_probe.inc"
using V=kernel::Vec3;
V placed(V p,const kernel::StepProduct& n) {
    constexpr double r=3.14159265358979323846/180;
    const auto rotate=[&](double& a,double& b,double angle){const auto x=a,y=b;a=x*std::cos(angle)-y*std::sin(angle);b=x*std::sin(angle)+y*std::cos(angle);};
    rotate(p.y,p.z,n.rotation_degrees.x*r);rotate(p.z,p.x,n.rotation_degrees.y*r);rotate(p.x,p.y,n.rotation_degrees.z*r);
    return {p.x+n.translation.x,p.y+n.translation.y,p.z+n.translation.z};
}
std::pair<V,V> bounds(const std::vector<V>& points) {
    V lo{1e100,1e100,1e100},hi{-1e100,-1e100,-1e100};
    for(auto p:points){lo={std::min(lo.x,p.x),std::min(lo.y,p.y),std::min(lo.z,p.z)};hi={std::max(hi.x,p.x),std::max(hi.y,p.y),std::max(hi.z,p.z)};}return {lo,hi};
}
std::array<std::set<std::string>, 3> reference_ids(const kernel::BodyResult& body) {
    std::array<std::set<std::string>, 3> ids;
    const auto& references = body.mesh.original_references;
    for (const auto& face : references.triangle_references)
        if (face.valid()) ids[0].insert(face.owner_id + "/" + face.semantic_key);
    for (const auto& edge : references.edges)
        if (edge.reference.valid()) ids[1].insert(edge.reference.owner_id + "/" + edge.reference.semantic_key);
    for (const auto& point : references.points)
        if (point.reference.valid()) ids[2].insert(point.reference.owner_id + "/" + point.reference.semantic_key);
    return ids;
}
void check_frozen_topology(kernel::OcctKernel& kernel, kernel::BodyResult body) {
    const auto expected = reference_ids(body);
    require(!expected[0].empty() && !expected[1].empty() && !expected[2].empty(),
        "Imported curved fixture lacks source topology");
    for (int round = 0; round < 3; ++round) {
        kernel::StepRequest frozen;
        frozen.reference_owner_id = "archive-contract";
        frozen.frozen_brep = std::make_shared<const std::string>(body.kernel_shape);
        frozen.topology = body.imported_step_topology;
        body = kernel.import_step_components({frozen}, round == 1 ? 0.025 : 0.15).front();
        require(reference_ids(body) == expected,
            "B-Rep roundtrip or remeshing lost original face/edge/vertex references");
    }
    kernel::StepRequest corrupt;
    corrupt.reference_owner_id = "archive-contract";
    corrupt.frozen_brep = std::make_shared<const std::string>(body.kernel_shape);
    corrupt.topology = body.imported_step_topology;
    auto corrupted_topology=corrupt.topology.get();
    corrupted_topology.front().shape_locator = "brep-ref-v1:+2147483647 0 ";
    corrupt.topology=std::move(corrupted_topology);
    bool rejected = false;
    try { static_cast<void>(kernel.import_step_components({corrupt})); }
    catch (const std::exception&) { rejected = true; }
    require(rejected, "Invalid archive reference was silently discarded");
}
void same_bounds(const std::vector<V>& a,const std::vector<V>& b) {
    const auto [al,ah]=bounds(a);const auto [bl,bh]=bounds(b);
    require(std::max({std::abs(al.x-bl.x),std::abs(al.y-bl.y),std::abs(al.z-bl.z),std::abs(ah.x-bh.x),std::abs(ah.y-bh.y),std::abs(ah.z-bh.z)})<1e-6,
        "STEP changed a rotation, translation or unit scale");
}
kernel::BodyResult preparation_result(kernel::OcctKernel& kernel,const kernel::StepRequest& source,bool freeze,
        std::unique_ptr<kernel::StepSourceDocument> prepared={}) {
    auto request=source;
    if(freeze) {
        auto captured=kernel.freeze_step_components({source},prepared.get()).front();
        request.frozen_brep=std::move(captured.brep);request.topology=std::move(captured.topology);
        prepared.reset();
    } else {
        auto captured=kernel.import_step_components({source},.1).front();
        request.frozen_brep=std::make_shared<const std::string>(std::move(captured.kernel_shape));
        request.topology=std::move(captured.imported_step_topology);
    }
    kernel::HistoryOperation operation;operation.owner_id=source.reference_owner_id;
    operation.primitive=std::move(request);operation.mesh_deflection=.1;
    auto result=kernel.evaluate_history({operation}).back();
    require(result.source_fingerprint==kernel::history_fingerprint({operation},1),
        "STEP history did not fingerprint its own immutable input");
    return result;
}
void check_freeze_preparation(kernel::OcctKernel& kernel,const kernel::StepRequest& source) {
    const auto baseline=preparation_result(kernel,source,false);
    const auto frozen=preparation_result(kernel,source,true);
    // The full import meshes before capture and can change OCCT shape flags
    // in the input archive. Each cache must identify its own exact bytes.
    // Compare every other field, including the final BRep and topology.
    const auto output=[](const kernel::BodyResult& body) {
        auto packet=document::serialize_body_result(body);
        auto& frame=packet.at("incremental_history").at("frames").at(0);
        require(packet.at("source_fingerprint")==body.source_fingerprint &&
                frame.at("fingerprint")==body.source_fingerprint,
                "STEP replay frame lost its input fingerprint");
        frame.erase("fingerprint");
        packet.erase("source_fingerprint");
        return packet;
    };
    require(output(baseline)==output(frozen),
        "Freeze-only preparation changed final history geometry, properties or reference identity");
}
void check_invalid_frozen_shape(kernel::OcctKernel& kernel) {
    // Invalidity can be detected only after reading an archived shape.
    BRepBuilderAPI_MakePolygon bow;
    bow.Add(gp_Pnt(0,0,0));bow.Add(gp_Pnt(4,4,0));
    bow.Add(gp_Pnt(0,4,0));bow.Add(gp_Pnt(4,0,0));bow.Close();
    const auto face=BRepBuilderAPI_MakeFace(gp_Pln(gp_Pnt(0,0,0),gp_Dir(0,0,1)),bow.Wire()).Face();
    require(!BRepCheck_Analyzer(face).IsValid(),"Invalid STEP test needs crossing trims");
    BRepTools_ShapeSet archive(false,false);
    archive.Add(face);
    std::ostringstream stream;
    archive.Write(stream);archive.Write(face,stream);
    kernel::StepRequest request;
    request.reference_owner_id="crossing-trims";
    request.frozen_brep=std::make_shared<const std::string>(stream.str());
    kernel::HistoryOperation operation;
    operation.owner_id=request.reference_owner_id;
    operation.primitive=request;
    bool invalid=false;
    try {static_cast<void>(kernel.evaluate_history({operation}));}
    catch(const kernel::InvalidStepShape&) {invalid=true;}
    require(invalid,"Invalid archived geometry did not reach the STEP definition rejection path");
    request.allow_invalid_geometry=true;
    const auto diagnostic=kernel.import_step_components({request},.1);
    require(diagnostic.size()==1&&diagnostic.front().invalid_imported_geometry&&
            !diagnostic.front().physical_properties_current,
        "Diagnostic STEP import certified an invalid archived shape");
}

void check_periodic_step_volume() {
    // Converting an analytic cylinder retains the circle, but the parameter
    // of the rational spline is not the polar angle.
    constexpr double radius=4.,height=10.;
    const gp_Ax3 axis(gp_Pnt(12.,-7.,5.),gp_Dir(0.,0.,1.));
    const auto spline=GeomConvert::SurfaceToBSplineSurface(new Geom_RectangularTrimmedSurface(
        new Geom_CylindricalSurface(axis,radius),0.,2*std::numbers::pi,0.,height));
    if(!spline->IsUPeriodic())spline->SetUPeriodic();
    const double period=spline->UPeriod(),start=.79*period;
    const auto section=[&](double u0,double u1) {
        return BRepBuilderAPI_MakeFace(spline,u0,u1,0.,height,1.e-7).Face();
    };
    const auto origin=axis.Location();
    constexpr double accuracy=1e-12;
    require(!kernel::detail::periodic_step_volume(section(0.,period),origin,accuracy),
        "Unshifted periodic STEP face bypassed ordinary integration");
    for(double sweep:{period,.5*period}) {
        auto face=section(start,start+sweep);
        const auto angle=[&](double u) {
            const auto p=spline->Value(u,0.);
            return std::atan2(p.Y()-origin.Y(),p.X()-origin.X());
        };
        double arc=angle(start+sweep)-angle(start);
        if(sweep==period)arc=2.*std::numbers::pi;
        else if(arc<0.)arc+=2.*std::numbers::pi;
        const double expected=arc*radius*radius*height/3.;
        const auto reference=sweep==period?gp_Pnt(11.,-12.,4.):origin;
        const auto original=BRep_Tool::Surface(face);
        for(int sign:{1,-1}) {
            const auto volume=kernel::detail::periodic_step_volume(face,reference,accuracy);
            require(volume&&std::abs(volume->volume-sign*expected)<=accuracy*expected&&
                    volume->absolute_error<=accuracy*expected,
                "Seam-crossing STEP face lost its signed cylindrical volume");
            require(BRep_Tool::Surface(face)==original&&BRepCheck_Analyzer(face).IsValid(),
                "Volume integration changed the periodic STEP face");
            face.Reverse();
        }
    }
    // A diagonal seam yields a UV box wider than one turn even though
    // each horizontal section still covers precisely one circle.
    const double lean=.01*period;
    const gp_Pnt2d corners[]={{start,0.},{start+period,0.},
        {start+period+lean,height},{start+lean,height}};
    BRepBuilderAPI_MakeWire border;
    for(int i=0;i<4;++i)
        border.Add(BRepBuilderAPI_MakeEdge(GCE2d_MakeSegment(corners[i],corners[(i+1)%4]).Value(),spline));
    const auto tilted=BRepBuilderAPI_MakeFace(spline,border.Wire(),true).Face();
    const auto value=kernel::detail::periodic_step_volume(tilted,origin,accuracy);
    const double full=2.*std::numbers::pi*radius*radius*height/3.;
    require(value&&std::abs(value->volume-full)<=full*accuracy,
        "An overlapping UV box suppressed or clipped periodic STEP integration");
}

void check_shared_source(kernel::OcctKernel& kernel,const std::filesystem::path& path) {
    auto prepared=std::make_unique<kernel::StepSourceDocument>(document::path_to_utf8(path));
    const auto nodes=interchange::inspect_step_parts(*prepared);
    const auto leaf=std::find_if(nodes.begin(),nodes.end(),[](const auto& node){return !node.assembly;});
    require(leaf!=nodes.end(),"Shared STEP fixture has no leaf");
    kernel::StepRequest request{document::path_to_utf8(path),leaf->definition_id,{},{},"shared-source-proof"};
    const auto baseline=preparation_result(kernel,request,true);
    std::stop_source stop;
    using Progress=kernel::StepImportProgress;
    Progress progress,other;
    auto cancellable=std::make_unique<kernel::StepSourceDocument>(document::path_to_utf8(path),
        "STEP fixture transfer failed",stop.get_token(),&progress);
    require(progress.snapshot()==Progress::Snapshot{Progress::Phase::Structure},"STEP structure status");
    const auto completed=preparation_result(kernel,request,true,std::move(cancellable));
    require(progress.snapshot()==Progress::Snapshot{Progress::Phase::Geometry,1,1}
            &&other.snapshot()==Progress::Snapshot{},"STEP count or import isolation");
    require(document::serialize_body_result(baseline)==document::serialize_body_result(completed),
        "Enabling STEP cancellation changed the imported geometry or identities");
    auto interrupted=std::make_unique<kernel::StepSourceDocument>(document::path_to_utf8(path),
        "STEP fixture transfer failed",stop.get_token(),&other);
    stop.request_stop();
    bool cancelled=false;
    try {static_cast<void>(kernel.freeze_step_components({request},interrupted.get(),true));}
    catch(const kernel::StepImportCancelled&) {cancelled=true;}
    require(cancelled,"Cancellation was treated as a skippable invalid STEP component");
    require(other.snapshot()==Progress::Snapshot{Progress::Phase::Geometry,0,1}
            &&progress.snapshot().done==1,"Cancelled import advanced its counter or another document");
    interrupted.reset();
    auto foreign=request;foreign.source_path+=".other";
    bool rejected=false;
    try {static_cast<void>(kernel.freeze_step_components({foreign},prepared.get()));}
    catch(const std::invalid_argument&) {rejected=true;}
    require(rejected,"Prepared STEP document accepted a different source");
    auto missing=request;missing.component_path="0:999999";rejected=false;
    try {static_cast<void>(kernel.freeze_step_components({missing},prepared.get()));}
    catch(const std::runtime_error&) {rejected=true;}
    require(rejected,"Prepared STEP document accepted a missing definition");
    // This is an owned generated fixture, never a user's STEP file. Capturing
    // while its path is absent proves that the operation reuses the transfer.
    const auto held=path.string()+".held";
    std::filesystem::rename(path,held);
    kernel::BodyResult shared;
    try {shared=preparation_result(kernel,request,true,std::move(prepared));}
    catch(...) {std::filesystem::rename(held,path);throw;}
    std::filesystem::rename(held,path);
    require(document::serialize_body_result(baseline)==document::serialize_body_result(shared),
        "Shared STEP transfer changed geometry, properties or persisted references");
}
void check_changed_source(kernel::OcctKernel& kernel,const std::filesystem::path& directory) {
    const auto path=directory/"changed-source.step";
    const auto write=[&](double width) {
        STEPControl_Writer writer;
        require(writer.Transfer(BRepPrimAPI_MakeBox(width,3,4).Shape(),STEPControl_AsIs)==IFSelect_RetDone,
            "Changed source transfer failed");
        require(writer.Write(path.string().c_str())==IFSelect_RetDone,"Changed source write failed");
    };
    const auto capture=[&]() {
        auto prepared=std::make_unique<kernel::StepSourceDocument>(document::path_to_utf8(path));
        const auto nodes=interchange::inspect_step_parts(*prepared);
        const auto leaf=std::find_if(nodes.begin(),nodes.end(),[](const auto& node){return !node.assembly;});
        require(leaf!=nodes.end(),"Changed source has no leaf");
        return preparation_result(kernel,{document::path_to_utf8(path),leaf->definition_id,{},{},"changed-source-proof"},
            true,std::move(prepared));
    };
    write(2);const auto first=capture();
    write(5);const auto second=capture();
    require(std::abs(first.volume-24)<1e-8&&std::abs(second.volume-60)<1e-8,
        "A later import reused stale geometry for the same filename");
}
void check_independent_bodies(const std::filesystem::path& path,bool test_variations=false) {
    // Both runs consume the same frozen bytes, persistent owners and placements.
    const auto flag="ZIMA_CPP_TEST_FORCE_SERIAL_STEP_BODIES";
    const auto original=qgetenv(flag);
    qunsetenv(flag);
    auto imported=interchange::import_step_part(document::PartDocument::create_default(),{},path);
    const auto operations=imported.document.kernel_operations();
    require(operations.size()>=8&&operations.size()==imported.calculated.size(),
        "Expected an independent STEP Body per occurrence");
    qputenv(flag,"1");
    kernel::OcctKernel serial;
    const auto reference=serial.evaluate_history_incremental(operations,{});
    if(original.isNull())qunsetenv(flag);else qputenv(flag,original);
    require(reference.size()==imported.calculated.size(),"STEP Body count changed");
    for(std::size_t i=0;i<reference.size();++i)
        require(document::serialize_body_result(reference[i])==
                document::serialize_body_result(imported.calculated[i]),
            "STEP Body scheduling changed geometry, order, references or properties");
    if(!test_variations)return;
    auto changed=operations;
    const auto& source=std::get<kernel::StepRequest>(changed.front().primitive);
    std::size_t count{};
    for(auto& op:changed) {
        auto& step=std::get<kernel::StepRequest>(op.primitive);
        if(step.frozen_brep!=source.frozen_brep||!step.topology.shares_with(source.topology))continue;
        if(++count==2)step.translation={3.,-4.,7.};
        if(count==3)op.mesh_deflection=0.025;
    }
    require(count>=4,"STEP reuse test needs four matching frozen definitions");
    kernel::FaceMeasurementScope deferred(false);
    qunsetenv(flag);
    const auto scheduled=kernel::OcctKernel{}.evaluate_history_incremental(changed,{});
    qputenv(flag,"1");
    const auto fresh=kernel::OcctKernel{}.evaluate_history_incremental(changed,{});
    if(original.isNull())qunsetenv(flag);else qputenv(flag,original);
    require(scheduled.size()==fresh.size(),"Changed STEP history lost occurrences");
    for(std::size_t i=0;i<fresh.size();++i)
        require(document::serialize_body_result(fresh[i])==document::serialize_body_result(scheduled[i]),
            "Repeated STEP placement, deflection or deferred measurements crossed owners");
}
}
int main(int argc,char** argv) {
    try {
        kernel::OcctKernel kernel;
        if(argc==3&&std::string_view(argv[1])=="--compare-independent-bodies") {
            check_independent_bodies(std::filesystem::absolute(std::filesystem::u8path(argv[2])));
            std::cout<<"Serial and scheduled STEP Body packets match"<<std::endl;
            return 0;
        }
        if(argc==4&&(std::string_view(argv[1])=="--raw-step-cut-performance"||
                std::string_view(argv[1])=="--raw-step-zima-cut-performance")) {
            const bool product=std::string_view(argv[1])=="--raw-step-zima-cut-performance";
            const auto mode=std::string_view(argv[3]);
            require(mode=="parallel"||mode=="serial"||(product&&mode=="auto"),
                "Unknown STEP Boolean mode");
            const auto input=std::filesystem::absolute(std::filesystem::u8path(argv[2]));
            STEPControl_Reader reader;
            auto started=std::chrono::steady_clock::now();
            require(reader.ReadFile(document::path_to_utf8(input).c_str())==IFSelect_RetDone,
                "Cannot read STEP Boolean input");
            const auto read_ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-started).count();
            started=std::chrono::steady_clock::now();
            require(reader.TransferRoots()>0,"Cannot transfer STEP Boolean input");
            const auto shape=reader.OneShape();
            require(!shape.IsNull(),"STEP Boolean input is empty");
            const auto transfer_ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-started).count();
            Bnd_Box bounds;BRepBndLib::AddOptimal(shape,bounds,false,false);
            double xmin{},ymin{},zmin{},xmax{},ymax{},zmax{};bounds.Get(xmin,ymin,zmin,xmax,ymax,zmax);
            const double margin=std::max({xmax-xmin,ymax-ymin,zmax-zmin})*.02+1.;
            const double split=xmin+(xmax-xmin)*.5;
            const auto tool=BRepPrimAPI_MakeBox(gp_Pnt(split,ymin-margin,zmin-margin),
                gp_Pnt(xmax+margin,ymax+margin,zmax+margin)).Shape();
            if(product) {
                qunsetenv("ZIMA_CPP_TEST_FORCE_SERIAL_BOOLEANS");
                qunsetenv("ZIMA_CPP_TEST_FORCE_PARALLEL_BOOLEANS");
                if(mode=="serial")qputenv("ZIMA_CPP_TEST_FORCE_SERIAL_BOOLEANS","1");
                if(mode=="parallel")qputenv("ZIMA_CPP_TEST_FORCE_PARALLEL_BOOLEANS","1");
                std::ostringstream target_archive,tool_archive;
                BRepTools::Write(shape,target_archive);BRepTools::Write(tool,tool_archive);
                kernel::BodyResult target,cutter;
                target.kernel_shape=target_archive.str();cutter.kernel_shape=tool_archive.str();
                kernel::AggregatePropertyScope ordinary_edit(kernel::AggregatePropertyDemand::Deferred);
                kernel::FaceMeasurementScope deferred_faces(false);
                started=std::chrono::steady_clock::now();
                const auto result=kernel.subtract_bodies(target,cutter,{},{},.001,.1);
                const auto cut_ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-started).count();
                const auto packet=document::serialize_body_result(result).dump();
                const auto digest=QCryptographicHash::hash(QByteArrayView(packet.data(),packet.size()),QCryptographicHash::Sha256);
                std::cout<<"ZIMA STEP cut mode="<<mode<<" read_ms="<<read_ms
                    <<" transfer_ms="<<transfer_ms<<" cut_packet_ms="<<cut_ms
                    <<" vertices="<<result.mesh.vertices.size()<<" triangles="<<result.mesh.triangles.size()/3
                    <<" edges="<<result.mesh.edges.size()<<" packet="<<digest.toHex().constData()<<std::endl;
                return 0;
            }
            const bool parallel=mode=="parallel";
            BRepAlgoAPI_Cut cut;NCollection_List<TopoDS_Shape> arguments,tools;
            arguments.Append(shape);tools.Append(tool);cut.SetArguments(arguments);cut.SetTools(tools);
            cut.SetToFillHistory(true);cut.SetFuzzyValue(.001);cut.SetRunParallel(parallel);
            started=std::chrono::steady_clock::now();cut.Build();
            const auto cut_ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-started).count();
            require(cut.IsDone()&&!cut.Shape().IsNull(),"STEP Boolean cut failed");
            started=std::chrono::steady_clock::now();
            const bool valid=BRepCheck_Analyzer(cut.Shape()).IsValid();
            const auto validation_ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-started).count();
            require(valid,"STEP Boolean result is invalid");
            std::size_t input_solids{},output_solids{},output_faces{};
            for(TopExp_Explorer it(shape,TopAbs_SOLID);it.More();it.Next())++input_solids;
            for(TopExp_Explorer it(cut.Shape(),TopAbs_SOLID);it.More();it.Next())++output_solids;
            for(TopExp_Explorer it(cut.Shape(),TopAbs_FACE);it.More();it.Next())++output_faces;
            std::cout<<"Raw STEP cut mode="<<argv[3]<<" read_ms="<<read_ms
                <<" transfer_ms="<<transfer_ms<<" cut_ms="<<cut_ms
                <<" validation_ms="<<validation_ms<<" input_solids="<<input_solids
                <<" output_solids="<<output_solids<<" output_faces="<<output_faces<<std::endl;
            return 0;
        }
        if(argc==3&&std::string_view(argv[1])=="--recalculate-native-equivalence") {
            std::vector<kernel::BodyResult> stored;
            const auto native=document::PartDocument::load(std::filesystem::u8path(argv[2]),&stored);
            require(!stored.empty(),"Native equivalence probe has no saved boundaries");
            const auto digest=[](const kernel::BodyResult& result) {
                const auto text=document::serialize_body_result(result).dump();
                return QCryptographicHash::hash(QByteArrayView(text.data(),static_cast<qsizetype>(text.size())),QCryptographicHash::Sha256);
            };
            std::vector<QByteArray> expected;for(const auto& body:stored)expected.push_back(digest(body));
            const auto started=std::chrono::steady_clock::now();
            const auto calculated=kernel.evaluate_history(native.kernel_operations());
            std::cout<<"Fresh native history calculation ms="<<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-started).count()<<std::endl;
            require(calculated.size()==stored.size(),"Recalculation changed the native boundary count");
            for(std::size_t index=0;index<calculated.size();++index) {
                const auto actual=digest(calculated[index]);
                std::cout<<"Boundary "<<index<<" stored="<<expected[index].toHex().constData()<<" recalculated="<<actual.toHex().constData()<<std::endl;
                require(actual==expected[index],"Recalculation changed the complete geometry/properties/reference packet");
            }
            std::cout<<"Complete native packets match after fresh calculation\n";return 0;
        }
        if(argc==4&&(std::string_view(argv[1])=="--native-incremental-performance"||
                std::string_view(argv[1])=="--native-incremental-cache-performance")) {
            // Read-only measurement on an existing input and its edited native
            // definition. Keep loading and the complete packet digest outside
            // the explicit incremental calculation interval.
            const auto loaded=std::chrono::steady_clock::now();
            std::vector<kernel::BodyResult> prefix;
            const auto source=document::PartDocument::load(std::filesystem::u8path(argv[2]),&prefix);
            const auto edited=document::PartDocument::load(std::filesystem::u8path(argv[3]));
            require(!prefix.empty(),"Incremental performance input has no calculated geometry");
            const auto operations=edited.kernel_operations();
            const auto original_operations=source.kernel_operations();
            require(kernel::history_fingerprint(original_operations,original_operations.size())!=
                kernel::history_fingerprint(operations,operations.size()),"Incremental performance definitions are unchanged");
            std::cout<<"Incremental native load ms="<<std::chrono::duration<double,std::milli>(
                std::chrono::steady_clock::now()-loaded).count()<<" boundaries="<<prefix.size()<<std::endl;
            kernel::AggregatePropertyScope ordinary_edit(kernel::AggregatePropertyDemand::DeferredAdaptive);
            kernel::FaceMeasurementScope deferred_faces(false);
            const auto started=std::chrono::steady_clock::now();
            const auto calculated=kernel.evaluate_history_incremental(operations,prefix);
            std::cout<<"Incremental native calculation ms="<<std::chrono::duration<double,std::milli>(
                std::chrono::steady_clock::now()-started).count()<<" boundaries="<<calculated.size()<<std::endl;
            require(!calculated.empty()&&calculated.back().has_solid(),"Incremental performance result has no solid");
            for(std::size_t index=0;index<calculated.size();++index) {
                require(calculated[index].calculation_errors.empty(),"Incremental performance calculation is unresolved");
                if(std::string_view(argv[1])=="--native-incremental-cache-performance") {
                    // Complete current native encoding, without expanding the
                    // same immutable surfaces for every retained boundary.
                    // Cache contracts independently verify byte/block parity
                    // against the ordinary expanded writer. Do not compare
                    // this digest with the expanded-JSON diagnostic below.
                    document::CacheStorageSources sources;
                    auto packet=document::serialize_body_result(calculated[index],true,true,nullptr,true,&sources);
                    const auto text=document::pack_cache_storage(std::move(packet),&sources).dump();
                    std::cout<<"Incremental packed boundary "<<index<<" sha256="
                        <<QCryptographicHash::hash(QByteArrayView(text.data(),static_cast<qsizetype>(text.size())),QCryptographicHash::Sha256).toHex().constData()
                        <<" bytes="<<text.size()<<" vertices="<<calculated[index].mesh.vertices.size()
                        <<" triangles="<<calculated[index].mesh.triangles.size()/3<<std::endl;
                    continue;
                }
                const auto packet=document::serialize_body_result(calculated[index]);
                QCryptographicHash digest(QCryptographicHash::Sha256);
                // Preserve the exact compact JSON text while releasing each
                // top-level field's temporary text before the next one.
                digest.addData(QByteArrayView("{",1));bool first=true;
                for(auto field=packet.begin();field!=packet.end();++field) {
                    if(!first)digest.addData(QByteArrayView(",",1));first=false;
                    const auto name=nlohmann::json(field.key()).dump();
                    digest.addData(QByteArrayView(name.data(),static_cast<qsizetype>(name.size())));
                    digest.addData(QByteArrayView(":",1));
                    const auto text=field.value().dump();
                    const QByteArrayView bytes(text.data(),static_cast<qsizetype>(text.size()));
                    digest.addData(bytes);
                    std::cout<<"Incremental field boundary="<<index<<" key="<<field.key()
                        <<" sha256="<<QCryptographicHash::hash(bytes,QCryptographicHash::Sha256).toHex().constData()
                        <<" bytes="<<text.size()<<std::endl;
                }
                digest.addData(QByteArrayView("}",1));
                std::cout<<"Incremental boundary "<<index<<" sha256="<<digest.result().toHex().constData()
                    <<" vertices="<<calculated[index].mesh.vertices.size()
                    <<" triangles="<<calculated[index].mesh.triangles.size()/3<<std::endl;
            }
            return 0;
        }
        if(argc==3&&std::string_view(argv[1])=="--native-extrusion-volume-profile") {
            verify_extrusion_volume_reduction(argv[2]);return 0;
        }
        if(argc==3&&std::string_view(argv[1])=="--native-extrusion-trim-bounds") {
            inspect_extrusion_trim_bounds(argv[2]);return 0;
        }
        if(argc==3&&std::string_view(argv[1])=="--native-surface-structure-profile") {
            // Read-only support inventory. This does not classify an
            // approximate extrusion as an exact production integration case.
            std::vector<kernel::BodyResult> bodies;
            static_cast<void>(document::PartDocument::load(std::filesystem::u8path(argv[2]),&bodies));
            require(!bodies.empty(),"Surface inventory has no calculated body");
            const auto shape=kernel::read_calculated_body_shape(bodies.back());
            require(!shape.IsNull(),"Surface inventory has no exact solid");
            std::map<int,std::size_t> kinds;
            std::map<std::tuple<int,int,int,int,bool,bool>,std::size_t> splines;
            std::size_t separable{},linear_u{},linear_v{};
            double maximum_separable_residual{};
            const bool describe_faces=std::getenv("ZIMA_CPP_PROFILE_STRUCTURE_FACES")!=nullptr;
            std::size_t diagnostic_index{};
            for(TopExp_Explorer it(shape,TopAbs_FACE);it.More();it.Next()) {
                const auto face=TopoDS::Face(it.Current());
                ++kinds[int(BRepAdaptor_Surface(face).GetType())];
                const auto spline=Handle(Geom_BSplineSurface)::DownCast(BRep_Tool::Surface(face));
                // Match the index in the ordered physical-properties worker
                // loop. This read-only inventory identifies expensive support
                // and trim structures without timing another integration.
                if(face.Orientation()==TopAbs_FORWARD||face.Orientation()==TopAbs_REVERSED) {
                    if(describe_faces) {
                        BRepGProp_Face support(face,true);
                        std::size_t curves{};int maximum_trim_spans{};
                        for(BRepGProp_Domain domain(face);domain.More();domain.Next()) {
                            ++curves;
                            if(support.Load(domain.Value()))maximum_trim_spans=std::max(maximum_trim_spans,support.LIntSubs());
                        }
                        std::cout<<"Face structure diagnostic_index="<<diagnostic_index
                            <<" kind="<<int(BRepAdaptor_Surface(face).GetType())
                            <<" surface_spans="<<support.SUIntSubs()<<','<<support.SVIntSubs()
                            <<" curves="<<curves<<" max_trim_spans="<<maximum_trim_spans;
                        if(!spline.IsNull())std::cout<<" degree="<<spline->UDegree()<<','<<spline->VDegree()
                            <<" poles="<<spline->NbUPoles()<<','<<spline->NbVPoles()
                            <<" rational="<<spline->IsURational()<<','<<spline->IsVRational();
                        std::cout<<'\n';
                    }
                    ++diagnostic_index;
                }
                if(spline.IsNull())continue;
                ++splines[{spline->UDegree(),spline->VDegree(),spline->NbUPoles(),spline->NbVPoles(),
                    spline->IsURational(),spline->IsVRational()}];
                double residual{};
                const auto zero=spline->Pole(1,1).XYZ();
                for(int u=1;u<=spline->NbUPoles();++u)for(int v=1;v<=spline->NbVPoles();++v)
                    residual=std::max(residual,(spline->Pole(u,v).XYZ()-spline->Pole(u,1).XYZ()-
                        spline->Pole(1,v).XYZ()+zero).Modulus());
                if(residual<=1e-10) {
                    ++separable;maximum_separable_residual=std::max(maximum_separable_residual,residual);
                    linear_u+=spline->UDegree()==1&&spline->NbUPoles()==2;
                    linear_v+=spline->VDegree()==1&&spline->NbVPoles()==2;
                }
            }
            for(const auto& [kind,count]:kinds)std::cout<<"Surface kind="<<kind<<" count="<<count<<'\n';
            for(const auto& [key,count]:splines) {
                const auto [ud,vd,up,vp,ur,vr]=key;
                std::cout<<"Spline degree="<<ud<<','<<vd<<" poles="<<up<<','<<vp
                    <<" rational="<<ur<<','<<vr<<" count="<<count<<'\n';
            }
            std::cout<<std::setprecision(17)<<"Diagnostic separable control nets="<<separable
                <<" linear_u="<<linear_u<<" linear_v="<<linear_v<<" maximum_residual="<<maximum_separable_residual<<'\n';
            return 0;
        }
        if(argc==3&&std::string_view(argv[1])=="--native-physical-analysis-profile") {
            std::vector<kernel::BodyResult> boundaries;
            static_cast<void>(document::PartDocument::load(std::filesystem::u8path(argv[2]),&boundaries));
            require(!boundaries.empty(),"Physical analysis probe lacks calculated data");
            const auto digest=[](const kernel::BodyResult& body) {
                document::CacheStorageSources sources;
                auto packet=document::serialize_body_result(body,true,true,nullptr,true,&sources);
                const auto text=document::pack_cache_storage(std::move(packet),&sources).dump();
                return QCryptographicHash::hash(QByteArrayView(text.data(),static_cast<qsizetype>(text.size())),QCryptographicHash::Sha256);
            };
            std::size_t count{};
            const auto verify=[&](auto&& self,const kernel::BodyResult& source)->void {
                if(source.kernel_shape==kernel::kernel_body_compound) {
                    for(const auto& id:source.kernel_compound_bodies)self(self,source.body_outputs.at(id).get());
                    return;
                }
                require(source.physical_properties_current&&!source.kernel_shape.empty(),"Physical probe needs completed exact analysis");
                const auto expected=digest(source);auto body=source;body.physical_properties_current=false;
                const auto started=std::chrono::steady_clock::now();kernel.ensure_body_properties(body);
                const auto elapsed=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-started).count();
                std::cout<<std::setprecision(17)<<"Physical analysis body="<<count<<" ms="<<elapsed
                    <<" expected_volume="<<source.volume<<" actual_volume="<<body.volume
                    <<" difference="<<body.volume-source.volume
                    <<" relative="<<(body.volume-source.volume)/source.volume
                    <<" tensor_equal="<<(body.volume_integrals==source.volume_integrals)
                    <<" area_equal="<<(body.surface_area==source.surface_area)
                    <<" surface_centroid_equal="<<(body.surface_centroid==source.surface_centroid)<<std::endl;
                if(body.volume_integrals!=source.volume_integrals||body.surface_area!=source.surface_area||
                        body.surface_centroid!=source.surface_centroid) {
                    const auto describe=[](const char* label,const kernel::BodyResult& value) {
                        std::cout<<label<<" area="<<value.surface_area;
                        if(value.surface_centroid)std::cout<<" surface_centroid="<<value.surface_centroid->x<<','<<value.surface_centroid->y<<','<<value.surface_centroid->z;
                        if(value.volume_integrals) {
                            const auto& p=*value.volume_integrals;
                            std::cout<<" centroid="<<p.centroid.x<<','<<p.centroid.y<<','<<p.centroid.z<<" inertia=";
                            for(const auto scalar:p.inertia)std::cout<<scalar<<',';
                        }
                        std::cout<<std::endl;
                    };
                    describe("Stored properties",source);describe("Recomputed properties",body);
                }
                require(std::abs(body.volume-source.volume)<=2e-12*std::max(1.,std::abs(source.volume)),
                    "Physical volume exceeds the combined 1e-12 integration tolerances");
                require(body.volume_integrals==source.volume_integrals&&body.surface_area==source.surface_area&&
                    body.surface_centroid==source.surface_centroid&&body.solid_present==source.solid_present,
                    "Physical reduction changed independent tensor/area/solid data");
                body.volume=source.volume;body.physical_properties_current=source.physical_properties_current;
                require(digest(body)==expected,"Physical analysis changed complete nonphysical native data");++count;
            };
            verify(verify,boundaries.back());require(count>0,"Physical probe did not analyze a body");
            std::cout<<"Physical analysis: combined volume tolerance, unchanged tensor/area and complete native data passed\n";
            return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="--extrusion-volume-analytic-contract") {
            verify_extrusion_volume_analytic_cases();return 0;
        }
        if(argc==4&&(std::string_view(argv[1])=="--native-face-delta-profile"||
                std::string_view(argv[1])=="--native-integral-input-delta-profile")) {
            // Read-only feasibility probe, not the production analysis path.
            // Compare exact standalone face archives (no display triangles),
            // respecting duplicate occurrences and orientation. Integrate the
            // unmatched oriented boundaries at one common reference point.
            const auto load=[](const char* path) {
                std::vector<kernel::BodyResult> bodies;
                static_cast<void>(document::PartDocument::load(std::filesystem::u8path(path),&bodies));
                require(!bodies.empty()&&bodies.back().physical_properties_current,
                    "Face delta probe requires independently completed native analysis");
                auto shape=kernel::read_calculated_body_shape(bodies.back());
                require(!shape.IsNull(),"Face delta probe has no exact solid");
                return std::pair{shape,bodies.back().volume};
            };
            const auto [before,before_volume]=load(argv[2]);
            const auto [after,after_volume]=load(argv[3]);
            const auto faces=[](const TopoDS_Shape& shape) {
                std::vector<TopoDS_Face> result;
                for(TopExp_Explorer it(shape,TopAbs_FACE);it.More();it.Next())
                    if(it.Current().Orientation()==TopAbs_FORWARD||it.Current().Orientation()==TopAbs_REVERSED)
                        result.push_back(TopoDS::Face(it.Current()));
                return result;
            };
            const auto old_faces=faces(before),new_faces=faces(after);
            // The archive diagnostic also compares unrelated 3D edge data,
            // vertex tolerances and other supporting pcurves. This separate
            // read-only probe compares the actual GK integration inputs.
            // Intern complete geometry text, never just a hash. Retain the
            // handles too: a planar pcurve may be constructed on demand.
            const bool integral_inputs=std::string_view(argv[1])=="--native-integral-input-delta-profile";
            std::unordered_map<std::string,std::size_t> geometry_text;
            std::unordered_map<const Geom_Surface*,std::pair<Handle(Geom_Surface),std::size_t>> surface_ids;
            std::unordered_map<const Geom2d_Curve*,std::pair<Handle(Geom2d_Curve),std::size_t>> curve_ids;
            const auto intern=[&](const auto& geometry,auto& identities) {
                require(!geometry.IsNull(),"Integral input signature lacks exact geometry");
                if(const auto found=identities.find(geometry.get());found!=identities.end())return found->second.second;
                std::ostringstream stream;stream.imbue(std::locale::classic());stream<<std::setprecision(17);
                GeomTools::Write(geometry,stream);
                const auto [found,inserted]=geometry_text.emplace(stream.str(),geometry_text.size());
                identities.emplace(geometry.get(),std::pair{geometry,found->second});return found->second;
            };
            const auto signature=[&](const TopoDS_Face& face) {
                std::ostringstream stream;
                if(!integral_inputs) {
                    BRepTools::Write(face,stream,false,false,TopTools_FormatVersion_CURRENT);
                    return stream.str();
                }
                stream.imbue(std::locale::classic());stream<<std::setprecision(17);
                TopLoc_Location location;const auto surface=BRep_Tool::Surface(face,location);
                stream<<intern(surface,surface_ids)<<' '<<int(face.Orientation())<<' '<<(face.NbChildren()==0)<<' ';
                const auto& transform=location.Transformation();
                for(int row=1;row<=3;++row)for(int col=1;col<=4;++col)stream<<transform.Value(row,col)<<' ';
                BRepGProp_Face support(face,true);double u0,u1,v0,v1;support.Bounds(u0,u1,v0,v1);
                stream<<u0<<' '<<u1<<' '<<v0<<' '<<v1<<' ';
                for(BRepGProp_Domain domain(face);domain.More();domain.Next()) {
                    double first,last;const auto edge=domain.Value();
                    const auto curve=BRep_Tool::CurveOnSurface(edge,surface,location,first,last);
                    stream<<intern(curve,curve_ids)<<' '<<int(edge.Orientation())<<' '<<first<<' '<<last<<' ';
                }
                return stream.str();
            };
            const auto started=std::chrono::steady_clock::now();
            std::unordered_map<std::string,std::vector<std::size_t>> originals;
            for(std::size_t index=0;index<old_faces.size();++index)
                originals[signature(old_faces[index])].push_back(index);
            std::vector<bool> retained(old_faces.size());
            std::vector<TopoDS_Face> added,removed;
            std::size_t unchanged{};
            for(const auto& face:new_faces) {
                const auto found=originals.find(signature(face));
                if(found==originals.end()||found->second.empty())added.push_back(face);
                else {retained[found->second.back()]=true;found->second.pop_back();++unchanged;}
            }
            for(std::size_t index=0;index<old_faces.size();++index)
                if(!retained[index])removed.push_back(old_faces[index]);
            originals.clear();
            std::cout<<"Exact face delta old="<<old_faces.size()<<" new="<<new_faces.size()
                <<" unchanged="<<unchanged<<" removed="<<removed.size()<<" added="<<added.size()
                <<" integral_inputs="<<integral_inputs<<" distinct_geometry="<<geometry_text.size()
                <<" matching_ms="<<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-started).count()<<std::endl;
            if(integral_inputs) {
                std::map<int,std::pair<std::size_t,std::size_t>> kinds;
                for(const auto& face:removed)++kinds[int(BRepAdaptor_Surface(face).GetType())].first;
                for(const auto& face:added)++kinds[int(BRepAdaptor_Surface(face).GetType())].second;
                for(const auto& [kind,counts]:kinds)
                    std::cout<<"Changed integral support kind="<<kind<<" removed="<<counts.first<<" added="<<counts.second<<std::endl;
            }
            gp_XYZ sum(0,0,0);std::size_t count{};
            for(TopExp_Explorer it(before,TopAbs_VERTEX);it.More();it.Next(),++count)
                sum+=BRep_Tool::Pnt(TopoDS::Vertex(it.Current())).XYZ();
            require(count>0,"Face delta probe lacks exact vertices");sum/=double(count);
            const gp_Pnt location(sum);
            const auto integrate=[&](const std::vector<TopoDS_Face>& selected,bool prefix=false) {
                double volume{},error{};
                for(const auto& source:selected) {
                    const auto face_started=std::chrono::steady_clock::now();
                    if(prefix)if(const auto reduced=kernel::detail::try_cached_extrusion_volume_integral(source,location,1e-12)) {
                        volume+=reduced->volume;error+=reduced->absolute_error/std::max(1.,std::abs(reduced->volume));continue;
                    }
                    BRepGProp_Face face(source,true);BRepGProp_Domain domain(source);
                    BRepGProp_VinertGK contribution;contribution.SetLocation(location);
                    const auto reached=source.NbChildren()==0?contribution.Perform(face,1e-12,false,false):
                        contribution.Perform(face,domain,1e-12,false,false);
                    require(std::isfinite(reached)&&reached>=0.,"Face delta integration failed");
                    volume+=contribution.Mass();error+=reached;
                    const auto seconds=std::chrono::duration<double>(std::chrono::steady_clock::now()-face_started).count();
                    if(seconds>.5)std::cout<<"Changed integral slow face kind="<<int(BRepAdaptor_Surface(source).GetType())
                        <<" seconds="<<seconds<<std::endl;
                }
                return std::pair{volume,error};
            };
            const auto integration=std::chrono::steady_clock::now();
            const auto [lost,lost_error]=integrate(removed);
            const auto [gained,gained_error]=integrate(added);
            const auto estimate=before_volume-lost+gained;
            std::cout<<std::setprecision(17)<<"Face delta volume before="<<before_volume<<" full_after="<<after_volume
                <<" estimated_after="<<estimate<<" difference="<<estimate-after_volume
                <<" removed="<<lost<<" added="<<gained<<" reported_error_sum="<<lost_error+gained_error
                <<" integration_ms="<<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-integration).count()<<std::endl;
            if(std::getenv("ZIMA_CPP_TEST_INTEGRAL_ORIGIN_DIAGNOSTIC")) {
                // A whole solid normally cancels reference-point terms. Verify
                // that cancellation on the actual trimmed STEP before reusing
                // aggregate volume across a change in OCCT's vertex average.
                gp_XYZ next_sum(0,0,0);std::size_t next_count{};
                for(TopExp_Explorer it(after,TopAbs_VERTEX);it.More();it.Next(),++next_count)
                    next_sum+=BRep_Tool::Pnt(TopoDS::Vertex(it.Current())).XYZ();
                require(next_count>0,"Origin diagnostic lacks result vertices");next_sum/=double(next_count);
                const auto started=std::chrono::steady_clock::now();
                const auto [common_volume,common_error]=integrate(new_faces,true);
                std::cout<<"Integral origin diagnostic before="<<location.X()<<','<<location.Y()<<','<<location.Z()
                    <<" after="<<next_sum.X()<<','<<next_sum.Y()<<','<<next_sum.Z()
                    <<" common_origin_full_after="<<common_volume<<" delta_estimate="<<estimate
                    <<" estimate_minus_common="<<estimate-common_volume
                    <<" common_minus_stored="<<common_volume-after_volume
                    <<" reported_error_sum="<<common_error
                    <<" full_ms="<<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-started).count()<<std::endl;
            }
            std::cout<<"Diagnostic only: centroid, inertia, area, error bounds and lifecycle are not verified\n";
            return 0;
        }
        if(argc==4&&std::string_view(argv[1])=="--native-save-performance") {
            const auto output=std::filesystem::u8path(argv[3]);
            require(!std::filesystem::exists(output),"Native performance output already exists");
            const auto started=std::chrono::steady_clock::now();
            std::vector<kernel::BodyResult> calculated;
            const auto native=document::PartDocument::load(std::filesystem::u8path(argv[2]),&calculated);
            std::cout<<"Native performance load ms="<<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-started).count()<<" boundaries="<<calculated.size()<<std::endl;
            require(!calculated.empty(),"Native performance source has no calculated geometry");
            const auto saved=std::chrono::steady_clock::now();
            native.save(output,calculated);
            std::cout<<"Native performance save ms="<<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-saved).count()<<" bytes="<<std::filesystem::file_size(output)<<std::endl;
            return 0;
        }
        if((argc==4||argc==5)&&std::string_view(argv[1])=="--import-native-performance") {
            const auto deflection=argc==5?std::optional<double>{std::stod(argv[4])}:std::nullopt;
            require(!deflection||(std::isfinite(*deflection)&&*deflection>0),"Invalid import display deflection");
            const auto output=std::filesystem::u8path(argv[3]);
            require(!std::filesystem::exists(output),"STEP performance output already exists");
            const auto started=std::chrono::steady_clock::now();
            auto imported=interchange::import_step_part(document::PartDocument::create_default(),{},std::filesystem::absolute(std::filesystem::u8path(argv[2])),deflection);
            const auto imported_ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-started).count();
            require(!imported.calculated.empty(),"STEP performance import has no calculated geometry");
            const auto& result=imported.calculated.back();
            std::cout<<"Complete STEP Part import ms="<<imported_ms<<" boundaries="<<imported.calculated.size()<<" vertices="<<result.mesh.vertices.size()<<" triangles="<<result.mesh.triangles.size()/3<<" original_edges="<<result.mesh.original_references.edges.size()<<" volume="<<result.volume<<std::endl;
            std::cout<<"Import mesh deflection mm="<<deflection.value_or(.1)<<std::endl;
            const auto saved=std::chrono::steady_clock::now();
            imported.document.save(output,imported.calculated);
            std::cout<<"Imported native save ms="<<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-saved).count()<<" bytes="<<std::filesystem::file_size(output)<<std::endl;
            return 0;
        }
        if(argc==6&&std::string_view(argv[1])=="--import-preparation-file") {
            const auto start=std::chrono::steady_clock::now();
            const auto path=std::filesystem::absolute(std::filesystem::u8path(argv[2]));
            const bool shared=std::string_view(argv[4])=="shared";
            auto prepared=shared?std::make_unique<kernel::StepSourceDocument>(document::path_to_utf8(path)):nullptr;
            const auto nodes=shared?interchange::inspect_step_parts(*prepared):interchange::inspect_step_parts(path);
            const auto inspected=std::chrono::steady_clock::now();
            std::vector<kernel::StepRequest> requests;
            for(const auto& node:nodes)if(!node.assembly)
                requests.push_back({document::path_to_utf8(path),node.definition_id,{},{},"probe-"+std::to_string(requests.size())});
            const auto index=std::stoull(argv[3]);require(index<requests.size(),"STEP component index out of range");
            const bool freeze=shared||std::string_view(argv[4])=="frozen";
            require(freeze||std::string_view(argv[4])=="baseline","Unknown STEP preparation variant");
            std::cout<<"STEP preparation variant="<<argv[4]<<" leaves="<<requests.size()<<" definition="<<requests[index].component_path
                <<" inspection ms="<<std::chrono::duration<double,std::milli>(inspected-start).count()<<std::endl;
            const auto body=preparation_result(kernel,requests[index],freeze,std::move(prepared));
            std::cout<<"STEP preparation total ms="<<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count()<<std::endl;
            const auto bytes=QByteArray::fromStdString(document::serialize_body_result(body).dump());
            std::cout<<"Prepared history sha256="<<QCryptographicHash::hash(bytes,QCryptographicHash::Sha256).toHex().constData()<<std::endl;
            std::ofstream output(std::filesystem::u8path(argv[5]),std::ios::binary);
            output.write(bytes.constData(),bytes.size());require(output.good(),"Cannot write diagnostic packet");
            return 0;
        }
        if((argc==3||argc==4||argc==5)&&std::string_view(argv[1])=="--capture-file") {
            const auto path=std::filesystem::absolute(std::filesystem::u8path(argv[2]));
            const auto nodes=interchange::inspect_step_parts(path);
            std::vector<kernel::StepRequest> requests;
            for(const auto& node:nodes)if(!node.assembly)
                requests.push_back({document::path_to_utf8(path),node.definition_id,{},{},"probe-"+std::to_string(requests.size())});
            if(argc>=4) {
                const auto index=std::stoull(argv[3]);
                require(index<requests.size(),"STEP component index out of range");
                const auto selected=requests[index];requests={selected};
                std::cout<<"Selected component "<<index<<" definition="<<selected.component_path<<std::endl;
            }
            const auto start=std::chrono::steady_clock::now();
            const auto bodies=kernel.import_step_components(requests,.1);
            std::cout<<"STEP capture ms="<<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count()<<" bodies="<<bodies.size()<<std::endl;
            for(std::size_t i=0;i<bodies.size();++i) {
                const auto bytes=QByteArray::fromStdString(document::serialize_body_result(bodies[i]).dump());
                std::cout<<"Body "<<i<<" sha256="<<QCryptographicHash::hash(bytes,QCryptographicHash::Sha256).toHex().constData()<<std::endl;
                std::cout<<"vertices="<<bodies[i].mesh.vertices.size()<<" triangles="<<bodies[i].mesh.triangles.size()/3
                    <<" reference_triangles="<<bodies[i].mesh.original_references.triangle_references.size()
                    <<" edges="<<bodies[i].mesh.original_references.edges.size()<<std::endl;
                if(argc==5) {
                    std::ofstream output(std::filesystem::u8path(argv[4]),std::ios::binary);
                    output.write(bytes.constData(),bytes.size());require(output.good(),"Cannot write diagnostic packet");
                }
            }
            return 0;
        }
        const auto directory=std::filesystem::temp_directory_path()/("zima-step-"+document::PartDocument::create_default().document_id);
        std::filesystem::create_directory(directory);
        kernel::StepProduct a;a.definition_id="part-a";a.name="Třmen";a.body=zima::test::profile_body(kernel,{10,20,30});
        auto a2=a;a2.name="Třmen 2";a2.translation={30,20,10};a2.rotation_degrees={17,23,31};
        kernel::StepProduct sub;sub.definition_id="sub";sub.name="Podsestava";sub.children={a,a2};sub.translation={100,25,30};sub.rotation_degrees={20,35,47};
        auto sub2=sub;sub2.name="Podsestava 2";sub2.translation={-70,60,25};sub2.rotation_degrees={-25,10,80};
        kernel::StepProduct b;b.definition_id="part-b";b.name="Deska";b.body=zima::test::profile_body(kernel,{8,5,3});b.translation={15,-35,5};
        kernel::StepProduct root;root.definition_id="root";root.name="STEP sestava";root.children={sub,sub2,b};
        const auto source=directory/"assembly.step";kernel.export_step(root,source.string());
        {
            auto other=root;
            other.translation={95,37,48};
            other.rotation_degrees={10,45,75};
            kernel::StepProduct pair;
            pair.definition_id="paired-root";pair.name="Pair";pair.children={root,other};
            const auto path=directory/"paired.step";
            kernel.export_step(pair,path.string());
            check_independent_bodies(path,true);
        }
        check_invalid_frozen_shape(kernel);
        check_periodic_step_volume();
        check_shared_source(kernel,source);
        check_changed_source(kernel,directory);
        const auto nodes=interchange::inspect_step_parts(source);
        std::set<std::string> definitions;std::size_t leaves{};
        for(const auto& node:nodes)if(!node.assembly){++leaves;definitions.insert(node.definition_id);}
        require(leaves==5&&definitions.size()==2,"STEP lost repeated products or the hierarchy");
        const auto valid_node=std::ranges::find_if(nodes,
            [](const auto& node){return !node.assembly;});
        require(valid_node!=nodes.end(),"STEP fixture has no leaf definition");
        kernel::StepSourceDocument tolerant_source(document::path_to_utf8(source));
        const kernel::StepRequest valid_request{document::path_to_utf8(source),
            valid_node->definition_id,{},{},"tolerant-valid"};
        std::vector<kernel::StepRequest> batch;
        for(const auto& id:definitions)
            batch.push_back({document::path_to_utf8(source),id,{},{},"batch-"+id});
        const auto grouped=kernel.freeze_step_components(batch,&tolerant_source);
        for(std::size_t i=0;i<batch.size();++i) {
            const auto single=kernel.freeze_step_components({batch[i]},&tolerant_source).front();
            require(grouped[i].brep&&single.brep&&*grouped[i].brep==*single.brep&&
                    !single.topology.empty()&&grouped[i].topology.get()==single.topology.get()&&
                    grouped[i].appearance==single.appearance,
                "Batch STEP transfer changed archive, topology, locators or appearance");
        }
        auto missing_request=valid_request;
        missing_request.component_path="0:999999";
        missing_request.reference_owner_id="tolerant-invalid";
        auto repeated_request=valid_request;
        repeated_request.reference_owner_id="tolerant-after-invalid";
        const auto tolerant=kernel.freeze_step_components(
            {valid_request,missing_request,repeated_request},
            &tolerant_source,true);
        require(tolerant.size()==3&&tolerant[0].error.empty()&&
                tolerant[0].brep&&!tolerant[0].brep->empty()&&
                !tolerant[1].error.empty()&&!tolerant[1].brep&&
                tolerant[2].error.empty()&&tolerant[2].brep&&
                !tolerant[2].brep->empty(),
            "Tolerant STEP capture did not isolate an invalid definition");
        bool strict_definition=false;
        try {static_cast<void>(kernel.freeze_step_components(
            {missing_request},&tolerant_source));}
        catch(const std::runtime_error&) {strict_definition=true;}
        require(strict_definition,
            "Ordinary STEP capture silently accepted an invalid definition");
        kernel::StepProduct repeated;repeated.definition_id="large-root";
        repeated.name="Large repeated assembly";repeated.children.reserve(1001);
        for(std::size_t index=0;index<1001;++index) {
            auto instance=a;instance.name="Repeated "+std::to_string(index+1);
            instance.translation={static_cast<double>(index),0,0};
            repeated.children.push_back(std::move(instance));
        }
        const auto repeated_source=directory/"large-repeated.step";
        kernel.export_step(repeated,repeated_source.string());
        const auto repeated_nodes=interchange::inspect_step_parts(repeated_source);
        std::set<std::string> repeated_definitions;std::size_t repeated_leaves{};
        for(const auto& node:repeated_nodes)if(!node.assembly) {
            ++repeated_leaves;repeated_definitions.insert(node.definition_id);
        }
        require(repeated_leaves==1001&&repeated_definitions.size()==1,
            "Large STEP repeated definitions were rejected or duplicated");
        bool bounded=false;
        try {static_cast<void>(interchange::inspect_step_parts(repeated_source,1000));}
        catch(const std::runtime_error&) {bounded=true;}
        require(bounded,"Explicit STEP product-node safety bound was ignored");
        for(const auto& node:nodes)if(!node.assembly) {
            check_freeze_preparation(kernel,{document::path_to_utf8(source),node.definition_id,{},{},"freeze-proof"});
            break;
        }
        std::vector<V> expected;
        for(const auto& group:{sub,sub2})for(const auto& leaf:group.children)for(auto p:leaf.body.mesh.vertices)expected.push_back(placed(placed(p,leaf),group));
        for(auto p:b.body.mesh.vertices)expected.push_back(placed(p,b));
        auto target=document::PartDocument::create_default();auto target_graph=target.body_history;
        const auto first_body=document::create_origin_bound_body(target_graph,target.document_id,"Existing first");
        const auto second_body=document::create_origin_bound_body(target_graph,target.document_id,"Existing second");
        target.set_body_history(std::move(target_graph));
        auto selected=interchange::import_step_part(target,{},source,1.5);
        const auto& imported_bodies=selected.document.body_history.bodies();
        require(imported_bodies.size()==leaves+2&&imported_bodies[leaves].scope.id==first_body&&
            imported_bodies[leaves+1].scope.id==second_body,"STEP did not prepend Bodies or changed existing order");
        std::size_t imported_index=0;
        for(const auto& node:nodes)if(!node.assembly)
            require(imported_bodies[imported_index++].name==node.name,"STEP reversed imported occurrence order");
        require(selected.document.document_precision.at("mesh_deflection")=="0.1","Import changed document defaults");
        for(const auto& op:selected.document.kernel_operations())require(op.mesh_deflection==1.5,"Selected import mesh deflection lost in body history");
        selected.document.save(directory/"selected.prtz",selected.calculated);
        auto selected_loaded=document::PartDocument::load(directory/"selected.prtz");
        require(selected_loaded.body_history==selected.document.body_history,"Saved STEP lost prepended Body order");
        for(const auto& op:selected_loaded.kernel_operations())require(op.mesh_deflection==1.5,"Import mesh setting did not survive save/load");
        auto selected_package=interchange::import_step_assembly(source,directory,selected.document.document_precision,2.0);
        for(const auto& part:selected_package.parts)for(const auto& op:part.document.kernel_operations())
            require(op.mesh_deflection==2.0,"Assembly import did not apply selected mesh deflection to its Parts");
        const auto cylinder_path=directory/"large-cylinder.step";
        STEPControl_Writer cylinder_writer;
        cylinder_writer.Transfer(BRepPrimAPI_MakeCylinder(100,200).Shape(),STEPControl_AsIs);
        require(cylinder_writer.Write(cylinder_path.string().c_str())==IFSelect_RetDone,"Cylinder STEP write failed");
        check_freeze_preparation(kernel,{document::path_to_utf8(cylinder_path),{},{},{},"freeze-cylinder-proof"});
        auto fine=interchange::import_step_part(document::PartDocument::create_default(),{},cylinder_path,0.1);
        // Compare the import-only carrier optimization against an independent
        // ordinary carrier supplied with the complete transformed source mesh.
        for (bool referenced:{false,true}) for (const auto pose:{document::Placement{},
                document::Placement{12,-7,3,15,20,-30},document::Placement{-0.,0.,-0.,0.,-0.,0.}}) {
            auto candidate=fine.document;
            require(candidate.history.front().imported_step.topology.shares_with(fine.document.history.front().imported_step.topology),
                "Document copy duplicated immutable imported topology");
            auto graph=candidate.body_history;
            auto body=graph.bodies().front();body.scope.placement=pose;
            body.scope.placement.absolute_rotation_x=pose.rotation_x;
            body.scope.placement.absolute_rotation_y=pose.rotation_y;
            body.scope.placement.absolute_rotation_z=pose.rotation_z;
            graph.update_body(body);candidate.set_body_history(graph);
            auto& feature=candidate.history.front();feature.placement=pose;
            feature.placement.absolute_rotation_x=pose.rotation_x;
            feature.placement.absolute_rotation_y=pose.rotation_y;
            feature.placement.absolute_rotation_z=pose.rotation_z;
            if(referenced)feature.placement.references={{{},candidate.document_id+":origin","origin:point"}};
            const auto append=[](auto& target,const auto& source) {
                const auto base=static_cast<std::uint32_t>(target.vertices.size());
                target.vertices.insert(target.vertices.end(),source.vertices.begin(),source.vertices.end());
                for(const auto index:source.triangles)target.triangles.push_back(base+index);
                target.triangle_references.insert(target.triangle_references.end(),source.triangle_references.begin(),source.triangle_references.end());
                target.edges.insert(target.edges.end(),source.edges.begin(),source.edges.end());
                target.points.insert(target.points.end(),source.points.begin(),source.points.end());
                target.axes.insert(target.axes.end(),source.axes.begin(),source.axes.end());
            };
            auto source_geometry=fine.calculated.back().mesh.original_references;
            append(source_geometry,candidate.origin_viewer_mesh().original_references);
            append(source_geometry,candidate.body_origin_reference_geometry());
            auto carrier=candidate.body_document(body.scope.id);
            auto local=carrier.origin_viewer_mesh().original_references;
            append(local,candidate.construction_reference_geometry_for(feature.id,source_geometry));
            carrier.resolve_constructions(std::move(local));
            candidate.resolve_constructions(source_geometry);
            const auto& actual=candidate.history.front().placement;
            const auto& expected=carrier.history.front().placement;
            require(actual==expected,"Import carrier changed resolved placement or reference state");
            for(const auto pair:{std::pair{actual.x,expected.x},std::pair{actual.y,expected.y},std::pair{actual.z,expected.z},
                    std::pair{actual.rotation_x,expected.rotation_x},std::pair{actual.rotation_y,expected.rotation_y},
                    std::pair{actual.rotation_z,expected.rotation_z}})
                require(std::bit_cast<std::uint64_t>(pair.first)==std::bit_cast<std::uint64_t>(pair.second),
                    "Import carrier changed resolved placement bits");
        }
        auto coarse=interchange::import_step_part(document::PartDocument::create_default(),{},cylinder_path,1.0);
        auto rough=interchange::import_step_part(document::PartDocument::create_default(),{},cylinder_path,5.0);
        require(coarse.calculated.back().mesh.triangles.size()<fine.calculated.back().mesh.triangles.size(),"Coarser import did not reduce cylinder triangles");
        require(std::abs(fine.calculated.back().volume-coarse.calculated.back().volume)<1e-5,"Mesh choice changed exact cylinder volume");
        std::cout<<"Cylinder triangles: 0.1mm="<<fine.calculated.back().mesh.triangles.size()/3
            <<" 1mm="<<coarse.calculated.back().mesh.triangles.size()/3
            <<" 5mm="<<rough.calculated.back().mesh.triangles.size()/3<<"\n";
        auto imported=interchange::import_step_part(document::PartDocument::create_default(),{},source);
        require(imported.document.body_history.bodies().size()==5,"Part import did not create one Body per STEP Part occurrence");
        require(imported.calculated.back().body_outputs.size()==5,"STEP Bodies were merged in calculation");
        require(std::abs(imported.calculated.back().volume-(4*a.body.volume+b.body.volume))<1e-6,"STEP changed part volume or overlapped-body accounting");
        same_bounds(expected,imported.calculated.back().mesh.vertices);
        auto extended=interchange::import_step_part(imported.document,imported.calculated,source);
        require(extended.document.body_history.bodies().size()==10&&std::abs(extended.calculated.back().volume-2*imported.calculated.back().volume)<1e-6,
            "A second STEP import fused or replaced existing Bodies");
        const auto part_path=directory/"model.prtz";imported.document.save(part_path,imported.calculated);
        kernel::StepImportProgress progress;
        const auto package=interchange::import_step_assembly(source,directory,imported.document.document_precision,
            {},false,{},{},&progress);
        require(progress.snapshot().phase==kernel::StepImportProgress::Phase::Hierarchy,"Assembly phase missing");
        require(package.parts.size()==2&&package.assemblies.size()==2,"Assembly import duplicated definitions or flattened subassemblies");
        for(const auto& part:package.parts) {
            require(part.document.body_history.bodies().size()==1&&part.document.history.size()==1,"Imported STEP Part is outside a Body");
            part.document.save(part.path,part.calculated);
        }
        for(const auto& assembly:package.assemblies)assembly.document.save(assembly.path);
        require(package.root_occurrence.calculated_source->kernel_shape.empty()&&
            std::abs(package.root_occurrence.calculated_source->volume-imported.calculated.back().volume)<1e-6,
            "Imported root assembly duplicated its compound or lost physical properties");
        const auto compound=assembly::calculate_component_body(package.root_occurrence,kernel);
        require(!compound.kernel_shape.empty() && std::abs(compound.volume-imported.calculated.back().volume)<1e-6 &&
            package.root_occurrence.calculated_source->kernel_shape.empty(),
            "Explicit Assembly body operation did not produce a transient compound");
        const auto& top=package.assemblies.at(package.root_index);
        require(top.document.components.size()==3&&top.document.components[0].source_document_id==top.document.components[1].source_document_id,
            "Repeated subassembly does not share its source document");
        require(top.document.components[0].calculated_source.shares_with(top.document.components[1].calculated_source),
            "Repeated subassembly duplicated its source geometry in RAM");
        const auto saved=assembly::AssemblyDocument::load(top.path);
        require(saved.components[0].calculated_source.shares_with(saved.components[1].calculated_source),
            "Native ASMZ reload duplicated a shared subassembly");
        require(!std::filesystem::exists(directory/".zima-revisions"),
            "Saving native documents created an external revision store");
        const auto again=directory/"roundtrip.step";
        kernel.export_step(interchange::step_product(saved),again.string());
        const auto roundtrip=interchange::import_step_part(document::PartDocument::create_default(),{},again);
        require(roundtrip.document.body_history.bodies().size()==5,"Saved Assembly lost its nested solids");
        same_bounds(expected,roundtrip.calculated.back().mesh.vertices);
        auto first_active=imported.document;auto export_graph=first_active.body_history;
        export_graph.activate(export_graph.bodies().front().scope.id);first_active.set_body_history(export_graph);
        require(interchange::step_product(first_active,imported.calculated).children.size()==5,
            "Part STEP export depends on the active Body");
        auto hidden=*export_graph.find(export_graph.active_body_id());hidden.visible=false;export_graph.update_body(hidden);
        auto hidden_doc=first_active;hidden_doc.set_body_history(export_graph);
        require(interchange::step_product(hidden_doc,imported.calculated).children.size()==4,
            "STEP export included a hidden active Body");
        kernel.export_step(interchange::step_product(first_active,imported.calculated),(directory/"bodies.step").string());
        const auto bodies=interchange::import_step_part(document::PartDocument::create_default(),{},directory/"bodies.step");
        require(bodies.document.body_history.bodies().size()==5,"Part export merged separate Bodies");
        same_bounds(expected,bodies.calculated.back().mesh.vertices);
        // One product with a solid and a sheet is a Part, even when XCAF
        // expands its compound representation. Repeated uses share that Part.
        Handle(TDocStd_Document) mixed_doc;
        const auto mixed_app=XCAFApp_Application::GetApplication();
        mixed_app->NewDocument("BinXCAF",mixed_doc);
        const auto mixed_shapes=XCAFDoc_DocumentTool::ShapeTool(mixed_doc->Main());
        BRep_Builder mixed_builder;TopoDS_Compound mixed_shape, mixed_root;
        mixed_builder.MakeCompound(mixed_shape);mixed_builder.MakeCompound(mixed_root);
        mixed_builder.Add(mixed_shape,BRepPrimAPI_MakeBox(10,20,30).Shape());
        mixed_builder.Add(mixed_shape,BRepBuilderAPI_MakeFace(gp_Pln(gp_Pnt(0,0,35),gp_Dir(0,0,1)),0,10,0,20).Shape());
        const auto screw_label=mixed_shapes->AddShape(mixed_shape,false);
        TDataStd_Name::Set(screw_label,"Solid with thread sheet");
        const auto mixed_root_label=mixed_shapes->AddShape(mixed_root,true);
        mixed_shapes->AddComponent(mixed_root_label,screw_label,TopLoc_Location());
        gp_Trsf second_screw;second_screw.SetTranslation(gp_Vec(40,0,0));
        mixed_shapes->AddComponent(mixed_root_label,screw_label,TopLoc_Location(second_screw));
        mixed_shapes->UpdateAssemblies();
        STEPCAFControl_Writer mixed_writer;
        const auto mixed_path=directory/"solid-and-sheet.step";
        require(mixed_writer.Transfer(mixed_doc)&&mixed_writer.Write(mixed_path.string().c_str())==IFSelect_RetDone,"Cannot write solid/sheet fixture");
        mixed_app->Close(mixed_doc);
        const auto mixed=interchange::import_step_assembly(mixed_path,directory,{});
        require(mixed.parts.size()==1&&mixed.assemblies.size()==1,"Solid and sheet became separate Parts or a fake subassembly");
        require(mixed.assemblies.front().document.components.size()==2,"Repeated mixed product occurrences were lost");
        const auto restored_mixed=kernel::read_calculated_body_shape(mixed.parts.front().calculated.back());
        int solid_count=0,face_count=0;
        for(TopExp_Explorer e(restored_mixed,TopAbs_SOLID);e.More();e.Next())++solid_count;
        for(TopExp_Explorer e(restored_mixed,TopAbs_FACE);e.More();e.Next())++face_count;
        require(solid_count==1&&face_count==7,"Single Part lost its solid or auxiliary sheet");
        // Curved solids plus a separate cylindrical sheet exercise archive
        // references across B-Rep text roundtrips and changed mesh precision.
        TopoDS_Compound curved;
        mixed_builder.MakeCompound(curved);
        mixed_builder.Add(curved, BRepPrimAPI_MakeCylinder(4.123456789, 12.3456789).Shape());
        mixed_builder.Add(curved, BRepPrimAPI_MakeTorus(
            gp_Ax2(gp_Pnt(20, 0, 0), gp_Dir(0, 0, 1)), 5.432109876, 1.23456789).Shape());
        mixed_builder.Add(curved, BRepBuilderAPI_MakeFace(gp_Cylinder(
            gp_Ax3(gp_Pnt(0, 0, 0), gp_Dir(0, 0, 1)), 4.2), 0.0, 5.9, 0.2, 11.8).Shape());
        STEPControl_Writer curved_writer;
        const auto curved_path = directory / "curved-and-sheet.step";
        require(curved_writer.Transfer(curved, STEPControl_AsIs) == IFSelect_RetDone &&
            curved_writer.Write(curved_path.string().c_str()) == IFSelect_RetDone,
            "Cannot write curved archive fixture");
        const auto curved_body = kernel.import_step_components({{
            curved_path.generic_string(), {}, {}, {}, "archive-contract"}}, 0.15).front();
        std::filesystem::remove(curved_path);
        check_frozen_topology(kernel, curved_body);
        // An independently written inch STEP must become exactly 25.4 x 50.8 x 76.2 mm.
        Handle(TDocStd_Document) inch_doc;const auto app=XCAFApp_Application::GetApplication();app->NewDocument("BinXCAF",inch_doc);
        XCAFDoc_DocumentTool::SetLengthUnit(inch_doc,0.001);
        XCAFDoc_DocumentTool::ShapeTool(inch_doc->Main())->AddShape(BRepPrimAPI_MakeBox(25.4,50.8,76.2).Shape(),false);
        STEPCAFControl_Writer writer;DESTEP_Parameters parameters;parameters.WriteUnit=UnitsMethods_LengthUnit_Inch;
        const auto inch_path=directory/"inch.step";
        require(writer.Transfer(inch_doc,parameters)&&writer.Write(inch_path.string().c_str())==IFSelect_RetDone,"Cannot create inch fixture");app->Close(inch_doc);
        const auto inch=interchange::import_step_part(document::PartDocument::create_default(),{},inch_path);
        const auto [lo,hi]=bounds(inch.calculated.back().mesh.vertices);
        require(std::abs(hi.x-lo.x-25.4)<1e-6&&std::abs(hi.y-lo.y-50.8)<1e-6&&std::abs(hi.z-lo.z-76.2)<1e-6,"Inch STEP was not converted to millimetres");
        const auto inch_components=kernel.import_step_components({{inch_path.generic_string(),{},{},{},"inch-components"}},.1);
        require(inch_components.size()==1,"Inch STEP component import changed Body count");
        same_bounds(inch.calculated.back().mesh.vertices,inch_components.front().mesh.vertices);
        for(const auto unit:{"cm","m","in"}) {
            auto destination=document::PartDocument::create_default();destination.document_units["Length"]=unit;
            const auto imported=interchange::import_step_part(destination,{},inch_path);
            require(imported.document.document_units.at("Length")==unit,"STEP replaced destination units");
            same_bounds(inch.calculated.back().mesh.vertices,imported.calculated.back().mesh.vertices);
        }
        const auto flat_path=directory/"flat.step";
        kernel.export_step(std::vector<kernel::PlacedBody>{{a.body,{},{}},{b.body,{40,0,0},{}}},flat_path.string());
        const auto flat=interchange::import_step_part(document::PartDocument::create_default(),{},flat_path);
        require(flat.document.body_history.bodies().size()==2,"A flat STEP compound did not become separate Part Bodies");
        auto combined=flat.document;auto combined_graph=combined.body_history;
        const auto boolean_id=combined_graph.create_boolean("Součet",kernel::BodyCombination::Add,
            combined_graph.bodies()[0].scope.id,combined_graph.bodies()[1].scope.id);
        combined.set_body_history(combined_graph);const auto combined_result=kernel.evaluate_history(combined.kernel_operations());
        const auto boolean_export=interchange::step_product(combined,combined_result);
        require(boolean_export.children.size()==1&&boolean_export.children.front().definition_id==boolean_id,
            "STEP export repeated the consumed Boolean operands");
        const auto flat_assembly=interchange::import_step_assembly(flat_path,directory,imported.document.document_precision);
        require(flat_assembly.parts.size()==2&&flat_assembly.assemblies.at(flat_assembly.root_index).document.components.size()==2,
            "A flat STEP compound did not become a flat Assembly");
        std::filesystem::remove(source);
        const auto frozen=document::PartDocument::load(part_path);
        const auto regenerated=kernel.evaluate_history(frozen.kernel_operations());same_bounds(expected,regenerated.back().mesh.vertices);
        require(frozen.body_history.bodies().size()==5,"Body ownership did not survive save/reopen");
        std::filesystem::remove_all(directory);
        std::cout<<"STEP hierarchy, repeated definitions, Bodies, placements, units and frozen persistence passed\n";
        return 0;
    } catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
