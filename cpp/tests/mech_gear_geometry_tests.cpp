#include <zima/document/mech_gear.hpp>
#include <zima/document/sprocket_geometry.hpp>
#include <zima/document/gear_geometry.hpp>
#include <zima/document/gear_pair.hpp>
#include <zima/document/internal_gear_geometry.hpp>
#include <zima/document/rack_gear_geometry.hpp>
#include <zima/document/face_milled_gear_parameters.hpp>
#include <zima/kernel/face_milled_gear_domain.hpp>
#include <zima/document/cnc_herringbone_parameters.hpp>
#include <zima/kernel/cnc_herringbone_geometry.hpp>
#include <zima/document/bevel_gear_geometry.hpp>
#include <zima/document/part_document.hpp>
#include <zima/document/placement_json.hpp>
#include <zima/document/placement_exact_surface.hpp>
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
#include <zima/kernel/curve_evaluation.hpp>
#include <zima/drawing/measurement_dimension.hpp>
#include <nlohmann/json.hpp>
#include <BRepCheck_Analyzer.hxx>
#include <BRepBndLib.hxx>
#include <Bnd_Box.hxx>
#include <TopExp_Explorer.hxx>
#include <BRep_Tool.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <TopoDS.hxx>
#include <BRepAlgoAPI_Common.hxx>
#include <BRepClass3d_SolidClassifier.hxx>
#include <BRepBuilderAPI_Transform.hxx>
#include <BRepBuilderAPI_MakeVertex.hxx>
#include <BRepGProp.hxx>
#include <BRepExtrema_DistShapeShape.hxx>
#include <GProp_GProps.hxx>
#include <gp_Ax1.hxx>
#include <chrono>
#include <iostream>
#include <iomanip>
#include <filesystem>
#include <fstream>
using namespace zima;
using namespace document::gear_geometry;
namespace {
void check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
void near(double a,double b,double tolerance=1e-8){if(std::abs(a-b)>=tolerance)throw std::runtime_error("Gear equation mismatch: "+std::to_string(a)+" versus "+std::to_string(b)+", tolerance "+std::to_string(tolerance));}
#include "face_milled_gear_native.inc"
#include "herringbone_groove_native.inc"
#include "cnc_herringbone_native.inc"
void rotation_axis_matrix(){
    const auto calls=kernel::body_calculation_count.load();unsigned cases=0;
    for(auto kind:{Kind::External,Kind::Internal,Kind::Bevel,Kind::Worm,Kind::WormWheel})
    for(double beta:{0.,-25.,25.})for(bool rotated:{false,true})
    for(auto widths:{std::array<double,2>{10,0},{0,10},{7,3}}) {
        auto gear=workspace::create_mech_gear();gear.mech_gear.kind=kind;gear.mech_gear.helix_degrees=beta;
        for(unsigned i=0;i<2;++i){gear.feature.sides[i].length=widths[i];
            gear.feature.sides[i].operation=widths[i]>0?document::FeatureSideOperation::Extrusion:document::FeatureSideOperation::None;}
        gear.placement.x=14;gear.placement.y=-7;gear.placement.z=3;
        if(rotated){gear.placement.rotation_x=31;gear.placement.rotation_y=-23;gear.placement.rotation_z=17;}
        const auto mesh=document::gear_pitch_centerline(gear);
        check(mesh.axes.size()==1&&mesh.original_references.axes.size()==1,"Gear rotation axis missing or duplicated");
        const auto& axis=mesh.axes.front();
        check(axis.reference.owner_id==gear.id&&axis.reference.semantic_key==document::gear_rotation_axis_key&&
            axis.reference==mesh.original_references.axes.front().reference,"Gear axis lost parent identity");
        near(kernel::dimension_dot(axis.direction,axis.direction),1);near(axis.display_length,widths[0]+widths[1]+2);
        const kernel::Vec3 origin{14,-7,3};const auto offset=kernel::dimension_sub(axis.point,origin);
        near(kernel::dimension_dot(offset,axis.direction),(widths[0]-widths[1])/2);
        auto radial=kernel::dimension_cross(offset,axis.direction);near(kernel::dimension_dot(radial,radial),0);
        // The exact pitch circle is perpendicular to the rotation line and its
        // centre lies on it, including translated and rotated bevel gears.
        for(double u:{0.,.137,.25,.5,.75,.913})
            near(kernel::dimension_dot(kernel::dimension_sub(kernel::bspline_value(*mesh.edges.front().exact_spline,u),origin),axis.direction),0);
        auto attachment=workspace::create_mech_gear().placement;
        document::ConstructionReference ref;ref.owner_id=gear.id;ref.semantic_key=std::string(document::gear_rotation_axis_key);
        ref.supports_offset=false;ref.orientation_drives_rotation=true;ref.orientation_role="top";
        attachment.references={ref};check(document::resolve_placement(attachment,mesh.original_references),"Gear rotation axis cannot drive placement");
        const auto frame=kernel::annotation_frame({attachment.x,attachment.y,attachment.z},
            {attachment.rotation_x,attachment.rotation_y,attachment.rotation_z});
        near(kernel::dimension_dot(frame.axes[2],axis.direction),1);
        radial=kernel::dimension_cross(kernel::dimension_sub(frame.origin,axis.point),axis.direction);near(kernel::dimension_dot(radial,radial),0);
        drawing::ModelAnnotationSource source;source.document_id="axis-part";source.instance_path="axis-occurrence";
        source.axes={axis};source.axes.front().reference.instance_path=source.instance_path;
        for(auto orientation:{drawing::ViewOrientation::Front,drawing::ViewOrientation::Back,
                drawing::ViewOrientation::Left,drawing::ViewOrientation::Right,
                drawing::ViewOrientation::Top,drawing::ViewOrientation::Bottom}) {
            drawing::DrawingView view;view.camera=drawing::standard_camera(orientation);
            drawing::refresh_model_annotations(view,std::vector{source});
            const auto offered=drawing::show_erase_candidates(view.model_annotations,drawing::ShowEraseMode::Show,{drawing::ModelAnnotationKind::Axis});
            check(offered.size()==1&&offered.front().semantic_id==document::gear_rotation_axis_key&&
                offered.front().instance_path==source.instance_path,"Drawing lost rotation-axis occurrence identity");
            drawing::ShowEraseSession show(view);
            view.model_annotations=show.preview(drawing::ShowEraseMode::Show,drawing::ShowEraseSelection::KeepSelected,
                {drawing::ModelAnnotationKind::Axis},{offered.front()});
            check(view.model_annotations.front().visible&&view.model_annotations.front().model_axis.has_value(),"Drawing cannot show the analytic rotation axis");
            const auto restored=drawing::deserialize_model_annotations(drawing::serialize_model_annotations(view.model_annotations));
            check(restored==view.model_annotations,"Drawing rotation axis did not persist");
            drawing::refresh_model_annotations(view,std::vector{source});
            check(view.model_annotations.front().visible&&!view.model_annotations.front().unresolved,"Drawing refresh lost rotation axis visibility");
            drawing::ShowEraseSession erase(view);
            const auto erased=erase.preview(drawing::ShowEraseMode::Erase,drawing::ShowEraseSelection::RemoveSelected,
                {drawing::ModelAnnotationKind::Axis},{offered.front()});
            check(!erased.front().visible,"Drawing cannot hide the rotation axis");
        }
        gear.suppressed=true;const auto hidden=document::gear_pitch_centerline(gear);
        check(hidden.axes.empty()&&hidden.original_references.axes.empty(),"Suppressed gear exposes its rotation axis");++cases;
    }
    check(kernel::body_calculation_count.load()==calls,"Gear axis presentation or attachment calculated material");
    std::cout<<"PASS gear rotation axes: "<<cases<<" family/helix/frame/width cases and exact downstream placement, zero body calculations.\n";
}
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
void sprocket_case() {
    using namespace document::sprocket;
    namespace fs=std::filesystem;
    const auto directory=fs::path("build/verification/gears/roller-sprocket");
    fs::create_directories(directory);
    for(const auto& row:chains)for(unsigned z=min_teeth;z<=max_teeth;++z) {
        Parameters p;p.kind=Kind::Sprocket;p.teeth=z;p.chain_size=row.size;
        const document::sprocket::Profile g(p);
        near(2*g.pitch*std::sin(pi/z),row.pitch);
        near(g.pitch-g.root,.505*row.roller);
        near(std::hypot(g.cx-g.pitch,g.cy),g.flank-g.seat);
        near(std::hypot(g.tip*std::cos(g.tip_angle)-g.cx,g.tip*std::sin(g.tip_angle)-g.cy),g.flank);
        check(g.tip_angle>0&&g.tip_angle<pi/z&&g.tip>g.pitch,"Sprocket tip interference");
        check(document::load_mech_gear(document::serialize_mech_gear(p))==p,"Sprocket parameter roundtrip failed");
    }
    const auto original=document::serialize_mech_gear(Parameters{});
    check(original.at("version")==4&&document::serialize_mech_gear(document::load_mech_gear(original))==original,
        "Earlier gear data changed");
    for(unsigned size:{6u,8u,12u,24u}) {
        auto part=document::PartDocument::create_default();const auto body=part.body_history.create_body("Sprocket");
        auto wheel=workspace::create_mech_gear();auto& p=wheel.mech_gear;p.kind=Kind::Sprocket;
        p.chain_size=size;p.teeth=size==6?9:size==8?20:size==12?23:41;
        const auto width=nominal_width(chain(size));
        document::assign_gear_parameter(wheel,"gear_width",width);
        near(wheel.feature.sides[0].length,width/2);near(wheel.feature.sides[1].length,width/2);
        const auto calls=kernel::body_calculation_count.load();
        const auto draft=workspace::resolve_mech_gear_draft(wheel,{});
        const auto edges=workspace::mech_gear_preview_edges(draft);
        const auto pitch=document::gear_pitch_centerline(draft.parent);
        const auto& section=draft.sections.blank;
        check(section.arcs.size()==4*p.teeth&&!edges.empty()&&pitch.edges.size()==1&&pitch.axes.size()==1&&
            pitch.edges.front().dash_dot&&kernel::body_calculation_count.load()==calls,"Sprocket preview/axis failed");
        const document::sprocket::Profile g(p);
        // Integrate the four oriented circular boundaries per gap independently.
        const auto sector=[](double cx,double cy,double r,double a,double b) {
            return .5*(r*r*(b-a)+r*cx*(std::sin(b)-std::sin(a))+r*cy*(std::cos(a)-std::cos(b)));
        };
        const double area=p.teeth*(sector(g.pitch,0,g.seat,pi+g.half_seat,pi-g.half_seat)
            +2*sector(g.cx,g.cy,g.flank,pi-g.half_seat,g.flank_angle)+sector(0,0,g.tip,g.tip_angle,g.step-g.tip_angle));
        part=workspace::prepare_mech_gear(part,wheel,{});
        check(part.history.size()==2&&part.sketches.size()==1,"Sprocket history ownership failed");
        kernel::OcctKernel engine;const auto start=std::chrono::steady_clock::now();
        auto calculated=workspace::calculate_part_with_resolved_references(engine,part);
        check(!calculated.empty()&&calculated.back().calculation_errors.empty(),"Sprocket native extrusion failed");
        auto result=calculated.back().body_boundaries.at(body).back();auto shape=kernel::read_calculated_body_shape(result);
        unsigned solids=0;for(TopExp_Explorer it(shape,TopAbs_SOLID);it.More();it.Next())++solids;
        check(solids==1&&BRepCheck_Analyzer(shape).IsValid(),"Sprocket is not one valid solid");
        engine.ensure_body_properties(result);near(result.volume,width*area,1e-7*result.volume);
        for(double z:{-width/2,0.,width/2}) {
            BRepExtrema_DistShapeShape distance(BRepBuilderAPI_MakeVertex(gp_Pnt(g.root,0,z)).Vertex(),shape);
            check(distance.IsDone()&&distance.Value()<2e-6,"Sprocket root placement failed");
        }
        const auto path=directory/(std::to_string(size)+".prtz");part.save(path,calculated);
        auto reopened=document::PartDocument::load(path);
        check(reopened.find_container(wheel.id)->mech_gear==p,"Sprocket save/reopen failed");
        auto revised=*reopened.find_container(wheel.id);
        document::assign_gear_parameter(revised,"gear_teeth",p.teeth+1);
        auto changed=workspace::prepare_mech_gear(reopened,revised,{});
        check(changed.sketches.front().id==section.id&&changed.sketches.front().arcs.size()==4*(p.teeth+1),
              "Sprocket edit lost profile identity");
        auto regen=workspace::calculate_part_with_resolved_references(engine,changed);
        check(!regen.empty()&&regen.back().calculation_errors.empty(),"Sprocket regeneration failed");
        std::cout<<chain(size).name<<" z="<<p.teeth<<" calculation, checks, reopen, edit and regeneration ms="
                 <<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count()<<'\n';
    }
}

void rack_case(unsigned teeth,double corner,bool placed) {
    auto part=document::PartDocument::create_default();const auto body=part.body_history.create_body("Rack specimen");
    auto gear=workspace::create_mech_gear();gear.mech_gear.kind=Kind::Rack;gear.mech_gear.teeth=teeth;
    gear.mech_gear.cutter_radius=corner;gear.mech_gear.thickness_reduction=.04;
    gear.feature.sides[0].length=7;gear.feature.sides[1].operation=document::FeatureSideOperation::Extrusion;gear.feature.sides[1].length=3;
    if(placed){gear.placement.x=14;gear.placement.y=-7;gear.placement.z=3;
        gear.placement.rotation_offset_x=31;gear.placement.rotation_offset_y=-23;gear.placement.rotation_offset_z=17;}
    const auto calls=kernel::body_calculation_count.load();const auto draft=workspace::resolve_mech_gear_draft(gear,{});
    const auto preview=workspace::mech_gear_preview_edges(draft);
    check(preview.size()>teeth*10&&kernel::body_calculation_count.load()==calls,"Rack wire preview missing or calculated material");
    const auto pitch=document::gear_pitch_centerline(draft.parent);
    check(pitch.edges.size()==1&&pitch.axes.empty()&&!pitch.edges.front().exact_spline,
        "Rack pitch datum incorrectly describes a rotating gear");
    const RackProfile profile(gear.mech_gear);
    check(pitch.edges.front().measured_length.has_value(),"Rack pitch datum has no exact length");
    near(*pitch.edges.front().measured_length,profile.length);
    const double alpha=gear.mech_gear.pressure_degrees*pi/180;
    near(profile.join_x-profile.half_space-profile.join_y*std::tan(alpha),0);
    for(unsigned i=0;i<31;++i) {
        const double a=-pi/2+(pi/2-alpha)*i/30;const auto point=profile.root_point(a);
        near(std::hypot(point.x-profile.cx,point.y-profile.cy),profile.radius);
    }
    // Independent midpoint integration of each root-circle / pressure-line gap.
    double removed=0;constexpr unsigned samples=100000;
    for(unsigned i=0;i<samples;++i) {
        const double y=profile.root+(profile.top-profile.root)*(i+.5)/samples;
        const double half=y<profile.join_y?profile.cx+std::sqrt(std::max(0.,profile.radius*profile.radius-(y-profile.cy)*(y-profile.cy))):
            pi*gear.mech_gear.module/4+gear.mech_gear.thickness_reduction/2+y*std::tan(alpha);
        removed+=2*half*(profile.top-profile.root)/samples;
    }
    near(profile.area(),profile.length*(profile.top-profile.bottom)-teeth*removed,1e-6*profile.area());
    part=workspace::prepare_mech_gear(part,gear,{});
    check(part.history.size()==2&&part.sketches.size()==1,"Rack has unnecessary cut or Pattern history");
    kernel::OcctKernel engine;const auto start=std::chrono::steady_clock::now();
    auto calculated=workspace::calculate_part_with_resolved_references(engine,part);
    if(!calculated.empty())for(const auto& [id,error]:calculated.back().calculation_errors)std::cerr<<id<<": "<<error<<'\n';
    check(!calculated.empty()&&calculated.back().calculation_errors.empty(),"Rack native extrusion failed");
    auto result=calculated.back().body_boundaries.at(body).back();const auto shape=kernel::read_calculated_body_shape(result);
    unsigned solids=0;for(TopExp_Explorer it(shape,TopAbs_SOLID);it.More();it.Next())++solids;
    check(solids==1&&BRepCheck_Analyzer(shape).IsValid(),"Rack is not one valid solid");
    engine.ensure_body_properties(result);near(result.volume,10*profile.area(),1e-7*result.volume);
    const auto& p=part.find_container(gear.id)->placement;
    const auto frame=kernel::annotation_frame({p.x,p.y,p.z},{p.rotation_x,p.rotation_y,p.rotation_z});
    for(unsigned tooth:{0u,teeth-1})for(double z:{-3.,2.,7.})for(double t:{.13,.53,.89}) {
        const auto q=profile.root_point(-pi/2+(pi/2-alpha)*t);
        const auto point=kernel::dimension_add(frame.origin,kernel::dimension_add(kernel::dimension_scale(frame.axes[0],-profile.length/2+tooth*profile.pitch+q.x),
            kernel::dimension_add(kernel::dimension_scale(frame.axes[1],q.y),kernel::dimension_scale(frame.axes[2],z))));
        BRepExtrema_DistShapeShape distance(BRepBuilderAPI_MakeVertex(gp_Pnt(point.x,point.y,point.z)).Vertex(),shape);
        check(distance.IsDone()&&distance.Value()<2e-6,"Rack native root is not its authored circular profile");
    }
    const auto directory=std::filesystem::path("build/verification/gears/rack-native");std::filesystem::create_directories(directory);
    const auto path=directory/(std::to_string(teeth)+"-"+std::to_string(corner)+(placed?"-placed":"")+".prtz");part.save(path,calculated);
    auto reopened=document::PartDocument::load(path);
    check(reopened.serialized().at("history")==part.serialized().at("history"),"Rack native definition changed");
    const auto fresh=workspace::calculate_part_with_resolved_references(engine,reopened);
    check(!fresh.empty()&&fresh.back().calculation_errors.empty(),"Rack cold regeneration failed");
    auto replay=fresh.back().body_boundaries.at(body).back();engine.ensure_body_properties(replay);near(replay.volume,result.volume,1e-7*result.volume);
    const auto identities=[](const auto& mesh){std::set<std::tuple<std::string,std::string,std::string>> keys;
        for(const auto& face:mesh.triangle_references)keys.insert({face.owner_id,face.semantic_key,face.instance_path});
        for(const auto& edge:mesh.edges)keys.insert({edge.reference.owner_id,edge.reference.semantic_key,edge.reference.instance_path});return keys;};
    check(identities(replay.mesh)==identities(result.mesh),"Rack cold regeneration changed reference identities");
    std::cout<<"rack,"<<teeth<<','<<corner<<','<<placed<<",volume="<<result.volume<<",complete_fixture_ms="
        <<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count()<<std::endl;
}
void internal_helical_case(double beta,double positive,double negative,bool placed) {
    auto part=document::PartDocument::create_default();const auto body=part.body_history.create_body("Internal helical specimen");
    auto gear=workspace::create_mech_gear();gear.mech_gear.kind=Kind::InternalHelical;gear.mech_gear.teeth=60;
    gear.mech_gear.helix_degrees=beta;gear.mech_gear.cutter_radius=.2;
    if(placed){gear.placement.x=14;gear.placement.y=-7;gear.placement.z=3;
        gear.placement.rotation_offset_x=31;gear.placement.rotation_offset_y=-23;gear.placement.rotation_offset_z=17;}
    for(unsigned side=0;side<2;++side){auto& settings=gear.feature.sides[side];const auto width=side?negative:positive;
        settings.operation=width?document::FeatureSideOperation::Extrusion:document::FeatureSideOperation::None;if(width)settings.length=width;}
    const auto calls=kernel::body_calculation_count.load();
    const auto preview=workspace::mech_gear_preview_edges(workspace::resolve_mech_gear_draft(gear,{}));
    check(!preview.empty()&&kernel::body_calculation_count.load()==calls,"Internal helical preview calculated material");
    part=workspace::prepare_mech_gear(part,gear,{});kernel::OcctKernel engine;
    const auto start=std::chrono::steady_clock::now();
    auto calculated=workspace::calculate_part_with_resolved_references(engine,part);
    if(!calculated.empty())for(const auto& [id,error]:calculated.back().calculation_errors)std::cerr<<id<<": "<<error<<'\n';
    check(!calculated.empty()&&calculated.back().calculation_errors.empty(),"Internal helical native blank/cut/Pattern failed");
    auto result=calculated.back().body_boundaries.at(body).back();const auto shape=kernel::read_calculated_body_shape(result);
    unsigned solids=0;for(TopExp_Explorer it(shape,TopAbs_SOLID);it.More();it.Next())++solids;
    check(solids==1&&BRepCheck_Analyzer(shape).IsValid(),"Internal helical gear is not one valid solid");
    const InternalProfile profile({gear.mech_gear,30,0,6});
    double half_area=profile.rf*profile.rf*std::atan2(profile.point(true,0).x,profile.point(true,0).y),length=0;
    constexpr unsigned count=4000;
    for(bool root:{true,false})for(unsigned i=0;i<=count;++i) {
        const auto point=profile.point(root,double(i)/count),tangent=profile.tangent(root,double(i)/count);
        const double weight=(i==0||i==count)?1:(i%2?4:2);
        half_area+=weight*(point.y*tangent.x-point.x*tangent.y)/(3*count);length+=weight*norm(tangent)/(3*count);
    }
    const auto tip=profile.point(false,1);half_area+=profile.ra*profile.ra*(pi/gear.mech_gear.teeth-std::atan2(tip.x,tip.y));
    const double exact_volume=(pi*profile.outer_radius*profile.outer_radius-gear.mech_gear.teeth*half_area)*(positive+negative);
    engine.ensure_body_properties(result);
    near(result.volume,exact_volume,2*gear.mech_gear.teeth*length*profile.max_bound*(positive+negative)+.0001);
    const auto& placement=part.find_container(gear.id)->placement;
    const auto frame=kernel::annotation_frame({placement.x,placement.y,placement.z},{placement.rotation_x,placement.rotation_y,placement.rotation_z});
    const auto section=document::gear_sections("oracle-blank","oracle-cut",gear.mech_gear);
    for(double z:{-negative+.07*(positive+negative),.5*(positive-negative),positive-.07*(positive+negative)})
    for(bool root:{false,true})for(double t:{.17,.73})for(bool left:{false,true}) {
        auto p=profile.point(root,t);if(left)p.x=-p.x;
        p=rotate(p,section.phase_degrees*pi/180+z*std::tan(beta*pi/180)/profile.r);
        const auto v=kernel::dimension_add(frame.origin,kernel::dimension_add(kernel::dimension_scale(frame.axes[0],p.x),
            kernel::dimension_add(kernel::dimension_scale(frame.axes[1],p.y),kernel::dimension_scale(frame.axes[2],z))));
        BRepExtrema_DistShapeShape distance(BRepBuilderAPI_MakeVertex(gp_Pnt(v.x,v.y,v.z)).Vertex(),shape);
        check(distance.IsDone()&&distance.Value()<profile.error_budget+2e-6,"Internal helical surface violates its analytic cutter envelope");
    }
    const auto directory=std::filesystem::path("build/verification/gears/internal-helical-native");std::filesystem::create_directories(directory);
    const auto path=directory/(std::to_string(beta)+(placed?"-placed":"")+".prtz");part.save(path,calculated);
    auto reopened=document::PartDocument::load(path);check(reopened.serialized().at("history")==part.serialized().at("history"),"Internal helical native history changed");
    const auto fresh=workspace::calculate_part_with_resolved_references(engine,reopened);
    check(!fresh.empty()&&fresh.back().calculation_errors.empty(),"Internal helical cold regeneration failed");
    auto replay=fresh.back().body_boundaries.at(body).back();engine.ensure_body_properties(replay);near(replay.volume,result.volume,1e-6);
    const auto identities=[](const auto& mesh){std::set<std::tuple<std::string,std::string,std::string>> keys;
        for(const auto& face:mesh.triangle_references)keys.insert({face.owner_id,face.semantic_key,face.instance_path});
        for(const auto& edge:mesh.edges)keys.insert({edge.reference.owner_id,edge.reference.semantic_key,edge.reference.instance_path});return keys;};
    check(identities(replay.mesh)==identities(result.mesh),"Internal helical regeneration changed face/edge identity");
    std::cout<<"internal-helical,"<<beta<<','<<positive<<','<<negative<<','<<placed<<",volume="<<result.volume<<",analytic_error="<<result.volume-exact_volume
        <<",complete_fixture_ms="<<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count()<<std::endl;
}
void internal_case(){
    auto part=document::PartDocument::create_default();const auto body=part.body_history.create_body("Internal gear specimen");
    auto gear=workspace::create_mech_gear();gear.mech_gear.kind=Kind::Internal;gear.mech_gear.teeth=60;
    workspace::Workspace live;const auto id=part.document_id;live.add_part(part,{});kernel::OcctKernel engine;
    const auto directory=std::filesystem::path("build/verification/gears/internal-native");std::filesystem::create_directories(directory);
    for(unsigned iteration=0;iteration<3;++iteration) {
        if(iteration)gear=*live.open_part(id)->session.document().find_container(gear.id);
        gear.mech_gear.shift=iteration==1?.4:0.;gear.mech_gear.pinion_cutter_shift=iteration==1?.1:0.;
        gear.mech_gear.rim_thickness=iteration==1?8:6;
        if(iteration==1) {
            const auto before=live.open_part(id)->session.document().serialized();bool rejected=false;
            try{static_cast<void>(workspace::commit_mech_gear(live,engine,id,gear));}
            catch(const std::invalid_argument&){rejected=true;}
            check(rejected&&live.open_part(id)->session.document().serialized()==before,"Invalid internal cutter changed the document");
            gear.mech_gear.cutter_radius=.2;
        }
        gear.feature.sides[0].operation=iteration==2?document::FeatureSideOperation::None:document::FeatureSideOperation::Extrusion;
        gear.feature.sides[0].length=7;
        gear.feature.sides[1].operation=document::FeatureSideOperation::Extrusion;gear.feature.sides[1].length=iteration==2?10:3;
        const auto calls=kernel::body_calculation_count.load();
        const auto draft=workspace::resolve_mech_gear_draft(gear,{});
        const auto preview=workspace::mech_gear_preview_edges(draft);
        check(std::ranges::count_if(preview,[](const auto& edge){return edge.reference.semantic_key.starts_with("rim:");})==2,
            "Internal gear preview lost its two outer rim circles");
        check(kernel::body_calculation_count.load()==calls,"Internal preview calculated a solid");
        const auto before=live.open_part(id)->session.document().serialized();
        const auto start=std::chrono::steady_clock::now();
        check(workspace::commit_mech_gear(live,engine,id,gear),"Internal gear did not commit");
        auto& state=*live.open_part(id);const auto& doc=state.session.document();doc.validate_mech_gears();
        check(doc.reference_errors.empty()&&state.session.calculated_boundaries().back().calculation_errors.empty(),"Internal gear has unresolved material");
        auto result=state.session.calculated_boundaries().back().body_boundaries.at(body).back();
        const auto shape=kernel::read_calculated_body_shape(result);
        unsigned solids=0;for(TopExp_Explorer ex(shape,TopAbs_SOLID);ex.More();ex.Next())++solids;
        check(solids==1&&BRepCheck_Analyzer(shape).IsValid(),"Internal gear is not one valid solid");
        engine.ensure_body_properties(result);
        const auto& p=gear.mech_gear;const InternalProfile profile({p,p.pinion_cutter_teeth,p.pinion_cutter_shift,p.rim_thickness});
        // Independent Green integral of the exact analytic cavity boundary.
        double half_area=profile.rf*profile.rf*std::atan2(profile.point(true,0).x,profile.point(true,0).y);
        double curve_length=0;
        constexpr unsigned count=4000;
        for(bool root:{true,false})for(unsigned i=0;i<=count;++i) {
            const double t=double(i)/count;const auto point=profile.point(root,t),tangent=profile.tangent(root,t);
            const double weight=(i==0||i==count)?1:(i%2?4:2);
            half_area+=weight*(point.y*tangent.x-point.x*tangent.y)/(3*count);
            curve_length+=weight*norm(tangent)/(3*count);
        }
        const auto tip=profile.point(false,1);
        half_area+=profile.ra*profile.ra*(pi/p.teeth-std::atan2(tip.x,tip.y));
        const double width=10;
        const double exact_volume=(pi*profile.outer_radius*profile.outer_radius-p.teeth*half_area)*width;
        const double error_bound=2*p.teeth*curve_length*profile.max_bound*width+.0001;
        near(result.volume,exact_volume,error_bound);
        Bnd_Box box;BRepBndLib::AddOptimal(shape,box,false,false);double x0,y0,z0,x1,y1,z1;box.Get(x0,y0,z0,x1,y1,z1);
        near(x1,profile.outer_radius,1e-6);near(x0,-profile.outer_radius,1e-6);
        near(z0,iteration==2?-10:-3,1e-6);near(z1,iteration==2?0:7,1e-6);
        const auto after=doc.serialized();
        if(iteration) {
            check(state.session.undo()&&state.session.document().serialized()==before,"Internal gear Undo changed its definition");
            check(state.session.redo()&&state.session.document().serialized()==after,"Internal gear Redo changed its definition");
        }
        const auto path=directory/("ring-"+std::to_string(iteration)+".prtz");doc.save(path,state.session.calculated_boundaries());
        auto reopened=document::PartDocument::load(path);
        const auto cold=workspace::calculate_part_with_resolved_references(engine,reopened);
        check(!cold.empty()&&cold.back().calculation_errors.empty(),"Internal gear cold regeneration failed");
        check(reopened.serialized().at("history")==after.at("history"),"Internal gear cold regeneration changed authored history");
        auto restored=cold.back().body_boundaries.at(body).back();engine.ensure_body_properties(restored);near(restored.volume,result.volume,1e-6);
        const auto unchanged_calls=kernel::body_calculation_count.load();
        check(!workspace::commit_mech_gear(live,engine,id,*state.session.document().find_container(gear.id))&&
            kernel::body_calculation_count.load()==unchanged_calls,"Unchanged internal gear recalculated");
        std::cout<<"internal,"<<iteration<<",volume="<<result.volume<<",analytic_error="<<result.volume-exact_volume
            <<",bound="<<error_bound<<",commit_save_cold_ms="<<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count()<<'\n'<<std::flush;
    }
}
void bevel_case(){
    auto part=document::PartDocument::create_default();const auto body=part.body_history.create_body("Bevel gear specimen");
    auto gear=workspace::create_mech_gear();gear.mech_gear.kind=Kind::Bevel;
    workspace::Workspace live;const auto id=part.document_id;live.add_part(part,{});kernel::OcctKernel engine;
    const auto directory=std::filesystem::path("build/verification/gears/bevel-native");std::filesystem::create_directories(directory);
    for(unsigned iteration=0;iteration<3;++iteration) {
        if(iteration)gear=*live.open_part(id)->session.document().find_container(gear.id);
        gear.mech_gear.teeth=iteration==1?12:20;gear.mech_gear.mating_teeth=iteration==1?48:40;
        if(iteration==2) {
            gear.placement.x=4;gear.placement.y=-8;gear.placement.z=11;
            gear.placement.rotation_x=gear.placement.absolute_rotation_x=gear.placement.rotation_offset_x=20;
            gear.placement.rotation_y=gear.placement.absolute_rotation_y=gear.placement.rotation_offset_y=-30;
            gear.placement.rotation_z=gear.placement.absolute_rotation_z=gear.placement.rotation_offset_z=40;
        }
        gear.feature.sides[0].operation=iteration==2?document::FeatureSideOperation::None:document::FeatureSideOperation::Extrusion;
        gear.feature.sides[0].length=7;
        gear.feature.sides[1].operation=document::FeatureSideOperation::Extrusion;gear.feature.sides[1].length=iteration==2?10:3;
        const auto calls=kernel::body_calculation_count.load();
        const auto draft=workspace::resolve_mech_gear_draft(gear,{});
        const auto preview=workspace::mech_gear_preview_edges(draft);
        check(!preview.empty()&&kernel::body_calculation_count.load()==calls,"Bevel preview calculated a solid");
        check(draft.blank.feature_kind==document::FeatureKind::Loft&&draft.cut.feature_kind==document::FeatureKind::Loft,
            "Bevel members are not ordinary Lofts");
        const auto before=live.open_part(id)->session.document().serialized();const auto start=std::chrono::steady_clock::now();
        check(workspace::commit_mech_gear(live,engine,id,gear),"Bevel gear did not commit");
        auto& state=*live.open_part(id);const auto& doc=state.session.document();doc.validate_mech_gears();
        check(doc.reference_errors.empty()&&state.session.calculated_boundaries().back().calculation_errors.empty(),"Bevel gear has unresolved material");
        auto result=state.session.calculated_boundaries().back().body_boundaries.at(body).back();
        const auto shape=kernel::read_calculated_body_shape(result);
        unsigned solids=0;for(TopExp_Explorer ex(shape,TopAbs_SOLID);ex.More();ex.Next())++solids;
        check(solids==1&&BRepCheck_Analyzer(shape).IsValid(),"Bevel gear is not one valid solid");engine.ensure_body_properties(result);
        const auto& p=gear.mech_gear;const BevelProfile profile(p,bevel_pitch_angle(p));
        double half_area=0,curve_length=0;
        // Independent integral of the exact crown-envelope boundary, followed
        // by the analytic homothetic frustum volume. No tessellated reference.
        constexpr unsigned count=4000;
        for(unsigned branch=0;branch<3;++branch) {
            const auto& curves=profile.curves[branch];const double a=curves.front().first,b=curves.back().last;
            for(unsigned i=0;i<=count;++i) {
                const double u=a+(b-a)*i/count;const auto point=profile.point(branch,u),tangent=profile.tangent(branch,u);
                const double weight=(i==0||i==count)?1:(i%2?4:2);
                half_area+=weight*(point.y*tangent.x-point.x*tangent.y)*(b-a)/(3*count);
                curve_length+=weight*norm(tangent)*std::abs(b-a)/(3*count);
            }
        }
        const auto tip=profile.point(2,profile.tip);const double ra=norm(tip);
        half_area+=ra*ra*(pi/p.teeth-std::atan2(tip.x,tip.y));
        const double low=1-(iteration==2?10:3)/profile.z,high=1+(iteration==2?0:7)/profile.z;
        const double exact_volume=p.teeth*half_area*profile.z*(high*high*high-low*low*low)/3;
        const double error_bound=2*p.teeth*curve_length*profile.max_bound*profile.z*(high*high*high-low*low*low)/3+.001;
        near(result.volume,exact_volume,error_bound);
        const auto frame=kernel::annotation_frame({gear.placement.x,gear.placement.y,gear.placement.z},
            {gear.placement.rotation_x,gear.placement.rotation_y,gear.placement.rotation_z});
        gp_Trsf unplace;unplace.SetValues(frame.axes[0].x,frame.axes[1].x,frame.axes[2].x,frame.origin.x,
            frame.axes[0].y,frame.axes[1].y,frame.axes[2].y,frame.origin.y,frame.axes[0].z,frame.axes[1].z,frame.axes[2].z,frame.origin.z);unplace.Invert();
        const auto local_shape=BRepBuilderAPI_Transform(shape,unplace,true).Shape();
        double ruling_error=0;unsigned ruling_samples=0;
        for(TopExp_Explorer face(local_shape,TopAbs_FACE);face.More();face.Next()) {
            BRepAdaptor_Surface surface(TopoDS::Face(face.Current()));
            if(surface.GetType()==GeomAbs_Plane&&std::abs(surface.Plane().Axis().Direction().Z())>1-1e-10)continue;
            for(double u:{.17,.43,.79})for(double v:{.19,.47,.81}) {
                gp_Pnt point;gp_Vec du,dv;
                surface.D1(surface.FirstUParameter()+(surface.LastUParameter()-surface.FirstUParameter())*u,
                    surface.FirstVParameter()+(surface.LastVParameter()-surface.FirstVParameter())*v,point,du,dv);
                const gp_Vec normal=du.Crossed(dv),ruling(gp_Pnt(0,0,-profile.z),point);
                check(normal.Magnitude()>1e-12,"Bevel Loft contains a singular interior normal");
                ruling_error=std::max(ruling_error,std::abs(normal.Dot(ruling))/(normal.Magnitude()*ruling.Magnitude()));++ruling_samples;
            }
        }
        check(ruling_samples>0&&ruling_error<1e-8,"Native bevel Loft deviates from its common-apex rulings");
        Bnd_Box box;BRepBndLib::AddOptimal(local_shape,box,false,false);double x0,y0,z0,x1,y1,z1;box.Get(x0,y0,z0,x1,y1,z1);
        near(z0,iteration==2?-10:-3,1e-6);near(z1,iteration==2?0:7,1e-6);
        const auto after=doc.serialized();
        if(iteration){check(state.session.undo()&&state.session.document().serialized()==before,"Bevel Undo changed its definition");
            check(state.session.redo()&&state.session.document().serialized()==after,"Bevel Redo changed its definition");}
        const auto path=directory/("bevel-"+std::to_string(iteration)+".prtz");doc.save(path,state.session.calculated_boundaries());
        auto reopened=document::PartDocument::load(path);const auto cold=workspace::calculate_part_with_resolved_references(engine,reopened);
        check(!cold.empty()&&cold.back().calculation_errors.empty(),"Bevel cold regeneration failed");
        check(reopened.serialized().at("history")==after.at("history"),"Bevel cold regeneration changed authored history");
        auto restored=cold.back().body_boundaries.at(body).back();engine.ensure_body_properties(restored);near(restored.volume,result.volume,1e-6);
        const auto unchanged_calls=kernel::body_calculation_count.load();
        check(!workspace::commit_mech_gear(live,engine,id,*state.session.document().find_container(gear.id))&&
            kernel::body_calculation_count.load()==unchanged_calls,"Unchanged bevel gear recalculated");
        std::cout<<"bevel,"<<iteration<<",volume="<<result.volume<<",analytic_error="<<result.volume-exact_volume
            <<",bound="<<error_bound<<",ruling_cosine_error="<<ruling_error<<",commit_save_cold_ms="<<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count()<<'\n'<<std::flush;
    }
}
void bevel_pitch_reference_matrix(){
    const auto distance=[](kernel::Vec3 a,kernel::Vec3 b){const auto d=kernel::dimension_sub(a,b);return std::sqrt(kernel::dimension_dot(d,d));};
    const auto calls=kernel::body_calculation_count.load();
    for(auto counts:{std::pair{12u,48u},std::pair{20u,40u},std::pair{30u,30u}})
    for(double shaft:{60.,90.,120.}) {
        auto first=workspace::create_mech_gear(),second=workspace::create_mech_gear();
        first.mech_gear.kind=second.mech_gear.kind=Kind::Bevel;
        first.mech_gear.teeth=counts.first;first.mech_gear.mating_teeth=counts.second;
        second.mech_gear.teeth=counts.second;second.mech_gear.mating_teeth=counts.first;
        first.mech_gear.shaft_angle_degrees=second.mech_gear.shaft_angle_degrees=shaft;
        double d1{},d2{};
        try{d1=bevel_pitch_angle(first.mech_gear);d2=bevel_pitch_angle(second.mech_gear);}
        catch(const std::invalid_argument&){continue;} // Obtuse individual cones are outside this command.
        near(d1+d2,shaft*pi/180,1e-12);
        const double R=first.mech_gear.module*counts.first/(2*std::sin(d1));
        near(R,second.mech_gear.module*counts.second/(2*std::sin(d2)),1e-10);
        const kernel::Vec3 apex{17,-11,6},contact{apex.x+R,apex.y,apex.z};
        kernel::ViewerReferenceGeometry refs;std::vector<document::ConstructionReference> bindings;
        for(unsigned member=0;member<2;++member) {
            auto& gear=member?second:first;const double d=member?d2:d1,sign=member?-1:1;
            auto& placement=gear.placement;
            const double axial=bevel_apex_distance(gear.mech_gear);
            placement.x=apex.x+axial*std::cos(d);placement.y=apex.y;placement.z=apex.z+sign*axial*std::sin(d);
            placement.rotation_x=member?90+d*180/pi:d*180/pi-90;placement.rotation_z=member?90:-90;
            const auto frame=kernel::annotation_frame({placement.x,placement.y,placement.z},{placement.rotation_x,0,placement.rotation_z});
            const auto recovered_apex=kernel::dimension_sub(frame.origin,kernel::dimension_scale(frame.axes[2],axial));
            near(distance(recovered_apex,apex),0,1e-10);
            auto mesh=document::gear_pitch_centerline(gear);check(mesh.edges.size()==1&&mesh.edges.front().exact_spline,"Bevel pitch circle lost its exact geometry");
            const auto p=kernel::bspline_value(*mesh.edges.front().exact_spline,.25);
            near(distance(p,contact),0,1e-10);
            near(*mesh.edges.front().measured_length,pi*gear.mech_gear.module*gear.mech_gear.teeth,1e-10);
            auto edge=mesh.original_references.edges.front();edge.reference.instance_path=member?"mate-occurrence":"first-occurrence";
            // Deliberately corrupt the display samples: a placement must use the
            // exact circle and retain its document/occurrence identity.
            for(auto& sample:edge.points)sample={999,999,999};
            refs.edges.push_back(edge);bindings.push_back({edge.reference.instance_path,gear.id,edge.reference.semantic_key});
            document::Placement dependent;dependent.x=contact.x;dependent.y=contact.y;dependent.z=contact.z;dependent.references={bindings.back()};
            check(document::resolve_placement(dependent,refs),"Container cannot attach to the bevel pitch circle");
            near(distance({dependent.x,dependent.y,dependent.z},contact),0,1e-8);
            const auto persisted=nlohmann::json(dependent).get<document::Placement>();
            check(persisted.references==dependent.references,"Bevel pitch reference changed after persistence");
            gear.mech_gear.module*=1.1;
            auto changed=document::gear_pitch_centerline(gear).original_references.edges.front();
            changed.reference.instance_path=edge.reference.instance_path;refs.edges.back()=changed;
            auto edited=persisted;check(document::resolve_placement(edited,refs),"Pitch attachment did not follow the changed module");
            near(distance({edited.x,edited.y,edited.z},frame.origin),gear.mech_gear.module*gear.mech_gear.teeth/2,1e-8);
            near(kernel::dimension_dot(kernel::dimension_sub({edited.x,edited.y,edited.z},frame.origin),frame.axes[2]),0,1e-8);
            check(edited.references==persisted.references,"Changing the module rebound the pitch attachment");
            refs.edges.back()=edge;gear.mech_gear.module/=1.1;
        }
        document::Placement intersection;intersection.x=contact.x;intersection.y=contact.y;intersection.z=contact.z;intersection.references=bindings;
        check(document::resolve_placement(intersection,refs),"Mating bevel reference circles do not resolve their common pitch point");
        near(distance({intersection.x,intersection.y,intersection.z},contact),0,1e-7);
    }
    check(kernel::body_calculation_count.load()==calls,"Bevel pitch-reference attachment calculated material");
    std::cout<<"PASS bevel common apex, shaft angles, exact reference-section circles, shared contact, occurrence-bound placement and persistence.\n";
}
void tooth_point_matrix(){
    kernel::OcctKernel engine;
    for(unsigned family=0;family<6;++family){
        if(const auto* selected=std::getenv("ZIMA_TOOTH_POINT_FAMILY");selected&&family!=std::strtoul(selected,nullptr,10))continue;
        std::cout<<"Tooth Point family="<<family<<", source calculation\n"<<std::flush;
        auto part=document::PartDocument::create_default();const auto body=part.body_history.create_body("Tooth attachment");
        auto gear=workspace::create_mech_gear();gear.feature.sides[0].length=6;
        if(family==1)gear.mech_gear.helix_degrees=25;
        if(family==2){gear.mech_gear.kind=Kind::Internal;gear.mech_gear.teeth=60;}
        if(family==3)gear.mech_gear.kind=Kind::Bevel;
        if(family>=4){
            gear.mech_gear.kind=family==4?Kind::Worm:Kind::WormWheel;
            gear.mech_gear.cutter_radius=.25;
            if(family==5)gear.mech_gear.teeth=40;
            gear.feature.sides[0].length=family==4?6:4;
            gear.feature.sides[1].operation=document::FeatureSideOperation::Extrusion;
            gear.feature.sides[1].length=gear.feature.sides[0].length;
        }
        part=workspace::prepare_mech_gear(part,gear,{});
        auto calculated=workspace::calculate_part_with_resolved_references(engine,part);
        const auto& g=calculated.back().body_boundaries.at(body).back().mesh.original_references;
        const auto flank_face=[](const auto& reference){return reference.semantic_key.find("right-flank")!=std::string::npos&&
            (reference.semantic_key.find("generated:")!=std::string::npos||reference.semantic_key.find("loft:skin:")!=std::string::npos);};
        struct Attachment {std::string id;document::ConstructionReference ref;bool face{};};
        std::vector<Attachment> attachments;
        for(bool copied:{false,true})for(bool face:{false,true}){
            if(family==4&&copied)continue; // A worm has one authored screw solid.
            const auto owner=gear.id+(family==4?":blank":copied?":pattern":":cut");
            document::ConstructionReference reference;kernel::Vec3 seed{};bool found=false;
            // Use an actual boundary of the flank offered by the shared picker.
            // Periodic surface seams are persisted but never displayed/picked;
            // a key mentioning a flank only at its endpoint is not a flank edge.
            if(!face)for(const auto& edge:g.edges)if(edge.reference.owner_id==owner&&edge.exact_spline&&!edge.parameter_seam&&
                    std::ranges::any_of(edge.edge_treatment_side_references,flank_face)){
                reference={edge.reference.instance_path,edge.reference.owner_id,edge.reference.semantic_key};
                seed=kernel::bspline_value(*edge.exact_spline,.43);found=true;break;
            }
            if(face)for(const auto& surface:g.triangle_references)if(surface.owner_id==owner&&surface.exact_surface&&flank_face(surface)){
                const auto& s=*surface.exact_surface;
                for(double u:{.23,.47,.71})for(double v:{.31,.53,.73})if(!found){
                    const double a=s.u_min+(s.u_max-s.u_min)*u,b=s.v_min+(s.v_max-s.v_min)*v;
                    if(kernel::exact_surface_domain_contains(s,a,b))if(auto point=kernel::exact_surface_point(s,a,b)){
                        reference={surface.instance_path,surface.owner_id,surface.semantic_key};seed=*point;found=true;
                    }
                }
                if(found)break;
            }
            check(found,("Native tooth has no exact flank attachment: family="+std::to_string(family)+", copied="+std::to_string(copied)+", face="+std::to_string(face)).c_str());
            auto sketch=sketcher::Sketch::create_default();auto point=document::PartDocument::create_feature_container(sketch.id);
            point.feature.type=document::FeatureType::Point;sketch.owner_container_id=point.id;
            point.placement.x=seed.x;point.placement.y=seed.y;point.placement.z=seed.z;point.placement.references={reference};
            attachments.push_back({point.id,reference,face});part.sketches.push_back(sketch);part.history.push_back(point);
            part.insert_history_entry(document::PartHistoryKind::Feature,point.id);
        }
        std::cout<<"Tooth Point family="<<family<<", attachment calculation\n"<<std::flush;
        calculated=workspace::calculate_part_with_resolved_references(engine,part,&calculated);
        check(calculated.back().calculation_errors.empty(),"Tooth point creation failed");document::DocumentSession session(part,calculated);
        const auto verify=[&](const auto& doc,const auto& cache){
            const auto& geometry=cache.back().body_boundaries.at(body).back().mesh.original_references;
            for(const auto& attachment:attachments){const auto& p=doc.find_container(attachment.id)->placement;
                if(!p.reference_valid||p.references!=std::vector{attachment.ref}){
                    std::cerr<<"Tooth attachment family="<<family<<", module="<<doc.find_container(gear.id)->mech_gear.module<<", face="<<attachment.face
                        <<", valid="<<p.reference_valid<<", owner="<<attachment.ref.owner_id<<", key="<<attachment.ref.semantic_key
                        <<", point="<<p.x<<','<<p.y<<','<<p.z<<'\n';
                    if(doc.reference_errors.contains(attachment.id))std::cerr<<doc.reference_errors.at(attachment.id)<<'\n';
                    throw std::runtime_error("Tooth attachment changed identity or lost its source");
                }
                const kernel::Vec3 position{p.x,p.y,p.z};
                if(attachment.face){const auto projected=document::placement_exact::project(attachment.ref,geometry,position);
                    check(projected.has_value(),"Tooth surface contact is missing");near(document::placement_exact::square(document::placement_exact::sub(projected->point,position)),0,1e-12);
                }else{const auto edge=std::ranges::find_if(geometry.edges,[&](const auto& e){return e.reference.owner_id==attachment.ref.owner_id&&e.reference.semantic_key==attachment.ref.semantic_key&&e.reference.instance_path==attachment.ref.instance_path;});
                    check(edge!=geometry.edges.end()&&edge->exact_spline,"Tooth edge identity is missing");near(kernel::project_bspline(*edge->exact_spline,position).squared_distance,0,1e-12);}
            }
        };
        verify(session.document(),session.calculated_boundaries());
        for(double module:{2.2,1.9,2.1}){
            std::cout<<"Tooth Point family="<<family<<", module="<<module<<'\n'<<std::flush;
            auto next=session.document();next.find_container(gear.id)->mech_gear.module=module;
            const auto previous=session.calculated_boundaries();auto current=workspace::calculate_part_with_resolved_references(engine,next,&previous);
            check(current.back().calculation_errors.empty(),"Tooth attachment regeneration failed");verify(next,current);
            session.commit(next,current);check(session.undo()&&session.redo(),"Tooth attachment edit has no Undo/Redo");verify(session.document(),session.calculated_boundaries());
            std::vector<kernel::BodyResult> reopened;auto loaded=document::PartDocument::from_serialized(next.serialized(current),&reopened);
            verify(loaded,reopened);session=document::DocumentSession(std::move(loaded),std::move(reopened));
        }
        auto cold=session.document();auto fresh=workspace::calculate_part_with_resolved_references(engine,cold);verify(cold,fresh);
        std::cout<<"PASS tooth Point family="<<family<<", original and patterned flank edges/faces, repeated modules, exact contact, Undo/Redo, native reopen and cold regeneration.\n"<<std::flush;
    }
}
void bevel_solid_pair(){
    kernel::OcctKernel engine;
    const auto make=[&](unsigned teeth,unsigned mate) {
        auto part=document::PartDocument::create_default();const auto body=part.body_history.create_body("Bevel pair member");
        auto gear=workspace::create_mech_gear();gear.mech_gear.kind=Kind::Bevel;gear.mech_gear.teeth=teeth;gear.mech_gear.mating_teeth=mate;
        gear.feature.sides[0].operation=document::FeatureSideOperation::None;
        gear.feature.sides[1].operation=document::FeatureSideOperation::Extrusion;
        gear.feature.sides[1].length=10*std::cos(bevel_pitch_angle(gear.mech_gear));
        workspace::Workspace live;const auto id=part.document_id;live.add_part(part,{});
        check(workspace::commit_mech_gear(live,engine,id,gear),"Bevel pair member did not commit");
        const auto shape=kernel::read_calculated_body_shape(live.open_part(id)->session.calculated_boundaries().back().body_boundaries.at(body).back());
        check(BRepCheck_Analyzer(shape).IsValid(),"Bevel pair member is invalid");
        return std::pair{gear.mech_gear,shape};
    };
    const auto start=std::chrono::steady_clock::now();const auto first=make(20,40),second=make(40,20);
    const auto placed=[&](const auto& member,double angle,bool reverse) {
        const double delta=bevel_pitch_angle(member.first),sign=reverse?-1:1;
        const auto sections=document::gear_sections("pair-blank","pair-cut",member.first);
        gp_Trsf shift;shift.SetTranslation(gp_Vec(0,0,bevel_apex_distance(member.first)));
        gp_Trsf spin;spin.SetRotation(gp_Ax1({},gp_Dir(0,0,1)),angle-sections.phase_degrees*pi/180);
        gp_Trsf orient;orient.SetValues(0,std::sin(delta),std::cos(delta),0,-sign,0,0,0,0,-sign*std::cos(delta),sign*std::sin(delta),0);
        return BRepBuilderAPI_Transform(member.second,orient*spin*shift,true).Shape();
    };
    double overlap=0,separation=0;
    for(unsigned phase=0;phase<=8;++phase) {
        const double angle=2*pi/20*phase/8;
        const auto a=placed(first,angle,false),b=placed(second,pi/40-angle*.5,true);
        BRepAlgoAPI_Common common(a,b);check(common.IsDone(),"Native bevel pair intersection failed");
        GProp_GProps volume;BRepGProp::VolumeProperties(common.Shape(),volume);
        BRepExtrema_DistShapeShape contact(a,b);check(contact.IsDone(),"Native bevel pair contact failed");
        overlap=std::max(overlap,std::abs(volume.Mass()));separation=std::max(separation,contact.Value());
        check(std::abs(volume.Mass())<.001&&contact.Value()<.001,"Native bevel pair lost contact or interferes");
        std::cout<<"bevel-pair,phase="<<phase<<",overlap="<<volume.Mass()<<",separation="<<contact.Value()<<'\n'<<std::flush;
    }
    BRepAlgoAPI_Common wrong(placed(first,0,false),placed(second,1.3*pi/40,true));check(wrong.IsDone(),"Bevel negative control failed");
    GProp_GProps collision;BRepGProp::VolumeProperties(wrong.Shape(),collision);check(collision.Mass()>.01,"Bevel incorrect phase was not detected");
    std::cout<<"PASS native bevel pair 20/40: max_overlap="<<overlap<<",max_separation="<<separation<<",wrong_phase_overlap="<<collision.Mass()
        <<",total_ms="<<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count()<<'\n';
}
void rack_solid_pair(){
    kernel::OcctKernel engine;
    const auto make=[&](Parameters p) {
        auto part=document::PartDocument::create_default();const auto body=part.body_history.create_body("Rack pair member");
        auto gear=workspace::create_mech_gear();gear.mech_gear=p;gear.feature.sides[0].length=2;
        const auto phase=workspace::resolve_mech_gear_draft(gear,{}).sections.phase_degrees*pi/180;
        part=workspace::prepare_mech_gear(part,gear,{});const auto calculated=workspace::calculate_part_with_resolved_references(engine,part);
        check(!calculated.empty()&&calculated.back().calculation_errors.empty(),"Rack pair member failed calculation");
        return std::pair{kernel::read_calculated_body_shape(calculated.back().body_boundaries.at(body).back()),phase};
    };
    Parameters rack;rack.kind=Kind::Rack;rack.teeth=8;rack.cutter_radius=.2;rack.thickness_reduction=.04;
    Parameters pinion;pinion.teeth=20;pinion.tip_shortening=.1;pinion.cutter_radius=.3;pinion.thickness_reduction=.04;
    const auto start=std::chrono::steady_clock::now();
    const auto [rack_shape,unused]=make(rack);const auto [pinion_shape,phase]=make(pinion);
    const double radius=pinion.module*pinion.teeth/2;double maximum=0;
    for(unsigned step=0;step<=16;++step) {
        const double angle=2*pi*step/(16*pinion.teeth);
        gp_Trsf rotation;rotation.SetRotation(gp_Ax1(gp_Pnt(0,0,0),gp_Dir(0,0,1)),-pi-phase-pi/pinion.teeth+angle);
        rotation.SetTranslationPart(gp_Vec(0,radius,0));
        gp_Trsf translation;translation.SetTranslation(gp_Vec(radius*angle,0,0));
        BRepAlgoAPI_Common common(BRepBuilderAPI_Transform(rack_shape,translation,true).Shape(),
            BRepBuilderAPI_Transform(pinion_shape,rotation,true).Shape());common.Build();
        check(common.IsDone()&&!common.HasErrors(),"Rack pair intersection failed");
        GProp_GProps mass;BRepGProp::VolumeProperties(common.Shape(),mass);maximum=std::max(maximum,std::abs(mass.Mass()));
        check(std::abs(mass.Mass())<1e-6,"Rack/pinion pair has material interference");
    }
    gp_Trsf wrong;wrong.SetRotation(gp_Ax1(gp_Pnt(0,0,0),gp_Dir(0,0,1)),-pi-phase-pi/pinion.teeth);
    wrong.SetTranslationPart(gp_Vec(0,radius-.5,0));
    BRepAlgoAPI_Common common(rack_shape,BRepBuilderAPI_Transform(pinion_shape,wrong,true).Shape());common.Build();
    check(common.IsDone()&&!common.HasErrors(),"Rack distance negative control failed calculation");
    GProp_GProps mass;BRepGProp::VolumeProperties(common.Shape(),mass);
    check(std::abs(mass.Mass())>1e-4,"Rack oracle did not detect incorrect pinion distance");
    std::cout<<"rack-pair,phases=17,maximum_overlap="<<maximum<<",construction_and_intersections_ms="
        <<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count()<<std::endl;
}
void herringbone_solid_pair(){
    kernel::OcctKernel engine;
    const auto make=[&](unsigned teeth,double beta){
        auto part=document::PartDocument::create_default();const auto body=part.body_history.create_body("Centered herringbone");
        auto gear=workspace::create_mech_gear();gear.mech_gear.kind=Kind::Herringbone;
        gear.mech_gear.teeth=teeth;gear.mech_gear.helix_degrees=beta;document::assign_gear_parameter(gear,"gear_width",20);
        const auto phase=workspace::resolve_mech_gear_draft(gear,{}).sections.phase_degrees*pi/180;
        part=workspace::prepare_mech_gear(part,gear,{});const auto calculated=workspace::calculate_part_with_resolved_references(engine,part);
        check(!calculated.empty()&&calculated.back().calculation_errors.empty(),"Centered herringbone pair calculation failed");
        return std::pair{kernel::read_calculated_body_shape(calculated.back().body_boundaries.at(body).back()),phase};
    };
    const auto start=std::chrono::steady_clock::now();const auto [first,phase1]=make(20,25);const auto [second,phase2]=make(40,-25);
    const double center=60/std::cos(25*pi/180);
    const auto overlap=[&](double angle,double wrong_phase){
        gp_Trsf a,b;a.SetRotation(gp_Ax1(gp_Pnt(0,0,0),gp_Dir(0,0,1)),-pi/2-phase1+angle);
        b.SetRotation(gp_Ax1(gp_Pnt(0,0,0),gp_Dir(0,0,1)),pi/2-phase2-pi/40-angle/2+wrong_phase);
        b.SetTranslationPart(gp_Vec(center,0,0));
        NCollection_List<TopoDS_Shape> objects,tools;objects.Append(BRepBuilderAPI_Transform(first,a,true).Shape());tools.Append(BRepBuilderAPI_Transform(second,b,true).Shape());
        BRepAlgoAPI_Common common;common.SetArguments(objects);common.SetTools(tools);common.SetNonDestructive(true);common.SetFuzzyValue(1e-7);common.SetRunParallel(true);common.Build();
        check(common.IsDone()&&!common.HasErrors(),"Centered herringbone pair intersection failed");
        GProp_GProps mass;BRepGProp::VolumeProperties(common.Shape(),mass);return std::abs(mass.Mass());
    };
    double maximum=0;for(unsigned sample=0;sample<=16;++sample){
        const double volume=overlap(2*pi*sample/(16*20),0);maximum=std::max(maximum,volume);
        check(volume<1e-6,"Herringbone pair interferes with common XY midplanes");
    }
    const double wrong=overlap(0,.05);check(wrong>.01,"Herringbone wrong-phase control did not detect interference");
    std::cout<<"PASS herringbone pair 20/40, common XY midplanes, 17 phases, maximum_overlap="<<maximum<<" wrong_phase="<<wrong
        <<" complete_ms="<<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count()<<std::endl;
}
void internal_solid_pair(double beta=0){
    kernel::OcctKernel engine;
    const auto make=[&](Parameters p) {
        auto part=document::PartDocument::create_default();const auto body=part.body_history.create_body("Pair member");
        auto gear=workspace::create_mech_gear();gear.mech_gear=p;gear.feature.sides[0].length=2;
        const auto phase=workspace::resolve_mech_gear_draft(gear,{}).sections.phase_degrees*pi/180;
        part=workspace::prepare_mech_gear(part,gear,{});
        const auto calculated=workspace::calculate_part_with_resolved_references(engine,part);
        check(!calculated.empty()&&calculated.back().calculation_errors.empty(),"Internal pair member failed calculation");
        const auto shape=kernel::read_calculated_body_shape(calculated.back().body_boundaries.at(body).back());
        check(BRepCheck_Analyzer(shape).IsValid(),"Internal pair member is invalid");
        return std::pair{shape,phase};
    };
    Parameters ring;ring.kind=Kind::Internal;ring.teeth=60;ring.tip_shortening=.1;
    Parameters pinion;pinion.teeth=30;pinion.cutter_radius=.25;pinion.thickness_reduction=.04;
    if(beta!=0){ring.kind=Kind::InternalHelical;ring.helix_degrees=beta;pinion.helix_degrees=beta;}
    const auto start=std::chrono::steady_clock::now();
    const auto [ring_shape,ring_phase]=make(ring);const auto [pinion_shape,pinion_phase]=make(pinion);
    gp_Trsf ring_transform;ring_transform.SetRotation(gp_Ax1(gp_Pnt(0,0,0),gp_Dir(0,0,1)),-pi/2-ring_phase);
    const auto fixed=BRepBuilderAPI_Transform(ring_shape,ring_transform,true).Shape();
    double overlap_max=0;
    for(unsigned step=0;step<=16;++step) {
        const double angle=2*pi*step/(16*ring.teeth),distance=ring.module*(ring.teeth-pinion.teeth)/(2*std::cos(beta*pi/180));
        gp_Trsf motion;motion.SetRotation(gp_Ax1(gp_Pnt(0,0,0),gp_Dir(0,0,1)),
            -pi/2-pinion_phase-pi/pinion.teeth+angle*(double(ring.teeth)/pinion.teeth-1));
        motion.SetTranslationPart(gp_Vec(distance*std::cos(angle),-distance*std::sin(angle),0));
        const auto moving=BRepBuilderAPI_Transform(pinion_shape,motion,true).Shape();
        BRepAlgoAPI_Common common(fixed,moving);common.Build();check(common.IsDone(),"Internal pair intersection failed");
        GProp_GProps mass;BRepGProp::VolumeProperties(common.Shape(),mass);overlap_max=std::max(overlap_max,std::abs(mass.Mass()));
        check(std::abs(mass.Mass())<1e-6,"Complete internal gear pair has material interference");
    }
    if(beta!=0) {
        auto wrong=pinion;wrong.helix_degrees=-beta;
        const auto [wrong_shape,wrong_phase]=make(wrong);
        gp_Trsf motion;motion.SetRotation(gp_Ax1(gp_Pnt(0,0,0),gp_Dir(0,0,1)),-pi/2-wrong_phase-pi/wrong.teeth);
        motion.SetTranslationPart(gp_Vec(ring.module*(ring.teeth-wrong.teeth)/(2*std::cos(beta*pi/180)),0,0));
        BRepAlgoAPI_Common common(fixed,BRepBuilderAPI_Transform(wrong_shape,motion,true).Shape());common.Build();
        check(common.IsDone()&&!common.HasErrors(),"Wrong-hand negative control did not calculate");
        GProp_GProps mass;BRepGProp::VolumeProperties(common.Shape(),mass);
        check(std::abs(mass.Mass())>1e-4,"Internal pair oracle did not detect the wrong pinion hand");
    }
    std::cout<<"internal-pair,30/60,beta="<<beta<<",phases=17,backlash=0.04,maximum_overlap="<<overlap_max
        <<",construction_and_intersections_ms="<<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count()<<'\n'<<std::flush;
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
void previous_gear_format_case(const std::filesystem::path& path) {
    const auto bytes=[&]{std::ifstream input(path,std::ios::binary);check(bool(input),"Previous gear fixture missing");return std::string((std::istreambuf_iterator<char>(input)),{});};
    const auto original=bytes();
    check(original.find("format_version=59")!=std::string::npos||original.find("format_version=60")!=std::string::npos,
        "Previous gear oracle is outside the published v9 format range");
    const auto calls=kernel::body_calculation_count.load();std::vector<kernel::BodyResult> cached;
    auto doc=document::PartDocument::load(path,&cached);
    check(kernel::body_calculation_count.load()==calls&&bytes()==original,"Gear read-time conversion calculated geometry or overwrote its source");
    check(!cached.empty()&&cached.back().calculation_errors.empty(),"Old gear conversion lost its calculated native cache");
    bool gear=false;for(const auto& item:doc.history)if(item.feature_kind==document::FeatureKind::MechGear) {
        gear=true;check(document::serialize_mech_gear(item.mech_gear).at("version")==4,"Gear v3 did not convert explicitly");
        check(item.mech_gear.kind!=Kind::Herringbone,"Old gear converted into a herringbone");
    }
    check(gear,"Previous oracle contains no gear");
    const auto before=doc.serialized();kernel::OcctKernel engine;
    auto cold=workspace::calculate_part_with_resolved_references(engine,doc);
    check(!cold.empty()&&cold.back().calculation_errors.empty(),"Converted old gear failed regeneration");
    check(doc.serialized()==before,"Converted gear regeneration altered authored definitions");
    const auto identities=[](const auto& mesh){std::set<std::tuple<std::string,std::string,std::string>> keys;
        for(const auto& ref:mesh.triangle_references)keys.insert({ref.owner_id,ref.semantic_key,ref.instance_path});
        for(const auto& edge:mesh.edges)keys.insert({edge.reference.owner_id,edge.reference.semantic_key,edge.reference.instance_path});return keys;};
    for(const auto& [body,old_boundaries]:cached.back().body_boundaries) {
        check(!old_boundaries.empty()&&cold.back().body_boundaries.contains(body),"Converted gear lost a Body");
        auto prior=old_boundaries.back(),now=cold.back().body_boundaries.at(body).back();
        engine.ensure_body_properties(prior);engine.ensure_body_properties(now);near(prior.volume,now.volume,1e-6);
        check(identities(prior.mesh)==identities(now.mesh),"Old gear references changed after regeneration");
    }
    const auto output=path.parent_path()/(path.stem().string()+"-converted.prtz");doc.save(output,cold);
    check(document::PartDocument::load(output).serialized()==before&&bytes()==original,"Gear conversion Save changed its source or lost definitions");
    std::cout<<"PASS v9-range gear conversion, retained cached geometry, stable references, explicit Save and cold regeneration.\n";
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
    if(argc>1&&std::string(argv[1])=="--sprocket"){sprocket_case();return 0;}
    if(argc>1&&std::string(argv[1])=="--herringbone-groove"){herringbone_groove_native();return 0;}
    if(argc>1&&std::string(argv[1])=="--herringbone-pair"){herringbone_solid_pair();return 0;}
    if(argc>1&&std::string(argv[1])=="--face-milled-pairs"){face_milled_pairs();return 0;}
    if(argc>1&&std::string(argv[1])=="--face-milled-drafts"){face_milled_drafts();return 0;}
    if(argc>1&&std::string(argv[1])=="--face-milled-bevel"){face_milled_native(true);return 0;}
    if(argc>1&&std::string(argv[1])=="--face-milled-hypoid"){face_milled_native(false);return 0;}
    if(argc>1&&std::string(argv[1])=="--rack-pair"){rack_solid_pair();return 0;}
    if(argc>1&&std::string(argv[1])=="--rack"){
        for(unsigned teeth:{2u,9u,20u})for(double radius:{0.,.3})rack_case(teeth,radius,teeth==9);
        std::cout<<"PASS rack native lines/arcs, independent volume, placements, pitch datum, save/reopen and stable references.\n";return 0;
    }
    if(argc>1&&std::string(argv[1])=="--internal-helical-pair"){
        internal_solid_pair(25);internal_solid_pair(-25);return 0;
    }
    if(argc>1&&std::string(argv[1])=="--internal-helical"){
        for(double beta:{25.,-25.}){internal_helical_case(beta,7,3,false);internal_helical_case(beta,0,10,true);}
        std::cout<<"PASS internal helical cutter envelope, independent volume, both hands, placements and native persistence.\n";return 0;
    }
    if(argc>2&&std::string(argv[1])=="--previous-format"){previous_gear_format_case(argv[2]);return 0;}
    if(argc>1&&std::string(argv[1])=="--herringbone-drafts"){cnc_herringbone_drafts();return 0;}
    if(argc>1&&std::string(argv[1])=="--herringbone"){
        cnc_herringbone_drafts();cnc_herringbone_native();return 0;
    }
    if(argc>1&&std::string(argv[1])=="--rotation-axis"){rotation_axis_matrix();return 0;}
    if(argc>1&&std::string(argv[1])=="--tooth-point"){tooth_point_matrix();return 0;}
    if(argc>1&&std::string(argv[1])=="--bevel-pitch"){bevel_pitch_reference_matrix();return 0;}
    if(argc>1&&std::string(argv[1])=="--bevel-pair"){bevel_solid_pair();return 0;}
    if(argc>1&&std::string(argv[1])=="--bevel"){bevel_case();return 0;}
    if(argc>1&&std::string(argv[1])=="--internal"){internal_case();return 0;}
    if(argc>1&&std::string(argv[1])=="--internal-pair"){internal_solid_pair();return 0;}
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
