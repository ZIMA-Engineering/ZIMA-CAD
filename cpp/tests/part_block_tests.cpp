#include <zima/workspace/part_block.hpp>
#include <zima/workspace/part_transactions.hpp>
#include <zima/kernel/occt_kernel.hpp>
#include <iostream>
#include <cmath>

using namespace zima;
namespace fs=std::filesystem;
using namespace zima::document;
namespace {
void require(bool ok,const char* msg){if(!ok)throw std::runtime_error(msg);}
void profile(PartDocument& part,const std::vector<std::pair<double,double>>& pts,double width,bool cut=false){
    if(part.body_history.bodies().empty()) {
        auto graph=part.body_history;
        const auto id=graph.create_body("Body");
        graph.activate(id);
        part.set_body_history(std::move(graph));
    }
    auto sketch=sketcher::Sketch::create_default();
    for(std::size_t n=0;n<pts.size();++n) {
        auto [x,y]=pts[n];auto [u,v]=pts[(n+1)%pts.size()];
        static_cast<void>(sketch.add_segment(x,y,u,v));
    }
    auto item=PartDocument::create_feature_container(sketch.id);
    item.feature.type=FeatureType::Modeling;
    item.feature.sides[0].operation=FeatureSideOperation::Extrusion;
    item.feature.sides[0].length=width/2;
    item.feature.symmetric=true;
    item.combine_mode=cut?CombineMode::Subtract:CombineMode::Add;
    sketch.owner_container_id=item.id;
    part.sketches.push_back(sketch);part.history.push_back(item);
    part.insert_history_entry(PartHistoryKind::Feature,item.id);
}
void calculate(workspace::Workspace& live,const kernel::OcctKernel& engine,const std::string& id){
    workspace::PartCalculationPolicy policy;policy.reject_errors=true;
    static_cast<void>(workspace::regenerate_part(live,engine,id,policy));
}
}
int main(int argc,char** argv)try{
    kernel::OcctKernel engine;
    auto folder=fs::absolute(argc>1?fs::path(argv[1]):fs::path("part-block-test"));
    fs::create_directories(folder);
    for(int test=0;test<3;++test){
        auto src=PartDocument::create_default();
        src.name=test==0?"Snap-A-2-Hook":test==1?"Snap-A-2-Slot":"TwoSteps";
        if(test==0)profile(src,{{0,0},{11,0},{11,1.5},{8,3},{8,1.5},{0,1.5}},6);
        if(test==1){
            profile(src,{{7.8,1.4},{11.2,1.4},{11.2,4},{7.8,4}},6.4);
            src.user_parameters["block_operation"]="SUBTRACT";
            src.user_parameter_order.push_back("block_operation");
            src.user_parameter_values["block_operation"][""]="SUBTRACT";
        }
        if(test==2) {
            profile(src,{{-3,-3},{3,-3},{3,3},{-3,3}},6);
            profile(src,{{-1,-1},{1,-1},{1,1},{-1,1}},14,true);
        }
        const auto path=folder/(src.name+".prtz");
        workspace::Workspace live;
        live.add_part(src,{},path);
        calculate(live,engine,src.document_id);
        auto& origin=live.open_part(src.document_id)->session;
        origin.document().save(path,origin.calculated_boundaries());
        const auto source=workspace::read_body_link_source(live,path);
        auto host=PartDocument::create_default();
        const auto id=host.document_id;
        if(test==0)profile(host,{{-4,-6},{0,-6},{0,6},{-4,6}},10);
        if(test==1)profile(host,{{0,1.7},{20,1.7},{20,3.7},{0,3.7}},10);
        if(test==2)profile(host,{{-10,-10},{10,-10},{10,10},{-10,10}},4);
        live.add_part(host);
        calculate(live,engine,id);
        auto marker=workspace::create_part_block();marker.name="A";
        workspace::select_block_source(marker,source);
        marker.block->linked=test==2;
        if(test==2)marker.placement.x=4;
        require(workspace::commit_part_block(live,engine,id,marker,&source),"No block");
        auto& session=live.open_part(id)->session;
        auto volume=[&]{auto body=session.calculated_boundaries().back();engine.ensure_body_properties(body);return body.volume;};
        const auto expected=test==0?480.+(11*1.5+3*1.5/2)*6:test==1?400.-3.4*2*6.4:1600.+36*2-4*6;
        std::cout<<src.name<<" volume "<<volume()<<" expected "<<expected<<std::endl;
        require(std::abs(volume()-expected)<1e-5,"Wrong volume");
        auto edited=session.document();
        edited.cfd_studies={{"s","Profile","profile","section|body",{{"airfoilSpeed","12"}}},
                            {"w","Wing","wing","sketch|",{{"wingSpan","2"}}}};
        workspace::commit_part_document_metadata(live,id,edited);
        require(workspace::step_part_document_history(live,id,false)&&session.document().cfd_studies.empty(),"CFD undo");
        require(workspace::step_part_document_history(live,id,true)&&session.document().cfd_studies==edited.cfd_studies,"CFD redo");
        const auto stored=folder/(src.name+"-host.prtz");
        session.document().save(stored,session.calculated_boundaries());
        auto roundtrip=PartDocument::load(stored);
        require(roundtrip.cfd_studies==edited.cfd_studies,"CFD round trip");
        auto p=*roundtrip.find_container(marker.id);
        require(p.block&&p.block->linked==(test==2)&&p.block->members.size()==src.history.size(),"Round trip");
        calculate(live,engine,id);
        require(session.document().find_container(p.id)->block->members==p.block->members,"Changed identities");
        require(!workspace::commit_part_block(live,engine,id,*session.document().find_container(p.id)),"Unchanged OK");
        if(test==2) {
            const auto& mesh=session.calculated_boundaries().back().mesh;
            bool left=false,right=false;
            for(auto pt:mesh.vertices)if(std::abs(pt.z-3.)<1.e-6) {
                left|=std::abs(pt.x-1.)<1.e-6;
                right|=std::abs(pt.x-7.)<1.e-6;
            }
            require(left&&right,"Placement did not carry the stock and cut to X=4");
            std::cout<<"Check live source edit"<<std::endl;
            auto changed=live.open_part(src.document_id)->session.document();
            const auto first=changed.history.front().id;
            changed.find_container(first)->feature.sides[0].length=4;
            auto new_shape=workspace::calculate_part_with_resolved_references(engine,changed);
            workspace::commit_part_document(live,src.document_id,std::move(changed),std::move(new_shape));
            require(std::abs(volume()-expected)<1.e-5,"Unsaved source propagated before Regenerate");
            std::cout<<"Check explicit Regenerate"<<std::endl;
            calculate(live,engine,id);
            require(std::abs(volume()-expected-64.)<1.e-5,"Explicit Regenerate did not use active source");
            require(session.document().find_container(p.id)->block->members==p.block->members,"Changed member IDs");
            require(workspace::step_part_document_history(live,src.document_id,false),"Source undo");
            calculate(live,engine,id);
            require(std::abs(volume()-expected)<1.e-5,"Reverting source did not refresh the block");
            std::cout<<"Check lost source"<<std::endl;
            auto missing=roundtrip;
            workspace::Workspace isolated;
            missing.find_container(p.id)->block->source_path="missing-source.prtz";
            workspace::refresh_part_blocks(isolated,missing,stored);
            require(missing.reference_errors.contains(p.id)&&missing.find_container(p.id)->placement==p.placement,
                "Missing source discarded placement");
        }
        require(workspace::explode_part_block(live,id,p.id),"No explode");
        require(!session.document().find_container(p.id)->block,"Still linked");
        require(workspace::step_part_document_history(live,id,false)&&session.document().find_container(p.id)->block,"Undo");
        require(workspace::step_part_document_history(live,id,true)&&!session.document().find_container(p.id)->block,"Redo");
        calculate(live,engine,id);
        require(std::abs(volume()-expected)<1e-5,"Explode changed geometry");
    }
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
