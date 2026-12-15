// Exact rotational surface contours and radius contacts, independent of OCCT.
void verify_cylindrical_contours(const std::filesystem::path& directory) {
    unsigned cases{};
    for(double scale:{.1,1.,100.})for(double tilt:{0.,.35,std::numbers::pi/2-1e-5})for(int facing:{1,-1})
    for(int axis=0;axis<3;++axis)for(bool nested:{false,true})for(bool reverse:{false,true}) {
        const auto rotate=[&](kernel::Vec3 p){for(int i=0;i<axis;++i)p={p.z,p.x,p.y};return p;};
        const std::string path=nested?"assembly/shaft":"";
        const auto source=[&](double radius,double height) {
            kernel::ViewerMesh mesh;
            auto surface=std::make_shared<kernel::SurfaceGeometry>();surface->kind=kernel::SurfaceGeometry::Kind::Cylinder;
            surface->origin=rotate({11*scale,-7*scale,3*scale});surface->axis=rotate({0,0,1});surface->radial=rotate({1,0,0});
            surface->radius=radius;surface->axial_min=-4*scale;surface->axial_max=surface->axial_min+height;surface->u_max=2*std::numbers::pi;surface->complete_profile=true;
            surface->semi_angle=.21; // Irrelevant to a Cylinder; never reinterpret it as a cone slope.
            kernel::FaceReference face{"shaft","cylindrical-wall",path};face.surface=surface;
            std::array<kernel::ViewerEdge,2> rims;
            for(unsigned end=0;end<2;++end){rims[end].reference={"shaft",end?"rim:end":"rim:start",path};rims[end].edge_treatment_side_references={face};}
            for(unsigned i=0;i<=26;++i) {
                const double angle=.17+2*std::numbers::pi*i/26;
                for(unsigned end=0;end<2;++end) {
                    auto p=kernel::dimension_add(surface->origin,rotate({radius*std::cos(angle),radius*std::sin(angle),end?surface->axial_max:surface->axial_min}));
                    if(i==26)p=rims[end].points.front();rims[end].points.push_back(p);mesh.vertices.push_back(p);
                }
                if(i)for(const auto index:{2*i-2,2*i,2*i-1,2*i,2*i+1,2*i-1})mesh.triangles.push_back(index);
                if(i){mesh.triangle_references.push_back(face);mesh.triangle_references.push_back(face);}
            }
            mesh.edges={rims[reverse?1:0],rims[reverse?0:1]};
            mesh.original_references.vertices=mesh.vertices;mesh.original_references.triangles=mesh.triangles;
            mesh.original_references.triangle_references=mesh.triangle_references;mesh.original_references.edges=mesh.edges;
            return mesh;
        };
        drawing::DrawingView view;view.id="shaft-view";view.source_document_id="shaft";view.source_path="unavailable-shaft.prtz";view.scale=.5;
        view.display_style=drawing::DisplayStyle::HiddenEdges;
        view.camera={rotate({1,0,0}),rotate({0,-std::sin(tilt),facing*std::cos(tilt)}),rotate({0,facing*std::cos(tilt),std::sin(tilt)})};
        auto mesh=source(5*scale,20*scale);
        const drawing::ProjectionCamera end_on{rotate({1,0,0}),rotate({0,1,0}),rotate({0,0,-1})};
        const auto axial=drawing::drawing_profile_mesh(mesh,end_on);
        require(std::ranges::none_of(axial.edges,[](const auto& edge){return edge.reference.semantic_key.starts_with("drawing-contour:");}),"Axial shaft view invented a zero-length side generator");
        drawing::prepare_interactive_view(view,std::make_shared<const kernel::ViewerMesh>(mesh));
        std::vector<drawing::ProjectedMeasurementCurve> contours;
        for(const auto& curve:drawing::projected_measurement_curves(view))if(curve.source.semantic_key.starts_with("drawing-contour:"))contours.push_back(curve);
        require(contours.size()==2,"Cylindrical shaft has no two exact, independently selectable boundary generators");
        require(contours[0].source!=contours[1].source,"Opposite shaft boundaries merged reference identity");
        drawing::MeasurementPicker picker;drawing::MeasurementPickRequest request;request.lines_only=true;request.mode=int(drawing::DimensionAttachmentKind::Line);
        for(const auto& curve:contours) {
            require(curve.line&&curve.source.instance_path==path,"Shaft generator lost line or occurrence identity");
            const drawing::Point2 point{(curve.points.front().x+curve.points.back().x)/2,(curve.points.front().y+curve.points.back().y)/2};
            const auto candidates=picker.candidates(view,point,.001*scale,request);
            require(std::ranges::any_of(candidates,[&](const auto& c){return c.attachment.reference==curve.source;}),"Shaft boundary cannot be selected by the common dimension picker");
        }
        for(bool order:{false,true}) {
            drawing::MeasurementPickRequest diameter_request;diameter_request.circles_only=true;diameter_request.cylinder_diameters=true;
            const auto& selected=contours[order?1:0];
            const drawing::Point2 middle{(selected.points.front().x+selected.points.back().x)/2,(selected.points.front().y+selected.points.back().y)/2};
            const auto picks=picker.candidates(view,middle,.001*scale,diameter_request);
            const auto pick=std::ranges::find_if(picks,[&](const auto& c){return c.attachment.reference==selected.source;});
            require(pick!=picks.end(),"Diameter command rejected a cylinder generator");
            auto diameter=drawing::make_drawing_dimension(view.id,drawing::DrawingDimensionKind::Diameter);diameter.attachments[0]=pick->attachment;
            diameter_request.cylinder_diameters=false;
            const auto radius_picks=picker.candidates(view,middle,.001*scale,diameter_request);
            require(std::ranges::none_of(radius_picks,[&](const auto& c){return c.attachment.reference==selected.source;}),"Radius command accepted a straight cylinder generator");
            auto dimension=drawing::make_drawing_dimension(view.id);
            dimension.direction=drawing::DimensionDirection::Horizontal;
            dimension.attachments={{drawing::DimensionAttachmentKind::Line,contours[order?1:0].source,{},.5},
                                   {drawing::DimensionAttachmentKind::Line,contours[order?0:1].source,{},.5}};
            for(double radius:{7*scale,3*scale,5*scale}) {
                drawing::prepare_interactive_view(view,std::make_shared<const kernel::ViewerMesh>(source(radius,20*scale)));
                drawing::refresh_drawing_dimension(view,dimension);
                drawing::refresh_drawing_dimension(view,diameter);
                auto measured=drawing::evaluate_drawing_dimension(view,diameter);
                require(measured.state==drawing::MeasurementState::Resolved&&measured.presentations.front().kind==kernel::ViewerDimensionKind::Linear&&
                    measured.presentations.front().label_prefix=="⌀"&&std::abs(measured.presentations.front().value-2*radius)<1e-7*std::max(1.,scale),"Silhouette diameter lost its true value or linear witnesses after regeneration");
                const auto evaluated=drawing::evaluate_drawing_dimension(view,dimension);
                require(evaluated.state==drawing::MeasurementState::Resolved&&std::abs(evaluated.presentations.front().value-2*radius)<1e-7*std::max(1.,scale),"Shaft boundary dimension failed to follow the exact changed diameter");
                for(auto delta:std::array{drawing::Point2{1,2},drawing::Point2{-2,-1},drawing::Point2{1,-1}}) {
                    drawing::drag_drawing_dimension(view,dimension,0,0,delta);
                    const auto before=drawing::evaluate_drawing_dimension(view,diameter).presentations.front();
                    drawing::drag_drawing_dimension(view,diameter,0,0,delta);
                    const auto after=drawing::evaluate_drawing_dimension(view,diameter).presentations.front();
                    require(after.label_position!=before.label_position&&after.witness_first==before.witness_first&&after.witness_second==before.witness_second&&
                        std::abs(after.value-2*radius)<1e-7*std::max(1.,scale),"Diameter grip did not move independently of its witnesses/value");
                    require(std::abs(drawing::evaluate_drawing_dimension(view,dimension).presentations.front().value-2*radius)<1e-7*std::max(1.,scale),"Dragging a shaft boundary dimension changed its measurement");
                }
            }
            // A side generator does not exist when looking along the axis.
            // Keep the side and occurrence through that singular direction.
            auto turned=view;
            auto held=diameter;
            const auto contacts=held.attachments;
            turned.camera=end_on;
            drawing::prepare_interactive_view(turned,std::make_shared<const kernel::ViewerMesh>(source(7*scale,20*scale)));
            drawing::refresh_drawing_dimension(turned,held);
            const auto axial_result=drawing::evaluate_drawing_dimension(turned,held);
            require(axial_result.state==drawing::MeasurementState::Unresolved&&held.attachments==contacts&&
                axial_result.presentations.size()==1&&std::abs(axial_result.presentations.front().value-10*scale)<1e-7*std::max(1.,scale),
                "Axial view silently rebound a side diameter to a rim or lost its last value");
            turned.camera=view.camera;
            turned.display_style=drawing::DisplayStyle::VisibleEdges;
            drawing::prepare_interactive_view(turned,turned.output_source);
            turned.projected_edges=std::vector<drawing::ProjectedEdge>{};
            drawing::refresh_drawing_dimension(turned,held);
            const auto recovered=drawing::evaluate_drawing_dimension(turned,held);
            require(recovered.state==drawing::MeasurementState::Resolved&&held.attachments==contacts&&
                std::abs(recovered.presentations.at(0).value-14*scale)<1e-7*std::max(1.,scale),
                "Returning to the original view failed to recover the same occluded cylinder side");
            auto axial_dimension=drawing::make_drawing_dimension(view.id);
            axial_dimension.attachments={{drawing::DimensionAttachmentKind::CurvePoint,contours.front().source,{},0},
                                        {drawing::DimensionAttachmentKind::CurvePoint,contours.front().source,{},1}};
            for(double height:{28*scale,14*scale,20*scale}) {
                drawing::prepare_interactive_view(view,std::make_shared<const kernel::ViewerMesh>(source(5*scale,height)));
                drawing::refresh_drawing_dimension(view,axial_dimension);drawing::refresh_drawing_dimension(view,dimension);
                const auto evaluated=drawing::evaluate_drawing_dimension(view,axial_dimension);
                require(evaluated.state==drawing::MeasurementState::Resolved&&std::abs(evaluated.presentations.front().value-height*std::abs(std::cos(tilt)))<1e-7*std::max(1.,scale),"Shaft boundary endpoints failed to follow changed length");
            }
            auto document=drawing::DrawingDocument::create_default();document.sheets.front().views={view};document.sheets.front().dimensions={dimension,diameter,axial_dimension};
            const auto file=directory/("shaft-contour-"+std::to_string(cases)+".drwz");document.save(file);
            const auto reopened=drawing::DrawingDocument::load(file);
            require(reopened.sheets.front().dimensions.front()==dimension,"Shaft dimension lost reference/side/layout on native reopen");
            require(reopened.sheets.front().dimensions[1]==diameter&&drawing::evaluate_drawing_dimension(reopened.sheets.front().views.front(),diameter).state==drawing::MeasurementState::Resolved,
                "Silhouette diameter lost its reference or requires external data after native reopen");
            auto precise=view;drawing::prepare_output_view(precise);
            require(!precise.output_source&&drawing::evaluate_drawing_dimension(precise,diameter).state==drawing::MeasurementState::Resolved,"Precise output lost the silhouette diameter");
            auto missing=view;auto geometry=*view.measurement_geometry;
            std::erase_if(geometry.curves,[&](const auto& curve){return curve.source==contours[order?0:1].source;});
            missing.measurement_geometry=drawing::share_measurement_geometry(std::move(geometry));
            const auto unresolved=drawing::evaluate_drawing_dimension(missing,diameter);
            require(unresolved.state==drawing::MeasurementState::Unresolved&&!unresolved.presentations.empty(),"Lost opposite contour did not retain a repairable last diameter");
            require(drawing::evaluate_drawing_dimension(reopened.sheets.front().views.front(),reopened.sheets.front().dimensions.front()).state==drawing::MeasurementState::Resolved,"Embedded shaft contour dimension could not reopen without its source Part");
            require(drawing::evaluate_drawing_dimension(reopened.sheets.front().views.front(),reopened.sheets.front().dimensions.back()).state==drawing::MeasurementState::Resolved,"Embedded shaft endpoint dimension could not reopen without its source Part");
            ++cases;
        }
    }
    std::cout<<"Cylindrical boundaries: "<<cases<<" axis/view/scale/occurrence/rim/selection-order cases, repeated diameter changes, label drags and embedded reopen passed\n";
}
void verify_independent_rounded_boundaries(const std::filesystem::path& directory) {
    unsigned cases{};
    for(bool staggered:{false,true})for(bool horizontal:{false,true})for(bool reverse:{false,true})for(bool automatic:{false,true})
        for(int pair=0;pair<3;++pair)for(auto kind:{drawing::DrawingDimensionKind::Linear,drawing::DrawingDimensionKind::Chain}) {
            const auto point=[&](double x,double y){return horizontal?drawing::Point2{y,x}:drawing::Point2{x,y};};
            auto view=test::rounded_boundary_view(3,5,horizontal,staggered);
            drawing::MeasurementPicker picker;drawing::MeasurementPickRequest request;
            if(!automatic)request.mode=int(drawing::DimensionAttachmentKind::Line);
            const auto pick=[&](drawing::Point2 cursor) {
                const auto candidates=picker.candidates(view,cursor,.1,request);
                const auto candidate=std::ranges::find_if(candidates,[](const auto& p){return p.attachment.kind==drawing::DimensionAttachmentKind::Line;});
                require(candidate!=candidates.end(),"Independent round/axis not selectable as a line");return candidate->attachment;
            };
            auto first=pick(point(pair==2?0:-23,4)),second=pick(point(pair==1?0:35,4));
            require(first.reference!=second.reference,"Independent contour references merged");
            if(reverse)std::swap(first,second);
            auto dimension=drawing::make_drawing_dimension(view.id,kind);dimension.attachments={first,second};
            drawing::resize_dimension_segments(dimension);
            for(const auto radii:std::array{std::pair{3.,5.},std::pair{7.,2.},std::pair{4.,9.}}) {
                view=test::rounded_boundary_view(radii.first,radii.second,horizontal,staggered);
                const double expected=pair==0?50+radii.first+radii.second:pair==1?20+radii.first:30+radii.second;
                for(auto delta:std::array{drawing::Point2{1,2},drawing::Point2{-2,-1},drawing::Point2{1,-1}}) {
                    drawing::refresh_drawing_dimension(view,dimension);drawing::drag_drawing_dimension(view,dimension,0,0,delta);
                    const auto result=drawing::evaluate_drawing_dimension(view,dimension);
                    require(result.state==drawing::MeasurementState::Resolved&&std::abs(result.presentations.front().value-expected)<1e-8,
                        "Independent round/axis dimension did not follow exact changed surfaces");
                }
                require(dimension.attachments[0]==first&&dimension.attachments[1]==second,"Radius change/label drag replaced the selected side or occurrence");
                drawing::MeasurementPickRequest points;points.mode=int(drawing::DimensionAttachmentKind::Point);
                const auto endpoint=picker.candidates(view,point(-20-radii.first,-10),.1,points);
                require(std::ranges::none_of(endpoint,[](const auto& p){return p.attachment.reference.semantic_key.starts_with("drawing-cylinder-diameter:");}),
                    "Cylindrical measurement support invented a trimming endpoint");
                ++cases;
            }
            auto saved=drawing::DrawingDocument::create_default();saved.sheets.front().views={view};saved.sheets.front().dimensions={dimension};
            const auto path=directory/("independent-rounds-"+std::to_string(cases)+".drwz");saved.save(path);
            auto reopened=drawing::DrawingDocument::load(path);
            require(reopened.sheets.front().dimensions.front()==dimension&&
                drawing::evaluate_drawing_dimension(reopened.sheets.front().views.front(),dimension).state==drawing::MeasurementState::Resolved,
                "Independent boundary dimension lost attachment on native reopen");
            drawing::prepare_output_view(saved.sheets.front().views.front());saved.save(path);reopened=drawing::DrawingDocument::load(path);
            require(drawing::evaluate_drawing_dimension(reopened.sheets.front().views.front(),dimension).state==drawing::MeasurementState::Resolved,
                "Independent boundary dimension lost attachment without interactive packet");
            auto missing=*view.measurement_geometry;
            std::erase_if(missing.curves,[&](const auto& c){return c.source==first.reference;});
            if(!first.reference.semantic_key.starts_with("axis:")) {
                view.measurement_geometry=drawing::share_measurement_geometry(std::move(missing));
                const auto lost=drawing::evaluate_drawing_dimension(view,dimension);
                require(lost.state!=drawing::MeasurementState::Resolved&&!lost.presentations.empty(),"Missing boundary was silently rebound or lost its last presentation");
            }
        }
    std::cout<<"Independent rounded boundaries: "<<cases<<" line/axis/orientation/order/kind/radius cases, label drags and native reopen passed\n";
}
void verify_rotational_dimensions(const std::filesystem::path& directory) {
    unsigned cases{};
    const auto persist=[&](const drawing::DrawingView& view,const drawing::DrawingDimension& dimension,double expected) {
        auto document=drawing::DrawingDocument::create_default();
        document.sheets.front().views={view};document.sheets.front().dimensions={dimension};
        const auto path=directory/("rotational-dimension-"+std::to_string(cases)+".drwz");document.save(path);
        const auto loaded=drawing::DrawingDocument::load(path);
        const auto& d=loaded.sheets.front().dimensions.front();
        const auto result=drawing::evaluate_drawing_dimension(loaded.sheets.front().views.front(),d);
        require(d.attachments==dimension.attachments&&result.state==drawing::MeasurementState::Resolved&&
            std::abs(result.presentations.front().value-expected)<1e-8,"Rotational dimension lost its native reference/value");
    };
    for(double scale:{.25,1.,3.})for(double diameter:{16.,40.,200.})for(bool reverse:{false,true}) {
        auto view=test::pitch_dimension_view(diameter,scale);if(reverse)view.camera.vertical={0,-1,0},view.camera.depth={0,0,-1};
        const auto curves=drawing::projected_measurement_curves(view);const auto& c=curves.front();
        const auto cursor=c.points[c.points.size()/8];
        drawing::MeasurementPicker picker;drawing::MeasurementPickRequest request;request.automatic_dimension=true;
        const auto picks=picker.candidates(view,cursor,.1,request);
        const auto selected=std::ranges::find_if(picks,[&](const auto& p){return p.attachment.reference==c.source&&p.attachment.kind==drawing::DimensionAttachmentKind::CurvePoint;});
        require(selected!=picks.end(),"Automatic dimension cannot select the pitch circle");
        require(drawing::automatic_dimension_kind(view,selected->attachment)==drawing::DrawingDimensionKind::Diameter,"Pitch circle did not select automatic diameter");
        for(auto kind:{drawing::DrawingDimensionKind::Diameter,drawing::DrawingDimensionKind::Radius}) {
            auto d=drawing::make_drawing_dimension(view.id,kind);d.attachments[0]=selected->attachment;
            const double expected=kind==drawing::DrawingDimensionKind::Diameter?diameter:diameter/2;
            for(auto delta:std::array{drawing::Point2{3,5},drawing::Point2{-6,-2},drawing::Point2{2,-4}}) {
                drawing::drag_drawing_dimension(view,d,0,0,delta);
                const auto result=drawing::evaluate_drawing_dimension(view,d);
                require(result.state==drawing::MeasurementState::Resolved&&std::abs(result.presentations.front().value-expected)<1e-8,"Pitch dimension drag changed its analytic value");
            }
            persist(view,d,expected);++cases;
        }
        view.model_annotations.front().visible=false;
        require(picker.candidates(view,cursor,.1,request).empty(),"Erased pitch circle remains selectable");
        view.model_annotations.front().visible=true;view.model_annotations.front().unresolved=true;
        require(picker.candidates(view,cursor,.1,request).empty(),"Missing pitch circle silently rebound");
    }
    for(bool horizontal:{false,true})for(bool reverse:{false,true})for(bool axis:{false,true})for(double angle:{10.,20.,35.}) {
        const auto view=test::cone_dimension_view(angle,horizontal);const auto curves=drawing::projected_measurement_curves(view);
        std::vector<drawing::ProjectedMeasurementCurve> sides;
        for(const auto& c:curves)if(c.source.semantic_key.starts_with("drawing-contour:"))sides.push_back(c);
        require(sides.size()==2,"Cone lost its exact boundary lines");
        const auto& second=axis?*std::ranges::find_if(curves,[](const auto& c){return c.axis;}):sides[1];
        const auto pick=[&](const auto& c) {
            const drawing::Point2 p{.63*c.points.front().x+.37*c.points.back().x,.63*c.points.front().y+.37*c.points.back().y};
            drawing::MeasurementPickRequest request;request.automatic_dimension=true;
            const auto picks=drawing::measurement_candidates(view,p,.01,request);
            const auto selected=std::ranges::find_if(picks,[&](const auto& q){return q.attachment.reference==c.source&&q.attachment.kind==drawing::DimensionAttachmentKind::Line;});
            require(selected!=picks.end(),"Cone boundary/axis cannot be picked as a line");return selected->attachment;
        };
        auto a=pick(sides[0]),b=pick(second);if(reverse)std::swap(a,b);
        require(drawing::automatic_dimension_kind(view,a,&b)==drawing::DrawingDimensionKind::Angular,"Cone lines did not select automatic angle");
        auto d=drawing::make_drawing_dimension(view.id,drawing::DrawingDimensionKind::Angular);d.attachments={a,b};
        const double expected=axis?angle:2*angle;
        const auto result=drawing::evaluate_drawing_dimension(view,d);
        require(result.state==drawing::MeasurementState::Resolved&&std::abs(result.presentations.front().value-expected)<1e-8,"Cone angle differs from its analytic semi-angle");
        persist(view,d,expected);++cases;
    }
    std::cout<<cases<<" pitch-circle and cone-angle dimension cases passed\n";
}
void verify_surface_contours(const std::filesystem::path& directory) {
    verify_rotational_dimensions(directory);
    verify_cylindrical_contours(directory);
    verify_independent_rounded_boundaries(directory);
    using K=kernel::SurfaceGeometry::Kind;
    const double pi=std::numbers::pi;
    {
        kernel::ViewerMesh arc;kernel::ViewerEdge edge;edge.reference={"rim","trimmed-circle",{}};
        for(int i=0;i<=5;++i){const double t=-pi/3+2*pi*i/15;edge.points.push_back({2.75*std::cos(t),2.75*std::sin(t),-2});}
        arc.edges={edge};const auto exact=drawing::drawing_profile_mesh(arc,{{0,0,1},{1,0,0},{0,-1,0}});
        double high=0;for(const auto p:exact.edges.front().points)high=std::max(high,p.x);
        require(std::abs(high-2.75)<1e-12,"Trimmed edge-on circle leaves a gap at its extremum");
        require(exact.edges.front().points.front()==edge.points.front()&&exact.edges.front().points.back()==edge.points.back(),"Extremum refinement changed trimmed circle endpoints");
    }
    for(const int count:{25,26,27})for(const double phase:{0.,.17}) {
        kernel::ViewerMesh circle;kernel::ViewerEdge edge;edge.reference={"rim","circle",{}};
        for(int i=0;i<=count;++i){const auto t=phase+2*pi*i/count;edge.points.push_back({2.75*std::cos(t),2.75*std::sin(t),-2});}
        edge.points.back()=edge.points.front();circle.edges.push_back(edge);
        const drawing::ProjectionCamera camera{{0,0,1},{1,0,0},{0,-1,0}};
        const auto exact=drawing::drawing_profile_mesh(circle,camera);
        double low=0,high=0;for(const auto p:exact.edges.front().points){low=std::min(low,p.x);high=std::max(high,p.x);}
        require(std::abs(low+2.75)<1e-12&&std::abs(high-2.75)<1e-12,"Edge-on circle display stops short of its exact extrema");
        require(exact.edges.front().reference==edge.reference&&circle.edges.front().points==edge.points,"Circle display refinement changed native reference or source samples");
    }
    {
        kernel::ViewerMesh cone;
        auto support=std::make_shared<kernel::SurfaceGeometry>();support->kind=K::Cone;
        support->radius=5;support->semi_angle=std::atan(.5);support->axial_max=2.8;
        kernel::FaceReference face{"cone","trimmed",{}};face.surface=support;
        const auto plane=[](std::string name,kernel::Vec3 origin,kernel::Vec3 normal) {
            kernel::FaceReference f{"trim",std::move(name),{}};auto s=std::make_shared<kernel::SurfaceGeometry>();
            s->origin=origin;s->axis=normal;f.surface=s;return f;
        };
        const auto bottom=plane("bottom",{0,0,0},{0,0,1}),top=plane("top",{6,0,0},kernel::dimension_unit({1,0,1}));
        std::array<kernel::ViewerEdge,4> edges;
        for(unsigned i=0;i<4;++i){edges[i].reference={"trim","edge"+std::to_string(i),{}};edges[i].edge_treatment_side_references={face};}
        edges[0].edge_treatment_side_references.push_back(bottom);edges[1].edge_treatment_side_references.push_back(top);
        for(unsigned i=0;i<=24;++i) {
            const double angle=-pi/3+2*pi*i/72,z=(6-5*std::cos(angle))/(1+.5*std::cos(angle));
            for(const double station:{0.,z})cone.vertices.push_back({(5+.5*station)*std::cos(angle),(5+.5*station)*std::sin(angle),station});
            edges[0].points.push_back(cone.vertices[2*i]);edges[1].points.push_back(cone.vertices[2*i+1]);
            if(i)for(const auto index:{2*i-2,2*i,2*i-1,2*i,2*i+1,2*i-1})cone.triangles.push_back(index);
            if(i){cone.triangle_references.push_back(face);cone.triangle_references.push_back(face);}
        }
        for(unsigned i=0;i<2;++i) {
            const unsigned offset=i?48:0;edges[i+2].points={cone.vertices[offset],cone.vertices[offset+1]};
            const auto p=edges[i+2].points.front();
            edges[i+2].edge_treatment_side_references.push_back(plane("side"+std::to_string(i),{},kernel::dimension_unit({-p.y,p.x,0})));
        }
        for(auto& edge:edges)cone.edges.push_back(std::move(edge));
        const auto exact=drawing::drawing_profile_mesh(cone,{{0,0,1},{1,0,0},{0,-1,0}});
        std::vector<kernel::ViewerEdge> contours;
        for(const auto& edge:exact.edges)if(edge.reference.semantic_key.starts_with("drawing-contour:"))contours.push_back(edge);
        require(contours.size()==1,"Convex cone trim did not retain exactly its in-domain generator");
        const auto a=contours.front().points.front(),b=contours.front().points.back();
        require(std::abs(a.x-5)<1e-9&&std::abs(a.z)<1e-9&&std::abs(b.x-16./3)<1e-9&&std::abs(b.z-2./3)<1e-9,"Cone trim used sampled bounds instead of exact plane intersection");
        auto snapshot=drawing::DrawingDocument::create_default();
        auto view=drawing::DrawingDocument::create_view("unavailable","missing.prtz",cone,drawing::ViewOrientation::Front);
        view.camera={{0,0,1},{1,0,0},{0,-1,0}};
        drawing::prepare_interactive_view(view,std::make_shared<const kernel::ViewerMesh>(cone));
        // Reproduce a saved projection lacking its analytic boundary. Opening
        // must use the embedded calculated packet, without loading the Part.
        zima::test::edit_published(view.projected_edges,[](auto& values){std::erase_if(values,[](const auto& e){return e.source.semantic_key.starts_with("drawing-contour:");});});
        auto stale=*view.measurement_geometry;
        std::erase_if(stale.curves,[](const auto& c){return c.source.semantic_key.starts_with("drawing-contour:");});
        view.measurement_geometry=drawing::share_measurement_geometry(std::move(stale));
        snapshot.sheets.front().views={view};const auto path=directory/"embedded-contour.drwz";snapshot.save(path);
        const auto reopened=drawing::DrawingDocument::load(path);const auto& restored=reopened.sheets.front().views.front();
        drawing::MeasurementPickRequest request;request.lines_only=true;
        const auto picks=drawing::measurement_candidates(restored,{1./3,31./6},.01,request);
        if(std::ranges::none_of(picks,[&](const auto& p){return p.attachment.reference==contours.front().reference;})) {
            std::cerr<<"Reopened cone edges="<<restored.projected_edges.size()<<" curves="<<restored.measurement_geometry->curves.size()<<" picks="<<picks.size()<<'\n';
            for(const auto& c:drawing::projected_measurement_curves(restored))if(c.source.semantic_key.starts_with("drawing-contour:"))
                std::cerr<<"Cone contour "<<c.source.semantic_key<<" from="<<c.points.front().x<<','<<c.points.front().y<<" to="<<c.points.back().x<<','<<c.points.back().y<<'\n';
        }
        require(std::ranges::any_of(picks,[&](const auto& p){return p.attachment.reference==contours.front().reference;}),"Opening a Drawing did not rebuild analytic contour picking from its embedded source");
        require(restored.source_path==view.source_path&&restored.id==view.id&&restored.scale==view.scale,"Opening contour projection changed authored view properties");
    }
    kernel::ViewerMesh mesh;
    auto surface=std::make_shared<kernel::SurfaceGeometry>();
    surface->kind=K::Torus;surface->radius=5;surface->minor_radius=1;
    surface->u_max=2*pi;surface->v_min=pi;surface->v_max=1.5*pi;surface->complete_profile=true;
    kernel::FaceReference face{"round","fillet-face","assembly/bolt"};face.contour_surface=surface;
    for(int u=0;u<=32;++u)for(int v=0;v<=8;++v) {
        const auto a=2*pi*u/32,b=pi+pi*v/16;
        mesh.vertices.push_back({(5+std::cos(b))*std::cos(a),(5+std::cos(b))*std::sin(a),std::sin(b)});
    }
    for(unsigned u=0;u<32;++u)for(unsigned v=0;v<8;++v) {
        const auto a=u*9+v,b=a+9;
        for(const auto index:{a,b,a+1,b,b+1,a+1})mesh.triangles.push_back(index);
        mesh.triangle_references.push_back(face);mesh.triangle_references.push_back(face);
    }
    mesh.original_references.vertices=mesh.vertices;mesh.original_references.triangles=mesh.triangles;
    mesh.original_references.triangle_references=mesh.triangle_references;
    const auto encoded=document::serialize_surface_geometry(*surface);
    require(document::load_surface_geometry(encoded)==*surface,"Torus support/domain did not roundtrip");
    kernel::BodyResult body;body.mesh=mesh;
    const auto loaded=document::load_body_result(document::serialize_body_result(body));
    require(loaded.mesh.original_references.triangle_references.front().contour_surface&&
        *loaded.mesh.original_references.triangle_references.front().contour_surface==*surface&&
        !loaded.mesh.original_references.triangle_references.front().surface,"Native contour data leaked into placement support or failed to persist");
    unsigned cases=0;
    for(const int orientation:{1,-1}) {
        drawing::DrawingView view;view.id="profile-view";view.scale=5;
        view.camera={{0,0,1},{double(orientation),0,0},{0,double(-orientation),0}};
        drawing::prepare_interactive_view(view,std::make_shared<const kernel::ViewerMesh>(mesh));
        const auto profiles=drawing::projected_measurement_curves(view);
        unsigned contours=0;
        for(const auto& curve:profiles)if(curve.source.semantic_key.starts_with("drawing-contour:")) {
            ++contours;require(curve.circular&&curve.center&&std::abs(std::hypot(curve.cosine_axis.x,curve.cosine_axis.y)-1)<1e-9,"Contour lost exact radius");
            drawing::MeasurementPickRequest request;request.circles_only=true;
            const auto middle=curve.points[curve.points.size()/2];
            require(!drawing::measurement_candidates(view,middle,.01,request).empty(),"Visible meridian cannot be picked for radius");
            auto dimension=drawing::make_drawing_dimension(view.id,drawing::DrawingDimensionKind::Radius);
            dimension.attachments={{drawing::DimensionAttachmentKind::CurvePoint,curve.source,{},.5}};
            for(const bool reversed:{false,true})for(const bool shortened:{false,true})
            for(const double rotation:{0.,45.,90.,135.,180.,225.,270.,315.}) {
                dimension.segments[0].layout.arrows_reversed=reversed;
                dimension.segments[0].layout.radius_center_line_hidden=shortened;
                dimension.segments[0].layout.radius_rotation_degrees=rotation;
                drawing::refresh_drawing_dimension(view,dimension);
                const auto evaluated=drawing::evaluate_drawing_dimension(view,dimension);
                require(evaluated.state==drawing::MeasurementState::Resolved,"Meridian dimension failed");
                const auto& value=evaluated.presentations.front();
                const auto rim=value.witness_second;
                require(std::abs(std::hypot(rim.x-curve.center->x,rim.y-curve.center->y)-1)<1e-9,"Arrow left measured circle");
                // This source meridian occupies z <= 0 and radius <= R.
                require(rim.x<=1e-8&&std::abs(rim.y)<=5+1e-8,"Arrow escaped trimmed fillet arc");
                for(const drawing::Point2 movement:std::array{drawing::Point2{.1,.2},drawing::Point2{-.2,-.1},drawing::Point2{.1,-.1}}) {
                    drawing::drag_drawing_dimension(view,dimension,0,0,movement);
                    const auto moved=drawing::evaluate_drawing_dimension(view,dimension).presentations.front();
                    require(std::abs(moved.value-1)<1e-9&&moved.witness_second.x<=1e-8&&std::abs(moved.witness_second.y)<=5+1e-8,"Repeated drag lost radius/contact");
                }
                require(drawing::deserialize_drawing_dimensions(drawing::serialize_drawing_dimensions({dimension})).front()==dimension,"Contour attachment/layout did not roundtrip");
                ++cases;
            }
        }
        require(contours==2,"Both silhouette meridians must have independent face-based references");
        auto changed=mesh;auto next=std::make_shared<kernel::SurfaceGeometry>(*surface);next->minor_radius=.5;
        for(auto& reference:changed.triangle_references)reference.contour_surface=next;
        for(auto& reference:changed.original_references.triangle_references)reference.contour_surface=next;
        const auto updated=drawing::drawing_profile_mesh(changed,view.camera);
        require(updated.edges.size()==2&&updated.edges[0].reference==drawing::drawing_profile_mesh(mesh,view.camera).edges[0].reference,"Radius change replaced contour identity");
    }
    drawing::ProjectionCamera oblique{{1,0,0},{0,1,0},{0,0,1}};
    require(drawing::drawing_profile_mesh(mesh,oblique).edges.empty(),"Noncircular projection offered a circular meridian");
    auto cut=mesh;auto trimmed=std::make_shared<kernel::SurfaceGeometry>(*surface);trimmed->complete_profile=false;
    for(auto& reference:cut.triangle_references)reference.contour_surface=trimmed;
    require(drawing::drawing_profile_mesh(cut,{{0,0,1},{1,0,0},{0,-1,0}}).edges.empty(),"Nonrectangular trimmed face acquired a false contour");
    std::cout<<"Surface contour radius/drag matrix: "<<cases<<" cases passed\n";
}
