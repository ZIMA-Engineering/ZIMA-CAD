#pragma once
#include <zima/workspace/frame_draft.hpp>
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
inline assembly::ComponentPlacement member_placement(const Member& source,const Member& site,Match fit){
    using namespace kernel;
    const auto offset=[](const Member& m){return m.bend_radius_mm?0.:(m.reach_mm[1]-m.reach_mm[0])*.5;};
    const auto z=dimension_scale(site.tangent,fit.reverse_ends?-1.:1.);
    const auto origin=dimension_sub(dimension_add(site.midpoint,dimension_scale(site.tangent,offset(site))),
                                     dimension_scale(z,offset(source)));
    // Factory RHS Sketch b is along local X, h along Y. A square section
    // rolled through 90 degrees can still reuse a sloping cut on its Y side.
    const auto across=dimension_scale(site.transverse,fit.reverse_width?-1.:1.);
    const bool square=site.settings.section.width_mm==site.settings.section.height_mm;
    const bool roll=square?source.settings.quarter_turn:site.settings.quarter_turn;
    const auto x=roll?across:dimension_cross(across,z);
    const auto y=dimension_cross(z,x);
    const auto c=std::hypot(x.x,x.y);
    constexpr double rad=180./std::numbers::pi;
    return {origin.x,origin.y,origin.z,c>1.e-10?std::atan2(y.z,z.z)*rad:0.,
        std::atan2(-x.z,c)*rad,(c>1.e-10?std::atan2(x.y,x.x):std::atan2(-y.x,y.y))*rad};
}

inline assembly::PartOccurrence make_member(const kernel::OcctKernel& engine,
        const document::PartDocument& stock,const fs::path& source,const fs::path& path,const Member& m){
    using namespace document;
    auto part=PartDocument::from_serialized(stock.serialized({},{kernel::make_stable_id(),source,path}));
    if(part.history.size()!=1||part.sketches.size()!=1||m.manual)
        throw std::invalid_argument("Invalid planar frame layout");
    part.name=path.stem().string();
    auto& feature=part.history.front().feature;
    auto graph=part.body_history;
    const auto* body=graph.owner(part.history.front().id);
    if(!body||body->entries.size()!=1||feature.reversed_sides||feature.symmetric)
        throw std::invalid_argument("Invalid planar frame layout");
    graph.activate(body->scope.id);
    graph.set_history_cursor(graph.active_body_id(),0);
    const bool angled=m.slope[0]!=0.||m.slope[1]!=0.||m.second_cut[0]||m.second_cut[1];
    if(const auto radius=m.bend_radius_mm){
        // The middle section stays at the stock Sketch origin. Local +Z
        // follows the tangent. The signed path is carried by the placement.
        auto& sketch=part.sketches.front();
        const auto half=m.settings.quarter_turn?m.settings.section.width_mm:m.settings.section.height_mm;
        feature.axis_segment_id=m.settings.quarter_turn?sketch.add_segment(radius,-half,radius,half):
            sketch.add_segment(-half,radius,half,radius);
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
        side.length=angled?std::max(1.e-5,m.reach_mm[end]):m.reach_mm[end];
        if(!angled)continue;
        // z = sign * (reach + slope * transverse). An inside brace uses
        // the nearer patch of each of two intersecting datum planes.
        const double sign=end?1.:-1.;
        side.extrusion_extent=EndCondition::UpTo;
        side.targets.clear();
        const auto add_limit=[&](Member::EndPlane limit){
            auto plane=PartDocument::create_construction(ConstructionKind::Plane);
            plane.base_plane=LocalDatumPlane::XY;plane.base_plane_auto=false;
            plane.origin=plane.entity_origin={0,0,sign*limit.reach};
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
    if(angled||m.bend_radius_mm){
        feature.centroid_centerline=false;
        // L uses the mitred blank or the arc length on the centre line.
        // Neither operation exposes the original two blind distances.
        const auto start=part.relations.find("L = ");
        if(start==std::string::npos)throw std::invalid_argument("Invalid planar frame layout");
        std::ostringstream value;value.imbue(std::locale::classic());
        value<<"L = "<<std::setprecision(15)<<m.blank_mm();
        part.relations.replace(start,part.relations.find('\n',start)-start,value.str());
        graph.set_history_cursor(graph.active_body_id(),part.constructions.size()+1);
        part.set_body_history(std::move(graph));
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
// The Assembly stores the primary cut and the authored support parameters.
// A secondary cut is derived from the neighbouring rails. Compare it too
// before reusing a generated Part when only the other support has changed.
inline std::map<std::string,std::array<std::optional<Member::EndPlane>,2>>
previous_secondary_cuts(const assembly::FrameDefinition& frame){
    std::vector<Line> lines;
    for(const auto& p:frame.positions)
        lines.push_back({{{},{},p.sketch,p.segment},p.first,p.last,p.first_point,p.last_point,
            {p.arc.center,p.arc.normal,p.arc.sweep}});
    auto layout=prepare(lines);
    std::map<std::string,std::array<std::optional<Member::EndPlane>,2>> result;
    if(std::ranges::none_of(layout.nodes,[](const auto& n){return n.brace||n.kind==Joint::Radial;}))return result;
    std::map<Position,Settings> settings;
    for(std::size_t i=0;i<lines.size();++i){
        const auto& p=frame.positions[i];
        settings[{i,layout.stations[i].front(),layout.stations[i].back()}]={{p.section,p.width,p.height},p.corrections,p.quarter_turn};
    }
    std::map<std::vector<std::string>,double> gaps;
    for(const auto& gap:frame.gaps)gaps[gap.supports]=gap.distance;
    for(std::size_t i=0;i<layout.nodes.size();++i){
        auto& n=layout.nodes[i];
        if(!n.brace&&n.kind!=Joint::Radial)continue;
        std::vector<std::string> supports;
        for(auto j:n.sources){
            const auto& p=frame.positions[j];
            supports.push_back(p.occurrence+"/"+(layout.stations[j].front()==i?p.first_point:p.last_point));
        }
        std::ranges::sort(supports);
        if(n.brace)n.brace_gap_mm=gaps[supports];else n.gap_mm=gaps[supports];
    }
    for(const auto& m:solve(layout,settings.begin()->second,settings))
        if(m.second_cut[0]||m.second_cut[1])result.emplace(frame.positions[m.position.source].occurrence,m.second_cut);
    return result;
}

inline void prepare_members(Workspace& live,const fs::path& assembly_path,const kernel::OcctKernel& engine,
        assembly::AssemblyDocument& next,assembly::FrameDefinition frame,const StockPaths& paths,
        std::span<const Member> members,Output& output){
    using namespace assembly;
    auto saved=std::ranges::find(next.frames,frame.id,&FrameDefinition::id);
    std::map<std::string,FramePosition> previous;
    decltype(previous_secondary_cuts(frame)) secondary;
    if(saved!=next.frames.end()){
        for(const auto& p:saved->positions)previous.emplace(p.occurrence,p);
        secondary=previous_secondary_cuts(*saved);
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
        if((old!=previous.end())!=(current!=nullptr))throw std::runtime_error("Frame source changed.");
        bool reuse=false;
        if(current){
            const auto& before=old->second;
            auto [stamp,fresh]=stamps.try_emplace(current->source_path);
            if(fresh)stamp->second=source_stamp(current->source_path);
            const auto* open=live.open_part(current->source_document_id);
            if(stamp->second.empty()||stamp->second!=before.source_stamp||(open&&open->session.is_dirty())||
               !current->placement_references.empty())throw std::runtime_error("Frame source changed.");
            reuse=before.master.empty()&&before.section==p.section&&before.quarter_turn==p.quarter_turn&&
                before.reach==p.reach&&before.slope==p.slope&&before.arc==p.arc;
            if(reuse){
                const auto it=secondary.find(p.occurrence);
                reuse=it==secondary.end()?(!m.second_cut[0]&&!m.second_cut[1]):it->second==m.second_cut;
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
    bool changed=false;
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
