#pragma once
#include <zima/document/sheet_tab.hpp>
#include <zima/viewer/picking.hpp>
#include <map>
#include <set>

namespace zima::app {
// Command-local index into the already calculated input. A skin can survive
// a Boolean with an entirely new edge key. Its adjoining end cap still names
// the generator vertex, independently of the sweep and axis directions.
class SheetTabSelection {
    using Key=std::pair<std::string,std::string>;
public:
    struct Rim {
        std::string source;
        bool second;
        document::SheetTabRim binding;
    };
    SheetTabSelection(const document::PartDocument& doc,const kernel::ViewerMesh& mesh,
            const std::map<std::string,kernel::SheetMaterialDefinition>& cylinders) {
        using namespace kernel;
        std::map<std::string,document::SheetTabGenerator> generators;
        for(const auto& [id,cylinder]:cylinders) {
            try {generators.emplace(id,document::sheet_tab_generator(doc,cylinder));}
            catch(const std::invalid_argument&) {continue;}
        }
        for(const auto& edge:mesh.edges) {
            const auto& sides=edge.edge_treatment_side_references;
            if(sides.size()!=2)continue;
            const auto& id=sides[0].sheet_owner;
            const auto found=generators.find(id);
            if(found==generators.end())continue;
            if(auto picked=document::sheet_tab_edge(edge,found->second,cylinders.at(id)))
                rims_.emplace(Key{edge.reference.owner_id,edge.reference.semantic_key},
                    Rim{id,picked->second,std::move(picked->rim)});
        }
    }
    const Rim* resolve(const viewer::ViewerCandidate& candidate)const {
        if(candidate.kind!=viewer::CandidateKind::Edge)return nullptr;
        const auto it=rims_.find({candidate.owner_id,candidate.semantic_key});
        return it==rims_.end()?nullptr:&it->second;
    }
    std::set<viewer::EdgeKey> wire(const document::SheetTabParameters& tab,const std::string& path)const {
        std::set<viewer::EdgeKey> result;
        for(const auto& [key,rim]:rims_)if(rim.source==tab.source_id&&rim.second==tab.second_end&&
                (tab.rim?(!tab.rim->missing&&kernel::edge_reference_matches_or_descends_from(rim.binding.edge,tab.rim->edge)):
                         tab.offset>=rim.binding.lower&&tab.offset<=rim.binding.upper))
            result.insert({key.first,key.second,path});
        return result;
    }
private:
    std::map<Key,Rim> rims_;
};
}
