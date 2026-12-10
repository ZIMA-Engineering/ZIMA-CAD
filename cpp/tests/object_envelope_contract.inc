#include "object_envelope_reference.hpp"
#include <bit>

namespace object_envelope_contract {
using namespace zima::kernel;
using Bounds=std::map<ObjectEnvelopeKey,ModelEnvelope>;
static bool same(double a,double b){return std::bit_cast<std::uint64_t>(a)==std::bit_cast<std::uint64_t>(b);}
static bool same(Vec3 a,Vec3 b){return same(a.x,b.x)&&same(a.y,b.y)&&same(a.z,b.z);}
static void check(const Bounds& before,const Bounds& after) {
    if(before.size()!=after.size())throw std::runtime_error("Envelope owner count differs");
    for(const auto& [key,a]:before){
        const auto it=after.find(key);if(it==after.end())throw std::runtime_error("Envelope owner identity differs");
        const auto& b=it->second;
        if(a.valid!=b.valid||!same(a.minimum,b.minimum)||!same(a.maximum,b.maximum)||!same(a.origin,b.origin))
            throw std::runtime_error("Envelope values differ");
        for(int i=0;i<3;++i)if(!same(a.axes[i],b.axes[i]))throw std::runtime_error("Envelope axes differ");
    }
}
static void verify(){
    int cases=0;
    for(int refs=0;refs<6;++refs)for(int pose=0;pose<3;++pose)for(int frame=0;frame<3;++frame)
    for(bool indexed:{false,true})for(bool reverse:{false,true}) {
        ViewerMesh mesh;
        const double offset=pose==0?-0.:pose==1?-1879.25:1e6;
        mesh.vertices={{offset,0,0},{offset+12,0,0},{offset,20,0},{offset,0,-8},
            {std::numeric_limits<double>::quiet_NaN(),0,0},{0,-0.,0}};
        mesh.triangles={0,1,2,0,2,3,0,3,1,1,3,2,4,0,1,99,1,2,5,0};
        for(std::size_t i=0;i<(mesh.triangles.size()+2)/3;++i){
            FaceReference ref{"owner","face",{}};
            if(refs==1&&i%2)ref.owner_id="neighbor";
            if(refs==2&&i%2)ref.instance_path="second/occurrence";
            if(refs==3&&i%2)ref.semantic_key.clear();
            if(refs==4)ref.owner_id.clear();
            mesh.triangle_references.push_back(std::move(ref));
        }
        if(refs==5)mesh.triangle_references.resize(3);
        if(reverse)std::reverse(mesh.triangles.begin(),mesh.triangles.end());
        if(!indexed){
            const auto source=mesh.vertices;mesh.vertices.clear();
            for(auto& index:mesh.triangles)if(index<source.size()){
                mesh.vertices.push_back(source[index]);index=static_cast<std::uint32_t>(mesh.vertices.size()-1);
            }else index=999;
        }
        mesh.original_references.vertices=mesh.vertices;mesh.original_references.triangles=mesh.triangles;
        mesh.original_references.triangle_references=mesh.triangle_references;
        ViewerEdge edge;edge.reference={"owner","edge",{}};edge.points={{-3,7,9},{12,-4,8}};mesh.edges.push_back(edge);
        ViewerPoint point;point.reference={"neighbor","point",{}};point.position={7,-9,12};mesh.points.push_back(point);
        ViewerAxis axis;axis.reference={"axis-only","axis",{}};axis.point={1,2,3};axis.direction={1,2,4};axis.display_length=17;mesh.axes.push_back(axis);
        Bounds initial;
        auto envelope=annotation_frame({1,3,2},{27,-18,91});
        if(frame==1)envelope.include({8,9,-12});
        if(frame==2)envelope.axes[0].x=std::numeric_limits<double>::quiet_NaN();
        initial[{"owner",{}}]=envelope;
        mesh.annotation_frames[{"neighbor",{}}]=annotation_frame({-4,9,3},{-62,19,30});
        const auto a=zima::object_envelope_reference::object_envelopes(mesh,initial);
        const auto b=zima::kernel::object_envelopes(mesh,initial);
        check(a,b);++cases;
        // A completed inventory may be consumed again after changing only
        // explicit alias/Body frames. Compare the selective second pass with
        // the independent original algorithm, including axis-only owners,
        // rotated/invalid seeds, missing references and both sample orders.
        for(int edit=0;edit<5;++edit) {
            auto modified=b;
            std::set<ObjectEnvelopeKey> changed;
            if(edit>0) {
                const ObjectEnvelopeKey key{edit==1?"owner":edit==2?"axis-only":edit==3?"neighbor":"new-alias",{}};
                modified[key]=edit==3?modified.at({"owner",{}}):annotation_frame({11,-7,4},{-29,61,17});
                changed.insert(key);
            }
            check(zima::object_envelope_reference::object_envelopes(mesh,modified),
                zima::kernel::object_envelopes(mesh,modified,&changed));++cases;
        }
        // Each calculation owns its short-lived table: source and frame edits
        // must immediately change the bounds, including reused point indices.
        mesh.vertices.front()={-137,42,19};
        mesh.original_references.vertices.front()={8,-73,26};
        initial.at({"owner",{}})=annotation_frame({11,-9,4},{-13,70,25});
        check(zima::object_envelope_reference::object_envelopes(mesh,initial),
            zima::kernel::object_envelopes(mesh,initial));++cases;
        mesh.triangle_references.front().owner_id="changed-owner";
        mesh.triangle_references.front().instance_path="changed/occurrence";
        mesh.vertices.resize(1024,{100000,100000,100000});
        check(zima::object_envelope_reference::object_envelopes(mesh,initial),
            zima::kernel::object_envelopes(mesh,initial));++cases;
    }
    std::cout<<"Envelope matrix cases="<<cases<<" byte_exact=true"<<std::endl;
}
}
