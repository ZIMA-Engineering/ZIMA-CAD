#pragma once
#include "edit_published_geometry.hpp"
#include <zima/drawing/measurement_dimension.hpp>
#include <zima/drawing/model_annotations.hpp>
#include <numbers>

namespace zima::test {
inline drawing::DrawingView symmetric_dimension_view(double half_angle=0,bool horizontal=false,double size=10) {
    drawing::DrawingView view;view.id="symmetry-view";view.source_document_id="symmetric-part";
    view.source_path="unavailable-symmetric-part.prtz";view.scale=2;
    view.camera={{1,0,0},{0,1,0},{0,0,1}};
    drawing::MeasurementGeometry geometry;
    const auto point=[&](double x,double y){return horizontal?kernel::Vec3{y,x,0}:kernel::Vec3{x,y,0};};
    for(int side:{-1,1}) {
        const auto start=point(side*(half_angle?size*std::tan(half_angle*std::numbers::pi/180):size),half_angle?size:0);
        const auto end=point(side*(half_angle?3*size*std::tan(half_angle*std::numbers::pi/180):size),3*size);
        drawing::MeasurementCurve curve;curve.source={"symmetric",side<0?"left":"right","assembly/part"};curve.line=true;curve.points={start,end};
        geometry.curves.push_back(curve);
        drawing::ProjectedEdge edge;edge.source=curve.source;edge.points={{start.x,start.y},{end.x,end.y}};zima::test::edit_published(view.projected_edges,[&](auto& values){values.push_back(edge);});
    }
    drawing::ModelAnnotation axis;axis.kind=drawing::ModelAnnotationKind::Axis;axis.visible=true;
    axis.source={view.source_document_id,"symmetric","axis:symmetry","assembly/part"};
    axis.model_axis=std::array<kernel::Vec3,2>{point(0,0),point(0,3*size)};
    axis.model_envelope.include(point(-size,0));axis.model_envelope.include(point(size,3*size));
    view.measurement_geometry=drawing::share_measurement_geometry(std::move(geometry));
    view.model_annotations.push_back(axis);return view;
}
inline drawing::DrawingView cone_dimension_view(double angle_degrees=20.,bool horizontal=false) {
    kernel::ViewerMesh mesh;
    auto surface=std::make_shared<kernel::SurfaceGeometry>();
    surface->kind=kernel::SurfaceGeometry::Kind::Cone;
    surface->radius=5;surface->semi_angle=angle_degrees*std::numbers::pi/180.;
    surface->axial_max=20;surface->u_max=2*std::numbers::pi;surface->complete_profile=true;
    kernel::FaceReference face{"cone","wall","assembly/cone"};face.surface=surface;
    std::array<kernel::ViewerEdge,2> rims;
    for(unsigned end=0;end<2;++end) {
        rims[end].reference={"cone",end?"top":"bottom",face.instance_path};
        rims[end].edge_treatment_side_references={face};
    }
    for(unsigned i=0;i<=26;++i) {
        const double a=.17+2*std::numbers::pi*i/26;
        for(unsigned end=0;end<2;++end) {
            const double z=end?20.:0.,r=5+z*std::tan(surface->semi_angle);
            kernel::Vec3 p{r*std::cos(a),r*std::sin(a),z};
            if(i==26)p=rims[end].points.front();
            rims[end].points.push_back(p);mesh.vertices.push_back(p);
        }
        if(i) {
            for(const auto index:{2*i-2,2*i,2*i-1,2*i,2*i+1,2*i-1})mesh.triangles.push_back(index);
            mesh.triangle_references.push_back(face);mesh.triangle_references.push_back(face);
        }
    }
    mesh.edges={rims[0],rims[1]};
    drawing::DrawingView view;view.id="cone-view";view.source_document_id="cone-part";
    view.source_path="unavailable-cone.prtz";view.scale=2;
    view.display_style=drawing::DisplayStyle::HiddenEdges;
    view.camera=horizontal?drawing::ProjectionCamera{{0,0,1},{1,0,0},{0,-1,0}}:
        drawing::ProjectionCamera{{1,0,0},{0,0,1},{0,1,0}};
    drawing::prepare_interactive_view(view,std::make_shared<const kernel::ViewerMesh>(mesh));
    drawing::ModelAnnotation axis;axis.kind=drawing::ModelAnnotationKind::Axis;axis.visible=true;
    axis.source={view.source_document_id,"cone","axis:cone",face.instance_path};
    axis.model_axis=std::array<kernel::Vec3,2>{{{0,0,0},{0,0,20}}};
    axis.model_envelope.include({-20,-20,0});axis.model_envelope.include({20,20,20});
    view.model_annotations.push_back(std::move(axis));return view;
}
inline drawing::DrawingView pitch_dimension_view(double diameter=40.,double scale=1.) {
    drawing::DrawingView view;view.id="pitch-view";view.source_document_id="gear-part";
    view.source_path="unavailable-gear.prtz";view.scale=scale;
    view.camera={{1,0,0},{0,1,0},{0,0,1}};
    drawing::ModelAnnotationSource source;source.document_id=view.source_document_id;source.instance_path="assembly/gear";
    kernel::ViewerDimension d;d.kind=kernel::ViewerDimensionKind::Diameter;
    d.reference={"gear","gear:pitch-circle",source.instance_path};
    d.witness_first={3,7,11};d.witness_second={3+diameter/2,7,11};d.plane_normal={0,0,1};d.value=diameter;
    source.dimensions={d};drawing::refresh_model_annotations(view,std::vector{source});
    view.model_annotations.front().visible=true;return view;
}
}
