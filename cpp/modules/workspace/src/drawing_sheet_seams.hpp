#pragma once
#include <zima/document/part_document.hpp>
#include <zima/kernel/dimension_layout.hpp>
#include <algorithm>
#include <map>
#include <set>
#include <tuple>

namespace zima::workspace::detail {
using SheetDrawingAttachment=std::tuple<std::string,std::string,std::string>; // occurrence, parent, child
// Sheet siblings deliberately remain separate native solids. At an authored
// parent/child attachment their coplanar skins nevertheless form one sheet in
// a Drawing. Describe that physical adjacency only in the Drawing display
// packet; the source solids and original-reference packet remain untouched.
inline void prepare_sheet_drawing_seams(kernel::ViewerMesh& mesh,
        const std::set<SheetDrawingAttachment>& attachments) {
    using namespace kernel;
    if(attachments.empty())return;
    // This classifier handles exact straight boundaries of planar skins.
    // Curved/non-planar or incomplete metadata keeps the established display.
    constexpr double tolerance=1e-7;
    struct Boundary {std::size_t edge,skin;Vec3 a,axis,inward;double length;};
    std::map<std::pair<std::string,std::string>,std::vector<Boundary>> boundaries;
    for(std::size_t i=0;i<mesh.edges.size();++i) {
        const auto& edge=mesh.edges[i];
        if(sheet_edge_role(edge)!=SheetEdgeRole::Boundary||edge.points.size()<2||
                !edge.exact_spline||edge.exact_spline->poles.size()<2||
                edge.edge_treatment_side_directions.size()!=2)continue;
        const auto skin=edge.edge_treatment_side_references[0].sheet_role==SheetFaceRole::ThicknessFace?1u:0u;
        const auto& face=edge.edge_treatment_side_references[skin];
        const auto& directions=edge.edge_treatment_side_directions[skin];
        if(face.sheet_owner.empty()||!face.surface||face.surface->kind!=SurfaceGeometry::Kind::Plane||
                directions.size()!=edge.points.size())continue;
        const auto a=edge.points.front(),delta=dimension_sub(edge.points.back(),a);
        const auto length=std::sqrt(dimension_dot(delta,delta));if(length<=tolerance)continue;
        const auto axis=dimension_scale(delta,1/length),inward=dimension_unit(directions.front());
        if(dimension_dot(inward,inward)<.99||std::abs(dimension_dot(inward,axis))>1e-8)continue;
        const auto on_line=[&](Vec3 p) {
            const auto v=dimension_sub(p,a),cross=dimension_cross(v,axis);
            return dimension_dot(cross,cross)<=tolerance*tolerance;
        };
        if(!std::ranges::all_of(edge.points,on_line)||!std::ranges::all_of(edge.exact_spline->poles,on_line)||
                !std::ranges::all_of(directions,[&](Vec3 v){return dimension_dot(dimension_unit(v),inward)>1-1e-8;}))continue;
        // Unbend can represent an exact straight rim as a cubic spline.
        // Collinear, monotone poles and positive weights certify the same
        // bounded line independently of its display sampling or degree.
        if(!std::ranges::all_of(edge.exact_spline->weights,[](double w){return std::isfinite(w)&&w>0;}))continue;
        const auto station=[&](Vec3 p){return dimension_dot(dimension_sub(p,a),axis);};
        const double sign=station(edge.exact_spline->poles.back())>=station(edge.exact_spline->poles.front())?1.:-1.;
        double previous=station(edge.exact_spline->poles.front());bool monotone=true;
        for(const auto& pole:edge.exact_spline->poles) {
            const double current=station(pole);
            if(current< -tolerance||current>length+tolerance||(current-previous)*sign< -tolerance)monotone=false;
            previous=current;
        }
        if(!monotone)continue;
        boundaries[{edge.reference.instance_path,face.sheet_owner}].push_back({i,skin,a,axis,inward,length});
    }
    struct Join {double first,last;FaceReference other;Vec3 inward;};
    std::map<std::size_t,std::vector<Join>> joins;
    const auto overlap=[&](const Boundary& a,const Boundary& b)->std::optional<std::pair<double,double>> {
        const auto delta=dimension_sub(b.a,a.a),cross=dimension_cross(delta,a.axis);
        if(dimension_dot(cross,cross)>tolerance*tolerance||std::abs(dimension_dot(a.axis,b.axis))<1-1e-8)return {};
        const auto first=dimension_dot(delta,a.axis),last=first+b.length*dimension_dot(b.axis,a.axis);
        const auto low=std::max(0.,std::min(first,last)),high=std::min(a.length,std::max(first,last));
        if(high-low<=tolerance)return {};
        return std::pair{low/a.length,high/a.length};
    };
    for(const auto& [path,parent,child]:attachments) {
        const auto a=boundaries.find({path,parent}),b=boundaries.find({path,child});
        if(a==boundaries.end()||b==boundaries.end())continue;
        for(const auto& x:a->second)for(const auto& y:b->second) {
            const auto& first=mesh.edges[x.edge];const auto& second=mesh.edges[y.edge];
            const auto& xs=first.edge_treatment_side_references[x.skin];
            const auto& ys=second.edge_treatment_side_references[y.skin];
            if(first.reference.instance_path!=second.reference.instance_path||
                    !(xs.sheet_thickness>0&&ys.sheet_thickness>0)||
                    std::abs(xs.sheet_thickness-ys.sheet_thickness)>tolerance||
                    dimension_dot(x.inward,y.inward)>-1+1e-8)continue;
            const auto xy=overlap(x,y),yx=overlap(y,x);if(!xy||!yx)continue;
            joins[x.edge].push_back({xy->first,xy->second,ys,y.inward});
            joins[y.edge].push_back({yx->first,yx->second,xs,x.inward});
        }
    }
    if(joins.empty())return;
    std::vector<ViewerEdge> edges;edges.reserve(mesh.edges.size()+2*joins.size());
    for(std::size_t i=0;i<mesh.edges.size();++i) {
        const auto found=joins.find(i);
        if(found==joins.end()){edges.push_back(std::move(mesh.edges[i]));continue;}
        const auto& source=mesh.edges[i];std::vector<double> stations{0,1};
        for(const auto& join:found->second){stations.push_back(join.first);stations.push_back(join.last);}
        std::ranges::sort(stations);stations.erase(std::unique(stations.begin(),stations.end()),stations.end());
        const auto delta=dimension_sub(source.points.back(),source.points.front());
        const double length=std::sqrt(dimension_dot(delta,delta));
        const auto skin=source.edge_treatment_side_references[0].sheet_role==SheetFaceRole::ThicknessFace?1u:0u;
        for(std::size_t j=1;j<stations.size();++j) {
            const double low=stations[j-1],high=stations[j];if((high-low)*length<=tolerance)continue;
            auto piece=source;
            piece.points={dimension_add(source.points.front(),dimension_scale(delta,low)),
                dimension_add(source.points.front(),dimension_scale(delta,high))};
            piece.exact_spline=BSplineGeometry{1,piece.points,{0,0,1,1},{1,1}};
            piece.measured_length=(high-low)*length;
            if(low!=0||high!=1)piece.edge_treatment_endpoint_references.clear();
            for(auto& row:piece.edge_treatment_side_directions)row={row.front(),row.back()};
            const double middle=(low+high)*.5;
            const auto join=std::ranges::find_if(found->second,[&](const Join& value){return middle>=value.first&&middle<=value.last;});
            if(join!=found->second.end()) {
                piece.edge_treatment_side_references={source.edge_treatment_side_references[skin],join->other};
                piece.edge_treatment_side_directions={std::vector<Vec3>(2,source.edge_treatment_side_directions[skin].front()),
                    std::vector<Vec3>(2,join->inward)};
            }
            edges.push_back(std::move(piece));
        }
    }
    mesh.edges=std::move(edges);
}
inline void collect_sheet_drawing_attachments(const document::PartDocument& document,
        const std::string& path,std::set<SheetDrawingAttachment>& attachments) {
    const auto add=[&](const kernel::SheetMaterialDefinition& material) {
        if(!material.parent_owner_id.empty())attachments.emplace(path,material.parent_owner_id,material.owner_id);
    };
    for(const auto& operation:document.kernel_operations(false,true)) {
        if(operation.suppressed||!operation.input_error.empty())continue;
        if(operation.sheet_material)add(*operation.sheet_material);
        for(const auto& material:operation.sheet_regions)add(material);
    }
}
inline void prepare_sheet_drawing_seams(const document::PartDocument& document,
        kernel::ViewerMesh& mesh) {
    std::set<SheetDrawingAttachment> attachments;
    collect_sheet_drawing_attachments(document,{},attachments);
    prepare_sheet_drawing_seams(mesh,attachments);
}
}
