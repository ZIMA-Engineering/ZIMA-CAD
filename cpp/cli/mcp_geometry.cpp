// SPDX-License-Identifier: GPL-3.0-or-later
#include "mcp_automation.hpp"
#include <zima/kernel/calculated_body_shape.hpp>
#include <BRepBndLib.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <BRep_Tool.hxx>
#include <BOPAlgo_ArgumentAnalyzer.hxx>
#include <Bnd_Box.hxx>
#include <GProp_GProps.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Edge.hxx>
#include <TopoDS_Face.hxx>
#include <TopExp.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS_Vertex.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <BRepAdaptor_Curve.hxx>
#include <BRepBuilderAPI_MakeVertex.hxx>
#include <BRepExtrema_DistShapeShape.hxx>
#include <gp_Lin.hxx>
#include <zima/kernel/calculated_topology.hpp>
#include <TopExp_Explorer.hxx>
#include <cmath>
#include <zima/document/physical_properties.hpp>
#include <set>
#include <zima/kernel/boolean_face_ancestry.hpp>
#include <zima/workspace/reference_sources.hpp>

namespace zima::cli {
using Json=McpJson;
Json measure_model(const workspace::Workspace& ws,const Json& opt) {
    const auto id=ws.active_document_id();
    const auto* part=ws.open_part(id);
    if(!part)throw std::invalid_argument("part_required");
    auto level=opt.value("level","standard");
    if(level!="quick"&&level!="standard"&&level!="deep")throw std::invalid_argument("invalid_level");
    const auto& packets=part->session.calculated_boundaries();
    Json result={{"level",level},{"valid",true},{"errors",Json::object()},{"warnings",Json::array()},
        {"failed_features",0},{"bodies",0},{"revision",part->session.revision()},{"document",id}};
    if(!packets.empty()){
        const auto& body=packets.back();
        result["errors"]=body.calculation_errors;
        result["failed_features"]=body.calculation_errors.size();
        if(body.invalid_imported_geometry)result["errors"]["import"]="invalid_geometry";
        result["valid"]=result["errors"].empty();
        result["bodies"]=body.body_outputs.size();
        if(level=="quick"){
            if(body.physical_properties_current){
                result["volume_mm3"]=body.volume;
                result["area_mm2"]=body.surface_area;
                if(auto mass=document::part_result_mass_kg(part->session.document(),body))result["mass_kg"]=*mass;
            }
            return result;
        }
    }
    int solids=0;
    double volume=0,area=0;
    Bnd_Box box;
    if(!packets.empty()&&!packets.back().kernel_shape.empty()){
        const auto shape=kernel::read_calculated_body_shape(packets.back());
        if(!BRepCheck_Analyzer(shape).IsValid())result["errors"]["brep"]="invalid_shape";
        BRepBndLib::AddOptimal(shape,box,false,false);
        for(TopExp_Explorer it(shape,TopAbs_SOLID);it.More();it.Next()){
            ++solids;
            GProp_GProps v;
            BRepGProp::VolumeProperties(it.Current(),v,1e-8,true);
            if(!std::isfinite(v.Mass())||v.Mass()<=0)result["errors"]["solid"]="nonpositive_volume";
            volume+=v.Mass();
            for(TopExp_Explorer sh(it.Current(),TopAbs_SHELL);sh.More();sh.Next())
                if(!BRep_Tool::IsClosed(sh.Current()))result["errors"]["shell"]="open_shell";
        }
        GProp_GProps a;
        BRepGProp::SurfaceProperties(shape,a,1e-8);
        area=a.Mass();
        if(level=="deep"){
            double tolerance=0;
            int degenerate=0;
            for(TopExp_Explorer it(shape,TopAbs_EDGE);it.More();it.Next()){
                const auto edge=TopoDS::Edge(it.Current());
                tolerance=std::max(tolerance,BRep_Tool::Tolerance(edge));
                if(BRep_Tool::Degenerated(edge))++degenerate;
            }
            result["max_edge_tolerance_mm"]=tolerance;
            result["degenerate_edges"]=degenerate;
            if(tolerance>opt.value("max_tolerance_mm",0.01))result["warnings"].push_back("edge_tolerance");
            BOPAlgo_ArgumentAnalyzer analyzer;
            analyzer.SetShape1(shape);
            analyzer.SelfInterMode()=true;
            analyzer.Perform();
            if(analyzer.HasErrors())result["errors"]["intersections"]="analysis_failed";
            else if(analyzer.HasFaulty())result["errors"]["intersections"]="self_intersection";
        }
    }
    if(!box.IsVoid()){
        double x,y,z,X,Y,Z;box.Get(x,y,z,X,Y,Z);
        result["bounding_box_mm"]={X-x,Y-y,Z-z};
    }
    result["valid"]=result["errors"].empty();
    result["solid_count"]=solids;
    result["volume_mm3"]=volume;
    result["area_mm2"]=area;
    if(!packets.empty()&&part->session.document().body_history.has_material_overrides()) {
        if(auto mass=document::part_result_mass_kg(part->session.document(),packets.back()))result["mass_kg"]=*mass;
    } else if(auto rho=document::material_density_kg_mm3(part->session.document()))result["mass_kg"]=*rho*volume;
    return result;
}
Json check_expectations(const Json& model,const Json& expect){
    if(!expect.is_object())throw std::invalid_argument("invalid_expectation");
    Json errors=Json::array();
    const auto vt=expect.value("volume_tolerance_mm3",1e-6);
    const auto bt=expect.value("tolerance_mm",1e-6);
    if(vt<0||bt<0)throw std::invalid_argument("negative_tolerance");
    for(auto& [key,v]:expect.items()){
        if(key=="volume_tolerance_mm3"||key=="tolerance_mm")continue;
        if(!model.contains(key))throw std::invalid_argument("unknown_or_unavailable_expectation");
        const auto& actual=model.at(key);
        bool match=false;
        if(key=="volume_mm3")match=std::abs(v.get<double>()-actual.get<double>())<=vt;
        else if(key=="bounding_box_mm"){
            if(!v.is_array()||v.size()!=3)throw std::invalid_argument("invalid_bounds");
            match=true;
            for(int i=0;i<3;++i)if(std::abs(v.at(i).get<double>()-actual.at(i).get<double>())>bt)match=false;
        }else if(key=="valid"||key=="solid_count"||key=="failed_features"||key=="bodies")match=actual==v;
        else throw std::invalid_argument("unsupported_expectation");
        if(!match)errors.push_back(key);
    }
    return errors;
}

namespace {
template<class Point> Json xyz(const Point& p){return {p.X(),p.Y(),p.Z()};}
template<class Ref> Json token(const Ref& ref){
    return {{"owner",ref.owner_id},{"key",ref.semantic_key},{"instance_path",ref.instance_path.get()}};
}
void surface_properties(Json& item,const TopoDS_Face& face){
    BRepAdaptor_Surface s(face);
    auto radial=[&](auto v,const char* type){
        item["type"]=type;
        item["axis"]=xyz(v.Axis().Direction());
        item["origin"]=xyz(v.Location());
    };
    switch(s.GetType()){
    case GeomAbs_Plane:{
        auto plane=s.Plane();radial(plane,"plane");
        auto normal=plane.Axis().Direction();
        if(face.Orientation()==TopAbs_REVERSED)normal.Reverse();
        item["normal"]=xyz(normal);
        break;
    }
    case GeomAbs_Cylinder:radial(s.Cylinder(),"cylinder");item["radius_mm"]=s.Cylinder().Radius();break;
    case GeomAbs_Cone:radial(s.Cone(),"cone");item["semi_angle_rad"]=s.Cone().SemiAngle();break;
    case GeomAbs_Torus:radial(s.Torus(),"torus");item["radius_mm"]=s.Torus().MajorRadius();item["minor_radius_mm"]=s.Torus().MinorRadius();break;
    case GeomAbs_Sphere:item["type"]="sphere";item["origin"]=xyz(s.Sphere().Location());item["radius_mm"]=s.Sphere().Radius();break;
    default:item["type"]="parametric";break;
    }
    GProp_GProps g;
    BRepGProp::SurfaceProperties(face,g,1.e-8);
    item["area_mm2"]=g.Mass();
    item["centroid"]=xyz(g.CentreOfMass());
}
void curve_properties(Json& item,const TopoDS_Edge& edge){
    if(BRep_Tool::Degenerated(edge)){item["type"]="degenerate";return;}
    BRepAdaptor_Curve c(edge);
    const auto a=c.Value(c.FirstParameter()),b=c.Value(c.LastParameter());
    item["start"]=xyz(edge.Orientation()==TopAbs_REVERSED?b:a);
    item["end"]=xyz(edge.Orientation()==TopAbs_REVERSED?a:b);
    if(c.GetType()==GeomAbs_Line){
        item["type"]="line";item["direction"]=xyz(c.Line().Direction());
    }else if(c.GetType()==GeomAbs_Circle){
        item["type"]="circle";item["radius_mm"]=c.Circle().Radius();
        item["origin"]=xyz(c.Circle().Location());item["axis"]=xyz(c.Circle().Axis().Direction());
    }else item["type"]=c.GetType()==GeomAbs_BSplineCurve?"bspline":"curve";
    GProp_GProps g;BRepGProp::LinearProperties(edge,g);
    item["length_mm"]=g.Mass();item["centroid"]=xyz(g.CentreOfMass());
}
gp_XYZ coord(const Json& p){
    if(!p.is_array()||p.size()!=3)throw std::invalid_argument("invalid_vector");
    return {p.at(0).get<double>(),p.at(1).get<double>(),p.at(2).get<double>()};
}
bool matches(const Json& item,const Json& q){
    const auto tol=q.value("tolerance_mm",1e-6);
    if(tol<0)throw std::invalid_argument("invalid_tolerance");
    for(auto key:{"type"})if(q.contains(key)&&(!item.contains(key)||item.at(key)!=q.at(key)))return false;
    for(auto key:{"normal","axis","direction"}){
        if(!q.contains(key))continue;
        if(!item.contains(key))return false;
        const gp_Dir lhs(coord(item.at(key))),rhs(coord(q.at(key)));
        if(std::string_view(key)=="normal"?!lhs.IsEqual(rhs,1e-7):!lhs.IsParallel(rhs,1e-7))return false;
    }
    if(q.contains("axis_point")){
        if(!q.contains("axis")||!item.contains("origin"))throw std::invalid_argument("axis_required");
        if(gp_Lin(gp_Pnt(coord(item.at("origin"))),gp_Dir(coord(q.at("axis")))).Distance(gp_Pnt(coord(q.at("axis_point"))))>tol)return false;
    }
    for(auto key:{"diameter_mm","radius_mm"})
        if(q.contains(key)&&(!item.contains("radius_mm")||
            std::abs(item.at("radius_mm").get<double>()*(std::string_view(key)=="diameter_mm"?2:1)-q.at(key).get<double>())>tol))return false;
    if(q.contains("min_length_mm")&&item.value("length_mm",-1.)<q.at("min_length_mm").get<double>())return false;
    return true;
}
}
Json query_topology(const workspace::Workspace& ws,const Json& q){
    const auto* part=ws.open_part(ws.active_document_id());
    if(!part)throw std::invalid_argument("part_required");
    auto& packets=part->session.calculated_boundaries();
    if(packets.empty())throw std::invalid_argument("missing_calculation");
    const auto index=q.value("boundary",packets.size()-1);
    const auto& body=packets.at(index);
    const auto kind=q.value("kind","face");
    if(kind!="edge"&&kind!="face")throw std::invalid_argument("invalid_kind");
    // The operation may measure an exact result fragment. Only a separate
    // lookup in the persisted original packets authorizes a modelling reference.
    using Identity=std::tuple<std::string,std::string,std::string>;
    std::set<Identity> original_faces,original_edges;
    workspace::visit_original_references(ws,ws.active_document_id(),[&](const auto& source,const auto& frame){
        for(const auto& f:source.triangle_references)
            if(f.valid())original_faces.emplace(f.owner_id,f.semantic_key,frame.path(f.instance_path));
        for(const auto& e:source.edges)
            if(e.reference.valid())original_edges.emplace(e.reference.owner_id,e.reference.semantic_key,frame.path(e.reference.instance_path));
        return true;
    });
    auto binding=[&](const auto& ref,bool face){
        auto owner=ref.owner_id,key=ref.semantic_key;
        const auto& path=ref.instance_path.get();
        if(face)while(auto parent=kernel::boolean_face_parent(key)){
            owner=std::move(parent->first);
            key=std::move(parent->second);
        }
        Json source=nullptr;
        if((face?original_faces:original_edges).contains({owner,key,path}))
            source={{"kind",face?"face":"edge"},{"owner",owner},{"key",key},{"instance_path",path}};
        return Json{{"fragment",token(ref)},{"native_reference",source}};
    };
    Json rows=Json::array();
    auto visit=[&](const kernel::BodyResult& b,const std::string& id){
        const auto bound=kernel::calculated_topology(b);
        // Archive aliases can have an independent orientation. The outward
        // normal must use the face as it occurs in the resulting shell.
        TopTools_IndexedMapOfShape oriented;
        TopExp::MapShapes(bound.shape,TopAbs_FACE,oriented);
        auto add=[&](const auto& pair){
            const auto& [shape,ref]=pair;
            Json item=binding(ref,kind=="face");
            auto& source=item.at("native_reference");
            for(auto key:{"owner","key","instance_path"})
                if(q.contains(key)&&(source.is_null()||q.at(key)!=source.at(key)))return;
            if(q.contains("fragment")&&q.at("fragment")!=item.at("fragment"))return;
            item["body"]=id;item["kind"]=kind;
            if(kind=="face")surface_properties(item,TopoDS::Face(oriented.FindKey(oriented.FindIndex(shape))));
            else curve_properties(item,TopoDS::Edge(shape));
            if(!matches(item,q))return;
            if(q.contains("nearest")){
                auto p=gp_Pnt(coord(q.at("nearest")));
                BRepExtrema_DistShapeShape distance(BRepBuilderAPI_MakeVertex(p).Vertex(),shape);
                if(!distance.IsDone())throw std::invalid_argument("distance_unavailable");
                item["distance_mm"]=distance.Value();
            }
            if(q.value("adjacent",false)){
                item["edges"]=Json::array();item["faces"]=Json::array();
                for(const auto& [edge,e]:bound.edges){
                    bool member=kind=="edge"&&edge.IsSame(shape);
                    if(kind=="face")for(TopExp_Explorer it(shape,TopAbs_EDGE);it.More();it.Next())if(edge.IsSame(it.Current())){member=true;break;}
                    if(!member)continue;
                    if(kind=="face")item["edges"].push_back(binding(e,false));
                    for(const auto& [face,f]:bound.faces)if(!shape.IsSame(face)){
                        for(TopExp_Explorer it(face,TopAbs_EDGE);it.More();it.Next())if(it.Current().IsSame(edge)){
                            auto neighbor=binding(f,true);
                            if(std::ranges::find(item["faces"],neighbor)==item["faces"].end())item["faces"].push_back(std::move(neighbor));
                            break;
                        }
                    }
                }
            }
            rows.push_back(std::move(item));
        };
        if(kind=="face"){for(auto& x:bound.faces)add(x);}else for(auto& x:bound.edges)add(x);
    };
    if(body.body_outputs.empty())visit(body,"");
    else for(const auto& [id,packet]:body.body_outputs)if(!packet.get().kernel_shape.empty())visit(packet.get(),id);
    auto sort=q.value("sort",q.contains("nearest")?"distance_mm":"");
    if(!sort.empty()){
        if(sort!="area_mm2"&&sort!="length_mm"&&sort!="distance_mm"&&sort!="z")throw std::invalid_argument("invalid_sort");
        auto key=[&](const Json& row){return sort=="z"?row.at("centroid").at(2).get<double>():row.at(sort).get<double>();};
        std::stable_sort(rows.begin(),rows.end(),[&](const Json& a,const Json& b){
            return sort=="distance_mm"?key(a)<key(b):key(a)>key(b);
        });
    }
    const auto count=rows.size();const auto offset=q.value("offset",0u),limit=q.value("limit",12u);
    if(limit==0||limit>100||offset>count)throw std::invalid_argument("invalid_page");
    Json page=Json::array();
    for(std::size_t i=offset;i<count&&page.size()<limit;++i)page.push_back(std::move(rows[i]));
    return {{"document",ws.active_document_id()},{"revision",part->session.revision()},
            {"boundary",index},{"items",page},{"total",count},{"ambiguous",count>1},{"more",offset+page.size()<count}};
}
}
