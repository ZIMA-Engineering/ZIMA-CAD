#include <zima/document/worm_gear_sections.hpp>
#include <zima/document/part_document.hpp>
#include <zima/workspace/model_calculation.hpp>
#include "body_measurement_fixture.hpp"
#include <iostream>
#include <map>
#include <set>
using namespace zima;
using namespace document::gear_geometry;
int main(){try{
    kernel::OcctKernel engine;unsigned cases=0;
    for(unsigned starts:{1u,2u,4u})for(double radius:{0.,.25})for(double module:{.1,2.,10.}) {
        WormParameters p;p.starts=starts;p.module=module;p.cutter_radius=radius;
        const WormProfile profile(p);
        auto part=document::PartDocument::create_default();
        auto feature=document::PartDocument::create_extrusion_container("pending");
        auto sketch=document::worm_transverse_section(feature.id,profile);
        std::map<std::string,unsigned> incidence;
        for(const auto& spline:sketch.bsplines){++incidence[spline.control_point_ids.front()];++incidence[spline.control_point_ids.back()];}
        for(const auto& arc:sketch.arcs){++incidence[arc.start_point_id];++incidence[arc.end_point_id];}
        for(const auto& [id,count]:incidence)require(count==2,"Worm section has an unshared or multiply incident endpoint");
        const auto persisted=sketcher::Sketch::from_serialized(sketch.serialized());
        require(persisted.serialized()==sketch.serialized(),"Worm section changed on native reopen");
        feature.extrusion.sketch_id=sketch.id;feature.extrusion.length_forward=module;
        part.sketches={sketch};part.history={feature};
        const auto calculated=workspace::calculate_part_with_resolved_references(engine,part);
        require(!calculated.empty()&&calculated.back().calculation_errors.empty(),"Worm section is not an ordinary valid native profile");
        const double volume=test::measured_volume(engine,calculated.back()),area=volume/module;
        require(area>pi*profile.rf*profile.rf&&area<pi*profile.ra*profile.ra,"Worm section does not retain its shaft core or tooth spaces");
        std::set<std::string> identities;for(const auto& c:sketch.bsplines)identities.insert(c.id);for(const auto& c:sketch.arcs)identities.insert(c.id);
        p.module*=1.17;
        const auto edited=document::worm_transverse_section(feature.id,WormProfile(p));
        std::set<std::string> changed;for(const auto& c:edited.bsplines)changed.insert(c.id);for(const auto& c:edited.arcs)changed.insert(c.id);
        require(changed==identities,"Worm refinement changed authored curve identity");
        std::cout<<"PASS worm native section starts="<<starts<<", radius="<<radius<<", module="<<module<<", area="<<area<<'\n'<<std::flush;++cases;
    }
    std::cout<<"PASS "<<cases<<" closed native worm profiles and identity/persistence checks.\n";
    for(double module:{.1,2.,10.}) {
        WormParameters parameters;parameters.module=module;
        auto part=document::PartDocument::create_default();
        auto feature=document::PartDocument::create_feature_container("pending");
        auto sketch=document::worm_wheel_blank(feature.id,parameters,-2*module,2*module);
        feature.feature.sketch_id=sketch.id;feature.feature.axis_segment_id=sketch.id+":axis";
        feature.feature.sides[0].operation=document::FeatureSideOperation::Revolution;
        feature.feature.sides[0].rotation_extent=document::FeatureRotationExtent::Full;
        part.sketches={sketch};part.history={feature};
        const auto calculated=workspace::calculate_part_with_resolved_references(engine,part);
        require(!calculated.empty()&&calculated.back().calculation_errors.empty(),"Wheel throat blank is not an ordinary valid Revolution");
        const double a=2*module,r=(parameters.diameter_quotient/2-1)*module;
        const double center=(parameters.diameter_quotient+parameters.wheel_teeth)*module/2;
        const double expected=pi*(2*a*(center*center+r*r)-2*a*a*a/3-
            2*center*(a*std::sqrt(r*r-a*a)+r*r*std::asin(a/r)));
        const auto actual=test::measured_volume(engine,calculated.back());
        require(std::abs(actual-expected)<expected*1e-8,"Wheel throat Revolution differs from independently integrated volume");
        std::cout<<"PASS wheel native throat module="<<module<<", volume="<<actual<<'\n'<<std::flush;
    }
    for(unsigned starts:{1u,2u,4u})for(int hand:{-1,1})for(double module:{.1,2.,10.}) {
        WormParameters parameters;parameters.starts=starts;parameters.hand=hand;parameters.module=module;
        auto part=document::PartDocument::create_default();auto feature=document::PartDocument::create_extrusion_container("pending");
        double bound=0;auto sketch=document::worm_wheel_section(feature.id,parameters,bound);
        std::map<std::string,unsigned> incidence;
        for(const auto& spline:sketch.bsplines){++incidence[spline.control_point_ids.front()];++incidence[spline.control_point_ids.back()];}
        for(const auto& line:sketch.segments){++incidence[line.first_point_id];++incidence[line.second_point_id];}
        for(const auto& [id,count]:incidence)require(count==2,"Wheel section has an unshared or multiply incident endpoint");
        require(sketcher::Sketch::from_serialized(sketch.serialized()).serialized()==sketch.serialized(),"Wheel section changed on reopen");
        feature.extrusion.sketch_id=sketch.id;feature.extrusion.length_forward=module;
        part.sketches={sketch};part.history={feature};
        const auto calculated=workspace::calculate_part_with_resolved_references(engine,part);
        require(!calculated.empty()&&calculated.back().calculation_errors.empty()&&test::measured_volume(engine,calculated.back())>0,
            "Wheel section is not an ordinary valid native profile");
        require(bound<=std::min(1e-5,1e-5*module),"Wheel section exceeded its mathematical approximation bound");
        std::cout<<"PASS wheel native section starts="<<starts<<", hand="<<hand<<", module="<<module<<", bound="<<bound<<'\n'<<std::flush;
    }
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
