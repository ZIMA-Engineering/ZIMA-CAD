#pragma once
// End-to-end examples use the same authored Parts, B-Rep, references,
// assembly loader, Gmsh partitions and solver as the interactive command.
namespace demonstrations {
using namespace zima;
using namespace assembly;
using namespace std::filesystem;
using V=kernel::Vec3;
using Kind=WeldDefinition::Kind;

struct Demo {
    path folder;
    AssemblyDocument doc=AssemblyDocument::create_default();
    FemStudy study;
    kernel::OcctKernel kernel;
    explicit Demo(const path& dir, std::string name,double size):folder(dir) {
        create_directories(folder);
        study.name=name;study.mesh.maximum_size_mm=size;study.mesh.minimum_size_mm=.15;
        study.mesh.order=document::FemElementOrder::Linear;
    }
    void insert(std::string name,document::PartDocument part,ComponentPlacement placement) {
        part.physical_parameters={{"YOUNG_MODULUS","210000"},{"POISSON_RATIO","0.3"},{"MASS_DENSITY","7850"}};
        part.physical_parameter_units={{"YOUNG_MODULUS","MPa"},{"MASS_DENSITY","kg/m^3"}};
        document::BodyHistoryGraph graph;
        const auto id=graph.create_body(name);
        for(const auto& op:part.history)graph.insert({document::PartHistoryKind::Feature,op.id});
        graph.activate({});part.set_body_history(graph);part.resolve_constructions();
        auto geometry=kernel.evaluate_history(part.kernel_operations());
        auto file=folder/(name+".prtz");
        part.save(file,geometry);
        auto item=AssemblyDocument::create_part_occurrence(name,part.document_id,file,document::component_source(part,geometry));
        item.placement=placement;item.grounded=true;
        study.sources.push_back({InstancePath{{item.occurrence_id}}.encoded(),part.document_id,id});
        doc.components.push_back(item);
        doc.synchronize_history();
    }
    void box(std::string name,V size,ComponentPlacement p) {
        auto part=document::PartDocument::create_default();
        part.history={test::rectangular_feature(part,size)};
        insert(name,std::move(part),p);
    }
    static void extrude(document::PartDocument& part,sketcher::Sketch s,double h,bool cut=false) {
        auto f=document::PartDocument::create_extrusion_container(s.id);
        f.extrusion.extent_mode=document::ProfileExtentMode::Symmetric;
        f.extrusion.length_forward=h/2;
        if(cut)f.combine_mode=document::CombineMode::Subtract;
        s.owner_container_id=f.id;part.sketches.push_back(std::move(s));part.history.push_back(f);
    }
    WeldFace plane(unsigned index,V normal,double value) const {
        const auto& part=doc.components.at(index);
        for(const auto& ref:part.calculated_source->mesh.triangle_references) {
            if(!ref.surface||ref.surface->kind!=kernel::SurfaceGeometry::Kind::Plane)continue;
            const auto o=ref.surface->origin,n=ref.surface->axis;
            auto dot=[&](V v){return normal.x*v.x+normal.y*v.y+normal.z*v.z;};
            if(std::abs(dot(o)-value)<1e-6&&std::abs(std::abs(dot(n))-std::sqrt(dot(normal)))<1e-7)
                return {part.occurrence_id,part.source_document_id,ref.owner_id,ref.semantic_key};
        }
        throw std::runtime_error("Missing plane "+std::to_string(index)+" / "+std::to_string(value));
    }
    void weld(WeldFace a,WeldFace b,Kind kind,double size=3.,std::vector<std::array<WeldFace,2>> next={}) {
        Weld w;w.id=kernel::make_stable_id();
        auto& d=w.definition;d.kind=kind;d.faces={a,b};d.size=size;d.continuation=next;
        if(kind==Kind::Spot){d.count=4;d.pitch=10;d.spot_angle=90.;d.full=false;}
        else {d.material="S235JR";d.density_kg_m3=7850;d.to_rim=kind==Kind::Butt||kind==Kind::FlareBevel;}
        workspace::calculate_weld(doc,w);
        if(kind==Kind::Butt)near(w.route->gap,1.,1e-6);
        study.welds.push_back({w.id,d.material,d.is_spot()?0.:210000.,d.is_spot()?0.:.3,d.is_spot()});
        doc.welds.push_back(w);doc.synchronize_history();
        std::cout<<"Weld "<<doc.welds.size()<<" mass "<<w.mass_kg()<<" kg"<<std::endl;
    }
    void condition(unsigned index,WeldFace face,double pressure=0,bool pull=false) {
        auto source=study.sources.at(index);
        document::FemCondition c;
        c.id=kernel::make_stable_id();c.name=(pressure?"Load ":"Fixed ")+std::to_string(index+1);
        c.region=document::FemRegionKind::Surface;
        c.references={{face.owner,face.key,source.instance_path}};
        if(pressure){c.kind=document::FemConditionKind::Pressure;c.pressure_MPa=pressure;c.pressure_reversed=pull;}
        study.conditions.push_back({c,{source}});
    }
    void verify(const std::string& filename,V expected) {
        const auto file=folder/(filename+".asmz");
        doc.fem_studies={study};doc.synchronize_history();doc.save(file);
        auto saved=AssemblyDocument::load(file);
        check(saved.fem_studies.front()==study,"Example changed on reopen");
        solve(file,std::move(saved),expected);
    }
    static void solve(const path& file,AssemblyDocument saved,V expected) {
        const auto filename=file.stem().string();
        check(saved.fem_studies.size()==1,"Expected a single FEM study");
        const auto study=saved.fem_studies.front();
        workspace::regenerate_welds(saved);
        workspace::Workspace live;
        live.add_assembly(saved,file);
        const auto src=workspace::read_assembly_fem_sources(live,saved.document_id,study);
        check(src.welds.size()==study.welds.size()&&study.connections.empty(),"Unexpected weld or bond count");
        auto def=assembly::fem_calculation_definition(study);
        const auto domains=app::fem_assembly_mesh_definition(study,src);
        std::cout<<"Meshing "<<filename<<" with "<<domains.spot_interfaces.size()<<" patches"<<std::endl;
        const auto mesh=app::generate_fem_assembly_volume_mesh(src.aggregate,def,domains);
        const auto mat=app::fem_assembly_element_materials(src,mesh.element_bodies);
        std::cout<<"Solving "<<mat.size()<<" elements"<<std::endl;
        const auto result=app::solve_fem_linear_statics_materials(mesh.mesh,def,mat);
        V r{};double peak{};
        for(const auto& u:result.displacement)peak=std::max(peak,std::sqrt(u.x*u.x+u.y*u.y+u.z*u.z));
        for(auto f:result.reaction){r.x+=f.x;r.y+=f.y;r.z+=f.z;}
        std::cout<<"Reaction "<<r.x<<", "<<r.y<<", "<<r.z<<" N, peak displacement "<<peak<<" mm"<<std::endl;
        check(std::isfinite(peak)&&peak>0,"Missing displacement");
        near(r.x,expected.x,.01);near(r.y,expected.y,.01);near(r.z,expected.z,.01);
    }
};
constexpr V X{1,0,0},Y{0,1,0},Z{0,0,1};
void groove_equilibrium(bool half) {
    const auto dir=temp_directory_path()/("weld-"+kernel::make_stable_id());
    Demo demo(dir,"Bevel tension",2.);
    for(bool right:{false,true}) {
        auto part=document::PartDocument::create_default();
        auto s=sketcher::Sketch::create_default();
        std::vector<V> loop{{0,0,0},{10,0,0}};
        if(right)loop.insert(loop.end(),{{10,5,0},{4,5,0},{0,1,0}});
        else if(half)loop.insert(loop.end(),{{10,5,0},{0,5,0}});
        else loop.insert(loop.end(),{{10,1,0},{6,5,0},{0,5,0}});
        for(std::size_t i=0;i<loop.size();++i) {
            const auto a=loop[i],b=loop[(i+1)%loop.size()];
            (void)s.add_segment(a.x,a.y,b.x,b.y);
        }
        Demo::extrude(part,std::move(s),20);
        demo.insert(right?"Right":"Left",std::move(part),{right?1.:-10.,0,0});
    }
    demo.weld(half?demo.plane(0,X,10):demo.plane(0,{1,1,0},11),
              demo.plane(1,{-1,1,0},1),half?Kind::SingleBevel:Kind::SingleV,4.);
    demo.condition(0,demo.plane(0,X,0));
    demo.condition(1,demo.plane(1,X,10),1.,true);
    demo.verify(half?"Single-bevel":"Single-V",{-100,0,0});
    remove_all(dir);
}
void lap(path out) {
    Demo demo(out,"Four spots in tension",4.);
    demo.box("Lower-sheet",{120,40,1},{-40,0,-.5});
    demo.box("Upper-sheet",{120,40,1},{40,0,.5});
    demo.weld(demo.plane(0,Z,.5),demo.plane(1,Z,-.5),Kind::Spot,5.);
    demo.condition(0,demo.plane(0,X,-60));
    demo.condition(1,demo.plane(1,X,60),2.5,true);
    demo.verify("Spot-lap",{-100,0,0});
}
void mitred(path out,bool table,const path& library) {
    Demo demo(out,table?"Asymmetric tabletop load":"Mitred hollow frame",table?55.:9.);
    const double hx=table?500:100,hy=table?300:65,w=table?65:12,h=table?100:24,t=table?8:3;
    const auto inset=std::sqrt(.5);
    for(unsigned i=0;i<4;i++) {
        const double half=(i%2?hy:hx)-inset;
        auto trapezoid=[&](double half,double y){
            auto s=sketcher::Sketch::create_default();
            const auto x=half+y,u=half-y;
            (void)s.add_segment(-x,-y,x,-y);
            (void)s.add_segment(x,-y,u,y);
            (void)s.add_segment(u,y,-u,y);
            (void)s.add_segment(-u,y,-x,-y);
            return s;
        };
        auto part=document::PartDocument::create_default();
        Demo::extrude(part,trapezoid(half,w),h);
        Demo::extrude(part,trapezoid(half+2.,w-t),h-2*t,true);
        demo.insert("Rail-"+std::to_string(i+1),std::move(part),{i==1?hx:i==3?-hx:0.,i==0?-hy:i==2?hy:0.,0.,0.,0.,i*90.});
    }
    for(unsigned i=0;i<4;i++){
        const auto j=(i+1)%4;
        demo.weld(demo.plane(i,{1,1,0},(i%2?hy:hx)-inset),
                  demo.plane(j,{-1,1,0},(j%2?hy:hx)-inset),Kind::Butt);
    }
    if(table) {
        const auto stock=document::PartDocument::load(library);
        for(unsigned i=0;i<4;i++) {
            double x=i%2?300.:-300.,y=i<2?-hy:hy;
            const auto n=4+i*2,rail=i<2?0u:2u;
            auto leg=document::PartDocument::create_default();
            auto s=stock.sketches.at(0);s.id=kernel::make_stable_id();
            Demo::extrude(leg,std::move(s),680);
            demo.insert("HEA100-"+std::to_string(i+1),std::move(leg),{x,y,-h/2-340});
            demo.box("Foot-"+std::to_string(i+1),{160,150,12},{x,y,-h/2-686});
            const auto low=demo.plane(n,Y,-48),high=demo.plane(n,Y,48);
            for(auto support:{demo.plane(n+1,Z,6),demo.plane(rail,Z,-h/2)})
                demo.weld(support,low,Kind::Fillet,4.,{{support,high}});
            demo.condition(n+1,demo.plane(n+1,Z,-6));
        }
    }else demo.condition(0,demo.plane(0,Z,-h/2));
    const auto rail=table?0u:2u;
    demo.condition(rail,demo.plane(rail,Z,h/2),table?.01:.05);
    demo.verify(table?"HEA-table":"Mitred-frame",{0,0,(table?.01:.05)*4*w*(hx-inset)});
}
void tee(path out) {
    Demo demo(out,"Bending of a welded hollow tee",6.);
    for(unsigned i=0;i<2;++i) {
        auto part=document::PartDocument::create_default();
        auto s=sketcher::Sketch::create_default();
        (void)s.add_segment(-8,-15,8,-15);
        (void)s.add_arc(8,-11,8,-15,12,-11);
        (void)s.add_segment(12,-11,12,11);
        (void)s.add_arc(8,11,12,11,8,15);
        (void)s.add_segment(8,15,-8,15);
        (void)s.add_arc(-8,11,-8,15,-12,11);
        (void)s.add_segment(-12,11,-12,-11);
        (void)s.add_arc(-8,-11,-12,-11,-8,-15);
        (void)s.add_rectangle(-8,-11,8,11);
        Demo::extrude(part,std::move(s),i?90:150);
        demo.insert(i?"Post":"Base",std::move(part),i?ComponentPlacement{0,0,57}:ComponentPlacement{0,0,0,0,90,0});
    }
    const auto base=demo.plane(0,X,-12);
    demo.weld(base,demo.plane(1,X,-12),Kind::Fillet,2.,{{base,demo.plane(1,X,12)}});
    const auto& beam=demo.doc.components[0];
    const auto rounded=[&](double y){
        for(const auto& ref:beam.calculated_source->mesh.triangle_references)
            if(ref.surface&&ref.surface->kind==kernel::SurfaceGeometry::Kind::Cylinder&&
               std::abs(ref.surface->origin.x+8)<1e-6&&std::abs(ref.surface->origin.y-y)<1e-6)
                return WeldFace{beam.occurrence_id,beam.source_document_id,ref.owner_id,ref.semantic_key};
        throw std::runtime_error("Missing tube radius");
    };
    const auto end=demo.plane(1,Z,-45);
    demo.weld(end,rounded(-11),Kind::FlareBevel,4.,{{end,rounded(11)}});
    demo.condition(0,demo.plane(0,Z,-75));demo.condition(0,demo.plane(0,Z,75));
    demo.condition(1,demo.plane(1,X,12),.05);
    demo.verify("Hollow-tee",{99,0,0});
}
void generate(const path& folder,const std::string& kind,const path& library) {
    if(kind=="lap")lap(folder);
    else if(kind=="tee")tee(folder);
    else if(kind=="frame"||kind=="table")mitred(folder,kind=="table",library);
    else throw std::invalid_argument("Unknown example");
}
}
