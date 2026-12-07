void bend_frame_anchor_contract() {
    std::size_t cases{};
    for(double origin:{0.,6.516126864206028,1e8})
        for(double angle:{0.,.37,std::numbers::pi/2,2.1})
            for(double slope:{0.,1.,-1.})for(double offset:{0.,7.})for(bool reversed:{false,true}) {
                auto feature=document::PartDocument::create_sketch_container();
                feature.feature_kind=document::FeatureKind::Bend;
                feature.bend.radius=3;feature.bend.angle_degrees=105;
                auto sketch=sketcher::Sketch::create_default();sketch.owner_container_id=feature.id;
                feature.bend.sketch_id=sketch.id;
                sketch.resolved_origin={origin,origin,0};
                sketch.resolved_x_axis={std::cos(angle),0,std::sin(angle)};
                sketch.resolved_y_axis={0,1,0};
                sketch.resolved_normal={-std::sin(angle),0,std::cos(angle)};
                static_cast<void>(sketch.add_segment(0,offset,40,offset+40*slope));
                if(reversed)std::swap(sketch.segments.front().first_point_id,sketch.segments.front().second_point_id);
                const auto moving=sketch.points.front().id;
                const auto expected=sketch.world_point(-slope*offset/(1+slope*slope),offset/(1+slope*slope));
                for(double correction:{0.,-.5,.25,0.,-2.719262146893782e-32}) {
                    sketch.find_point(moving)->x=correction;
                    sketch.find_point(moving)->y=offset+slope*correction;
                    const auto authored=sketch.serialized();
                    document::prepare_bend_sketches(feature,sketch,{});
                    const auto path=sketcher::Sketch::from_serialized(feature.bend.auxiliary_sketches[0]);
                    check(distance(path.resolved_origin,expected)<1e-7,"Bend path anchor left its exact authored line projection");
                    if(slope==0&&offset==0)
                        check(path.resolved_origin==sketch.resolved_origin,"Zero-offset Bend anchor is not exactly its Sketch origin");
                    const auto embedded=feature.bend.auxiliary_sketches;
                    document::prepare_bend_sketches(feature,sketch,{});
                    check(feature.bend.auxiliary_sketches==embedded,"Unchanged Bend frame preparation is not idempotent");
                    check(sketch.serialized()==authored,"Bend frame preparation changed authored Sketch geometry");
                    auto reopened=sketcher::Sketch::from_serialized(authored);
                    document::prepare_bend_sketches(feature,reopened,{});
                    check(feature.bend.auxiliary_sketches==embedded,"Native Sketch roundtrip changed the Bend frame");
                    ++cases;
                }
            }
    std::cout<<"Bend local frame projection: "<<cases<<" repeated corrections, orientations, offsets and native roundtrips passed\n";
}
