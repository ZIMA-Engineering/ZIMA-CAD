#pragma once
#include <zima/assembly/physical_properties.hpp>
#include <zima/kernel/inertia.hpp>
#include <zima/kernel/rigid_transform.hpp>

namespace zima::assembly {
// Read-only measurement of the last published construction state. The sum
// counts occurrences, including hidden ones. It is not a Boolean union.
struct AssemblyMeasurement {
    std::size_t count{},excluded{};
    std::string first_excluded;
    double volume{},area{};
    bool complete{true};
    std::optional<double> mass_kg;
    std::optional<kernel::Vec3> volume_center, mass_center;
    std::optional<kernel::Matrix3> inertia_kg_mm2;
};

inline AssemblyMeasurement measure_assembly(const AssemblyDocument& doc) {
    using namespace kernel;
    struct Sum {
        double weight{};
        Vec3 center{};
        Matrix3 tensor{};
        // Merge central moments directly to avoid subtracting two large
        // origin moments for an assembly far from its coordinate origin.
        void add(double w,Vec3 p,const Matrix3* local=nullptr) {
            if(w<=0)return;
            const auto t=w/(weight+w);
            const Vec3 delta{p.x-center.x,p.y-center.y,p.z-center.z};
            if(local) {
                for(int i=0;i<9;++i)tensor[i]+=(*local)[i];
                inertia_shift(tensor,weight*t,delta);
            }
            center={center.x+t*delta.x,center.y+t*delta.y,center.z+t*delta.z};
            weight+=w;
        }
    } geometric,physical;
    AssemblyMeasurement out;
    const auto exclude=[&](const std::string& name) {
        if(!out.excluded++)out.first_excluded=name;
        out.complete=false;
    };
    double mass=0;
    bool known=true,centers=true,distribution=true;
    const auto visit=[&](auto&& self,const BodyResult& body,ComponentSourceKind kind,
                         const auto& children,const RigidTransform& at,
                         std::optional<double> density,std::optional<double> saved_mass,
                         double saved_volume,bool derived,const std::string& name,bool deposit=false) -> void {
        if(kind==ComponentSourceKind::Assembly&&!derived&&!children.empty()) {
            if(!body.physical_properties_current)known=false;
            for(const auto& [key,output]:body.body_outputs)if(const auto rho=weld_output_density(key))
                self(self,output.scene_independent_data(),ComponentSourceKind::Part,children,at,
                     rho,{},0.,false,key,true);
            for(const auto& child:children) {
                if(child.manually_suppressed||child.dependency_suppressed||is_skeleton(child))continue;
                const auto found=body.body_outputs.find(child.occurrence_id);
                if(found==body.body_outputs.end()||child.source_missing||!child.placement_valid) {
                    exclude(child.name);continue;
                }
                const auto& p=child.placement;
                const RigidTransform frame{inertia_frame({p.rotation_x,p.rotation_y,p.rotation_z}),{p.x,p.y,p.z}};
                self(self,found->second.scene_independent_data(),child.source_kind,child.children,at*frame,
                     child.density_kg_mm3,child.nested_mass_kg,child.mass_volume_mm3,!child.derived_source_id.empty(),child.name);
            }
            return;
        }
        if(!body.physical_properties_current||body.invalid_imported_geometry||!body.calculation_errors.empty()) {
            exclude(name);return;
        }
        const double volume=std::abs(body.volume),area=std::abs(body.surface_area);
        if(!std::isfinite(volume)||!std::isfinite(area)){exclude(name);return;}
        if(volume==0&&area==0)return;
        if(!deposit)++out.count;
        out.volume+=volume;out.area+=area;
        if(volume==0){known=false;return;}
        if(!body.volume_integrals)centers=false;
        else geometric.add(volume,at.point(body.volume_integrals->centroid));
        if(!density) {
            // A heterogeneous snapshot may retain an exact total mass, but
            // that does not imply uniform density or a known mass centroid.
            if(saved_mass&&std::abs(volume-saved_volume)<=1e-8*std::max(1.,volume))mass+=*saved_mass;
            else known=false;
            distribution=false;return;
        }
        const auto m=volume*(*density);
        mass+=m;
        if(!body.volume_integrals)return;
        auto tensor=inertia_rotate(body.volume_integrals->inertia,at.rotation);
        for(auto& x:tensor)x*=*density;
        physical.add(m,at.point(body.volume_integrals->centroid),&tensor);
    };
    const auto suppressed=doc.effectively_suppressed_occurrences();
    for(const auto& item:doc.components) {
        if(suppressed.contains(item.occurrence_id)||is_skeleton(item))continue;
        if(item.source_missing||!item.placement_valid){exclude(item.name);continue;}
        const auto& p=item.placement;
        const RigidTransform frame{inertia_frame({p.rotation_x,p.rotation_y,p.rotation_z}),{p.x,p.y,p.z}};
        visit(visit,item.calculated_source.scene_independent_data(),item.source_kind,item.nested_snapshot,
              frame,item.density_kg_mm3,item.nested_mass_kg,item.mass_volume_mm3,item.derived_copy.has_value(),item.name);
    }
    for(const auto& weld:doc.welds)if(!weld.suppressed) {
        if(weld.definition.is_spot()||weld.interface_only)continue;
        if(!weld.solid){exclude(weld.id);continue;}
        visit(visit,weld.solid->scene_independent_data(),ComponentSourceKind::Part,std::vector<OccurrenceSnapshot>{},
            RigidTransform{},weld.definition.density_kg_m3*1e-9,{},0.,false,weld.id,true);
    }
    if(!out.count)out.complete=false;
    if(centers&&geometric.weight>0)out.volume_center=geometric.center;
    // Allow a labelled geometric subtotal, never a partial assembly mass.
    if(!out.complete)return out;
    if(known)out.mass_kg=mass;
    if(known&&centers&&distribution&&physical.weight>0) {
        out.mass_center=physical.center;
        out.inertia_kg_mm2=physical.tensor;
    }
    return out;
}
}
