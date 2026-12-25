#pragma once
#include <zima/workspace/frame_draft.hpp>
#include <zima/workspace/family_operations.hpp>
#include <zima/workspace/model_calculation.hpp>
#include <zima/workspace/appearance_operations.hpp>
#include <zima/workspace/relation_operations.hpp>
#include <zima/document/physical_properties.hpp>
#include <zima/assembly/physical_properties.hpp>
#include <zima/kernel/dimension_layout.hpp>
#include <nlohmann/json.hpp>
#include <QFile>
#include <QCryptographicHash>
#include <cmath>
#include <numbers>
#include <sstream>
#include <iomanip>

namespace zima::workspace::frame {
namespace fs=std::filesystem;
using StockPaths=std::map<std::string,fs::path>;
inline std::string source_stamp(const fs::path& path){
    QFile file(QString::fromStdU16String(path.u16string()));
    QCryptographicHash hash(QCryptographicHash::Sha256);
    if(!file.open(QIODevice::ReadOnly)||!hash.addData(&file))return {};
    return hash.result().toHex().toStdString();
}
// Offset of the envelope centre in factory Sketch coordinates. Channels
// start at the back of the web, angles at the heel and tees at the flange.
inline kernel::Vec3 section_center(const Section& s){
    const bool angle=s.stock.starts_with("EA ")||s.stock.starts_with("UA ");
    return {(angle||s.stock.starts_with("UPN ")||s.stock.starts_with("UPE "))?.5*s.height_mm:0.,
            (angle||s.stock.starts_with("T "))?.5*s.width_mm:0.,0.};
}
inline assembly::ComponentPlacement member_placement(const Member& source,const Member& site,Match fit){
    using namespace kernel;
    const auto offset=[](const Member& m){return m.bend_radius_mm?0.:(m.reach_mm[1]-m.reach_mm[0])*.5;};
    const auto z=dimension_scale(site.tangent,fit.reverse_ends?-1.:1.);
    auto origin=dimension_sub(dimension_add(site.midpoint,dimension_scale(site.tangent,offset(site))),
                                     dimension_scale(z,offset(source)));
    // Factory RHS Sketch b is along local X, h along Y. A square section
    // rolled through 90 degrees can still reuse a sloping cut on its Y side.
    const auto across=dimension_scale(site.transverse,fit.reverse_width?-1.:1.);
    const bool square=site.settings.section.stock.starts_with("SHS ")&&site.settings.section.width_mm==site.settings.section.height_mm;
    const bool roll=square?source.settings.quarter_turn:site.settings.quarter_turn;
    const auto x=roll?across:dimension_cross(across,z);
    const auto y=dimension_cross(z,x);
    const auto center=section_center(site.settings.section);
    origin=dimension_sub(origin,dimension_add(dimension_scale(x,center.x),dimension_scale(y,center.y)));
    const auto c=std::hypot(x.x,x.y);
    constexpr double rad=180./std::numbers::pi;
    return {origin.x,origin.y,origin.z,c>1.e-10?std::atan2(y.z,z.z)*rad:0.,
        std::atan2(-x.z,c)*rad,(c>1.e-10?std::atan2(x.y,x.x):std::atan2(-y.x,y.y))*rad};
}

// Trim the end with an editable, two-sided subtractive extrusion. Its
// Sketch lies in the axial plane of the post. Only the exact circular arc
// crosses the stock, the three closing segments are outside the envelope.
inline void trim_to_arch(document::PartDocument& part,const Member& m,int end){
    using namespace document;
    const auto& arc=*m.circular_cut[end];
    const auto& s=m.settings;
    const auto center=section_center(s.section);
    const auto sign=end?1.:-1.;
    const double half=.5*(s.quarter_turn?s.section.height_mm:s.section.width_mm);
    const double depth=.5*(s.quarter_turn?s.section.width_mm:s.section.height_mm);
    const double reach=half+std::min(1.,.5*(arc.radius-std::abs(arc.across)-half));
    const auto axis=sign*arc.axial;
    const double top=sign*(std::max({arc.reach(-reach),arc.reach(reach),
        arc.reach(std::clamp(arc.across,-reach,reach))})+2.);
    auto profile=sketcher::Sketch::create_default();
    auto owner=PartDocument::create_feature_container(profile.id);
    profile.owner_container_id=owner.id;
    owner.combine_mode=CombineMode::Subtract;
    auto& p=owner.placement;
    if(s.quarter_turn)p.rotation_x=p.absolute_rotation_x=p.rotation_offset_x=90.;
    else p.rotation_y=p.absolute_rotation_y=p.rotation_offset_y=-90.;
    const auto xy=[&](double v,double z){
        return s.quarter_turn?std::pair{v+center.x,z}:std::pair{z,v+center.y};
    };
    const auto [cx,cy]=xy(arc.across,axis);
    const auto [ax,ay]=xy(-reach,sign*arc.reach(-reach));
    const auto [bx,by]=xy( reach,sign*arc.reach( reach));
    const auto [dx,dy]=xy(-reach,top);
    const auto [ex,ey]=xy( reach,top);
    const bool clockwise=(ax-cx)*(by-cy)-(ay-cy)*(bx-cx)<0.;
    (void)profile.add_arc(cx,cy,ax,ay,bx,by,false,1.e-7,clockwise);
    (void)profile.add_segment(bx,by,ex,ey,1.e-7);
    (void)profile.add_segment(ex,ey,dx,dy,1.e-7);
    (void)profile.add_segment(dx,dy,ax,ay,1.e-7);
    for(auto& side:owner.feature.sides){
        side.operation=FeatureSideOperation::Extrusion;
        side.length=depth+std::abs(s.quarter_turn?center.y:center.x)+1.;
    }
    part.history.push_back(std::move(owner));
    part.sketches.push_back(std::move(profile));
    part.insert_history_entry(PartHistoryKind::Feature,part.history.back().id);
}

// The cutter is solid, even though its supporting tube is hollow. Its
// local Z axis lies along the peer. The rough end stops on the axis plane,
// so no material survives on the far side of the cutter.
inline void cope_tube(document::PartDocument& part,const Member& m,int end,Member::Saddle cut){
    using namespace document;
    auto sketch=sketcher::Sketch::create_default();
    auto owner=PartDocument::create_feature_container(sketch.id);
    sketch.owner_container_id=owner.id;
    owner.combine_mode=CombineMode::Subtract;
    const auto sign=end?1.:-1.;
    auto& p=owner.placement;
    p.z=sign*m.reach_mm[end];
    const double angle=std::atan2(1.,sign*cut.slope)*180./std::numbers::pi;
    if(m.settings.quarter_turn)p.rotation_y=p.absolute_rotation_y=p.rotation_offset_y=angle;
    else p.rotation_x=p.absolute_rotation_x=p.rotation_offset_x=-angle;
    (void)sketch.add_circle(0.,0.,cut.radius);
    for(auto& side:owner.feature.sides){
        side.operation=FeatureSideOperation::Extrusion;
        side.length=.5*m.settings.section.width_mm*std::hypot(1.,cut.slope)+
            cut.radius*std::abs(cut.slope)+1.;
    }
    part.history.push_back(std::move(owner));
    part.sketches.push_back(std::move(sketch));
    part.insert_history_entry(PartHistoryKind::Feature,part.history.back().id);
}

inline assembly::PartOccurrence make_member(const kernel::OcctKernel& engine,
        const document::PartDocument& stock,const fs::path& source,const fs::path& path,const Member& m){
    using namespace document;
    auto part=PartDocument::from_serialized(stock.serialized({},{kernel::make_stable_id(),source,path}));
    const auto& section=m.settings.section;
    const std::size_t stock_index=section.tube()?1:0;
    if(part.history.size()!=stock_index+1||part.sketches.size()!=stock_index+1||m.manual)
        throw std::invalid_argument("Invalid planar frame layout");
    if(section.tube()){
        const auto table=parse_family_table(part.family_table);
        const auto row=std::ranges::find(table.instances,section.stock.substr(section.stock.find(' ')+1),&FamilyInstance::name);
        if(row==table.instances.end())throw std::invalid_argument("Invalid planar frame layout");
        apply_family_variant(part,table,*row);
        apply_relation_dimensions(part,document::physical_values(part,{}));
        // Keep the family's driving sketch and its relations. Frame Parts
        // use local Z for length, whereas the tube catalogue uses local X.
        part.sketches.back().plane=sketcher::SketchPlane::XY;
    }
    part.name=path.stem().string();
    auto& feature=part.history.at(stock_index).feature;
    auto graph=part.body_history;
    const auto* body=graph.owner(part.history.at(stock_index).id);
    if(!body||body->entries.size()!=stock_index+1||feature.reversed_sides||feature.symmetric)
        throw std::invalid_argument("Invalid planar frame layout");
    graph.activate(body->scope.id);
    graph.set_history_cursor(graph.active_body_id(),stock_index);
    const auto center=section_center(m.settings.section);
    const bool limits=!m.saddles[0].empty()||!m.saddles[1].empty()||m.circular_cut[0]||m.circular_cut[1]||m.slope[0]!=0.||m.slope[1]!=0.||m.second_cut[0]||m.second_cut[1]||
        m.reach_mm[0]!=m.endpoint_reach_mm||m.reach_mm[1]!=m.endpoint_reach_mm;
    if(const auto radius=m.bend_radius_mm){
        // The middle section stays at the stock Sketch origin. Local +Z
        // follows the tangent. The signed path is carried by the placement.
        auto& sketch=part.sketches.at(stock_index);
        const auto half=m.settings.quarter_turn?m.settings.section.width_mm:m.settings.section.height_mm;
        feature.axis_segment_id=m.settings.quarter_turn?
            sketch.add_segment(center.x+radius,center.y-half,center.x+radius,center.y+half):
            sketch.add_segment(center.x-half,center.y+radius,center.x+half,center.y+radius);
        sketch.set_segment_centerline(feature.axis_segment_id,true);
    }
    for(int end:{0,1}){
        auto& side=feature.sides[1-end];
        if(side.operation!=FeatureSideOperation::Extrusion||side.extrusion_extent!=EndCondition::Length)
            throw std::invalid_argument("Invalid planar frame layout");
        if(m.bend_radius_mm){
            side.operation=FeatureSideOperation::Revolution;
            side.rotation_extent=FeatureRotationExtent::Angle;
            side.angle_degrees=m.reach_mm[end]/m.bend_radius_mm*180./std::numbers::pi;
            continue;
        }
        if(const auto& arc=m.circular_cut[end]){
            const double half=.5*(m.settings.quarter_turn?m.settings.section.height_mm:m.settings.section.width_mm);
            side.length=std::max({arc->reach(-half),arc->reach(half),arc->reach(std::clamp(arc->across,-half,half))})+1.;
            continue;
        }
        side.length=limits?std::max(1.e-5,m.reach_mm[end]):m.reach_mm[end];
        if(!limits)continue;
        // z = sign * (reach + slope * transverse). An inside brace uses
        // the nearer patch of each of two intersecting datum planes.
        const double sign=end?1.:-1.;
        side.extrusion_extent=EndCondition::UpTo;
        // Up To translates the cap along the extrusion direction. The solver
        // already projected all normal gaps onto that axis. Both patches of a
        // pointed end share this translation and retain their relative offset.
        side.up_to.length_correction=m.reach_mm[end]-m.endpoint_reach_mm;
        side.targets.clear();
        const auto add_limit=[&](Member::EndPlane limit){
            auto plane=PartDocument::create_construction(ConstructionKind::Plane);
            plane.base_plane=LocalDatumPlane::XY;plane.base_plane_auto=false;
            plane.origin=plane.entity_origin={center.x,center.y,sign*(m.endpoint_reach_mm+(limit.reach-m.reach_mm[end]))};
            const auto angle=std::atan(sign*limit.slope)*180./std::numbers::pi;
            if(m.settings.quarter_turn)plane.rotation.y=-angle;
            else plane.rotation.x=angle;
            plane.absolute_rotation=plane.rotation;
            graph.insert({PartHistoryKind::Construction,plane.id});
            side.targets.push_back({EndTargetKind::Plane,{plane.entity_id,"plane",{}},plane.name});
            part.constructions.push_back(std::move(plane));
        };
        add_limit({m.reach_mm[end],m.slope[end]});
        if(m.second_cut[end]){
            add_limit(*m.second_cut[end]);
            const auto& a=side.targets[0].reference;
            const auto& b=side.targets[1].reference;
            side.up_to.primary_cap_source=a;
            side.up_to.set_retained_side(a,b,end==0);
            side.up_to.set_retained_side(b,a,end==0);
        }
    }
    if(limits||m.bend_radius_mm){
        feature.centroid_centerline=false;
        // L uses the mitred blank or the arc length on the centre line.
        // Neither operation exposes the original two blind distances.
        const auto start=part.relations.find("L = ");
        if(start==std::string::npos)throw std::invalid_argument("Invalid planar frame layout");
        std::ostringstream value;value.imbue(std::locale::classic());
        value<<"L = "<<std::setprecision(15)<<m.blank_mm();
        part.relations.replace(start,part.relations.find('\n',start)-start,value.str());
        graph.set_history_cursor(graph.active_body_id(),part.constructions.size()+stock_index+1);
        part.set_body_history(std::move(graph));
        for(int e:{0,1})if(m.circular_cut[e])trim_to_arch(part,m,e);
        for(int e:{0,1})for(const auto& cut:m.saddles[e])cope_tube(part,m,e,cut);
        part.resolve_constructions();
        part.synchronize_dimension_identifiers();
    }
    PartCalculationPolicy policy;policy.reject_errors=true;policy.refresh_physical_properties=true;
    auto result=calculate_part_with_resolved_references(engine,part,nullptr,policy);
    if(result.empty()||!(result.back().volume>0.)||!result.back().calculation_errors.empty())
        throw std::runtime_error("Invalid planar frame layout");
    apply_relation_parameters(part,document::physical_values(part,result));
    part.save(path,result);
    auto& solid=result.back();
    solid.body_boundaries.clear();solid.body_inputs.clear();
    auto item=assembly::AssemblyDocument::create_part_occurrence(path.filename().string(),part.document_id,path,std::move(solid));
    item.source_name=part.name;
    assembly::capture_part_mass(item,part);
    item.body_color=part.body_color;item.appearance=part_appearance(part);item.face_colors=part.face_colors;
    return item;
}

// A fresh output directory per changed batch keeps previous Part sources
// available to Undo, other assemblies and the last saved assembly on disk.
struct Output {
    fs::path root;
    std::vector<fs::path> created;
    bool committed{};
    ~Output(){
        if(committed||root.empty())return;
        std::error_code ec;
        for(const auto& path:created)fs::remove(path,ec);
        fs::remove(root,ec);
    }
    fs::path next(const fs::path& assembly_path,std::size_t n){
        if(root.empty()){
            const auto directory=assembly_path.parent_path()/("Frame-"+kernel::make_stable_id());
            if(!fs::create_directory(directory))throw std::runtime_error("Cannot create frame folder.");
            root=directory;
        }
        auto name=std::to_string(n+1);
        auto file=root/("Profile-"+(n<9?"0"+name:name)+".prtz");
        if(fs::exists(file))throw std::runtime_error("Cannot create frame folder.");
        created.push_back(file);
        return file;
    }
};
// Compare cuts derived from neighbouring members as well as the primary
// reach and slope. Reconstruct the old layout from its authored inputs.
using DerivedCuts=std::tuple<decltype(Member::second_cut),decltype(Member::circular_cut),decltype(Member::saddles)>;
inline std::map<std::string,DerivedCuts> previous_secondary_cuts(const assembly::FrameDefinition& frame){
    std::vector<Line> lines;
    for(const auto& p:frame.positions)
        lines.push_back({{{},{},p.sketch,p.segment},p.first,p.last,p.first_point,p.last_point,
            {p.arc.center,p.arc.normal,p.arc.sweep}});
    auto layout=prepare(lines);
    std::map<std::string,DerivedCuts> result;
    if(std::ranges::none_of(frame.positions,[](const auto& p){return Section{p.section}.tube();})&&
       std::ranges::none_of(layout.nodes,[&](const auto& n){
        return n.brace||n.kind==Joint::Radial||(n.through&&lines[*n.through].arc.sweep);
    }))return result;
    Draft previous(frame);
    previous.restore(layout);
    // Height only translates the Part. The support geometry stays in the
    // Sketch plane and the original source normal is not required here.
    for(auto& [key,setting]:previous.edits)setting.height_offset_mm=0.;
    for(const auto& m:solve(layout,previous.defaults,previous.edits))
        result.emplace(frame.positions[m.position.source].occurrence,DerivedCuts{m.second_cut,m.circular_cut,m.saddles});
    return result;
}

inline void prepare_members(Workspace& live,const fs::path& assembly_path,const kernel::OcctKernel& engine,
        assembly::AssemblyDocument& next,assembly::FrameDefinition frame,const StockPaths& paths,
        std::span<const Member> members,Output& output){
    using namespace assembly;
    auto saved=std::ranges::find(next.frames,frame.id,&FrameDefinition::id);
    std::map<std::string,FramePosition> previous;
    decltype(previous_secondary_cuts(frame)) secondary;
    const bool repairing=saved!=next.frames.end()&&saved->unresolved;
    if(saved!=next.frames.end()){
        for(const auto& p:saved->positions)previous.emplace(p.occurrence,p);
        if(!repairing)secondary=previous_secondary_cuts(*saved);
    }
    if(frame.positions.size()!=members.size()||members.empty())throw std::invalid_argument("Invalid planar frame layout");
    std::map<std::string,std::size_t> masters;
    std::map<std::string,document::PartDocument> definitions;
    std::map<fs::path,std::string> stamps;
    for(std::size_t i=0;i<members.size();++i){
        auto& p=frame.positions[i];
        const auto& m=members[i];
        const auto master=p.master.empty()?i:masters.at(p.master);
        const auto fit=match(members[master],m);
        if(!fit)throw std::invalid_argument("Invalid planar frame layout");
        auto* current=next.find_occurrence(p.occurrence);
        const auto old=previous.find(p.occurrence);
        const bool published=old!=previous.end()&&(!repairing||!old->second.source_stamp.empty());
        if(published!=(current!=nullptr))throw std::runtime_error("Frame source changed.");
        bool reuse=false;
        if(current){
            const auto& before=old->second;
            auto [stamp,fresh]=stamps.try_emplace(current->source_path);
            if(fresh)stamp->second=source_stamp(current->source_path);
            const auto* open=live.open_part(current->source_document_id);
            if(stamp->second.empty()||stamp->second!=before.source_stamp||(open&&open->session.is_dirty())||
               !current->placement_references.empty())throw std::runtime_error("Frame source changed.");
            reuse=!repairing&&before.master.empty()&&before.section==p.section&&before.quarter_turn==p.quarter_turn&&
                before.reach==p.reach&&before.slope==p.slope&&before.arc==p.arc;
            if(reuse&&!m.bend_radius_mm){
                const auto a=kernel::dimension_sub(before.last,before.first);
                const auto b=kernel::dimension_sub(p.last,p.first);
                reuse=std::abs(std::sqrt(kernel::dimension_dot(a,a))-std::sqrt(kernel::dimension_dot(b,b)))<=truss::tolerance_mm;
            }
            if(reuse){
                const auto it=secondary.find(p.occurrence);
                reuse=(it==secondary.end()?DerivedCuts{}:it->second)==DerivedCuts{m.second_cut,m.circular_cut,m.saddles};
            }
        }
        PartOccurrence item;
        if(master!=i){
            const auto& donor=frame.positions[master];
            item=*next.find_occurrence(donor.occurrence);
            p.source_stamp=donor.source_stamp;
        }else{
            masters.emplace(p.occurrence,i);
            if(reuse){item=*current;p.source_stamp=old->second.source_stamp;}
            else{
                if(!paths.contains(p.section))throw std::runtime_error("Cannot create frame parts. Check the sections, cuts and output folder.");
                const auto& path=paths.at(p.section);
                auto [def,added]=definitions.try_emplace(p.section);
                if(added)def->second=document::PartDocument::load(path);
                item=make_member(engine,def->second,path,output.next(assembly_path,i),m);
                p.source_stamp=source_stamp(item.source_path);
                if(p.source_stamp.empty())throw std::runtime_error("Cannot create frame folder.");
            }
        }
        item.occurrence_id=p.occurrence;
        item.placement=member_placement(members[master],m,*fit);
        item.grounded=true;
        item.suppressed=current&&current->suppressed;
        item.visible=!current||current->visible;
        item.appearance_override=current?current->appearance_override:std::nullopt;
        item.body_color_override=current?current->body_color_override:std::nullopt;
        if(current)*current=std::move(item);
        else{
            next.insert_history_entry(AssemblyDocument::HistoryKind::Component,item.occurrence_id);
            next.components.push_back(std::move(item));
        }
    }
    // Deselected sketches release their occurrences as ordinary Parts.
    if(saved==next.frames.end())next.frames.push_back(std::move(frame));
    else *saved=std::move(frame);
}

// Preserve the identities and order of existing positions. The user must
// review topology changes in Properties before binding any new segments.
using SourceLines=std::map<Draft::SourceKey,const Line*>;
inline bool refresh_frame(Workspace& live,const fs::path& assembly_path,const kernel::OcctKernel& engine,
        assembly::AssemblyDocument& next,const assembly::FrameDefinition& saved,const SourceLines& sources,
        const std::function<const StockPaths&()>& catalogue,Output& output){
    std::vector<Line> lines;
    bool changed=saved.unresolved;
    for(const auto& p:saved.positions){
        const auto it=sources.find({p.sketch,p.segment});
        if(it==sources.end())throw std::runtime_error("Missing sketch geometry. Restore the sketch or deselect it to keep its parts independent.");
        const auto& l=*it->second;
        if(p.arc!=assembly::FrameArc{l.arc.center,l.arc.normal,l.arc.sweep})changed=true;
        // A sketch may rotate about the selected line without moving its ends.
        if(l.a!=p.first||l.b!=p.last||l.first_point!=p.first_point||l.second_point!=p.last_point||
                p.height_offset_mm!=0.)changed=true;
        lines.push_back(l);
    }
    if(!changed)return false;
    Draft draft(saved);
    auto layout=prepare(lines);
    draft.restore(layout);
    auto members=solve(layout,draft.defaults,draft.edits);
    draft.remember(layout);
    int errors=0;
    auto frame=draft.definition(layout,members,errors);
    if(errors)throw std::runtime_error("Frame source changed.");
    if(frame==saved){
        bool moved=false;
        for(const auto& m:members)if(m.settings.height_offset_mm!=0.){
            const auto& p=frame.positions[m.position.source];
            const auto* part=next.find_occurrence(p.occurrence);
            const auto& master=draft.pairs.contains(m.position)?members.at(draft.pairs.at(m.position).source):m;
            if(!part||part->placement!=member_placement(master,m,*match(master,m)))moved=true;
        }
        if(!moved)return false;
    }
    if(assembly_path.empty()||!fs::is_regular_file(assembly_path))throw std::runtime_error("Save the assembly first.");
    prepare_members(live,assembly_path,engine,next,std::move(frame),catalogue(),members,output);
    return true;
}

inline void publish(Workspace& live,AssemblyState& state,const kernel::OcctKernel& engine,
        assembly::FrameDefinition frame,const StockPaths& paths,std::span<const Member> members){
    auto next=state.session.document();
    Output output;
    prepare_members(live,state.path,engine,next,std::move(frame),paths,members,output);
    state.session.commit(std::move(next));
    output.committed=true;
}
} // namespace zima::workspace::frame
