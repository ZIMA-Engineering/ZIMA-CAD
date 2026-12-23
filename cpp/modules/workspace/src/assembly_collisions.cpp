#include <zima/workspace/assembly_collisions.hpp>
#include <zima/kernel/calculated_body_shape.hpp>
#include <zima/kernel/inertia.hpp>
#include <BRepAlgoAPI_Common.hxx>
#include <BRepBndLib.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <GProp_GProps.hxx>
#include <TopExp_Explorer.hxx>
#include <Bnd_Box.hxx>
#include <cmath>
#include <algorithm>
#include <stdexcept>
#include <unordered_map>

namespace zima::workspace {
CollisionInput collision_input(const assembly::AssemblyDocument& doc,CollisionPaths paths) {
    if(doc.history_cursor<doc.history_order.size())
        return collision_input(doc.history_view_document(),paths);
    const auto child_path=[&](const std::string& parent,std::size_t index,const assembly::OccurrenceSnapshot& row){
        if(paths==CollisionPaths::InstanceIds)
            return parent+assembly::InstancePath{}.child(row.occurrence_id).encoded();
        return parent+(parent.empty()?"":" / ")+std::to_string(index+1)+". "+row.name;
    };
    CollisionInput input;
    std::vector<assembly::ComponentPlacement> frames;
    const auto visit=[&](auto& self,const assembly::OccurrenceSnapshot& row,
                         const kernel::BodySnapshot* source,const std::string& path)->void {
        if(row.manually_suppressed||row.dependency_suppressed||assembly::is_skeleton(row))return;
        if(!source||row.source_missing||!row.placement_valid||row.invalid_imported_geometry) {
            input.unavailable.push_back(path);
            return;
        }
        frames.push_back(row.placement);
        const auto& data=source->scene_independent_data();
        // A complete result (including a parent-owned cut) wins over child metadata.
        if(row.source_kind==assembly::ComponentSourceKind::Assembly&&data.kernel_shape.empty()) {
            for(std::size_t i=0;i<row.children.size();++i) {
                const auto& child=row.children[i];
                auto it=data.body_outputs.find(child.occurrence_id);
                self(self,child,it==data.body_outputs.end()?nullptr:&it->second,
                     child_path(path,i,child));
            }
            for(const auto& [key,body]:data.body_outputs)if(key.starts_with("weld:"))
                input.members.push_back({path+" / "+key,body,frames});
            if(row.children.empty()&&data.has_solid()&&data.body_outputs.empty())
                input.unavailable.push_back(path);
        } else if(!data.calculation_errors.empty()||data.invalid_imported_geometry||
                  (data.kernel_shape.empty()&&data.has_solid())) {
            input.unavailable.push_back(path);
        } else if(!data.kernel_shape.empty()) {
            input.members.push_back({path,*source,frames});
        }
        frames.pop_back();
    };
    const auto rows=doc.occurrence_snapshot();
    for(std::size_t i=0;i<rows.size();++i)
        visit(visit,rows[i],&doc.components.at(i).calculated_source,child_path({},i,rows[i]));
    for(const auto& weld:doc.welds)if(!weld.suppressed&&!weld.definition.is_spot()) {
        if(weld.solid)input.members.push_back({"weld:"+weld.id,*weld.solid,{}});
        else input.unavailable.push_back("weld:"+weld.id);
    }
    return input;
}

namespace {
gp_Trsf frame(const assembly::ComponentPlacement& p) {
    const auto r=kernel::inertia_frame({p.rotation_x,p.rotation_y,p.rotation_z});
    gp_Trsf t;
    t.SetValues(r[0],r[1],r[2],p.x,r[3],r[4],r[5],p.y,r[6],r[7],r[8],p.z);
    return t;
}

double common_volume(const TopoDS_Shape& a,const TopoDS_Shape& b) {
    BRepAlgoAPI_Common common;
    NCollection_List<TopoDS_Shape> args,tools;
    args.Append(a);tools.Append(b);
    common.SetArguments(args);common.SetTools(tools);
    common.SetNonDestructive(true);
    common.Build();
    if(!common.IsDone()||common.HasErrors()||common.Shape().IsNull()||
       !BRepCheck_Analyzer(common.Shape()).IsValid())throw std::runtime_error("Invalid intersection");
    GProp_GProps props;
    BRepGProp::VolumeProperties(common.Shape(),props,1.e-9,true,false);
    if(!std::isfinite(props.Mass()))throw std::runtime_error("Invalid volume");
    return std::abs(props.Mass());
}
}

CollisionReport check_collisions(const CollisionInput& input,const std::atomic_bool& stop) {
    CollisionReport report;
    report.unavailable=input.unavailable;
    struct Object {std::string path;TopoDS_Shape shape;Bnd_Box box;};
    std::vector<Object> objects;
    std::unordered_map<const kernel::BodyResult*,TopoDS_Shape> decoded;
    for(const auto& member:input.members) {
        if(stop)return {};
        try {
            auto& base=decoded[&member.source.scene_independent_data()];
            if(base.IsNull()) {
                auto shape=kernel::read_calculated_body_shape(member.source.get());
                if(shape.IsNull()||!BRepCheck_Analyzer(shape).IsValid())throw std::runtime_error("Invalid shape");
                base=shape;
            }
            if(!TopExp_Explorer(base,TopAbs_SOLID).More())continue;
            gp_Trsf transform;
            for(const auto& p:member.frames)transform.Multiply(frame(p));
            const auto shape=base.Moved(TopLoc_Location(transform));
            Bnd_Box box;
            BRepBndLib::Add(shape,box,false);
            if(box.IsVoid()||box.IsOpen())throw std::runtime_error("Invalid bounds");
            objects.push_back({member.path,shape,box});
        }catch(...){report.unavailable.push_back(member.path);}
    }
    report.objects=objects.size();
    Bnd_Box extent;
    for(const auto& object:objects)extent.Add(object.box);
    if(objects.empty())return report;
    const auto span=extent.CornerMax().XYZ()-extent.CornerMin().XYZ();
    int axis=span.Y()>span.X()?2:1;
    if(span.Z()>span.Coord(axis))axis=3;
    std::stable_sort(objects.begin(),objects.end(),[axis](const auto& a,const auto& b){
        return a.box.CornerMin().Coord(axis)<b.box.CornerMin().Coord(axis);
    });
    for(auto a=objects.begin();a!=objects.end();++a) {
        for(auto b=a+1;b!=objects.end();++b) {
            if(stop)return {};
            if(b->box.CornerMin().Coord(axis)>a->box.CornerMax().Coord(axis))break;
            if(a->box.IsOut(b->box))continue;
            ++report.candidates;
            try {
                const auto volume=common_volume(a->shape,b->shape);
                if(volume>1.e-9)report.overlaps.push_back({a->path,b->path,volume});
            }catch(...){report.unavailable.push_back(a->path+" × "+b->path);}
        }
    }
    std::stable_sort(report.overlaps.begin(),report.overlaps.end(),[](const auto& a,const auto& b){
        return a.volume_mm3>b.volume_mm3;
    });
    return report;
}
}
