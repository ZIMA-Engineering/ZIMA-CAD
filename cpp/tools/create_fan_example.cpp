#include <zima/command_host/host.hpp>
#include <zima/document/loft.hpp>
#include <zima/workspace/loft_operations.hpp>
#include <zima/workspace/profile_operations.hpp>
#include <zima/workspace/appearance_operations.hpp>
#include <zima/kernel/calculated_body_shape.hpp>
#include <zima/kernel/calculation_diagnostics.hpp>
#include <zima/kernel/stable_id.hpp>
#include <zima/viewer/mesh_view.hpp>
#include <QApplication>
#include <QThread>
#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <BRepAdaptor_Curve.hxx>
#include <BRepClass_FaceClassifier.hxx>
#include <BOPTools_AlgoTools3D.hxx>
#include <IntTools_Context.hxx>
#include <TopoDS.hxx>
#include <GProp_GProps.hxx>
#include <TopExp_Explorer.hxx>
#include <chrono>
#include <fstream>
#include <iostream>
#include <numbers>

// Reproducible authoring through ZIMA-CAD's ordinary native modeling operations.
// These original demonstration dimensions are not an engine manufacturer's design.
namespace d=zima::document; namespace w=zima::workspace;
namespace s=zima::sketcher; namespace k=zima::kernel;
using Json=zima::commands::Json;
namespace fs=std::filesystem;
void require(bool ok,const std::string& message){if(!ok)throw std::runtime_error(message);}
struct Station {double radius,chord,angle,sweep,axial,camber,thickness;};
constexpr std::array<Station,9> stations{{
    {310,240,68,0,55,.055,.14}, {430,320,61,-15,48,.058,.12},
    {580,415,54,-38,37,.060,.10}, {750,490,48,-48,25,.058,.085},
    {930,540,42,-25,15,.053,.072}, {1110,565,37,35,12,.046,.062},
    {1270,560,33,112,22,.038,.054}, {1400,535,30,200,40,.030,.048},
    {1560,500,28,270,58,.025,.044}}};

struct Author {
    k::OcctKernel kernel; w::Workspace live; zima::command_host::Host host;
    std::string id,blade; fs::path directory; Json report=Json::array();
    Author(fs::path dir):host(live,kernel,dir),directory(std::move(dir)) {
        auto part=d::PartDocument::create_default();
        part.history.clear();part.sketches.clear();part.constructions.clear();part.history_order.clear();
        d::BodyHistoryGraph graph;blade=graph.create_body("Fan blade");part.set_body_history(graph);
        id=part.document_id;live.add_part(std::move(part));live.activate(id);live.display_top_level(id);
    }
    Json run(const char* command,Json args=Json::object()) {
        std::cout<<"Authoring "<<command<<std::endl;
        auto result=host.execute({{"command",command},{"arguments",args}});
        require(result.ok,std::string(command)+": "+result.message);return result.data;
    }
    d::DocumentSession& session(){return live.open_part(id)->session;}
    void write_model(const fs::path& path,bool independent) {
        if(!independent){session().document().save(path,session().calculated_boundaries());return;}
        const auto temporary=directory/("author-copy-"+k::make_stable_id()+".prtz");
        static_cast<void>(live.save_copy(id,temporary));
        std::vector<k::BodyResult> cache;const auto copy=d::PartDocument::load(temporary,&cache);
        require(copy.document_id!=id&&!cache.empty(),"Independent example copy lost identity or native cache");
        copy.save(path,cache);fs::remove(temporary);
    }
    void colors() {
        const auto edit=w::prepare_appearance_edit(live,id,{},std::string{});
        auto appearance=edit.initial;appearance.body={"#B8CBDC",.27,.85};
        const auto calculations=k::body_calculation_count.load();
        const auto fingerprint=session().calculated_boundaries().back().source_fingerprint;
        static_cast<void>(w::commit_appearance(live,edit,appearance));
        require(k::body_calculation_count.load()==calculations&&
            session().calculated_boundaries().back().source_fingerprint==fingerprint,"Appearance recalculated geometry");
        const auto active=session().document().body_history.active_body_id();
        for(const auto& body:session().document().body_history.bodies())if(body.name=="Spinner") {
            const auto body_id=body.scope.id;
            run("body.activate",{{"body",body_id}});
            const auto body_edit=w::prepare_appearance_edit(live,id,{},body_id);
            auto styled=body_edit.initial;styled.bodies[body_id]={"#174E73",.23,.7};
            static_cast<void>(w::commit_appearance(live,body_edit,styled));
            break;
        }
        run("body.activate",active.empty()?Json::object():Json{{"body",active}});
    }
    void restyle(const char* name) {
        const auto path=directory/name;std::vector<k::BodyResult> cache;
        auto part=d::PartDocument::load(path,&cache);id=part.document_id;
        live.add_part(std::move(part),std::move(cache),path);live.activate(id);live.display_top_level(id);
        colors();write_model(path,std::string(name)=="01-blade.prtz");
        const auto reopened=d::PartDocument::load(path);
        require(reopened.appearance==session().document().appearance,"Appearance lost on reopening");
        capture(path);std::cout<<"Native colors and preview saved: "<<name<<std::endl;
        if(std::string(name)=="01-blade.prtz")verify_edits();
        require(live.remove(id),"Could not close authored preview");
    }
    void capture_saved(const char* name) {
        const auto path=directory/name;std::vector<k::BodyResult> cache;
        auto part=d::PartDocument::load(path,&cache);id=part.document_id;
        live.add_part(std::move(part),std::move(cache),path);live.activate(id);
        capture(path);require(live.remove(id),"Could not close captured example");
    }
    void verify_examples() {
        std::set<std::string> identities;
        for(const auto* name:{"01-blade.prtz","02-fan.prtz"}) {
            const auto path=directory/name;std::vector<k::BodyResult> cached;
            auto document=d::PartDocument::load(path,&cached);const bool fan=std::string(name)=="02-fan.prtz";
            require(identities.insert(document.document_id).second,"Examples share a document identity");
            const auto volume=validate(cached,fan?22:1);k::OcctKernel cold;
            const auto start=std::chrono::steady_clock::now();
            const auto regenerated=w::calculate_part_with_resolved_references(cold,document);
            require(std::abs(validate(regenerated,fan?22:1)-volume)<volume*1e-7,"Saved example did not regenerate equivalently");
            require(document.history.size()==(fan?6u:2u),"Example history is incomplete");
            require(document.appearance.body.color=="#B8CBDC","Example lost its metal color");
            if(fan) {
                const auto& root=document.history.front().loft.sketches.front();
                const auto root_sketch=s::Sketch::from_serialized(root.sketch_serialized);
                // Polynomial Bezier curves stay in their control-point convex
                // hull. Containment of every authored root pole proves that the
                // entire root cap is buried in the convex cylindrical hub.
                const double cylindrical_start=-100+120*std::tan(.5*std::atan2(355.,875.));
                for(const auto& point:root_sketch.points)
                    require(std::hypot(point.x,root.sketch_feature->placement.z)<355-1e-6&&
                        point.y>cylindrical_start+1e-6&&point.y<300-1e-6,"A blade root is exposed outside the hub");
                require(!document.appearance.groups.empty(),"Example lost the white spiral");
                std::set<std::string> faces;
                for(const auto& face:regenerated.back().mesh.triangle_references)faces.insert(face.owner_id+"::"+face.semantic_key);
                for(const auto& group:document.appearance.groups)for(const auto& face:group.faces)
                    require(faces.contains(face),"Regeneration broke a colored face reference");
            }
            id=document.document_id;live.add_part(std::move(document),std::move(cached),path);live.activate(id);
            if(!fan)verify_edits();
            std::cout<<"Verified shipped "<<name<<" in "<<std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count()<<" s"<<std::endl;
        }
        require(live.size()==3,"Both examples could not coexist in one Workspace");
    }
    void verify_edits() {
        const auto original=session().document().history.front();
        for(const auto offset:{12.,-7.,0.}) {
            auto edited=original;
            auto& tip=edited.loft.sketches.back().sketch_feature->placement;
            for(auto& reference:tip.references)if(reference.semantic_key=="origin:plane:xy")reference.offset=stations.back().radius+offset;
            require(w::commit_loft(live,kernel,id,edited),"Section edit did not commit");
            const auto& result=*session().document().find_container(original.id);
            require(result.loft.profiles==original.loft.profiles,"Section edit changed profile identities");
            require(std::abs(result.loft.sketches.back().sketch_feature->placement.z-stations.back().radius-offset)<1e-8,"Section edit lost datum offset");
            validate(session().calculated_boundaries(),1);
            require(session().undo()&&session().redo(),"Section edit Undo/Redo failed");
        }
        std::cout<<"Three successive section offset edits, stable profile identities and Undo/Redo passed"<<std::endl;
    }
    void loft() {
        auto feature=d::create_loft();feature.name="Blade - nine section Blend";
        feature.loft.profiles.clear();feature.loft.sketches.clear();
        for(std::size_t i=0;i<stations.size();++i) {
            const auto& p=stations[i];auto owned=d::create_loft_sketch(feature);
            owned.sketch_feature->name="Section "+std::to_string(i+1)+" - R"+std::to_string(int(p.radius));
            owned.sketch_feature->placement.z=p.radius;
            for(auto& reference:owned.sketch_feature->placement.references)
                if(reference.semantic_key=="origin:plane:xy")reference.offset=p.radius;
            auto sketch=s::Sketch::from_serialized(owned.sketch_serialized);sketch.plane_auto=false;
            // Degree-five Bezier sides: common nose with opposite vertical
            // handles, smooth camber, finite trailing edge; identical topology
            // and profile traversal at every station prevents correspondence twists.
            const auto side=[&](double sign) {
                std::vector<std::array<double,2>> poles;
                const double a=p.angle*std::numbers::pi/180.;
                for(auto q:std::array<std::array<double,2>,6>{{
                        {0,0},{0,sign*p.thickness*.52},{.22,p.camber*1.35+sign*p.thickness*.72},
                        {.58,p.camber*1.3+sign*p.thickness*.42},{.86,p.camber*.45+sign*p.thickness*.12},
                        {1,sign*.0015}}}) {
                    const double u=(q[0]-.42)*p.chord,v=q[1]*p.chord;
                    poles.push_back({p.sweep+u*std::cos(a)-v*std::sin(a),p.axial+u*std::sin(a)+v*std::cos(a)});
                }
                return poles;
            };
            auto upper=side(1),lower=side(-1);
            static_cast<void>(sketch.add_bspline(lower,5));
            static_cast<void>(sketch.add_segment(lower.back()[0],lower.back()[1],upper.back()[0],upper.back()[1]));
            std::ranges::reverse(upper);static_cast<void>(sketch.add_bspline(upper,5));
            feature.loft.profiles.push_back(owned.sketch_feature->id);
            owned.sketch_serialized=sketch.serialized();feature.loft.sketches.push_back(std::move(owned));
        }
        d::resolve_loft_sketches(feature,{});
        for(std::size_t i=0;i<stations.size();++i)
            require(std::abs(feature.loft.sketches[i].sketch_feature->placement.z-stations[i].radius)<1e-8,
                "Section datum offset was not resolved");
        require(w::commit_loft(live,kernel,id,feature),"Blade creation failed");
        require(session().undo(),"Blade Undo failed");require(session().redo(),"Blade Redo failed");
        auto trim_sketch=s::Sketch::create_default();trim_sketch.plane_auto=false;
        trim_sketch.plane=s::SketchPlane::XZ;trim_sketch.refresh_default_frame();
        static_cast<void>(trim_sketch.add_circle(0,0,1500));
        static_cast<void>(trim_sketch.add_circle(0,0,2200));
        auto trim=d::PartDocument::create_feature_container(trim_sketch.id);
        trim.name="Tip - cylindrical trim R1500";trim.combine_mode=d::CombineMode::Subtract;
        trim.feature.symmetric=true;trim.feature.sides[0].length=1200;
        w::commit_profile(live,kernel,id,trim,w::ProfileEditMode::Create,trim_sketch);
        save("01-blade.prtz",1);
    }
    void spinner() {
        run("body.create",{{"name","Spinner"}});
        auto sketch=s::Sketch::create_default();sketch.plane_auto=false;
        const auto curve=sketch.add_segment(0,-975,355,-100);
        static_cast<void>(sketch.add_segment(355,-100,355,300));
        static_cast<void>(sketch.add_segment(355,300,0,300));
        static_cast<void>(sketch.add_segment(0,300,0,-975));
        const auto axis=sketch.add_segment(0,-1050,0,350);sketch.set_segment_centerline(axis,true);
        auto feature=d::PartDocument::create_feature_container(sketch.id);feature.name="Spinner - full Revolution";
        sketch.owner_container_id=feature.id;feature.feature.axis_segment_id=axis;
        feature.feature.sides[0].operation=d::FeatureSideOperation::Revolution;
        feature.feature.sides[0].rotation_extent=d::FeatureRotationExtent::Full;
        w::commit_profile(live,kernel,id,feature,w::ProfileEditMode::Create,sketch);
        k::FaceReference target;
        for(const auto& face:session().calculated_boundaries().back().mesh.triangle_references)
            if(face.owner_id==feature.id&&face.semantic_key.find(curve)!=std::string::npos)target=face;
        require(target.valid(),"Spinner curved face not found");
        spiral(target);round_hub(feature.id);
    }
    void round_hub(const std::string& revolution) {
        const auto& input=session().calculated_boundaries().back();
        std::vector<k::CalculatedTopologyReference> references;
        for(const auto& edge:input.mesh.edges)if(edge.reference.owner_id==revolution)
            references.emplace_back(edge.reference);
        const auto topology=k::read_calculated_body_topology(input,references);
        std::vector<k::EdgeReference> joints;
        for(std::size_t i=0;i<references.size();++i)for(const auto& edge:topology.referenced_shapes[i]) {
            BRepAdaptor_Curve curve(TopoDS::Edge(edge));
            if(curve.GetType()!=GeomAbs_Circle)continue;
            const auto circle=curve.Circle();
            const auto& reference=std::get<k::EdgeReference>(references[i]);
            if(std::abs(circle.Radius()-355)<1e-7&&circle.Location().Distance(gp_Pnt(0,-100,0))<1e-7&&
                std::ranges::find(joints,reference)==joints.end())joints.push_back(reference);
        }
        require(joints.size()==1,"Cone-to-hub circular edge is not uniquely resolved");
        const auto& edge=*joints.begin();
        const auto fillet=run("fillet.create",{{"name","Hub - cone transition Fillet R120"},{"radius_mm",120},
            {"routes",Json::array({Json{{"edges",Json::array({Json{{"owner",edge.owner_id},{"key",edge.semantic_key}}})}}})}})
            .at("container").get<std::string>();
        validate(session().calculated_boundaries(),2);
        require(session().undo()&&!session().document().find_container(fillet),"Hub Fillet Undo failed");
        require(session().redo()&&session().document().find_container(fillet),"Hub Fillet Redo failed");
        require(session().document().find_container(fillet)->edge_treatment.routes.front().front()==edge,
            "Hub Fillet lost its native edge reference");
    }
    void spiral(const k::FaceReference& target) {
        auto sketch=s::Sketch::create_default();sketch.plane_auto=false;
        sketch.plane=s::SketchPlane::XZ;sketch.refresh_default_frame();
        std::vector<std::array<double,2>> inner,outer;
        for(unsigned i=0;i<=64;++i) {
            const double t=i/64.,angle=3*std::numbers::pi*t+.35,r=22+278*t,width=14+18*t;
            inner.push_back({(r-width/2)*std::cos(angle),(r-width/2)*std::sin(angle)});
            outer.push_back({(r+width/2)*std::cos(angle),(r+width/2)*std::sin(angle)});
        }
        static_cast<void>(sketch.add_bspline(outer,3,false,false,1e-6,true));
        static_cast<void>(sketch.add_segment(outer.back()[0],outer.back()[1],inner.back()[0],inner.back()[1]));
        std::ranges::reverse(inner);static_cast<void>(sketch.add_bspline(inner,3,false,false,1e-6,true));
        static_cast<void>(sketch.add_segment(inner.back()[0],inner.back()[1],outer.front()[0],outer.front()[1]));
        auto feature=d::PartDocument::create_feature_container(sketch.id);
        feature.name="Spiral - projected face split";feature.placement.y=-1100;
        feature.feature.type=d::FeatureType::Projection;feature.feature.projection.output=d::ProjectionOutput::Split;
        d::ExtrusionParameters::EndTarget selected;selected.reference=target;feature.feature.projection.targets={selected};
        const auto before=validate(session().calculated_boundaries(),2);
        std::cout<<"Authoring spiral Projection Split"<<std::endl;
        w::commit_profile(live,kernel,id,feature,w::ProfileEditMode::Create,sketch);
        const auto after=validate(session().calculated_boundaries(),2);
        require(std::abs(after-before)<before*1e-7,"Spiral face split changed solid volume: "+std::to_string(before)+" -> "+std::to_string(after));
        const auto body=session().document().body_history.active_body_id();
        const auto edit=w::prepare_appearance_edit(live,id,{},body);auto appearance=edit.initial;
        k::SurfaceGroup group{k::make_stable_id(),"White spiral",body,{"#F7F2DF",.35,.05},{}};
        // Build the filled source through the ordinary planar-Feature adapter:
        // Projection's curve-only requests deliberately retain open chains.
        auto footprint_document=session().document();
        auto& planar=std::ranges::find(footprint_document.history,feature.id,&d::HistoryContainer::id)->feature;
        planar.type=d::FeatureType::Modeling;planar.result_type=d::ProfileResultType::Surface;
        for(auto& side:planar.sides)side.operation=d::FeatureSideOperation::None;
        k::ProjectionRequest region;
        for(const auto& op:footprint_document.kernel_operations())if(op.owner_id==feature.id) {
            if(const auto* request=std::get_if<k::ExtrusionRequest>(&op.primitive))region.profiles.push_back(*request);
            if(const auto* group=std::get_if<k::FeatureGroupRequest>(&op.primitive))
                for(const auto& child:group->children)if(const auto* request=std::get_if<k::ExtrusionRequest>(&child))region.profiles.push_back(*request);
        }
        const auto footprints=k::authored_planar_regions(region);
        require(!footprints.empty(),"Spiral has no authored footprint");
        std::vector<k::CalculatedTopologyReference> references;
        for(const auto& [owner,key]:w::appearance_faces(live,edit))references.emplace_back(k::FaceReference{owner,key,{}});
        const auto topology=k::read_calculated_body_topology(session().calculated_boundaries().back(),references);
        Handle(IntTools_Context) context=new IntTools_Context;
        for(std::size_t i=0;i<references.size();++i)for(const auto& face:topology.referenced_shapes[i]) {
            gp_Pnt point;gp_Pnt2d uv;
            require(BOPTools_AlgoTools3D::PointInFace(TopoDS::Face(face),point,uv,context)==0,"Cannot classify split face");
            if(point.Y()>0)continue;const gp_Pnt projected(point.X(),-1100,point.Z());
            if(std::ranges::any_of(footprints,[&](const auto& region){return BRepClass_FaceClassifier(TopoDS::Face(region),projected,1e-6).State()==TopAbs_IN;})) {
                const auto& ref=std::get<k::FaceReference>(references[i]);group.faces.push_back(ref.owner_id+"::"+ref.semantic_key);break;
            }
        }
        require(!group.faces.empty(),"No spiral face was classified inside its exact Sketch footprint");
        appearance.groups.push_back(std::move(group));static_cast<void>(w::commit_appearance(live,edit,appearance));
    }
    void shaft() {
        run("body.create",{{"name","Shaft"}});
        auto sketch=s::Sketch::create_default();sketch.plane_auto=false;
        const std::vector<std::array<double,2>> outline{{0,300},{210,300},{210,450},{200,460},
            {150,460},{145,465},{145,1120},{125,1140},{125,1340},{115,1350},{0,1350},{0,300}};
        for(std::size_t i=1;i<outline.size();++i)static_cast<void>(sketch.add_segment(
            outline[i-1][0],outline[i-1][1],outline[i][0],outline[i][1]));
        const auto axis=sketch.add_segment(0,250,0,1400);sketch.set_segment_centerline(axis,true);
        auto feature=d::PartDocument::create_feature_container(sketch.id);feature.name="Shaft - stepped Revolution";
        feature.feature.axis_segment_id=axis;feature.feature.sides[0].operation=d::FeatureSideOperation::Revolution;
        feature.feature.sides[0].rotation_extent=d::FeatureRotationExtent::Full;
        w::commit_profile(live,kernel,id,feature,w::ProfileEditMode::Create,sketch);
    }
    void rotor() {
        spinner();shaft();
        run("body.activate");
        run("pattern.create",{{"source",blade},{"name","Fan - 20 blades"},{"mode","circular"},
            {"local_axis","y"},{"count",20},{"full_circle",true}});
        run("body.activate");save("02-fan.prtz",22);
    }
    double validate(const std::vector<k::BodyResult>& result,unsigned expected) {
        require(!result.empty(),"No calculated history");
        for(const auto& boundary:result)require(boundary.calculation_errors.empty(),"Unresolved history");
        const auto shape=k::read_calculated_body_shape(result.back());
        require(!shape.IsNull()&&BRepCheck_Analyzer(shape).IsValid(),"Invalid BRep");
        unsigned solids{};for(TopExp_Explorer it(shape,TopAbs_SOLID);it.More();it.Next())++solids;
        require(solids==expected,"Unexpected solid count: "+std::to_string(solids));
        unsigned tips{},hubs{},shaft_main{},shaft_journal{},hub_rounds{};
        for(TopExp_Explorer it(shape,TopAbs_FACE);it.More();it.Next()) {
            BRepAdaptor_Surface surface(TopoDS::Face(it.Current()));
            if(surface.GetType()==GeomAbs_Torus&&std::abs(surface.Torus().MinorRadius()-120)<1e-7) {
                const auto torus=surface.Torus();
                const double center_y=-100+120*std::tan(.5*std::atan2(355.,875.));
                require(std::abs(torus.MajorRadius()-235)<1e-7&&
                    torus.Location().Distance(gp_Pnt(0,center_y,0))<1e-6&&
                    std::abs(std::abs(torus.Axis().Direction().Y())-1)<1e-10,
                    "R120 transition does not satisfy the cone/cylinder tangency equations");
                ++hub_rounds;
            }
            if(surface.GetType()!=GeomAbs_Cylinder)continue;
            const auto cylinder=surface.Cylinder();
            if(std::abs(cylinder.Radius()-355)<1e-7)++hubs;
            if(std::abs(cylinder.Radius()-145)<1e-7)++shaft_main;
            if(std::abs(cylinder.Radius()-125)<1e-7)++shaft_journal;
            if(std::abs(cylinder.Radius()-1500)>1e-7)continue;
            require(std::hypot(cylinder.Location().X(),cylinder.Location().Z())<1e-7&&
                std::abs(std::abs(cylinder.Axis().Direction().Y())-1)<1e-10,"Blade tip left the common fan cylinder");++tips;
        }
        // The symmetric cut retains separate native patches on the two sides
        // of its Sketch plane; both lie on the same exact coaxial cylinder.
        require(tips==(expected>=21?40u:2u),"Wrong number of exact cylindrical tip patches: "+std::to_string(tips));
        if(expected==22)require(hubs==1&&shaft_main==1&&shaft_journal==1&&hub_rounds==1,
            "Hub or shaft diameters or R120 transition changed");
        GProp_GProps props;
        const auto integration_error=BRepGProp::VolumeProperties(shape,props,1e-9);
        require(std::isfinite(integration_error)&&integration_error<1e-7,"Volume integration did not converge");
        require(props.Mass()>0,"Nonpositive volume: "+std::to_string(props.Mass()));return props.Mass();
    }
    void save(const char* name,unsigned solids) {
        colors();
        const auto volume=validate(session().calculated_boundaries(),solids);
        fs::create_directories(directory);const auto path=directory/name;
        write_model(path,std::string(name)=="01-blade.prtz");
        std::vector<k::BodyResult> cache;auto reopened=d::PartDocument::load(path,&cache);
        require(reopened.history.size()==session().document().history.size(),"History lost on reopen");
        require(std::abs(validate(cache,solids)-volume)<volume*1e-8,"Saved geometry changed");
        k::OcctKernel cold;const auto start=std::chrono::steady_clock::now();
        const auto regenerated=w::calculate_part_with_resolved_references(cold,reopened);
        const auto elapsed=std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count();
        require(std::abs(validate(regenerated,solids)-volume)<volume*1e-7,"Regenerated geometry changed");
        report.push_back({{"file",name},{"solids",solids},{"volume_mm3",volume},{"cold_regeneration_seconds",elapsed},
            {"save_reopen",true},{"valid_brep",true}});
        std::cout<<report.back().dump()<<std::endl;
        capture(path);
    }
    void capture(const fs::path& path) {
        zima::viewer::MeshView view;view.resize(1400,1100);
        view.set_mesh(session().calculated_boundaries().back().mesh);
        const auto appearance=w::part_appearance(session().document());
        std::map<std::string,k::SurfaceStyle> owners,faces;
        for(const auto& [owner,body]:appearance.owner_bodies)
            if(const auto style=appearance.bodies.find(body);style!=appearance.bodies.end())owners["\x1f"+owner]=style->second;
        for(const auto& group:appearance.groups)for(const auto& face:group.faces) {
            const auto separator=face.find("::");
            if(separator!=std::string::npos)faces["\x1f"+face.substr(0,separator)+"\x1f"+face.substr(separator+2)]=group.style;
        }
        view.set_body_surface_styles(appearance.body,{},std::move(owners),std::move(faces));
        view.set_display_mode(zima::viewer::DisplayMode::Shaded);
        for(auto reference:{zima::viewer::ReferenceVisibility::Origins,zima::viewer::ReferenceVisibility::Points,
                zima::viewer::ReferenceVisibility::Axes,zima::viewer::ReferenceVisibility::Planes,
                zima::viewer::ReferenceVisibility::Sketches,zima::viewer::ReferenceVisibility::Dimensions})
            view.set_reference_visibility(reference,false);
        view.set_camera_frame({900,-6000,700},{-900,6000,-700},{0,0,1},
            zima::viewer::ProjectionMode::Orthographic,4000,35);
        if(path.stem()=="02-fan")view.set_camera_frame({0,-6000,0},{0,1,0},{0,0,1},
            zima::viewer::ProjectionMode::Orthographic,3400,35);
        view.show();QApplication::processEvents();
        const auto& vertices=session().calculated_boundaries().back().mesh.vertices;
        view.fit_points(std::vector<k::Vec3>(vertices.begin(),vertices.end()));
        for(int i=0;i<8;++i){QApplication::processEvents();QThread::msleep(30);}
        auto image=path;image.replace_extension(".png");
        require(view.grabFramebuffer().save(QString::fromStdWString(image.wstring())),"Preview capture failed");
        if(path.stem()=="02-fan") {
            view.set_camera_frame({5000,3500,1800},{-5000,-3500,-1800},{0,0,1},
                zima::viewer::ProjectionMode::Orthographic,4000,35);
            view.fit_points(std::vector<k::Vec3>(vertices.begin(),vertices.end()));
            for(int i=0;i<8;++i){QApplication::processEvents();QThread::msleep(30);}
            require(view.grabFramebuffer().save(QString::fromStdWString((path.parent_path()/"02-fan-oblique.png").wstring())),"Oblique preview capture failed");
        }
    }
};
int main(int argc,char** argv) {
    QApplication application(argc,argv);
    try {require(argc==2||argc==3,"Usage: zima_create_fan_example OUTPUT_DIRECTORY [--restyle|--verify|--capture]");Author author(fs::absolute(argv[1]));
        if(argc==3&&std::string(argv[2])=="--verify")author.verify_examples();
        else if(argc==3&&std::string(argv[2])=="--capture"){author.capture_saved("01-blade.prtz");author.capture_saved("02-fan.prtz");}
        else if(argc==3){require(std::string(argv[2])=="--restyle","Unknown option");author.restyle("01-blade.prtz");author.restyle("02-fan.prtz");}
        else {author.loft();author.rotor();}
        return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
