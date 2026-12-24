#include "graded_volume_mesh.hpp"
#include <numbers>
#include "fem_mesh_domains.hpp"

#include <zima/kernel/calculated_body_shape.hpp>
#include <BRepBuilderAPI_MakeVertex.hxx>
#include <BRepBuilderAPI_Copy.hxx>
#include <BRepExtrema_DistShapeShape.hxx>
#include <BRepClass3d_SolidClassifier.hxx>
#include <BRep_Tool.hxx>
#include <BRepTools.hxx>
#include <BRepAlgoAPI_Common.hxx>
#include <BRepAlgoAPI_Cut.hxx>
#include <sstream>
#include <BRep_Builder.hxx>
#include <TopoDS_Iterator.hxx>
#include <NCollection_IndexedMap.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_ShapeMapHasher.hxx>
#include <TopoDS.hxx>
#include <gmsh.h>
#include <algorithm>
#include <cmath>
#include <limits>
#include <mutex>
#include <set>
#include <stdexcept>
#include <tuple>
#include <unordered_map>

static_assert(GMSH_API_VERSION_MAJOR==4&&GMSH_API_VERSION_MINOR==15&&GMSH_API_VERSION_PATCH==2);

namespace zima::app {
namespace {
class GmshSession {
public:
    GmshSession(){gmsh::initialize(0,nullptr,false);}
    ~GmshSession(){try{gmsh::finalize();}catch(...){}}
    GmshSession(const GmshSession&)=delete;
    GmshSession& operator=(const GmshSession&)=delete;
};

[[noreturn]] void invalid_mesh() {
    throw std::runtime_error("The FEM generator returned an invalid mesh.");
}
}

// Carry the selected trimmed faces, edges and vertices through the private
// partition. A coordinate match would attach loads to the wrong sheet.
static void partition_stock(kernel::CalculatedBodyTopology& source,
                            const std::vector<std::string>& regions) {
    auto refs=source.referenced_shapes;
    for(auto& row:refs)row.clear();
    BRep_Builder builder;
    TopoDS_Compound result;builder.MakeCompound(result);
    NCollection_List<TopoDS_Shape> stock;
    for(const auto& data:regions) {
        TopoDS_Compound material;builder.MakeCompound(material);
        TopoDS_Shape region;
        if(!data.empty()) {
            std::istringstream input(data);
            BRepTools::Read(region,input,builder);if(region.IsNull())invalid_mesh();
            stock.Append(region);
        }
        // Touching spot-welded sheets have coincident faces and deliberately
        // independent topology. Process one original solid at a time.
        for(TopExp_Explorer it(source.shape,TopAbs_SOLID);it.More();it.Next()) {
            const auto collect=[&](auto& op,const auto& tools) {
                NCollection_List<TopoDS_Shape> args;args.Append(it.Current());
                op.SetArguments(args);op.SetTools(tools);op.SetNonDestructive(true);op.Build();
                if(!op.IsDone()||op.HasErrors()||op.Shape().IsNull())invalid_mesh();
                if(!TopExp_Explorer(op.Shape(),TopAbs_SOLID).More())return;
                builder.Add(material,op.Shape());
                NCollection_IndexedMap<TopoDS_Shape,TopTools_ShapeMapHasher> mapped,original;
                TopExp::MapShapes(op.Shape(),mapped);TopExp::MapShapes(it.Current(),original);
                for(std::size_t i=0;i<refs.size();++i)for(const auto& item:source.referenced_shapes[i]) {
                    if(!original.Contains(item))continue;
                    if(mapped.Contains(item))refs[i].push_back(item);
                    else for(const auto& child:op.Modified(item))
                        if(child.ShapeType()==item.ShapeType()&&mapped.Contains(child))refs[i].push_back(child);
                }
            };
            if(data.empty()) {
                BRepAlgoAPI_Cut cut;collect(cut,stock);
            } else {
                NCollection_List<TopoDS_Shape> tools;tools.Append(region);
                BRepAlgoAPI_Common common;collect(common,tools);
            }
        }
        if(!TopExp_Explorer(material,TopAbs_SOLID).More())invalid_mesh();
        builder.Add(result,material);
    }
    for(const auto& row:refs)if(row.empty())invalid_mesh();
    source.shape=result;source.referenced_shapes=std::move(refs);
}

static FemVolumeMesh generate_mesh(
        const kernel::BodyResult& source,const document::FemDefinition& authored_definition,
        const FemProgressCallback& progress,const FemAssemblyMeshDefinition* assembly,
        std::vector<std::size_t>* element_bodies,const TopoDS_Shape* volume=nullptr,
        const std::function<double(kernel::Vec3)>& sizing={}) {
    document::require_resolved_fem_conditions(authored_definition);
    // Only the selected analysis binds regions. Inspection points sample the
    // solution, while loads for another analysis must not partition its mesh.
    auto definition=authored_definition;
    std::erase_if(definition.conditions,[&](const auto& condition){
        return !document::fem_condition_applies_to_analysis(condition.kind,definition.analysis,document::fem_thermal_expansion(definition));
    });
    report_fem_progress(progress,FemProgressPhase::PreparingGeometry);
    static std::mutex mutex;
    const std::lock_guard lock(mutex);
    const auto& controls=definition.mesh;
    double maximum_size=controls.maximum_size_mm;
    for(const auto& face:source.mesh.triangle_references)
        if(face.sheet_thickness>0)
            maximum_size=std::min(maximum_size,face.sheet_thickness/controls.elements_through_thickness);
    if(maximum_size<controls.minimum_size_mm)
        throw std::invalid_argument("Invalid FEM volume mesh controls.");
    try {
        std::vector<kernel::CalculatedTopologyReference> references;
        std::vector<std::size_t> reference_offsets;
        for(const auto& condition:definition.conditions) {
            reference_offsets.push_back(references.size());
            for(const auto& ref:condition.references) {
                if(condition.projected_sketch||condition.region==document::FemRegionKind::Surface)references.emplace_back(kernel::FaceReference{ref.owner_id,ref.semantic_key,ref.instance_path});
                else if(condition.region==document::FemRegionKind::Curve)references.emplace_back(kernel::EdgeReference{ref.owner_id,ref.semantic_key,ref.instance_path});
                else references.emplace_back(kernel::VertexReference{ref.owner_id,ref.semantic_key,ref.instance_path});
            }
        }
        // Gmsh can modify imported topology caches. The exact source snapshot
        // continues to belong to CAD and is reused unchanged by other views.
        auto native=volume?kernel::CalculatedBodyTopology{*volume,{}}:
                          kernel::read_calculated_body_topology(source,references);
        std::vector<TopoDS_Shape> bodies;
        FemMeshDomains domains;
        if(assembly) {
            const bool stock=!assembly->stock_regions.empty();
            if(stock) {
                partition_stock(native,assembly->stock_regions);
                if(assembly->stock_regions.back().empty())domains.local_material=assembly->stock_regions.size()-1;
            }else if(source.kernel_shape!=kernel::kernel_body_compound||source.kernel_compound_bodies.empty())invalid_mesh();
            for(TopoDS_Iterator child(native.shape);child.More();child.Next())bodies.push_back(child.Value());
            if(bodies.size()!=(stock?assembly->stock_regions.size():source.kernel_compound_bodies.size()))invalid_mesh();
            domains.weld_interfaces=assembly->weld_interfaces;
            domains.bonded_bodies=assembly->bonded_bodies;domains.condition_bodies=assembly->condition_bodies;
        }
        const auto condition_shape=[&](const std::string& id)->TopoDS_Shape {
            if(!assembly)return native.shape;
            const auto targets=domains.condition_bodies.find(id);
            if(targets==domains.condition_bodies.end()||targets->second.empty())invalid_mesh();
            BRep_Builder builder;TopoDS_Compound compound;builder.MakeCompound(compound);
            std::set<std::size_t> unique;
            for(auto body:targets->second) {
                if(body>=bodies.size()||!unique.insert(body).second)invalid_mesh();
                builder.Add(compound,bodies[body]);
            }
            return compound;
        };
        if(assembly)for(std::size_t i=0;i<definition.conditions.size();++i) {
            const auto& condition=definition.conditions[i];
            NCollection_IndexedMap<TopoDS_Shape,TopTools_ShapeMapHasher> members;
            TopExp::MapShapes(condition_shape(condition.id),members);
            for(std::size_t row=0;row<condition.references.size();++row)
                for(const auto& shape:native.referenced_shapes[reference_offsets[i]+row])
                    if(!members.Contains(shape))throw std::runtime_error("The condition geometry is unavailable on the FEM source.");
        }
        std::vector<kernel::ProjectedMeshRegion> projections(definition.conditions.size());
        const auto project=[&](std::size_t index) {
            const auto& condition=definition.conditions[index];
            if(!condition.placement.reference_valid)
                throw std::runtime_error("The condition placement is unresolved.");
            const auto request=document::fem_condition_projection_request(condition);
            std::vector<TopoDS_Shape> faces;
            for(std::size_t row=0;row<condition.references.size();++row) {
                const auto& target=native.referenced_shapes[reference_offsets[index]+row];
                faces.insert(faces.end(),target.begin(),target.end());
            }
            return kernel::project_calculated_mesh_region(condition_shape(condition.id),request,faces,
                condition.projected_sketch->surface_seeds,condition.projected_sketch->surface_region_keys);
        };
        for(std::size_t index=0;index<definition.conditions.size();++index) {
            const auto& condition=definition.conditions[index];
            if(condition.projected_sketch&&condition.projected_sketch->project_to_body)
                projections[index]=project(index);
        }
        BRepBuilderAPI_Copy copy(native.shape,true,false);
        auto input=copy.Shape();
        const GmshSession session;
        gmsh::option::setNumber("General.Terminal",0);
        gmsh::option::setNumber("General.NumThreads",1);
        gmsh::option::setNumber("Mesh.MeshSizeMin",controls.minimum_size_mm);
        gmsh::option::setNumber("Mesh.MeshSizeMax",maximum_size);
        gmsh::option::setNumber("Mesh.ElementOrder",static_cast<int>(controls.order));
        gmsh::model::add("fem");
        gmsh::vectorpair imported;
        std::map<int,std::size_t> volume_regions;
        if(assembly) {
            for(std::size_t body=0;body<bodies.size();++body) {
                NCollection_IndexedMap<TopoDS_Shape,TopTools_ShapeMapHasher> solids;
                TopExp::MapShapes(bodies[body],TopAbs_SOLID,solids);
                if(solids.IsEmpty())invalid_mesh();
                for(int i=1;i<=solids.Extent();++i) {
                    auto solid=copy.ModifiedShape(solids(i));gmsh::vectorpair entities;
                    gmsh::model::occ::importShapesNativePointer(&solid,entities,true);
                    if(entities.size()!=1||entities.front().first!=3)invalid_mesh();
                    if(!volume_regions.emplace(entities.front().second,domains.region_bodies.size()).second)
                        throw std::runtime_error("FEM source Bodies overlap in volume.");
                    domains.region_bodies.push_back(body);imported.push_back(entities.front());
                }
            }
        } else gmsh::model::occ::importShapesNativePointer(&input,imported,true);
        std::erase_if(imported,[](const auto& entity){return entity.first!=3;});
        if(imported.empty())invalid_mesh();
        struct Region {std::string id;int dimension;std::vector<int> tags;};
        std::vector<Region> regions;
        bool partition_regions=false;
        struct Embedding {int dimension,tag,support_dimension,support;};
        std::vector<Embedding> embeddings;
        std::map<std::tuple<double,double,double>,int> embedded_origins;
        const auto import=[&](const TopoDS_Shape& member,int dimension) {
            gmsh::vectorpair entities;
            gmsh::model::occ::importShapesNativePointer(&member,entities,true);
            if(entities.size()!=1||entities.front().first!=dimension)
                throw std::runtime_error("The condition geometry is unavailable on the FEM source.");
            return entities.front().second;
        };
        const auto bind=[&](const TopoDS_Shape& shape,int dimension) {return import(copy.ModifiedShape(shape),dimension);};
        for(std::size_t index=0;index<definition.conditions.size();++index) {
            const auto& condition=definition.conditions[index];
            if(!condition.placement.reference_valid)
                throw std::runtime_error("The condition placement is unresolved.");
            Region region{condition.id,static_cast<int>(condition.region),{}};
            if(condition.cylindrical_region) {
                auto resolved=condition;document::refresh_fem_cylindrical_region(resolved,source.mesh);
                const auto& c=*resolved.cylindrical_region;
                if(!c.reference_valid)throw std::runtime_error("Select coaxial cylindrical body faces.");
                std::vector<TopoDS_Shape> faces;
                for(std::size_t row=0;row<condition.references.size();++row) {
                    const auto& target=native.referenced_shapes[reference_offsets[index]+row];
                    faces.insert(faces.end(),target.begin(),target.end());
                }
                for(const auto& face:kernel::cylindrical_calculated_mesh_region(faces,c.origin,c.axis,c.radius,c.length_mm,c.reversed))
                    region.tags.push_back(import(face,2));
                partition_regions=true;
            } else if(condition.projected_sketch&&!condition.projected_sketch->project_to_body) {
                partition_regions=true;
                for(const auto& shape:kernel::planar_calculated_mesh_region(condition_shape(condition.id),
                        document::fem_condition_planar_request(condition)))
                    region.tags.push_back(import(shape,region.dimension));
            }else if(condition.projected_sketch) {
                // Resolve each authored patch against the unchanged source.
                // Fragment all patches together below: a preceding partition
                // must not split the next condition's single face reference
                // into multiple targets with only one retained-region seed.
                if(!projections[index].faces.empty()||!projections[index].curves.empty())partition_regions=true;
                for(const auto& face:projections[index].faces)region.tags.push_back(import(face,2));
                for(const auto& curve:projections[index].curves) {
                    // A projected curve can reach a face boundary or cross
                    // another condition. Plain embedding leaves independent
                    // endpoint nodes there; fragment it with the source just
                    // like a projected face so every contact is conformal.
                    region.tags.push_back(import(curve.edge,1));
                }
            }else if(condition.references.empty()&&condition.region==document::FemRegionKind::Point) {
                const auto& p=condition.placement;
                const gp_Pnt origin(p.x,p.y,p.z);
                const auto key=std::tuple{p.x,p.y,p.z};
                if(const auto existing=embedded_origins.find(key);existing!=embedded_origins.end())
                    region.tags.push_back(existing->second);
                constexpr double coincidence=1e-7;
                const auto support_shape=condition_shape(condition.id);
                if(region.tags.empty())
                    for(TopExp_Explorer vertex(support_shape,TopAbs_VERTEX);vertex.More();vertex.Next()) {
                        const auto point=TopoDS::Vertex(vertex.Current());
                        if(BRep_Tool::Pnt(point).Distance(origin)<=coincidence)
                            region.tags.push_back(bind(point,0));
                    }
                if(region.tags.empty()) {
                    const auto exact_point=BRepBuilderAPI_MakeVertex(origin).Vertex();
                    NCollection_IndexedMap<TopoDS_Shape,TopTools_ShapeMapHasher> faces;
                    TopExp::MapShapes(support_shape,TopAbs_FACE,faces);
                    std::vector<TopoDS_Shape> supports;
                    for(int i=1;i<=faces.Extent();++i) {
                        BRepExtrema_DistShapeShape distance(exact_point,faces(i));
                        if(distance.IsDone()&&distance.Value()<=coincidence)supports.push_back(faces(i));
                    }
                    int dimension=2;
                    if(supports.empty()) {
                        dimension=3;
                        for(TopExp_Explorer solid(support_shape,TopAbs_SOLID);solid.More();solid.Next()) {
                            BRepClass3d_SolidClassifier classifier(solid.Current(),origin,coincidence);
                            if(classifier.State()==TopAbs_IN)supports.push_back(solid.Current());
                        }
                    }
                    if(assembly&&!supports.empty()) {
                        const int point=import(exact_point,0);
                        embedded_origins.emplace(key,point);region.tags.push_back(point);
                    } else if(supports.size()==1) {
                        const int entity=bind(supports.front(),dimension);
                        const int point=gmsh::model::occ::addPoint(p.x,p.y,p.z);
                        embeddings.push_back({0,point,dimension,entity});
                        embedded_origins.emplace(key,point);
                        region.tags.push_back(point);
                    }
                }
            }else for(std::size_t i=0;i<condition.references.size();++i)
                for(const auto& shape:native.referenced_shapes.at(reference_offsets[index]+i))
                    region.tags.push_back(bind(shape,region.dimension));
            if(region.tags.empty())throw std::runtime_error("The condition geometry is unavailable on the FEM source.");
            std::ranges::sort(region.tags);
            region.tags.erase(std::unique(region.tags.begin(),region.tags.end()),region.tags.end());
            regions.push_back(std::move(region));
        }
        // Imprint the analytic discs on a disposable copy. The OCC fragment
        // map identifies their triangles, including splits by load regions.
        std::vector<std::vector<int>> spot_tags;
        if(partition_regions||assembly) {
            // Fragment private mesh inputs together so that planar/projected
            // regions, including internal ones, share the actual mesh nodes.
            // The output map preserves every condition's exact entity group.
            gmsh::vectorpair region_entities;
            for(const auto& region:regions)for(int tag:region.tags) {
                const std::pair entity{region.dimension,tag};
                if(std::ranges::find(region_entities,entity)==region_entities.end())
                    region_entities.push_back(entity);
            }
            if(assembly)for(const auto& spot:assembly->spot_interfaces) {
                if(spot.patch) {
                    TopoDS_Shape face;BRep_Builder builder;
                    std::istringstream input(spot.patch->brep);
                    BRepTools::Read(face,input,builder);
                    if(face.IsNull()||face.ShapeType()!=TopAbs_FACE)invalid_mesh();
                    const int tag=import(face,2);
                    region_entities.emplace_back(2,tag);spot_tags.push_back({tag});
                    continue;
                }
                const auto& d=spot.disc;
                const auto p=d.centre,n=d.normal;
                const int tag=gmsh::model::occ::addDisk(p.x,p.y,p.z,d.radius,d.radius,-1,{n.x,n.y,n.z});
                region_entities.emplace_back(2,tag);
                spot_tags.push_back({tag});
            }
            gmsh::vectorpair fragments;
            std::vector<gmsh::vectorpair> mapping;
            // Gmsh preserves boundary correspondence only when the lower
            // dimensional inputs precede their owning volumes.
            std::ranges::sort(region_entities);
            if(region_entities.empty())gmsh::model::occ::fragment(imported,{},fragments,mapping);
            else gmsh::model::occ::fragment(region_entities,imported,fragments,mapping);
            if(mapping.size()!=imported.size()+region_entities.size())invalid_mesh();
            if(assembly) {
                std::map<int,std::size_t> replacements;
                for(std::size_t i=0;i<imported.size();++i) {
                    const auto region=volume_regions.at(imported[i].second);
                    bool found=false;
                    for(const auto& [dimension,tag]:mapping[region_entities.size()+i])if(dimension==3) {
                        const auto [it,inserted]=replacements.emplace(tag,region);
                        if(!inserted&&it->second!=region)
                            throw std::runtime_error("FEM source Bodies overlap in volume.");
                        found=true;
                    }
                    if(!found)invalid_mesh();
                }
                volume_regions=std::move(replacements);
            }
            for(std::size_t i=0;i<spot_tags.size();++i) {
                auto& tags=spot_tags[i];
                const auto found=std::ranges::find(region_entities,std::pair{2,tags.front()});
                if(found==region_entities.end())invalid_mesh();
                tags.clear();
                double area=0;
                for(const auto& [dim,tag]:mapping[found-region_entities.begin()])if(dim==2) {
                    double part=0;gmsh::model::occ::getMass(2,tag,part);
                    area+=part;tags.push_back(tag);
                }
                const auto r=assembly->spot_interfaces[i].disc.radius;
                const auto& patch=assembly->spot_interfaces[i].patch;
                const double expected=patch?patch->area:std::numbers::pi*r*r;
                if(!(area>0)||std::abs(area-expected)>expected*1e-7)
                    throw std::runtime_error("The FEM mesh does not cover both contact faces of every weld segment.");
            }
            for(auto& region:regions) {
                std::vector<int> tags;
                for(int tag:region.tags) {
                    const auto found=std::ranges::find(region_entities,std::pair{region.dimension,tag});
                    const auto index=std::size_t(found-region_entities.begin());
                    for(const auto& [dimension,replacement]:mapping[index])
                        if(dimension==region.dimension)tags.push_back(replacement);
                }
                std::ranges::sort(tags);
                tags.erase(std::unique(tags.begin(),tags.end()),tags.end());
                if(tags.empty())invalid_mesh();
                region.tags=std::move(tags);
            }
            imported=std::move(fragments);
            std::erase_if(imported,[](const auto& entity){return entity.first!=3;});
            if(imported.empty())invalid_mesh();
            embeddings.clear();
        }
        gmsh::model::occ::synchronize();
        if(sizing) {
            gmsh::option::setNumber("Mesh.MeshSizeExtendFromBoundary",0);
            gmsh::option::setNumber("Mesh.MeshSizeFromPoints",0);
            gmsh::model::mesh::setSizeCallback([sizing](int,int,double x,double y,double z,double) {
                return sizing({x,y,z});
            });
        }
        // Refine only circular contact rims. Respect requests for a finer
        // mesh and leave all other curves under ordinary mesh size control.
        for(std::size_t i=0;i<spot_tags.size();++i)for(int tag:spot_tags[i]) {
            if(assembly->spot_interfaces[i].patch)continue;
            gmsh::vectorpair boundary;
            gmsh::model::getBoundary({{2,tag}},boundary,false,false);
            for(const auto& [dim,curve]:boundary)if(dim==1) {
                std::string type;gmsh::model::getType(1,curve,type);
                // OCC can represent an equal-radii disk as an ellipse.
                if(type!="Circle"&&type!="Ellipse")continue;
                double length=0;gmsh::model::occ::getMass(1,curve,length);
                const auto r=assembly->spot_interfaces[i].disc.radius;
                if(std::abs(length-2.*std::numbers::pi*r)>1e-7*r)continue;
                const double count=std::max(32.,std::ceil(length/maximum_size));
                if(count>1e6)invalid_mesh();
                gmsh::model::mesh::setTransfiniteCurve(curve,int(count)+1);
            }
        }
        for(const auto& embedding:embeddings)
            gmsh::model::mesh::embed(embedding.dimension,{embedding.tag},embedding.support_dimension,embedding.support);
        std::vector<int> physical_groups;
        for(const auto& region:regions)
            physical_groups.push_back(gmsh::model::addPhysicalGroup(region.dimension,region.tags));
        report_fem_progress(progress,FemProgressPhase::GeneratingMesh);
        gmsh::model::mesh::generate(3);

        // Curving the midside nodes onto CAD can invert an otherwise valid
        // linear tetrahedron. Check the complete high-order Jacobian before
        // publishing the mesh, and untangle only when that check requires it.
        report_fem_progress(progress,FemProgressPhase::CheckingMesh);
        if(controls.order==document::FemElementOrder::Quadratic) {
            std::vector<std::size_t> cells,connectivity;
            gmsh::model::mesh::getElementsByType(11,cells,connectivity);
            const auto valid=[&] {
                std::vector<double> minimum;
                gmsh::model::mesh::getElementQualities(cells,minimum,"minDetJac");
                return !cells.empty()&&minimum.size()==cells.size()&&
                    std::ranges::all_of(minimum,[](double value){return std::isfinite(value)&&value>0;});
            };
            if(!valid()) {
                report_fem_progress(progress,FemProgressPhase::OptimizingMesh);
                gmsh::model::mesh::optimize("HighOrder");
                report_fem_progress(progress,FemProgressPhase::CheckingMesh);
                if(!valid())throw std::runtime_error("The FEM mesh contains an invalid tetrahedron.");
            }
        }

        report_fem_progress(progress,FemProgressPhase::ReadingMesh);
        FemVolumeMesh result;
        result.order=controls.order;
        auto& viewer=result.surface;
        std::vector<std::size_t> node_tags;
        std::vector<double> coordinates,parameters;
        gmsh::model::mesh::getNodes(node_tags,coordinates,parameters,-1,-1,false,false);
        if(node_tags.empty()||node_tags.size()>std::numeric_limits<std::uint32_t>::max()||
                coordinates.size()!=node_tags.size()*3)invalid_mesh();
        std::unordered_map<std::size_t,std::uint32_t> indices;
        indices.reserve(node_tags.size());
        viewer.vertices.reserve(node_tags.size());
        for(std::size_t i=0;i<node_tags.size();++i) {
            const auto x=coordinates[i*3],y=coordinates[i*3+1],z=coordinates[i*3+2];
            if(!std::isfinite(x)||!std::isfinite(y)||!std::isfinite(z)||
                    !indices.emplace(node_tags[i],static_cast<std::uint32_t>(i)).second)invalid_mesh();
            viewer.vertices.push_back({x,y,z});
        }
        const auto node_index=[&](std::size_t tag) {
            const auto found=indices.find(tag);
            if(found==indices.end())invalid_mesh();
            return found->second;
        };
        const bool quadratic=controls.order==document::FemElementOrder::Quadratic;
        std::vector<int> types;
        std::vector<std::vector<std::size_t>> elements,nodes;
        const std::array<int,3> region_types{15,quadratic?8:1,quadratic?9:2};
        const std::array<std::size_t,3> region_sizes{1,quadratic?3u:2u,quadratic?6u:3u};
        for(std::size_t i=0;i<regions.size();++i) {
            const auto& region=regions[i];
            const auto dimension=static_cast<std::size_t>(region.dimension);
            FemMeshConditionRegion group{static_cast<document::FemRegionKind>(dimension),{},{}};
            gmsh::model::mesh::getNodesForPhysicalGroup(region.dimension,physical_groups[i],node_tags,coordinates);
            if(node_tags.empty())invalid_mesh();
            for(const auto tag:node_tags)group.nodes.push_back(node_index(tag));
            std::ranges::sort(group.nodes);
            group.nodes.erase(std::unique(group.nodes.begin(),group.nodes.end()),group.nodes.end());
            std::set<std::size_t> element_tags;
            for(const auto entity:region.tags) {
                gmsh::model::mesh::getElements(types,elements,nodes,region.dimension,entity);
                if(types.empty())invalid_mesh();
                for(std::size_t block=0;block<types.size();++block) {
                    const auto size=region_sizes[dimension];
                    if(types[block]!=region_types[dimension]||nodes[block].size()!=elements[block].size()*size)invalid_mesh();
                    for(std::size_t e=0;e<elements[block].size();++e) {
                        if(!element_tags.insert(elements[block][e]).second)continue;
                        std::array<std::uint32_t,6> element{};
                        for(std::size_t j=0;j<size;++j) {
                            element[j]=node_index(nodes[block][e*size+j]);
                            if(!std::ranges::binary_search(group.nodes,element[j]))invalid_mesh();
                        }
                        group.elements.push_back(element);
                    }
                }
            }
            if(const auto condition=std::ranges::find(definition.conditions,region.id,&document::FemCondition::id);
                    condition!=definition.conditions.end())group.cylinder=document::fem_cylindrical_support(*condition,source.mesh);
            if(group.elements.empty()||!result.condition_regions.emplace(region.id,std::move(group)).second)invalid_mesh();
        }

        for(std::size_t i=0;i<spot_tags.size();++i)for(int tag:spot_tags[i]) {
            gmsh::model::mesh::getElements(types,elements,nodes,2,tag);
            if(types.empty())invalid_mesh();
            for(std::size_t block=0;block<types.size();++block) {
                const auto stride=region_sizes[2];
                if(types[block]!=region_types[2]||elements[block].empty()||
                   nodes[block].size()!=elements[block].size()*stride)invalid_mesh();
                for(std::size_t j=0;j<nodes[block].size();j+=stride) {
                    std::array<std::uint32_t,3> key{};
                    for(unsigned k=0;k<3;++k)key[k]=node_index(nodes[block][j+k]);
                    std::ranges::sort(key);
                    if(!domains.spot_faces.emplace(key,assembly->spot_interfaces[i].supports).second)
                        throw std::runtime_error("Spot welds must not overlap.");
                }
            }
        }
        std::unordered_map<std::size_t,std::size_t> element_regions;
        if(assembly)for(const auto& [volume,region]:volume_regions) {
            gmsh::model::mesh::getElements(types,elements,nodes,3,volume);
            for(const auto& block:elements)for(auto tag:block)
                if(!element_regions.emplace(tag,region).second)invalid_mesh();
        }
        gmsh::model::mesh::getElements(types,elements,nodes,3);
        const std::size_t tetrahedron_size=quadratic?10:4;
        for(std::size_t block=0;block<types.size();++block) {
            if(types[block]!=(quadratic?11:4)||nodes[block].size()!=elements[block].size()*tetrahedron_size)invalid_mesh();
            for(std::size_t offset=0;offset<nodes[block].size();offset+=tetrahedron_size) {
                std::array<std::uint32_t,10> tetrahedron{};
                for(std::size_t i=0;i<tetrahedron_size;++i)tetrahedron[i]=node_index(nodes[block][offset+i]);
                result.tetrahedra.push_back(tetrahedron);
                if(assembly) {
                    const auto found=element_regions.find(elements[block][offset/tetrahedron_size]);
                    if(found==element_regions.end())invalid_mesh();
                    domains.element_regions.push_back(found->second);
                }
            }
        }
        if(result.tetrahedra.empty())invalid_mesh();
        if(volume)return result;
        std::set<std::array<std::uint32_t,3>> unbound_faces;
        std::set<std::array<std::uint32_t,2>> unbound_edges;
        std::set<std::uint32_t> unbound_nodes;
        const auto ordered=[](auto values){std::ranges::sort(values);return values;};
        for(const auto& [id,group]:result.condition_regions) {
            unbound_nodes.insert(group.nodes.begin(),group.nodes.end());
            for(const auto& element:group.elements) {
                if(group.kind==document::FemRegionKind::Surface)
                    unbound_faces.insert(ordered(std::array{element[0],element[1],element[2]}));
                if(group.kind==document::FemRegionKind::Curve)
                    unbound_edges.insert(ordered(std::array{element[0],element[1]}));
            }
        }
        for(const auto& cell:result.tetrahedra) {
            if(unbound_nodes.empty()&&unbound_faces.empty()&&unbound_edges.empty())break;
            for(std::size_t vertex=0;vertex<tetrahedron_size;++vertex)unbound_nodes.erase(cell[vertex]);
            for(unsigned a=0;a<4;++a)for(unsigned b=a+1;b<4;++b) {
                unbound_edges.erase(ordered(std::array{cell[a],cell[b]}));
                for(unsigned c=b+1;c<4;++c)
                    unbound_faces.erase(ordered(std::array{cell[a],cell[b],cell[c]}));
            }
        }
        if(!unbound_nodes.empty()||!unbound_faces.empty()||!unbound_edges.empty())
            throw std::runtime_error("The condition geometry is unavailable on the FEM source.");

        if(assembly) {
            auto partitioned=partition_fem_mesh_domains(result,domains);
            element_bodies->reserve(domains.element_regions.size());
            for(auto region:domains.element_regions)element_bodies->push_back(domains.region_bodies[region]);
            return partitioned;
        }

        std::set<std::pair<std::uint32_t,std::uint32_t>> drawn_edges;
        const auto add_edge=[&](std::uint32_t a,std::uint32_t b,
                std::optional<std::uint32_t> midpoint) {
            if(!drawn_edges.emplace(std::min(a,b),std::max(a,b)).second)return;
            kernel::ViewerEdge edge;
            edge.points.push_back(viewer.vertices[a]);
            if(midpoint)edge.points.push_back(viewer.vertices[*midpoint]);
            edge.points.push_back(viewer.vertices[b]);
            viewer.edges.push_back(std::move(edge));
        };
        gmsh::vectorpair exterior;
        gmsh::model::getBoundary(imported,exterior,true,false,false);
        std::map<std::array<std::uint32_t,3>,std::pair<std::size_t,unsigned>> face_cells;
        for(std::size_t i=0;i<result.tetrahedra.size();++i) {
            const auto& cell=result.tetrahedra[i];
            for(unsigned a=0;a<4;++a)for(unsigned b=a+1;b<4;++b)for(unsigned c=b+1;c<4;++c) {
                auto& owner=face_cells[ordered(std::array{cell[a],cell[b],cell[c]})];
                owner.first=i;++owner.second;
            }
        }
        const std::size_t triangle_size=quadratic?6:3;
        for(const auto& [dimension,entity]:exterior) {
            if(dimension!=2)invalid_mesh();
            gmsh::model::mesh::getElements(types,elements,nodes,dimension,entity);
            for(std::size_t block=0;block<types.size();++block) {
                if(types[block]!=(quadratic?9:2)||nodes[block].size()!=elements[block].size()*triangle_size)invalid_mesh();
                for(std::size_t offset=0;offset<nodes[block].size();offset+=triangle_size) {
                    const auto a=node_index(nodes[block][offset]);
                    const auto b=node_index(nodes[block][offset+1]);
                    const auto c=node_index(nodes[block][offset+2]);
                    const auto owner=face_cells.find(ordered(std::array{a,b,c}));
                    if(owner==face_cells.end()||owner->second.second!=1)invalid_mesh();
                    result.surface_elements.insert(result.surface_elements.end(),quadratic?4:1,owner->second.first);
                    if(quadratic) {
                        const auto ab=node_index(nodes[block][offset+3]);
                        const auto bc=node_index(nodes[block][offset+4]);
                        const auto ca=node_index(nodes[block][offset+5]);
                        viewer.triangles.insert(viewer.triangles.end(),{a,ab,ca,ab,b,bc,ca,bc,c,ab,bc,ca});
                        add_edge(a,b,ab);add_edge(b,c,bc);add_edge(c,a,ca);
                    } else {
                        viewer.triangles.insert(viewer.triangles.end(),{a,b,c});
                        add_edge(a,b,{});add_edge(b,c,{});add_edge(c,a,{});
                    }
                }
            }
        }
        if(viewer.triangles.empty())invalid_mesh();
        return result;
    }catch(const std::runtime_error&) {
        throw;
    }catch(const std::invalid_argument&) {
        throw;
    }catch(...) {
        throw std::runtime_error("FEM mesh generation failed.");
    }
}

FemVolumeMesh graded_volume_mesh(const TopoDS_Shape& volume,double minimum,double maximum,
        const std::function<double(kernel::Vec3)>& sizing,const FemProgressCallback& progress) {
    document::FemDefinition definition;
    definition.mesh.order=document::FemElementOrder::Linear;
    definition.mesh.minimum_size_mm=minimum;
    definition.mesh.maximum_size_mm=maximum;
    return generate_mesh({},definition,progress,nullptr,nullptr,&volume,sizing);
}

FemVolumeMesh generate_fem_volume_mesh(const kernel::BodyResult& source,
        const document::FemDefinition& definition,const FemProgressCallback& progress) {
    return generate_mesh(source,definition,progress,nullptr,nullptr);
}
FemAssemblyVolumeMesh generate_fem_assembly_volume_mesh(const kernel::BodyResult& source,
        const document::FemDefinition& definition,const FemAssemblyMeshDefinition& domains,
        const FemProgressCallback& progress) {
    FemAssemblyVolumeMesh result;
    result.mesh=generate_mesh(source,definition,progress,&domains,&result.element_bodies);
    return result;
}
}
