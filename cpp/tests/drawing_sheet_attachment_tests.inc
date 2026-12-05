void verify_sheet_attachment_intervals() {
    using namespace kernel;
    const auto boundary=[](std::string owner,double first,double last,Vec3 inward) {
        ViewerEdge edge;edge.reference={owner,"rim",{}};
        edge.points={{first,0,0},{last,0,0}};
        // A straight cubic, as emitted by exact sheet development.
        edge.exact_spline=BSplineGeometry{3,{{first,0,0},{first+(last-first)/3,0,0},
            {first+2*(last-first)/3,0,0},{last,0,0}},{0,0,0,0,1,1,1,1},{1,1,1,1}};
        FaceReference skin{owner,"skin",{}};skin.sheet_owner=owner;
        skin.sheet_role=SheetFaceRole::SideA;skin.sheet_thickness=2;
        auto plane=std::make_shared<SurfaceGeometry>();plane->kind=SurfaceGeometry::Kind::Plane;skin.surface=plane;
        auto cap=skin;cap.semantic_key="cap";cap.sheet_role=SheetFaceRole::ThicknessFace;
        edge.edge_treatment_side_references={skin,cap};
        edge.edge_treatment_side_directions={std::vector<Vec3>(2,inward),std::vector<Vec3>(2,{0,0,1})};
        return edge;
    };
    ViewerMesh input;input.edges={boundary("parent",0,80,{0,1,0}),boundary("child",60,20,{0,-1,0})};
    input.original_references.edges=input.edges;
    const std::set<workspace::detail::SheetDrawingAttachment> links{{"","parent","child"}};
    for(int variant=0;variant<5;++variant) {
        auto mesh=input;
        if(variant==1)mesh.edges[1].reference.instance_path="another-occurrence";
        if(variant==2) {auto cylinder=std::make_shared<SurfaceGeometry>();cylinder->kind=SurfaceGeometry::Kind::Cylinder;mesh.edges[1].edge_treatment_side_references[0].surface=cylinder;}
        if(variant==3)mesh.edges[1].edge_treatment_side_references[0].sheet_thickness=3;
        workspace::detail::prepare_sheet_drawing_seams(mesh,variant==4?decltype(links){}:links);
        require(document::serialize_viewer_reference_geometry(mesh.original_references)==document::serialize_viewer_reference_geometry(input.original_references),"Drawing attachment changed exact original references");
        double visible=0;std::size_t joined=0;
        for(const auto& edge:mesh.edges) {
            if(drawing::detail::coplanar_sheet_attachment(edge)){++joined;continue;}
            visible+=std::abs(edge.points.back().x-edge.points.front().x);
        }
        if(variant==0) {
            require(joined==2&&std::abs(visible-40)<1e-8,"Partial sheet attachment hid free rim intervals or retained its joint");
            const auto projected=drawing::project_edges(mesh,drawing::ViewOrientation::Top);
            for(const auto& edge:projected)for(const auto& point:edge.points)
                require(std::abs(point.x)<=20+1e-7||std::abs(point.x)>=60-1e-7,"Partial attachment projected an interior joint");
        } else require(joined==0&&std::abs(visible-120)<1e-8,"Drawing hid unrelated, folded or incompatible sheet contact");
    }
}
void verify_sheet_box_drawing(const kernel::OcctKernel& engine,fs::path directory) {
    workspace::Workspace live;command_host::Options options;
    options.settings=[] {command_host::Settings s;s.templates={fs::absolute("config/templates"),"START_PART_mm.prtz","START_ASSEMBLY_mm.asmz","Body"};return s;};
    command_host::Host host(live,engine,directory,options);
    run(host,"new",{{"type","part"},{"name","drawing-sheet-box"}});
    const auto flat=run(host,"flat.create",{{"width_mm",80},{"height_mm",60},{"thickness_mm",2}}).data.at("container").get<std::string>();
    const auto id=live.active_document_id();auto* source=live.open_part(id);
    std::vector<kernel::ViewerEdge> attachments;
    for(const auto& edge:source->session.calculated_boundaries().back().mesh.original_references.edges)
        if(edge.reference.owner_id==flat&&edge.points.size()==2&&std::ranges::all_of(edge.points,[](auto p){return std::abs(p.z-2)<1e-8;}))attachments.push_back(edge);
    require(attachments.size()==4,"Box fixture does not have four original top rims");
    for(const auto& edge:attachments) {
        const auto bend=run(host,"bend.create",{{"edge_owner",flat},{"edge_key",edge.reference.semantic_key},
            {"width_mm",edge.measured_length},{"angle_degrees",90},{"radius_follows_thickness",true}}).data.at("container").get<std::string>();
        const auto& references=source->session.calculated_boundaries().back().mesh.original_references.edges;
        const auto end=std::ranges::find_if(references,[&](const auto& candidate){return candidate.reference.owner_id==bend&&
            candidate.reference.semantic_key.starts_with("sweep:rim:end:")&&candidate.reference.semantic_key.find(":outer:")!=std::string::npos;});
        require(end!=references.end(),"Box Bend has no authored terminal rim");
        run(host,"flat.create",{{"edge_owner",bend},{"edge_key",end->reference.semantic_key},{"width_mm",edge.measured_length},{"height_mm",25}});
    }
    run(host,"unbend.create",{{"all",true}});run(host,"save");
    const auto original=live.authoritative_viewer_mesh(id);
    const auto generation=source->session.data_generation(),calculations=kernel::body_calculation_count.load();
    const auto path=directory/"drawing-sheet-box.prtz";
    const auto open=workspace::read_drawing_source(&live,path,id).second;
    const auto closed=workspace::read_drawing_source(nullptr,path,id).second;
    const auto exact_references=document::serialize_viewer_reference_geometry(original.original_references);
    require(document::serialize_viewer_reference_geometry(open.original_references)==exact_references&&document::serialize_viewer_reference_geometry(closed.original_references)==exact_references,
        "Open or closed Drawing source changed the sheet's exact original references");
    require(std::ranges::count_if(open.edges,drawing::detail::coplanar_sheet_attachment)>=8,
        "Developed box did not classify its authored coplanar attachments");
    const auto check_projection=[&](const auto& edges) {
        require(!edges.empty(),"Developed box Drawing is empty");
        const auto camera=drawing::standard_camera(drawing::ViewOrientation::Top);
        const auto projected=[&](kernel::Vec3 p){return drawing::Point2{kernel::dimension_dot(p,camera.horizontal),kernel::dimension_dot(p,camera.vertical)};};
        for(const auto& edge:edges)for(std::size_t i=1;i<edge.points.size();++i) {
            const auto a=edge.points[i-1],b=edge.points[i];
            for(const auto& rim:attachments) {
                const auto p=projected(rim.points.front()),q=projected(rim.points.back());
                const double length=std::hypot(q.x-p.x,q.y-p.y),ux=(q.x-p.x)/length,uy=(q.y-p.y)/length;
                if(std::abs((a.x-p.x)*uy-(a.y-p.y)*ux)>1e-7||std::abs((b.x-p.x)*uy-(b.y-p.y)*ux)>1e-7)continue;
                const double first=(a.x-p.x)*ux+(a.y-p.y)*uy,last=(b.x-p.x)*ux+(b.y-p.y)*uy;
                require(std::min(std::max(first,last),length)-std::max(std::min(first,last),0.)<1e-7,
                    "Drawing retained a base-Flat attachment inside the developed material");
            }
        }
    };
    const auto exact=drawing::project_edges(open,drawing::ViewOrientation::Top);
    require(exact==drawing::project_edges(closed,drawing::ViewOrientation::Top),"Closed Drawing source changed sheet projection");check_projection(exact);
    drawing::DrawingView view;view.id="sheet-box";view.source_document_id=id;view.source_path=path;
    view.camera=drawing::standard_camera(drawing::ViewOrientation::Top);
    workspace::DrawingProjection interactive(&live,directory/"sheet-box.drwz");interactive.project(view,{.interactive=true});
    require(view.output_source&&interactive.calculated_camera_count()==0,"Interactive sheet Drawing calculated vector output");check_projection(view.projected_edges);
    auto drawing=drawing::DrawingDocument::create_default();drawing.sheets.front().views={view};drawing.save(directory/"sheet-box.drwz");
    auto reopened=drawing::DrawingDocument::load(directory/"sheet-box.drwz").sheets.front().views.front();
    drawing::prepare_output_view(reopened);check_projection(reopened.projected_edges);
    require(reopened.projected_edges==exact,"Saved sheet Drawing changed precise output");
    require(source->session.data_generation()==generation&&kernel::body_calculation_count.load()==calculations,
        "Sheet Drawing preparation changed the source or recalculated material");
    auto nested=assembly::AssemblyDocument::create_default();const auto nested_id=nested.document_id;
    const auto nested_file=directory/"sheet-box-subassembly.asmz";
    live.add_assembly(std::move(nested),nested_file);
    const auto leaf=live.insert_open_part(nested_id,id,"sheet-box");
    auto placed=live.open_assembly(nested_id)->session.document();
    placed.find_occurrence(leaf)->placement.x=120;placed.find_occurrence(leaf)->placement.y=30;
    placed.find_occurrence(leaf)->placement.rotation_z=90;
    live.open_assembly(nested_id)->session.commit(std::move(placed));
    live.open_assembly(nested_id)->session.document().save(nested_file);
    auto root=assembly::AssemblyDocument::create_default();const auto root_id=root.document_id;
    const auto root_file=directory/"sheet-box-assembly.asmz";
    live.add_assembly(std::move(root),root_file);
    static_cast<void>(live.insert_open_assembly(root_id,nested_id,"first"));
    const auto second=live.insert_open_assembly(root_id,nested_id,"second");
    auto repeated=live.open_assembly(root_id)->session.document();repeated.find_occurrence(second)->placement.x=450;
    live.open_assembly(root_id)->session.commit(std::move(repeated));
    live.open_assembly(root_id)->session.document().save(root_file);
    const auto native_assembly=live.open_assembly(root_id)->session.document().build_drawing_scene();
    const auto assembly_open=workspace::read_drawing_source(&live,root_file,root_id).second;
    const auto assembly_closed=workspace::read_drawing_source(nullptr,root_file,root_id).second;
    const auto assembly_references=document::serialize_viewer_reference_geometry(native_assembly.original_references);
    for(const auto* mesh:{&assembly_open,&assembly_closed}) {
        require(document::serialize_viewer_reference_geometry(mesh->original_references)==assembly_references,
            "Assembly Drawing attachment changed exact nested occurrence references");
        require(std::ranges::count_if(mesh->edges,drawing::detail::coplanar_sheet_attachment)==
            2*std::ranges::count_if(open.edges,drawing::detail::coplanar_sheet_attachment),
            "Assembly Drawing missed or mixed repeated Sheet attachment occurrences");
        const auto projection=drawing::project_edges(*mesh,drawing::ViewOrientation::Top);
        const auto local=attachments;
        for(double outer_x:{0.,450.}) {
            attachments=local;
            for(auto& rim:attachments)for(auto& p:rim.points)p={outer_x+120-p.y,30+p.x,p.z};
            check_projection(projection);
        }
        attachments=local;
    }
    require(kernel::body_calculation_count.load()==calculations,"Assembly Sheet Drawing calculated material");
    std::cout<<"Sheet Drawing: full and partial attachments, unrelated contacts, exact references, interactive/precise output and reopen passed\n";
}
