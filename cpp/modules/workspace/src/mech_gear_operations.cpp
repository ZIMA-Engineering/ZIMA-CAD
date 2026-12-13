#include <zima/workspace/mech_gear_operations.hpp>
#include <zima/document/sprocket_geometry.hpp>
#include <zima/workspace/model_calculation.hpp>
#include <zima/workspace/modeling_confirmation.hpp>
#include <zima/workspace/operation_input.hpp>
#include <zima/workspace/history_deletion.hpp>
#include <zima/workspace/history_policy.hpp>
#include <zima/workspace/part_transactions.hpp>
#include <zima/workspace/sheet_profile_operations.hpp>
#include <zima/document/placement_orientation.hpp>
#include <zima/kernel/worm_gear_geometry.hpp>
#include <zima/kernel/face_milled_gear_domain.hpp>
#include <zima/document/face_milled_gear_parameters.hpp>
#include <zima/document/cnc_herringbone_parameters.hpp>
#include <zima/kernel/cnc_herringbone_geometry.hpp>
#include <zima/document/boundary_surface.hpp>
#include <zima/document/bevel_gear_geometry.hpp>
#include <zima/document/loft.hpp>
#include <zima/kernel/dimension_layout.hpp>
#include <zima/kernel/pattern_geometry.hpp>
#include <algorithm>
#include <cmath>
#include <numbers>

namespace zima::workspace {
namespace {
void check(bool value,const char* message){if(!value)throw std::invalid_argument(message);}
kernel::ViewerReferenceGeometry with_datums(const document::PartDocument& doc,const std::string& id,
        kernel::ViewerReferenceGeometry refs,bool local=true){
    auto datums=doc.origin_viewer_mesh().original_references;
    document::history_reference_detail::append(datums,doc.history_origin_reference_geometry_before(id));
    document::history_reference_detail::append(datums,doc.construction_viewer_mesh().original_references);
    if(local)datums=doc.construction_reference_geometry_for(id,std::move(datums));
    document::history_reference_detail::append(refs,datums);
    return local?refs:doc.construction_reference_geometry_for(id,std::move(refs));
}
void validate_sources(const document::PartDocument& doc,const document::HistoryContainer& parent){
    HistoryDependencyCollector construction_owners;
    for(const auto& object:doc.constructions)construction_owners.register_construction(object,object.id);
    auto origins=doc.origin_viewer_mesh().original_references;
    document::history_reference_detail::append(origins,doc.body_origin_reference_geometry());
    document::history_reference_detail::append(origins,doc.history_origin_reference_geometry_before(parent.id));
    for(const auto& ref:parent.placement.references){
        if(ref.owner_id.empty())continue;
        const auto same=[&](const auto& r){return r.owner_id==ref.owner_id&&r.semantic_key==ref.semantic_key&&r.instance_path==ref.instance_path;};
        const bool datum=std::ranges::any_of(origins.triangle_references,same)||
            std::ranges::any_of(origins.axes,[&](const auto& a){return same(a.reference);})||
            std::ranges::any_of(origins.points,[&](const auto& a){return same(a.reference);});
        const auto alias=construction_owners.owners.find(ref.owner_id);
        const auto& owner=alias==construction_owners.owners.end()?ref.owner_id:alias->second;
        check(ref.instance_path.empty()&&(datum||document::boundary_surface_owner_allowed(doc,parent.id,owner)),
            "Gear references must precede the gear in the active Body");
    }
}
}
document::HistoryContainer create_mech_gear(){
    auto parent=document::PartDocument::create_feature_container("pending-gear-blank");
    parent.feature_kind=document::FeatureKind::MechGear;parent.name="Cylindrical gear";
    parent.feature.rotation_axis_visible=false;parent.feature.sides[0].length=10;
    return parent;
}
MechGearDraft resolve_mech_gear_draft(document::HistoryContainer parent,const kernel::ViewerReferenceGeometry& refs,
        document::HistoryContainer blank,document::HistoryContainer cut,document::HistoryContainer pattern){
    check(parent.feature_kind==document::FeatureKind::MechGear,"Invalid involute gear definition");
    check(std::ranges::any_of(parent.feature.sides,[](const auto& side){
        return side.operation==document::FeatureSideOperation::Extrusion&&side.length>0;
    }),"Gear width must be positive on at least one side");
    document::orient_mech_gear_axis_reference(parent);
    auto placement=parent.placement;
    check(document::resolve_placement(placement,refs),"Gear placement references are unavailable");
    parent.placement=placement;
    const auto frame=kernel::annotation_frame({},{placement.rotation_x,placement.rotation_y,placement.rotation_z});
    const kernel::Vec3 origin{placement.x,placement.y,placement.z};
    const auto identify=[&](document::HistoryContainer& child,const char* role){
        if(child.id.empty()){
            child=document::PartDocument::create_feature_container("pending-gear-section");
            child.id=parent.id+":"+role;child.feature_id=child.id+":feature";child.feature_parent_id=child.id;
            child.container_origin=document::create_container_origin(child.id);
        }
        child.mech_gear_binding={parent.id,role};child.suppressed=parent.suppressed;
        child.placement={};child.placement.x=origin.x;child.placement.y=origin.y;child.placement.z=origin.z;
        auto& p=child.placement;
        p.rotation_x=p.absolute_rotation_x=p.rotation_offset_x=placement.rotation_x;
        p.rotation_y=p.absolute_rotation_y=p.rotation_offset_y=placement.rotation_y;
        p.rotation_z=p.absolute_rotation_z=p.rotation_offset_z=placement.rotation_z;
        // Generated members have absolute frames. Use the same canonical frame
        // composition as ordinary regeneration before publishing their drafts;
        // copying the parent's Euler result verbatim can otherwise oscillate by
        // one floating-point bit in the Pattern's independently resolved frame.
        check(document::resolve_placement(p,{}),"Gear placement references are unavailable");
    };
    identify(blank,"blank");identify(cut,"cut");identify(pattern,"pattern");
    const bool bevel=parent.mech_gear.kind==document::gear_geometry::Kind::Bevel;
    const auto width=[&](unsigned side){return parent.feature.sides[side].operation==document::FeatureSideOperation::None?0.:parent.feature.sides[side].length;};
    check(parent.mech_gear.kind!=document::gear_geometry::Kind::Herringbone||width(0)==width(1),
        "Herringbone gear width must be symmetric about XY");
    if(parent.mech_gear.kind==document::gear_geometry::Kind::Sprocket)
        check(width(0)==width(1)&&2*width(0)<document::sprocket::chain(parent.mech_gear.chain_size).inner,
              "Sprocket width must be symmetric and less than the inner chain width.");
    const double apex=bevel?document::gear_geometry::bevel_apex_distance(parent.mech_gear):1;
    check(!bevel||width(1)<apex-1e-6,"Bevel gear width reaches the pitch apex");
    const bool wheel=parent.mech_gear.kind==document::gear_geometry::Kind::WormWheel;
    const bool face_milled=document::gear_geometry::is_face_milled(parent.mech_gear.kind);
    auto sections=document::gear_sections(blank.id,cut.id,parent.mech_gear,bevel?1+width(0)/apex:1,-width(1),width(0));
    for(auto* section:{&sections.blank,&sections.tool}){
        section->resolved_origin=origin;section->resolved_x_axis=frame.axes[0];
        section->resolved_y_axis=frame.axes[1];section->resolved_normal=frame.axes[2];
    }
    parent.feature.sketch_id=sections.blank.id;
    blank.feature_kind=cut.feature_kind=document::FeatureKind::Feature;
    blank.feature=cut.feature=parent.feature;
    blank.feature.sketch_id=sections.blank.id;cut.feature.sketch_id=sections.tool.id;
    blank.combine_mode=document::CombineMode::Add;cut.combine_mode=document::CombineMode::Subtract;
    if(wheel||face_milled||(parent.mech_gear.kind==document::gear_geometry::Kind::Herringbone&&parent.mech_gear.herringbone_groove)) {
        sections.blank.resolved_y_axis=kernel::dimension_scale(frame.axes[2],-1);
        sections.blank.resolved_normal=frame.axes[1];
        blank.feature.sides[0].operation=document::FeatureSideOperation::Revolution;
        blank.feature.sides[0].rotation_extent=document::FeatureRotationExtent::Full;
        blank.feature.sides[1].operation=document::FeatureSideOperation::None;
        blank.feature.axis_segment_id=sections.blank.id+":axis";
    }
    if(parent.mech_gear.kind==document::gear_geometry::Kind::Worm||parent.mech_gear.kind==document::gear_geometry::Kind::Rack||
            parent.mech_gear.kind==document::gear_geometry::Kind::Sprocket||face_milled||
            document::gear_geometry::uses_cnc_herringbone(parent.mech_gear))
        return {std::move(parent),std::move(blank),{},{},std::move(sections)};
    if(bevel) {
        parent.feature.sketch_id.clear();
        // Two homothetic profiles use the ordinary owned-Sketch Loft lifecycle.
        // Their common apex is at local (0,0,-apex); widths are axial distances.
        for(auto* child:{&blank,&cut}) {
            child->feature_kind=document::FeatureKind::Loft;child->feature={};child->loft={};
            const auto& base=child==&blank?sections.blank:sections.tool;
            for(unsigned end=0;end<2;++end) {
                const double station=end?width(0):-width(1),scale=1+station/apex;
                auto profile=base;const std::string suffix=end?":positive":":negative";
                const auto old_id=profile.id;profile.id+=suffix;profile.owner_container_id=child->id+suffix;
                // Stable semantic identities are independent of adaptive pole count.
                const auto rename=[&](std::string& id){if(id.starts_with(old_id))id.replace(0,old_id.size(),profile.id);};
                for(auto& point:profile.points){rename(point.id);point.x*=scale;point.y*=scale;}
                for(auto& circle:profile.circles){rename(circle.id);rename(circle.center_point_id);circle.radius*=scale;}
                for(auto& arc:profile.arcs){rename(arc.id);rename(arc.center_point_id);rename(arc.start_point_id);rename(arc.end_point_id);arc.radius*=scale;}
                for(auto& line:profile.segments){rename(line.id);rename(line.first_point_id);rename(line.second_point_id);}
                for(auto& spline:profile.bsplines){rename(spline.id);for(auto& id:spline.control_point_ids)rename(id);}
                auto owned=document::PartDocument::create_feature_container(profile.id);
                owned.id=profile.owner_container_id;owned.feature_id=owned.id+":feature";owned.feature_parent_id=owned.id;
                owned.container_origin=document::create_container_origin(owned.id);owned.feature.type=document::FeatureType::Sketch;
                owned.placement.z=station;
                profile.plane_reference_owner_id=owned.container_origin.id;
                profile.resolved_origin={0,0,station};profile.resolved_x_axis={1,0,0};profile.resolved_y_axis={0,1,0};profile.resolved_normal={0,0,1};
                child->loft.profiles.push_back(owned.id);
                if(child==&cut)child->loft.correspondence_starts[owned.id]=profile.id+":right-foot";
                child->loft.sketches.push_back({profile.serialized(),std::nullopt,std::move(owned),child->id});
            }
            document::resolve_loft_sketches(*child,{});document::validate_loft(*child);
        }
    }
    pattern.feature_kind=document::FeatureKind::DerivedCopy;pattern.combine_mode=document::CombineMode::Subtract;
    // Pattern has no owned material profile. Do not retain the temporary
    // Feature definition used to create its common container/origin identity.
    pattern.feature={};
    pattern.derived_copy={};pattern.derived_copy.source_ids={cut.id};
    pattern.derived_copy.reference.owner_id=pattern.id+":origin";pattern.derived_copy.reference.semantic_key="origin:axis:z";
    kernel::PatternRequest request;request.circular=true;request.count=parent.mech_gear.teeth;
    for(auto& direction:request.linear)direction.local_axis=-1;
    request.full_circle=true;request.origin=origin;request.axis=frame.axes[2];
    pattern.derived_copy.pattern=kernel::validated_pattern(request);
    // Resolve the generated Pattern's own-Origin axis through its normal path.
    // In particular, keep the same normalized direction used on regeneration.
    document::PartDocument::resolve_copy_reference(pattern.derived_copy,pattern.id,pattern.placement,{});
    return {std::move(parent),std::move(blank),std::move(cut),std::move(pattern),std::move(sections)};
}
static std::vector<kernel::ViewerEdge> worm_wheel_preview_edges(const MechGearDraft& draft) {
    const auto& g=draft.parent.mech_gear;const auto& placement=draft.parent.placement;
    const kernel::gearing::WormWheelEnvelope e({g.module,g.worm_diameter_quotient,g.pressure_degrees,
        g.worm_starts,g.teeth,g.worm_hand,g.cutter_depth,g.cutter_radius,g.thickness_reduction});
    const auto frame=kernel::annotation_frame({placement.x,placement.y,placement.z},
        {placement.rotation_x,placement.rotation_y,placement.rotation_z});
    const double low=draft.parent.feature.sides[1].operation==document::FeatureSideOperation::None?0:-draft.parent.feature.sides[1].length;
    const double high=draft.parent.feature.sides[0].operation==document::FeatureSideOperation::None?0:draft.parent.feature.sides[0].length;
    const auto tip=[&](double w,int side) {
        const double radius=e.E-std::sqrt((e.r1-e.m)*(e.r1-e.m)-w*w);
        double a=e.join,b=-1.1*e.m;
        for(unsigned i=0;i<60;++i){const double mid=(a+b)/2;const auto p=e.point(2,mid,w,side);
            if(std::hypot(p[0],p[1])<radius)a=mid;else b=mid;}
        return (a+b)/2;
    };
    std::vector<kernel::ViewerEdge> sector;
    const auto stroke=[&](const std::string& role,auto&& position) {
        kernel::ViewerEdge edge;edge.reference={draft.parent.id,role,{}};
        constexpr unsigned samples=64;edge.points.reserve(samples+1);
        for(unsigned i=0;i<=samples;++i){const auto p=position(double(i)/samples);edge.points.push_back({p[0],p[1],p[2]});}
        sector.push_back(std::move(edge));
    };
    constexpr std::array names{"floor","root","flank"};
    for(int side:{-1,1}) {
        const std::string prefix=side<0?"left-":"right-";
        for(double w:{low,high})for(unsigned branch=0;branch<3;++branch) {
            const double a=branch==0?0:branch==1?std::numbers::pi/2:e.join;
            const double b=branch==0?e.zc:branch==1?e.alpha:tip(w,side);
            stroke(prefix+names[branch]+(w==low?":start":":end"),[&](double t){return e.point(branch,a+(b-a)*t,w,side);});
        }
        for(unsigned junction=0;junction<4;++junction)stroke(prefix+"junction:"+std::to_string(junction),[&](double t) {
            const double w=low+(high-low)*t;
            if(junction<2)return e.point(0,junction?e.zc:0,w,side);
            return e.point(2,junction==2?e.join:tip(w,side),w,side);
        });
    }
    for(double w:{low,high}) {
        const auto a=e.point(2,tip(w,-1),w,-1),b=e.point(2,tip(w,1),w,1);
        double angle_a=std::atan2(a[1],a[0]),angle_b=std::atan2(b[1],b[0]);
        const double pitch=2*std::numbers::pi/g.teeth;
        const double first=std::max(angle_a,angle_b),last=std::min(angle_a,angle_b)+pitch;
        const double radius=std::hypot(a[0],a[1]);
        stroke(w==low?"tip:start":"tip:end",[&](double t){const double angle=first+(last-first)*t;return std::array{radius*std::cos(angle),radius*std::sin(angle),w};});
    }
    std::vector<kernel::ViewerEdge> result;result.reserve(sector.size()*g.teeth);
    for(unsigned tooth=0;tooth<g.teeth;++tooth)for(auto edge:sector) {
        const double angle=2*std::numbers::pi*tooth/g.teeth,c=std::cos(angle),s=std::sin(angle);
        edge.reference.semantic_key="tooth:"+std::to_string(tooth)+":"+edge.reference.semantic_key;
        for(auto& p:edge.points){const double x=c*p.x-s*p.y,y=s*p.x+c*p.y;
            p=kernel::dimension_add(frame.origin,kernel::dimension_add(kernel::dimension_scale(frame.axes[0],x),
                kernel::dimension_add(kernel::dimension_scale(frame.axes[1],y),kernel::dimension_scale(frame.axes[2],p.z))));}
        result.push_back(std::move(edge));
    }
    return result;
}
#include "face_milled_gear_preview.inc"
#include "cnc_herringbone_preview.inc"
std::vector<kernel::ViewerEdge> mech_gear_preview_edges(const MechGearDraft& draft){
    if(document::gear_geometry::uses_cnc_herringbone(draft.parent.mech_gear))return cnc_herringbone_preview_edges(draft);
    if(document::gear_geometry::is_face_milled(draft.parent.mech_gear.kind))return face_milled_gear_preview_edges(draft);
    if(draft.parent.mech_gear.kind==document::gear_geometry::Kind::WormWheel)return worm_wheel_preview_edges(draft);
    // Display the authored tooth boundary, without the blank circle or the
    // cutter's radial overshoot. Keep the native root/flank B-splines unchanged.
    const bool worm=draft.parent.mech_gear.kind==document::gear_geometry::Kind::Worm;
    const bool rack=draft.parent.mech_gear.kind==document::gear_geometry::Kind::Rack;
    const bool single_section=worm||rack||draft.parent.mech_gear.kind==document::gear_geometry::Kind::Sprocket;
    auto section=single_section?draft.sections.blank:draft.sections.tool;
    // The Sketch renderer emits points in its resolved frame. Render this
    // transient sector in local XY before applying the gear frame exactly once.
    section.resolved_origin={};section.resolved_x_axis={1,0,0};
    section.resolved_y_axis={0,1,0};section.resolved_normal={0,0,1};
    if(!rack)section.segments.clear();
    std::erase_if(section.arcs,[&](const auto& arc){return arc.id==section.id+":mouth";});
    if(!single_section) {
    const auto* right=section.find_point(section.id+":right-tip");
    const auto* left=section.find_point(section.id+":left-tip");
    if(!right||!left)return {};
    const double pitch=2*std::numbers::pi/draft.parent.mech_gear.teeth;
    const double radius=std::hypot(right->x,right->y);
    const double start=std::atan2(left->y,left->x);
    double end=std::atan2(right->y,right->x)+pitch;
    while(end<=start)end+=2*std::numbers::pi;
    const auto next=section.id+":next-tip";
    section.points.push_back({next,radius*std::cos(end),radius*std::sin(end),true,false});
    section.arcs.push_back({section.id+":tooth-tip",section.id+":center",section.id+":left-tip",next,radius,start,end});
    }
    // Reuse the native Sketch curve renderer used by ordinary feature previews.
    // This open boundary sector is display geometry, not an extrusion operand.
    // Extrude its rim wires directly to the two authored ends; no private closing
    // chord or intermediate XY rim belongs to the resulting gear presentation.
    const auto curves=section.viewer_mesh(false).edges;
    const auto& placement=draft.parent.placement;
    const auto frame=kernel::annotation_frame({placement.x,placement.y,placement.z},
        {placement.rotation_x,placement.rotation_y,placement.rotation_z});
    const double positive=draft.parent.feature.sides[0].operation==document::FeatureSideOperation::None?0:draft.parent.feature.sides[0].length;
    const double negative=draft.parent.feature.sides[1].operation==document::FeatureSideOperation::None?0:draft.parent.feature.sides[1].length;
    const double beta=draft.parent.mech_gear.helix_degrees*std::numbers::pi/180.;
    const auto& g=draft.parent.mech_gear;
    const double rate=worm?g.worm_hand/(g.module*g.worm_starts/2):std::tan(beta)/(.5*g.module*g.teeth/std::cos(beta));
    kernel::Sweep3DRequest::GearScrew law;
    law.positive_width=positive;law.negative_width=negative;law.radians_per_length=rate;
    law.double_helix=g.kind==document::gear_geometry::Kind::Herringbone;
    const bool grooved=law.double_helix&&g.herringbone_groove;
    const double half_groove=grooved?g.herringbone_groove_width/2:0;
    const double sample_count=std::max(1.,std::ceil(std::abs(rate)*(positive+negative)/(law.double_helix?.05:.025)));
    // Guard before narrowing or allocating. Keep the requested preview spacing;
    // an excessive draft must report its capacity limit instead of hanging or
    // silently replacing a many-turn helix with an inaccurate straight stroke.
    double ring_points=0;
    for(const auto& edge:curves)ring_points+=2*edge.points.size();
    const double preview_points=(single_section?1:draft.parent.mech_gear.teeth)*
        (ring_points+2*curves.size()*((law.double_helix?2:1)*sample_count+1));
    if(!std::isfinite(preview_points)||preview_points>2000000)
        throw std::invalid_argument("Gear preview exceeds the display point budget; reduce the width or helix angle.");
    const auto samples=static_cast<unsigned>(sample_count);
    const auto placed=[&](kernel::Vec3 p,double width){
        const double angle=law.rotation_at(width),c=std::cos(angle),s=std::sin(angle);
        p={c*p.x-s*p.y,s*p.x+c*p.y,p.z};
        if(draft.parent.mech_gear.kind==document::gear_geometry::Kind::Bevel) {
            const double scale=1+width/document::gear_geometry::bevel_apex_distance(draft.parent.mech_gear);
            p.x*=scale;p.y*=scale;
        }
        return kernel::dimension_add(frame.origin,kernel::dimension_add(
            kernel::dimension_scale(frame.axes[0],p.x),kernel::dimension_add(
            kernel::dimension_scale(frame.axes[1],p.y),kernel::dimension_scale(frame.axes[2],width))));
    };
    std::vector<kernel::ViewerEdge> wire;
    std::set<std::array<double,2>> junctions;
    std::vector<std::pair<double,const char*>> rims{{positive,"positive:"},{-negative,"negative:"}};
    if(grooved){rims.emplace_back(half_groove,"groove-positive:");rims.emplace_back(-half_groove,"groove-negative:");}
    for(const auto& source:curves){
        if(source.construction||source.points.size()<2||
            !(source.reference.semantic_key.starts_with("arc:")||source.reference.semantic_key.starts_with("bspline:")||
                (rack&&source.reference.semantic_key.starts_with("segment:"))))continue;
        for(const auto& [width,role]:rims){
            auto edge=source;edge.reference.semantic_key=role+source.reference.semantic_key;
            for(auto& p:edge.points)p=placed(p,width);
            if(edge.exact_spline)for(auto& p:edge.exact_spline->poles)p=placed(p,width);
            wire.push_back(std::move(edge));
        }
        for(const auto p:{source.points.front(),source.points.back()})if(junctions.insert({p.x,p.y}).second) {
            kernel::ViewerEdge side;side.reference={draft.parent.id,"side:"+source.reference.semantic_key,{}};
            if(grooved) {
                for(unsigned half=0;half<2;++half) {
                    auto half_edge=side;half_edge.reference.semantic_key+=half?":upper":":lower";
                    const double begin=half?half_groove:-negative,end=half?positive:-half_groove;
                    for(unsigned i=0;i<=samples;++i)half_edge.points.push_back(placed(p,begin+(end-begin)*i/samples));
                    wire.push_back(std::move(half_edge));
                }
                continue;
            } else if(law.double_helix) {
                // Include the actual chevron junction; a display segment may
                // not bridge across the change in authored helix direction.
                const double middle=(positive-negative)*.5;
                for(unsigned half=0;half<2;++half)for(unsigned i=half?1:0;i<=samples;++i)
                    side.points.push_back(placed(p,(half?middle:-negative)+(positive+negative)*.5*i/samples));
            } else for(unsigned i=0;i<=samples;++i)side.points.push_back(placed(p,-negative+(positive+negative)*i/samples));
            wire.push_back(std::move(side));
        }
    }
    std::vector<kernel::ViewerEdge> result;
    const auto pattern=single_section?kernel::PatternRequest{}:kernel::validated_pattern(*draft.pattern.derived_copy.pattern);
    for(unsigned tooth=0;tooth<(single_section?1:pattern.count);++tooth)for(auto edge:wire){
        if(tooth){
            for(auto& point:edge.points)point=kernel::pattern_point(point,pattern,tooth);
            if(edge.exact_spline)for(auto& pole:edge.exact_spline->poles)pole=kernel::pattern_point(pole,pattern,tooth);
        }
        edge.reference.semantic_key="tooth:"+std::to_string(tooth)+":"+edge.reference.semantic_key;
        result.push_back(std::move(edge));
    }
    if(grooved) {
        const document::gear_geometry::Profile profile(g);
        const double radius=profile.rf-g.herringbone_groove_depth;
        for(int side:{-1,1}) {
            kernel::ViewerEdge edge;edge.reference={draft.parent.id,side<0?"groove:negative-floor":"groove:positive-floor",{}};
            constexpr unsigned count=192;
            for(unsigned i=0;i<=count;++i){const double angle=2*std::numbers::pi*i/count;
                edge.points.push_back(placed({radius*std::cos(angle),radius*std::sin(angle),0},side*half_groove));}
            result.push_back(std::move(edge));
        }
    }
    if(document::gear_geometry::is_internal(draft.parent.mech_gear.kind)) {
        auto rim=draft.sections.blank;
        rim.resolved_origin={};rim.resolved_x_axis={1,0,0};rim.resolved_y_axis={0,1,0};rim.resolved_normal={0,0,1};
        std::erase_if(rim.circles,[&](const auto& circle){return circle.id!=rim.id+":tip";});
        for(const auto& source:rim.viewer_mesh(false).edges) {
            if(source.construction||!source.reference.semantic_key.starts_with("circle:"))continue;
            for(const auto& [width,role]:std::array<std::pair<double,const char*>,2>{{{positive,"positive:"},{-negative,"negative:"}}}) {
                auto edge=source;edge.reference.semantic_key="rim:"+std::string(role)+source.reference.semantic_key;
                for(auto& point:edge.points)point=placed(point,width);
                if(edge.exact_spline)for(auto& pole:edge.exact_spline->poles)pole=placed(pole,width);
                result.push_back(std::move(edge));
            }
        }
    }
    for(auto& edge:result){edge.reference.owner_id=draft.parent.id;edge.display_owner_id=draft.parent.id;}
    return result;
}
document::PartDocument prepare_mech_gear(const document::PartDocument& before,
        document::HistoryContainer parent,const kernel::ViewerReferenceGeometry& refs){
    const auto* existing=before.find_container(parent.id);
    const auto* owner=existing?before.body_owner_for_object(parent.id):before.body_history.find(before.body_history.active_body_id());
    check(owner&&!owner->derived_copy&&!owner->suppressed&&owner->scope.id==before.body_history.active_body_id(),"Gear requires an editable Part Body");
    validate_sources(before,parent);
    document::HistoryContainer blank,cut,pattern;std::set<std::string> ids{parent.id};
    for(const auto& child:before.history)if(child.mech_gear_binding.parent_id==parent.id){
        ids.insert(child.id);
        if(child.mech_gear_binding.role=="blank")blank=child;
        if(child.mech_gear_binding.role=="cut")cut=child;
        if(child.mech_gear_binding.role=="pattern")pattern=child;
    }
    auto draft=resolve_mech_gear_draft(std::move(parent),refs,std::move(blank),std::move(cut),std::move(pattern));
    auto next=before;auto graph=next.body_history;auto body=*owner;auto insertion=body.cursor;
    if(existing){auto row=std::ranges::find(body.entries,draft.parent.id,&document::PartHistoryEntry::id);
        check(row!=body.entries.end(),"Invalid MECH child binding");insertion=static_cast<std::size_t>(row-body.entries.begin());}
    std::size_t removed=0;for(std::size_t i=0;i<body.cursor;++i)if(ids.contains(body.entries[i].id))++removed;
    std::erase_if(body.entries,[&](const auto& entry){return ids.contains(entry.id);});body.cursor-=removed;
    std::vector<document::HistoryContainer> children{draft.parent,draft.blank};
    if(draft.parent.mech_gear.kind!=document::gear_geometry::Kind::Worm&&draft.parent.mech_gear.kind!=document::gear_geometry::Kind::Rack&&
            draft.parent.mech_gear.kind!=document::gear_geometry::Kind::Sprocket&&
            !document::gear_geometry::is_face_milled(draft.parent.mech_gear.kind)&&
            !document::gear_geometry::uses_cnc_herringbone(draft.parent.mech_gear)) {
        children.push_back(draft.cut);children.push_back(draft.pattern);
    }
    std::vector<document::PartHistoryEntry> entries;
    for(const auto& child:children)entries.push_back({document::PartHistoryKind::Feature,child.id});
    body.entries.insert(body.entries.begin()+static_cast<std::ptrdiff_t>(insertion),entries.begin(),entries.end());
    if(insertion<=body.cursor)body.cursor+=entries.size();graph.update_body(std::move(body));
    for(const auto& child:children){
        if(auto* old=next.find_container(child.id))*old=child;else next.history.push_back(child);
        next.reference_errors.erase(child.id);
    }
    std::erase_if(next.history,[&](const auto& child){return ids.contains(child.id)&&
        std::ranges::none_of(children,[&](const auto& retained){return retained.id==child.id;});});
    std::erase_if(next.sketches,[&](const auto& sketch){return ids.contains(sketch.owner_container_id)&&
        sketch.id!=draft.sections.blank.id&&sketch.id!=draft.sections.tool.id;});
    if(draft.parent.mech_gear.kind!=document::gear_geometry::Kind::Bevel)for(auto* section:{&draft.sections.blank,&draft.sections.tool}){
        if(section->owner_container_id.empty())continue;
        auto old=std::ranges::find(next.sketches,section->id,&sketcher::Sketch::id);
        if(old==next.sketches.end())next.sketches.push_back(std::move(*section));else *old=std::move(*section);
    }
    next.set_body_history(std::move(graph));
    std::vector<std::string> feature_ids{draft.blank.id};
    if(!draft.cut.id.empty())feature_ids.push_back(draft.cut.id);
    resolve_sheet_feature_drafts(next,feature_ids,refs);
    next.validate_mech_gears();return next;
}
bool refresh_mech_gears(document::PartDocument& doc,const kernel::ViewerReferenceGeometry& refs,
        const document::HistoryReferenceViews& views){
    std::vector<std::string> ids;for(const auto& item:doc.history)
        if(item.feature_kind==document::FeatureKind::MechGear&&!item.suppressed)ids.push_back(item.id);
    bool changed=false;const document::HistoryReferenceResolver resolver(refs,views);
    for(const auto& id:ids){
        const auto* body=doc.body_owner_for_object(id);if(!body||body->suppressed)continue;
        const auto row=std::ranges::find(body->entries,id,&document::PartHistoryEntry::id);
        if(row==body->entries.end()||static_cast<std::size_t>(row-body->entries.begin())>=body->cursor)continue;
        try{
            if(doc.removed_reference_states.contains(id))throw std::invalid_argument(removed_reference_message);
            auto input=doc;auto graph=input.body_history;const auto active=graph.active_body_id();
            graph.activate(body->scope.id);input.set_body_history(std::move(graph));
            auto local=refs;resolver.enter(id,local);local=with_datums(doc,id,std::move(local),false);
            auto next=prepare_mech_gear(input,*input.find_container(id),local);
            graph=next.body_history;graph.activate(active);next.set_body_history(std::move(graph));
            const bool sections=next.sketches.size()!=doc.sketches.size()||std::ranges::any_of(next.sketches,[&](const auto& section){
                const auto old=std::ranges::find(doc.sketches,section.id,&sketcher::Sketch::id);return old==doc.sketches.end()||old->serialized()!=section.serialized();});
            if(next.history!=doc.history||sections||next.reference_errors!=doc.reference_errors||next.body_history.bodies()!=doc.body_history.bodies()){
                doc=std::move(next);changed=true;
            }
        }catch(const std::exception& error){
            for(const auto& item:doc.history)if(item.id==id||item.mech_gear_binding.parent_id==id){
                auto& message=doc.reference_errors[item.id];if(message!=error.what()){message=error.what();changed=true;}
            }
        }
    }
    return changed;
}
bool commit_mech_gear(Workspace& live,const kernel::OcctKernel& engine,const std::string& id,document::HistoryContainer parent,
        const std::array<std::string,3>& child_names){
    auto* state=live.open_part(id);check(state,"Gear requires an editable Part Body");
    const auto& before=state->session.document();const auto* existing=before.find_container(parent.id);
    if(existing&&*existing==parent)return false;
    const auto rollback=existing?state->session.rollback_boundary(parent.id):std::nullopt;
    const auto* input=existing?(rollback&&rollback->input_body?&*rollback->input_body:nullptr):calculated_operation_input(state->session,{});
    auto pending=before;
    if(existing)*pending.find_container(parent.id)=parent;
    else {pending.history.push_back(parent);pending.insert_history_entry(document::PartHistoryKind::Feature,parent.id);}
    document::PartDocument next;
    try {next=prepare_mech_gear(pending,parent,with_datums(pending,parent.id,input?input->mesh.original_references:kernel::ViewerReferenceGeometry{}));}
    catch(const std::invalid_argument& error){
        const auto* attempt=ModelingConfirmationAttempt::current();if(!attempt||!attempt->applies(before))throw;
        const auto* body=pending.body_owner_for_object(parent.id);
        if(!body||body->derived_copy||body->suppressed||body->scope.id!=pending.body_history.active_body_id())throw;
        next=std::move(pending);
        for(auto& item:next.history)if(item.id==parent.id||item.mech_gear_binding.parent_id==parent.id){
            item.suppressed=parent.suppressed;next.reference_errors[item.id]=error.what();
        }
        next.validate_mech_gears();
    }
    unsigned index=0;
    for(const auto* role:{"blank","cut","pattern"}) {
        const auto child_id=parent.id+":"+role;
        if(!before.find_container(child_id))if(auto* child=next.find_container(child_id))child->name=child_names[index];
        ++index;
    }
    PartCalculationPolicy policy;policy.reject_errors=true;
    auto calculated=calculate_part_with_resolved_references(engine,next,&state->session.calculated_boundaries(),policy);
    commit_part_document(live,id,std::move(next),std::move(calculated));return true;
}
}
