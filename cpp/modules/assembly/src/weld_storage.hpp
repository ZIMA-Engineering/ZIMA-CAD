#pragma once
#include <zima/assembly/weld.hpp>
#include <nlohmann/json.hpp>

namespace zima::assembly::detail {
using WeldJson=nlohmann::json;
inline void validate_weld(const Weld& w) {
    const auto& d=w.definition;
    const auto positive=[](double v){return std::isfinite(v)&&v>0;};
    const auto finite=[](kernel::Vec3 v){return std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z);};
    const auto unit=[&](kernel::Vec3 v){return finite(v)&&std::abs(v.x*v.x+v.y*v.y+v.z*v.z-1)<1e-7;};
    if(d.is_spot() ? (!d.material.empty()||d.density_kg_m3!=0||w.solid||!std::isfinite(d.spot_x)||
                      !std::isfinite(d.spot_y)||!std::isfinite(d.spot_angle)||
                      (w.spots&&(!w.route||w.spots->size()!=d.count))) :
                     (d.material.empty()||!positive(d.density_kg_m3)||w.spots))
        throw std::invalid_argument("Invalid weld definition.");
    if((d.centred&&(d.is_spot()||d.reverse))||w.id.empty()||!positive(d.size)||
       !std::isfinite(d.crown)||(d.is_spot()&&d.crown<0)||!std::isfinite(d.offset)||d.offset<0||
       !positive(d.length)||!positive(d.pitch)||!d.count||d.count>1000||
       d.faces[0].occurrence==d.faces[1].occurrence)
        throw std::invalid_argument("Invalid weld definition.");
    for(const auto& f:d.faces)if(f.occurrence.empty()||f.document.empty()||f.owner.empty()||f.key.empty())
        throw std::invalid_argument("Invalid weld face.");
    if(w.route) {
        const auto& r=*w.route;
        const auto [ra,rb]=r.radii;
        // An unresolved edit can still own the previous type's repair frame.
        const bool compatible=d.kind==WeldDefinition::Kind::FlareBevel?ra==0&&rb>0:
            d.kind==WeldDefinition::Kind::FlareV?ra>0&&rb>0:ra==0&&rb==0;
        if(!std::isfinite(ra)||!std::isfinite(rb)||ra<0||rb<0||(ra>0&&rb==0)||
           (w.calculated()&&!compatible))
            throw std::invalid_argument("Invalid weld route.");
        if(!finite(r.start)||!unit(r.tangent)||!unit(r.first)||!unit(r.second)||!positive(r.span)||
            !std::isfinite(r.gap)||!std::isfinite(r.depth)||r.gap<0||r.depth<0)
            throw std::invalid_argument("Invalid weld route.");
    }
    if(w.solid) {
        const auto& body=w.solid->get();
        if(!w.route||!body.physical_properties_current||!positive(body.volume)||body.kernel_shape.empty()||
           !std::isfinite(w.mass_kg())||!body.has_solid())
            throw std::invalid_argument("Invalid weld solid.");
    }
}
template<class GeometryId>
WeldJson save_welds(const std::vector<Weld>& welds,GeometryId save) {
    auto output=WeldJson::array();
    const auto point=[](kernel::Vec3 p){return WeldJson::array({p.x,p.y,p.z});};
    for(const auto& w:welds) {
        validate_weld(w);
        const auto& d=w.definition;
        auto faces=WeldJson::array();
        for(const auto& f:d.faces)faces.push_back({{"occurrence",f.occurrence},{"document",f.document},{"owner",f.owner},{"key",f.key}});
        WeldJson route=nullptr;
        if(w.route) {
            const auto& r=*w.route;
            route={{"start",point(r.start)},{"tangent",point(r.tangent)},{"first",point(r.first)},
                {"second",point(r.second)},{"span",r.span},{"gap",r.gap},{"depth",r.depth}};
            if(d.is_flare()||r.radii[1]>0)route["radii"]=r.radii;
        }
        WeldJson spot=nullptr;
        if(d.is_spot())spot={{"x",d.spot_x},{"y",d.spot_y},{"angle",d.spot_angle},{"resolved",bool(w.spots)}};
        output.push_back({{"id",w.id},{"kind",d.kind==WeldDefinition::Kind::FlareBevel?"flare-bevel":
            d.kind==WeldDefinition::Kind::FlareV?"flare-v":d.is_spot()?"spot":d.kind==WeldDefinition::Kind::Fillet?"fillet":"butt"},
            {"spot",std::move(spot)},
            {"faces",std::move(faces)},{"material",d.material},{"density_kg_m3",d.density_kg_m3},
            {"size",d.size},{"crown",d.crown},{"reverse",d.reverse},{"opposite",d.opposite},{"full",d.full},
            {"offset",d.offset},{"length",d.length},{"pitch",d.pitch},{"count",d.count},{"suppressed",w.suppressed},
            {"route",std::move(route)},{"solid",w.solid?WeldJson(save(*w.solid)):WeldJson(nullptr)}});
        if(d.centred)output.back()["centred"]=true;
    }
    return output;
}
template<class Load>
std::vector<Weld> load_welds(const WeldJson& array,int version,Load load) {
    std::vector<Weld> output;
    const auto vector=[](const WeldJson& p){
        if(!p.is_array()||p.size()!=3)throw std::invalid_argument("Invalid weld route.");
        return kernel::Vec3{p.at(0),p.at(1),p.at(2)};
    };
    for(const auto& j:array) {
        Weld w;auto& d=w.definition;
        j.at("id").get_to(w.id);j.at("suppressed").get_to(w.suppressed);
        d.kind=version>=77&&j.at("kind")=="flare-bevel"?WeldDefinition::Kind::FlareBevel:
            version>=77&&j.at("kind")=="flare-v"?WeldDefinition::Kind::FlareV:
            j.at("kind")=="spot"?WeldDefinition::Kind::Spot:j.at("kind")=="fillet"?WeldDefinition::Kind::Fillet:j.at("kind")=="butt"?WeldDefinition::Kind::Butt:
            throw std::invalid_argument("Invalid weld definition.");
        if(!j.at("faces").is_array()||j.at("faces").size()!=2)throw std::invalid_argument("Invalid weld face.");
        for(unsigned i=0;i<2;++i) {
            const auto& f=j.at("faces").at(i);
            d.faces[i]={f.at("occurrence"),f.at("document"),f.at("owner"),f.at("key")};
        }
        if(!j.at("count").is_number_integer()||j.at("count")<1||j.at("count")>1000)
            throw std::invalid_argument("Invalid weld definition.");
        j.at("material").get_to(d.material);j.at("density_kg_m3").get_to(d.density_kg_m3);
        j.at("size").get_to(d.size);j.at("crown").get_to(d.crown);
        // 66..76 stored only nonnegative reinforcement. Its magnitude,
        // frame and calculated deposit convert unchanged to a signed cap.
        if(version<77&&d.crown<0)throw std::invalid_argument("Invalid weld definition.");
        d.centred=j.value("centred",false);
        j.at("reverse").get_to(d.reverse);j.at("opposite").get_to(d.opposite);j.at("full").get_to(d.full);
        j.at("offset").get_to(d.offset);j.at("length").get_to(d.length);j.at("pitch").get_to(d.pitch);j.at("count").get_to(d.count);
        const auto& r=j.at("route");
        if(!r.is_null())w.route=WeldRoute{vector(r.at("start")),vector(r.at("tangent")),vector(r.at("first")),
            vector(r.at("second")),r.at("span"),r.at("gap"),r.at("depth")};
        if(w.route&&(d.is_flare()||(version>=77&&r.contains("radii")))) {
            if(!r.at("radii").is_array()||r.at("radii").size()!=2)
                throw std::invalid_argument("Invalid weld route.");
            r.at("radii").get_to(w.route->radii);
        } else if(r.contains("radii"))throw std::invalid_argument("Invalid weld route.");
        if(!j.at("solid").is_null())w.solid=load(j.at("solid").get<std::string>());
        if(d.is_spot()) {
            const auto& spot=j.at("spot");
            spot.at("x").get_to(d.spot_x);spot.at("y").get_to(d.spot_y);spot.at("angle").get_to(d.spot_angle);
            if(spot.at("resolved").get<bool>()) {
                if(!w.route||w.suppressed)throw std::invalid_argument("Invalid weld route.");
                w.spots=std::make_shared<const std::vector<WeldSpot>>(spot_discs(d,*w.route));
            }
        } else if(j.contains("spot")&&!j.at("spot").is_null())throw std::invalid_argument("Invalid weld definition.");
        validate_weld(w);output.push_back(std::move(w));
    }
    return output;
}
}
