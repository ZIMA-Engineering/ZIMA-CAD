#include <bit>
#include <cstdint>
#include <iomanip>
namespace {
void verify_prepared_component_transforms(zima::kernel::BodyResult source) {
    using namespace zima;
    // Frozen scalar equation used before occurrence-scoped trig preparation.
    // Keep it independent of the production transform and matrix helpers.
    const auto scalar=[](kernel::Vec3 p,assembly::ComponentPlacement placement,bool direction=false) {
        if(direction)placement.x=placement.y=placement.z=0.;
        constexpr double radians=3.14159265358979323846/180.;
        const double cx=std::cos(placement.rotation_x*radians),sx=std::sin(placement.rotation_x*radians);
        const double cy=std::cos(placement.rotation_y*radians),sy=std::sin(placement.rotation_y*radians);
        const double cz=std::cos(placement.rotation_z*radians),sz=std::sin(placement.rotation_z*radians);
        const kernel::Vec3 x{p.x,cx*p.y-sx*p.z,sx*p.y+cx*p.z};
        const kernel::Vec3 y{cy*x.x+sy*x.z,x.y,-sy*x.x+cy*x.z};
        return kernel::Vec3{cz*y.x-sz*y.y+placement.x,sz*y.x+cz*y.y+placement.y,y.z+placement.z};
    };
    std::size_t trial{};bool nested_trial{};const char* stage="vertices";
    const auto equal=[&](kernel::Vec3 actual,kernel::Vec3 expected) {
        const auto bits=[](double value){return std::bit_cast<std::uint64_t>(value);};
        const bool same=bits(actual.x)==bits(expected.x)&&bits(actual.y)==bits(expected.y)&&bits(actual.z)==bits(expected.z);
        if(!same)std::cerr<<std::setprecision(17)<<"Transform trial="<<trial<<" nested="<<nested_trial<<" stage="<<stage
            <<" actual="<<actual.x<<","<<actual.y<<","<<actual.z<<" expected="<<expected.x<<","<<expected.y<<","<<expected.z<<"\n";
        require(same,
            "Prepared occurrence transform changed scalar coordinate bits");
    };
    source.mesh.points.push_back({{1.25,-2.5,3.75},{"transform-source","point"}});
    source.mesh.axes.push_back({{1.25,-2.5,3.75},{.2,-.3,.4},100.,{"transform-source","axis"}});
    source.mesh.original_references.points=source.mesh.points;
    source.mesh.original_references.axes=source.mesh.axes;
    source.mesh.constraint_markers.push_back({{1.25,-2.5,3.75},"T",{"transform-source","constraint"},{"a","b"}});
    kernel::ViewerDimension dimension;
    dimension.reference={"transform-source","length"};
    dimension.witness_first={-5.5,6.25,8.75};dimension.witness_second={12.5,-13.75,14.25};
    dimension.line_first={-9.5,4.25,7.75};dimension.line_second={2.5,-3.75,4.25};
    dimension.plane_normal={0,0,1};dimension.measurement_direction=kernel::Vec3{0,1,0};
    dimension.label_position=kernel::Vec3{11.125,7.25,-3.5};
    source.mesh.dimensions.push_back(dimension);
    const auto immutable=document::serialize_body_result(source);
    const std::array<double,12> angles{0.,-0.,90.,-90.,180.,270.,360.,-450.,.000001,12.3456789,-87.654321,179.999999};
    for(std::size_t test=0;test<angles.size();++test) {
        trial=test;nested_trial=false;
        assembly::ComponentPlacement placement;
        placement.x=100.25+test;placement.y=-51.75-test;placement.z=3.125*test;
        placement.rotation_x=angles[test];placement.rotation_y=angles[(test+4)%angles.size()];
        placement.rotation_z=angles[(test+7)%angles.size()];
        auto document=assembly::AssemblyDocument::create_default();
        auto occurrence=assembly::AssemblyDocument::create_part_occurrence("Transformed","transform-source","source.prtz",source);
        occurrence.placement=placement;document.components.push_back(occurrence);
        const auto verify=[&](const kernel::ViewerMesh& actual,const kernel::ViewerMesh& input,
                const assembly::ComponentPlacement& pose,const kernel::ViewerMesh& prefix) {
            stage="vertices";
            for(std::size_t i=0;i<input.vertices.size();++i)equal(actual.vertices.at(prefix.vertices.size()+i),scalar(input.vertices[i],pose));
            stage="reference vertices";
            for(std::size_t i=0;i<input.original_references.vertices.size();++i)
                equal(actual.original_references.vertices.at(prefix.original_references.vertices.size()+i),scalar(input.original_references.vertices[i],pose));
            for(const auto reference_geometry:{false,true}) {
                stage=reference_geometry?"reference edges":"edges";
                const auto& edges=reference_geometry?input.original_references.edges:input.edges;
                const auto& transformed=reference_geometry?actual.original_references.edges:actual.edges;
                const auto edge_offset=reference_geometry?prefix.original_references.edges.size():prefix.edges.size();
                for(std::size_t i=0;i<edges.size();++i)for(std::size_t p=0;p<edges[i].points.size();++p)
                    equal(transformed.at(edge_offset+i).points.at(p),scalar(edges[i].points[p],pose));
                stage=reference_geometry?"reference axes":"axes";
                const auto& axes=reference_geometry?input.original_references.axes:input.axes;
                const auto& output_axes=reference_geometry?actual.original_references.axes:actual.axes;
                const auto axis_offset=reference_geometry?prefix.original_references.axes.size():prefix.axes.size();
                for(std::size_t i=0;i<axes.size();++i) {
                    equal(output_axes.at(axis_offset+i).point,scalar(axes[i].point,pose));
                    equal(output_axes.at(axis_offset+i).direction,scalar(axes[i].direction,pose,true));
                }
                stage=reference_geometry?"reference points":"points";
                const auto& points=reference_geometry?input.original_references.points:input.points;
                const auto& output_points=reference_geometry?actual.original_references.points:actual.points;
                const auto point_offset=reference_geometry?prefix.original_references.points.size():prefix.points.size();
                for(std::size_t i=0;i<points.size();++i)equal(output_points.at(point_offset+i).position,scalar(points[i].position,pose));
            }
            stage="constraint markers";
            for(std::size_t i=0;i<input.constraint_markers.size();++i)
                equal(actual.constraint_markers.at(prefix.constraint_markers.size()+i).position,scalar(input.constraint_markers[i].position,pose));
            stage="dimensions";
            for(std::size_t i=0;i<input.dimensions.size();++i) {
                const auto& a=actual.dimensions.at(prefix.dimensions.size()+i);const auto& b=input.dimensions[i];
                equal(a.witness_first,scalar(b.witness_first,pose));equal(a.witness_second,scalar(b.witness_second,pose));
                equal(a.line_first,scalar(b.line_first,pose));equal(a.line_second,scalar(b.line_second,pose));
                equal(a.plane_normal,scalar(b.plane_normal,pose,true));
                if(b.measurement_direction)equal(*a.measurement_direction,scalar(*b.measurement_direction,pose,true));
                if(b.label_position)equal(*a.label_position,scalar(*b.label_position,pose));
            }
        };
        auto empty=document;empty.components.clear();const auto prefix=empty.build_scene();
        const auto direct=document.build_scene();verify(direct,source.mesh,placement,prefix);
        const auto& face=direct.triangle_references.at(prefix.triangle_references.size());
        require(face.owner_id==source.mesh.triangle_references.front().owner_id&&
            face.semantic_key==source.mesh.triangle_references.front().semantic_key&&
            face.instance_path==assembly::InstancePath{}.child(occurrence.occurrence_id).encoded(),
            "Prepared occurrence transform changed reference identity");
        auto parent=assembly::AssemblyDocument::create_default();
        const auto parent_prefix=parent.build_scene();
        auto nested=assembly::AssemblyDocument::create_assembly_occurrence("Nested",document.document_id,"nested.asmz",document);
        placement.rotation_y=-placement.rotation_y;placement.x=-placement.x;
        nested.placement=placement;parent.components.push_back(nested);
        nested_trial=true;verify(parent.build_scene(),direct,placement,parent_prefix);
    }
    require(document::serialize_body_result(source)==immutable,"Scene publication changed immutable source geometry");
    std::cout<<"Prepared component transforms: 24 direct/nested poses match original scalar bits and identities\n";
}
}
