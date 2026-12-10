#pragma once
#include <zima/document/part_document.hpp>
#include <type_traits>

namespace zima::document {
// A profile is either in Part::sketches or embedded in its owning surface/Loft.
// Keep dependency, relocation and explicit refresh on the same definition walk.
template<class Feature,class Visit>
void visit_linked_sketch_definitions(Feature& feature,const Visit& visit) {
    using Text=std::conditional_t<std::is_const_v<Feature>,const std::string,std::string>;
    if(feature.feature_kind==FeatureKind::Feature&&feature.feature.linked_sketch)
        visit(feature,static_cast<Text*>(nullptr));
    const auto boundary=[&](auto& value) {
        if(value.sketch_feature&&value.sketch_feature->feature.linked_sketch)
            visit(*value.sketch_feature,&value.sketch_serialized);
    };
    if(feature.feature_kind==FeatureKind::GeneralSurface)
        for(auto& value:feature.general_surface.boundaries)boundary(value);
    if(feature.feature_kind==FeatureKind::Loft)
        for(auto& value:feature.loft.sketches)boundary(value);
}
}
