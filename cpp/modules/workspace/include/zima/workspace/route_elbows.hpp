#pragma once
#include <zima/workspace/routing.hpp>
#include <zima/workspace/component_set.hpp>
#include <zima/workspace/model_calculation.hpp>
#include <zima/workspace/appearance_operations.hpp>
#include <zima/assembly/physical_properties.hpp>
#include <zima/document/file_path.hpp>
#include <zima/kernel/stable_id.hpp>
#include <charconv>
#include <format>
#include <zima/kernel/occt_kernel.hpp>
#include <zima/document/physical_properties.hpp>

namespace zima::workspace::frame {
// Catalogue row names identify the exact OD/wall pair. Do not select by DN
// or round to a nearby size: both pipe walls must continue through the bend.
inline constexpr auto elbow_series="ELB-EN10253-1-3D";
[[noreturn]] inline void unsupported_elbow(){
    throw std::runtime_error("No matching elbow.");
}
inline std::vector<assembly::FramePosition> design_elbows(const assembly::FrameDefinition& input,
        std::span<const Member> members,const document::PartDocument& source,Fittings& fittings){
    using namespace kernel::sheet_material;
    const auto table=document::parse_family_table(source.family_table);
    if(table.columns.size()!=3||members.size()!=input.positions.size())unsupported_elbow();
    struct Leg { Point start,out;std::string size,sketch; };
    const auto leg=[&](const std::string& id){
        for(std::size_t i=0;i<members.size();++i){
            const auto& p=input.positions[i];const auto& m=members[i];
            const bool first=id==p.occurrence+"/"+p.first_point;
            if(!first&&id!=p.occurrence+"/"+p.last_point)continue;
            if(!m.settings.section.tube()||m.bend_radius_mm||m.manual||!p.master.empty())unsupported_elbow();
            const auto direction=mul(m.tangent,first?1.:-1.);
            return Leg{sub(m.midpoint,mul(direction,m.endpoint_reach_mm)),direction,
                p.section.substr(p.section.find(' ')+1),p.sketch};
        }
        unsupported_elbow();
    };
    std::vector<assembly::FramePosition> result;
    for(const auto& def:input.route->elbows){
        const auto a=leg(def.ends[0]),b=leg(def.ends[1]);
        const auto delta=sub(a.start,b.start);
        if(dot(delta,delta)>truss::tolerance_mm*truss::tolerance_mm||a.size!=b.size)unsupported_elbow();
        const auto row=std::ranges::find(table.instances,a.size,&document::FamilyInstance::name);
        if(row==table.instances.end())unsupported_elbow();
        const auto number=[&](int i){
            const auto& text=row->values.at(table.columns[i]);
            double value{};
            auto [ptr,ec]=std::from_chars(text.data(),text.data()+text.size(),value);
            if(ec!=std::errc{}||ptr!=text.data()+text.size()||!std::isfinite(value)||value<=0)unsupported_elbow();
            return value;
        };
        const double diameter=number(0),radius=number(2);
        const auto normal=cross(b.out,a.out);
        const auto sine=std::sqrt(dot(normal,normal));
        if(sine<=1.e-8||radius<=diameter*.5)unsupported_elbow();
        const auto turn=std::atan2(sine,-dot(a.out,b.out));
        const auto setback=radius*std::tan(.5*turn);
        const auto x=unit(normal),z=mul(a.out,-1.);
        assembly::FramePosition p;
        p.occurrence=def.occurrence;p.sketch=a.sketch;p.segment=def.occurrence+"/elbow";
        p.first_point=def.ends[0];p.last_point=def.ends[1];
        p.section=std::string(elbow_series)+" "+a.size;
        p.width=p.height=diameter;
        p.first=add(a.start,mul(a.out,setback));p.last=add(a.start,mul(b.out,setback));
        p.arc={sub(p.first,mul(cross(z,x),radius)),x,turn};
        p.reach.fill(.5*turn*radius);
        if(!fittings.emplace(p.occurrence,std::vector<PortFrame>{{p.first,a.out,{}},{p.last,b.out,{}}}).second)
            invalid_seat();
        result.push_back(std::move(p));
    }
    return result;
}

inline Member elbow_member(const assembly::FramePosition& p){
    const Line arc{{"","",p.sketch,p.segment},p.first,p.last,p.first_point,p.last_point,
               {p.arc.center,p.arc.normal,p.arc.sweep}};
    return solve(prepare(std::array{arc}),{{p.section,p.width,p.height}}).front();
}

inline assembly::ComponentPlacement elbow_placement(const assembly::FramePosition& p){
    using namespace kernel::sheet_material;
    const auto x=p.arc.normal,y=unit(sub(p.first,p.arc.center));
    return component_set::placement(p.arc.center,x,y,cross(x,y));
}

inline assembly::PartOccurrence make_route_fitting(const kernel::OcctKernel& engine,const document::PartDocument& stock,
        const std::filesystem::path& source,const std::filesystem::path& path,const assembly::FramePosition& p){
    using namespace document;
    using namespace kernel::sheet_material;
    auto part=PartDocument::from_serialized(stock.serialized({},{kernel::make_stable_id(),source,path}));
    const auto table=parse_family_table(part.family_table);
    const auto row=std::ranges::find(table.instances,p.section.substr(p.section.find(' ')+1),&FamilyInstance::name);
    const bool elbow=p.arc.sweep!=0;
    const bool gasket=!elbow&&part.user_parameters.contains("INSTALLED");
    if(row==table.instances.end()||(elbow&&!part.user_parameters.contains("TURN")))invalid_seat();
    apply_family_variant(part,table,*row);
    part.name=path_to_utf8(path.stem());
    part.family_table=serialize_family_table({});
    if(gasket)part.user_parameters["INSTALLED"]=part.user_parameter_values["INSTALLED"][""]=std::format("{:.17g}",2*p.reach[0]);
    if(elbow)part.user_parameters["TURN"]=part.user_parameter_values["TURN"][""]=std::format("{:.16g}",p.arc.sweep*180./std::numbers::pi);
    apply_relation_dimensions(part,physical_values(part,{}));
    PartCalculationPolicy policy;policy.reject_errors=true;policy.refresh_physical_properties=true;
    auto result=calculate_part_with_resolved_references(engine,part,nullptr,policy);
    if(result.empty()||!(result.back().volume>0.)||!result.back().calculation_errors.empty())unsupported_elbow();
    apply_relation_parameters(part,part_relation_values(part,result));
    auto& solid=result.back();
    // Independently compare both solved physical seats with the requested
    // stops before publishing either the fitting or the adjacent pieces.
    const auto ports=RelationProgram(part.relations).routing_ports();
    if(ports.size()!=2)invalid_seat();
    const auto arm=elbow?sub(p.first,p.arc.center):Point{};
    const double r=std::sqrt(dot(arm,arm)),s=std::sin(p.arc.sweep),c=std::cos(p.arc.sweep);
    for(int i:{0,1}){
        const auto f=resolve_routing_port(ports[i],solid.mesh.original_references);
        if(!f)invalid_seat();
        const auto target=elbow?(i?Point{0,r*c,r*s}:Point{0,r,0}):Point{0,0,i?2*p.reach[0]:0.};
        if(!elbow&&!gasket&&(!f->clocking||std::abs(f->clocking->x-1.)>1.e-10))invalid_seat();
        const auto dp=sub(f->point,target);
        const auto dn=sub(f->outward,i?Point{0,-s,c}:Point{0,0,-1});
        if(dot(dp,dp)>truss::tolerance_mm*truss::tolerance_mm||dot(dn,dn)>1.e-16)invalid_seat();
    }
    part.save(path,result);
    solid.body_boundaries.clear();solid.body_inputs.clear();
    auto item=assembly::AssemblyDocument::create_part_occurrence(path_to_utf8(path.filename()),part.document_id,path,std::move(solid));
    item.source_name=part.name;
    assembly::capture_part_mass(item,part);
    item.body_color=part.body_color;item.appearance=part_appearance(part);item.face_colors=part.face_colors;
    return item;
}
} // namespace zima::workspace::frame
