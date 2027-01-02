#pragma once
#include <zima/assembly/weld.hpp>
#include <nlohmann/json.hpp>
#include <set>

namespace zima::assembly::detail {
using WeldJson=nlohmann::json;
inline void validate_weld(const Weld& w) {
    const auto& d=w.definition;
    const auto positive=[](double v){return std::isfinite(v)&&v>0;};
    const auto finite=[](kernel::Vec3 v){return std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z);};
    const auto unit=[&](kernel::Vec3 v){return finite(v)&&std::abs(v.x*v.x+v.y*v.y+v.z*v.z-1)<1e-7;};
    if(d.resistance() ? (!d.material.empty()||d.density_kg_m3!=0||w.solid||!std::isfinite(d.spot_x)||
                      !std::isfinite(d.spot_y)||!std::isfinite(d.spot_angle)||
                      (w.spots&&(!w.route||w.spots->size()!=(w.trimmed_spots?0u:d.count)))) :
                     (d.material.empty()||!positive(d.density_kg_m3)||w.spots))
        throw std::invalid_argument("Invalid weld definition.");
    if(d.is_seam()!=!d.seam_sketch.empty()||
       (d.is_seam()&&(!d.full||d.crown!=0||d.count!=1||w.spots||d.to_rim||d.reverse||d.opposite)))
        throw std::invalid_argument("Invalid weld definition.");
    if((d.centred&&(d.resistance()||d.reverse))||w.id.empty()||!positive(d.size)||
       !std::isfinite(d.crown)||(d.is_spot()&&d.crown<0)||!std::isfinite(d.offset)||d.offset<0||
       !positive(d.length)||!positive(d.pitch)||!d.count||d.count>1000||
       d.faces[0].same_part(d.faces[1]))
        throw std::invalid_argument("Invalid weld definition.");
    if(d.limited()&&(!d.full||d.resistance()||(d.kind==WeldDefinition::Kind::Butt&&d.to_rim)))
        throw std::invalid_argument("Invalid weld definition.");
    for(const auto& f:d.end_faces)if(f&&(f->mode<WeldLimit::Mode::TrimToPlane||f->mode>WeldLimit::Mode::Vertex||
                                         f->occurrence.empty()||f->document.empty()||f->owner.empty()||f->key.empty()))
        throw std::invalid_argument("Invalid weld face.");
    for(const auto& f:d.faces)if(f.occurrence.empty()||f.document.empty()||f.owner.empty()||f.key.empty())
        throw std::invalid_argument("Invalid weld face.");
    if((d.blend&&(!d.to_rim||d.kind!=WeldDefinition::Kind::Butt))||
       (d.to_rim&&!d.is_flare()&&!d.is_groove()&&d.kind!=WeldDefinition::Kind::Butt)||d.continuation.size()>999||
       (!d.continuation.empty()&&d.kind!=WeldDefinition::Kind::Fillet&&
        (!d.full||(d.kind!=WeldDefinition::Kind::FlareBevel&&
         !(d.kind==WeldDefinition::Kind::SingleBevel&&d.continuation.size()==1&&
           d.continuation.front()[0]==d.faces[0]&&d.pointed.empty())))))
        throw std::invalid_argument("Invalid weld definition.");
    for(const auto& pair:d.continuation)for(unsigned i=0;i<2;++i) {
        const auto& f=pair[i];
        if(!f.same_part(d.faces[i])||f.document!=d.faces[i].document||f.owner.empty()||f.key.empty())
            throw std::invalid_argument("Invalid weld face.");
    }
    std::set<unsigned> corners;
    for(auto i:d.pointed)if(d.continuation.empty()||i>d.continuation.size()||!corners.insert(i).second)
        throw std::invalid_argument("Invalid weld definition.");
    if(w.route) {
        const auto& r=*w.route;
        for(unsigned i=0;i<2;++i) {
            const auto& plane=r.end_planes[i];
            if((plane&&(!finite(plane->origin)||!unit(plane->normal)))||
               (w.calculated()&&bool(plane)!=bool(d.end_faces[i])))throw std::invalid_argument("Invalid weld route.");
        }
        const auto valid_segment=[&](const WeldRoute& s) {
            return finite(s.start)&&unit(s.tangent)&&unit(s.first)&&unit(s.second)&&positive(s.span)&&
                std::isfinite(s.gap)&&std::isfinite(s.depth)&&std::isfinite(s.limit)&&
                std::isfinite(s.radii[0])&&std::isfinite(s.radii[1])&&s.radii[0]>=0&&s.radii[1]>=0&&
                std::isfinite(s.angle)&&s.angle>=0&&s.angle<=6.2831854&&
                (s.angle==0||(finite(s.centre)&&unit(s.axis)));
        };
        if(!valid_segment(r)||!std::isfinite(r.limit)||r.limit<0||
            (w.calculated()&&(r.following.size()!=d.continuation.size()||
             ((r.closed||r.angle>0)&&(d.kind!=WeldDefinition::Kind::Fillet)))))
            throw std::invalid_argument("Invalid weld route.");
        for(const auto& segment:r.following)if(!valid_segment(segment)||
            (w.calculated()&&d.kind==WeldDefinition::Kind::SingleBevel&&
             (!(segment.limit>0)||segment.slopes[0]!=0||!(segment.slopes[1]>0))))
            throw std::invalid_argument("Invalid weld route.");
        for(double slope:r.slopes)if(!std::isfinite(slope)||slope<0)
            throw std::invalid_argument("Invalid weld route.");
        if(w.calculated()&&d.is_groove()&&(!(r.limit>0)||!(r.slopes[1]>0)||
            (r.slopes[0]>0)!=(d.kind==WeldDefinition::Kind::SingleV)))
            throw std::invalid_argument("Invalid weld route.");
        const auto [ra,rb]=r.radii;
        // An unresolved edit can still own the previous type's repair frame.
        const bool compatible=d.kind==WeldDefinition::Kind::FlareBevel?ra==0&&rb>0:
            d.kind==WeldDefinition::Kind::FlareV?ra>0&&rb>0:
            d.kind==WeldDefinition::Kind::Fillet&&rb>0?ra==0&&r.angle==0&&r.depth<rb:ra==0&&rb==0;
        if(!std::isfinite(ra)||!std::isfinite(rb)||ra<0||rb<0||(ra>0&&rb==0)||
           (w.calculated()&&!compatible))
            throw std::invalid_argument("Invalid weld route.");
        if(!finite(r.start)||!unit(r.tangent)||!unit(r.first)||!unit(r.second)||!positive(r.span)||
            !std::isfinite(r.gap)||!std::isfinite(r.depth)||r.gap<0||r.depth<0)
            throw std::invalid_argument("Invalid weld route.");
    }
    if(w.interface_only&&(!w.route||w.solid||(!d.is_seam()&&(!d.to_rim||d.kind!=WeldDefinition::Kind::Butt))||
        w.route->gap!=0||w.route->outline.empty()||d.crown!=0||!d.full))
        throw std::invalid_argument("Invalid weld definition.");
    if((w.trimmed_solid&&(d.resistance()||!w.route||w.interface_only))||
       (w.trimmed_spots&&(!w.spots||!d.is_spot()||!w.route||
        w.route->outline.empty()!=w.trimmed_spots->empty())))
        throw std::invalid_argument("Invalid weld definition.");
    if(w.trimmed_spots)for(const auto& patch:*w.trimmed_spots)
        if(!positive(patch.area)||patch.brep.empty())throw std::invalid_argument("Invalid weld definition.");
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
        const auto encode_face=[](const WeldFace& f) {
            WeldJson face={{"occurrence",f.occurrence},{"document",f.document},{"owner",f.owner},{"key",f.key}};
            if(!f.pattern_path.empty()) {
                face["version"]=2;
                face["pattern_path"]=f.pattern_path;
            }
            return face;
        };
        for(const auto& f:d.faces)faces.push_back(encode_face(f));
        WeldJson route=nullptr;
        if(w.route) {
            const auto& r=*w.route;
            route={{"start",point(r.start)},{"tangent",point(r.tangent)},{"first",point(r.first)},
                {"second",point(r.second)},{"span",r.span},{"gap",r.gap},{"depth",r.depth}};
            if(d.is_flare()||r.radii[1]>0)route["radii"]=r.radii;
            if(d.kind==WeldDefinition::Kind::Fillet&&r.radii[1]>0)
                route["rib_version"]=1;
            if(r.limit>0)route["limit"]=r.limit;
            if(r.slopes[1]>0)route["slopes"]=r.slopes;
            if(!r.outline.empty()) {
                auto& outline=route["outline"]=WeldJson::array();
                for(const auto& edge:r.outline) {
                    auto line=WeldJson::array();for(const auto& v:edge)line.push_back(point(v));
                    outline.push_back(std::move(line));
                }
            }
            if(!r.following.empty()||r.angle>0) {
                route["closed"]=r.closed;
                route["angle"]=r.angle;route["axis"]=point(r.axis);route["centre"]=point(r.centre);
                route["following"]=WeldJson::array();
                for(const auto& s:r.following) {
                    route["following"].push_back({
                    {"start",point(s.start)},{"tangent",point(s.tangent)},{"first",point(s.first)},
                    {"second",point(s.second)},{"span",s.span},{"angle",s.angle},
                    {"limit",s.limit},{"radii",s.radii},{"gap",s.gap},{"depth",s.depth},
                    {"axis",point(s.axis)},{"centre",point(s.centre)}});
                    if(s.slopes[1]>0)route["following"].back()["slopes"]=s.slopes;
                }
            }
        }
        WeldJson spot=nullptr;
        if(d.is_spot())spot={{"x",d.spot_x},{"y",d.spot_y},{"angle",d.spot_angle},{"resolved",bool(w.spots)}};
        output.push_back({{"id",w.id},{"kind",d.kind==WeldDefinition::Kind::FlareBevel?"flare-bevel":
            d.kind==WeldDefinition::Kind::SingleV?"single-v":d.kind==WeldDefinition::Kind::SingleBevel?"single-bevel":
            d.kind==WeldDefinition::Kind::FlareV?"flare-v":d.is_spot()?"spot":d.is_seam()?"seam":d.kind==WeldDefinition::Kind::Fillet?"fillet":"butt"},
            {"spot",std::move(spot)},
            {"faces",std::move(faces)},{"material",d.material},{"density_kg_m3",d.density_kg_m3},
            {"size",d.size},{"crown",d.crown},{"reverse",d.reverse},{"opposite",d.opposite},{"full",d.full},
            {"offset",d.offset},{"length",d.length},{"pitch",d.pitch},{"count",d.count},{"suppressed",w.suppressed},
            {"route",std::move(route)},{"solid",w.solid?WeldJson(save(*w.solid)):WeldJson(nullptr)}});
        if(d.is_seam())output.back()["seam"]={{"version",1},{"sketch_id",d.seam_sketch}};
        for(unsigned i=0;i<2;++i) {
            const auto& ref=d.end_faces[i];
            const auto* plane=w.route&&w.route->end_planes[i]?&*w.route->end_planes[i]:nullptr;
            if(!ref&&!plane)continue;
            auto& limit=output.back()[i?"end_face":"start_face"];
            limit["version"]=ref&&ref->mode!=WeldLimit::Mode::TrimToPlane?2:1;
            if(ref) {
                limit["reference"]=encode_face(*ref);
                limit["mode"]=int(ref->mode);
            }
            if(plane)limit["plane"]={{"origin",point(plane->origin)},{"normal",point(plane->normal)}};
        }
        if(d.centred)output.back()["centred"]=true;
        if(w.trimmed_solid)output.back()["trimmed_solid"]=true;
        if(w.trimmed_spots) {
            auto& patches=output.back()["trimmed_spots"]=WeldJson::array();
            for(const auto& patch:*w.trimmed_spots)patches.push_back({{"area",patch.area},{"brep",patch.brep}});
        }
        if(w.interface_only)output.back()["interface_only"]=true;
        if(d.blend)output.back()["blend"]=true;
        if(d.to_rim)output.back()["to_rim"]=true;
        if(!d.continuation.empty()) {
            if(d.kind==WeldDefinition::Kind::SingleBevel)output.back()["double_bevel_version"]=1;
            auto& chain=output.back()["continuation"]=WeldJson::array();
            for(const auto& pair:d.continuation) {
                auto row=WeldJson::array();
                for(const auto& f:pair)row.push_back({{"owner",f.owner},{"key",f.key}});
                chain.push_back(std::move(row));
            }
            output.back()["pointed"]=d.pointed;
        }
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
        // Older weld records have no seam source and retain their original meaning.
        if(j.contains("seam")) {
            if(version<83||j.at("kind")!="seam"||j.at("seam").at("version")!=1)
                throw std::invalid_argument("Invalid weld definition.");
            j.at("seam").at("sketch_id").get_to(d.seam_sketch);
        }
        d.kind=version>=83&&j.at("kind")=="seam"?WeldDefinition::Kind::Seam:version>=78&&j.at("kind")=="single-v"?WeldDefinition::Kind::SingleV:
            version>=78&&j.at("kind")=="single-bevel"?WeldDefinition::Kind::SingleBevel:
            version>=77&&j.at("kind")=="flare-bevel"?WeldDefinition::Kind::FlareBevel:
            version>=77&&j.at("kind")=="flare-v"?WeldDefinition::Kind::FlareV:
            j.at("kind")=="spot"?WeldDefinition::Kind::Spot:j.at("kind")=="fillet"?WeldDefinition::Kind::Fillet:j.at("kind")=="butt"?WeldDefinition::Kind::Butt:
            throw std::invalid_argument("Invalid weld definition.");
        if(!j.at("faces").is_array()||j.at("faces").size()!=2)throw std::invalid_argument("Invalid weld face.");
        const auto decode_face=[&](const WeldJson& f) {
            WeldFace face{f.at("occurrence"),f.at("document"),f.at("owner"),f.at("key")};
            // Unversioned faces identify an immediate Part with no suffix.
            if(f.contains("version")||f.contains("pattern_path")) {
                if(version<83||!f.at("version").is_number_integer()||f.at("version")!=2)
                    throw std::invalid_argument("Invalid weld face.");
                auto& suffix=face.pattern_path;
                suffix=f.at("pattern_path").get<std::string>();
                const auto path=InstancePath::decode(suffix);
                if(suffix.empty()||path.occurrence_ids.size()>2||path.encoded()!=suffix)
                    throw std::invalid_argument("Invalid weld face.");
            }
            return face;
        };
        for(unsigned i=0;i<2;++i)d.faces[i]=decode_face(j.at("faces").at(i));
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
        // 77 -> 78. Older welds are one straight run with an explicit size.
        if(version<78&&(j.contains("continuation")||j.contains("pointed")||j.contains("to_rim")||
           j.contains("blend")||j.contains("interface_only")||r.contains("outline")||r.contains("following")||r.contains("limit")||r.contains("angle")||r.contains("closed")))
            throw std::invalid_argument("Invalid weld definition.");
        d.blend=version>=78&&j.value("blend",false);
        w.interface_only=version>=78&&j.value("interface_only",false);
        d.to_rim=version>=78&&j.value("to_rim",false);
        if(j.contains("double_bevel_version")||(j.contains("continuation")&&d.kind==WeldDefinition::Kind::SingleBevel)) {
            if(version<83||d.kind!=WeldDefinition::Kind::SingleBevel||!j.contains("continuation")||
               j.at("double_bevel_version")!=1)throw std::invalid_argument("Invalid weld definition.");
        }
        if(j.contains("continuation")) {
            const auto& chain=j.at("continuation");
            if(!chain.is_array()||chain.empty()||chain.size()>999)throw std::invalid_argument("Invalid weld definition.");
            for(const auto& row:chain) {
                if(!row.is_array()||row.size()!=2)throw std::invalid_argument("Invalid weld face.");
                auto pair=d.faces;
                for(unsigned i=0;i<2;++i) {
                    row.at(i).at("owner").get_to(pair[i].owner);row.at(i).at("key").get_to(pair[i].key);
                }
                d.continuation.push_back(std::move(pair));
            }
            j.at("pointed").get_to(d.pointed);
        }else if(j.contains("pointed"))throw std::invalid_argument("Invalid weld definition.");
        if(!r.is_null())w.route=WeldRoute{vector(r.at("start")),vector(r.at("tangent")),vector(r.at("first")),
            vector(r.at("second")),r.at("span"),r.at("gap"),r.at("depth")};
        for(unsigned i=0;i<2;++i) {
            const auto key=i?"end_face":"start_face";
            if(!j.contains(key))continue;
            const auto& limit=j.at(key);
            if(version<83||!limit.at("version").is_number_integer()||(limit.at("version")!=1&&limit.at("version")!=2)||(!limit.contains("reference")&&!limit.contains("plane")))
                throw std::invalid_argument("Invalid weld face.");
            if(limit.contains("reference")&&limit.at("version")==1&&!limit.contains("mode")) {
                d.end_faces[i].emplace(decode_face(limit.at("reference")));
            } else if(limit.contains("reference")) {
                if(!limit.at("mode").is_number_integer())throw std::invalid_argument("Invalid weld face.");
                const auto mode=limit.at("mode").get<std::int64_t>();
                if(mode<0||mode>int(WeldLimit::Mode::Vertex)||(mode==0)!=(limit.at("version")==1))throw std::invalid_argument("Invalid weld face.");
                d.end_faces[i].emplace(decode_face(limit.at("reference")),WeldLimit::Mode(mode));
            } else if(limit.contains("mode"))throw std::invalid_argument("Invalid weld face.");
            if(limit.contains("plane")) {
                if(!w.route)throw std::invalid_argument("Invalid weld route.");
                const auto& plane=limit.at("plane");
                w.route->end_planes[i]=WeldEndPlane{vector(plane.at("origin")),vector(plane.at("normal"))};
            }
        }
        if(w.route&&version>=78) {
            if(r.contains("rib_version")||(!j.at("solid").is_null()&&d.kind==WeldDefinition::Kind::Fillet&&r.contains("radii"))) {
                if(version<83||d.kind!=WeldDefinition::Kind::Fillet||!r.contains("radii")||
                   r.at("rib_version")!=1)throw std::invalid_argument("Invalid weld route.");
            }
            w.route->limit=r.value("limit",0.);
            if(r.contains("slopes")) {
                if(!r.at("slopes").is_array()||r.at("slopes").size()!=2)throw std::invalid_argument("Invalid weld route.");
                r.at("slopes").get_to(w.route->slopes);
            }
            if(r.contains("outline"))for(const auto& line:r.at("outline")) {
                if(!line.is_array()||line.size()<2)throw std::invalid_argument("Invalid weld route.");
                auto& edge=w.route->outline.emplace_back();
                for(const auto& p:line) {
                    const auto v=vector(p);
                    if(!std::isfinite(v.x)||!std::isfinite(v.y)||!std::isfinite(v.z))throw std::invalid_argument("Invalid weld route.");
                    edge.push_back(v);
                }
            }
            if(r.contains("following")) {
                const auto& segments=r.at("following");
                if(!segments.is_array()||segments.size()>999)throw std::invalid_argument("Invalid weld route.");
                w.route->closed=r.at("closed");w.route->angle=r.at("angle");
                w.route->centre=vector(r.at("centre"));w.route->axis=vector(r.at("axis"));
                for(const auto& s:segments) {
                    WeldRoute segment{vector(s.at("start")),vector(s.at("tangent")),vector(s.at("first")),
                        vector(s.at("second")),s.at("span")};
                    segment.limit=s.at("limit");segment.radii=s.at("radii").get<std::array<double,2>>();
                    segment.gap=s.at("gap");segment.depth=s.at("depth");
                    segment.angle=s.at("angle");segment.centre=vector(s.at("centre"));segment.axis=vector(s.at("axis"));
                    if(s.contains("slopes")) {
                        if(version<83||!s.at("slopes").is_array()||s.at("slopes").size()!=2)
                            throw std::invalid_argument("Invalid weld route.");
                        s.at("slopes").get_to(segment.slopes);
                        if(segment.slopes[0]!=0||!(segment.slopes[1]>0)||!std::isfinite(segment.slopes[1]))
                            throw std::invalid_argument("Invalid weld route.");
                    }
                    w.route->following.push_back(segment);
                }
            }
        }
        if(w.route&&(d.is_flare()||(version>=77&&r.contains("radii")))) {
            if(!r.at("radii").is_array()||r.at("radii").size()!=2)
                throw std::invalid_argument("Invalid weld route.");
            r.at("radii").get_to(w.route->radii);
        } else if(r.contains("radii"))throw std::invalid_argument("Invalid weld route.");
        w.trimmed_solid=version>=88&&j.value("trimmed_solid",false);
        if(!j.at("solid").is_null())w.solid=load(j.at("solid").get<std::string>());
        if(d.is_spot()) {
            const auto& spot=j.at("spot");
            spot.at("x").get_to(d.spot_x);spot.at("y").get_to(d.spot_y);spot.at("angle").get_to(d.spot_angle);
            if(spot.at("resolved").get<bool>()) {
                if(!w.route||w.suppressed)throw std::invalid_argument("Invalid weld route.");
                if(version>=88&&j.contains("trimmed_spots")){
                    auto patches=std::make_shared<std::vector<WeldPatch>>();
                    for(const auto& p:j.at("trimmed_spots"))
                        patches->push_back({0,p.at("area").get<double>(),p.at("brep").get<std::string>()});
                    w.trimmed_spots=std::move(patches);
                    w.spots=std::make_shared<const std::vector<WeldSpot>>();
                }else w.spots=std::make_shared<const std::vector<WeldSpot>>(spot_discs(d,*w.route));
            }
        } else if(j.contains("spot")&&!j.at("spot").is_null())throw std::invalid_argument("Invalid weld definition.");
        validate_weld(w);output.push_back(std::move(w));
    }
    return output;
}
}
