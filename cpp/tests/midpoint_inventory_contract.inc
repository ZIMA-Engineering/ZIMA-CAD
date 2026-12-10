#include <random>
#include <future>

namespace {
// Previous ordered inventory retained solely as an independent output oracle.
void reference_midpoint_inventory(kernel::ViewerReferenceGeometry& geometry) {
    using Key=std::tuple<std::string,std::string,std::string>;
    struct Entry {const kernel::ViewerEdge* edge;std::optional<kernel::ViewerPoint> point;};
    std::map<Key,Entry> points;
    for(const auto& edge:geometry.edges) {
        const auto point=kernel::edge_midpoint(edge);
        const auto ref=kernel::edge_midpoint_reference(edge.reference);
        const auto [it,inserted]=points.emplace(Key{ref.owner_id,ref.semantic_key,ref.instance_path},Entry{&edge,point});
        if(!inserted&&(!point||!kernel::same_midpoint_segment(*it->second.edge,edge)))it->second.point.reset();
    }
    for(const auto& point:geometry.points)
        points.erase({point.reference.owner_id,point.reference.semantic_key,point.reference.instance_path});
    for(const auto& [key,entry]:points)if(entry.point)geometry.points.push_back(*entry.point);
}
void midpoint_inventory_contract() {
    kernel::ViewerReferenceGeometry source;
    for(unsigned i=0;i<1200;++i) {
        kernel::ViewerEdge edge;
        edge.reference={"owner:"+std::to_string(i%13),"segment:"+std::string(i%137,'x')+std::to_string(i),
            "occurrence/"+std::to_string(i%17)};
        edge.exact_spline=kernel::BSplineGeometry{1,{{double(i),2,3},{double(i)+8,14,-3}},{0,0,1,1},{1,4}};
        edge.points={{800,900,1000},{810,920,1030}};
        edge.surface_result=i%2;
        switch(i%14) {
        case 0:edge.exact_spline.reset();break;
        case 1:edge.infinite=true;break;
        case 2:edge.parameter_seam=true;break;
        case 3:edge.reference.owner_id.clear();break;
        case 4:edge.exact_spline->degree=2;break;
        case 5:edge.exact_spline->poles[1]=edge.exact_spline->poles[0];break;
        case 6:edge.exact_spline->weights[1]=-1;break;
        }
        source.edges.push_back(edge);
        if(i%5==0) {
            auto duplicate=edge;
            if(duplicate.exact_spline) {
                if(i%3==0)std::reverse(duplicate.exact_spline->poles.begin(),duplicate.exact_spline->poles.end());
                else if(i%3==1)duplicate.exact_spline->poles[1].x+=2;
                else duplicate.infinite=true;
            }
            source.edges.push_back(std::move(duplicate));
        }
        if(i%7==0) {
            // An already authored point takes precedence even with different
            // coordinates, labels or metadata, and retains its original order.
            kernel::ViewerPoint point{{-double(i),7,8},kernel::edge_midpoint_reference(edge.reference)};
            point.label="Existing midpoint";point.always_visible=true;
            source.points.push_back(std::move(point));
        }
    }
    const auto output=[](const auto& points) {
        kernel::ViewerReferenceGeometry packet;packet.points=points;
        return document::serialize_viewer_reference_geometry(packet).dump();
    };
    std::mt19937 random(2601206);
    for(unsigned sample=0;sample<32;++sample) {
        auto actual=source,expected=source;
        const auto source_before=source.edges;
        const auto source_points_before=output(source.points);
        auto prepared=std::async(std::launch::async,[&source] {
            return kernel::prepared_edge_midpoints(source);
        });
        reference_midpoint_inventory(expected);
        kernel::append_edge_midpoints(actual);
        check(output(actual.points)==output(expected.points),"Midpoint inventory changed points, metadata or order");
        auto joined=source;auto tail=prepared.get();
        joined.points.insert(joined.points.end(),tail.begin(),tail.end());
        check(output(joined.points)==output(expected.points),"Prepared midpoint tail differs from the original inventory");
        // This inventory deliberately contains invalid reference IDs and
        // degenerate curves. Compare inputs directly; native serialization
        // correctly rejects such a packet before it can serve as an oracle.
        check(output(source.points)==source_points_before&&source.edges.size()==source_before.size()&&
            std::equal(source.edges.begin(),source.edges.end(),source_before.begin(),[](const auto& a,const auto& b) {
                return a.reference==b.reference&&a.points==b.points&&a.exact_spline==b.exact_spline&&
                    a.infinite==b.infinite&&a.parameter_seam==b.parameter_seam&&a.annotation.has_value()==b.annotation.has_value()&&
                    a.surface_result==b.surface_result;
            }),
            "Preparing midpoint inventory modified its read-only source");
        const auto once=output(actual.points);
        kernel::append_edge_midpoints(actual);
        check(output(actual.points)==once,"Midpoint inventory is not idempotent");
        std::shuffle(source.edges.begin(),source.edges.end(),random);
        if(sample%4==0&&!source.edges.empty())source.edges.pop_back();
    }
    std::cout<<"Midpoint inventory: 32 ordered/interleaved/changed packets, existing points, ambiguity and exact output order passed\n";
}
}
