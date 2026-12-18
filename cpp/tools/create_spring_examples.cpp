// Reproducible, editable native teaching models. These demonstrate kinematics;
// the dimensions are authored examples, not certified catalogue equivalents.
#include "../tests/profile_solid_fixture.hpp"
#include "../tests/sweep_test_support.hpp"
#include <zima/workspace/model_calculation.hpp>
#include <zima/workspace/flexibility_operations.hpp>
#include <zima/workspace/solid_state_operations.hpp>
#include <zima/document/body_flexibility.hpp>
#include <zima/assembly/assembly_document.hpp>
#include <zima/document/physical_properties.hpp>
#include <zima/kernel/calculated_body_shape.hpp>
#include <zima/kernel/solid_straightening.hpp>
#include <zima/kernel/boolean_face_ancestry.hpp>
#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <BRepBndLib.hxx>
#include <Bnd_Box.hxx>
#include <GProp_GProps.hxx>
#include <TopExp_Explorer.hxx>
#include <chrono>
#include <iostream>
#include <numbers>

using namespace zima;
namespace fs=std::filesystem;
void require(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
void modernize_leaf_profile(document::HistoryContainer& feature) {
    require(feature.feature_kind==document::FeatureKind::Extrusion &&
        feature.extrusion.extent_mode==document::ProfileExtentMode::Symmetric,
        "Expected a symmetric teaching-model extrusion");
    auto parameters=document::PartDocument::create_feature_container(feature.extrusion.sketch_id).feature;
    parameters.automatic_name.clear(); // Keep the authored English region name.
    parameters.symmetric=true;
    parameters.sides[0].length=feature.extrusion.length_forward;
    feature.feature_kind=document::FeatureKind::Feature;
    feature.feature=std::move(parameters);feature.extrusion={};
}
document::HistoryContainer leaf_profile(document::PartDocument& part,kernel::Vec3 size) {
    auto result=test::rectangular_feature(part,size);modernize_leaf_profile(result);return result;
}
std::string add(document::PartDocument& part,document::HistoryContainer feature,const std::string& name) {
    feature.name=name;const auto id=feature.id;part.history.push_back(std::move(feature));
    part.insert_history_entry(document::PartHistoryKind::Feature,id);return id;
}
kernel::VertexReference attachment(document::PartDocument& part,kernel::Vec3 position,const std::string& name) {
    auto point=document::PartDocument::create_construction(document::ConstructionKind::Point);point.name=name;point.origin=position;
    const auto origin=point.container_origin.id,id=point.id;part.constructions.push_back(point);
    part.insert_history_entry(document::PartHistoryKind::Construction,id);part.resolve_constructions();
    for(const auto& p:part.construction_viewer_mesh().original_references.points)
        if(p.reference.owner_id==origin)return p.reference;
    throw std::runtime_error("Missing native attachment");
}
document::HistoryContainer hook(document::PartDocument& part,const std::string& coil_id,
        bool upper,double length,double radius,double pitch,double wire_radius,bool eye) {
    const double sign=upper?1:-1,phase=upper?2*std::numbers::pi*length/pitch:0;
    const double norm=std::hypot(2*std::numbers::pi*radius/pitch,1.);
    const kernel::Vec3 tangent{sign*(-2*std::numbers::pi*radius/pitch*std::sin(phase))/norm,
        sign*(2*std::numbers::pi*radius/pitch*std::cos(phase))/norm,sign/norm};
    auto feature=document::PartDocument::create_sweep3d_container();
    feature.sweep_precision.custom_tolerance=1e-4;
    const auto radial=[&](double r,double z){return kernel::Vec3{(r-radius)*std::cos(phase),(r-radius)*std::sin(phase),sign*z};};
    feature.sweep3d.path.curve_rounding_enabled=!eye;
    feature.sweep3d.path.curve_type=eye?document::Curve3DType::Arc:document::Curve3DType::Polyline;
    feature.sweep3d.path.curve_start_normal={0,0,sign};
    const auto points=eye?std::vector<kernel::Vec3>{radial(2,8),radial(0,10),radial(-2,8),radial(0,6)}:
        std::vector<kernel::Vec3>{{0,0,0},{3*tangent.x,3*tangent.y,3*tangent.z},radial(2,4),radial(2,8)};
    for(const auto p:points) {
        auto point=document::PartDocument::create_construction(document::ConstructionKind::Point);
        point.name="Hook path point";point.parent_construction_id=feature.sweep3d.path.id;
        point.origin=p;point.curve_radius=1;
        feature.sweep3d.path.curve_points.push_back(point);
    }
    auto section=sketcher::Sketch::create_default();section.name="Wire section";section.owner_container_id=feature.id;
    static_cast<void>(section.add_circle(0,0,wire_radius));
    feature.sweep3d.profiles.push_back({kernel::make_stable_id(),feature.sweep3d.path.curve_points.front().id,section.id,section.serialized()});
    const auto refs=part.construction_viewer_mesh().original_references;
    const std::string prefix=upper?"sweep:path-point:end:":"sweep:path-point:start:";
    const auto end=std::ranges::find_if(refs.points,[&](const auto& p){return p.reference.owner_id==coil_id&&p.reference.semantic_key.starts_with(prefix);});
    require(end!=refs.points.end(),"Missing exact helix endpoint for hook");
    feature.placement.x=end->position.x;feature.placement.y=end->position.y;feature.placement.z=end->position.z;
    feature.placement.references={{{},coil_id,end->reference.semantic_key}};
    return feature;
}
document::PartDocument create(unsigned kind) {
    auto part=document::PartDocument::create_default();
    part.name=kind==0?"SPRING-COMPRESSION-FLAT":kind==1?"SPRING-EXTENSION-EYES":"SPRING-LEAF-RIGID-ENDS";
    const auto body=part.body_history.create_body("Spring");
    part.appearance.body={"#A9B2BF",.28,.65};
    part.physical_parameters["MASS_DENSITY"]="0.00000785";part.physical_parameter_units["MASS_DENSITY"]="kg/mm^3";
    part.physical_parameters["MATERIAL_NAME"]="Spring steel";
    part.relations="mass = model.mass\n";
    document::BodyFlexibilityDefinition def;def.name="Flexibility";def.body_id=body;
    if(kind<2) {
        const double length=kind==0?40:36,pitch=kind==0?5:1.2,radius=kind==0?10:4,wire_radius=kind==0?1:.5;
        auto coil=test_support::sweep_fixture(document::FeatureKind::HelicalSweep);coil.helical.pitch=pitch;coil.placement.z=kind==0?-1:0;
        coil.sweep_precision.custom_tolerance=1e-4;
        auto base=sketcher::Sketch::from_serialized(coil.helical.sketches[0]);
        base.name="Coil diameter";
        base.circles.front().radius=radius;base.find_point(coil.helical.start_point_id)->x=radius;
        coil.helical.sketches[0]=base.serialized();
        auto guide=sketcher::Sketch::from_serialized(coil.helical.sketches[1]);
        guide.name="Coil height";
        for(auto& p:guide.points)if(std::abs(p.y)>1e-8)p.y=length+(kind==0?2:0);
        coil.helical.sketches[1]=guide.serialized();
        auto section=sketcher::Sketch::from_serialized(coil.helical.sketches[2]);section.name="Wire section";section.circles.front().radius=wire_radius;
        coil.helical.sketches[2]=section.serialized();const auto flex=add(part,coil,"Active coils");
        def.regions={{flex,{},mechanisms::FlexibilityRole::Deforming}};
        if(kind==0)for(bool upper:{false,true}) {
            auto cut=test::rectangular_feature(part,{30,30,4});cut.combine_mode=document::CombineMode::Subtract;
            const auto axis=document::PartDocument::helical_axis_geometry(coil);
            const auto& endpoint=axis.points[upper?1:0].reference;
            cut.placement.z=upper?length+1:-1;
            cut.placement.references={{{},coil.id,endpoint.semantic_key}};
            document::ConstructionReference orientation{{},coil.id,axis.axes.front().reference.semantic_key};
            orientation.orientation_only=true;orientation.orientation_drives_rotation=true;orientation.orientation_role="top";
            cut.placement.references.push_back(orientation);
            cut.extrusion.profile_plane_offset=upper?1:-1;
            part.sketches.back().plane_offset=cut.extrusion.profile_plane_offset;
            const auto trim=add(part,cut,upper?"Upper end trim":"Lower end trim");
            def.regions.push_back({trim,{},upper?mechanisms::FlexibilityRole::Moving:mechanisms::FlexibilityRole::Fixed});
        }
        def.kind=mechanisms::FlexibilityKind::HelicalSpring;def.nominal_length=length;
        def.lower=kind==0?-15:0;def.upper=kind==0?0:15;
        if(kind==1)for(bool upper:{false,true})for(bool eye:{false,true}) {
            part.resolve_constructions();
            const auto hook_id=add(part,hook(part,flex,upper,length,radius,pitch,wire_radius,eye),
                std::string(upper?"Moving ":"Fixed ")+(eye?"wire eye":"hook transition"));
            const auto role=upper?mechanisms::FlexibilityRole::Moving:mechanisms::FlexibilityRole::Fixed;
            def.regions.push_back({hook_id,{},role});
        }
        def.fixed_point=attachment(part,{0,0,0},"Fixed attachment");
        def.moving_point=attachment(part,{0,0,length},"Moving attachment");
    }else {
        def.kind=mechanisms::FlexibilityKind::LeafSpring;def.nominal_length=100;def.lower=-30;def.upper=30;
        const auto flex=add(part,leaf_profile(part,{100,20,2}),"Flexible leaf");
        def.regions={{flex,{},mechanisms::FlexibilityRole::Deforming}};
        for(bool moving:{false,true}) {
            auto end=leaf_profile(part,{20,24,4});end.placement.x=moving?60:-60;
            const auto id=add(part,end,moving?"Moving rigid end":"Fixed rigid end");
            def.regions.push_back({id,{},moving?mechanisms::FlexibilityRole::Moving:mechanisms::FlexibilityRole::Fixed});
        }
        def.fixed_point=attachment(part,{-50,0,0},"Fixed attachment");def.moving_point=attachment(part,{50,0,0},"Moving attachment");
        for(const auto& face:part.origin_viewer_mesh().original_references.triangle_references)
            if(face.semantic_key=="origin:plane:xz"){def.bend_plane=face;break;}
    }
    for(std::size_t i=0;i<part.sketches.size();++i)part.sketches[i].name="Profile "+std::to_string(i+1);
    part.flexibility={def};return part;
}
double validate(const document::DocumentSession& session) {
    const auto& rows=session.calculated_boundaries();require(!rows.empty()&&rows.back().calculation_errors.empty(),"Spring calculation failed");
    const auto shape=kernel::read_calculated_body_shape(rows.back());
    require(!shape.IsNull()&&BRepCheck_Analyzer(shape).IsValid(),"Invalid spring BRep");
    unsigned solids=0;for(TopExp_Explorer ex(shape,TopAbs_SOLID);ex.More();ex.Next())++solids;
    require(solids==1,"Spring has detached material");
    GProp_GProps props;BRepGProp::VolumePropertiesGK(shape,props,1e-12,false,true);require(props.Mass()>0,"Spring has no volume");
    const auto physical=document::physical_values(session.document(),rows);
    require(physical.contains("model.mass")&&physical.at("model.mass")>0,"Spring mass is unavailable");
    const double mass_kg=physical.at("model.mass")*document::mass_unit_kg(session.document().document_units.at("Mass"));
    std::cerr.precision(17);std::cerr<<"Spring volume stored="<<rows.back().volume<<" measured="<<props.Mass()<<" mass_kg="<<mass_kg<<" density="<<session.document().physical_parameters.at("MASS_DENSITY")<<'\n';
    require(std::abs(mass_kg-props.Mass()*7.85e-6)<1e-9,"Spring mass differs from exact volume and density");
    require(session.document().user_parameters.contains("mass")&&std::stod(session.document().user_parameters.at("mass"))>0,"Regenerate did not publish mass");
    document::PreparedBodyFlexibility motion(session,session.document().flexibility.front());const auto original=motion.mesh().vertices;
    const auto& d=motion.definition();const bool coil=d.kind==mechanisms::FlexibilityKind::HelicalSpring;
    if(d.spiral) {
        const auto start=std::chrono::steady_clock::now();
        const auto attachment=motion.moving_attachment().translation;
        const auto revision=session.revision();
        for(double value:{-45.,15.,45.,-30.,0.}) {
            require(motion.move_to(value).valid,"Spiral motion failed");
            const double a=value*std::numbers::pi/180.;
            const auto check=[&](kernel::Vec3 p,kernel::Vec3 q,double angle) {
                const double c=std::cos(angle),s=std::sin(angle);
                require(std::hypot(q.x-(c*p.x-s*p.y),q.y-(s*p.x+c*p.y),q.z-p.z)<1e-7,"Unexpected spiral attachment motion");
            };
            check(attachment,motion.moving_attachment().translation,a);
            std::size_t inner=0,outer=0;
            for(std::size_t i=0;i<original.size();++i) {
                const auto p=original[i],q=motion.mesh().vertices[i];const double r=std::hypot(p.x,p.y);
                if(r<=10){check(p,q,a);++inner;}
                else if(r>=22.75){check(p,q,0);++outer;}
                else require(std::abs(std::hypot(q.x,q.y)-r)<1e-7&&std::abs(p.z-q.z)<1e-7,"Spiral left its plane or radius");
            }
            require(inner&&outer,"Missing flat spiral tabs");
        }
        require(motion.mesh().vertices==original&&session.revision()==revision,"Spiral reset changed nominal geometry");
        std::cout<<"Spiral vertices="<<original.size()<<" five_positions_ms="<<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count()<<'\n';
        return props.Mass();
    }
    if(!coil)require(session.document().flexibility.front().bend_plane->semantic_key=="origin:plane:xz","Teaching leaf must bend in XZ");
    if(coil&&!std::getenv("ZIMA_DISABLE_COIL_SECTION_PRESERVATION"))
        require(motion.preserves_coil_sections(),"Authored teaching coil did not enable section preservation");
    bool different_from_affine=false;
    const auto start=std::chrono::steady_clock::now();
    for(double value:{*d.lower,*d.upper,(*d.lower+*d.upper)/2,0.}) {
        require(motion.move_to(value).valid,"Spring motion failed");
        if(!coil)for(std::size_t i=0;i<original.size();++i)
            require(std::abs(motion.mesh().vertices[i].y-original[i].y)<1e-8,"XZ leaf bending moved across its width");
        // Every displayed triangle of each attached hook must translate rigidly,
        // including the oblique shared rim rather than just the outer end.
        if(coil)for(std::size_t t=0;t<motion.face_roles().size();++t) {
            const auto role=motion.face_roles()[t];if(role==mechanisms::FlexibilityRole::Deforming)continue;
            const double shift=role==mechanisms::FlexibilityRole::Moving?value:0;
            for(unsigned k=0;k<3;++k) {
                const auto i=motion.mesh().triangles[3*t+k];
                const auto a=d.frame.inverse_point(original[i]),b=d.frame.inverse_point(motion.mesh().vertices[i]);
                require(std::hypot(b.x-a.x-shift,b.y-a.y,b.z-a.z)<1e-8,"Attached wire hook changed shape at its shared rim");
            }
        }
        for(std::size_t i=0;i<original.size();++i) {
            const auto p=d.frame.inverse_point(original[i]),actual=d.frame.inverse_point(motion.mesh().vertices[i]);
            kernel::Vec3 expected=p;
            if(coil&&motion.preserves_coil_sections()) {
                require(std::hypot(actual.y-p.y,actual.z-p.z)<1e-8,"Coil moved away from its authored axial direction");
                const double change=actual.x-p.x;
                require(change>=std::min(0.,value)-1e-8&&change<=std::max(0.,value)+1e-8,"Coil section left the attachment displacement interval");
                if(p.x<=1e-8)require(std::abs(change)<1e-8,"Fixed coil end changed shape");
                if(p.x>=d.length-1e-8)require(std::abs(change-value)<1e-8,"Moving coil end changed shape or angle");
                if(p.x>1e-8&&p.x<d.length-1e-8&&std::abs(change-value*p.x/d.length)>1e-3)different_from_affine=true;
                continue;
            }
            if(p.x>1e-8) {
                if(coil)expected.x+=value*std::clamp(p.x/d.length,0.,1.);
                else if(value!=0) {
                    const double k=value*std::numbers::pi/180/d.length,t=std::min(p.x,d.length),angle=k*t,c=std::cos(angle),s=std::sin(angle),b=std::max(0.,p.x-d.length);
                    expected={s/k+c*b-s*p.y,(1-c)/k+s*b+c*p.y,p.z};
                }
            }
            require(std::hypot(actual.x-expected.x,actual.y-expected.y,actual.z-expected.z)<1e-7,"Spring interface or rigid end violated its independent equation");
        }
    }
    if(coil&&motion.preserves_coil_sections())require(different_from_affine,"New coil map still applies the previous whole-profile scale");
    require(motion.mesh().vertices==original,"Spring reset changed native vertices");
    std::cout<<session.document().name<<" vertices="<<original.size()<<" section_preservation="<<motion.preserves_coil_sections()<<" motion_matrix_ms="<<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count()<<" mass_kg="<<physical.at("model.mass")<<'\n';
    return props.Mass();
}
void create_spiral(const fs::path& directory) {
    auto part=document::PartDocument::create_default();
    part.name="SPRING-FLAT-SPIRAL";
    const auto body=part.body_history.create_body("Spring");
    part.appearance.body={"#A9B2BF",.28,.65};
    part.physical_parameters["MASS_DENSITY"]="0.00000785";part.physical_parameter_units["MASS_DENSITY"]="kg/mm^3";
    part.physical_parameters["MATERIAL_NAME"]="Spring steel";
    part.relations="mass = model.mass\n";
    auto coil=document::PartDocument::create_helical_sweep_container();
    coil.helical.pitch=3;coil.helical.spiral=document::FlatSpiralParameters{4.25,4,6,1.5};
    coil.sweep_precision.custom_tolerance=1e-4;
    auto base=sketcher::Sketch::from_serialized(coil.helical.sketches[0]);
    base.name="Inner diameter";base.plane=sketcher::SketchPlane::XY;base.refresh_default_frame();
    coil.helical.circle_id=base.add_circle(0,0,10);coil.helical.start_point_id=base.add_point(10,0);
    coil.helical.sketches[0]=base.serialized();
    auto section=sketcher::Sketch::from_serialized(coil.helical.sketches[2]);
    section.name="Strip section";static_cast<void>(section.add_rectangle(-.3,-2.5,.3,2.5));
    coil.helical.sketches[2]=section.serialized();
    document::PartDocument::reframe_helical_sketches(coil);
    const auto id=add(part,coil,"Flat spiral");
    kernel::OcctKernel engine;
    workspace::Workspace live;live.add_part(part,{});live.activate(part.document_id);
    static_cast<void>(workspace::regenerate_part(live,engine,part.document_id));
    auto& session=live.open_part(part.document_id)->session;
    const auto& result=session.calculated_boundaries().back();
    for(const auto& [owner,error]:result.calculation_errors)std::cerr<<owner<<" "<<error<<'\n';
    require(result.calculation_errors.empty(),"Flat spiral calculation failed");
    document::BodyFlexibilityDefinition def;def.name="Flexibility";def.body_id=body;
    def.kind=mechanisms::FlexibilityKind::SpiralSpring;def.lower=-45;def.upper=45;
    def.regions={{id,{},mechanisms::FlexibilityRole::Deforming}};
    for(const auto& p:result.mesh.original_references.points)if(p.reference.owner_id==id) {
        if(p.reference.semantic_key.starts_with("sweep:path-point:start:"))def.moving_point=p.reference;
        if(p.reference.semantic_key.starts_with("sweep:path-point:end:"))def.fixed_point=p.reference;
    }
    require(!def.moving_point.owner_id.empty()&&!def.fixed_point.owner_id.empty(),"Missing spiral endpoints");
    require(workspace::commit_flexibility(live,part.document_id,def),"Spiral flexibility was not committed");
    require(session.undo()&&session.document().flexibility.empty()&&session.redo(),"Spiral flexibility undo/redo failed");
    const double volume=validate(session);
    const auto plan=engine.prepare_straightening(document::PartDocument::helical_sweep_request(coil));
    const double a=3/(2*std::numbers::pi);
    const auto integral=[&](double r){return (r*std::hypot(r,a)+a*a*std::asinh(r/a))/(2*a);};
    const double expected=integral(22.75)-integral(10)+10+1.5*(std::atan(10/a)+std::atan(22.75/a));
    std::cerr.precision(12);std::cerr<<"Developed length="<<plan.centroid_path_length<<" analytic="<<expected<<'\n';
    require(std::abs(plan.centroid_path_length-expected)<.001,"Incorrect developed spiral length");
    require(std::abs(engine.evaluate_history({{"blank",plan.primitive}}).back().volume-3*expected)<.003,"Incorrect straight strip volume");
    fs::create_directories(directory);const auto path=directory/(part.name+".prtz");
    session.document().save(path,session.calculated_boundaries());
    std::vector<kernel::BodyResult> cached;const auto loaded=document::PartDocument::load(path,&cached);
    require(loaded.flexibility==session.document().flexibility&&loaded.history.front().helical.spiral==coil.helical.spiral,"Spiral metadata changed");
    require(std::abs(validate(document::DocumentSession(loaded,cached))-volume)<1e-6,"Cached spiral changed");
    workspace::Workspace cold;cold.add_part(loaded,{});static_cast<void>(workspace::regenerate_part(cold,engine,loaded.document_id));
    auto& restored=cold.open_part(loaded.document_id)->session;
    require(std::abs(validate(restored)-volume)<1e-6,"Cold spiral changed");
    const auto& doc_id=loaded.document_id;
    cold.activate(doc_id);
    require(workspace::solid_state_sources(restored.document(),false)==std::vector<std::string>{id},"Missing spiral source");
    require(workspace::commit_solid_state(cold,engine,doc_id,document::PartDocument::create_solid_state_container()),"Straighten failed");
    auto blank=restored.calculated_boundaries().back();engine.ensure_body_properties(blank);
    std::cerr.precision(15);std::cerr<<"Blank volume="<<blank.volume<<" expected="<<3*expected<<" boundaries="<<restored.calculated_boundaries().size()<<'\n';
    for(const auto& [owner,error]:blank.calculation_errors)std::cerr<<owner<<" "<<error<<'\n';
    require(blank.calculation_errors.empty()&&std::abs(blank.volume-3*expected)<.003,"Straighten did not preserve the blank");
    require(workspace::commit_solid_state(cold,engine,doc_id,document::PartDocument::create_solid_state_container(true)),"Restore failed");
    const auto check_restored=[&] {
        auto body_result=restored.calculated_boundaries().back();
        engine.ensure_body_properties(body_result);
        require(body_result.calculation_errors.empty()&&std::abs(body_result.volume-volume)<1e-5,"Restore lost material");
        document::PreparedBodyFlexibility motion(restored,restored.document().flexibility.front());
        require(motion.move_to(-45).valid&&motion.move_to(45).valid,"Restore lost flexibility");
    };
    check_restored();
    require(restored.undo()&&restored.redo(),"Restore undo/redo failed");
    check_restored();
}
// A pair of cantilevers per side shares a rigid seat on the sliding axle.
// The outer support points follow the frame height and can slide along X.
void create_leaf_axle(const fs::path& directory) {
    const fs::path leaf_file="SPRING-LEAF-RIGID-ENDS.prtz",axle_file="SPRING-AXLE.prtz";
    std::vector<kernel::BodyResult> cached;
    const auto leaf=document::PartDocument::load(directory/leaf_file,&cached);
    document::DocumentSession source(leaf,cached);validate(source);
    const auto& def=leaf.flexibility.at(0);
    const document::PreparedBodyFlexibility prepared(source,def);
    const double sign=prepared.definition().frame.direction({0,1,0}).z;
    require(std::abs(std::abs(sign)-1)<1e-10,"Expected the XZ teaching leaf");

    auto axle=document::PartDocument::create_default();axle.name="SPRING-AXLE";
    axle.body_history.create_body("Axle");axle.appearance.body={"#D78A38",.32,.45};
    axle.physical_parameters["MASS_DENSITY"]="0.00000785";axle.physical_parameter_units["MASS_DENSITY"]="kg/mm^3";
    axle.physical_parameters["MATERIAL_NAME"]="Steel";axle.relations="mass = model.mass\n";
    const auto cylinder=[&](double radius,double span,double y,const char* name) {
        auto f=test::circular_feature(axle,radius,span/2);f.extrusion.extent_mode=document::ProfileExtentMode::Symmetric;
        modernize_leaf_profile(f);f.placement.rotation_x=f.placement.absolute_rotation_x=90;f.placement.y=y;
        add(axle,f,name);
    };
    cylinder(6,160,0,"Cross shaft");
    for(int side:{-1,1}) {
        cylinder(18,12,side*76,side<0?"Left hub":"Right hub");
        auto seat=leaf_profile(axle,{36,24,8});seat.placement.y=side*52;seat.placement.z=4;
        add(axle,seat,side<0?"Left spring seat":"Right spring seat");
    }
    for(std::size_t i=0;i<axle.sketches.size();++i)axle.sketches[i].name="Profile "+std::to_string(i+1);
    kernel::OcctKernel engine;workspace::Workspace live;live.add_part(axle,{});live.activate(axle.document_id);
    static_cast<void>(workspace::regenerate_part(live,engine,axle.document_id));
    const auto& session=live.open_part(axle.document_id)->session;
    const auto& final=session.calculated_boundaries().back();
    require(final.calculation_errors.empty(),"Axle regeneration failed");
    const auto shape=kernel::read_calculated_body_shape(final);
    unsigned solids=0;for(TopExp_Explorer it(shape,TopAbs_SOLID);it.More();it.Next())++solids;
    require(solids==1&&BRepCheck_Analyzer(shape).IsValid(),"Invalid axle solid");
    session.document().save(directory/axle_file,session.calculated_boundaries());

    using namespace assembly;
    auto doc=AssemblyDocument::create_default();doc.name="SPRING-LEAF-AXLE";
    PlanarMechanismDefinition m;m.name="Suspension";m.kinematics=MechanismKinematics::Spatial;
    auto slider=AssemblyDocument::create_part_occurrence("Axle",axle.document_id,axle_file,final);
    const auto path=InstancePath{}.child(slider.occurrence_id);
    m.components.push_back({slider.occurrence_id,false,false});doc.components.push_back(slider);
    MechanismJoint lift;lift.name="Lift Z";lift.kind=MechanismJointKind::Prismatic;
    lift.references=MechanismReferencePair{
        {MateReferenceKind::Axis,path,axle.document_id+":origin","origin:axis:z"},
        {MateReferenceKind::Axis,{},doc.document_id+":origin","origin:axis:z"}};
    m.joints.push_back(lift);m.driven_joint_id=lift.id;
    for(int side:{-1,1})for(int end:{-1,1}) {
        const auto label=std::string(side<0?"Left":"Right")+(end<0?" rear":" front");
        auto half=AssemblyDocument::create_part_occurrence(label,leaf.document_id,leaf_file,cached.back());
        half.placement.x=70*end;half.placement.y=52*side;half.placement.z=10;
        half.placement.rotation_z=end<0?180:0;
        m.components.push_back({half.occurrence_id,false,false});doc.components.push_back(half);
        MechanismJoint mount;mount.name=label+" clamp";mount.kind=MechanismJointKind::Fixed;
        mount.references=MechanismReferencePair{
            {MateReferenceKind::Point,InstancePath{}.child(half.occurrence_id),leaf.document_id+":origin","origin:point"},
            {MateReferenceKind::Point,path,axle.document_id+":origin","origin:point"}};
        m.joints.push_back(mount);
        m.flexibility.push_back({half.occurrence_id,def.id,def.input_id,lift.id,-sign});
    }
    auto center=AssemblyDocument::create_construction(document::ConstructionKind::Point);
    center.name="Axle centre";center.references.push_back({path.encoded(),axle.document_id+":origin","origin:point"});
    doc.constructions.push_back(center);
    auto& program=m.program.emplace();program.point_id=center.id;
    for(int z:{20,-12,0}) {
        auto target=AssemblyDocument::create_construction(document::ConstructionKind::Point);
        target.name=z>0?"Bump":z<0?"Rebound":"Neutral";target.origin={0,0,double(z)};
        doc.constructions.push_back(target);
        auto& step=program.steps.emplace_back();step.target_id=target.id;step.timing=z<0?3.:2.;
    }
    doc.mechanisms={m};doc.synchronize_history();
    const auto file=directory/(doc.name+".asmz");doc.save(file);
    const auto reopened=AssemblyDocument::load(file);
    require(reopened.mechanisms.at(0).flexibility==m.flexibility&&reopened.mechanisms.at(0).program==m.program&&
        std::ranges::none_of(reopened.components,[](const auto& c){return c.source_missing;}),"Axle example did not reopen");
    std::cout<<"Axle assembly with four leaf inputs, ratio "<<-sign<<" and three targets saved\n";
}
int main(int argc,char** argv)try {
    if(argc==3&&std::string_view(argv[1])=="--leaf-axle"){create_leaf_axle(argv[2]);return 0;}
    if(argc==3&&std::string_view(argv[1])=="--spiral"){create_spiral(argv[2]);return 0;}
    if(argc==4&&std::string_view(argv[1])=="--modernize-leaf") {
        std::vector<kernel::BodyResult> cached;const auto source=document::PartDocument::load(argv[2],&cached);
        require(source.history.size()==3&&source.flexibility.size()==1&&
            source.flexibility.front().kind==mechanisms::FlexibilityKind::LeafSpring,"Expected the three-region teaching leaf");
        const auto volume=validate(document::DocumentSession(source,cached));auto updated=source;
        for(auto& feature:updated.history)modernize_leaf_profile(feature);
        auto unchanged=updated;unchanged.history=source.history;
        require(unchanged.serialized()==source.serialized(),"Modernization changed other authored data");
        kernel::OcctKernel engine;workspace::Workspace live;live.add_part(updated,{});
        static_cast<void>(workspace::regenerate_part(live,engine,updated.document_id));
        auto& session=live.open_part(updated.document_id)->session;
        require(std::abs(validate(session)-volume)<1e-6,"Modern Feature changed leaf volume");
        require(session.document().flexibility==source.flexibility,"Modern Feature changed flexibility references/frame");
        session.document().save(argv[3],session.calculated_boundaries());
        const auto reopened=document::PartDocument::load(argv[3],&cached);
        require(std::ranges::all_of(reopened.history,[](const auto& feature){return feature.feature_kind==document::FeatureKind::Feature;}),"Saved leaf still has a legacy feature");
        require(std::abs(validate(document::DocumentSession(reopened,cached))-volume)<1e-6,"Saved modern leaf changed material");
        workspace::Workspace cold;cold.add_part(reopened,{});static_cast<void>(workspace::regenerate_part(cold,engine,reopened.document_id));
        require(std::abs(validate(cold.open_part(reopened.document_id)->session)-volume)<1e-6,"Modern leaf cold regeneration changed material");
        std::cout<<"Three modern Features; unchanged authored identities, Sketches, attachments and XZ frame; volume="<<volume<<" mm3\n";
        return 0;
    }
    if(argc==4&&std::string_view(argv[1])=="--update-leaf-plane") {
        std::vector<kernel::BodyResult> cached;const auto source=document::PartDocument::load(argv[2],&cached);
        require(source.flexibility.size()==1&&source.flexibility.front().kind==mechanisms::FlexibilityKind::LeafSpring,"Expected one teaching leaf definition");
        workspace::Workspace live;live.add_part(source,cached);auto next=source.flexibility.front();
        for(const auto& face:source.origin_viewer_mesh().original_references.triangle_references)
            if(face.semantic_key=="origin:plane:xz"){next.bend_plane=face;break;}
        require(next.bend_plane&&next.bend_plane->semantic_key=="origin:plane:xz","Missing XZ origin plane");
        static_cast<void>(workspace::commit_flexibility(live,source.document_id,next));
        auto& session=live.open_part(source.document_id)->session;
        auto unchanged=session.document();unchanged.flexibility=source.flexibility;
        require(unchanged.serialized()==source.serialized(),"Plane repair changed other authored data");
        const auto volume=validate(session);session.document().save(argv[3],session.calculated_boundaries());
        const auto reopened=document::PartDocument::load(argv[3],&cached);
        require(reopened.flexibility==session.document().flexibility,"XZ plane/frame changed on reopen");
        require(std::abs(validate(document::DocumentSession(reopened,cached))-volume)<1e-6,"Plane repair changed saved material");
        kernel::OcctKernel engine;workspace::Workspace cold;cold.add_part(reopened,{});
        static_cast<void>(workspace::regenerate_part(cold,engine,reopened.document_id));
        require(std::abs(validate(cold.open_part(reopened.document_id)->session)-volume)<1e-6,"XZ leaf regeneration changed material");
        return 0;
    }
    const fs::path directory=argc>1?fs::path(argv[1]):fs::path("build/verification/spring-examples-1209");fs::create_directories(directory);
    kernel::OcctKernel engine;
    for(unsigned kind=0;kind<3;++kind) {
        auto part=create(kind);workspace::Workspace live;live.add_part(part,{});live.activate(part.document_id);
        static_cast<void>(workspace::regenerate_part(live,engine,part.document_id));
        auto& session=live.open_part(part.document_id)->session;
        if(std::getenv("ZIMA_VERIFY_SPRING_EXAMPLES")) {
            session.document().save(directory/(part.name+"-diagnostic.prtz"),session.calculated_boundaries());
            for(std::size_t row=0;row<session.calculated_boundaries().size();++row) {
                const auto& mesh=session.calculated_boundaries()[row].mesh;double lo=1e30,hi=-1e30;std::size_t count=0;
                for(std::size_t i=0;i<mesh.triangle_references.size();++i) {
                    auto owner=mesh.triangle_references[i].owner_id,semantic=mesh.triangle_references[i].semantic_key;
                    while(const auto parent=kernel::boolean_face_parent(semantic)){owner=parent->first;semantic=parent->second;}
                    if(owner!=part.history.front().id)continue;
                    for(unsigned k=0;k<3;++k){const auto z=mesh.vertices[mesh.triangles[3*i+k]].z;lo=std::min(lo,z);hi=std::max(hi,z);++count;}
                }
                std::cerr<<"row "<<row<<" coil z="<<lo<<".."<<hi<<" count="<<count<<'\n';
            }
        }
        if(!session.calculated_boundaries().empty())for(const auto& [id,error]:session.calculated_boundaries().back().calculation_errors)std::cerr<<id<<": "<<error<<'\n';
        const double volume=validate(session);const auto path=directory/(part.name+".prtz");session.document().save(path,session.calculated_boundaries());
        std::vector<kernel::BodyResult> cached;const auto loaded=document::PartDocument::load(path,&cached);
        document::DocumentSession reopened(loaded,cached);require(std::abs(validate(reopened)-volume)<1e-6,"Cached spring reopen changed volume");
        workspace::Workspace cold;cold.add_part(loaded,{});static_cast<void>(workspace::regenerate_part(cold,engine,loaded.document_id));
        require(std::abs(validate(cold.open_part(loaded.document_id)->session)-volume)<1e-6,"Cold spring regeneration changed volume");
    }
    return 0;
}catch(const document::FlexibilityPreparationError& e){std::cerr<<e.what()<<" issue="<<int(e.issue)<<" identity="<<e.identity<<'\n';return 1;}
catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
