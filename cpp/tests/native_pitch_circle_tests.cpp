#include <zima/document/native_pitch_circle.hpp>
#include <zima/document/document_session.hpp>
#include <zima/document/mech_gear.hpp>
#include <zima/document/mech_v_pulley.hpp>
#include <zima/kernel/calculation_diagnostics.hpp>
#include <zima/workspace/mech_gear_operations.hpp>
#include <zima/assembly/native_pitch_reference.hpp>
#include <nlohmann/json.hpp>
#include <iostream>

using namespace zima;
namespace {
void check(bool value,const char* why){if(!value)throw std::runtime_error(why);}
void near(double a,double b){check(std::isfinite(a)&&std::isfinite(b)&&std::abs(a-b)<1e-8,"Pitch scalar mismatch");}
void near(kernel::Vec3 a,kernel::Vec3 b){near(a.x,b.x);near(a.y,b.y);near(a.z,b.z);}
document::PartDocument specimen(document::HistoryContainer feature) {
    auto part=document::PartDocument::create_default();
    const auto body_id=part.body_history.create_body("Pitch source");
    auto body=*part.body_history.find(body_id);
    body.scope.placement.x=100;body.scope.placement.y=200;body.scope.placement.z=300;
    body.scope.placement.rotation_x=body.scope.placement.absolute_rotation_x=body.scope.placement.rotation_offset_x=90;
    part.body_history.update_body(body);
    feature.placement.x=13;feature.placement.y=-7;feature.placement.z=31;
    feature.placement.rotation_z=feature.placement.absolute_rotation_z=feature.placement.rotation_offset_z=90;
    if(feature.feature_kind==document::FeatureKind::MechGear)
        return workspace::prepare_mech_gear(part,std::move(feature),{});
    const auto owner=feature.id;part.history.push_back(std::move(feature));
    part.insert_history_entry(document::PartHistoryKind::Feature,owner);return part;
}
document::NativePitchCircle resolve(const document::PartDocument& part,const std::string& owner,const std::string& key,
        double radius,double axial,double low,double high) {
    const auto before=part.serialized();const auto calls=kernel::body_calculation_count.load();
    const auto result=document::resolve_native_pitch_circle(part,owner,key);
    check(result.issue==document::NativePitchIssue::None&&result.circle.has_value(),"Authored pitch resolution failed");
    const auto& c=*result.circle;
    check(c.owner_id==owner&&c.semantic_key==key&&c.body_id==part.body_owner_for_object(owner)->scope.id,"Pitch identity changed");
    // Independent composition: feature Rz(90) followed by Body Rx(90).
    near(c.center,{113,169-axial,293});near(c.axis,{0,-1,0});
    near(c.radial_x,{0,0,1});near(c.radial_y,{-1,0,0});
    near(c.radius,radius);near(c.axial_min,low);near(c.axial_max,high);
    check(part.serialized()==before&&kernel::body_calculation_count==calls,"Resolving pitch mutated/calculated the source");
    return c;
}
void fails(const document::PartDocument& part,const std::string& owner,const std::string& key,document::NativePitchIssue issue) {
    const auto result=document::resolve_native_pitch_circle(part,owner,key);
    check(result.issue==issue&&!result.circle,"Invalid reference returned a usable pitch circle");
}
void occurrence_references(const document::PartDocument& part,const std::string& owner,const std::string& key) {
    using namespace assembly;
    auto assembly=AssemblyDocument::create_default();
    auto first=AssemblyDocument::create_part_occurrence("First wheel",part.document_id,{},{});
    first.placement={-100,8,2,0,0,90};
    auto second=AssemblyDocument::create_part_occurrence("Second wheel",part.document_id,{},{});
    second.placement={20,30,40,180,0,0};assembly.components={first,second};assembly.synchronize_history();
    const kernel::EdgeReference a{owner,key,InstancePath{}.child(first.occurrence_id).encoded()},
        b{owner,key,InstancePath{}.child(second.occurrence_id).encoded()};
    const auto source_before=part.serialized(),assembly_before=assembly.serialized();
    const auto calls=kernel::body_calculation_count.load();
    const auto ra=resolve_occurrence_pitch_circle(assembly,part,a),rb=resolve_occurrence_pitch_circle(assembly,part,b);
    check(ra.value&&rb.value&&ra.value->reference==a&&rb.value->reference==b&&a!=b,"Repeated occurrence identity lost");
    check(ra.value->source_document_id==part.document_id&&rb.value->source_document_id==part.document_id,"Shared source identity changed");
    near(ra.value->circle.center,{-239,121,295});near(ra.value->circle.axis,{1,0,0});
    near(rb.value->circle.center,{133,-109,-253});near(rb.value->circle.axis,{0,1,0});
    near(ra.value->circle.radial_x,{0,0,1});near(ra.value->circle.radial_y,{0,-1,0});
    near(rb.value->circle.radial_x,{0,0,-1});near(rb.value->circle.radial_y,{-1,0,0});
    const auto reject=[&](const AssemblyDocument& candidate,const document::PartDocument& source,
            const kernel::EdgeReference& ref,PitchReferenceIssue issue) {
        const auto result=resolve_occurrence_pitch_circle(candidate,source,ref);
        check(result.issue==issue&&!result.value,"Unavailable occurrence returned a usable datum");
    };
    auto hidden=assembly;hidden.components.front().visible=false;
    check(resolve_occurrence_pitch_circle(hidden,part,a).value.has_value(),"Hidden source invalidated reference");
    auto changed=assembly;changed.components.front().suppressed=true;
    reject(changed,part,a,PitchReferenceIssue::InactiveOccurrence);
    changed=assembly;changed.components.front().source_missing=true;reject(changed,part,a,PitchReferenceIssue::MissingOccurrence);
    changed=assembly;changed.components.front().placement_valid=false;reject(changed,part,a,PitchReferenceIssue::InvalidPlacement);
    changed=assembly;changed.components.front().placement.rotation_x=std::numeric_limits<double>::quiet_NaN();
    reject(changed,part,a,PitchReferenceIssue::InvalidPlacement);
    changed=assembly;changed.components.front().source_kind=ComponentSourceKind::Assembly;
    reject(changed,part,a,PitchReferenceIssue::UnsupportedOccurrence);
    auto wrong_source=part;wrong_source.document_id+="-replaced";reject(assembly,wrong_source,a,PitchReferenceIssue::SourceMismatch);
    auto reference=a;reference.instance_path=InstancePath{}.child(first.occurrence_id).child("internal-wheel").encoded();
    reject(assembly,part,reference,PitchReferenceIssue::UnsupportedOccurrence);
    reference=a;reference.instance_path="bad-path";reject(assembly,part,reference,PitchReferenceIssue::MissingOccurrence);
    reference=a;reference.instance_path="0"+a.instance_path.get();reject(assembly,part,reference,PitchReferenceIssue::MissingOccurrence);
    reference=a;reference.owner_id="missing-wheel";reject(assembly,part,reference,PitchReferenceIssue::NativeReference);
    check(assembly.serialized()==assembly_before&&part.serialized()==source_before&&kernel::body_calculation_count==calls,
        "Occurrence resolution changed sources or calculated material");
}
}
int main() try {
    unsigned gear_cases{},pulley_cases{};
    for(auto kind:{document::gear_geometry::Kind::External,document::gear_geometry::Kind::Internal})
    for(double beta:{-30.,0.,30.}) {
        if(kind==document::gear_geometry::Kind::Internal&&beta!=0)continue;
        auto gear=workspace::create_mech_gear();
        gear.mech_gear.kind=kind;gear.mech_gear.teeth=kind==document::gear_geometry::Kind::Internal?60:40;gear.mech_gear.helix_degrees=beta;
        gear.feature.sides[0].operation=gear.feature.sides[1].operation=document::FeatureSideOperation::Extrusion;
        gear.feature.sides[0].length=15;gear.feature.sides[1].length=5;
        auto part=specimen(gear);
        const auto key=std::string(document::gear_pitch_centerline_key);
        const auto datum=resolve(part,gear.id,key,gear.mech_gear.teeth/std::cos(beta*std::numbers::pi/180),0,-5,15);
        check(std::get<document::gear_geometry::Parameters>(datum.parameters)==gear.mech_gear,"Gear metadata changed");
        fails(part,gear.id,"centerline:from:gear:rotation-axis",document::NativePitchIssue::MissingReference);
        for(auto unsupported:{document::gear_geometry::Kind::Bevel,document::gear_geometry::Kind::Worm,document::gear_geometry::Kind::WormWheel}) {
            auto next=part;next.find_container(gear.id)->mech_gear.kind=unsupported;
            fails(next,gear.id,key,document::NativePitchIssue::UnsupportedOwner);
        }
        ++gear_cases;
    }
    for(unsigned profile=0;profile<4;++profile)for(unsigned count:{1u,3u,1000u}) {
        auto pulley=document::create_mech_v_pulley();auto& p=pulley.mech_v_pulley;
        p.profile=static_cast<document::v_pulley_geometry::Profile>(profile);
        const auto& row=document::v_pulley_geometry::catalogue_row(p.profile);
        p.datum_diameter=row.angle_transition_diameter+20;p.grooves=count;
        auto part=specimen(pulley);const auto& authored=*part.find_container(pulley.id);
        const double width=(count-1)*row.spacing+2*row.edge_distance;
        for(unsigned index:{0u,count/2,count-1}) {
            const auto key="centerline:from:v-pulley:groove:"+std::to_string(index);
            const double z=row.edge_distance+index*row.spacing;
            const auto datum=resolve(part,pulley.id,key,p.datum_diameter/2,index*row.spacing,-z,width-z);
            check(std::get<document::v_pulley_geometry::Parameters>(datum.parameters)==p,"Pulley metadata changed");
            const auto selected=document::v_pulley_pitch_centerlines(authored,index);
            check(selected.edges.size()==1&&selected.original_references.edges.size()==1,"Selected groove prepared unrelated circles");
            if(count<=3) {
                const auto all=document::v_pulley_pitch_centerlines(authored);
                check(all.edges.size()==count&&all.edges[index].points==selected.edges[0].points&&
                    all.edges[index].exact_spline==selected.edges[0].exact_spline&&
                    all.edges[index].reference==selected.edges[0].reference,"Ordinary full pulley presentation changed");
            }
            ++pulley_cases;
        }
        for(const auto suffix:{"","-1","+0","00","1x","1000","99999999999999999999"})
            fails(part,pulley.id,std::string("centerline:from:v-pulley:groove:")+suffix,document::NativePitchIssue::MissingReference);
        check(document::v_pulley_pitch_centerlines(authored,count).edges.empty(),"Unavailable groove was substituted");
    }
    auto pulley=document::create_mech_v_pulley();pulley.mech_v_pulley.grooves=3;
    auto part=specimen(pulley);const auto owner=pulley.id;const std::string key="centerline:from:v-pulley:groove:2";
    const auto body_id=part.body_owner_for_object(owner)->scope.id;
    const auto basic=resolve(part,owner,key,50,30,-40,10);
    occurrence_references(part,owner,key);
    // Selecting another Body must not change this reference's owner or frame.
    auto multiple=part;const auto other_body=multiple.body_history.create_body("Other wheel");
    auto other=document::create_mech_v_pulley();multiple.history.push_back(other);
    multiple.insert_history_entry(document::PartHistoryKind::Feature,other.id);
    resolve(multiple,owner,key,50,30,-40,10);
    const auto other_circle=document::resolve_native_pitch_circle(multiple,other.id,"centerline:from:v-pulley:groove:0");
    check(other_circle.circle&&other_circle.circle->body_id==other_body,"Multi-Body pitch ownership changed");
    near(other_circle.circle->center,{0,0,0});
    auto changed=part;changed.find_container(owner)->suppressed=true;
    fails(changed,owner,key,document::NativePitchIssue::InactiveOwner);
    changed=part;changed.body_history.activate({});auto body=*changed.body_history.find(body_id);body.suppressed=true;changed.body_history.update_body(body);
    fails(changed,owner,key,document::NativePitchIssue::InactiveOwner);
    changed=part;changed.body_history.set_history_cursor(body_id,0);
    fails(changed,owner,key,document::NativePitchIssue::InactiveOwner);
    changed=part;changed.reference_errors[owner]="Missing support";
    fails(changed,owner,key,document::NativePitchIssue::UnresolvedOwner);
    changed=part;changed.reference_errors[body_id]="Missing Body support";
    fails(changed,owner,key,document::NativePitchIssue::UnresolvedOwner);
    fails(part,"missing-owner",key,document::NativePitchIssue::MissingReference);
    changed=part;changed.find_container(owner)->mech_v_pulley.grooves=2;
    fails(changed,owner,key,document::NativePitchIssue::MissingReference);
    changed=part;body=*changed.body_history.find(body_id);body.visible=false;changed.body_history.update_body(body);
    resolve(changed,owner,key,50,30,-40,10);
    changed=part;changed.find_container(owner)->mech_v_pulley.bore_diameter=1000;
    fails(changed,owner,key,document::NativePitchIssue::InvalidGeometry);
    const auto bad_tolerance=document::resolve_native_pitch_circle(part,owner,key,0);
    check(bad_tolerance.issue==document::NativePitchIssue::InvalidGeometry&&!bad_tolerance.circle,"Invalid tolerance was accepted");
    document::DocumentSession session(part);const auto generation=session.data_generation();
    changed=part;changed.find_container(owner)->mech_v_pulley.datum_diameter=120;session.commit(changed);
    resolve(session.document(),owner,key,60,30,-40,10);
    check(session.undo(),"Undo unavailable");resolve(session.document(),owner,key,50,30,-40,10);
    check(session.redo(),"Redo unavailable");resolve(session.document(),owner,key,60,30,-40,10);
    check(session.data_generation()>generation,"Source edits did not invalidate generation");
    const auto directory=std::filesystem::path("build/verification/native-pitch-circle-1210");std::filesystem::create_directories(directory);
    const auto file=directory/"source.prtz";session.document().save(file);
    const auto loaded=document::PartDocument::load(file);resolve(loaded,owner,key,60,30,-40,10);
    check(loaded.serialized()==session.document().serialized(),"Native readback changed authored pitch identity");
    std::cout<<"Native pitch circle: "<<gear_cases<<" gear cases, "<<pulley_cases<<" pulley selections; exact Body/feature frames, full presentation equivalence, missing/suppressed/rollback/hidden sources, edits, Undo/Redo and native readback passed\n";
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
