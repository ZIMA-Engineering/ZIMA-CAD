#include <zima/document/mech_gear.hpp>
#include <zima/document/gear_geometry.hpp>
#include <zima/document/gear_pair.hpp>
#include <zima/document/part_document.hpp>
#include <zima/document/component_source.hpp>
#include <zima/sketcher/curve_geometry.hpp>
#include <zima/workspace/model_calculation.hpp>
#include <zima/workspace/mech_gear_operations.hpp>
#include <zima/workspace/relation_operations.hpp>
#include <zima/workspace/modeling_confirmation.hpp>
#include <zima/workspace/history_deletion.hpp>
#include <zima/workspace/drawing_sources.hpp>
#include <zima/workspace/drawing_annotation_operations.hpp>
#include <zima/document/feature_parameter_dimensions.hpp>
#include <zima/document/placement_orientation.hpp>
#include <zima/kernel/calculated_body_shape.hpp>
#include <zima/kernel/calculation_diagnostics.hpp>
#include <zima/drawing/measurement_dimension.hpp>
#include <nlohmann/json.hpp>
#include <BRepCheck_Analyzer.hxx>
#include <BRepBndLib.hxx>
#include <Bnd_Box.hxx>
#include <TopExp_Explorer.hxx>
#include <BRep_Tool.hxx>
#include <TopoDS.hxx>
#include <chrono>
#include <iostream>
#include <iomanip>
#include <filesystem>
using namespace zima;
using namespace document::gear_geometry;
namespace {
void check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
void near(double a,double b,double tolerance=1e-8){if(std::abs(a-b)>=tolerance)throw std::runtime_error("Gear equation mismatch: "+std::to_string(a)+" versus "+std::to_string(b)+", tolerance "+std::to_string(tolerance));}
void pitch_circle_matrix(){
    const auto calls=kernel::body_calculation_count.load();
    for(double beta:{0.,-25.,25.})for(double module:{.1,2.,10.}){
        auto gear=workspace::create_mech_gear();gear.mech_gear.module=module;gear.mech_gear.helix_degrees=beta;
        gear.placement.x=14;gear.placement.y=-7;gear.placement.z=3;
        gear.placement.rotation_x=31;gear.placement.rotation_y=-23;gear.placement.rotation_z=17;
        const auto mesh=document::gear_pitch_centerline(gear);
        check(mesh.edges.size()==1&&mesh.original_references.edges.size()==1,"Gear pitch datum missing or duplicated");
        const auto& edge=mesh.edges.front();const double radius=module*gear.mech_gear.teeth/(2*std::cos(beta*pi/180));
        check(edge.exact_spline&&edge.construction&&edge.overlay&&edge.dash_dot&&edge.reference.owner_id==gear.id&&
            edge.reference.semantic_key==document::gear_pitch_centerline_key,"Gear pitch datum lost exact geometry, style or ownership");
        check(edge.points.front()==edge.points.back(),"Gear pitch circle has an open seam");
        near(*edge.measured_length,2*pi*radius);
        const auto frame=kernel::annotation_frame({14,-7,3},{31,-23,17});
        for(double u:{0.,.0137,.173,.25,.5,.75,.913,1.}){
            const auto v=kernel::dimension_sub(kernel::bspline_value(*edge.exact_spline,u),frame.origin);
            near(kernel::dimension_dot(v,frame.axes[2]),0);
            near(std::sqrt(kernel::dimension_dot(v,v)),radius);
        }
        document::PartDocument carrier;carrier.history={gear};
        check(carrier.construction_viewer_mesh().edges.size()==1,"Gear pitch circle was not published in the View");
        check(carrier.construction_viewer_mesh({},1,true,{gear.id}).edges.empty(),"Rollback did not exclude the gear pitch circle");
        carrier.history.front().suppressed=true;
        check(carrier.construction_viewer_mesh().edges.empty(),"Suppressed gear still displays its pitch circle");
    }
    const double q=std::sqrt(.5);
    for(auto camera:std::array<drawing::ProjectionCamera,3>{{{{1,0,0},{0,1,0},{0,0,1}},
            {{1,0,0},{0,q,q},{0,-q,q}},{{1,0,0},{0,0,1},{0,-1,0}}}})
    for(double scale:{.25,1.,3.}){
        drawing::ModelAnnotationSource source;source.document_id="gear-part";source.instance_path="gear-occurrence";
        kernel::ViewerDimension d;d.kind=kernel::ViewerDimensionKind::Diameter;
        d.reference={"gear","gear:pitch-circle",source.instance_path};
        d.witness_first={3,7,11};d.witness_second={11,7,11};d.plane_normal={0,0,1};d.value=16.;
        source.dimensions={d};drawing::DrawingView view;view.camera=camera;view.scale=scale;
        drawing::refresh_model_annotations(view,std::vector{source});
        check(view.model_annotations.size()==1&&drawing::circular_axis_annotation(view.model_annotations.front()),"Pitch circle annotation kind/identity lost");
        auto& item=view.model_annotations.front();item.visible=true;
        const auto curves=drawing::projected_measurement_curves(view);
        check(curves.size()==1&&curves.front().axis&&curves.front().circular==(camera.depth.z==1),"Pitch circle projection classification wrong");
        for(double parameter:{0.,.137,.25,.5,.75,.913}){
            drawing::DimensionAttachment attachment;attachment.reference=d.reference;attachment.parameter=parameter;
            const auto actual=drawing::resolve_dimension_attachment(view,attachment);
            check(actual.has_value(),"Pitch circle exact contact did not resolve");
            const kernel::Vec3 expected{3+8*std::cos(2*pi*parameter),7+8*std::sin(2*pi*parameter),11};
            near(actual->x,kernel::dimension_dot(expected,camera.horizontal));near(actual->y,kernel::dimension_dot(expected,camera.vertical));
        }
        const auto saved=drawing::deserialize_model_annotations(drawing::serialize_model_annotations(view.model_annotations));
        check(saved==view.model_annotations,"Pitch circle exact descriptor did not persist");
        source.dimensions.front().value=20;drawing::refresh_model_annotations(view,std::vector{source});
        check(view.model_annotations.front().visible&&view.model_annotations.front().value==20,"Pitch circle source update lost visibility or radius");
        source.instance_path="other-occurrence";source.dimensions.front().reference.instance_path=source.instance_path;
        drawing::refresh_model_annotations(view,std::vector{source});
        check(view.model_annotations.size()==2&&view.model_annotations.front().unresolved&&!view.model_annotations.back().visible,"Pitch circle rebound to another occurrence");
    }
    check(kernel::body_calculation_count.load()==calls,"Pitch circle projection calculated a solid");
}
void pitch_cylinder_matrix(){
    const auto calls=kernel::body_calculation_count.load();
    const double q=std::sqrt(.5);
    for(bool placed:{false,true})for(double scale:{.25,1.,3.})
    for(auto widths:{std::array<double,2>{10,0},{0,10},{7,3}}){
        const auto frame=kernel::annotation_frame({3,7,11},placed?kernel::Vec3{31,-23,17}:kernel::Vec3{});
        const auto vector=[&](kernel::Vec3 p){return kernel::dimension_add(kernel::dimension_scale(frame.axes[0],p.x),
            kernel::dimension_add(kernel::dimension_scale(frame.axes[1],p.y),kernel::dimension_scale(frame.axes[2],p.z)));};
        const auto point=[&](kernel::Vec3 p){return kernel::dimension_add(frame.origin,vector(p));};
        drawing::ModelAnnotationSource source;source.document_id="gear-part";source.instance_path="gear-occurrence";
        kernel::ViewerDimension d;d.kind=kernel::ViewerDimensionKind::Diameter;d.reference={"gear","gear:pitch-circle",source.instance_path};
        d.witness_first=frame.origin;d.witness_second=point({8,0,0});d.plane_normal=frame.axes[2];d.value=16.;
        d.line_first=point({0,0,-widths[1]});d.line_second=point({0,0,widths[0]});source.dimensions={d};
        drawing::DrawingView view;view.id="pitch-view";view.scale=scale;
        for(const auto camera:std::array<drawing::ProjectionCamera,7>{{
            {{1,0,0},{0,1,0},{0,0,1}},{{1,0,0},{0,0,1},{0,-1,0}},{{-1,0,0},{0,0,1},{0,1,0}},
            {{0,1,0},{0,0,1},{1,0,0}},{{0,-1,0},{0,0,1},{-1,0,0}},
            {{q,0,q},{-q,0,q},{0,-1,0}},{{1,0,0},{0,q,q},{0,-q,q}}}}){
            view.camera={vector(camera.horizontal),vector(camera.vertical),vector(camera.depth)};
            drawing::refresh_model_annotations(view,std::vector{source});
            check(view.model_annotations.size()==3,"Pitch cylinder lost independent circle/line identities");
            for(auto& a:view.model_annotations)a.visible=false;
            const auto offered=drawing::show_erase_candidates(view.model_annotations,drawing::ShowEraseMode::Show,{drawing::ModelAnnotationKind::Axis});
            const bool axial=camera.depth.z==0;
            check(offered.size()==(axial?2:1),"Show/Erase offers wrong pitch geometry for the camera");
            for(auto& a:view.model_annotations)a.visible=std::ranges::find(offered,a.source)!=offered.end();
            const auto curves=drawing::projected_measurement_curves(view);
            check(curves.size()==(axial?2:1),"Measurement includes a collapsed pitch circle or hidden generators");
            if(!axial)continue;
            std::vector<kernel::EdgeReference> refs;
            for(const auto& a:view.model_annotations)if(drawing::pitch_line_annotation(a)){
                const double sign=a.source.semantic_id=="gear:pitch-cylinder:first"?1.:-1.;
                const auto local_radial=kernel::dimension_scale(kernel::dimension_cross({0,0,1},camera.depth),sign*8.);
                const kernel::EdgeReference ref{a.source.owner_id,a.source.semantic_id,a.source.instance_path};refs.push_back(ref);
                for(double parameter:{0.,.137,.5,.913,1.}){
                    drawing::DimensionAttachment attachment;attachment.reference=ref;attachment.parameter=parameter;
                    const auto actual=drawing::resolve_dimension_attachment(view,attachment);check(actual.has_value(),"Pitch-line attachment unresolved");
                    const auto expected=point({local_radial.x,local_radial.y,-widths[1]+parameter*(widths[0]+widths[1])});
                    near(actual->x,kernel::dimension_dot(expected,view.camera.horizontal));near(actual->y,kernel::dimension_dot(expected,view.camera.vertical));
                    drawing::MeasurementPickRequest pick;pick.lines_only=true;
                    const auto hits=drawing::measurement_candidates(view,*actual,.01,pick);
                    check(std::ranges::any_of(hits,[&](const auto& h){return h.attachment.reference==ref;}),"Pitch line is not pickable");
                }
                const auto geometry=drawing::axis_annotation_geometry(view,a);check(geometry.curves.size()==1,"Pitch generator became a center cross");
                const auto& line=geometry.curves.front();near(std::hypot(line.back().x-line.front().x,line.back().y-line.front().y),widths[0]+widths[1]+4/scale);
            }
            auto dimension=drawing::make_drawing_dimension(view.id);
            dimension.attachments={{drawing::DimensionAttachmentKind::Line,refs[0],{},.5},{drawing::DimensionAttachmentKind::Line,refs[1],{},.5}};
            auto evaluation=drawing::evaluate_drawing_dimension(view,dimension);
            check(evaluation.state==drawing::MeasurementState::Resolved&&evaluation.presentations.size()==1,"Dimension between pitch lines failed");near(evaluation.presentations.front().value,16.);
            const auto saved=drawing::deserialize_model_annotations(drawing::serialize_model_annotations(view.model_annotations));
            check(saved==view.model_annotations,"Pitch-cylinder descriptor did not persist");view.model_annotations=saved;
            source.dimensions.front().value=20;source.dimensions.front().line_second=point({0,0,widths[0]+2});
            drawing::refresh_model_annotations(view,std::vector{source});evaluation=drawing::evaluate_drawing_dimension(view,dimension);
            check(evaluation.state==drawing::MeasurementState::Resolved,"Pitch-line dimension lost source association");near(evaluation.presentations.front().value,20.);
            drawing::DimensionAttachment end;end.reference=refs.front();end.parameter=1;
            const auto contact=drawing::resolve_dimension_attachment(view,end);check(contact.has_value(),"Edited pitch endpoint unresolved");
            const auto expected=point(kernel::dimension_add(kernel::dimension_scale(kernel::dimension_cross({0,0,1},camera.depth),10),{0,0,widths[0]+2}));
            near(contact->x,kernel::dimension_dot(expected,view.camera.horizontal));near(contact->y,kernel::dimension_dot(expected,view.camera.vertical));
            drawing::ShowEraseSession session(view);
            view.model_annotations=session.preview(drawing::ShowEraseMode::Erase,drawing::ShowEraseSelection::RemoveSelected,{drawing::ModelAnnotationKind::Axis},{offered.front()});
            const auto& erased=*std::ranges::find(view.model_annotations,offered.front(),&drawing::ModelAnnotation::source);
            check(!erased.visible&&drawing::measurement_reference_geometry(view,{erased.source.owner_id,erased.source.semantic_id,erased.source.instance_path}).empty(),"Erased pitch line remains selectable");
            // Ordinary axes retain their exact support for existing dimensions
            // when only their presentation is hidden through Show/Erase.
            evaluation=drawing::evaluate_drawing_dimension(view,dimension);
            check(evaluation.state==drawing::MeasurementState::Resolved,"Hiding the pitch axis broke its existing dimension");near(evaluation.presentations.front().value,20.);
            source.dimensions={d};
        }
        // A camera-only reprojection consumes the exact descriptor, without a
        // source reload or a stale model_axis from the previous view direction.
        // Keep the user's choice while the corresponding geometry is edge-on.
        for(auto& a:view.model_annotations)if(drawing::pitch_line_annotation(a))a.visible=true;
        view.camera={vector({1,0,0}),vector({0,0,1}),vector({0,-1,0})};
        for(auto& a:view.model_annotations)a=drawing::project_model_annotation(view,std::move(a));
        check(drawing::projected_measurement_curves(view).size()==2,"Camera change did not restore pitch generators");
        drawing::refresh_model_annotations(view,{});
        check(std::ranges::all_of(view.model_annotations,[](const auto& a){return a.unresolved;}),"Lost gear source did not retain unresolved pitch identities");
    }
    check(kernel::body_calculation_count.load()==calls,"Pitch-cylinder Drawing calculated a solid");
    std::cout<<"PASS pitch cylinder cameras, placements, widths, scales, exact picking, dimensions, source edits, erase and descriptor persistence.\n";
}
void gear_axis_matrix(){
    const auto calls=kernel::body_calculation_count.load();
    for(auto axis:std::array<kernel::Vec3,4>{{{1,0,0},{0,1,0},{0,0,1},{.6,0,.8}}})for(bool flip:{false,true})for(double angle:{0.,17.,-43.}){
        auto surface=std::make_shared<kernel::SurfaceGeometry>();surface->kind=kernel::SurfaceGeometry::Kind::Cylinder;
        surface->axis=axis;surface->origin={11,-7,19};surface->radius=10;
        surface->radial=kernel::dimension_unit(kernel::dimension_cross(axis,axis.y==1?kernel::Vec3{1,0,0}:kernel::Vec3{0,1,0}));
        kernel::ViewerReferenceGeometry refs;refs.triangle_references={{"shaft","face",{},surface}};
        auto gear=workspace::create_mech_gear();gear.mech_gear.teeth=8;
        document::ConstructionReference ref;ref.owner_id="shaft";ref.semantic_key="face";ref.use_axis=true;
        ref.supports_offset=false;ref.orientation_drives_rotation=true;ref.orientation_role="front";ref.flip=flip;
        gear.placement.references={ref};gear.placement.rotation_offset_z=angle;
        const auto draft=workspace::resolve_mech_gear_draft(gear,refs);
        const auto& p=draft.parent.placement;const auto frame=kernel::annotation_frame({p.x,p.y,p.z},{p.rotation_x,p.rotation_y,p.rotation_z});
        near(kernel::dimension_dot(frame.axes[2],axis),flip?-1.:1.);
        const auto radial=kernel::dimension_cross(kernel::dimension_sub(frame.origin,surface->origin),axis);
        near(kernel::dimension_dot(radial,radial),0);
        check(p.references.front().orientation_role=="top"&&p.references.front().flip==flip,"Gear Axis lost its native Z role or selected side");
        check(document::point_constraint_remaining_dof(p.references,refs)==1,"Gear Axis incorrectly fixes axial translation");
        check(document::orientation_constraint_remaining_dof(p.references,refs,true)==1,"Gear Axis incorrectly fixes angular phase");
        const auto again=workspace::resolve_mech_gear_draft(draft.parent,refs,draft.blank,draft.cut,draft.pattern);
        near(again.parent.placement.rotation_x,p.rotation_x);near(again.parent.placement.rotation_y,p.rotation_y);near(again.parent.placement.rotation_z,p.rotation_z);
        auto no_orientation=gear;no_orientation.placement.references.front().orientation_drives_rotation=false;
        const auto untouched=no_orientation.placement.references;document::orient_mech_gear_axis_reference(no_orientation);
        check(no_orientation.placement.references==untouched,"Gear changed a position-only Axis into an orientation constraint");
    }
    check(kernel::body_calculation_count.load()==calls,"Gear Axis draft calculated material");
    std::cout<<"PASS gear cylindrical Axis aligns local Z, signed sides and phase corrections with two remaining DOF.\n";
}
void section_matrix(){
    const auto calls=kernel::body_calculation_count.load();
    // SDP/SI Elements of Metric Gear Technology, normal-system Table 6-2:
    // mn=3, z1=12, z2=60, beta=30 deg, a=125, alpha_n=20 deg.
    Parameters normal;normal.module=3;normal.teeth=12;normal.helix_degrees=30;
    const auto published=fixed_center_pair(normal,60,0,125);
    near(published.shift,.09809,5e-6);near(published.operating_pressure_degrees,23.1126,5e-5);
    for(unsigned z:{14u,15u})for(double beta:{-25.,25.}){
        Parameters first;first.teeth=z;first.helix_degrees=beta;
        const auto pair=fixed_center_pair(first,40,0,61);
        const double alpha_n=first.pressure_degrees*pi/180,cb=std::cos(beta*pi/180);
        const double alpha_t=std::atan(std::tan(alpha_n)/cb),working=pair.operating_pressure_degrees*pi/180;
        near(61*std::cos(working),first.module*(z+40)*std::cos(alpha_t)/(2*cb));
        near(std::tan(working)-working,std::tan(alpha_t)-alpha_t+2*std::tan(alpha_n)*pair.shift/(z+40));
        near(fixed_center_pair(first,40,.2,61).shift,pair.shift-.2);
        near(fixed_center_pair(first,40,0,first.module*(z+40)/(2*cb)).shift,0);
        first.module*=10;near(fixed_center_pair(first,40,0,610).shift,pair.shift);
    }
    for(unsigned teeth:{14u,15u}){
        Parameters first;first.teeth=teeth;const auto pair=fixed_center_pair(first,40,0,55.3);
        near(pair.shift,teeth==14?.704663418630:.153030689777,1e-10);near(pair.ratio,40./teeth);
        const auto unchanged=first;static_cast<void>(fixed_center_pair(first,40,.1,55.3));check(first==unchanged,"Pair calculation modified its input");
        near(fixed_center_pair(first,40,.1,55.3).shift,pair.shift-.1);
        first.module*=10;near(fixed_center_pair(first,40,0,553).shift,pair.shift,1e-10);
        bool rejected=false;try{static_cast<void>(fixed_center_pair(first,40,0,1));}catch(const std::invalid_argument&){rejected=true;}
        check(rejected,"Pair calculation accepted impossible base-circle separation");
    }
    for(unsigned z:{8u,14u,20u,40u})for(double x:{0.,.5}){
        document::MechGearParameters p;p.teeth=z;p.shift=x;
        const auto sections=document::gear_sections("blank","cut",p);const Profile profile(p);
        check(document::load_mech_gear(document::serialize_mech_gear(p))==p,"Gear parameters changed in serialization");
        check(sections.tool.serialized()==document::gear_sections("blank","cut",p).tool.serialized(),"Gear profile identities are unstable");
        check(sketcher::Sketch::from_serialized(sections.tool.serialized()).serialized()==sections.tool.serialized(),"Gear Sketch roundtrip changed geometry");
        check(std::ranges::all_of(sections.tool.points,[](const auto& p){return p.fixed;}),"Generated poles are editable");
        for(const auto& spline:sections.tool.bsplines){
            const auto curve=sketcher::sketch_curve_geometry(sections.tool,spline.id);
            const bool root=spline.id.find("-root")!=std::string::npos,left=spline.id.find(":left-")!=std::string::npos;
            for(int j=0;j<=100;++j){const double u=j/100.;
                auto expected=profile.point(root,root?-pi/2+(profile.root_end+pi/2)*u:profile.flank_start+(profile.flank_end-profile.flank_start)*u);
                if(left)expected.x=-expected.x;expected=rotate(expected,sections.phase_degrees*pi/180);
                const auto actual=kernel::bspline_value(curve,u);
                check(std::hypot(expected.x-actual.x,expected.y-actual.y)<profile.error_budget+1e-10,"Native profile lost the bounded curve");
            }
        }
        const auto datum=rotate(profile.flank_point(std::tan(profile.alpha)),sections.phase_degrees*pi/180);
        near(datum.x,profile.r);near(datum.y,0.);
        auto parent=workspace::create_mech_gear();parent.mech_gear=p;
        const auto preview=workspace::mech_gear_preview_edges(workspace::resolve_mech_gear_draft(parent,{}));
        check(!preview.empty(),"Gear result preview is empty");
        unsigned tip_arcs=0;
        for(const auto& edge:preview){
            check(edge.reference.semantic_key.find(":mouth")==std::string::npos&&
                edge.reference.semantic_key.find("-exit")==std::string::npos,"Cutter overshoot remains in gear preview");
            if(edge.reference.semantic_key.find(":tooth-tip")!=std::string::npos)++tip_arcs;
            for(const auto& point:edge.points){const double r=std::hypot(point.x,point.y);
                check(r>=profile.rf-1e-5&&r<=profile.ra+1e-5,"Gear preview contains stock or radial cutter overshoot");}
        }
        check(tip_arcs>=p.teeth*2,"Gear result preview omits tooth tips");
        parent.placement.x=14;parent.placement.y=-2;parent.placement.z=7;
        parent.placement.rotation_offset_x=31;parent.placement.rotation_offset_y=-23;parent.placement.rotation_offset_z=17;
        const auto placed_draft=workspace::resolve_mech_gear_draft(parent,{});
        const auto placed_preview=workspace::mech_gear_preview_edges(placed_draft);
        const auto& placement=placed_draft.parent.placement;
        const auto frame=kernel::annotation_frame({placement.x,placement.y,placement.z},{placement.rotation_x,placement.rotation_y,placement.rotation_z});
        check(placed_preview.size()==preview.size(),"Gear placement changed preview topology");
        for(std::size_t edge=0;edge<preview.size();++edge){
            check(placed_preview[edge].reference==preview[edge].reference&&placed_preview[edge].points.size()==preview[edge].points.size(),"Gear placement changed preview identity");
            for(std::size_t point=0;point<preview[edge].points.size();++point){
                const auto local=preview[edge].points[point];
                const auto expected=kernel::dimension_add(frame.origin,kernel::dimension_add(kernel::dimension_scale(frame.axes[0],local.x),
                    kernel::dimension_add(kernel::dimension_scale(frame.axes[1],local.y),kernel::dimension_scale(frame.axes[2],local.z))));
                const auto actual=placed_preview[edge].points[point];near(actual.x,expected.x);near(actual.y,expected.y);near(actual.z,expected.z);
            }
        }
        auto changed=p;changed.teeth+=1;
        const auto edited=document::gear_sections("blank","cut",changed);
        for(std::size_t i=0;i<sections.tool.bsplines.size();++i)
            check(sections.tool.bsplines[i].id==edited.tool.bsplines[i].id,"Parameter edit changed semantic root/flank identity");
    }
    auto excessive=workspace::create_mech_gear();excessive.mech_gear.helix_degrees=45;
    auto excessive_draft=workspace::resolve_mech_gear_draft(excessive,{});
    excessive_draft.parent.feature.sides[0].length=1e15;
    bool capacity_rejected=false;
    try {static_cast<void>(workspace::mech_gear_preview_edges(excessive_draft));}
    catch(const std::invalid_argument& error){capacity_rejected=std::string(error.what()).starts_with("Gear preview exceeds");}
    check(capacity_rejected,"Excessive helical preview was not rejected before integer narrowing/allocation");
    check(kernel::body_calculation_count.load()==calls,"Native gear sections called OCCT");
}
void solid_case(unsigned teeth,double shift,double positive,double negative,double expected_volume){
    document::MechGearParameters p;p.teeth=teeth;p.shift=shift;p.cutter_radius=.38;
    auto part=document::PartDocument::create_default();const auto body=part.body_history.create_body("Gear specimen");
    auto blank=document::PartDocument::create_feature_container("pending-blank"),cut=document::PartDocument::create_feature_container("pending-cut");
    auto sections=document::gear_sections(blank.id,cut.id,p);
    blank.feature.sketch_id=sections.blank.id;cut.feature.sketch_id=sections.tool.id;cut.combine_mode=document::CombineMode::Subtract;
    for(auto* feature:{&blank,&cut}){
        for(std::size_t side=0;side<2;++side){auto& settings=feature->feature.sides[side];const double width=side?negative:positive;
            settings.operation=width>0?document::FeatureSideOperation::Extrusion:document::FeatureSideOperation::None;
            if(width>0)settings.length=width;}
        part.history.push_back(*feature);part.insert_history_entry(document::PartHistoryKind::Feature,feature->id);
    }
    part.sketches={sections.blank,sections.tool};
    auto pattern=document::PartDocument::create_sketch_container();pattern.feature_kind=document::FeatureKind::DerivedCopy;
    pattern.combine_mode=document::CombineMode::Subtract;pattern.derived_copy.source_ids={cut.id};
    kernel::PatternRequest request;request.circular=true;request.count=teeth;request.full_circle=true;request.axis={0,0,1};
    pattern.derived_copy.pattern=request;pattern.derived_copy.reference.owner_id=pattern.id+":origin";
    pattern.derived_copy.reference.semantic_key="origin:axis:z";
    part.history.push_back(pattern);part.insert_history_entry(document::PartHistoryKind::Feature,pattern.id);
    kernel::OcctKernel engine;workspace::PartCalculationPolicy policy;policy.publish_complete_history=true;
    const auto begin=std::chrono::steady_clock::now();
    auto results=workspace::calculate_part_with_resolved_references(engine,part,nullptr,policy);
    if(!results.empty())for(const auto& [id,error]:results.back().calculation_errors)std::cerr<<id<<": "<<error<<'\n';
    check(!results.empty()&&results.back().calculation_errors.empty(),"Ordinary gear blank/cut/Pattern calculation failed");
    auto result=results.back().body_boundaries.at(body).back();const auto shape=kernel::read_calculated_body_shape(result);
    unsigned solids=0;for(TopExp_Explorer ex(shape,TopAbs_SOLID);ex.More();ex.Next())++solids;
    check(solids==1&&BRepCheck_Analyzer(shape).IsValid(),"Native gear is not one valid solid");
    engine.ensure_body_properties(result);near(result.volume,expected_volume,1e-5);
    Bnd_Box box;BRepBndLib::AddOptimal(shape,box,false,false);double x0,y0,z0,x1,y1,z1;box.Get(x0,y0,z0,x1,y1,z1);
    near(z0,-negative,1e-6);near(z1,positive,1e-6);
    const auto directory=std::filesystem::path("build/gear-research-20261130/native");std::filesystem::create_directories(directory);
    const auto path=directory/(std::to_string(teeth)+"-"+std::to_string(positive)+"-"+std::to_string(negative)+".prtz");
    part.save(path,results);auto reopened=document::PartDocument::load(path);
    check(reopened.history==part.history,"Native history changed on reopen");
    auto fresh=workspace::calculate_part_with_resolved_references(engine,reopened,nullptr,policy);
    check(!fresh.empty()&&fresh.back().calculation_errors.empty(),"Native gear cold regeneration failed");
    auto reloaded=fresh.back().body_boundaries.at(body).back();engine.ensure_body_properties(reloaded);near(reloaded.volume,result.volume,1e-6);
    std::cout<<"native,"<<teeth<<','<<positive<<','<<negative<<','<<result.volume<<','
        <<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin).count()<<'\n'<<std::flush;
}
void helical_case(double beta,double positive,double negative,bool placed=false){
    auto part=document::PartDocument::create_default();const auto body=part.body_history.create_body("Helical specimen");
    auto gear=workspace::create_mech_gear();gear.mech_gear.teeth=14;gear.mech_gear.helix_degrees=beta;
    if(placed){gear.placement.x=14;gear.placement.y=-7;gear.placement.z=3;
        gear.placement.rotation_offset_x=31;gear.placement.rotation_offset_y=-23;gear.placement.rotation_offset_z=17;}
    for(unsigned side=0;side<2;++side){auto& settings=gear.feature.sides[side];const auto width=side?negative:positive;
        settings.operation=width?document::FeatureSideOperation::Extrusion:document::FeatureSideOperation::None;if(width)settings.length=width;}
    part=workspace::prepare_mech_gear(part,gear,{});
    const auto dimensions=document::primitive_parameter_dimensions(*part.find_container(gear.id));
    for(const auto* key:{"parameter:gear_pressure_angle","parameter:gear_helix_angle"}){
        const auto angle=std::ranges::find_if(dimensions.dimensions,[&](const auto& d){return d.reference.semantic_key==key;});
        check(angle!=dimensions.dimensions.end()&&!angle->driving,"Helical angular datum is missing or driving");
        const auto u=kernel::dimension_unit(kernel::dimension_sub(angle->line_first,angle->witness_first));
        const auto v=kernel::dimension_unit(kernel::dimension_sub(angle->line_second,angle->witness_first));
        near(kernel::dimension_dot(u,v),std::cos(angle->value*pi/180));
        near(kernel::dimension_dot(angle->plane_normal,u),0);near(kernel::dimension_dot(angle->plane_normal,v),0);
    }
    kernel::OcctKernel engine;workspace::PartCalculationPolicy policy;policy.publish_complete_history=true;
    const auto start=std::chrono::steady_clock::now();
    auto results=workspace::calculate_part_with_resolved_references(engine,part,nullptr,policy);
    if(!results.empty())for(const auto& [id,error]:results.back().calculation_errors)std::cerr<<id<<": "<<error<<'\n';
    check(!results.empty()&&results.back().calculation_errors.empty(),"Helical native blank/cut/Pattern failed");
    auto result=results.back().body_boundaries.at(body).back();const auto shape=kernel::read_calculated_body_shape(result);
    unsigned solids=0;for(TopExp_Explorer it(shape,TopAbs_SOLID);it.More();it.Next())++solids;
    check(solids==1&&BRepCheck_Analyzer(shape).IsValid(),"Helical native gear is not one valid solid");
    engine.ensure_body_properties(result);
    // Independent section integration and screw error bound are checked by the
    // research oracle. This fixture catches a missing tooth/unchanged cylinder.
    near(result.volume,7361.38021405*(positive+negative)/10.,.001);
    const auto& placement=part.find_container(gear.id)->placement;
    const auto frame=kernel::annotation_frame({placement.x,placement.y,placement.z},{placement.rotation_x,placement.rotation_y,placement.rotation_z});
    double low=1e100,high=-1e100;
    for(TopExp_Explorer it(shape,TopAbs_VERTEX);it.More();it.Next()){
        const auto p=BRep_Tool::Pnt(TopoDS::Vertex(it.Current()));
        const auto z=kernel::dimension_dot(kernel::dimension_sub({p.X(),p.Y(),p.Z()},frame.origin),frame.axes[2]);
        low=std::min(low,z);high=std::max(high,z);}
    near(low,-negative,1e-7);near(high,positive,1e-7);
    const auto directory=std::filesystem::path("build/helical-20261201/native");std::filesystem::create_directories(directory);
    const auto path=directory/(std::to_string(beta)+"-"+std::to_string(positive)+(placed?"-placed":"")+".prtz");
    part.save(path,results);auto reopened=document::PartDocument::load(path);
    // A DerivedCopy does not persist the unused Feature payload inherited by
    // its construction helper. Compare every authored history field instead.
    check(reopened.serialized().at("history")==part.serialized().at("history"),"Helical native definitions changed on reopening");
    for(const auto& item:part.history)check(reopened.find_container(item.id)->placement==item.placement,"Helical frame changed on reopening");
    kernel::OcctKernel cold;
    auto fresh=workspace::calculate_part_with_resolved_references(cold,reopened,nullptr,policy);
    check(!fresh.empty()&&fresh.back().calculation_errors.empty(),"Helical cold regeneration failed");
    auto replay=fresh.back().body_boundaries.at(body).back();cold.ensure_body_properties(replay);near(replay.volume,result.volume,1e-6);
    const auto identities=[](const auto& mesh){std::set<std::tuple<std::string,std::string,std::string>> keys;
        for(const auto& ref:mesh.triangle_references)keys.insert({ref.owner_id,ref.semantic_key,ref.instance_path});
        for(const auto& edge:mesh.edges)keys.insert({edge.reference.owner_id,edge.reference.semantic_key,edge.reference.instance_path});
        return keys;};
    check(identities(replay.mesh)==identities(result.mesh),"Helical cold regeneration changed face/edge reference identities");
    std::cout<<"helical-native,"<<beta<<','<<positive<<','<<negative<<','<<placed<<','<<result.volume<<','
        <<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count()<<'\n'<<std::flush;
}
void helical_failure_case(){
    auto part=document::PartDocument::create_default();static_cast<void>(part.body_history.create_body("Multi-turn rejection"));
    const auto id=part.document_id;workspace::Workspace live;live.add_part(part,{});kernel::OcctKernel engine;
    auto& state=*live.open_part(id);const auto before=state.session.document().serialized();const auto revision=state.session.revision();
    auto gear=workspace::create_mech_gear();gear.mech_gear.teeth=8;gear.mech_gear.helix_degrees=45;
    gear.feature.sides[0].length=200;gear.feature.sides[1].operation=document::FeatureSideOperation::Extrusion;gear.feature.sides[1].length=100;
    workspace::ModelingConfirmation confirmation;std::uint64_t calls=0;
    for(bool first:{true,false}){
        workspace::ModelingConfirmationAttempt attempt(confirmation,live,id);bool rejected=false;
        try{static_cast<void>(workspace::commit_mech_gear(live,engine,id,gear));}catch(const std::exception&){rejected=true;}
        check(rejected==first,"Unstable multi-turn gear bypassed failed confirmation");
        if(first){check(state.session.revision()==revision&&state.session.document().serialized()==before,"Failed helical calculation changed the document");calls=kernel::body_calculation_count.load();}
        else check(kernel::body_calculation_count.load()==calls,"Acknowledged failed helical calculation repeated OCCT");
    }
    // Kernel failure belongs to the actual tooth-space child. Reference errors
    // describe source/preparation failures and are not the kernel error store.
    const auto& calculated=state.session.calculated_boundaries();
    check(!calculated.empty()&&calculated.back().calculation_errors.contains(gear.id+":cut"),"Unstable helical cut is not marked unresolved");
    const auto path=std::filesystem::path("build/helical-20261201/native/unresolved.prtz");
    state.session.document().save(path,calculated);
    std::vector<kernel::BodyResult> saved;
    auto reopened=document::PartDocument::load(path,&saved);
    check(reopened.find_container(gear.id)&&reopened.find_container(gear.id)->mech_gear==gear.mech_gear&&
        !saved.empty()&&saved.back().calculation_errors==calculated.back().calculation_errors,"Unresolved helical definition/error did not persist");
    check(state.session.undo(),"Undo of unresolved helical gear is unavailable");
    auto undone=state.session.document().serialized(),expected=before;
    // The shared Undo contract retains allocated dimension identities to avoid
    // reusing a displayed identifier after branching history.
    for(const auto* key:{"dimension_identifiers","calculation_definition_fingerprint"}){undone.erase(key);expected.erase(key);}
    check(undone==expected,"Undo of unresolved helical gear did not restore the document");
    check(state.session.redo()&&state.session.calculated_boundaries().back().calculation_errors.contains(gear.id+":cut"),"Redo lost the unresolved helical cut");
    kernel::OcctKernel cold;auto regenerated=workspace::calculate_part_with_resolved_references(cold,reopened);
    check(!regenerated.empty()&&regenerated.back().calculation_errors.contains(gear.id+":cut"),"Regeneration silently accepted the unstable helical cut");
    std::cout<<"PASS unstable multi-turn rejection, private first failure, cached unresolved confirmation, Undo/Redo and save/reopen/regeneration.\n";
}
void compound_case(){
    auto part=document::PartDocument::create_default();const auto body=part.body_history.create_body("Compound gear");
    auto gear=workspace::create_mech_gear();gear.mech_gear.teeth=8;gear.mech_gear.cutter_radius=.38;
    const auto calls=kernel::body_calculation_count.load();
    auto draft=workspace::resolve_mech_gear_draft(gear,{});
    check(!workspace::mech_gear_preview_edges(draft).empty(),"Gear preview is empty");
    check(kernel::body_calculation_count.load()==calls,"Gear preview calculated a solid");
    workspace::Workspace live;const auto id=part.document_id;live.add_part(part,{});kernel::OcctKernel engine;
    check(workspace::commit_mech_gear(live,engine,id,gear),"Gear creation did not commit");
    auto& state=*live.open_part(id);
    const auto check_current=[&]{
        const auto& doc=state.session.document();doc.validate_mech_gears();
        check(doc.reference_errors.empty(),"Gear compound has reference errors");
        check(!state.session.calculated_boundaries().empty()&&state.session.calculated_boundaries().back().calculation_errors.empty(),"Gear compound failed calculation");
        for(const auto* role:{"blank","cut","pattern"})check(doc.find_container(gear.id+":"+role),"Gear child identity changed");
        const auto mesh=doc.construction_viewer_mesh();
        const auto circle=std::ranges::find_if(mesh.edges,[&](const auto& edge){return edge.reference.owner_id==gear.id&&
            edge.reference.semantic_key==document::gear_pitch_centerline_key;});
        check(circle!=mesh.edges.end()&&circle->exact_spline,"Gear Body lost its pitch circle after an edit");
        const auto values=document::gear_parameter_values(*doc.find_container(gear.id));
        const double diameter=std::ranges::find(values,"gear_reference_diameter",&document::GearParameterValue::key)->value;
        near(*circle->measured_length,pi*diameter);
    };
    check_current();
    {
        auto parameters=state.session.document();parameters.synchronize_dimension_identifiers();
        const auto symbol=[&](const char* key){return parameters.dimension_identifiers.identifier(gear.id,std::string("parameter:")+key);};
        check(!symbol("gear_module").empty()&&!symbol("gear_teeth").empty(),"Gear parameters are missing identifiers");
        const auto dimensions=workspace::relation_dimensions(parameters);
        check(!dimensions.at(symbol("gear_root_diameter")).input.writable,"Derived gear diameter is writable in Relations");
        for(const auto& [name,value]:dimensions)check(value.binding.owner_id==gear.id||!value.binding.owner_id.starts_with(gear.id+":"),"Generated gear member is independently driveable");
        for(double width:{12.,7.,15.}){
            parameters.relations=symbol("side0_length")+" = "+std::to_string(width)+"\n"+symbol("gear_shift")+" = 0.25\n";
            workspace::apply_relation_dimensions(parameters,{});
            near(parameters.find_container(gear.id)->feature.sides[0].length,width);
            near(parameters.find_container(gear.id)->mech_gear.shift,.25);
        }
        const auto blocked=[&](const char* key,double value){
            const auto before=parameters.history;bool rejected=false;
            try{static_cast<void>(workspace::assign_driving_dimension(parameters,{"dimension",gear.id,std::string("parameter:")+key},value));}
            catch(const std::invalid_argument&){rejected=true;}
            check(rejected&&parameters.history==before,"Invalid gear parameter modified the document");
        };
        blocked("gear_teeth",8.5);blocked("gear_root_diameter",10.);blocked("side0_length",-1.);
        parameters.find_container(gear.id)->value_locks.insert("gear_module");blocked("gear_module",3.);
        const auto annotations=document::primitive_parameter_dimensions(*parameters.find_container(gear.id));
        check(annotations.dimensions.size()==6,"Gear dimension set is incomplete");
        for(const auto& dimension:annotations.dimensions)check(dimension.driving==dimension.reference.semantic_key.starts_with("parameter:side"),"Derived gear annotation is driving");
    }
    for(auto widths:{std::array<double,2>{7,3},{0,10},{12,2},{10,0}}){
        auto value=*state.session.document().find_container(gear.id);
        for(unsigned side=0;side<2;++side){auto& settings=value.feature.sides[side];
            settings.operation=widths[side]>0?document::FeatureSideOperation::Extrusion:document::FeatureSideOperation::None;
            if(widths[side]>0)settings.length=widths[side];}
        const auto before=state.session.document().serialized();
        check(workspace::commit_mech_gear(live,engine,id,value),"Gear width edit did not commit");check_current();
        auto result=state.session.calculated_boundaries().back().body_boundaries.at(body).back();engine.ensure_body_properties(result);
        near(result.volume,1901.40020664*(widths[0]+widths[1])/10,1e-5);
        const auto after=state.session.document().serialized();
        check(state.session.undo()&&state.session.document().serialized()==before,"Gear Undo changed native definition");
        check(state.session.redo()&&state.session.document().serialized()==after,"Gear Redo changed native definition");
    }
    for(unsigned teeth:{14u,15u,8u}) {
        auto value=*state.session.document().find_container(gear.id);value.mech_gear.teeth=teeth;
        value.mech_gear.shift=teeth==14?.704663418630:teeth==15?.153030689777:0.;
        value.mech_gear.tip_shortening=teeth==14?.05:0.;
        check(workspace::commit_mech_gear(live,engine,id,value),"Changed tooth count did not commit");check_current();
        const auto shape=kernel::read_calculated_body_shape(state.session.calculated_boundaries().back().body_boundaries.at(body).back());
        check(BRepCheck_Analyzer(shape).IsValid(),"Changed gear parameter produced an invalid solid");
        const auto& current=state.session.document();
        check(current.find_container(gear.id+":pattern")->derived_copy.pattern->count==teeth,"Pattern did not follow tooth count");
        const auto& section=*std::ranges::find(current.sketches,gear.id+":cut:gear-space",&sketcher::Sketch::id);
        check(section.bsplines.size()==4&&section.bsplines.front().id==section.id+":left-root", "Changing tooth count lost root reference identity");
    }
    const auto no_op=kernel::body_calculation_count.load(),revision=state.session.revision();
    check(!workspace::commit_mech_gear(live,engine,id,*state.session.document().find_container(gear.id)),"Unchanged gear committed");
    check(kernel::body_calculation_count.load()==no_op&&state.session.revision()==revision,"Unchanged gear changed geometry or revision");
    const auto path=std::filesystem::path("build/gear-research-20261130/native/compound.prtz");
    state.session.document().save(path,state.session.calculated_boundaries());
    auto reopened=document::PartDocument::load(path);reopened.validate_mech_gears();
    check(std::ranges::count_if(reopened.construction_viewer_mesh().edges,[&](const auto& edge){return edge.reference.owner_id==gear.id&&
        edge.reference.semantic_key==document::gear_pitch_centerline_key;})==1,"Gear pitch circle did not survive native reopen");
    check(reopened.find_container(gear.id)->mech_gear==state.session.document().find_container(gear.id)->mech_gear,"Gear parameters did not persist");
    auto fresh=workspace::calculate_part_with_resolved_references(engine,reopened);
    check(!fresh.empty()&&fresh.back().calculation_errors.empty()&&reopened.reference_errors.empty(),"Gear compound cold regeneration failed");
    for(bool zero_width:{false,true}){
        const auto before=state.session.document().serialized();const auto revision=state.session.revision();
        auto invalid=*state.session.document().find_container(gear.id);
        if(zero_width)for(auto& side:invalid.feature.sides)side.operation=document::FeatureSideOperation::None;
        else invalid.mech_gear.cutter_radius=20.;
        workspace::ModelingConfirmation confirmation;
        auto previous_calls=kernel::body_calculation_count.load();
        for(bool first:{true,false}){
            workspace::ModelingConfirmationAttempt attempt(confirmation,live,id);bool rejected=false;
            try{static_cast<void>(workspace::commit_mech_gear(live,engine,id,invalid));}catch(const std::exception&){rejected=true;}
            check(rejected==first,"Gear failed confirmation did not preserve the two-OK contract");
            if(first){check(state.session.revision()==revision&&state.session.document().serialized()==before,"First failed gear OK changed the document");previous_calls=kernel::body_calculation_count.load();}
            else check(kernel::body_calculation_count.load()==previous_calls,"Unchanged second failed gear OK recalculated a solid");
        }
        check(state.session.document().reference_errors.contains(gear.id),"Failed gear is not marked unresolved");
        const auto unresolved_path=path.parent_path()/"unresolved.prtz";
        state.session.document().save(unresolved_path,state.session.calculated_boundaries());
        const auto unresolved=document::PartDocument::load(unresolved_path);
        check(unresolved.reference_errors.contains(gear.id)&&unresolved.find_container(gear.id)->mech_gear==invalid.mech_gear&&
            unresolved.find_container(gear.id)->feature.sides==invalid.feature.sides,"Unresolved gear did not persist");
        check(state.session.undo()&&state.session.document().serialized()==before,"Undo failed gear changed its previous definition");
    }
    {
        const auto calls=kernel::body_calculation_count.load(),revision=state.session.revision();
        const auto sources=workspace::drawing_annotation_sources(&live,id,path);
        unsigned pitch_count=0;
        for(const auto& source:sources){
            for(const auto& edge:source.construction)
                check(edge.reference.semantic_key!=document::gear_pitch_centerline_key,"3D pitch circle duplicates Drawing axis");
            for(const auto& d:source.dimensions)if(d.reference.semantic_key=="gear:pitch-circle"){
                ++pitch_count;
                const auto* parent=state.session.document().find_container(gear.id);
                const auto width=[&](unsigned side){return parent->feature.sides[side].operation==document::FeatureSideOperation::None?0.:parent->feature.sides[side].length;};
                near(kernel::dimension_dot(kernel::dimension_sub(d.witness_first,d.line_first),d.plane_normal),width(1));
                near(kernel::dimension_dot(kernel::dimension_sub(d.line_second,d.witness_first),d.plane_normal),width(0));
            }
        }
        check(pitch_count==1,"Drawing pitch circle missing or duplicated");
        unsigned count=0;
        for(const auto& source:sources)for(const auto& d:source.dimensions){
            check(!d.reference.owner_id.starts_with(gear.id+":"),"Drawing exposes a generated gear child dimension");
            if(d.reference.owner_id!=gear.id)continue;
            if(d.reference.semantic_key!="gear:pitch-circle")++count;
            check(d.driving==d.reference.semantic_key.starts_with("parameter:side"),"Drawing exposes a driving derived gear dimension");
        }
        check(count==6,"Drawing gear annotation source is incomplete");
        auto sheet=drawing::DrawingDocument::create_default();
        auto view=drawing::DrawingDocument::create_view(id,path,state.session.calculated_boundaries().back().mesh,drawing::ViewOrientation::Top);
        drawing::refresh_model_annotations(view,sources);
        const drawing::ModelAnnotationReference reference{id,gear.id,"parameter:gear_reference_diameter",{}};
        const auto diameter=std::ranges::find(view.model_annotations,reference,&drawing::ModelAnnotation::source);
        check(diameter!=view.model_annotations.end()&&!diameter->unresolved&&!diameter->curves.empty(),"Gear diameter not available in Drawing Show/Erase");
        near(diameter->value,16.);diameter->visible=true;
        const drawing::ModelAnnotationReference pitch_reference{id,gear.id,"gear:pitch-circle",{}};
        const auto pitch=std::ranges::find(view.model_annotations,pitch_reference,&drawing::ModelAnnotation::source);
        check(pitch!=view.model_annotations.end()&&drawing::circular_axis_annotation(*pitch),"Pitch circle is not an independent Drawing axis");
        pitch->visible=true;
        const auto circle=drawing::axis_annotation_geometry(view,*pitch);
        check(circle.curves.size()==1&&circle.curves.front().size()>64,"Pitch circle strokes missing");
        for(auto point:circle.curves.front())near(std::hypot(point.x-circle.center.x,point.y-circle.center.y),8.);
        drawing::ShowEraseSession session(view);
        const auto erased=session.preview(drawing::ShowEraseMode::Erase,drawing::ShowEraseSelection::RemoveSelected,{drawing::ModelAnnotationKind::Axis},{pitch_reference});
        check(!std::ranges::find(erased,pitch_reference,&drawing::ModelAnnotation::source)->visible&&
            std::ranges::find(erased,reference,&drawing::ModelAnnotation::source)->visible,"Erasing pitch circle changed its diameter dimension");
        sheet.sheets.front().views={view};const auto drawing_path=path.parent_path()/"gear-dimensions.drwz";sheet.save(drawing_path);
        check(drawing::DrawingDocument::load(drawing_path).sheets.front().views.front().model_annotations==view.model_annotations,"Gear drawing annotations did not persist");
        bool rejected=false;try{static_cast<void>(workspace::set_drawing_model_dimension(live,engine,sheet,drawing_path,view.id,reference,18.));}catch(const std::exception&){rejected=true;}
        check(rejected&&state.session.revision()==revision&&kernel::body_calculation_count.load()==calls,"Derived Drawing gear dimension changed geometry");
        drawing::refresh_model_annotations(view,workspace::drawing_annotation_sources(nullptr,id,path));
        const auto retained=std::ranges::find(view.model_annotations,reference,&drawing::ModelAnnotation::source);
        check(retained!=view.model_annotations.end()&&retained->visible&&retained->value==16.,"Gear Drawing lost its native source annotation after reopen");
    }
    {
        auto placed=*state.session.document().find_container(gear.id);
        for(const char* plane:{"xy","xz","yz"}) {
            document::ConstructionReference ref;ref.owner_id=body+":origin";
            ref.semantic_key=std::string("origin:plane:")+plane;ref.supports_offset=true;
            // Whole-Origin entry picks XZ as FRONT (-Y), XY as TOP (+Z),
            // then displays its positional rows in XY/XZ/YZ order.
            ref.orientation_drives_rotation=std::string_view(plane)!="yz";
            ref.orientation_role=std::string_view(plane)=="xz"?"front":
                std::string_view(plane)=="xy"?"top":"position_only";
            placed.placement.references.push_back(ref);
        }
        placed.placement.references[0].offset=4;
        placed.placement.rotation_offset_z=17;
        check(workspace::commit_mech_gear(live,engine,id,placed),"Gear angular correction did not commit");check_current();
        const auto valid=state.session.document();const auto valid_cache=state.session.calculated_boundaries();
        near(valid.find_container(gear.id)->placement.z,4);near(valid.find_container(gear.id)->placement.rotation_z,17);
        auto broken=valid;
        broken.find_container(gear.id)->placement.references.front().semantic_key="missing:gear-support";
        const auto keep=broken;
        auto broken_cache=workspace::calculate_part_with_resolved_references(engine,broken,&valid_cache);
        check(broken.reference_errors.contains(gear.id),"Missing gear support was not reported");
        check(!broken.find_container(gear.id)->placement.reference_valid,"Missing gear support retained valid placement status");
        for(const auto& item:keep.history)if(item.id==gear.id||item.mech_gear_binding.parent_id==gear.id){
            auto expected=item.placement;const auto& current=broken.find_container(item.id)->placement;
            expected.reference_valid=current.reference_valid;
            check(current==expected,"Missing gear support changed its retained frame");
        }
        for(const auto& section:keep.sketches){const auto current=std::ranges::find(broken.sketches,section.id,&sketcher::Sketch::id);
            check(current!=broken.sketches.end()&&current->serialized()==section.serialized(),"Missing gear support changed its owned section");}
        auto disk=document::PartDocument::from_serialized(broken.serialized(broken_cache));
        check(disk.find_container(gear.id)->placement==broken.find_container(gear.id)->placement,"Unresolved gear persistence moved the frame");
        disk.find_container(gear.id)->placement.references=valid.find_container(gear.id)->placement.references;
        const auto repaired=workspace::calculate_part_with_resolved_references(engine,disk,&broken_cache);
        check(disk.reference_errors.empty()&&!repaired.empty()&&repaired.back().calculation_errors.empty(),"Gear replacement reference did not repair");
        auto result=repaired.back().body_boundaries.at(body).back();engine.ensure_body_properties(result);near(result.volume,1901.40020664,1e-5);
        for(const auto angles:{std::array<double,3>{31,-23,17},{-42,18,-67},{0,90,17}}){
            auto rotated=valid;auto& p=rotated.find_container(gear.id)->placement;
            p.rotation_offset_x=angles[0];p.rotation_offset_y=angles[1];p.rotation_offset_z=angles[2];
            const auto cache=workspace::calculate_part_with_resolved_references(engine,rotated,&valid_cache);
            check(rotated.reference_errors.empty()&&!cache.empty()&&cache.back().calculation_errors.empty(),"Spatial gear correction failed regeneration");
            auto shape=cache.back().body_boundaries.at(body).back();engine.ensure_body_properties(shape);near(shape.volume,1901.40020664,1e-5);
            auto reopened=document::PartDocument::from_serialized(rotated.serialized(cache));
            const auto cold=workspace::calculate_part_with_resolved_references(engine,reopened);
            check(reopened.reference_errors.empty()&&!cold.empty()&&cold.back().calculation_errors.empty(),"Spatial gear correction failed cold regeneration");
            // Reopening reconstructs transient reference-support objects. Check
            // their persisted definition and every physical frame, not pointer
            // equality of independently reconstructed runtime supports.
            check(reopened.serialized().at("history")==rotated.serialized().at("history"),"Spatial gear correction changed its authored history on cold regeneration");
            for(const auto& item:rotated.history){
                const auto* restored=reopened.find_container(item.id);
                check(restored&&restored->placement==item.placement,"Spatial gear correction changed a physical frame on cold regeneration");
            }
        }
        auto detached=valid;workspace::HistoryDeletionPlan deletion;
        deletion.removed.insert(body+":origin");deletion.affected.insert(gear.id);deletion.unavailable=deletion.removed;
        workspace::detach_deleted_history_references(detached,deletion);
        const auto retained=detached;
        static_cast<void>(workspace::refresh_mech_gears(detached,{},{}));
        check(detached.removed_reference_states.contains(gear.id)&&detached.reference_errors.contains(gear.id),"Pruned gear reference was silently repaired");
        for(const auto& item:retained.history)if(item.id==gear.id||item.mech_gear_binding.parent_id==gear.id)
            check(detached.find_container(item.id)->placement==item.placement,"Pruned gear reference moved the frame");
        const auto remove=workspace::plan_history_deletion(valid,gear.id);
        for(const auto* role:{"blank","cut","pattern"})check(remove.removed.contains(gear.id+":"+role),"Gear deletion did not include its child");
    }
    {
        const auto calls=kernel::body_calculation_count.load();
        auto assembly=assembly::AssemblyDocument::create_default();
        for(int i=0;i<2;++i){
            assembly::PartOccurrence occurrence;occurrence.occurrence_id="gear-"+std::to_string(i);
            occurrence.source_document_id=id;occurrence.source_path=path;
            occurrence.calculated_source=document::component_source(state.session.document(),state.session.calculated_boundaries());
            occurrence.placement.x=100*i;occurrence.placement.rotation_y=90;
            assembly.components.push_back(occurrence);
        }
        assembly.synchronize_history();const auto assembly_id=assembly.document_id;
        const auto scene=assembly.build_scene();std::set<std::string> view_occurrences;
        for(const auto& edge:scene.edges)if(edge.reference.semantic_key==document::gear_pitch_centerline_key){
            check(edge.exact_spline&&edge.reference.owner_id==gear.id&&view_occurrences.insert(edge.reference.instance_path).second,
                "Assembly pitch circle lost its exact geometry or occurrence identity");
            for(double u:{0.,.137,.25,.5,.75,.913}){
                const auto point=kernel::bspline_value(*edge.exact_spline,u);
                check(std::abs(point.x-4)<1e-8||std::abs(point.x-104)<1e-8,"Assembly pitch circle ignored occurrence placement");
                near(std::hypot(point.y,point.z),8);
            }
        }
        check(view_occurrences.size()==2,"Assembly View does not display both gear pitch circles");
        live.add_assembly(assembly,path.parent_path()/"gear-pair.asmz");
        const auto sources=workspace::drawing_annotation_sources(&live,assembly_id,path.parent_path()/"gear-pair.asmz");
        for(const auto& source:sources)for(const auto& edge:source.construction)
            check(edge.reference.semantic_key!=document::gear_pitch_centerline_key,"Assembly Drawing duplicates its gear pitch circle");
        std::set<std::string> occurrences;
        for(const auto& source:sources)for(const auto& d:source.dimensions)if(d.reference.semantic_key=="gear:pitch-circle"){
            check(source.document_id==id&&d.reference.owner_id==gear.id&&d.reference.instance_path==source.instance_path,"Gear circle lost source or occurrence ownership");
            check(occurrences.insert(source.instance_path).second,"Gear circle occurrences collapsed");
            near(d.value,16);near(d.witness_first.y,0);near(d.witness_first.z,0);
            check(std::abs(d.witness_first.x-4)<1e-8||std::abs(d.witness_first.x-104)<1e-8,"Gear circle ignored placed occurrence");
            near(d.plane_normal.x,1);near(d.plane_normal.y,0);near(d.plane_normal.z,0);
        }
        check(occurrences.size()==2&&kernel::body_calculation_count.load()==calls,"Assembly gear circles missing or recalculated");
    }
    std::cout<<"PASS gear compound creation, stable children, repeated widths, Parameters/Relations, locks, unchanged OK, failed confirmation, Undo/Redo, native roundtrip, Drawing Show/Erase, angular correction, reference loss/repair and atomic deletion.\n"<<std::flush;
}
}
int main(int argc,char** argv){try{
    if(argc>1&&std::string(argv[1])=="--helical"){
        for(double beta:{25.,-25.})for(auto widths:{std::array<double,2>{7,3},{0,10}})helical_case(beta,widths[0],widths[1]);
        for(double beta:{25.,-25.})helical_case(beta,7,3,true);
        helical_failure_case();
        std::cout<<"PASS helical native blank/cut/Pattern, both hands and signed widths, save/reopen and cold regeneration.\n";return 0;
    }
    std::cout<<std::setprecision(12);section_matrix();pitch_circle_matrix();pitch_cylinder_matrix();gear_axis_matrix();
    if(argc>1&&std::string(argv[1])=="--compound"){compound_case();return 0;}
    for(auto widths:{std::array<double,2>{10,0},{0,10},{7,3}}){
        solid_case(8,0,widths[0],widths[1],1901.40020664);
        solid_case(20,0,widths[0],widths[1],12371.9610962);
        solid_case(40,.5,widths[0],widths[1],52405.9294698);
    }
    std::cout<<"PASS native bounded profiles, phase datum, ordinary blank/cut/Pattern, both widths and save/reopen/regeneration.\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
