#pragma once
#include <zima/workspace/imported_feature_operations.hpp>
#include <zima/kernel/calculation_diagnostics.hpp>
#include <BRepTools_ShapeSet.hxx>
#include <BRep_Tool.hxx>
#include <BRepAdaptor_Curve.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <TopoDS.hxx>
#include <numbers>
#include <sstream>

namespace import_origin_test {
inline void check(bool value, const char* message) {
    if (!value) throw std::runtime_error(message);
}
// Compare exact authored points on every persisted face/edge/vertex, with an
// independent scalar Euler transform. Display tessellation is not evidence.
inline void exact_geometry(const zima::document::HistoryContainer& before,
                           const zima::document::HistoryContainer& after) {
    using namespace zima;
    BRep_Builder builder;
    BRepTools_ShapeSet old_archive(builder), new_archive(builder);
    std::istringstream old_bytes(*before.imported_step.frozen_brep), new_bytes(*after.imported_step.frozen_brep);
    old_archive.Read(old_bytes); new_archive.Read(new_bytes);
    const auto& p = before.placement;
    const auto transformed = [&](gp_Pnt point) {
        double x=point.X(), y=point.Y(), z=point.Z();
        const auto turn=[](double& a,double& b,double degrees) {
            const double angle=degrees*std::numbers::pi/180., c=std::cos(angle), s=std::sin(angle);
            const auto v=a; a=c*a-s*b; b=s*v+c*b;
        };
        turn(y,z,p.rotation_x);turn(z,x,p.rotation_y);turn(x,y,p.rotation_z);
        return gp_Pnt(x+p.x,y+p.y,z+p.z);
    };
    const auto same=[&](gp_Pnt a,gp_Pnt b){check(transformed(a).Distance(b)<1e-7,"Normalization moved exact authored geometry");};
    check(before.imported_step.topology.size()==after.imported_step.topology.size(),"Normalization changed topology count");
    for (const auto& identity:before.imported_step.topology) {
        const auto found=std::ranges::find_if(after.imported_step.topology,[&](const auto& v){return v.kind==identity.kind&&v.semantic_key==identity.semantic_key;});
        check(found!=after.imported_step.topology.end(),"Normalization changed semantic topology identity");
        TopoDS_Shape a,b;
        std::istringstream old_address(identity.shape_locator.substr(12)), new_address(found->shape_locator.substr(12));
        old_archive.Read(a,old_address);new_archive.Read(b,new_address);
        check(!a.IsNull()&&!b.IsNull()&&a.ShapeType()==b.ShapeType()&&a.Orientation()==b.Orientation(),"Normalization lost exact topology binding or orientation");
        if(a.ShapeType()==TopAbs_VERTEX) same(BRep_Tool::Pnt(TopoDS::Vertex(a)),BRep_Tool::Pnt(TopoDS::Vertex(b)));
        else if(a.ShapeType()==TopAbs_EDGE&&!BRep_Tool::Degenerated(TopoDS::Edge(a))) {
            BRepAdaptor_Curve ca(TopoDS::Edge(a)), cb(TopoDS::Edge(b));
            check(std::abs(ca.FirstParameter()-cb.FirstParameter())<1e-10&&std::abs(ca.LastParameter()-cb.LastParameter())<1e-10,"Normalization changed exact edge interval");
            for(double t:{0.,.17,.5,.81,1.}) {
                const double u=ca.FirstParameter()*(1-t)+ca.LastParameter()*t;
                same(ca.Value(u),cb.Value(u));
            }
        } else if(a.ShapeType()==TopAbs_FACE) {
            BRepAdaptor_Surface sa(TopoDS::Face(a)), sb(TopoDS::Face(b));
            for(double u:{.13,.5,.87})for(double v:{.19,.5,.83}) {
                const double x=sa.FirstUParameter()*(1-u)+sa.LastUParameter()*u;
                const double y=sa.FirstVParameter()*(1-v)+sa.LastVParameter()*v;
                same(sa.Value(x,y),sb.Value(x,y));
            }
        }
    }
}
inline void exercise(zima::document::PartDocument document,
    std::vector<zima::kernel::BodyResult> baseline,const std::filesystem::path& output) {
    using namespace zima;
    kernel::OcctKernel kernel;
    const auto found=std::ranges::find(document.history,document::FeatureKind::ImportedStep,&document::HistoryContainer::feature_kind);
    check(found!=document.history.end(),"Normalization fixture lacks import");
    const auto id=found->id, document_id=document.document_id;
    const auto original=*found;
    workspace::Workspace live;
    live.add_part(document,std::move(baseline),output);
    live.open_part(document_id)->session.activate_body(document.body_owner_for_object(id)->scope.id);
    auto& session=live.open_part(document_id)->session;
    auto previous=session.calculated_boundaries();
    auto measurement_document=document;
    if(!previous.empty()&&!previous.back().physical_properties_current&&!previous.back().invalid_imported_geometry)
        static_cast<void>(workspace::complete_part_physical_analysis(kernel,measurement_document,previous));
    const auto revision=session.revision(), count=kernel::body_calculation_count.load();
    const auto start=std::chrono::steady_clock::now();
    check(workspace::transform_imported_feature_to_origin(live,kernel,document_id,id),"Normalization did not commit");
    const auto ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
    const auto normalized=session.document();
    check(session.revision()==revision+1,"Normalization was not one transaction");
    const auto& changed=*normalized.find_container(id);
    check(changed.placement==document::Placement{},"Normalization did not reset placement");
    check(changed.container_origin==original.container_origin&&changed.feature_id==original.feature_id,"Normalization changed owned identities");
    check(normalized.appearance==document.appearance,"Normalization changed appearance");
    check(normalized.body_history.bodies()==document.body_history.bodies(),"Normalization moved the Body");
    check(changed.imported_step.source_path==original.imported_step.source_path&&changed.imported_step.component_path==original.imported_step.component_path,"Normalization changed original source metadata");
    exact_geometry(original,changed);
    const auto verify_result=[&](auto result) {
        check(!previous.empty()&&!result.empty(),"Normalization lost calculated result");
        auto measurement=normalized;
        if(!result.back().physical_properties_current&&!result.back().invalid_imported_geometry)
            static_cast<void>(workspace::complete_part_physical_analysis(kernel,measurement,result));
        std::cout<<std::setprecision(17)<<"Result volume "<<previous.back().volume<<" -> "<<result.back().volume
            <<" area "<<previous.back().surface_area<<" -> "<<result.back().surface_area
            <<" physical_current "<<previous.back().physical_properties_current<<" -> "<<result.back().physical_properties_current<<std::endl;
        check(previous.back().calculation_errors==result.back().calculation_errors,"Normalization changed calculation diagnostics");
        check(previous.back().invalid_imported_geometry==result.back().invalid_imported_geometry,"Normalization certified invalid material");
        if(!previous.back().invalid_imported_geometry) {
            check(std::abs(previous.back().volume-result.back().volume)<std::max(1e-6,std::abs(previous.back().volume)*1e-10),"Normalization changed volume");
            check(std::abs(previous.back().surface_area-result.back().surface_area)<std::max(1e-6,std::abs(previous.back().surface_area)*1e-10),"Normalization changed area");
        }
    };
    verify_result(session.calculated_boundaries());
    const auto after_count=kernel::body_calculation_count.load();
    check(!workspace::transform_imported_feature_to_origin(live,kernel,document_id,id)&&session.revision()==revision+1&&kernel::body_calculation_count.load()==after_count,"Repeated normalization was not a no-op");
    check(session.undo()&&*session.document().find_container(id)==original,"Normalization Undo failed");
    check(session.redo()&&*session.document().find_container(id)==changed,"Normalization Redo failed");
    session.document().save(output,session.calculated_boundaries());
    std::vector<kernel::BodyResult> restored;
    auto reopened=document::PartDocument::load(output,&restored);
    check(*reopened.find_container(id)==changed,"Normalization persistence changed import");
    verify_result(restored);
    kernel::OcctKernel cold;
    const auto regenerated=workspace::calculate_part_with_resolved_references(cold,reopened);
    verify_result(regenerated);
    exact_geometry(original,*reopened.find_container(id));
    std::cout<<"Transform to origin: "<<document.name<<" ms="<<ms<<" calculations="<<after_count-count<<" topology="<<changed.imported_step.topology.size()<<" exact geometry/identity/appearance/Body/Undo/Redo/no-op/reopen/cold regeneration passed\n";
}
}
