#pragma once
#include <zima/workspace/frame_layout.hpp>
#include <zima/workspace/workspace.hpp>
#include <zima/kernel/dimension_layout.hpp>
#include <zima/kernel/exact_surface.hpp>
#include <algorithm>
#include <cmath>
#include <limits>

namespace zima::workspace::frame {
// One explicit query against published occurrences. No dependency or kernel
// calculation is needed to copy the distances into the two end corrections.
class NeighbourPlanes {
    struct Patch {
        Point origin,normal,x,y;
        std::vector<kernel::ExactSurfaceGeometry> loops;
        bool contains(double u,double v)const{
            // The edge inventory gives no winding convention. Count nested
            // loops by parity so rays through a hollow end miss the material.
            bool inside=false;
            for(const auto& loop:loops)
                if(kernel::exact_surface_domain_contains(loop,u,v))inside=!inside;
            return inside;
        }
    };
    std::vector<Patch> patches;
    static bool close(Point a,Point b){
        const auto d=kernel::dimension_sub(a,b);
        return kernel::dimension_dot(d,d)<=truss::tolerance_mm*truss::tolerance_mm;
    }
    // Project the exact clamped trimming curves into support coordinates.
    // Joining by endpoints also handles the two halves of a stock extrusion.
    static bool boundary(Patch& patch,std::vector<kernel::BSplineGeometry> edges){
        using namespace kernel;
        kernel::ExactSurfaceGeometry g;
        g.u_min=g.v_min=std::numeric_limits<double>::infinity();
        g.u_max=g.v_max=-g.u_min;
        for(auto& edge:edges)for(auto& p:edge.poles){
            const auto v=dimension_sub(p,patch.origin);
            p={dimension_dot(v,patch.x),dimension_dot(v,patch.y),0.};
            g.u_min=std::min(g.u_min,p.x);g.u_max=std::max(g.u_max,p.x);
            g.v_min=std::min(g.v_min,p.y);g.v_max=std::max(g.v_max,p.y);
        }
        while(!edges.empty()){
            auto& loop=patch.loops.emplace_back(g).trim_loops.emplace_back();
            loop.push_back(std::move(edges.back()));edges.pop_back();
            while(!close(loop.back().poles.back(),loop.front().poles.front())){
                const auto p=loop.back().poles.back();
                auto it=std::ranges::find_if(edges,[&](const auto& e){
                    return close(p,e.poles.front())||close(p,e.poles.back());
                });
                if(it==edges.end())return false;
                if(!close(p,it->poles.front())){
                    std::ranges::reverse(it->poles);
                    reverse_bspline_parameters(it->knots,it->weights);
                }
                loop.push_back(std::move(*it));edges.erase(it);
            }
        }
        return !patch.loops.empty();
    }
public:
    NeighbourPlanes(const Workspace& live,const assembly::AssemblyDocument& doc,const std::string& own){
        using namespace kernel;
        for(const auto& frame:doc.frames)if(frame.id!=own&&!frame.unresolved)for(const auto& p:frame.positions){
            const auto* part=doc.find_occurrence(p.occurrence);
            if(!part||part->suppressed||part->source_missing)continue;
            const auto path=assembly::InstancePath{}.child(p.occurrence);
            const auto point=[&](Point v){return live.occurrence_point_to_scene(doc.document_id,path,v);};
            const auto vector=[&](Point v){return live.occurrence_direction_to_scene(doc.document_id,path,v);};
            struct Face {
                const SurfaceGeometry* plane{};
                std::vector<BSplineGeometry> edges;
                bool incomplete{};
            };
            std::map<std::pair<std::string,std::string>,Face> faces;
            for(const auto& e:part->calculated_source->mesh.edges)for(const auto& side:e.edge_treatment_side_references){
                if(!side.surface||side.surface->kind!=SurfaceGeometry::Kind::Plane)continue;
                auto& face=faces[{side.owner_id,side.semantic_key}];
                face.plane=side.surface.get();
                if(e.exact_spline&&e.exact_spline->poles.size()>=2)face.edges.push_back(*e.exact_spline);
                else face.incomplete=true;
            }
            for(auto& [key,face]:faces)if(!face.incomplete){
                const auto& s=*face.plane;
                Patch patch{s.origin,s.axis,s.radial,dimension_cross(s.axis,s.radial)};
                if(!boundary(patch,std::move(face.edges)))continue;
                patch.origin=point(patch.origin);patch.x=vector(patch.x);patch.y=vector(patch.y);
                patch.normal=vector(dimension_scale(s.axis,s.reversed?-1.:1.));
                patches.push_back(std::move(patch));
            }
        }
    }
    std::array<std::optional<double>,2> corrections(const Member& m)const{
        using namespace kernel;
        std::array<std::optional<double>,2> result;
        if(m.bend_radius_mm)return result;
        std::array<double,2> nearest;
        nearest.fill(std::numeric_limits<double>::infinity());
        for(const auto& f:patches){
            const auto cosine=dimension_dot(m.tangent,f.normal);
            if(std::abs(cosine)<1.e-10)continue;
            const double distance=dimension_dot(dimension_sub(f.origin,m.midpoint),f.normal)/cosine;
            const auto end=distance>0.?1:0;
            const double correction=std::abs(distance)-m.endpoint_reach_mm;
            if(std::abs(distance)<=truss::tolerance_mm||distance*cosine>=0.||
                    std::abs(distance)>nearest[end]+truss::tolerance_mm)continue;
            const auto delta=dimension_add(dimension_sub(m.midpoint,f.origin),dimension_scale(m.tangent,distance));
            if(!f.contains(dimension_dot(delta,f.x),dimension_dot(delta,f.y)))continue;
            // An axial correction can only reproduce a square end. Never
            // reach through an oblique wall to a farther parallel plane.
            if(std::abs(distance)<nearest[end]-truss::tolerance_mm)result[end].reset();
            nearest[end]=std::min(nearest[end],std::abs(distance));
            if(close(dimension_scale(m.tangent,end?-1.:1.),f.normal))
                result[end]=correction;
        }
        return result;
    }
};
}
