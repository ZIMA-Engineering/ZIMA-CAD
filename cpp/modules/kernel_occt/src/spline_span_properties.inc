#include "rectangular_surface_integrals.hpp"

bool spline_span_volume_properties(const TopoDS_Shape& shape,GProp_GProps& tensor,double& volume,
        bool parallel=true) {
    // Keep OCCT's established shared-solid accounting in the uncommon case
    // where the same solid TShape occurs more than once in an aggregate.
    std::unordered_set<const TopoDS_TShape*> solids;
    for(TopExp_Explorer it(shape,TopAbs_SOLID);it.More();it.Next())
        if(!solids.insert(it.Current().TShape().get()).second)return false;
    std::vector<TopoDS_Face> domains;std::vector<bool> offset_spans;bool split=false;
    for(TopExp_Explorer it(shape,TopAbs_FACE);it.More();it.Next()) {
        const auto face=TopoDS::Face(it.Current());
        if(face.Orientation()!=TopAbs_FORWARD&&face.Orientation()!=TopAbs_REVERSED)continue;
        auto spans=rectangular_spline_spans(face);
        if(spans.empty()){domains.push_back(face);offset_spans.push_back(false);}
        else {
            split=true;domains.insert(domains.end(),spans.begin(),spans.end());
            offset_spans.insert(offset_spans.end(),spans.size(),BRepAdaptor_Surface(face).GetType()==GeomAbs_OffsetSurface);
        }
    }
    if(!split)return false;
    gp_XYZ sum(0,0,0);std::size_t count=0;
    for(TopExp_Explorer it(shape,TopAbs_VERTEX);it.More();it.Next(),++count)
        sum+=BRep_Tool::Pnt(TopoDS::Vertex(it.Current())).XYZ();
    if(!count)throw std::runtime_error("OCCT rational volume integration failed");
    const gp_Pnt location(sum/static_cast<double>(count));
    std::vector<GProp_GProps> tensors(domains.size()),masses(domains.size());
    const auto integrate=[&](std::size_t index) {
        const auto& domain=domains[index];
        if(offset_spans[index])if(auto properties=rectangular_surface_integrals::calculate(domain,location)) {
            tensors[index]=*properties;masses[index]=*properties;return;
        }
        BRepGProp_Face face(domain);BRepGProp_Domain trim(domain);
        BRepGProp_Vinert contribution;contribution.SetLocation(location);
        const auto error=offset_spans[index]?0.:contribution.Perform(face,trim,1e-12);
        BRepGProp_Face gk_face(domain,true);BRepGProp_Domain gk_trim(domain);
        BRepGProp_VinertGK gk;gk.SetLocation(location);
        const auto gk_error=gk.Perform(gk_face,gk_trim,1e-12,offset_spans[index],offset_spans[index]);
        if(!std::isfinite(error)||error<0||!std::isfinite(gk_error)||gk_error<0)
            throw std::runtime_error("OCCT rational volume integration failed");
        tensors[index]=offset_spans[index]?GProp_GProps(gk):GProp_GProps(contribution);masses[index]=gk;
    };
    // Independent domains use the same integrators and tolerance. Accumulate in
    // the original order after joining, preserving deterministic cancellation
    // and moment origins. Small inputs retain the ordinary serial path.
    const auto workers=parallel&&domains.size()>=16?
        std::min<std::size_t>(4,std::max(1u,std::thread::hardware_concurrency())):1;
    if(workers==1)for(std::size_t i=0;i<domains.size();++i)integrate(i);
    else {
        std::atomic_size_t cursor{0};std::vector<std::future<void>> jobs;
        for(std::size_t worker=0;worker<workers;++worker)jobs.push_back(std::async(std::launch::async,[&] {
            for(auto i=cursor.fetch_add(1);i<domains.size();i=cursor.fetch_add(1))integrate(i);
        }));
        for(auto& job:jobs)job.get();
    }
    tensor=GProp_GProps(location);GProp_GProps mass(location);
    for(std::size_t i=0;i<domains.size();++i){tensor.Add(tensors[i]);mass.Add(masses[i]);}
    volume=mass.Mass();return true;
}
