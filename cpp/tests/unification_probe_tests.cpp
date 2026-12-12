#include "profile_solid_fixture.hpp"
#include <zima/workspace/model_calculation.hpp>
#include <zima/document/viewer_packet_json.hpp>
#include <zima/kernel/calculated_body_shape.hpp>
#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <GProp_GProps.hxx>
#include <nlohmann/json.hpp>
#include <cstdlib>
#include <iostream>

using namespace zima;
namespace {
void require(bool yes,const char* why){if(!yes)throw std::runtime_error(why);}
void probe_mode(bool face_only) {
#ifdef _WIN32
    _putenv_s("ZIMA_CPP_TEST_FULL_UNIFY_PROBE",face_only?"":"1");
#else
    if(face_only)unsetenv("ZIMA_CPP_TEST_FULL_UNIFY_PROBE");
    else setenv("ZIMA_CPP_TEST_FULL_UNIFY_PROBE","1",1);
#endif
}
void verify(int variant,double offset) {
    auto doc=document::PartDocument::create_default();
    const auto body=doc.body_history.create_body("Unification specimen");
    for(unsigned row=0;row<3;++row) {
        auto f=variant==0?test::rectangular_feature(doc,{20,20,20}):
            variant==1?test::circular_feature(doc,10,20):
                       test::spherical_feature(doc,10);
        f.placement.x=row==1?offset:0;
        f.placement.z=row==2?10:0;
        if(row==2&&variant==0)f.combine_mode=document::CombineMode::Subtract;
        doc.history.push_back(f);doc.insert_history_entry(document::PartHistoryKind::Feature,f.id);
    }
    auto baseline=doc,candidate=doc;
    workspace::PartCalculationPolicy policy;policy.publish_complete_history=true;
    probe_mode(false);
    auto a=workspace::calculate_part_with_resolved_references(kernel::OcctKernel{},baseline,nullptr,policy);
    probe_mode(true);
    auto b=workspace::calculate_part_with_resolved_references(kernel::OcctKernel{},candidate,nullptr,policy);
    require(a.size()==b.size()&&!a.empty(),"Unification lost history boundaries");
    require(baseline.serialized()==candidate.serialized(),"Probe changed authored state");
    const auto& aa=a.back().body_boundaries.at(body);
    const auto& bb=b.back().body_boundaries.at(body);
    require(aa.size()==bb.size(),"Unification changed Body history");
    for(std::size_t i=0;i<aa.size();++i) {
        require(aa[i].calculation_errors.empty()&&bb[i].calculation_errors.empty(),"Unification fixture calculation failed");
        require(document::serialize_viewer_reference_geometry(aa[i].mesh.original_references)==
                document::serialize_viewer_reference_geometry(bb[i].mesh.original_references),
                "Probe changed exact authored reference geometry or identity");
        // The entire viewer packet includes hidden-edge treatment and native
        // analytic surface supports, not only the solid's volume.
        auto first=document::serialize_body_result(aa[i],false,false,nullptr,false);
        auto second=document::serialize_body_result(bb[i],false,false,nullptr,false);
        for(const auto* key:{"kernel_shape","kernel_bindings"}){first.erase(key);second.erase(key);}
        require(first==second,"Probe changed the published viewer/reference packet");
        const auto shape=kernel::read_calculated_body_shape(bb[i]);
        require(BRepCheck_Analyzer(shape,true).IsValid(),"Invalid unified BRep");
        GProp_GProps p,q;BRepGProp::VolumeProperties(kernel::read_calculated_body_shape(aa[i]),p);
        BRepGProp::VolumeProperties(shape,q);
        require(std::abs(p.Mass()-q.Mass())<1e-8,"Probe changed volume");
    }
    std::cout<<"PASS unification variant="<<variant<<" offset="<<offset<<'\n';
}
}
int main(){try{
    for(int variant:{0,1,2})for(double offset:{0.,5.,20.,30.})verify(variant,offset);
    probe_mode(true);
}catch(const std::exception& e){probe_mode(true);std::cerr<<e.what()<<'\n';return 1;}}
