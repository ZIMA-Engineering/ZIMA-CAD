#include <zima/document/mech_spline.hpp>
#include "spline_profile.hpp"
#include <zima/document/part_document.hpp>
#include <zima/document/feature_serialization.hpp>
#include <nlohmann/json.hpp>
#include <algorithm>
#include <cmath>
#include <numbers>
#include <stdexcept>

namespace zima::document {
void PartDocument::validate_mech_splines() const {
    std::map<std::string,std::map<std::string,const HistoryContainer*>> groups;
    for(const auto& item:history) {
        const auto& binding=item.mech_spline_binding;
        if(binding.parent_id.empty()) {
            if(!binding.role.empty())throw std::invalid_argument("Invalid MECH child binding");
            continue;
        }
        const auto* parent=find_container(binding.parent_id);
        if(!parent||parent->feature_kind!=FeatureKind::MechSpline||is_mechanics_compound(item.feature_kind)||
                !item.mech_keyway_binding.parent_id.empty()||!item.sheet_profile_binding.parent_id.empty()||
                body_owner_for_object(parent->id)!=body_owner_for_object(item.id)||parent->suppressed!=item.suppressed||
                !groups[parent->id].emplace(binding.role,&item).second)
            throw std::invalid_argument("Invalid MECH child binding");
    }
    for(const auto& parent:history)if(parent.feature_kind==FeatureKind::MechSpline) {
        validate_mech_spline(parent.mech_spline);validate_feature_parameters(parent.feature);
        if(parent.combine_mode!=CombineMode::Subtract||parent.feature.type!=FeatureType::Modeling||
                parent.feature.result_type!=ProfileResultType::Solid)
            throw std::invalid_argument("Spline must subtract material");
        unsigned extrusions{},rotations{};
        for(std::size_t side=0;side<2;++side) {
            const auto operation=parent.feature.effective_side(side).operation;
            if(operation==FeatureSideOperation::Extrusion)++extrusions;
            else if(operation==FeatureSideOperation::Revolution)++rotations;
            else if(operation!=FeatureSideOperation::None)throw std::invalid_argument("Invalid spline tool sides");
        }
        if(extrusions==0||rotations>1)throw std::invalid_argument("Invalid spline tool sides");
        const auto* body=body_owner_for_object(parent.id);
        if(!body)throw std::invalid_argument("Spline requires an editable Part Body");
        const auto found=groups.find(parent.id);
        if(found==groups.end()&&reference_errors.contains(parent.id))continue;
        if(found==groups.end()||found->second.size()!=2||!found->second.contains("cut")||!found->second.contains("pattern"))
            throw std::invalid_argument("Spline is missing its ordinary tool and pattern");
        const auto& cut=*found->second.at("cut"),pattern=*found->second.at("pattern");
        const auto sketch=std::ranges::find(sketches,cut.feature.sketch_id,&sketcher::Sketch::id);
        if(cut.feature_kind!=FeatureKind::Feature||cut.combine_mode!=CombineMode::Subtract||
                sketch==sketches.end()||sketch->owner_container_id!=cut.id||
                pattern.feature_kind!=FeatureKind::DerivedCopy||pattern.derived_copy.source_ids!=std::vector<std::string>{cut.id}||
                !pattern.derived_copy.pattern||!pattern.derived_copy.pattern->circular||
                (!reference_errors.contains(parent.id)&&pattern.derived_copy.pattern->count!=parent.mech_spline.teeth))
            throw std::invalid_argument("Spline is missing its ordinary tool and pattern");
        auto row=std::ranges::find(body->entries,parent.id,&PartHistoryEntry::id);
        if(row==body->entries.end())throw std::invalid_argument("Invalid MECH child binding");
        const auto begin=static_cast<std::size_t>(row-body->entries.begin());
        for(const auto* child:{&cut,&pattern})
            if(++row==body->entries.end()||row->kind!=PartHistoryKind::Feature||row->id!=child->id)
                throw std::invalid_argument("Invalid MECH child binding");
        if(body->cursor>begin&&body->cursor<begin+3)throw std::invalid_argument("History insertion cannot split a spline");
    }
}

namespace {
constexpr double epsilon=1.e-9;
using spline_profile::Point;
struct Contact { Point center, floor, wall; };

Contact shaft_contact(const MechSplineParameters& p) {
    const double alpha=std::numbers::pi/p.teeth,s=std::sin(alpha),c=std::cos(alpha);
    const double radius=p.minor_diameter/2,offset=p.tooth_width/2+p.root_radius;
    const double center_radius=radius+p.root_radius;
    if(offset>=center_radius)throw std::invalid_argument("Invalid straight-sided spline section");
    const double along=std::sqrt((center_radius-offset)*(center_radius+offset));
    const Point center{-c*offset+s*along,s*offset+c*along};
    if(center.x<=epsilon)throw std::invalid_argument("Spline root fillets overlap");
    return {center,{center.x*radius/center_radius,center.y*radius/center_radius},
        {center.x+c*p.root_radius,center.y-s*p.root_radius}};
}

Contact hub_contact(const MechSplineParameters& p) {
    const double radius=p.major_diameter/2,center_radius=radius-p.root_radius;
    const double x=p.tooth_width/2-p.root_radius;
    if(x<=epsilon||center_radius<=x)throw std::invalid_argument("Spline root fillets overlap");
    const Point center{x,std::sqrt((center_radius-x)*(center_radius+x))};
    return {center,{center.x*radius/center_radius,center.y*radius/center_radius},
        {p.tooth_width/2,center.y}};
}

// Cubic Hermite spans use the analytic endpoint derivatives. The fourth
// derivative has norm rb*sqrt(9+t^2), so the positional error is bounded
// by max|f''''| h^4 / 384, independently of display tessellation.
void add_involute(sketcher::Sketch& sketch,const std::string& side,const std::string& start,
        const spline_profile::Flank& profile,const spline_profile::Flank::Section& section,int mirror) {
    constexpr double tolerance=1.e-8; // mm
    const double t0=section.start_roll,t1=section.end_roll;
    const double bound=profile.base*std::hypot(3.,std::max(t0,t1));
    const double spans=std::ceil(std::abs(t1-t0)*std::pow(bound/(384*tolerance),.25));
    if(!(spans>=1&&spans<=1.e5))throw std::invalid_argument(spline_profile::invalid);
    const auto count=static_cast<unsigned>(spans);
    const double h=(t1-t0)/count;
    sketcher::SketchBSpline spline;
    const auto prefix=sketch.id+":"+side+"-";
    spline.id=prefix+"flank";spline.degree=3;
    spline.control_point_ids.push_back(sketch.id+":"+start);
    const auto pole=[&](Point p) {
        const auto id=spline.id+":pole:"+std::to_string(spline.control_point_ids.size());
        sketch.points.push_back({id,mirror*p.x,p.y,true,true});
        spline.control_point_ids.push_back(id);
    };
    for(unsigned i=0;i<count;++i) {
        const double a=t0+i*h,b=t0+(i+1)*h;
        spline.knots.insert(spline.knots.end(),i?3:4,double(i)/count);
        pole(profile.at(a)+profile.derivative(a)*(h/3));
        pole(profile.at(b)-profile.derivative(b)*(h/3));
        if(i+1<count)pole(profile.at(b));
    }
    spline.control_point_ids.push_back(prefix+"tip");
    spline.knots.insert(spline.knots.end(),4,1.);
    spline.weights.assign(spline.control_point_ids.size(),1.);
    sketch.bsplines.push_back(std::move(spline));
}

spline_profile::Flank tooth_flank(const MechSplineParameters& p) {
    const bool fine=p.catalogue=="fine-involute"||p.catalogue=="custom-fine-involute";
    const double beta=fine&&p.internal?
        spline_size("fine-involute",p.row).beta_degrees*std::numbers::pi/180:0.;
    return {p,beta};
}
}

void validate_mech_spline(const MechSplineParameters& p) {
    if(p.support_diameter&&(!std::isfinite(*p.support_diameter)||*p.support_diameter<=epsilon||*p.support_diameter>1.e6))
        throw std::invalid_argument("Spline dimensions must be positive and finite");
    if(p.teeth<3||p.teeth>100)
        throw std::invalid_argument("Spline tooth count must be between 3 and 100");
    for(const double value:{p.minor_diameter,p.major_diameter,p.tooth_width,p.cutter_radius})
        if(!std::isfinite(value)||value<=epsilon||value>1.e6)
            throw std::invalid_argument("Spline dimensions must be positive and finite");
    if(!std::isfinite(p.root_radius)||p.root_radius<0||p.minor_diameter>=p.major_diameter||
            p.tooth_width>=p.minor_diameter||!std::isfinite(p.tool_offset)||p.tool_offset<0||p.tool_offset>1.e6)
        throw std::invalid_argument(spline_family(p.catalogue)==SplineFamily::Straight?
            "Invalid straight-sided spline section":spline_profile::invalid);
    if(spline_family(p.catalogue)!=SplineFamily::Straight) {
        if(p.row.empty()&&!custom_spline(p.catalogue))return; // Unresolved catalogue selection.
        const auto section=tooth_flank(p).section(p.root_radius);
        if(section.center.x < -epsilon)throw std::invalid_argument("Spline root fillets overlap");
        // A straight cutter can pass the tooth apex at a nominal bore
        // before its A11 allowance. The two flanks must still leave a tooth
        // at the root. Reject crossed involutes or a lost working flank.
        const auto half_pitch=std::numbers::pi/p.teeth;
        const bool straight_hub=p.internal&&(p.catalogue=="fine"||p.catalogue=="custom-fine");
        if(std::atan2(section.wall.x,section.wall.y)>=half_pitch||
           (!straight_hub&&std::atan2(section.end.x,section.end.y)>=half_pitch))
            throw std::invalid_argument(spline_profile::invalid);
    } else if(p.internal)static_cast<void>(hub_contact(p));
    else static_cast<void>(shaft_contact(p));
}

nlohmann::json serialize_mech_spline(const MechSplineParameters& p) {
    validate_mech_spline(p);
    nlohmann::json result={{"version",1},{"teeth",p.teeth},{"minor_diameter",p.minor_diameter},
        {"major_diameter",p.major_diameter},{"tooth_width",p.tooth_width},{"root_radius",p.root_radius},
        {"cutter_radius",p.cutter_radius},{"tool_offset",p.tool_offset},{"internal",p.internal},
        {"catalogue",p.catalogue},{"row",p.row},{"trim_runout",p.trim_runout}};
    if(p.support_diameter)result["support_diameter"]=*p.support_diameter;
    return result;
}
MechSplineParameters load_mech_spline(const nlohmann::json& j) {
    if(j.at("version")!=1)throw std::invalid_argument("Unsupported straight-sided spline definition");
    MechSplineParameters p;
#define READ(field) j.at(#field).get_to(p.field)
    READ(teeth);READ(minor_diameter);READ(major_diameter);READ(tooth_width);READ(root_radius);
    READ(cutter_radius);READ(tool_offset);READ(internal);READ(catalogue);READ(row);
#undef READ
    // The optional bound must be explicit in a saved definition. Its absence
    // means an unbounded authored tool; creation supplies the enabled default.
    p.trim_runout=j.value("trim_runout",false);
    if(j.contains("support_diameter"))p.support_diameter=j.at("support_diameter").get<double>();
    validate_mech_spline(p);return p;
}

sketcher::Sketch spline_tool_section(const std::string& owner,const MechSplineParameters& p) {
    validate_mech_spline(p);
    if(owner.empty())throw std::invalid_argument("Spline tool owner is missing");
    if(!custom_spline(p.catalogue)&&p.row.empty())
        throw std::invalid_argument("Spline catalogue size is unavailable");
    auto result=sketcher::Sketch::create_default();
    result.id=owner+":spline-tool";result.owner_container_id=owner;result.plane_auto=false;
    const auto id=[&](const std::string& role){return result.id+":"+role;};
    const auto point=[&](const std::string& role,Point value,bool construction=false) {
        result.points.push_back({id(role),value.x,value.y,false,construction});return id(role);
    };
    const auto line=[&](const std::string& role,const std::string& a,const std::string& b,bool construction=false) {
        result.segments.push_back({id(role),id(a),id(b),construction,construction});
    };
    const auto arc=[&](const std::string& role,const std::string& center,
            std::string first,std::string last,double radius,bool reverse=false) {
        if(reverse)std::swap(first,last);
        const auto c=result.find_point(id(center)),a=result.find_point(id(first)),b=result.find_point(id(last));
        const double start=std::atan2(a->y-c->y,a->x-c->x);
        double end=std::atan2(b->y-c->y,b->x-c->x);
        while(end<=start)end+=2*std::numbers::pi;
        result.arcs.push_back({id(role),id(center),id(first),id(last),radius,start,end});
    };
    const double floor_radius=(p.internal?p.major_diameter:p.minor_diameter)/2;
    static_cast<void>(point("shaft-center",{},true));
    if(spline_family(p.catalogue)!=SplineFamily::Straight) {
        const auto profile=tooth_flank(p);
        const auto section=profile.section(p.root_radius);
        const bool shared=std::abs(section.center.x)<=epsilon;
        if(shared)point("root-center",{0.,section.center.y},true);
        for(int sign:{-1,1}) {
            const std::string side=sign<0?"left":"right";
            const auto mirror=[&](Point v){return Point{sign*v.x,v.y};};
            const auto start=side+(p.root_radius>0?"-wall":"-floor");
            point(start,mirror(section.wall));
            if(!shared&&p.root_radius>0) {
                point(side+"-floor",mirror(section.foot));
                point(side+"-fillet-center",mirror(section.center),true);
                arc(side+"-root-fillet",side+"-fillet-center",side+"-floor",start,
                    p.root_radius,p.internal?sign>0:sign<0);
            }
            point(side+"-tip",mirror(section.end));
            if(profile.base>0)add_involute(result,side,start,profile,section,sign);
            else line(side+"-flank",start,side+"-tip");
            // A radial continuation crosses the stock without changing the
            // tooth profile when the tool is extended across a shoulder.
            const double scale=p.internal?.9:(profile.tip+p.tool_offset)/section.end.y;
            point(side+"-mouth",mirror(section.end*scale));
            line(side+"-exit",side+"-tip",side+"-mouth");
        }
        if(shared)arc("floor","root-center","left-wall","right-wall",p.root_radius,p.internal);
        else arc("floor","shaft-center","right-floor","left-floor",floor_radius);
    } else {
        const auto contact=p.internal?hub_contact(p):shaft_contact(p);
        for(const int sign:{-1,1}) {
            const std::string side=sign<0?"left":"right";
            const auto mirrored=[&](Point value){return Point{sign*value.x,value.y};};
            static_cast<void>(point(side+"-floor",mirrored(contact.floor)));
            if(p.root_radius>0) {
                static_cast<void>(point(side+"-fillet-center",mirrored(contact.center),true));
                static_cast<void>(point(side+"-wall",mirrored(contact.wall)));
                arc(side+"-root-fillet",side+"-fillet-center",side+"-floor",side+"-wall",
                    p.root_radius,p.internal?sign>0:sign<0);
            }
            const double alpha=std::numbers::pi/p.teeth;
            const double reach=p.major_diameter/2+p.tool_offset;
            const Point mouth=p.internal?Point{sign*p.tooth_width/2,0}:
                Point{sign*(reach*std::tan(alpha)-p.tooth_width/(2*std::cos(alpha))),reach};
            if(!p.internal&&mouth.y<=contact.wall.y+epsilon)
                throw std::invalid_argument("Spline cutter does not reach beyond its root fillet");
            static_cast<void>(point(side+"-mouth",mouth));
            line(side+"-flank",side+(p.root_radius>0?"-wall":"-floor"),side+"-mouth");
        }
        arc("floor","shaft-center","right-floor","left-floor",floor_radius);
    }
    line("mouth","left-mouth","right-mouth");
    // One axis serves either ordinary rotary side. Positive tool radius is
    // the exact radial distance from the floor tip to this axis.
    const double axis_y=floor_radius+(p.internal?-p.cutter_radius:p.cutter_radius);
    const double axis_sign=p.internal?1.:-1.;
    static_cast<void>(point("runout-axis-first",{-axis_sign,axis_y},true));
    static_cast<void>(point("runout-axis-last",{axis_sign,axis_y},true));
    line("runout-axis","runout-axis-first","runout-axis-last",true);
    result.validate();return result;
}
} // namespace zima::document
