#include "../research/component_inputs.hpp"
#include <iostream>

namespace {
using namespace zima;
using namespace research;

void check(bool value) {if(!value)throw std::runtime_error("Component input contract failed");}
template<class F> void reject(F attempt) {
    try {attempt();} catch(const std::invalid_argument&) {return;}
    throw std::runtime_error("Invalid binding accepted");
}
auto component(const std::string& id,bool sheet) {
    auto part=document::PartDocument::create_default();
    part.document_id=id;
    part.user_parameters["turn"]="90";
    auto& f=part.history.emplace_back();
    f.id=id+"-feature";
    f.feature_kind=sheet?document::FeatureKind::Bend:document::FeatureKind::Feature;
    if(sheet)f.bend.angle_degrees=90;
    else {
        f.feature.sides[0].operation=document::FeatureSideOperation::Revolution;
        f.feature.sides[0].angle_degrees=90;
    }
    const auto key=sheet?"parameter:angle":"parameter:side0_angle";
    part.dimension_identifiers.synchronize({{f.id,key,"Turn",document::DimensionQuantity::Angle}});
    const auto name=part.dimension_identifiers.identifier(f.id,key);
    check(workspace::relation_inputs(part,{}).contains(name));
    part.relations=name+" = turn\nrequire(turn > 0)\n";
    return part;
}
void run() {
    auto top=assembly::AssemblyDocument::create_default();
    auto sub=assembly::AssemblyDocument::create_default();
    top.document_id="layout";
    sub.document_id="corner";
    sub.user_parameters["turn"]="90";
    const auto attach=[](auto& parent,std::string occurrence,std::string id) {
        auto& child=parent.components.emplace_back();
        child.occurrence_id=occurrence;
        child.source_document_id=id;
        if(id=="corner")child.source_kind=assembly::ComponentSourceKind::Assembly;
    };
    attach(top,"corner-1","corner");
    attach(sub,"elbow-1","elbow");
    attach(sub,"elbow-2","elbow");
    attach(sub,"plate-1","plate");
    attach(sub,"variant","elbow:family:45");
    auto elbow=component("elbow",false),plate=component("plate",true),variant=component("elbow:family:45",false);
    plate.document_units["Angle"]="rad";
    std::map<Port,Units> declared;
    for(const auto& id:{"elbow","plate","corner","elbow:family:45"})declared[{id,"turn"}]=angle;
    const auto turn=[](double x,double y) {
        if(std::hypot(x,y)<1.e-10)throw std::invalid_argument("No tangent");
        // Incoming unit X, outgoing vector (x,y,0). Use unsigned sweep.
        return document::RelationInput{{std::atan2(std::abs(y),x)*180/std::numbers::pi,angle}};
    };
    const auto sixty=turn(1,std::sqrt(3.)),fortyFive=turn(1,1);
    const Binding primary{sub,"elbow-1","turn",sixty};
    for(double deg:{60.,45.,120.,60.}) {
        const auto radians=deg*std::numbers::pi/180;
        const auto measured=turn(std::cos(radians),std::sin(radians));
        const auto inherited=DraftInputs(declared,{},{{top,"corner-1","turn",measured}}).prepare(sub);
        const document::RelationInput forwarded{{std::stod(inherited.user_parameters.at("turn")),angle}};
        DraftInputs draft(declared,{{"layout",{"corner"}}},{{inherited,"plate-1","turn",forwarded},
            {inherited,"elbow-1","turn",forwarded},{inherited,"elbow-2","turn",forwarded},
            {inherited,"variant","turn",fortyFive}});
        check(std::abs(draft.prepare(elbow).history.front().feature.sides[0].angle_degrees-deg)<1.e-9);
        check(std::abs(draft.prepare(plate).history.front().bend.angle_degrees-deg)<1.e-9);
        check(std::abs(draft.prepare(variant).history.front().feature.sides[0].angle_degrees-45)<1.e-9);
    }
    reject([&]{DraftInputs(declared,{},{primary,{sub,"elbow-2","turn",fortyFive}});});
    reject([&]{DraftInputs(declared,{{"elbow",{"layout"}},{"layout",{"corner"}}},{primary});});
    reject([&]{DraftInputs(declared,{{"corner",{"corner"}}},{primary});});
    reject([&]{DraftInputs(declared,{},{{top,"elbow-1","turn",sixty}});});
    reject([&]{DraftInputs({},{},{primary});});
    reject([&]{auto b=primary;b.measurement.calculated=true;DraftInputs(declared,{},{b});});
    reject([&]{auto b=primary;b.measurement.value.units=length;DraftInputs(declared,{},{b});});
    reject([&]{auto b=elbow;b.relations+="turn = 45\n";DraftInputs(declared,{},{primary}).prepare(b);});
    reject([&]{DraftInputs(declared,{},{{sub,"elbow-1","turn",turn(1,0)}}).prepare(elbow);});
    reject([&]{turn(0,0);});
    check(elbow.history.front().feature.sides[0].angle_degrees==90&&plate.history.front().bend.angle_degrees==90);
    check(sub.user_parameters.at("turn")=="90");
}
}
int main() {
    try {run();std::cout<<"Component angle drafts and rejection checks passed\n";return 0;}
    catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
