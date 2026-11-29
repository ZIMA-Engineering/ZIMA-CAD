#include <zima/sketcher/sketch.hpp>
#include <zima/sketcher/sketch_trim.hpp>
#include <zima/sketcher/curve_geometry.hpp>
#include <zima/viewer/picking.hpp>
#include <zima/document/part_document.hpp>
#include "sketch_tangent_reference_studies.hpp"
#include "sketch_slot_direction_studies.hpp"
#include "form_sweep_profile_study.hpp"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <iterator>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <numbers>
#include <set>
#include <stdexcept>
#include "native_tangent_contact_study.hpp"
#include "native_arc_axis_study.hpp"
#include "trimmed_rectangle_arc_study.hpp"
#include "sketch_corner_annotation_study.hpp"
#include "sketch_coordinate_incidence_study.hpp"
#include "sketch_external_dimension_study.hpp"
#include "perpendicular_junction_study.hpp"
#include "sketch_mirror_drag_study.hpp"
#include "sketch_external_midpoint_study.hpp"
#include "sketch_coupled_dimension_study.hpp"
#include "double_circle_tangent_study.hpp"
#include "sketch_copied_circle_contact_study.hpp"

namespace {
void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}
}

int main() {
    try {
        if(std::getenv("ZIMA_CPP_VERIFY_COPIED_CIRCLE_ONLY"))return zima::test::run_copied_circle_contact_study();
        if(std::getenv("ZIMA_CPP_VERIFY_DOUBLE_CIRCLE_ONLY"))return zima::test::run_double_circle_tangent_study();
        if(std::getenv("ZIMA_CPP_VERIFY_COUPLED_DIMENSION_ONLY"))return zima::test::run_sketch_coupled_dimension_study();
        if(std::getenv("ZIMA_CPP_VERIFY_EXTERNAL_MIDPOINT_ONLY"))return run_sketch_external_midpoint_study();
        if(std::getenv("ZIMA_CPP_VERIFY_MIRROR_DRAG_ONLY"))return run_sketch_mirror_drag_study();
        if(std::getenv("ZIMA_CPP_VERIFY_PERPENDICULAR_JUNCTION_ONLY"))
            return run_perpendicular_junction_study();
        zima::test::run_sketch_coupled_dimension_study();
        run_sketch_external_dimension_study();
        run_sketch_corner_annotation_study();
        if(const auto* path=std::getenv("ZIMA_CPP_VERIFY_TRIMMED_RECTANGLE_ARC"))return run_trimmed_rectangle_arc_study(path);
        if(std::getenv("ZIMA_CPP_VERIFY_ARC_AXIS_ONLY"))return run_native_arc_axis_study();
        if(std::getenv("ZIMA_CPP_VERIFY_NATIVE_CURVE_CONTACT"))return run_native_tangent_contact_study();
        if(zima::test::run_copied_circle_contact_study()!=0)return 1;
        const auto rectangle_fixture=(std::filesystem::path(__FILE__).parent_path()/"fixtures/sketch/trimmed-rectangle-circle.json").string();
        run_trimmed_rectangle_arc_study(rectangle_fixture.c_str());
        run_form_sweep_profile_study();
        run_external_point_circle_segment_study();
        run_sketch_tangent_reference_studies();
        using zima::sketcher::DimensionKind;
        run_external_coordinate_incidence_study();
        {
            using namespace zima::sketcher;
            const auto reference = [](std::string id, ExternalReferenceKind kind,
                    std::vector<std::array<double,2>> points, bool infinite=false) {
                SketchExternalReference ref;
                ref.id=id;ref.kind=kind;ref.source_document_id="source";
                ref.source_owner_id="source-feature";ref.source_semantic_key=id;
                ref.cached_points=std::move(points);ref.infinite=infinite;
                return ref;
            };
            const auto line=reference("plane-line",ExternalReferenceKind::Face,{{49,10},{51,10}},true);
            const auto anchor=reference("anchor",ExternalReferenceKind::Point,{{0,3}});
            const auto vertical_line=reference("vertical-plane-line",
                ExternalReferenceKind::Face,{{-20,-10},{-20,20}},true);
            {
                // The reported case is a side of an already completed H/V
                // rectangle.  Both contacts must be solved as one intent so
                // the first contact cannot choose an incompatible free branch.
                auto rectangle=Sketch::create_default();
                const auto bottom=rectangle.add_segment(-493.677,264.554,
                    -297.935,264.554);
                const auto right=rectangle.add_segment(-297.935,264.554,
                    -297.935,453.698);
                const auto top=rectangle.add_segment(-297.935,453.698,
                    -493.677,453.698);
                const auto left=rectangle.add_segment(-493.677,453.698,
                    -493.677,264.554);
                for(const auto& [id,kind]:std::vector{
                        std::pair{bottom,ConstraintKind::Horizontal},
                        std::pair{right,ConstraintKind::Vertical},
                        std::pair{top,ConstraintKind::Horizontal},
                        std::pair{left,ConstraintKind::Vertical}})
                    static_cast<void>(rectangle.add_segment_constraint(id,kind));
                auto rectangle_support=reference("rectangle-face-line",
                    ExternalReferenceKind::Face,
                    {{-450,0},{-450,925}},true);
                rectangle.add_external_reference(rectangle_support);
                const auto rectangle_source_before=rectangle.external_references;
                const auto rectangle_added=rectangle.
                    add_segment_on_external_line_constraint(
                        left,rectangle_support.id);
                const auto& constrained=*std::ranges::find(
                    rectangle.segments,left,&SketchSegment::id);
                require(rectangle_added.size()==2&&
                        std::abs(rectangle.find_point(
                            constrained.first_point_id)->x+450)<1e-8&&
                        std::abs(rectangle.find_point(
                            constrained.second_point_id)->x+450)<1e-8&&
                        rectangle.external_references==rectangle_source_before,
                    "Completed rectangle side did not bind atomically to its external Face line");

                // The same relation must keep the external Face read-only
                // through dimensions, repeated dragging and save/reopen.
                auto s=Sketch::create_default();
                const auto side=s.add_segment(-493.677,264.554,
                    -493.677,453.698);
                static_cast<void>(s.add_segment_constraint(
                    side,ConstraintKind::Vertical));
                auto support=reference("external-face-line",
                    ExternalReferenceKind::Face,
                    {{-450,0},{-450,925}},true);
                s.add_external_reference(support);
                auto length=s.create_segment_dimension(side);
                length.locked=true;s.apply_dimension(length);
                const auto source_before=s.external_references;
                const auto added=
                    s.add_segment_on_external_line_constraint(
                        side,support.id);
                require(added.size()==2&&
                        std::ranges::count_if(s.constraints,
                            [&](const auto& constraint) {
                                return !constraint.suppressed&&
                                    constraint.kind==
                                        ConstraintKind::PointOnLine&&
                                    constraint.geometry_id==support.id;
                            })==2,
                    "Segment-on-external-line did not persist both contacts");
                const auto first=s.segments.front().first_point_id;
                const auto second=s.segments.front().second_point_id;
                const auto check=[&] {
                    const auto* a=s.find_point(first);
                    const auto* b=s.find_point(second);
                    require(std::abs(a->x+450)<1e-8&&
                            std::abs(b->x+450)<1e-8,
                        "Segment endpoints left the external line");
                    require(std::abs(std::hypot(b->x-a->x,b->y-a->y)-
                            s.dimensions.front().value)<1e-7,
                        "Segment-on-external-line changed its driving length equation");
                };
                check();
                require(s.external_references==source_before,
                    "Segment-on-external-line modified its read-only source");
                for(const double value:{220.,180.,205.}) {
                    require(s.set_dimension_value(length.id,value),
                        "Segment-on-external-line dimension edit failed");
                    check();
                }
                const auto before_y=s.find_point(second)->y;
                require(s.move_point(second,-450,before_y+25),
                    "Segment-on-external-line could not slide during drag");
                check();
                require(std::abs(s.find_point(second)->y-before_y)>1,
                    "Segment-on-external-line drag reported no movement");
                auto reopened=Sketch::from_serialized(s.serialized());
                require(reopened.solve().status!=SolveStatus::Conflicting&&
                        reopened.constraints==s.constraints&&
                        reopened.external_references==s.external_references,
                    "Segment-on-external-line did not survive save/reopen");
                reopened.external_references.front().cached_points=
                    {{-350,0},{-350,925}};
                require(reopened.solve().status!=SolveStatus::Conflicting&&
                        std::abs(reopened.find_point(first)->x+350)<1e-8&&
                        std::abs(reopened.find_point(second)->x+350)<1e-8,
                    "Segment did not follow its refreshed external line");

                auto fixed=s;fixed.set_point_fixed(first,true);
                fixed.set_point_fixed(second,true);
                const auto fixed_before=fixed.serialized();
                require(!fixed.move_point(second,-450,999)&&
                        fixed.serialized()==fixed_before,
                    "Fully constrained external-line segment escaped on drag");

                auto conflicting=Sketch::create_default();
                const auto horizontal=conflicting.add_segment(0,0,10,0);
                static_cast<void>(conflicting.add_segment_constraint(
                    horizontal,ConstraintKind::Horizontal));
                conflicting.add_external_reference(support);
                const auto conflict_before=conflicting.serialized();
                bool rejected{};
                try {
                    static_cast<void>(conflicting.
                        add_segment_on_external_line_constraint(
                            horizontal,support.id));
                }catch(const std::exception&) {rejected=true;}
                require(rejected&&conflicting.serialized()==conflict_before,
                    "Conflicting segment-on-line changed the Sketch partially");
                auto broken=Sketch::create_default();
                const auto broken_side=broken.add_segment(0,0,0,10);
                support.broken=true;broken.add_external_reference(support);
                const auto broken_before=broken.serialized();rejected=false;
                try {
                    static_cast<void>(broken.
                        add_segment_on_external_line_constraint(
                            broken_side,support.id));
                }catch(const std::exception&) {rejected=true;}
                require(rejected&&broken.serialized()==broken_before,
                    "Broken external line accepted or changed the Sketch");
            }
            for(const bool reverse:{false,true}) {
                auto s=Sketch::create_default();
                const auto ab=s.add_segment(0,3,-8.31,3),bc=s.add_segment(-8.31,3,-8.31,10);
                s.add_external_reference(line);s.add_external_reference(anchor);
                const auto a=s.segments[0].first_point_id,b=s.segments[0].second_point_id,c=s.segments[1].second_point_id;
                static_cast<void>(s.add_point_reference_constraint(a,"anchor"));
                static_cast<void>(s.add_point_pair_constraint(a,b,ConstraintKind::Horizontal));
                static_cast<void>(s.add_point_on_line_constraint(c,"plane-line"));
                static_cast<void>(s.add_point_pair_constraint(c,b,ConstraintKind::Vertical));
                const auto circle=s.add_circle(-14,-3.57,13.63);
                const auto before_circle=s.circles.front();
                static_cast<void>(s.add_segment_pair_constraint(reverse?bc:ab,reverse?ab:bc,ConstraintKind::EqualLength));
                require(std::abs(s.find_point(b)->x+7)<1e-8&&std::abs(s.find_point(c)->x+7)<1e-8&&
                    s.find_point(a)->x==0&&s.find_point(a)->y==3&&s.find_point(c)->y==10,
                    "EqualLength failed on H/V arms with external sliding endpoint");
                require(s.circles.front()==before_circle&&s.external_references==std::vector{line,anchor},
                    "EqualLength changed an unrelated circle or external reference");
                auto loaded=Sketch::from_serialized(s.serialized());
                require(loaded.solve().status!=SolveStatus::Conflicting,"External sliding EqualLength did not reopen");
                loaded.external_references[0].cached_points={{49,12},{51,12}};
                require(loaded.solve().status!=SolveStatus::Conflicting&&std::abs(loaded.find_point(b)->x+9)<1e-8,
                    "EqualLength retained stale coordinates after external line change");
                (void)circle;
            }
            for(const bool reverse:{false,true}) {
                auto s=Sketch::create_default();
                const auto ab=s.add_segment(8,0,8,5),bc=s.add_segment(8,5,0,5);
                const auto a=s.segments[0].first_point_id,c=s.segments[1].second_point_id;
                static_cast<void>(s.add_point_on_line_constraint(a,"sketch_axis:x"));
                static_cast<void>(s.add_point_on_line_constraint(c,"sketch_axis:y"));
                static_cast<void>(s.add_segment_pair_constraint(ab,bc,ConstraintKind::Perpendicular));
                static_cast<void>(s.add_segment_pair_constraint(reverse?bc:ab,reverse?ab:bc,ConstraintKind::EqualLength));
                const auto* p=s.find_point(a);const auto* q=s.find_point(s.segments[0].second_point_id);const auto* r=s.find_point(c);
                require(std::abs(p->y)<1e-8&&std::abs(r->x)<1e-8&&
                    std::abs(std::hypot(q->x-p->x,q->y-p->y)-std::hypot(r->x-q->x,r->y-q->y))<1e-8&&
                    std::abs((q->x-p->x)*(r->x-q->x)+(q->y-p->y)*(r->y-q->y))<1e-7,
                    "EqualLength failed on perpendicular arms sliding along different axes");
            }
            for(const bool reverse:{false,true}) {
                auto s=Sketch::create_default();
                const auto base=s.add_segment(0,3,-8.31,3);
                s.add_external_reference(anchor);
                s.add_external_reference(vertical_line);
                const auto base_first=s.segments.front().first_point_id;
                const auto base_second=s.segments.front().second_point_id;
                static_cast<void>(s.add_point_reference_constraint(
                    base_first,anchor.id));
                static_cast<void>(s.add_segment_constraint(
                    base,ConstraintKind::Horizontal));
                const auto created=s.add_segment(-8.31,3,-20,3,
                    1.0e-6,false,true,true);
                const auto segment=std::ranges::find(
                    s.segments,created,&SketchSegment::id);
                require(segment!=s.segments.end()&&
                        segment->first_point_id==base_second,
                    "Endpoint H/V regression did not reuse the native start point");
                const auto first=segment->first_point_id;
                const auto second=segment->second_point_id;
                static_cast<void>(s.add_point_on_line_constraint(
                    second,vertical_line.id));
                static_cast<void>(s.add_point_pair_constraint(
                    reverse?second:first,reverse?first:second,
                    ConstraintKind::Horizontal));
                require(std::ranges::any_of(s.constraints,[&](const auto& c) {
                            return !c.suppressed&&
                                c.kind==ConstraintKind::Horizontal&&
                                ((c.first_point_id==first&&
                                  c.second_point_id==second)||
                                 (c.first_point_id==second&&
                                  c.second_point_id==first));
                        })&&
                        std::abs(s.find_point(second)->x+20)<1e-8&&
                        std::abs(s.find_point(second)->y-3)<1e-8,
                    "Endpoint on an external vertical line lost its horizontal relation");
            }
            for(const bool reverse:{false,true}) {
                auto s=Sketch::create_default();s.add_external_reference(line);
                const auto circle=s.add_circle(-14,-3.57,13.63);
                static_cast<void>(s.add_tangent_constraint(reverse?circle:line.id,reverse?line.id:circle));
                const auto* centre=s.find_point(s.circles.front().center_point_id);
                require(std::abs(centre->y-(10-13.63))<1e-8&&s.external_references.front()==line,
                    "Circle tangent to infinite external face line failed or moved its reference");
                auto loaded=Sketch::from_serialized(s.serialized());
                require(loaded.solve().status!=SolveStatus::Invalid&&loaded.constraints==s.constraints,
                    "External line Tangent did not persist");
            }
            auto arc=reference("trimmed-arc",ExternalReferenceKind::Edge,
                {{0,3},{.228361402466,1.851949702905},{.87867965644,.87867965644},
                 {1.851949702905,.228361402466},{3,0}});
            zima::kernel::BSplineGeometry exact;
            exact.degree=2;exact.poles={{0,3,0},{0,0,0},{3,0,0}};
            exact.weights={1,std::sqrt(.5),1};exact.knots={0,0,0,1,1,1};arc.exact_spline=exact;
            require(external_reference_circle(arc).has_value()&&!external_reference_line(arc),
                "Short exact circular arc was rejected or classified as a chord");
            {
                auto s=Sketch::create_default();s.add_external_reference(arc);
                const auto contour=s.add_external_profile_geometry(arc.id);
                static_cast<void>(s.add_segment(1,-1,1,4));
                const auto pieces=sketch_trim_topology(s,false);
                const auto selected=nearest_sketch_trim_piece(pieces,{.228361402466,1.851949702905},.01);
                require(selected && selected->geometry_id==contour,"External circular contour cannot be selected for trimming");
                static_cast<void>(apply_sketch_trim(s,{*selected}));
                require(s.external_references.front()==arc,"Trimming a linked arc modified the source reference");
                auto loaded=Sketch::from_serialized(s.serialized());
                const auto retained=zima::sketcher::sketch_curve_geometry(loaded,contour);
                for(unsigned i=0;i<=64;++i) {
                    const auto point=zima::kernel::bspline_value(retained,double(i)/64);
                    require(std::abs(std::hypot(point.x-3,point.y-3)-3)<1e-10,
                        "Trimmed external arc lost its exact circular shape after reopening");
                }
            }
            {
                auto source=Sketch::create_default();source.resolved_origin={10,20,30};
                source.resolved_x_axis={0,1,0};source.resolved_y_axis={0,0,1};source.resolved_normal={1,0,0};
                const auto id=source.add_arc(3,3,0,3,3,0);
                const auto mesh=source.viewer_mesh();
                const auto edge=std::ranges::find_if(mesh.edges,[&](const auto& e){return e.reference.semantic_key=="arc:"+id;});
                require(edge!=mesh.edges.end() && edge->exact_spline.has_value(),"Native arc viewer packet lacks exact geometry");
                auto projected=arc;projected.cached_points.clear();projected.exact_spline=edge->exact_spline;
                for(const auto& p:edge->points)projected.cached_points.push_back(source.local_point(p));
                for(auto& p:projected.exact_spline->poles) {
                    const auto local=source.local_point(p);p={local[0],local[1],0};
                }
                auto local=Sketch::create_default();local.add_external_reference(projected);
                const auto contour=local.add_external_profile_geometry(projected.id);
                const auto exact=sketch_curve_geometry(local,contour);
                for(unsigned i=0;i<=64;++i) {
                    const auto p=zima::kernel::bspline_value(exact,double(i)/64);
                    require(std::abs(std::hypot(p.x-3,p.y-3)-3)<1e-10,
                        "Rotated-plane exact arc projection changed its shape");
                }
            }
            for(const double source_radius:{13.63,20.425365935154556})for(const bool reverse:{false,true}) {
                auto shifted=arc;
                for(auto& point:shifted.cached_points)point[1]-=10;
                for(auto& point:shifted.exact_spline->poles)point.y-=10;
                auto s=Sketch::create_default();s.add_external_reference(shifted);
                const auto circle=s.add_circle(-14,-10.6,source_radius);
                static_cast<void>(s.add_tangent_constraint("sketch_axis:x",circle));
                static_cast<void>(s.add_tangent_constraint(reverse?circle:arc.id,reverse?arc.id:circle));
                const auto* centre=s.find_point(s.circles.front().center_point_id);
                require(std::abs(centre->y+source_radius)<1e-8 &&
                    std::abs(std::hypot(centre->x-3,centre->y+7)-(source_radius+3))<1e-8,
                    "Circle could not remain simultaneously tangent to axis and external arc");
                std::set<std::string> contacts;
                for(const auto& constraint:s.constraints)if(constraint.kind==ConstraintKind::Tangent) {
                    require(!constraint.first_point_id.empty() && s.find_point(constraint.first_point_id),
                        "External/axis circle tangency has no persisted contact point");
                    contacts.insert(constraint.first_point_id);
                    const auto* point=s.find_point(constraint.first_point_id);
                    require(std::abs(std::hypot(point->x-centre->x,point->y-centre->y)-source_radius)<1e-8,
                        "Tangent contact point is not on its circle");
                }
                require(contacts.size()==2,"Double tangent circle did not retain two distinct contact points");
                for(const auto& point_id:std::vector<std::string>{s.circles.front().center_point_id,
                        *contacts.begin(),*contacts.rbegin()}) {
                    auto dragged=s;
                    const auto* before=dragged.find_point(point_id);
                    const auto before_x=before->x,before_y=before->y;
                    require(dragged.move_point(point_id,before_x-1,before_y-.25),
                        "A free double tangent circle point cannot be dragged");
                    const auto* moved=dragged.find_point(point_id);
                    require(std::hypot(moved->x-before_x,moved->y-before_y)>1e-5,
                        "Double tangent point drag reported success without movement");
                    const auto* center=dragged.find_point(dragged.circles.front().center_point_id);
                    const double r=dragged.circles.front().radius;
                    require(std::abs(center->y+r)<1e-8 && std::abs(std::hypot(center->x-3,center->y+7)-r-3)<1e-8 &&
                        dragged.external_references==s.external_references,"Dragging broke a tangent or moved the external source");
                }
                auto loaded=Sketch::from_serialized(s.serialized());
                require(loaded.solve().status==SolveStatus::UnderConstrained,"Double tangent contact points did not survive reopening");
                for(const auto kind:{DimensionKind::DistanceX,DimensionKind::DistanceY,DimensionKind::Distance}) {
                    auto positioned=loaded;
                    auto coordinate=positioned.create_point_dimension(positioned.circles.front().center_point_id,"sketch_origin",kind);
                    coordinate.value+=1;
                    try {positioned.apply_dimension(coordinate);} catch(const std::exception& error) {throw std::runtime_error("Double tangent coordinate kind "+std::to_string(int(kind))+": "+error.what());}
                    const auto* center=positioned.find_point(positioned.circles.front().center_point_id);
                    const double measured=kind==DimensionKind::DistanceX?std::abs(center->x):
                        kind==DimensionKind::DistanceY?std::abs(center->y):std::hypot(center->x,center->y);
                    require(std::abs(measured-coordinate.value)<1e-8,
                        "A positional dimension cannot drive the double tangent circle");
                }
                auto driven=loaded;
                auto radius=driven.create_circle_radius_dimension(circle);radius.value=15;
                try {driven.apply_dimension(radius);} catch(const std::exception& e){throw std::runtime_error(std::string("Double tangent radius: ")+e.what());}
                const auto* moved=driven.find_point(driven.circles.front().center_point_id);
                require(std::abs(moved->y+15)<1e-8 && std::abs(std::hypot(moved->x-3,moved->y+7)-18)<1e-8,
                    "Radius dimension did not retain both external/axis tangencies");
                for(const auto& contact:contacts) {
                    const auto* point=driven.find_point(contact);
                    require(std::abs(std::hypot(point->x-moved->x,point->y-moved->y)-15)<1e-8,
                        "Radius edit left a tangent contact at its old position");
                }
                for(const bool diameter:{false,true}) {
                    auto sized=loaded;
                    auto size=sized.create_circle_radius_dimension(circle);
                    if(diameter)size.kind=DimensionKind::Diameter;
                    for(const double r:{15.,17.,14.}) {
                        size.value=diameter?2*r:r;sized.apply_dimension(size);
                        require(std::abs(sized.circles.front().radius-r)<1e-8,
                            "Successive radius/diameter edits failed");
                    }
                    size.locked=true;sized.apply_dimension(size);
                    const auto unchanged=sized.serialized();
                    const auto* p=sized.find_point(sized.circles.front().center_point_id);
                    require(!sized.move_point(p->id,p->x-1,p->y-.25) && sized.serialized()==unchanged,
                        "Locked fully constrained tangent circle moved");
                    auto duplicate=sized.create_circle_radius_dimension(circle);bool rejected=false;
                    try {sized.apply_dimension(duplicate);}catch(const std::invalid_argument&){rejected=true;}
                    require(rejected && sized.serialized()==unchanged,
                        "Redundant radius driver was not rejected transactionally");
                }
                {
                    auto referenced=loaded;auto reference=referenced.create_circle_radius_dimension(circle);
                    reference.driving=false;referenced.apply_dimension(reference);
                    const auto* p=referenced.find_point(referenced.circles.front().center_point_id);
                    require(referenced.move_point(p->id,p->x-1,p->y-.25) &&
                        std::abs(referenced.dimensions.front().value-referenced.circles.front().radius)<1e-8,
                        "Reference radius did not follow tangent-circle drag");
                }
                {
                    auto impossible=loaded;const auto unchanged=impossible.serialized();
                    auto radius=impossible.create_circle_radius_dimension(circle);radius.value=1;
                    bool rejected=false;
                    try {impossible.apply_dimension(radius);}catch(const std::exception&){rejected=true;}
                    require(rejected && impossible.serialized()==unchanged,
                        "Impossible radius outside the external arc domain changed the Sketch");
                }
                const auto topology=sketch_trim_topology(loaded,false);
                const auto removed=nearest_sketch_trim_piece(topology,{centre->x-source_radius,centre->y},.01);
                require(removed && removed->geometry_id==circle,"Tangent contact points did not divide the circle for trimming");
                static_cast<void>(apply_sketch_trim(loaded,{*removed}));
                require(loaded.circles.empty() && loaded.arcs.size()==1,
                    "Trimming between tangent contacts did not produce one native arc");
                require(std::ranges::count_if(loaded.constraints,[](const auto& c){return c.kind==ConstraintKind::Tangent;})==2,
                    "Trimming removed a surviving tangent contact");
                require(Sketch::from_serialized(loaded.serialized()).solve().status==SolveStatus::UnderConstrained,
                    "Trimmed double tangent arc did not reopen and solve");
                for(const auto& point_id:{loaded.arcs.front().center_point_id,loaded.arcs.front().start_point_id,loaded.arcs.front().end_point_id}) {
                    auto dragged=loaded;const auto* before=dragged.find_point(point_id);
                    const double px=before->x,py=before->y;
                    require(dragged.move_point(point_id,px-1,py-.25),"Trimmed double tangent arc point cannot be dragged");
                    const auto* point=dragged.find_point(point_id);const auto* center=dragged.find_point(dragged.arcs.front().center_point_id);
                    const double r=dragged.arcs.front().radius;
                    require(std::hypot(point->x-px,point->y-py)>1e-5 && std::abs(center->y+r)<1e-8 &&
                        std::abs(std::hypot(center->x-3,center->y+7)-r-3)<1e-8,
                        "Trimmed arc drag was ineffective or lost a tangent");
                }
                auto radius_arc=loaded;auto edit=radius_arc.create_arc_radius_dimension(radius_arc.arcs.front().id);edit.value=16;
                try {radius_arc.apply_dimension(edit);} catch(const std::exception& e){throw std::runtime_error(std::string("Double tangent arc radius: ")+e.what());}
                require(std::abs(radius_arc.arcs.front().radius-16)<1e-8,"Radius dimension cannot drive trimmed tangent arc");
                auto angled=loaded;const auto& a=angled.arcs.front();
                auto angle=angled.create_three_point_angle_dimension(a.start_point_id,a.center_point_id,a.end_point_id);
                angle.value+=1;angled.apply_dimension(angle);
                require(std::abs(angled.dimensions.front().value-angle.value)<1e-8 &&
                    std::abs(angled.arcs.front().radius-loaded.arcs.front().radius)>1e-5,
                    "Angular dimension did not drive the trimmed double tangent arc");

            }
            for(const double rotation:{0.,std::numbers::pi/2,37*std::numbers::pi/180})for(const double mirror:{-1.,1.}) {
                const auto transform=[&](double x,double y) {
                    y*=mirror;return std::array{x*std::cos(rotation)-y*std::sin(rotation),
                        x*std::sin(rotation)+y*std::cos(rotation)};
                };
                auto support=arc;
                for(auto& p:support.cached_points)p=transform(p[0],p[1]-10);
                for(auto& p:support.exact_spline->poles) {
                    const auto q=transform(p.x,p.y-10);p.x=q[0];p.y=q[1];
                }
                auto baseline=reference("rotated-line",ExternalReferenceKind::Edge,{transform(-50,0),transform(50,0)});
                baseline.infinite=true;
                auto s=Sketch::create_default();s.add_external_reference(support);s.add_external_reference(baseline);
                const auto initial=transform(-14,-10.6);const auto circle=s.add_circle(initial[0],initial[1],13.63);
                try {
                    static_cast<void>(s.add_tangent_constraint(baseline.id,circle));
                    static_cast<void>(s.add_tangent_constraint(support.id,circle));
                }catch(const std::exception& e){throw std::runtime_error("Rotated tangent "+std::to_string(rotation)+" mirror "+std::to_string(mirror)+": "+e.what());}
                auto dimension=s.create_circle_radius_dimension(circle);dimension.value=16;s.apply_dimension(dimension);
                const auto* center=s.find_point(s.circles.front().center_point_id);const auto refcenter=transform(3,-7);
                const auto expected=transform(0,-16);const auto unit=transform(1,0);
                require(std::abs((center->x-expected[0])*(-unit[1])+(center->y-expected[1])*unit[0])<1e-8 &&
                    std::abs(std::hypot(center->x-refcenter[0],center->y-refcenter[1])-19)<1e-8,
                    "Rotated or mirrored double tangent lost its selected side");
                const auto delta=transform(-1,-.25);const auto id=center->id;
                require(s.move_point(id,center->x+delta[0],center->y+delta[1]),
                    "Rotated or mirrored double tangent cannot be dragged with an unlocked driver");
                require(s.external_references[0]==support && s.external_references[1]==baseline,
                    "Rotated tangent manipulation changed source identity or geometry");
                require(Sketch::from_serialized(s.serialized()).solve().status!=SolveStatus::Conflicting,
                    "Rotated double tangent did not reopen");
            }
            for(const bool reverse:{false,true}) {
                auto s=Sketch::create_default();s.add_external_reference(arc);
                const auto circle=s.add_circle(-14,-3.57,13.63);
                static_cast<void>(s.add_tangent_constraint(reverse?circle:arc.id,reverse?arc.id:circle));
                const auto* centre=s.find_point(s.circles.front().center_point_id);
                require(std::abs(std::hypot(centre->x-3,centre->y-3)-16.63)<1e-8&&s.external_references.front()==arc,
                    "Circle tangent to external trimmed arc failed");
            }
            for(const bool arc_contact:{false,true})for(const bool reverse:{false,true}) {
                auto s=Sketch::create_default();s.add_external_reference(line);s.add_external_reference(arc);
                const auto circle=s.add_circle(-14.113200233087127,-3.5749458189590086,13.633686118333486);
                const auto rim=s.add_point(-12.848983801629856,10,1e-9);
                static_cast<void>(s.add_point_on_circle_constraint(rim,circle));
                static_cast<void>(s.add_point_on_line_constraint(rim,line.id));
                const auto ref=arc_contact?arc.id:line.id;
                static_cast<void>(s.add_tangent_constraint(reverse?circle:ref,reverse?ref:circle));
                const auto* p=s.find_point(rim);const auto* c=s.find_point(s.circles.front().center_point_id);
                require(std::abs(p->y-10)<1e-8&&std::abs(std::hypot(p->x-c->x,p->y-c->y)-s.circles.front().radius)<1e-8&&
                    s.solve().status!=SolveStatus::Conflicting&&s.external_references==std::vector{line,arc},
                    "External Tangent failed with a rim C point on an external line");
            }
            {
                auto s=Sketch::create_default();s.add_external_reference(arc);
                const auto circle=s.add_circle(14,3,2);
                const auto before=s.serialized();bool rejected=false;
                try { static_cast<void>(s.add_tangent_constraint(arc.id,circle)); }
                catch(const std::invalid_argument&) { rejected=true; }
                require(rejected&&s.serialized()==before,"External Tangent ignored the retained arc domain or changed a rejected transaction");
            }
            auto s=Sketch::create_default();s.add_external_reference(line);
            const auto segment=s.add_segment(-8,3,-7,10);
            static_cast<void>(s.add_segment_pair_constraint(line.id,segment,ConstraintKind::Perpendicular));
            require(std::abs(s.points[0].x-s.points[1].x)<1e-8&&s.external_references.front()==line,
                "Perpendicular did not accept the external face intersection line");
        }
        {
            using namespace zima::sketcher;
            for(const auto direction:{std::array{40.,0.},std::array{0.,40.},std::array{32.,24.},std::array{-32.,24.}}) {
                auto s=Sketch::create_default();const auto ids=s.add_slot(10,20,10+direction[0],20+direction[1],5);
                require(ids.size()==4&&s.arcs.size()==2&&s.segments.size()==2,"Slot did not create two arcs and two segments");
                require(s.points.size()==6,"Slot endpoints were not shared");
                const auto verify=[&](Sketch& value) {
                    const auto solved=value.solve();require(solved.status!=SolveStatus::Invalid&&solved.status!=SolveStatus::Conflicting&&solved.maximum_residual<1e-8,"Slot constraints do not solve");
                    require(std::abs(value.arcs[0].radius-value.arcs[1].radius)<1e-7,"Slot lost equal radii");
                    for(const auto& line:value.segments)for(const auto& arc:value.arcs) {
                        const auto id=line.first_point_id==arc.start_point_id||line.first_point_id==arc.end_point_id?line.first_point_id:line.second_point_id;
                        const auto* p=value.find_point(id);const auto* c=value.find_point(arc.center_point_id);
                        const auto* a=value.find_point(line.first_point_id);const auto* b=value.find_point(line.second_point_id);
                        require(std::abs((p->x-c->x)*(b->x-a->x)+(p->y-c->y)*(b->y-a->y))<1e-6,"Slot lost a tangent contact");
                    }
                };
                verify(s);auto reopened=Sketch::from_serialized(s.serialized());verify(reopened);
                const auto radial=s.create_arc_radius_dimension(ids[0]);s.apply_dimension(radial);
                require(s.set_dimension_value(radial.id,8),"Slot radius dimension cannot be edited");verify(s);
                const auto center_id=s.arcs[0].center_point_id;
                const auto center=*s.find_point(center_id);
                require(s.move_point(center_id,center.x+3,center.y+4),"Slot centre cannot be dragged");verify(s);
                const auto before=s.serialized();bool rejected=false;try{static_cast<void>(s.add_slot(0,0,0,0,5));}catch(const std::invalid_argument&){rejected=true;}
                require(rejected&&s.serialized()==before,"Invalid slot changed its Sketch");
            }
        }
        {
            using namespace zima::sketcher;
            run_slot_direction_studies();
            std::ifstream file(std::filesystem::path(__FILE__).parent_path()/"fixtures/sketch/dimensioned-offset-tangent-chain.json");
            require(file.good(),"Shared-centre tangent chain fixture missing");
            const auto base=Sketch::from_serialized(std::string(std::istreambuf_iterator<char>(file),{}));
            const auto verify=[&](Sketch& s) {
                const auto result=s.solve();
                require(result.status!=SolveStatus::Conflicting&&result.status!=SolveStatus::Invalid&&result.maximum_residual<1e-8,
                    "Shared-centre tangent chain did not converge");
                require(s.constraints==base.constraints,"Shared-centre solve changed constraint definitions");
                for(const auto& a:s.arcs) {
                    const auto* c=s.find_point(a.center_point_id);
                    for(const auto& id:{a.start_point_id,a.end_point_id}) {
                        const auto* p=s.find_point(id);
                        require(std::abs(std::hypot(p->x-c->x,p->y-c->y)-a.radius)<1e-7,"Shared-centre solve broke arc endpoints");
                    }
                }
                auto reopened=Sketch::from_serialized(s.serialized());
                require(reopened.solve().maximum_residual<1e-8,"Shared-centre solve failed after reopening");
            };
            for(const auto& dimension:base.dimensions)for(double delta:{-5.0,5.0}) {
                auto s=base;auto d=dimension;d.value+=delta;s.apply_dimension(d);verify(s);
                for(const auto& before:base.dimensions)if(before.id!=d.id) {
                    const auto after=std::ranges::find(s.dimensions,before.id,&SketchDimension::id);
                    require(after->value==before.value,"Shared-centre dimension edit changed another driver");
                }
                require(s.set_dimension_value(d.id,dimension.value),"Shared-centre dimension cannot be restored");verify(s);
            }
            for(std::size_t i=1;i<base.points.size();++i)for(const auto delta:{std::array{5.0,0.0},std::array{0.0,5.0},std::array{-5.0,-3.0}}) {
                const auto& p=base.points[i];auto s=base;
                const bool axis_blocked=(i==1&&delta[0]==0)||(i==8&&delta[1]==0);
                const auto before=s.serialized();const bool moved=s.move_point(p.id,p.x+delta[0],p.y+delta[1]);
                if(axis_blocked){require(!moved&&s.serialized()==before,"Axis blocked drag changed the Sketch");continue;}
                require(moved,"Feasible shared-centre drag rejected");
                const auto* after=s.find_point(p.id);
                require(std::abs(after->x-(i==8?0:p.x+delta[0]))<1e-7&&std::abs(after->y-(i==1?0:p.y+delta[1]))<1e-7,
                    "Shared-centre drag lost its cursor anchor");
                verify(s);
            }
            auto blocked=base;for(auto& p:blocked.points)p.fixed=true;
            const auto before=blocked.serialized();
            require(!blocked.set_dimension_value(base.dimensions[1].id,45)&&blocked.serialized()==before,
                "Failed fixed shared-centre dimension edit changed the Sketch");
        }
        {
            using namespace zima::sketcher;
            std::ifstream file(std::filesystem::path(__FILE__).parent_path()/"fixtures/sketch/connected-direction-pairs-lower.json");
            require(file.good(),"Lower tangent-arm fixture missing");
            const auto base=Sketch::from_serialized(std::string(std::istreambuf_iterator<char>(file),{}));
            for(bool reverse:{false,true})for(const auto reference:{base.segments[0].id,std::string("sketch_axis:x")}){
                if(reverse&&reference=="sketch_axis:x")continue;
                auto s=base;const auto arm=s.segments[4].id;
                try{static_cast<void>(s.add_segment_pair_constraint(reverse?arm:reference,reverse?reference:arm,ConstraintKind::Parallel));}
                catch(const std::exception& e){throw std::runtime_error("Lower arm parallel ("+reference+", reverse="+std::to_string(reverse)+"): "+e.what());}
                require(s.solve().maximum_residual<1e-8,"Lower arm parallel constraint failed");
                const auto* a=s.find_point(s.segments[4].first_point_id);const auto* b=s.find_point(s.segments[4].second_point_id);
                require(std::abs(a->y-b->y)<1e-7,"Lower arm is not horizontal");
                auto reopened=Sketch::from_serialized(s.serialized());require(reopened.solve().maximum_residual<1e-8,"Lower arm failed reopen");
            }
            for(bool reverse:{false,true}){
                auto s=base;const auto a=s.segments[5].id,b=s.segments[2].id;
                try{static_cast<void>(s.add_segment_pair_constraint(reverse?b:a,reverse?a:b,ConstraintKind::EqualLength));}
                catch(const std::exception& e){throw std::runtime_error("Connector equal length (reverse="+std::to_string(reverse)+"): "+e.what());}
                require(s.solve().maximum_residual<1e-8,"Connector equal length failed");
                const auto length=[&](const auto& line){const auto* a=s.find_point(line.first_point_id);const auto* b=s.find_point(line.second_point_id);return std::hypot(b->x-a->x,b->y-a->y);};
                require(std::abs(length(s.segments[5])-length(s.segments[2]))<1e-7,"Connector lengths differ geometrically");
                for(std::size_t i=0;i<base.dimensions.size();++i)require(s.dimensions[i].value==base.dimensions[i].value,"Equal length changed a driving dimension");
                for(const auto& id:{base.segments[0].first_point_id,base.arcs[0].center_point_id,base.segments[2].first_point_id,base.segments[2].second_point_id}){
                    const auto* before=base.find_point(id);const auto* after=s.find_point(id);
                    require(std::hypot(after->x-before->x,after->y-before->y)<1e-7,"Equal length moved supported geometry");
                }
                auto reopened=Sketch::from_serialized(s.serialized());require(reopened.solve().maximum_residual<1e-8,"Connector equal length failed reopen");
            }
        }
        {
            using namespace zima::sketcher;
            const auto path=std::filesystem::path(__FILE__).parent_path()/"fixtures/sketch/connected-direction-pairs.json";
            std::ifstream file(path);require(file.good(),"Connected direction-pair fixture missing");
            const auto base=Sketch::from_serialized(std::string(std::istreambuf_iterator<char>(file),{}));
            const auto verify=[&](Sketch& s) {
                const auto solved=s.solve();
                require(solved.status!=SolveStatus::Invalid&&solved.status!=SolveStatus::Conflicting&&solved.maximum_residual<1e-8,
                    "Connected direction-pair sketch failed to solve");
                for(std::size_t i=0;i<base.dimensions.size();++i)
                    require(s.dimensions[i].value==base.dimensions[i].value,"Direction relation changed a driving dimension");
                const auto* before=base.find_point(base.arcs.front().center_point_id);
                const auto* center=s.find_point(s.arcs.front().center_point_id);
                require(s.arcs[0].center_point_id==s.arcs[1].center_point_id&&
                    std::hypot(center->x-before->x,center->y-before->y)<1e-7,
                    "Direction relation moved or separated the shared arc centre");
                for(const auto& c:s.constraints)if(c.kind==ConstraintKind::Parallel||c.kind==ConstraintKind::Perpendicular) {
                    const auto a=std::ranges::find(s.segments,c.geometry_id,&SketchSegment::id);
                    const auto b=std::ranges::find(s.segments,c.second_geometry_id,&SketchSegment::id);
                    const auto *p=s.find_point(a->first_point_id),*q=s.find_point(a->second_point_id);
                    const auto *r=s.find_point(b->first_point_id),*t=s.find_point(b->second_point_id);
                    const double ax=q->x-p->x,ay=q->y-p->y,bx=t->x-r->x,by=t->y-r->y;
                    require(std::abs(c.kind==ConstraintKind::Parallel?ax*by-ay*bx:ax*bx+ay*by)/
                        (std::hypot(ax,ay)*std::hypot(bx,by))<1e-8,"Direction relation has an incorrect geometric angle");
                }
            };
            for(const bool reverse:{false,true})for(const auto kind:{ConstraintKind::Perpendicular,ConstraintKind::Parallel}) {
                auto s=base;const auto a=s.segments[1].id;
                const auto b=s.segments[kind==ConstraintKind::Perpendicular?2:3].id;
                const auto dof=s.solve().remaining_degrees_of_freedom;
                static_cast<void>(s.add_segment_pair_constraint(reverse?b:a,reverse?a:b,kind));
                verify(s);require(s.solve().remaining_degrees_of_freedom<dof,"Direction relation did not reduce DOF");
                auto reopened=Sketch::from_serialized(s.serialized());verify(reopened);
            }
            for(const bool reverse:{false,true})for(const bool parallel_first:{false,true}) {
                auto s=base;
                for(const auto kind:parallel_first?std::array{ConstraintKind::Parallel,ConstraintKind::Perpendicular}:
                    std::array{ConstraintKind::Perpendicular,ConstraintKind::Parallel}) {
                    const auto a=s.segments[1].id,b=s.segments[kind==ConstraintKind::Perpendicular?2:3].id;
                    static_cast<void>(s.add_segment_pair_constraint(reverse?b:a,reverse?a:b,kind));
                    verify(s);
                }
            }
        }
        {
            using namespace zima::sketcher;
            const auto path=std::filesystem::path(__FILE__).parent_path()/"fixtures/sketch/dimensioned-tangent-chain.json";
            std::ifstream file(path);require(file.good(),"Tangent chain fixture missing");
            const auto base=Sketch::from_serialized(std::string(std::istreambuf_iterator<char>(file),{}));
            for(const double delta:{-5.0,5.0}) for(std::size_t i=0;i<base.dimensions.size();++i) {
                auto edited=base;
                auto d=edited.dimensions[i];d.value+=delta;
                edited.apply_dimension(d);
                const auto solved=edited.solve();
                require(solved.status!=SolveStatus::Invalid&&solved.status!=SolveStatus::Conflicting&&solved.maximum_residual<1e-8,
                    "Tangent chain dimension edit does not satisfy its constraints");
                require(std::abs(edited.dimensions[i].value-d.value)<1e-8,"Tangent chain lost its edited value");
                for(std::size_t j=0;j<base.dimensions.size();++j) if(j!=i)
                    require(edited.dimensions[j].value==base.dimensions[j].value,
                        "Tangent chain edit changed another driving dimension");
                require(edited.constraints==base.constraints,"Tangent chain edit changed its constraints");
                const auto& arc=edited.arcs.front();const auto* center=edited.find_point(arc.center_point_id);
                for(const auto& line:edited.segments) {
                    const auto* contact=edited.find_point(line.first_point_id==arc.start_point_id||line.first_point_id==arc.end_point_id
                        ?line.first_point_id:line.second_point_id);
                    const auto* other=edited.find_point(contact->id==line.first_point_id?line.second_point_id:line.first_point_id);
                    const double rx=contact->x-center->x,ry=contact->y-center->y;
                    const double dx=other->x-contact->x,dy=other->y-contact->y;
                    require(std::abs(std::hypot(rx,ry)-arc.radius)<1e-7&&
                        std::abs((rx*dx+ry*dy)/std::hypot(dx,dy))<1e-7,
                        "Tangent chain edit broke a circular contact");
                }
                auto reopened=Sketch::from_serialized(edited.serialized());
                require(reopened.solve().maximum_residual<1e-8,"Tangent chain edit did not survive serialization");
                require(reopened.set_dimension_value(d.id,base.dimensions[i].value),"Tangent chain cannot restore its dimension");
                auto blocked=base;
                for(auto& p:blocked.points)p.fixed=true;
                const auto before=blocked.serialized();
                require(!blocked.set_dimension_value(d.id,d.value)&&blocked.serialized()==before,
                    "Conflicting tangent chain edit changed a fixed sketch");
            }
        }
        {
            // Current 01.prtz after editing its height/width to 80/60. Adding
            // the second vertical tangent must use the free left contact.
            using namespace zima::sketcher;
            const auto path=std::filesystem::path(__FILE__).parent_path()/"fixtures/sketch/dimensioned-arc-second-tangent.json";
            std::ifstream file(path);require(file.good(),"Second tangent fixture missing");
            const auto base=Sketch::from_serialized(std::string(std::istreambuf_iterator<char>(file),{}));
            for(const bool reversed:{false,true}) {
                auto value=base;const auto arc=value.arcs.front().id;const auto line=value.segments[1].id;
                const auto before_dof=value.solve().remaining_degrees_of_freedom;
                const auto added=value.add_tangent_constraint(reversed?line:arc,reversed?arc:line);
                require(value.solve().remaining_degrees_of_freedom<before_dof,"Independent second tangent did not reduce DOF");
                const auto verify=[&](Sketch& s) {
                    const auto result=s.solve();
                    require(result.status!=SolveStatus::Conflicting&&result.status!=SolveStatus::Invalid&&result.maximum_residual<1e-8,
                        "Second parallel endpoint tangent failed to solve");
                    const auto& a=s.arcs.front();const auto* c=s.find_point(a.center_point_id);
                    const auto* p=s.find_point(a.start_point_id);const auto* q=s.find_point(a.end_point_id);
                    require(std::abs(p->y-q->y)<1e-7&&std::abs(c->y-q->y)<1e-7&&
                        std::abs(c->x-(p->x+q->x)/2)<1e-7&&std::abs(a.radius-std::abs(q->x-p->x)/2)<1e-7,
                        "Second tangent did not form the dimensioned semicircle");
                    for(const auto& d:s.dimensions) {
                        const auto* first=s.find_point(d.first_point_id);const auto* second=s.find_point(d.second_point_id);
                        require(std::abs(std::hypot(second->x-first->x,second->y-first->y)-d.value)<1e-7,
                            "Second tangent changed a driving dimension");
                    }
                };
                verify(value);require(value.constraints.size()==base.constraints.size()+1,"Second tangent lost an existing relation");
                const auto mesh=value.viewer_mesh();
                require(std::ranges::any_of(mesh.constraint_markers,[&](const auto& marker){return marker.label=="T"&&
                    marker.reference.semantic_key=="constraint:"+added;}),"Second tangent has no visible T marker");
                auto reopened=Sketch::from_serialized(value.serialized());verify(reopened);
                require(reopened.set_dimension_value(reopened.dimensions[0].id,100),"Two-tangent height edit failed");verify(reopened);
                require(reopened.set_dimension_value(reopened.dimensions[1].id,40),"Two-tangent width edit failed");verify(reopened);
            }
            auto fixed=base;fixed.find_point(fixed.arcs.front().start_point_id)->fixed=true;
            const auto before=fixed.serialized();bool rejected=false;
            try {static_cast<void>(fixed.add_tangent_constraint(fixed.arcs.front().id,fixed.segments[1].id));}
            catch(const std::runtime_error&){rejected=true;}
            require(rejected&&fixed.serialized()==before,"Second tangent bypassed a fixed contact or mutated rejected input");
            auto radius_driven=base;
            radius_driven.apply_dimension(radius_driven.create_arc_radius_dimension(radius_driven.arcs.front().id));
            const auto radius_before=radius_driven.serialized();rejected=false;
            try {static_cast<void>(radius_driven.add_tangent_constraint(radius_driven.arcs.front().id,radius_driven.segments[1].id));}
            catch(const std::runtime_error&){rejected=true;}
            require(rejected&&radius_driven.serialized()==radius_before,"Second tangent bypassed a driving radius");
            auto rotated=base;
            for(auto& p:rotated.points){const double x=p.x;p.x=-p.y;p.y=x;}
            rotated.arcs.front().start_angle+=std::numbers::pi/2;rotated.arcs.front().end_angle+=std::numbers::pi/2;
            for(auto& c:rotated.constraints) {
                if(c.geometry_id=="sketch_axis:x")c.geometry_id="sketch_axis:y";
                else if(c.geometry_id=="sketch_axis:y")c.geometry_id="sketch_axis:x";
                if(c.kind==ConstraintKind::Vertical)c.kind=ConstraintKind::Horizontal;
            }
            static_cast<void>(rotated.add_tangent_constraint(rotated.arcs.front().id,rotated.segments[1].id));
            require(rotated.set_dimension_value(rotated.dimensions[0].id,100)&&
                rotated.set_dimension_value(rotated.dimensions[1].id,40),"Two-tangent correction depends on axis orientation");
            const auto& a=rotated.arcs.front();const auto* p=rotated.find_point(a.start_point_id);
            const auto* q=rotated.find_point(a.end_point_id);const auto* center=rotated.find_point(a.center_point_id);
            require(std::abs(p->x-q->x)<1e-7&&std::abs(center->x-q->x)<1e-7&&std::abs(a.radius-20)<1e-7,
                "Rotated second tangent lost its semicircle geometry");
        }
        {
            // Exact native geometry from the GUI line/arc/line gesture. The
            // Arc end is already H-linked to the selected destination point.
            // A second tangent must adapt its free centre, not rotate that arm.
            using namespace zima::sketcher;
            const auto path=std::filesystem::path(__FILE__).parent_path()/"fixtures/sketch/polyline-tangent-point.json";
            std::ifstream file(path);require(file.good(),"Snapped tangent fixture missing");
            auto value=Sketch::from_serialized(std::string(std::istreambuf_iterator<char>(file),{}));
            const auto arc_id=value.arcs.front().id;const auto contact_id=value.arcs.front().end_point_id;
            const auto* contact=value.find_point(contact_id);
            const auto line=value.add_segment(contact->x,contact->y,100,-60);
            const auto tangent=value.add_tangent_constraint(arc_id,line,contact_id);
            const auto solved=value.solve();
            require(solved.status!=SolveStatus::Conflicting&&solved.status!=SolveStatus::Invalid&&solved.maximum_residual<1e-8,
                "Snapped polyline tangent cycles instead of solving");
            require(value.arcs.front().end_point_id==contact_id&&value.segments.back().first_point_id==contact_id,
                "Tangent correction lost shared endpoint identity");
            const auto* end=value.find_point(value.segments.back().second_point_id);
            require(std::hypot(end->x-100,end->y+60)<1e-7&&std::abs(value.find_point(contact_id)->y-end->y)<1e-7,
                "Tangent correction moved the snapped destination or broke H");
            const auto mesh=value.viewer_mesh();
            require(std::ranges::any_of(mesh.constraint_markers,[&](const auto& marker){return marker.label=="T"&&
                marker.reference.semantic_key=="constraint:"+tangent;}),"Native polyline tangent has no T marker");
            auto reopened=Sketch::from_serialized(value.serialized());const auto result=reopened.solve();
            require(result.status!=SolveStatus::Conflicting&&result.status!=SolveStatus::Invalid,
                "Snapped tangent failed serialization");
        }
        {
            // Reduced current 01.prtz: an axis-supported tangent arc closes
            // three straight sides. Its centre and radius are not dimensioned.
            using namespace zima::sketcher;
            auto base=Sketch::create_default();
            for(const auto xy:std::vector<std::array<double,2>>{{0,0},{0,-70.76268768310695},
                {33.672466278092784,-70.76268768310695},{67.3449325561847,-70.76268005371242},{67.3449325561847,0}})
                base.points.push_back(Sketch::create_point(xy[0],xy[1]));
            for(const auto ij:std::vector<std::array<int,2>>{{0,1},{3,4},{4,0}})
                base.segments.push_back(Sketch::create_segment(base.points[ij[0]].id,base.points[ij[1]].id));
            const auto arc=base.add_arc(base.points[2].x,base.points[2].y,base.points[1].x,base.points[1].y,
                base.points[3].x,base.points[3].y);
            static_cast<void>(base.add_point_on_line_constraint(base.points[0].id,"sketch_axis:x"));
            static_cast<void>(base.add_point_on_line_constraint(base.points[0].id,"sketch_axis:y"));
            static_cast<void>(base.add_point_on_line_constraint(base.points[1].id,"sketch_axis:y"));
            static_cast<void>(base.add_tangent_constraint(base.segments[0].id,arc,base.points[1].id));
            static_cast<void>(base.add_point_on_line_constraint(base.points[4].id,"sketch_axis:x"));
            static_cast<void>(base.add_segment_constraint(base.segments[1].id,ConstraintKind::Vertical));
            base.apply_dimension(base.create_segment_dimension(base.segments[1].id));
            base.apply_dimension(base.create_segment_dimension(base.segments[2].id));
            const auto verify=[&](Sketch& value) {
                const auto solved=value.solve();
                require(solved.status!=SolveStatus::Conflicting&&solved.status!=SolveStatus::Invalid&&solved.maximum_residual<1e-7,
                    "Tangent arc profile failed after dimension edit");
                const auto& a=value.arcs.front();const auto* c=value.find_point(a.center_point_id);
                const auto* s=value.find_point(a.start_point_id);const auto* e=value.find_point(a.end_point_id);
                require(std::abs(std::hypot(s->x-c->x,s->y-c->y)-a.radius)<1e-7&&
                    std::abs(std::hypot(e->x-c->x,e->y-c->y)-a.radius)<1e-7,
                    "Dimension edit broke native arc endpoints");
                require(std::abs(s->x)<1e-7&&std::abs(s->y-c->y)<1e-7&&c->x>s->x&&
                    a.end_angle-a.start_angle>0&&a.end_angle-a.start_angle<2*std::numbers::pi,
                    "Dimension edit lost tangent support or arc branch");
                for(const auto& d:value.dimensions) {
                    const auto* p=value.find_point(d.first_point_id);const auto* q=value.find_point(d.second_point_id);
                    require(std::abs(std::hypot(q->x-p->x,q->y-p->y)-d.value)<1e-7,
                        "Tangent arc edit changed another driving dimension");
                }
            };
            for(std::size_t index=0;index<2;++index)for(const double target:{100.0,40.0}) {
                auto edited=base;
                require(edited.set_dimension_value(edited.dimensions[index].id,target),
                    "Current 01.prtz tangent arc rejects a feasible dimension edit");
                verify(edited);
                auto reopened=Sketch::from_serialized(edited.serialized());verify(reopened);
                require(edited.set_dimension_value(edited.dimensions[index].id,base.dimensions[index].value),
                    "Tangent arc dimension cannot return to its original value");verify(edited);
            }
            auto sequential=base;
            require(sequential.set_dimension_value(sequential.dimensions[0].id,100)&&
                sequential.set_dimension_value(sequential.dimensions[1].id,100),
                "Sequential tangent arc dimension edits failed");verify(sequential);
            auto fixed=base;fixed.find_point(fixed.arcs.front().center_point_id)->fixed=true;
            const auto before=fixed.serialized();
            require(!fixed.set_dimension_value(fixed.dimensions[1].id,100)&&fixed.serialized()==before,
                "Conflicting fixed-centre edit was accepted or mutated the sketch");
            auto radius_driven=base;
            radius_driven.apply_dimension(radius_driven.create_arc_radius_dimension(radius_driven.arcs.front().id));
            const auto radius_before=radius_driven.serialized();
            require(!radius_driven.set_dimension_value(radius_driven.dimensions[1].id,100)&&radius_driven.serialized()==radius_before,
                "Free-centre correction bypassed a driving radius");
            auto rotated=base;
            for(auto& point:rotated.points){const double x=point.x;point.x=-point.y;point.y=x;}
            rotated.arcs.front().start_angle+=std::numbers::pi/2;rotated.arcs.front().end_angle+=std::numbers::pi/2;
            for(auto& constraint:rotated.constraints) {
                if(constraint.geometry_id=="sketch_axis:x")constraint.geometry_id="sketch_axis:y";
                else if(constraint.geometry_id=="sketch_axis:y")constraint.geometry_id="sketch_axis:x";
                if(constraint.kind==ConstraintKind::Vertical)constraint.kind=ConstraintKind::Horizontal;
            }
            require(rotated.set_dimension_value(rotated.dimensions[1].id,100),"Tangent arc correction depends on axis orientation");
            const auto solved=rotated.solve();
            require(solved.status!=SolveStatus::Conflicting&&solved.status!=SolveStatus::Invalid,
                "Rotated tangent arc profile did not solve");
            for(const auto& d:rotated.dimensions) {
                const auto* p=rotated.find_point(d.first_point_id);const auto* q=rotated.find_point(d.second_point_id);
                require(std::abs(std::hypot(q->x-p->x,q->y-p->y)-d.value)<1e-7,"Rotated arc edit violated a driving dimension");
            }
        }
        {
            // L profile: the inner leg is rounded at both ends, while the
            // untrimmed five-millimetre ends remain constrained equal.
            using namespace zima::sketcher;
            auto profile=Sketch::create_default();
            for(const auto xy:std::vector<std::array<double,2>>{{0,0},{50,0},{0,-50},{5,-50},{5,-5},{50,-5}})
                profile.points.push_back(Sketch::create_point(xy[0],xy[1]));
            for(const auto ij:std::vector<std::array<int,2>>{{0,1},{2,0},{3,4},{4,5},{1,5},{3,2}})
                profile.segments.push_back(Sketch::create_segment(profile.points[ij[0]].id,profile.points[ij[1]].id));
            for(const auto i:{0,3,5})static_cast<void>(profile.add_segment_constraint(profile.segments[i].id,ConstraintKind::Horizontal));
            for(const auto i:{1,2,4})static_cast<void>(profile.add_segment_constraint(profile.segments[i].id,ConstraintKind::Vertical));
            static_cast<void>(profile.add_point_reference_constraint(profile.points[0].id,"sketch_origin"));
            static_cast<void>(profile.add_segment_pair_constraint(profile.segments[0].id,profile.segments[1].id,ConstraintKind::EqualLength));
            static_cast<void>(profile.add_segment_pair_constraint(profile.segments[5].id,profile.segments[4].id,ConstraintKind::EqualLength));
            profile.apply_dimension(profile.create_segment_dimension(profile.segments[0].id));
            profile.apply_dimension(profile.create_segment_dimension(profile.segments[4].id));
            const auto inner=profile.add_corner_fillet(profile.segments[2].id,profile.segments[3].id,9.559749055366167);
            const auto original=profile;
            const auto outer=profile.add_corner_fillet(profile.segments[2].id,profile.segments[5].id,2);
            const auto evaluated=profile.evaluated_profile_sketch();
            require(evaluated.arcs.size()==2,"Second end of rounded L leg lost a fillet");
            require(profile.points==original.points && profile.segments==original.segments &&
                profile.constraints==original.constraints && profile.dimensions==original.dimensions,
                "Chained fillets modified the untrimmed design profile");
            for(const auto& arc:evaluated.arcs) {
                const auto* center=evaluated.find_point(arc.center_point_id);
                const auto* start=evaluated.find_point(arc.start_point_id);
                const double expected=arc.id==inner.arc_id?9.559749055366167:2;
                require(std::abs(std::hypot(start->x-center->x,start->y-center->y)-expected)<1e-7,
                    "Chained fillet solver changed a requested radius");
            }
            const auto& shared=evaluated.segments[2];
            const auto* a=evaluated.find_point(shared.first_point_id);
            const auto* b=evaluated.find_point(shared.second_point_id);
            require(std::abs(a->x-5)<1e-7 && std::abs(a->y+48)<1e-7 &&
                std::abs(b->x-5)<1e-7 && std::abs(b->y+14.559749055366167)<1e-7,
                "Chained fillets changed the retained straight leg");
            require(Sketch::from_serialized(profile.serialized()).evaluated_profile_sketch().arcs.size()==2,
                "Chained L fillets failed serialization");
        }
        {
            // FORM rectangle: the design midpoint of the lower leg remains
            // on Y even when either end of that leg is rounded.
            using namespace zima::sketcher;
            for(const bool midpoint_on_line:{false,true}) {
            auto base=Sketch::create_default();
            for(const auto xy:std::vector<std::array<double,2>>{{-50,-20},{50,-20},{50,0},{-50,0},{0,-20}})
                base.points.push_back(Sketch::create_point(xy[0],xy[1]));
            for(const auto ij:std::vector<std::array<int,2>>{{0,1},{1,2},{2,3},{3,0}})
                base.segments.push_back(Sketch::create_segment(base.points[ij[0]].id,base.points[ij[1]].id));
            for(int i=0;i<4;++i)static_cast<void>(base.add_segment_constraint(base.segments[i].id,
                i%2?ConstraintKind::Vertical:ConstraintKind::Horizontal));
            static_cast<void>(base.add_point_on_line_constraint(base.points[2].id,"sketch_axis:x"));
            if(midpoint_on_line)static_cast<void>(base.add_midpoint_on_line_constraint(base.segments[0].id,"sketch_axis:y"));
            else static_cast<void>(base.add_midpoint_constraint(base.points[4].id,base.segments[0].id));
            static_cast<void>(base.add_point_on_line_constraint(base.points[4].id,"sketch_axis:y"));
            base.apply_dimension(base.create_segment_dimension(base.segments[0].id));
            base.apply_dimension(base.create_segment_dimension(base.segments[1].id));
            const auto verify=[&](Sketch& value,std::size_t count) {
                const auto solved=value.solve();
                require(solved.status!=SolveStatus::Invalid&&solved.status!=SolveStatus::Conflicting,
                    "Original midpoint cannot solve after corner rounding");
                const auto evaluated=value.evaluated_profile_sketch();
                require(evaluated.arcs.size()==count,"Midpoint rectangle lost corner arcs");
                require(value.points==base.points&&value.segments==base.segments&&
                    value.constraints==base.constraints&&value.dimensions==base.dimensions,
                    "Rectangle rounding changed the untrimmed midpoint/axis design");
                for(const auto& arc:evaluated.arcs) {
                    const auto* center=evaluated.find_point(arc.center_point_id);
                    const auto* end=evaluated.find_point(arc.start_point_id);
                    require(std::abs(std::hypot(end->x-center->x,end->y-center->y)-2)<1e-7,
                        "Midpoint rectangle rounding changed radius");
                }
                const auto mesh=value.viewer_mesh();
                const auto& segment=value.segments[0];
                const auto* first=value.find_point(segment.first_point_id);
                const auto* second=value.find_point(segment.second_point_id);
                require(std::ranges::count_if(mesh.points,[&](const auto& point){
                    return point.reference.semantic_key=="sketch_midpoint:"+segment.id;
                })==1,"Rounded leg publishes multiple midpoints");
                require(std::ranges::any_of(mesh.points,[&](const auto& point){
                    return point.reference.semantic_key=="sketch_midpoint:"+segment.id&&
                        std::abs(point.position.x-(first->x+second->x)*0.5)<1e-7;
                }),"Rounded leg publishes a midpoint of trimmed geometry");
                for(const auto& constraint:value.constraints)if(constraint.kind==ConstraintKind::Midpoint||constraint.kind==ConstraintKind::MidpointOnLine)
                    require(std::ranges::any_of(mesh.constraint_markers,[&](const auto& marker){
                        return marker.reference.semantic_key=="constraint:"+constraint.id;
                    }),"Rounded leg lost its authored midpoint marker");
            };
            for(int i=0;i<4;++i) {
                auto rounded=base;static_cast<void>(rounded.add_corner_fillet(base.segments[i].id,base.segments[(i+3)%4].id,2));
                verify(rounded,1);
                auto reopened=Sketch::from_serialized(rounded.serialized());verify(reopened,1);
            }
            auto rounded=base;
            for(int i=0;i<4;++i)static_cast<void>(rounded.add_corner_fillet(base.segments[i].id,base.segments[(i+3)%4].id,2));
            verify(rounded,4);
            }
        }
        // Reduced 01.prtz regression: six edge lengths, but no H/V on the
        // top and right edges. Those edges must tilt when a length changes.
        {
            using namespace zima::sketcher;
            auto base=Sketch::create_default();
            for(const auto xy:std::vector<std::array<double,2>>{{0,0},{109.95014953613281,0},{0,-53.44097518921015},
                {68.00519561767578,-53.44097518921015},{68.00519561767578,-24.70091438293486},{109.95014953613281,-24.70091438293486}})
                base.points.push_back(Sketch::create_point(xy[0],xy[1]));
            for(const auto ij:std::vector<std::array<int,2>>{{0,1},{2,0},{3,4},{4,5},{1,5},{3,2}})
                base.segments.push_back(Sketch::create_segment(base.points[ij[0]].id,base.points[ij[1]].id));
            for(const auto i:{0,3})static_cast<void>(base.add_segment_constraint(base.segments[i].id,ConstraintKind::Horizontal));
            for(const auto i:{1,2})static_cast<void>(base.add_segment_constraint(base.segments[i].id,ConstraintKind::Vertical));
            static_cast<void>(base.add_point_reference_constraint(base.points[0].id,"sketch_origin"));
            for(const auto i:{5,1,0,4,3,2})base.apply_dimension(base.create_segment_dimension(base.segments[i].id));
            for(const double target:{66.0,70.0,75.0}) {
                auto edited=base;auto value=edited.dimensions.front();value.value=target;edited.apply_dimension(value);
                const auto solved=edited.solve();require(solved.status==SolveStatus::Solved&&solved.maximum_residual<1e-7,
                    "Closed distance loop did not solve after length edit");
                for(const auto& d:edited.dimensions) {
                    const auto* a=edited.find_point(d.first_point_id);const auto* b=edited.find_point(d.second_point_id);
                    require(std::abs(std::hypot(b->x-a->x,b->y-a->y)-d.value)<1e-7,"Coupled edit violated another edge length");
                }
                require(std::abs(edited.points[3].y-edited.points[2].y)>1e-4,"Unconstrained top edge incorrectly stayed horizontal");
                require(edited.points[3].x>0&&edited.points[3].y<0,"Coupled edit jumped to opposite branch");
                require(Sketch::from_serialized(edited.serialized()).solve().status==SolveStatus::Solved,"Coupled result failed reopen");
                auto restore=edited.dimensions.front();restore.value=base.dimensions.front().value;edited.apply_dimension(restore);
                for(std::size_t i=0;i<base.points.size();++i)require(std::hypot(edited.points[i].x-base.points[i].x,edited.points[i].y-base.points[i].y)<1e-7,
                    "Returning original length failed to restore nearby branch");
            }
            auto impossible=base;const auto unchanged=impossible.serialized();auto value=impossible.dimensions.front();value.value=200;
            bool rejected=false;try{impossible.apply_dimension(value);}catch(const std::exception&){rejected=true;}
            require(rejected&&impossible.serialized()==unchanged,"Impossible loop was accepted or changed the input");
            auto duplicate=base.create_segment_dimension(base.segments.front().id);rejected=false;
            try{base.apply_dimension(duplicate);}catch(const std::exception&){rejected=true;}
            require(rejected,"Duplicate driver was accepted after distance-loop fix");
        }
        {
            using namespace zima::sketcher;
            std::ifstream tab_input(std::filesystem::path(__FILE__).parent_path()/"fixtures/sketch/tab-washer-tangent-outline.json");
            const std::string tab_text((std::istreambuf_iterator<char>(tab_input)),{});
            for(int rotation=0;rotation<4;++rotation)for(bool locked:{false,true})for(bool reverse:{false,true}) {
                auto tab=Sketch::from_serialized(tab_text);
                const auto axis=[](std::string& id){if(id=="sketch_axis:x")id="sketch_axis:y";else if(id=="sketch_axis:y")id="sketch_axis:x";};
                for(int turn=0;turn<rotation;++turn) {
                    for(auto& p:tab.points){const double x=p.x;p.x=-p.y;p.y=x;}
                    for(auto& a:tab.arcs){a.start_angle+=std::numbers::pi/2;a.end_angle+=std::numbers::pi/2;}
                    for(auto& c:tab.constraints) {
                        if(c.kind==ConstraintKind::Horizontal)c.kind=ConstraintKind::Vertical;
                        else if(c.kind==ConstraintKind::Vertical)c.kind=ConstraintKind::Horizontal;
                        axis(c.geometry_id);axis(c.second_geometry_id);
                    }
                    for(auto& d:tab.dimensions) {
                        if(d.kind==DimensionKind::DistanceX)d.kind=DimensionKind::DistanceY;
                        else if(d.kind==DimensionKind::DistanceY){d.kind=DimensionKind::DistanceX;d.value=-d.value;}
                        axis(d.geometry_id);axis(d.second_geometry_id);
                    }
                }
                if(reverse)std::ranges::reverse(tab.constraints);
                for(auto& d:tab.dimensions)d.locked=locked;
                const auto verify=[&] {
                    tab.validate();const auto solved=tab.solve();
                    require(solved.maximum_residual<1e-8&&solved.remaining_degrees_of_freedom==0,"Tab outline lost a driving equation");
                    for(const auto& a:tab.arcs)for(const auto& id:{a.start_point_id,a.end_point_id}) {
                        const auto* p=tab.find_point(id);const auto* c=tab.find_point(a.center_point_id);
                        require(std::abs(std::hypot(p->x-c->x,p->y-c->y)-a.radius)<1e-8,"Tab arc endpoint escaped its circle");
                    }
                    tab=Sketch::from_serialized(tab.serialized());
                };
                verify();
                const auto drivers=tab.dimensions;
                for(const auto& d:drivers)for(double factor:{1.02,1.04,1.}) {
                    require(tab.set_dimension_value(d.id,d.value*factor),"Tangent tab rejected a feasible numeric edit");verify();
                }
                for(const auto& p:tab.points) {
                    auto dragged=tab;static_cast<void>(dragged.move_point(p.id,p.x+.3,p.y-.2));
                    const auto checked=dragged.solve();require(checked.maximum_residual<1e-8&&checked.remaining_degrees_of_freedom==0,"Dragging escaped a fully constrained tab");
                    // Unlocked driving dimensions are direct-manipulation
                    // handles; their values may follow dragging. Locked
                    // dimensions must preserve the entire solved profile.
                    for(const auto& before:tab.points) {
                        const auto* after=dragged.find_point(before.id);
                        if(locked&&std::hypot(after->x-before.x,after->y-before.y)>=1e-7)throw std::runtime_error(
                            "Fully constrained tab moved during dragging: rotation="+std::to_string(rotation)+
                            " locked="+std::to_string(locked)+" displacement="+
                            std::to_string(std::hypot(after->x-before.x,after->y-before.y)));
                    }
                }
            }
            std::cout<<"16 tangent tab cases: rotated axes, constraint order, locked drivers, repeated values, dragging and reopen passed\n";
            std::ifstream input(std::filesystem::path(__FILE__).parent_path()/"fixtures/sketch/external-circular-support-cutter.json");
            const std::string text((std::istreambuf_iterator<char>(input)),{});
            const auto baseline=Sketch::from_serialized(text);
            require(baseline.circles.empty()&&baseline.arcs.empty()&&baseline.external_references.size()==2,
                "External-circle regression must not rely on a native circle proxy");
            for(const bool swap_axes:{false,true})for(const bool reverse_sources:{false,true})for(const bool locked:{false,true}) {
                auto profile=baseline;
                if(swap_axes) {
                    for(auto& p:profile.points)std::swap(p.x,p.y);
                    const auto axis=[](std::string& id){if(id=="sketch_axis:x")id="sketch_axis:y";else if(id=="sketch_axis:y")id="sketch_axis:x";};
                    for(auto& c:profile.constraints) {
                        if(c.kind==ConstraintKind::Horizontal)c.kind=ConstraintKind::Vertical;
                        else if(c.kind==ConstraintKind::Vertical)c.kind=ConstraintKind::Horizontal;
                        axis(c.geometry_id);axis(c.second_geometry_id);
                    }
                    for(auto& d:profile.dimensions) {
                        if(d.kind==DimensionKind::DistanceX)d.kind=DimensionKind::DistanceY;
                        else if(d.kind==DimensionKind::DistanceY)d.kind=DimensionKind::DistanceX;
                        axis(d.geometry_id);axis(d.second_geometry_id);
                    }
                    for(auto& r:profile.external_references) {
                        for(auto& p:r.cached_points)std::swap(p[0],p[1]);
                        for(auto& path:r.cached_paths)for(auto& p:path)std::swap(p[0],p[1]);
                    }
                }
                if(reverse_sources)std::ranges::reverse(profile.external_references);
                for(auto& d:profile.dimensions)d.locked=locked;
                std::vector<std::pair<std::string,std::string>> identities;
                for(const auto& r:profile.external_references)identities.emplace_back(r.id,r.source_semantic_key);
                const auto verify=[&](double angle) {
                    const auto solved=profile.solve();require(solved.remaining_degrees_of_freedom==0&&solved.maximum_residual<1e-8,
                        "Refreshed external circles did not solve the coupled native cutter");
                    for(const auto& c:profile.constraints)if(c.kind==ConstraintKind::PointOnCircle) {
                        const auto r=std::ranges::find(profile.external_references,c.geometry_id,&SketchExternalReference::id);
                        const auto circle=external_reference_circle(*r);const auto* p=profile.find_point(c.first_point_id);
                        require(circle&&std::abs(std::hypot(p->x-(*circle)[0],p->y-(*circle)[1])-(*circle)[2])<1e-8,
                            "Native anchor escaped the read-only external circle");
                    }
                    for(const auto& segment:profile.segments)if(!segment.construction)for(const auto& id:{segment.first_point_id,segment.second_point_id}) {
                        const auto* p=profile.find_point(id);const double x=swap_axes?p->y:p->x,y=swap_axes?p->x:p->y;
                        require(std::abs(std::abs(std::atan2(y,x)*180/std::acos(-1.))-angle)<1e-7,
                            "Refreshed cutter corner lost its angular ray");
                    }
                    for(const auto& [id,key]:identities)require(std::ranges::any_of(profile.external_references,[&](const auto& r){return r.id==id&&r.source_semantic_key==key&&!r.broken;}),
                        "Source refresh changed external reference identity");
                };
                for(const auto radii:std::array<std::array<double,2>,3>{{{1.65,2.55},{1.45,2.65},{1.55,2.55}}}) {
                    zima::kernel::ViewerReferenceGeometry geometry;
                    for(const auto& r:profile.external_references) {
                        const auto original=std::ranges::find(baseline.external_references,r.id,&SketchExternalReference::id);
                        const auto circle=external_reference_circle(*original);const double radius=radii[(*circle)[2]<2?0:1];
                        zima::kernel::ViewerEdge edge;edge.reference={r.source_owner_id,r.source_semantic_key,{}};
                        for(int i=0;i<=64;++i) {const double a=2*std::acos(-1.)*i/64;edge.points.push_back({radius*std::cos(a),radius*std::sin(a),.2});}
                        geometry.edges.push_back(std::move(edge));
                    }
                    require(profile.refresh_external_references(profile.external_references.front().source_document_id,geometry),
                        "External circle radius change was not refreshed");verify(5);
                    for(const double angle:{7.,3.,5.}) {
                        const auto d=std::ranges::find(profile.dimensions,DimensionKind::AngleBetween,&SketchDimension::kind);
                        require(profile.set_dimension_value(d->id,angle),"Refreshed external cutter rejected a feasible angle edit");verify(angle);
                    }
                    const auto sources=profile.external_references;
                    auto dragged=profile;
                    for(const auto& p:profile.points)for(const auto delta:std::array<std::array<double,2>,3>{{{.2,.3},{-.3,.1},{.1,-.2}}}) {
                        static_cast<void>(dragged.move_point(p.id,p.x+delta[0],p.y+delta[1]));
                        require(dragged.solve().maximum_residual<1e-8&&dragged.external_references==sources,
                            "Dragging the refreshed cutter changed its equations or external source");
                        if(locked)for(const auto& original:profile.points) {
                            const auto* current=dragged.find_point(original.id);
                            require(std::hypot(current->x-original.x,current->y-original.y)<1e-7,"Locked external cutter escaped during dragging");
                        }
                    }
                    profile=Sketch::from_serialized(profile.serialized());verify(5);
                }
            }
            std::cout<<"External-circle-only cutter: 8 axis/order/lock variants, 24 source refreshes, 72 angle edits, repeated drags and serialized reopen passed\n";
        }
        {
            using namespace zima::sketcher;
            auto profile=Sketch::create_default();
            auto edge=Sketch::create_external_reference(ExternalReferenceKind::Edge);
            edge.source_document_id="source";edge.source_owner_id="feature";edge.source_semantic_key="profile-edge";
            edge.cached_points={{0,5},{20,5}};
            profile.add_external_reference(edge);
            const auto line=profile.add_external_profile_geometry(edge.id);
            require(profile.import_blocks.empty() && profile.external_references.size()==4,
                "External line must be native geometry with two source endpoints");
            auto mesh=profile.viewer_mesh();
            require(std::ranges::count_if(mesh.constraint_markers,[](const auto& marker){return marker.label=="CC";})==2,
                "External profile endpoints must expose CC");
            profile=Sketch::from_serialized(profile.serialized());
            const auto cut=profile.add_segment(8,0,8,10);
            const auto pieces=sketch_trim_topology(profile,false);
            const auto selected=nearest_sketch_trim_piece(pieces,{2,5},.01);
            require(selected && selected->geometry_id==line,"Cannot find external profile trim piece");
            static_cast<void>(apply_sketch_trim(profile,{*selected}));
            const auto segment=std::ranges::find(profile.segments,line,&SketchSegment::id);
            require(segment!=profile.segments.end(),"Trim replaced native line with special geometry");
            const auto first=segment->first_point_id,second=segment->second_point_id;
            require(std::abs(profile.find_point(first)->x-8)<1e-6,"Trim did not shorten the external line");
            require(std::ranges::none_of(profile.constraints,[&](const auto& c){return c.kind==ConstraintKind::PointReference && c.first_point_id==first;}),
                "Trim kept the old endpoint attachment at its new boundary");
            for(const auto& point:{first,second})require(std::ranges::any_of(profile.constraints,[&](const auto& c){
                return c.kind==ConstraintKind::PointOnLine && c.first_point_id==point && c.geometry_id==edge.id;
            }),"Trim lost source-edge support");
            require(std::ranges::any_of(profile.constraints,[&](const auto& c){return c.kind==ConstraintKind::PointReference && c.first_point_id==second;}),
                "Trim lost the untouched endpoint attachment");
            profile=Sketch::from_serialized(profile.serialized());
            zima::kernel::ViewerReferenceGeometry changed;
            changed.edges.push_back({{{0,7,0},{25,7,0}},{"feature","profile-edge",{}},false,false});
            require(profile.refresh_external_references("source",changed),"External source did not refresh");
            require(std::abs(profile.find_point(first)->y-7)<1e-6 && std::abs(profile.find_point(second)->x-25)<1e-6,
                "Trimmed profile did not follow source edge and untouched source endpoint");
            auto rectangle=Sketch::create_default();
            auto point=Sketch::create_external_reference(ExternalReferenceKind::Point);
            point.source_document_id="source";point.source_owner_id="feature";point.source_semantic_key="point";point.cached_points={{5,0}};
            rectangle.add_external_reference(point);
            const auto sides=rectangle.add_rectangle(0,0,12,8);
            static_cast<void>(rectangle.add_point_reference_constraint(rectangle.segments.front().first_point_id,"sketch_origin"));
            static_cast<void>(rectangle.add_external_point_segment_constraint(point.id,sides[0],false));
            require(std::ranges::any_of(rectangle.constraints,[&](const auto& c){return c.kind==ConstraintKind::PointOnLine && c.geometry_id==sides[0];}),
                "Rectangle C on an axis was offered but not persisted");
            auto offset=Sketch::create_default();
            const auto source=offset.add_segment(0,0,20,0);
            const auto derived=offset.add_offset(source,3,false);
            const auto display=offset.viewer_mesh();
            require(std::ranges::any_of(display.constraint_markers,[&](const auto& marker){return marker.label=="O" && marker.reference.semantic_key=="offset:"+derived;}),
                "Offset curve has no visible provenance marker");
            std::cout<<"External profile CC, trim, refresh, rectangle C and offset marker passed\n";
        }

        for(bool midpoint:{false,true}) {
            using namespace zima::sketcher;
            auto s=Sketch::create_default();
            auto ref=Sketch::create_external_reference(ExternalReferenceKind::Point);
            ref.id="profile:flat-attachment:first";
            ref.source_document_id="source";ref.source_owner_id="feature";ref.source_semantic_key="vertex:source";
            ref.cached_points={{5.,0.}};
            s.add_external_reference(ref);
            const auto segment=s.add_segment(0.,0.,10.,0.);
            static_cast<void>(s.add_external_point_segment_constraint(ref.id,segment,midpoint));
            s=Sketch::from_serialized(s.serialized());
            s.external_references.front().cached_points={{6.,3.}};
            const auto result=s.solve();
            if(result.status==SolveStatus::Invalid||result.status==SolveStatus::Conflicting)
                std::cerr<<"External contact midpoint="<<midpoint<<" status="<<static_cast<int>(result.status)<<" residual="<<result.maximum_residual<<'\n';
            require(result.status!=SolveStatus::Invalid&&result.status!=SolveStatus::Conflicting,
                "External point C/M failed after source movement and reopen");
            const auto* a=s.find_point(s.segments.front().first_point_id);
            const auto* b=s.find_point(s.segments.front().second_point_id);
            if(midpoint)require(std::hypot((a->x+b->x)*.5-6.,(a->y+b->y)*.5-3.)<1e-6,
                "External point M did not move the segment midpoint");
            else require(std::abs((6.-a->x)*(b->y-a->y)-(3.-a->y)*(b->x-a->x))<1e-5,
                "External point C did not retain incidence");
            require(std::ranges::any_of(s.constraints,[&](const auto& c){return c.kind==ConstraintKind::PointReference&&c.second_point_id==ref.id;}),
                "External contact lost its full source identity");
            auto broken=s;broken.external_references.front().broken=true;
            bool rejected=false;try{static_cast<void>(broken.add_external_point_segment_constraint(ref.id,segment,midpoint));}
            catch(const std::invalid_argument&){rejected=true;}
            require(rejected,"Broken external point accepted for C/M");
            auto rectangle=Sketch::create_default();
            ref.cached_points={{10.,5.}};rectangle.add_external_reference(ref);
            const auto sides=rectangle.add_rectangle(0.,0.,10.,10.);
            static_cast<void>(rectangle.add_external_point_segment_constraint(ref.id,sides[1],midpoint));
            rectangle.external_references.front().cached_points={{12.,6.}};
            const auto rectangular=rectangle.solve();
            require(rectangular.status!=SolveStatus::Invalid&&rectangular.status!=SolveStatus::Conflicting,
                "Rectangle C/M could not follow an external point");
        }
        {
            // Screenshot 2026-09-16: a dimensioned rectangle left of the Y
            // axis. Editing either signed coordinate must translate the full
            // constrained rectangle without changing its size or orientation.
            for (int reference = 0; reference < 4; ++reference)
            for (bool reverse_equations : {false, true}) {
                auto s = zima::sketcher::Sketch::create_default();
                const auto lines = s.add_rectangle(-71.525, -50., -29.383, -40.);
                const auto corner = s.segments[1].first_point_id;
                auto width = s.create_segment_dimension(lines[0]);
                auto height = s.create_segment_dimension(lines[1]);
                s.apply_dimension(width);
                s.apply_dimension(height);
                const auto coordinate = [&](bool x) {
                    if (reference == 0) return s.create_axis_dimension(corner,
                        x ? "sketch_axis:y" : "sketch_axis:x");
                    if (reference == 1) return s.create_point_line_dimension(corner,
                        x ? "sketch_axis:y" : "sketch_axis:x");
                    return s.create_point_dimension(
                        reference == 2 ? "sketch_origin" : corner,
                        reference == 2 ? corner : "sketch_origin",
                        x ? DimensionKind::DistanceX : DimensionKind::DistanceY);
                };
                auto x = coordinate(true), y = coordinate(false);
                s.apply_dimension(x);
                s.apply_dimension(y);
                if (reverse_equations) {
                    std::reverse(s.dimensions.begin(), s.dimensions.end());
                    std::reverse(s.constraints.begin(), s.constraints.end());
                }
                for (bool edit_x : {true, false}) {
                    for (double value : {-35., -15., 15., -29.383, 0., -1000., -29.383}) {
                        const auto before = s;
                        const auto* old_corner = before.find_point(corner);
                        const double shift = value - (edit_x ? old_corner->x : old_corner->y);
                        const auto id = edit_x ? x.id : y.id;
                        if (!s.set_dimension_value(id, value))
                            throw std::runtime_error("Rectangle signed coordinate rejected: reference=" +
                                std::to_string(reference) + " axis=" + (edit_x ? "X" : "Y") +
                                " target=" + std::to_string(value));
                        for (const auto& p : before.points) {
                            const auto* q = s.find_point(p.id);
                            if (std::abs(q->x - p.x - (edit_x ? shift : 0.)) >= 1e-7 ||
                                std::abs(q->y - p.y - (edit_x ? 0. : shift)) >= 1e-7)
                                throw std::runtime_error("Rectangle deformed: reference=" +
                                    std::to_string(reference) + " axis=" + (edit_x ? "X" : "Y") +
                                    " target=" + std::to_string(value) + " dx=" + std::to_string(q->x-p.x) +
                                    " dy=" + std::to_string(q->y-p.y) + " expected=" + std::to_string(shift));
                        }
                        const auto& edited = *std::find_if(s.dimensions.begin(), s.dimensions.end(),
                            [&](const auto& d) { return d.id == id; });
                        require(std::abs(zima::sketcher::dimension_display_value(edited,s.plane) - value) < 1e-9,
                            "Solver changed the signed coordinate value");
                        const auto solved = s.solve();
                        require(solved.status == zima::sketcher::SolveStatus::Solved &&
                                solved.maximum_residual < 1e-8,
                            "Signed rectangle equations did not converge together");
                        s = zima::sketcher::Sketch::from_serialized(s.serialized());
                    }
                }
                s.find_point(corner)->fixed = true;
                const auto fixed = s.serialized();
                require(!s.set_dimension_value(x.id, -60.) && s.serialized() == fixed,
                    "Infeasible coordinate edit changed a fixed rectangle");
            }
        }
        {
            // 01.prtz: arc start at the origin, centre sliding on Y, and an
            // angular driver on its construction radius. Both edits are feasible.
            auto sketch = zima::sketcher::Sketch::create_default();
            constexpr double radius = 1.7735391839808474;
            const auto arc_id = sketch.add_arc(0., -radius, 0., 0.,
                -1.5655290208331833, -0.9401364469775759);
            const auto arc = sketch.arcs.front();
            static_cast<void>(sketch.add_point_on_line_constraint(
                arc.center_point_id, "sketch_axis:y"));
            static_cast<void>(sketch.add_point_reference_constraint(
                arc.start_point_id, "sketch_origin"));
            auto radial = zima::sketcher::Sketch::create_segment(
                arc.center_point_id, arc.end_point_id);
            radial.construction = true;
            sketch.segments.push_back(radial);
            auto angle = sketch.create_line_pair_dimension(
                "sketch_axis:y", radial.id, DimensionKind::AngleBetween);
            angle.value = -angle.value;
            angle.angle_sector = 0;
            angle.angle_presentation_reversed = true;
            sketch.apply_dimension(angle);
            const auto radial_dimension = sketch.create_arc_radius_dimension(arc_id);
            sketch.apply_dimension(radial_dimension);
            auto angular_edit = sketch;
            auto radius_edit = sketch;
            const bool angle_ok = angular_edit.set_dimension_value(angle.id, -90.);
            const bool radius_ok = radius_edit.set_dimension_value(radial_dimension.id, 3.);
            if (!angle_ok || !radius_ok) {
                throw std::runtime_error("Origin-supported arc edits failed: angle=" +
                    std::to_string(angle_ok) + ", radius=" + std::to_string(radius_ok));
            }
            for (bool anchored_end : {false, true}) {
                for (bool rotated : {false, true}) for (bool reversed_arm : {false, true}) {
                    for (bool fixed_anchor : {false, true}) for (bool diameter : {false, true}) {
                        auto s = zima::sketcher::Sketch::create_default();
                        const auto transform = [&](double x, double y) {
                            if (anchored_end) x = -x;
                            return rotated ? std::array{-y, x} : std::array{x, y};
                        };
                        const auto c = transform(0., -radius);
                        const auto e = transform(-1.5655290208331833, -0.9401364469775759);
                        const auto id = s.add_arc(c[0], c[1], 0., 0., e[0], e[1],
                            false, 1e-6, anchored_end);
                        const auto a = s.arcs.front();
                        const auto anchor_id = anchored_end ? a.end_point_id : a.start_point_id;
                        const auto free_id = anchored_end ? a.start_point_id : a.end_point_id;
                        const std::string axis = rotated ? "sketch_axis:x" : "sketch_axis:y";
                        static_cast<void>(s.add_point_on_line_constraint(a.center_point_id, axis));
                        if (fixed_anchor) s.set_point_fixed(anchor_id, true);
                        else static_cast<void>(s.add_point_reference_constraint(anchor_id, "sketch_origin"));
                        auto arm = zima::sketcher::Sketch::create_segment(
                            reversed_arm ? free_id : a.center_point_id,
                            reversed_arm ? a.center_point_id : free_id);
                        arm.construction = true;
                        s.segments.push_back(arm);
                        auto angular = s.create_line_pair_dimension(axis, arm.id, DimensionKind::AngleBetween);
                        s.apply_dimension(angular);
                        auto size = diameter ? s.create_arc_diameter_dimension(id)
                                             : s.create_arc_radius_dimension(id);
                        s.apply_dimension(size);
                        const auto verify = [&](double expected_radius, double expected_angle) {
                            s.validate();
                            const auto solved = s.solve();
                            require(solved.status != zima::sketcher::SolveStatus::Conflicting &&
                                solved.status != zima::sketcher::SolveStatus::Invalid &&
                                solved.maximum_residual < 1e-7,
                                "Arc dimension edit left an unsatisfied constraint");
                            const auto* anchor = s.find_point(anchor_id);
                            const auto* center = s.find_point(a.center_point_id);
                            require(std::hypot(anchor->x, anchor->y) < 1e-8 &&
                                std::abs(rotated ? center->y : center->x) < 1e-8 &&
                                std::abs(s.arcs.front().radius - expected_radius) < 1e-8,
                                "Arc edit moved its anchor, left its support, or lost its radius");
                            const auto* first = s.find_point(arm.first_point_id);
                            const auto* second = s.find_point(arm.second_point_id);
                            const double dx = second->x-first->x, dy = second->y-first->y;
                            const double measured = std::acos(std::clamp(
                                (rotated ? dx : dy)/std::hypot(dx,dy), -1., 1.)) *
                                180./std::numbers::pi;
                            require(std::abs(measured-expected_angle) < 1e-7,
                                "Arc construction arm did not reach its requested angle");
                            const auto reopened = zima::sketcher::Sketch::from_serialized(s.serialized());
                            require(reopened.points == s.points && reopened.arcs == s.arcs &&
                                reopened.dimensions == s.dimensions && reopened.constraints == s.constraints &&
                                reopened.viewer_mesh().dimensions.size() == 2,
                                "Edited arc did not preserve geometry and dimensions after reopening");
                        };
                        for (const double target : {30., 90., 120., 175., 61.971584229235674}) {
                            require(s.set_dimension_value(angular.id, target),
                                "Anchored arc construction arm rejected a feasible angle edit");
                            verify(s.arcs.front().radius, target);
                            for (const double target_radius : {3., .5, 10., radius}) {
                                require(s.set_dimension_value(size.id, target_radius*(diameter ? 2. : 1.)),
                                    "Anchored arc rejected a feasible radius or diameter edit");
                                verify(target_radius, target);
                            }
                        }
                        auto blocked = s;
                        blocked.find_point(a.center_point_id)->fixed = true;
                        const auto before = blocked.serialized();
                        require(!blocked.set_dimension_value(size.id, 4.*(diameter ? 2. : 1.)) &&
                            blocked.serialized() == before,
                            "Rejected radius edit moved a fixed centre or changed the sketch");
                        blocked = s;
                        blocked.find_point(free_id)->fixed = true;
                        const auto angular_before = blocked.serialized();
                        require(!blocked.set_dimension_value(angular.id, 45.) &&
                            blocked.serialized() == angular_before,
                            "Rejected angular edit moved a fixed endpoint or changed the sketch");
                    }
                }
            }
        }
        {
            // An axis-supported rectangle must resize in either direction.
            // Sliding one endpoint must respect its horizontal/vertical group.
            using zima::sketcher::ConstraintKind;
            for (double sx : {-1., 1.}) for (double sy : {-1., 1.}) {
                for (bool reversed : {false, true}) for (bool transitive : {false, true}) {
                    auto rectangle = zima::sketcher::Sketch::create_default();
                    const auto a = rectangle.add_point(0., 0.);
                    const auto b = rectangle.add_point(0., sy * 20.);
                    const auto c = rectangle.add_point(sx * 30., sy * 20.);
                    const auto d = rectangle.add_point(sx * 30., 0.);
                    for (const auto& pair : {std::pair{a, b}, {b, c}, {c, d}, {d, a}}) {
                        rectangle.segments.push_back(
                            zima::sketcher::Sketch::create_segment(pair.first, pair.second));
                    }
                    static_cast<void>(rectangle.add_point_reference_constraint(a, "sketch_origin"));
                    static_cast<void>(rectangle.add_point_on_line_constraint(b, "sketch_axis:y"));
                    static_cast<void>(rectangle.add_point_on_line_constraint(d, "sketch_axis:x"));
                    const auto constrain = [&](const std::string& id, ConstraintKind kind,
                                               const std::string& first, const std::string& second) {
                        rectangle.constraints.push_back({id, kind, first, second});
                    };
                    if (transitive) {
                        const auto top = rectangle.add_point(sx * 15., sy * 20.);
                        const auto side = rectangle.add_point(sx * 30., sy * 10.);
                        constrain("top-first", ConstraintKind::Horizontal, b, top);
                        constrain("top-second", ConstraintKind::Horizontal, top, c);
                        constrain("side-first", ConstraintKind::Vertical, c, side);
                        constrain("side-second", ConstraintKind::Vertical, side, d);
                    } else {
                        constrain("top", ConstraintKind::Horizontal, b, c);
                        constrain("side", ConstraintKind::Vertical, c, d);
                    }
                    const auto width = rectangle.create_point_dimension(
                        reversed ? c : b, reversed ? b : c, DimensionKind::Distance);
                    const auto height = rectangle.create_point_dimension(
                        reversed ? d : c, reversed ? c : d, DimensionKind::Distance);
                    rectangle.apply_dimension(width);
                    rectangle.apply_dimension(height);
                    const auto constraints = rectangle.constraints;
                    for (const auto& size : {std::pair{40., 20.}, {40., 35.},
                                            {12., 35.}, {12., 8.}, {30., 20.}}) {
                        require(rectangle.set_dimension_value(width.id, size.first),
                            "Axis-supported rectangle rejected a feasible width edit");
                        require(rectangle.set_dimension_value(height.id, size.second),
                            "Axis-supported rectangle rejected a feasible height edit");
                        const auto solved = rectangle.solve();
                        require(solved.status != zima::sketcher::SolveStatus::Conflicting &&
                                solved.status != zima::sketcher::SolveStatus::Invalid &&
                                solved.maximum_residual < 1e-7,
                            "Resized rectangle violated its constraints");
                        const auto* corner = rectangle.find_point(c);
                        const auto* origin = rectangle.find_point(a);
                        require(std::abs(corner->x - sx * size.first) < 1e-7 &&
                                std::abs(corner->y - sy * size.second) < 1e-7 &&
                                std::hypot(origin->x, origin->y) < 1e-7 &&
                                rectangle.constraints == constraints,
                            "Rectangle resize changed its orientation, anchor or constraints");
                    }
                    rectangle = zima::sketcher::Sketch::from_serialized(rectangle.serialized());
                    require(rectangle.set_dimension_value(width.id, 50.),
                        "Persisted rectangle rejected an increasing dimension");
                    rectangle.find_point(c)->fixed = true;
                    const auto before = rectangle.serialized();
                    require(!rectangle.set_dimension_value(width.id, 60.) &&
                            rectangle.serialized() == before,
                        "A genuinely blocked rectangle resize was not rejected atomically");
                }
            }
        }
        {
            // Without a horizontal relation, the initially aligned pair really
            // can grow by sliding around a fixed centre on its supporting line.
            auto sliding=zima::sketcher::Sketch::create_default();
            const auto centre=sliding.add_point(3.,0.);
            const auto slider=sliding.add_point(0.,0.);
            sliding.find_point(centre)->fixed=true;
            static_cast<void>(sliding.add_point_on_line_constraint(slider,"sketch_axis:y"));
            const auto distance=sliding.create_point_dimension(centre,slider,DimensionKind::Distance);
            sliding.apply_dimension(distance);
            for(double value:{5.,4.,6.}) {
                require(sliding.set_dimension_value(distance.id,value),
                    "A free line slider rejected a feasible distance edit");
                const auto* point=sliding.find_point(slider);
                require(std::abs(point->x)<1e-7&&
                        std::abs(point->y-std::sqrt(value*value-9.))<1e-7&&
                        sliding.solve().maximum_residual<1e-7,
                    "A free line slider lost its supporting line or distance branch");
            }
        }
        if(const auto* fixture=std::getenv("ZIMA_VERIFY_LOCKED_DRAG_SKETCH")) {
            std::ifstream input(fixture);const std::string data{std::istreambuf_iterator<char>(input),{}};
            auto sketch=zima::sketcher::Sketch::from_serialized(data);
            const auto corner=std::ranges::max_element(sketch.points,[](const auto& a,const auto& b){return a.x==b.x?a.y>b.y:a.x<b.x;});
            require(corner!=sketch.points.end(),"Drag fixture has no points");
            const auto id=corner->id;const auto x=corner->x,y=corner->y;
            require(sketch.move_point(id,x+5,y-4)&&std::abs(sketch.find_point(id)->x-(x+5))<1e-7&&std::abs(sketch.find_point(id)->y-y)<1e-7,
                "Saved 02 Sketch failed its locked-height drag");
            require(sketch.solve().maximum_residual<1e-7,"Saved drag fixture violated its constraints");
            std::cout<<"Saved 02 Sketch locked-height drag passed\n";
        }
        {
        // Two arc-ended sides share a straight arm. Editing the radius on
        // one side must keep the other side's tangent without pulling the
        // arm endpoint off its own supporting arc (02.prtz, R15.050).
        const auto verify_supported_tangent_radius=[&](const zima::sketcher::Sketch& fixture) {
            const auto radius=std::ranges::find_if(fixture.dimensions,[](const auto& dimension){return dimension.kind==DimensionKind::Radius;});
            require(radius!=fixture.dimensions.end(),"Radius fixture has no radial dimension");
            for(double value:{12.,15.,20.,30.}) {
                auto edited=fixture;
                require(edited.set_dimension_value(radius->id,value),"Connected tangent arm rejected a feasible radius edit");
                const auto solved=edited.solve();
                require(solved.status!=zima::sketcher::SolveStatus::Conflicting&&solved.status!=zima::sketcher::SolveStatus::Invalid&&solved.maximum_residual<1e-7,"Radius edit left inconsistent tangent geometry");
                const auto arc=std::ranges::find_if(edited.arcs,[&](const auto& a){return a.id==radius->geometry_id;});
                require(arc!=edited.arcs.end()&&std::abs(arc->radius-value)<1e-7,"Radius edit lost its driving value");
                require(edited.constraints==fixture.constraints&&edited.points.size()==fixture.points.size(),"Radius edit changed constraint or point ownership");
                for(const auto& curve:edited.arcs)for(const auto& id:{curve.start_point_id,curve.end_point_id}){
                    const auto* p=edited.find_point(id);const auto* c=edited.find_point(curve.center_point_id);
                    require(std::abs(std::hypot(p->x-c->x,p->y-c->y)-curve.radius)<1e-7,"Tangent correction pulled an endpoint off its arc");
                }
                for(const auto& circle:edited.circles)require(std::abs(circle.radius-10.)<1e-7,"Outer arc edit changed the equal diameter holes");
                require(zima::sketcher::Sketch::from_serialized(edited.serialized()).solve().maximum_residual<1e-7,"Radius edit did not survive persistence");
            }
        };
        auto radius_fixture=zima::sketcher::Sketch::create_default();
        constexpr double outer_radius=15.04983596030217,center_spacing=57.20124435424805;
        const auto left_circle=radius_fixture.add_circle(0,0,10),right_circle=radius_fixture.add_circle(center_spacing,0,10);
        const auto right_arc=radius_fixture.add_arc(center_spacing,0,center_spacing,-outer_radius,center_spacing,outer_radius);
        const auto left_arc=radius_fixture.add_arc(0,0,0,outer_radius,0,-outer_radius);
        static_cast<void>(radius_fixture.add_segment(0,-outer_radius,center_spacing,-outer_radius));
        const auto top_arm=radius_fixture.add_segment(0,outer_radius,center_spacing,outer_radius);
        static_cast<void>(radius_fixture.add_point_reference_constraint(radius_fixture.circles[0].center_point_id,"sketch_origin"));
        static_cast<void>(radius_fixture.add_point_on_line_constraint(radius_fixture.circles[1].center_point_id,"sketch_axis:x"));
        static_cast<void>(radius_fixture.add_equal_radius_constraint(left_circle,right_circle));
        static_cast<void>(radius_fixture.add_tangent_constraint(left_arc,top_arm));
        radius_fixture.apply_dimension(radius_fixture.create_circle_diameter_dimension(left_circle));
        radius_fixture.apply_dimension(radius_fixture.create_arc_radius_dimension(right_arc));
        verify_supported_tangent_radius(radius_fixture);
        auto implicit_contact=radius_fixture;
        for(auto& constraint:implicit_contact.constraints)if(constraint.kind==zima::sketcher::ConstraintKind::Tangent){constraint.first_point_id.clear();std::swap(constraint.geometry_id,constraint.second_geometry_id);}
        verify_supported_tangent_radius(implicit_contact);
        auto locked_radius_fixture=radius_fixture;locked_radius_fixture.dimensions.back().locked=true;
        verify_supported_tangent_radius(locked_radius_fixture);
        auto rotated_radius_fixture=radius_fixture;
        for(auto& point:rotated_radius_fixture.points){const double x=point.x;point.x=-point.y;point.y=x;}
        for(auto& arc:rotated_radius_fixture.arcs){arc.start_angle+=std::numbers::pi/2;arc.end_angle+=std::numbers::pi/2;}
        for(auto& constraint:rotated_radius_fixture.constraints)if(constraint.geometry_id=="sketch_axis:x")constraint.geometry_id="sketch_axis:y";
        verify_supported_tangent_radius(rotated_radius_fixture);
        auto fixed_contact_fixture=radius_fixture;
        const auto left=std::ranges::find_if(fixed_contact_fixture.arcs,[&](const auto& arc){return arc.id==left_arc;});
        const auto contact_id=left->start_point_id;fixed_contact_fixture.find_point(contact_id)->fixed=true;
        require(fixed_contact_fixture.set_dimension_value(fixed_contact_fixture.dimensions.back().id,20.),"Fixed tangent contact prevented a feasible line-circle intersection");
        const auto* contact=fixed_contact_fixture.find_point(contact_id);
        require(std::abs(contact->x)<1e-7&&std::abs(contact->y-outer_radius)<1e-7&&fixed_contact_fixture.solve().maximum_residual<1e-7,"Radius edit moved the fixed tangent contact");
        const auto fixed_before=fixed_contact_fixture.serialized();
        require(!fixed_contact_fixture.set_dimension_value(fixed_contact_fixture.dimensions.back().id,12.)&&fixed_contact_fixture.serialized()==fixed_before,"Infeasible tangent radius edit was not rejected atomically");
        auto equal_outer_radii=radius_fixture;
        static_cast<void>(equal_outer_radii.add_equal_radius_constraint(right_arc,left_arc));
        verify_supported_tangent_radius(equal_outer_radii);
        if(const auto* fixture=std::getenv("ZIMA_VERIFY_RADIUS_SKETCH")) {
            std::ifstream input(fixture);const std::string data{std::istreambuf_iterator<char>(input),{}};
            verify_supported_tangent_radius(zima::sketcher::Sketch::from_serialized(data));
            std::cout<<"Saved R15.050 Sketch radius edits passed\n";
        }
        }
        {
            // Four tangent contacts: changing centre spacing must preserve
            // the same feasible slot geometry as dragging its circle centre.
            auto slot=zima::sketcher::Sketch::create_default();
            constexpr double spacing=19.448732460774778;
            const auto left=slot.add_circle(0,0,5),right=slot.add_circle(spacing,0,5);
            const auto a=slot.add_arc(0,0,0,10,0,-10);
            const auto b=slot.add_arc(spacing,0,spacing,-10,spacing,10);
            const auto bottom=slot.add_segment(0,-10,spacing,-10);
            const auto top=slot.add_segment(0,10,spacing,10);
            const auto first=slot.circles[0].center_point_id,second=slot.circles[1].center_point_id;
            static_cast<void>(slot.add_point_reference_constraint(first,"sketch_origin"));
            static_cast<void>(slot.add_point_on_line_constraint(second,"sketch_axis:x"));
            static_cast<void>(slot.add_equal_radius_constraint(left,right));
            static_cast<void>(slot.add_equal_radius_constraint(a,b));
            for(const auto& arm:{bottom,top})for(const auto& arc:{a,b})
                static_cast<void>(slot.add_tangent_constraint(arc,arm));
            slot.apply_dimension(slot.create_circle_diameter_dimension(left));
            slot.apply_dimension(slot.create_arc_radius_dimension(a));
            const auto length=slot.create_point_dimension(first,second,DimensionKind::DistanceX);
            slot.apply_dimension(length);
            for(double target:{12.,20.,35.}) {
                auto edited=slot;
                require(edited.set_dimension_value(length.id,target),"Four-tangent slot rejected centre spacing edit (19.449 mm)");
                require(std::abs(edited.find_point(second)->x-edited.find_point(first)->x-target)<1e-7&&edited.solve().maximum_residual<1e-7,"Slot spacing edit violated its dimension or tangent constraints");
                require(edited.constraints==slot.constraints,"Slot spacing edit removed a constraint");
            }
        }
        std::set<std::string> generated_ids;
        for (int index = 0; index < 1024; ++index) {
            generated_ids.insert(
                zima::sketcher::Sketch::create_point(index, index).id);
        }
        require(generated_ids.size() == 1024,
                "Rapid Sketch ID generation produced a collision");
        for (const auto plane : {zima::sketcher::SketchPlane::XY,
                                 zima::sketcher::SketchPlane::XZ,
                                 zima::sketcher::SketchPlane::YZ}) {
            for (const double normal_displacement : {-7.25, 4.5}) {
                auto original_plane = zima::sketcher::Sketch::create_default();
                original_plane.plane = plane;
                original_plane.plane_offset = 3.0;
                original_plane.refresh_default_frame();
                auto moved_plane = original_plane;
                moved_plane.plane_offset +=
                    zima::sketcher::plane_offset_delta_for_normal_displacement(
                        plane, normal_displacement);
                moved_plane.refresh_default_frame();
                const zima::kernel::Vec3 movement{
                    moved_plane.resolved_origin.x - original_plane.resolved_origin.x,
                    moved_plane.resolved_origin.y - original_plane.resolved_origin.y,
                    moved_plane.resolved_origin.z - original_plane.resolved_origin.z};
                const double movement_along_normal =
                    movement.x * original_plane.resolved_normal.x +
                    movement.y * original_plane.resolved_normal.y +
                    movement.z * original_plane.resolved_normal.z;
                require(std::abs(movement_along_normal - normal_displacement) < 1.0e-9,
                        "Plane-offset drag moved opposite to the Sketch normal");
            }
        }
        require(zima::sketcher::classify_linear_dimension(
                    {0.0, 0.0}, {10.0, 6.0}, {5.0, 3.0}) ==
                    DimensionKind::Distance,
                "cursor inside point bounds did not select aligned distance");
        require(zima::sketcher::classify_linear_dimension(
                    {0.0, 0.0}, {10.0, 6.0}, {5.0, 12.0}) ==
                    DimensionKind::DistanceX,
                "cursor above point bounds did not select horizontal distance");
        require(zima::sketcher::classify_linear_dimension(
                    {0.0, 0.0}, {10.0, 6.0}, {18.0, 3.0}) ==
                    DimensionKind::DistanceY,
                "cursor beside point bounds did not select vertical distance");
        require(zima::sketcher::classify_linear_dimension(
                    {0.0, 0.0}, {10.0, 6.0}, {10.2, 12.0}) ==
                    DimensionKind::DistanceX &&
                zima::sketcher::classify_linear_dimension(
                    {0.0, 0.0}, {10.0, 6.0}, {18.0, 6.2}) ==
                    DimensionKind::DistanceY,
                "linear dimension boundary tolerance did not stabilize axis zones");
        for (const auto cursor : {std::array{-20.0, -30.0},
                                  std::array{20.0, 30.0},
                                  std::array{0.0, 5.0}}) {
            require(zima::sketcher::classify_linear_dimension(
                        {0.0, 0.0}, {0.0, 10.0}, cursor) == DimensionKind::DistanceY,
                    "vertical segment selected its zero horizontal projection");
            require(zima::sketcher::classify_linear_dimension(
                        {0.0, 0.0}, {10.0, 0.0}, cursor) == DimensionKind::DistanceX,
                    "horizontal segment selected its zero vertical projection");
        }
        auto sketch = zima::sketcher::Sketch::create_default();
        auto first = zima::sketcher::Sketch::create_point(0.0, 0.0);
        auto second = zima::sketcher::Sketch::create_point(13.0, 4.0);
        first.fixed = true;
        const auto first_id = first.id;
        const auto second_id = second.id;
        sketch.points.push_back(first);
        sketch.points.push_back(second);
        auto initial_segment = zima::sketcher::Sketch::create_segment(first_id, second_id);
        const auto initial_segment_id = initial_segment.id;
        sketch.segments.push_back(std::move(initial_segment));
        sketch.constraints.push_back({"horizontal", zima::sketcher::ConstraintKind::Horizontal,
            first_id, second_id, false, initial_segment_id});
        zima::sketcher::SketchDimension initial_dimension{
            "length", zima::sketcher::DimensionKind::DistanceX,
            first_id, second_id, 20.0, true, false, 10.0, 30.0};
        initial_dimension.geometry_id = initial_segment_id;
        sketch.dimensions.push_back(std::move(initial_dimension));
        const auto solved = sketch.solve();
        require(solved.status == zima::sketcher::SolveStatus::Solved &&
                    std::abs(sketch.points.back().x - 20.0) < 1.0e-7 &&
                    std::abs(sketch.points.back().y) < 1.0e-7,
                "Horizontal dimension did not solve deterministically");
        const auto solved_serialization = sketch.serialized();
        const auto repeated_solve = sketch.solve();
        require(repeated_solve.status == solved.status &&
                    repeated_solve.remaining_degrees_of_freedom ==
                        solved.remaining_degrees_of_freedom &&
                    sketch.serialized() == solved_serialization,
                "Read-only repeated DOF solve changed the exact Sketch state");
        require(!sketch.set_dimension_value("length", 35.0) &&
                    sketch.set_dimension_value("length", 25.0),
                "Absolute dimension limits did not reject an out-of-range edit");
        require(sketch.solve().status == zima::sketcher::SolveStatus::Solved &&
                    std::abs(sketch.points.back().x - 25.0) < 1.0e-7,
                "Edited dimension did not drive sketch geometry");
        sketch.dimensions.front().locked = true;
        require(sketch.set_dimension_value("length", 20.0) &&
                    std::abs(sketch.points.back().x - 20.0) < 1.0e-7 &&
                    sketch.solve().status == zima::sketcher::SolveStatus::Solved,
                "Locked driving dimension rejected an intentional numeric edit");
        auto bypass_attempt = sketch.dimensions.front();
        bypass_attempt.value = 22.0;
        sketch.apply_dimension(std::move(bypass_attempt));
        require(std::abs(sketch.points.back().x - 22.0) < 1.0e-7,
                "Locked driving dimension Properties edit did not drive geometry");
        require(sketch.set_dimension_value("length", 25.0),
                "Locked dimension could not be restored by a numeric edit");
        const auto path = std::filesystem::temp_directory_path() /
            "zima-cad-cpp-sketch-contract.zcs.json";
        sketch.save(path);
        const auto loaded = zima::sketcher::Sketch::load(path);
        std::filesystem::remove(path);
        require(loaded.id == sketch.id && loaded.points == sketch.points &&
                    loaded.segments == sketch.segments &&
                    loaded.constraints == sketch.constraints &&
                    loaded.dimensions == sketch.dimensions,
                "Sketch did not round-trip its stable graph and limits");
        auto unlocked = loaded;
        auto unlocked_dimension = unlocked.dimensions.front();
        unlocked_dimension.locked = false;
        unlocked.apply_dimension(std::move(unlocked_dimension));
        require(unlocked.set_dimension_value("length", 20.0) &&
                    std::abs(unlocked.points.back().x - 20.0) < 1.0e-7,
                "Explicitly unlocked driving dimension remained immutable");
        const auto mesh = sketch.viewer_mesh();
        require(mesh.triangles.empty() && mesh.edges.size() == 1 &&
                    mesh.points.size() >= 4 && mesh.axes.size() == 2 &&
                    mesh.dimensions.size() == 1 &&
                    std::any_of(mesh.points.begin(), mesh.points.end(),
                        [&](const auto& point) {
                            return point.reference.owner_id == sketch.id &&
                                point.reference.semantic_key ==
                                    "external_point:sketch_origin" &&
                                point.always_visible;
                        }) &&
                    mesh.edges.front().reference.owner_id == sketch.id &&
                    mesh.edges.front().reference.semantic_key.rfind("segment:", 0) == 0 &&
                    mesh.edges.front().overlay,
                "Sketch viewer packet lost stable point/segment ownership");
        const auto origin_candidates = zima::viewer::filter_candidates(
            zima::viewer::ordered_viewer_candidates(
                mesh, {0.0, 0.0, 10.0}, {0.0, 0.0, -1.0}, 0.2),
            {zima::viewer::CandidateKind::SketchExternalReference});
        require(std::any_of(origin_candidates.begin(), origin_candidates.end(),
                    [](const auto& candidate) {
                        return candidate.semantic_key ==
                            "external_point:sketch_origin";
                    }),
                "Sketch origin was not offered through the common candidate list");
        const auto distant_axis_candidates = zima::viewer::filter_candidates(
            zima::viewer::ordered_viewer_candidates(
                mesh, {5000.0, 0.0, 10.0}, {0.0, 0.0, -1.0}, 0.2),
            {zima::viewer::CandidateKind::SketchAxis});
        require(std::any_of(distant_axis_candidates.begin(),
                    distant_axis_candidates.end(), [](const auto& candidate) {
                        return candidate.semantic_key == "sketch_axis:x";
                    }),
                "Sketch base axis was drawn as infinite but remained finitely pickable");
        require(std::any_of(origin_candidates.begin(), origin_candidates.end(),
                    [](const auto& candidate) {
                        return candidate.semantic_key ==
                            "sketch_intersection:sketch_axis:x||sketch_axis:y";
                    }),
                "Sketch axis crossing was not offered as an intersection candidate");
        const auto midpoint_candidates = zima::viewer::filter_candidates(
            zima::viewer::ordered_viewer_candidates(
                mesh, {12.5, 0.0, 10.0}, {0.0, 0.0, -1.0}, 0.2),
            {zima::viewer::CandidateKind::SketchExternalReference});
        require(std::any_of(midpoint_candidates.begin(), midpoint_candidates.end(),
                    [&](const auto& candidate) {
                        return candidate.semantic_key ==
                            "sketch_midpoint:" + initial_segment_id;
                    }),
                "Segment midpoint was not offered as a stable placement candidate");
        {
            using namespace zima::sketcher;
            auto outline=Sketch::create_default();
            auto source=Sketch::create_external_reference(ExternalReferenceKind::Face);
            source.source_document_id="outline-source";
            source.source_owner_id="flange";
            source.source_semantic_key="sketch-outline:positive:flange-edge";
            source.cached_paths={{{10,20},{30,20}}};
            const auto source_id=source.id;
            outline.add_external_reference(source);
            auto restored=Sketch::from_serialized(outline.serialized());
            require(restored.external_references.size()==4,
                "Persisted finite face outline did not restore its endpoint contacts");
            const auto start=std::ranges::find(restored.external_references,
                ExternalReferenceKind::EdgeStart,&SketchExternalReference::kind);
            require(start!=restored.external_references.end()&&
                    start->id==source_id+":endpoint:start"&&
                    std::ranges::any_of(restored.viewer_mesh().points,[&](const auto& point) {
                        return point.reference.semantic_key=="external_point:"+start->id;
                    }),
                "Restored face-outline endpoint has no stable pickable cross");
            const auto start_id=start->id;
            const auto segment=restored.add_segment(10,20,40,20);
            const auto& line=*std::ranges::find(restored.segments,segment,&SketchSegment::id);
            const auto first_point=line.first_point_id;
            const auto second_point=line.second_point_id;
            require(std::ranges::any_of(restored.constraints,[&](const auto& constraint) {
                    return constraint.kind==ConstraintKind::PointReference&&
                        constraint.first_point_id==first_point&&
                        constraint.second_point_id==start_id;
                }),
                "Face-outline endpoint did not create its native point contact");
            static_cast<void>(restored.add_segment_constraint(
                segment,ConstraintKind::Horizontal));
            require(restored.move_point(second_point,50,27)&&
                    std::abs(restored.find_point(second_point)->x-50)<1e-8&&
                    std::abs(restored.find_point(second_point)->y-20)<1e-8,
                "Face-outline endpoint contact blocked the remaining segment freedom");
            auto length=restored.create_segment_dimension(segment);
            length.locked=true;restored.apply_dimension(length);
            for(const double value:{35.,25.,40.})
                require(restored.set_dimension_value(length.id,value)&&
                        std::abs(restored.find_point(second_point)->x-(10+value))<1e-8,
                    "Face-outline endpoint contact lost a successive length edit");
            const auto fixed=restored.serialized();
            require(!restored.move_point(second_point,80,30)&&
                    restored.serialized()==fixed,
                "Fully constrained face-outline endpoint escaped during drag");
            auto reopened=Sketch::from_serialized(fixed);
            require(reopened.external_references==restored.external_references&&
                    reopened.solve().status!=SolveStatus::Conflicting,
                "Face-outline endpoint identity or equations changed on reopen");
        }
        auto origin_bound = zima::sketcher::Sketch::create_default();
        const auto origin_bound_point = origin_bound.add_point(3.0, 4.0);
        static_cast<void>(origin_bound.add_point_reference_constraint(
            origin_bound_point, "sketch_origin"));
        require(std::abs(origin_bound.find_point(origin_bound_point)->x) < 1.0e-9 &&
                    std::abs(origin_bound.find_point(origin_bound_point)->y) < 1.0e-9,
                "Coincident did not bind a native point to the local Sketch origin");
        auto crossing_bound = zima::sketcher::Sketch::create_default();
        const auto diagonal_a = crossing_bound.add_segment(-5.0, -5.0, 5.0, 5.0);
        const auto diagonal_b = crossing_bound.add_segment(-5.0, 5.0, 5.0, -5.0);
        const auto crossing_point = crossing_bound.add_point(1.0, 2.0);
        static_cast<void>(crossing_bound.add_point_on_line_constraint(
            crossing_point, diagonal_a));
        static_cast<void>(crossing_bound.add_point_on_line_constraint(
            crossing_point, diagonal_b));
        require(std::abs(crossing_bound.find_point(crossing_point)->x) < 1.0e-8 &&
                    std::abs(crossing_bound.find_point(crossing_point)->y) < 1.0e-8,
                "Two persisted PointOnLine relations did not bind an intersection");
        auto asymmetric_crossing = zima::sketcher::Sketch::create_default();
        {
            using namespace zima::sketcher;
            for(const auto kind:{ExternalReferenceKind::Edge,ExternalReferenceKind::Axis,ExternalReferenceKind::Face}) {
                auto projected=Sketch::create_default();
                auto a=Sketch::create_external_reference(kind),b=Sketch::create_external_reference(kind);
                a.source_document_id=b.source_document_id="source";
                a.source_owner_id="first";b.source_owner_id="second";a.source_semantic_key=b.source_semantic_key="geometry";
                a.cached_points={{2,1},{8,7}};b.cached_points={{1,6},{9,2}};
                a.infinite=b.infinite=kind!=ExternalReferenceKind::Edge;
                projected.add_external_reference(a);projected.add_external_reference(b);
                const auto key="sketch_intersection:"+a.id+"||"+b.id;
                const auto mesh=projected.viewer_mesh();
                require(std::ranges::any_of(mesh.points,[&](const auto& p){return p.reference.semantic_key==key&&std::hypot(p.position.x-5,p.position.y-4)<1e-9;}),"External reference crossing was not published to the common picker");
                const auto point=projected.add_point(5,4);
                static_cast<void>(projected.add_point_on_line_constraint(point,a.id));
                static_cast<void>(projected.add_point_on_line_constraint(point,b.id));
                auto reopened=Sketch::from_serialized(projected.serialized());
                require(reopened.constraints==projected.constraints&&std::ranges::any_of(reopened.viewer_mesh().constraint_markers,[](const auto& m){return m.label=="CC";}),"CC references/marker did not survive persistence");
                reopened.external_references[0].broken=true;
                require(std::ranges::none_of(reopened.viewer_mesh().points,[&](const auto& p){return p.reference.semantic_key==key;}),"Broken external reference remained offered for CC");
            }
        }
        const auto asymmetric_first =
            asymmetric_crossing.add_segment(2.0, 1.0, 8.0, 7.0);
        const auto asymmetric_second =
            asymmetric_crossing.add_segment(1.0, 6.0, 9.0, 2.0);
        const auto asymmetric_mesh = asymmetric_crossing.viewer_mesh();
        const auto asymmetric_key = "sketch_intersection:" + asymmetric_first +
            "||" + asymmetric_second;
        const auto asymmetric_marker = std::find_if(
            asymmetric_mesh.points.begin(), asymmetric_mesh.points.end(),
            [&](const auto& point) {
                return point.reference.semantic_key == asymmetric_key;
            });
        require(asymmetric_marker != asymmetric_mesh.points.end() &&
                    std::abs(asymmetric_marker->position.x - 5.0) < 1.0e-9 &&
                    std::abs(asymmetric_marker->position.y - 4.0) < 1.0e-9,
                "Asymmetric finite-line intersection used an invalid parameter");
        const auto candidates = zima::viewer::filter_candidates(
            zima::viewer::ordered_viewer_candidates(
                mesh, {12.5, 0.0, 10.0}, {0.0, 0.0, -1.0}, 0.2),
            {zima::viewer::CandidateKind::SketchSegment});
        require(candidates.size() == 1 && candidates.front().owner_id == sketch.id,
                "Sketch edge did not use the common viewer candidate list");
        const auto axis_candidates = zima::viewer::filter_candidates(
            zima::viewer::ordered_viewer_candidates(
                mesh, {12.5, 0.0, 10.0}, {0.0, 0.0, -1.0}, 0.2),
            {zima::viewer::CandidateKind::SketchAxis});
        require(axis_candidates.size() == 1 &&
                    axis_candidates.front().semantic_key == "sketch_axis:x",
                "Sketch base axis did not use its dedicated selection contract");
        const auto dimension_candidates = zima::viewer::filter_candidates(
            zima::viewer::ordered_viewer_candidates(
                mesh, {12.5, 5.0, 10.0}, {0.0, 0.0, -1.0}, 0.25),
            {zima::viewer::CandidateKind::Dimension});
        require(dimension_candidates.size() == 1 &&
                    dimension_candidates.front().semantic_key == "dimension:length",
                "Sketch dimension did not join the common viewer candidate list");

        auto text_sketch = zima::sketcher::Sketch::create_default();
        auto text = zima::sketcher::Sketch::create_text();
        text.id="field1:text";
        text.modeling_geometry=false;
        require(zima::sketcher::text_id_from_viewer_key("text:field1:text:yellow")==text.id &&
                zima::sketcher::text_id_from_viewer_key("text:field1:text")==text.id &&
                zima::sketcher::text_id_from_viewer_key("text:field1:text:red")==text.id,
                "Old title-block text identity was truncated at a colon");
        text.value = "ZIMA";
        text.anchor_x = 2.0;
        text.anchor_y = 3.0;
        text.height = 5.0;
        text.horizontal = zima::sketcher::TextHorizontalAlignment::Center;
        text.vertical = zima::sketcher::TextVerticalAlignment::Middle;
        text.angle_degrees = 15.0;
        text.flipped = true;
        text.color = zima::sketcher::SketchTextColor::Yellow;
        text.contours = {{{2.0, 3.0}, {7.0, 3.0}, {7.0, 8.0}, {2.0, 8.0}}};
        const auto text_id = text.id;
        text_sketch.add_text(text);
        const auto loaded_text = zima::sketcher::Sketch::from_serialized(
            text_sketch.serialized());
        require(loaded_text.texts == text_sketch.texts,
                "Semantic Sketch text and its persisted outline did not round-trip");
        const auto text_mesh = text_sketch.viewer_mesh();
        require(text_mesh.edges.size() == 1 && text_mesh.edges.front().filled_text &&
                    text_mesh.edges.front().points.size() == 5 &&
                    text_mesh.edges.front().points.front().x ==
                        text_mesh.edges.front().points.back().x &&
                    text_mesh.edges.front().reference.semantic_key ==
                        "text:" + text_id + ":yellow",
                "Sketch text did not expose its closed persisted viewer outline");
        const auto text_candidates = zima::viewer::filter_candidates(
            zima::viewer::ordered_viewer_candidates(
                text_mesh, {4.0, 3.0, 10.0}, {0.0, 0.0, -1.0}, 0.2),
            {zima::viewer::CandidateKind::SketchText});
        require(text_candidates.size() == 1 &&
                    text_candidates.front().owner_id == text_sketch.id &&
                    text_candidates.front().semantic_key ==
                        "text:" + text_id + ":yellow",
                "Sketch text did not use the common ordered viewer candidate list");
        auto edited_text = text_sketch.texts.front();
        edited_text.value = "CAD";
        edited_text.contours = {{{2.0, 3.0}, {8.0, 3.0}, {8.0, 8.0}, {2.0, 8.0}}};
        text_sketch.update_text(edited_text);
        const auto before_invalid_text = text_sketch.serialized();
        bool invalid_text_rejected = false;
        try {
            edited_text.contours.clear();
            text_sketch.update_text(std::move(edited_text));
        } catch (const std::runtime_error&) {
            invalid_text_rejected = true;
        }
        require(invalid_text_rejected &&
                    text_sketch.serialized() == before_invalid_text,
                "Invalid Sketch text edit partially changed the persisted model");
        text_sketch.remove_geometry(text_id);
        require(text_sketch.texts.empty(),
                "Sketch text was not removed through the common geometry operation");

        auto external_edge = zima::sketcher::Sketch::create_external_reference(
            zima::sketcher::ExternalReferenceKind::Edge);
        external_edge.source_document_id = "part-source";
        external_edge.source_owner_id = "container-source";
        external_edge.source_semantic_key = "edge:stable-source";
        external_edge.cached_points = {{2.0, 3.0}, {7.0, 3.0}};
        const auto external_edge_id = external_edge.id;
        text_sketch.add_external_reference(external_edge);
        auto external_point = zima::sketcher::Sketch::create_external_reference(
            zima::sketcher::ExternalReferenceKind::Point);
        external_point.source_document_id = "part-source";
        external_point.source_owner_id = "container-source";
        external_point.source_semantic_key = "vertex:stable-source";
        external_point.cached_points = {{2.0, 3.0}};
        const auto external_point_id = external_point.id;
        text_sketch.add_external_reference(external_point);
        auto external_snap_sketch = zima::sketcher::Sketch::create_default();
        external_snap_sketch.add_external_reference(external_point);
        const auto snapped_segment = external_snap_sketch.add_segment(
            2.0005, 3.0005, 8.0, 3.0, 1.0e-3);
        const auto& snapped_geometry = external_snap_sketch.segments.front();
        require(snapped_geometry.id == snapped_segment &&
                    external_snap_sketch.find_point(
                        snapped_geometry.first_point_id)->x == 2.0 &&
                    external_snap_sketch.find_point(
                        snapped_geometry.first_point_id)->y == 3.0 &&
                    std::any_of(external_snap_sketch.constraints.begin(),
                        external_snap_sketch.constraints.end(), [&](const auto& value) {
                            return value.kind ==
                                    zima::sketcher::ConstraintKind::PointReference &&
                                value.first_point_id ==
                                    snapped_geometry.first_point_id &&
                                value.second_point_id == external_point_id;
                        }),
                "Segment endpoint did not snap and bind to persisted external point");
        const auto snapped_circle = external_snap_sketch.add_circle(
            2.0005, 3.0005, 4.0, false, 1.0e-3);
        const auto snapped_circle_geometry = std::find_if(
            external_snap_sketch.circles.begin(),
            external_snap_sketch.circles.end(), [&](const auto& value) {
                return value.id == snapped_circle;
            });
        require(snapped_circle_geometry != external_snap_sketch.circles.end() &&
                    external_snap_sketch.find_point(
                        snapped_circle_geometry->center_point_id)->x == 2.0 &&
                    std::any_of(external_snap_sketch.constraints.begin(),
                        external_snap_sketch.constraints.end(), [&](const auto& value) {
                            return value.kind ==
                                    zima::sketcher::ConstraintKind::PointReference &&
                                value.first_point_id ==
                                    snapped_circle_geometry->center_point_id &&
                                value.second_point_id == external_point_id;
                        }),
                "Curve control point did not snap and bind to external point");
        const auto externally_coincident_point = text_sketch.add_point(20.0, 20.0);
        static_cast<void>(text_sketch.add_point_reference_constraint(
            externally_coincident_point, external_point_id));
        require(text_sketch.find_point(externally_coincident_point)->x == 2.0 &&
                    text_sketch.find_point(externally_coincident_point)->y == 3.0,
                "Coincident constraint did not treat external point as fixed input");
        const auto externally_dimensioned_point = text_sketch.add_point(12.0, 3.0);
        auto external_dimension = text_sketch.create_point_dimension(
            externally_dimensioned_point, external_point_id);
        external_dimension.value = 5.0;
        text_sketch.apply_dimension(external_dimension);
        require(std::abs(std::hypot(
                    text_sketch.find_point(externally_dimensioned_point)->x - 2.0,
                    text_sketch.find_point(externally_dimensioned_point)->y - 3.0) - 5.0) <
                    1.0e-8,
                "Distance dimension did not use external point as read-only datum");
        auto external_axis = zima::sketcher::Sketch::create_external_reference(
            zima::sketcher::ExternalReferenceKind::Axis);
        external_axis.source_document_id = "part-source";
        external_axis.source_owner_id = "container-source";
        external_axis.source_semantic_key = "axis:stable-source";
        external_axis.cached_points = {{-10.0, 8.0}, {10.0, 8.0}};
        const auto external_axis_id = external_axis.id;
        text_sketch.add_external_reference(external_axis);
        auto external_face = zima::sketcher::Sketch::create_external_reference(
            zima::sketcher::ExternalReferenceKind::Face);
        external_face.source_document_id = "part-source";
        external_face.source_owner_id = "container-source";
        external_face.source_semantic_key = "face:stable-source";
        external_face.cached_points = {{2.0, -1.0}, {2.0, 1.0}};
        external_face.infinite = true;
        const auto external_face_id = external_face.id;
        text_sketch.add_external_reference(external_face);
        const auto external_face_boundary_point = text_sketch.add_point(1.0, 1.0);
        static_cast<void>(text_sketch.add_point_on_line_constraint(
            external_face_boundary_point, external_face_id));
        const auto* face_boundary = text_sketch.find_point(
            external_face_boundary_point);
        require(face_boundary != nullptr &&
                    std::abs(face_boundary->x - 2.0) < 1.0e-8,
                "Point-on-line did not use the external Face intersection line");
        auto external_roundtrip = zima::sketcher::Sketch::from_serialized(
            text_sketch.serialized());
        require(external_roundtrip.external_references ==
                    text_sketch.external_references &&
                    external_roundtrip.constraints == text_sketch.constraints &&
                    external_roundtrip.dimensions == text_sketch.dimensions &&
                    external_roundtrip.points == text_sketch.points &&
                    external_roundtrip.solve().status !=
                        zima::sketcher::SolveStatus::Conflicting,
                "Persisted external references, constraints, or dimensions did not round-trip");
        auto removed_external_relations = external_roundtrip;
        const auto removed_constraint_id =
            removed_external_relations.constraints.front().id;
        const auto removed_dimension_id =
            removed_external_relations.dimensions.front().id;
        removed_external_relations.remove_constraint(removed_constraint_id);
        removed_external_relations.remove_dimension(removed_dimension_id);
        require(std::none_of(removed_external_relations.constraints.begin(),
                    removed_external_relations.constraints.end(), [&](const auto& value) {
                        return value.id == removed_constraint_id;
                    }) &&
                    std::none_of(removed_external_relations.dimensions.begin(),
                        removed_external_relations.dimensions.end(), [&](const auto& value) {
                            return value.id == removed_dimension_id;
                        }) &&
                    removed_external_relations.solve().status !=
                        zima::sketcher::SolveStatus::Invalid,
                "Independent external constraint or dimension removal failed");
        auto contextual_sketch = zima::sketcher::Sketch::create_default();
        auto contextual_reference = zima::sketcher::Sketch::create_external_reference(
            zima::sketcher::ExternalReferenceKind::Edge);
        contextual_reference.source_document_id = "context-source-part";
        contextual_reference.source_owner_id = "context-source-owner";
        contextual_reference.source_semantic_key = "edge:context-source";
        contextual_reference.source_instance_path = "3:src";
        contextual_reference.context_assembly_document_id = "context-assembly";
        contextual_reference.context_instance_path = "3:dep";
        contextual_reference.cached_points = {{1.0, 2.0}, {4.0, 2.0}};
        contextual_sketch.add_external_reference(contextual_reference);
        require(zima::sketcher::Sketch::from_serialized(
                    contextual_sketch.serialized()).external_references ==
                    contextual_sketch.external_references,
                "Contextual occurrence identity did not survive Sketch save/load");
        auto external_direction_sketch = zima::sketcher::Sketch::create_default();
        auto external_direction = zima::sketcher::Sketch::create_external_reference(
            zima::sketcher::ExternalReferenceKind::Edge);
        external_direction.source_document_id = "direction-source";
        external_direction.source_owner_id = "direction-owner";
        external_direction.source_semantic_key = "edge:direction";
        external_direction.cached_points = {{-5.0, 0.0}, {5.0, 0.0}};
        const auto external_direction_id = external_direction.id;
        external_direction_sketch.add_external_reference(external_direction);
        const auto external_profile_segment =
            external_direction_sketch.add_external_profile_geometry(
                external_direction_id);
        require(external_direction_sketch.segments.size() == 1 &&
                    external_direction_sketch.segments.front().id ==
                        external_profile_segment &&
                    external_direction_sketch.import_blocks.empty() &&
                    external_direction_sketch.external_references.size() == 4 &&
                    external_direction_sketch.constraints.size() == 4,
                "Projected external line did not create linked profile geometry");
        const auto linked_first_point =
            external_direction_sketch.segments.front().first_point_id;
        require(!external_direction_sketch.move_point(
                    linked_first_point, 100.0, 100.0),
                "Externally linked profile point was not read-only");
        auto external_circle_sketch = zima::sketcher::Sketch::create_default();
        auto external_circle = zima::sketcher::Sketch::create_external_reference(
            zima::sketcher::ExternalReferenceKind::Edge);
        external_circle.source_document_id = "circle-source";
        external_circle.source_owner_id = "circle-owner";
        external_circle.source_semantic_key = "edge:circle";
        for (int sample = 0; sample <= 32; ++sample) {
            const double angle = 2.0*std::numbers::pi*sample/32.0;
            external_circle.cached_points.push_back(
                {3.0+7.0*std::cos(angle), -2.0+7.0*std::sin(angle)});
        }
        const auto external_circle_id = external_circle.id;
        external_circle_sketch.add_external_reference(external_circle);
        const auto linked_circle =
            external_circle_sketch.add_external_profile_geometry(
                external_circle_id);
        require(external_circle_sketch.circles.size() == 1 &&
                    external_circle_sketch.circles.front().id == linked_circle &&
                    external_circle_sketch.bsplines.empty() &&
                    external_circle_sketch.segments.empty(),
                "Projected external circle was decomposed instead of restored "
                "as one analytic circle");
        auto external_equal_sketch = zima::sketcher::Sketch::create_default();
        external_equal_sketch.add_external_reference(external_circle);
        const auto driven_external_circle =
            external_equal_sketch.add_circle(20.0, 0.0, 6.5);
        static_cast<void>(external_equal_sketch.add_equal_radius_constraint(
            external_circle_id, driven_external_circle));
        require(std::abs(external_equal_sketch.circles.front().radius-7.0) < 1.0e-6,
                "A native circle could not inherit equality from an external circle");
        auto external_ellipse_sketch = zima::sketcher::Sketch::create_default();
        auto external_ellipse = zima::sketcher::Sketch::create_external_reference(
            zima::sketcher::ExternalReferenceKind::Edge);
        external_ellipse.source_document_id = "ellipse-source";
        external_ellipse.source_owner_id = "ellipse-owner";
        external_ellipse.source_semantic_key = "edge:ellipse";
        constexpr double ellipse_rotation = 0.37;
        for (int sample = 0; sample <= 32; ++sample) {
            const double angle = 2.0*std::numbers::pi*sample/32.0;
            const double u = 9.0*std::cos(angle);
            const double v = 4.0*std::sin(angle);
            external_ellipse.cached_points.push_back({
                2.0+u*std::cos(ellipse_rotation)-v*std::sin(ellipse_rotation),
                5.0+u*std::sin(ellipse_rotation)+v*std::cos(ellipse_rotation)});
        }
        const auto external_ellipse_id = external_ellipse.id;
        external_ellipse_sketch.add_external_reference(external_ellipse);
        const auto linked_ellipse =
            external_ellipse_sketch.add_external_profile_geometry(
                external_ellipse_id);
        require(external_ellipse_sketch.ellipses.size() == 1 &&
                    external_ellipse_sketch.ellipses.front().id == linked_ellipse &&
                    external_ellipse_sketch.bsplines.empty(),
                "Projected external ellipse was decomposed instead of restored "
                "as one analytic ellipse");
        auto removed_linked_reference = external_direction_sketch;
        removed_linked_reference.remove_geometry(external_direction_id);
        require(removed_linked_reference.external_references.empty() &&
                    removed_linked_reference.import_blocks.empty() &&
                    removed_linked_reference.segments == external_direction_sketch.segments &&
                    removed_linked_reference.points == external_direction_sketch.points,
                "Deleting an external reference removed or changed its own profile geometry");
        const auto perpendicular_segment = external_direction_sketch.add_segment(
            0.0, 0.0, 2.0, 5.0);
        static_cast<void>(external_direction_sketch.add_segment_pair_constraint(
            external_direction_id, perpendicular_segment,
            zima::sketcher::ConstraintKind::Perpendicular));
        const auto point_on_external_line = external_direction_sketch.add_point(
            3.0, 4.0);
        static_cast<void>(external_direction_sketch.add_point_on_line_constraint(
            point_on_external_line, external_direction_id));
        const auto perpendicular_geometry = std::find_if(
            external_direction_sketch.segments.begin(),
            external_direction_sketch.segments.end(), [&](const auto& value) {
                return value.id == perpendicular_segment;
            });
        const auto perpendicular_first = external_direction_sketch.find_point(
            perpendicular_geometry->first_point_id);
        const auto perpendicular_second = external_direction_sketch.find_point(
            perpendicular_geometry->second_point_id);
        require(std::abs(perpendicular_second->x - perpendicular_first->x) < 1.0e-8,
                "External edge did not act as fixed direction for Perpendicular");
        auto origin_axis_direction = zima::sketcher::Sketch::create_default();
        const auto axis_driven = origin_axis_direction.add_segment(
            2.0, 3.0, 8.0, 7.0);
        static_cast<void>(origin_axis_direction.add_segment_pair_constraint(
            "sketch_axis:x", axis_driven,
            zima::sketcher::ConstraintKind::Perpendicular));
        const auto* axis_driven_first = origin_axis_direction.find_point(
            origin_axis_direction.segments.front().first_point_id);
        const auto* axis_driven_second = origin_axis_direction.find_point(
            origin_axis_direction.segments.front().second_point_id);
        require(std::abs(axis_driven_second->x - axis_driven_first->x) < 1.0e-8 &&
                    zima::sketcher::Sketch::from_serialized(
                        origin_axis_direction.serialized()).constraints ==
                        origin_axis_direction.constraints,
                "Persisted local Sketch axis was not a direction reference");
        require(std::abs(external_direction_sketch.find_point(
                    point_on_external_line)->y) < 1.0e-8,
                "Point-on-line did not project a native point to external edge");
        auto curved_external = zima::sketcher::Sketch::create_external_reference(
            zima::sketcher::ExternalReferenceKind::Edge);
        curved_external.source_document_id = "curved-source";
        curved_external.source_owner_id = "curved-owner";
        curved_external.source_semantic_key = "edge:curved";
        curved_external.cached_points = {{0.0, 0.0}, {5.0, 5.0}, {10.0, 0.0}};
        const auto curved_external_id = curved_external.id;
        external_direction_sketch.add_external_reference(curved_external);
        const auto point_on_external_curve =
            external_direction_sketch.add_point(5.0, 7.0);
        static_cast<void>(external_direction_sketch.add_point_on_line_constraint(
            point_on_external_curve, curved_external_id));
        require(std::abs(external_direction_sketch.find_point(
                    point_on_external_curve)->x - 5.0) < 1.0e-8 &&
                    std::abs(external_direction_sketch.find_point(
                    point_on_external_curve)->y - 5.0) < 1.0e-8 &&
                    external_direction_sketch.move_point(
                        point_on_external_curve, 2.0, 4.0) &&
                    std::abs(external_direction_sketch.find_point(
                        point_on_external_curve)->x - 3.0) < 1.0e-8 &&
                    std::abs(external_direction_sketch.find_point(
                        point_on_external_curve)->y - 3.0) < 1.0e-8,
                "Point-on-line collapsed a curved external edge to its end chord");
        auto native_line_sketch = zima::sketcher::Sketch::create_default();
        const auto native_line = native_line_sketch.add_segment(
            -5.0, 2.0, 5.0, 2.0);
        const auto point_on_native_line = native_line_sketch.add_point(1.0, 7.0);
        static_cast<void>(native_line_sketch.add_point_on_line_constraint(
            point_on_native_line, native_line));
        require(std::abs(native_line_sketch.find_point(
                    point_on_native_line)->y - 2.0) < 1.0e-8,
                "Point-on-line did not project a point to a native Sketch segment");
        const auto point_on_origin_axis = native_line_sketch.add_point(4.0, 9.0);
        static_cast<void>(native_line_sketch.add_point_on_line_constraint(
            point_on_origin_axis, "sketch_axis:x"));
        require(std::abs(native_line_sketch.find_point(
                    point_on_origin_axis)->y) < 1.0e-8,
                "Point-on-line did not support the persisted local Sketch axis");
        require(zima::sketcher::Sketch::from_serialized(
                    native_line_sketch.serialized()).solve().status !=
                    zima::sketcher::SolveStatus::Invalid,
                "Native point-on-line constraint did not survive serialization");
        auto arc_support_sketch = zima::sketcher::Sketch::create_default();
        const auto arc_support = arc_support_sketch.add_arc(
            0.0, 0.0, 10.0, 0.0, 0.0, 10.0);
        const auto point_on_arc = arc_support_sketch.add_point(-5.0, 5.0);
        static_cast<void>(arc_support_sketch.add_point_on_circle_constraint(
            point_on_arc, arc_support));
        require(std::abs(arc_support_sketch.find_point(point_on_arc)->x) < 1.0e-8 &&
                    std::abs(arc_support_sketch.find_point(point_on_arc)->y - 10.0) <
                        1.0e-8,
                "Point-on-arc did not clamp to the persisted arc domain");
        require(arc_support_sketch.move_point(point_on_arc, 4.0, 4.0) &&
                    std::abs(arc_support_sketch.find_point(point_on_arc)->x -
                        std::sqrt(50.0)) < 1.0e-8 &&
                    std::abs(arc_support_sketch.find_point(point_on_arc)->y -
                        std::sqrt(50.0)) < 1.0e-8,
                "Point-on-arc could not slide inside its angular domain");
        const auto support_arc_it = std::find_if(
            arc_support_sketch.arcs.begin(), arc_support_sketch.arcs.end(),
            [&](const auto& value) { return value.id == arc_support; });
        require(support_arc_it != arc_support_sketch.arcs.end() &&
                    arc_support_sketch.move_point(
                        support_arc_it->center_point_id, 2.0, 3.0) &&
                    std::abs(arc_support_sketch.find_point(point_on_arc)->x -
                        (2.0 + std::sqrt(50.0))) < 1.0e-8 &&
                    std::abs(arc_support_sketch.find_point(point_on_arc)->y -
                        (3.0 + std::sqrt(50.0))) < 1.0e-8,
                "Moving an arc center did not carry its point-on-arc dependants");
        auto constrained_curve_centers =
            zima::sketcher::Sketch::create_default();
        const auto centered_arc = constrained_curve_centers.add_arc(
            0.0, 5.0, 5.0, 5.0, 0.0, 10.0);
        const auto centered_arc_it = std::ranges::find_if(
            constrained_curve_centers.arcs, [&](const auto& value) {
                return value.id == centered_arc;
            });
        const auto centered_arc_center = centered_arc_it->center_point_id;
        const auto centered_arc_start = centered_arc_it->start_point_id;
        const auto centered_arc_end = centered_arc_it->end_point_id;
        static_cast<void>(constrained_curve_centers
            .add_point_on_line_constraint(
                centered_arc_center, "sketch_axis:x"));
        require(std::abs(constrained_curve_centers.find_point(
                    centered_arc_center)->y) < 1.0e-8 &&
                    std::abs(constrained_curve_centers.find_point(
                        centered_arc_start)->x - 5.0) < 1.0e-8 &&
                    std::abs(constrained_curve_centers.find_point(
                        centered_arc_start)->y) < 1.0e-8 &&
                    std::abs(constrained_curve_centers.find_point(
                        centered_arc_end)->x) < 1.0e-8 &&
                    std::abs(constrained_curve_centers.find_point(
                        centered_arc_end)->y - 5.0) < 1.0e-8 &&
                    std::abs(constrained_curve_centers.arcs.front().radius -
                        5.0) < 1.0e-8,
                "Constraining an Arc centre to an axis distorted the Arc");
        auto merged_curve_centers = zima::sketcher::Sketch::create_default();
        const auto merged_circle = merged_curve_centers.add_circle(
            10.0, 5.0, 2.0);
        const auto merged_arc = merged_curve_centers.add_arc(
            20.0, 5.0, 25.0, 5.0, 20.0, 10.0);
        const auto center_target_segment = merged_curve_centers.add_segment(
            0.0, 0.0, 5.0, 0.0);
        const auto center_target = std::ranges::find_if(
            merged_curve_centers.segments, [&](const auto& value) {
                return value.id == center_target_segment;
            });
        const auto first_target = center_target->first_point_id;
        const auto second_target = center_target->second_point_id;
        const auto circle_before = std::ranges::find_if(
            merged_curve_centers.circles, [&](const auto& value) {
                return value.id == merged_circle;
            });
        const auto arc_before = std::ranges::find_if(
            merged_curve_centers.arcs, [&](const auto& value) {
                return value.id == merged_arc;
            });
        const auto circle_center_before = circle_before->center_point_id;
        const auto arc_center_before = arc_before->center_point_id;
        static_cast<void>(merged_curve_centers.merge_points(
            first_target, circle_center_before));
        static_cast<void>(merged_curve_centers.merge_points(
            second_target, arc_center_before));
        const auto merged_arc_after = std::ranges::find_if(
            merged_curve_centers.arcs, [&](const auto& value) {
                return value.id == merged_arc;
            });
        require(merged_curve_centers.circles.front().center_point_id ==
                    first_target &&
                    merged_arc_after->center_point_id == second_target &&
                    std::abs(merged_curve_centers.find_point(
                        merged_arc_after->start_point_id)->x - 10.0) < 1.0e-8 &&
                    std::abs(merged_curve_centers.find_point(
                        merged_arc_after->start_point_id)->y) < 1.0e-8 &&
                    std::abs(merged_curve_centers.find_point(
                        merged_arc_after->end_point_id)->x - 5.0) < 1.0e-8 &&
                    std::abs(merged_curve_centers.find_point(
                        merged_arc_after->end_point_id)->y - 5.0) < 1.0e-8 &&
                    merged_curve_centers.solve().status !=
                        zima::sketcher::SolveStatus::Conflicting,
                "Merging a curve centre with a Segment endpoint distorted its curve");
        auto loaded_arc_support = zima::sketcher::Sketch::from_serialized(
            arc_support_sketch.serialized());
        require(loaded_arc_support.constraints == arc_support_sketch.constraints &&
                    loaded_arc_support.solve().status !=
                        zima::sketcher::SolveStatus::Invalid,
                "Point-on-arc relation did not survive persistence");
        auto loaded_external_direction = zima::sketcher::Sketch::from_serialized(
            external_direction_sketch.serialized());
        require(loaded_external_direction.constraints ==
                    external_direction_sketch.constraints &&
                    loaded_external_direction.solve().status !=
                        zima::sketcher::SolveStatus::Conflicting,
                "External direction constraint did not survive serialization");
        zima::kernel::ViewerReferenceGeometry changed_direction;
        changed_direction.edges.push_back({
            {{{0.0, -5.0, 0.0}, {0.0, 5.0, 0.0}}},
            {"direction-owner", "edge:direction", {}}, false, false});
        require(loaded_external_direction.refresh_external_references(
                    "direction-source", changed_direction),
                "Explicit refresh did not update external direction constraint");
        const auto regenerated_geometry = std::find_if(
            loaded_external_direction.segments.begin(),
            loaded_external_direction.segments.end(), [&](const auto& value) {
                return value.id == perpendicular_segment;
            });
        const auto regenerated_first = loaded_external_direction.find_point(
            regenerated_geometry->first_point_id);
        const auto regenerated_second = loaded_external_direction.find_point(
            regenerated_geometry->second_point_id);
        require(std::abs(regenerated_second->y - regenerated_first->y) < 1.0e-8,
                "Explicit refresh did not solve Perpendicular against new direction");
        const auto refreshed_profile = std::find_if(
            loaded_external_direction.segments.begin(),
            loaded_external_direction.segments.end(), [&](const auto& value) {
                return value.id == external_profile_segment;
            });
        require(std::abs(loaded_external_direction.find_point(
                    refreshed_profile->first_point_id)->x) < 1.0e-8 &&
                    std::abs(loaded_external_direction.find_point(
                    refreshed_profile->second_point_id)->x) < 1.0e-8,
                "Linked external profile geometry did not follow reference refresh");
        require(std::abs(loaded_external_direction.find_point(
                    point_on_external_line)->x) < 1.0e-8,
                "Explicit refresh did not regenerate Point-on-line constraint");
        auto fixed_external_conflict = zima::sketcher::Sketch::create_default();
        fixed_external_conflict.add_external_reference(external_point);
        const auto fixed_external_point = fixed_external_conflict.add_point(
            20.0, 20.0);
        fixed_external_conflict.find_point(fixed_external_point)->fixed = true;
        const auto fixed_external_before = fixed_external_conflict;
        bool fixed_external_rejected = false;
        try {
            static_cast<void>(fixed_external_conflict.add_point_reference_constraint(
                fixed_external_point, external_point_id));
        } catch (const std::runtime_error&) {
            fixed_external_rejected = true;
        }
        require(fixed_external_rejected &&
                    fixed_external_conflict.points == fixed_external_before.points &&
                    fixed_external_conflict.constraints ==
                        fixed_external_before.constraints,
                "Conflicting fixed external relation partially changed the Sketch");
        zima::kernel::ViewerReferenceGeometry refreshed_sources;
        refreshed_sources.edges.push_back({
            {{4.0, 5.0, 0.0}, {9.0, 5.0, 0.0}},
            {"container-source", "edge:stable-source", {}}, false, false});
        refreshed_sources.points.push_back({
            {6.0, 7.0, 0.0},
            {"container-source", "vertex:stable-source", {}}});
        refreshed_sources.axes.push_back({
            {3.0, 8.0, 0.0}, {2.0, 0.0, 0.0}, 20.0,
            {"container-source", "axis:stable-source", {}}});
        zima::kernel::ViewerReferenceGeometry face_with_hole;
        face_with_hole.vertices = {
            {-2.0, -2.0, 0.0}, {2.0, -2.0, 0.0},
            {2.0, 2.0, 0.0}, {-2.0, 2.0, 0.0},
            {-1.0, -1.0, 0.0}, {1.0, -1.0, 0.0},
            {1.0, 1.0, 0.0}, {-1.0, 1.0, 0.0}};
        face_with_hole.triangles = {
            0, 1, 5, 0, 5, 4, 1, 2, 6, 1, 6, 5,
            2, 3, 7, 2, 7, 6, 3, 0, 4, 3, 4, 7};
        face_with_hole.triangle_references.assign(8,
            {"container-source", "face:stable-source", {}});
        const auto projected_face_with_hole = text_sketch.project_external_face(
            face_with_hole, {"container-source", "face:stable-source", {}});
        require(projected_face_with_hole &&
                    projected_face_with_hole->size() == 2 &&
                    projected_face_with_hole->front().front() ==
                        projected_face_with_hole->front().back() &&
                    projected_face_with_hole->back().front() ==
                        projected_face_with_hole->back().back(),
                "External face projection lost a deterministic inner boundary");
        auto ambiguous_face_geometry = face_with_hole;
        ambiguous_face_geometry.vertices.insert(
            ambiguous_face_geometry.vertices.end(), {
                {5.0, 0.0, 0.0}, {7.0, 0.0, 0.0},
                {7.0, 2.0, 0.0}, {5.0, 2.0, 0.0}});
        ambiguous_face_geometry.triangles.insert(
            ambiguous_face_geometry.triangles.end(), {8, 9, 10, 8, 10, 11});
        ambiguous_face_geometry.triangle_references.insert(
            ambiguous_face_geometry.triangle_references.end(), 2,
            {"container-source", "face:stable-source", {}});
        require(!text_sketch.project_external_face(
                    ambiguous_face_geometry,
                    {"container-source", "face:stable-source", {}}),
                "Disconnected faces with one identity were guessed as one reference");
        auto section_sketch = zima::sketcher::Sketch::create_default();
        section_sketch.plane = zima::sketcher::SketchPlane::XZ;
        zima::kernel::ViewerReferenceGeometry cylinder_side;
        constexpr std::size_t cylinder_samples = 32;
        for (std::size_t sample = 0; sample < cylinder_samples; ++sample) {
            const double angle = 2.0 * std::numbers::pi *
                static_cast<double>(sample) /
                static_cast<double>(cylinder_samples);
            const double x = 5.0 * std::cos(angle);
            const double y = 5.0 * std::sin(angle);
            cylinder_side.vertices.push_back({x, y, 0.0});
            cylinder_side.vertices.push_back({x, y, 12.0});
        }
        for (std::size_t sample = 0; sample < cylinder_samples; ++sample) {
            const auto next = (sample + 1) % cylinder_samples;
            const auto lower = static_cast<std::uint32_t>(sample * 2);
            const auto upper = lower + 1;
            const auto next_lower = static_cast<std::uint32_t>(next * 2);
            const auto next_upper = next_lower + 1;
            cylinder_side.triangles.insert(cylinder_side.triangles.end(),
                {lower, next_lower, next_upper, lower, next_upper, upper});
            cylinder_side.triangle_references.insert(
                cylinder_side.triangle_references.end(), 2,
                {"cylinder", "side", {}});
        }
        const auto cylinder_section = section_sketch.intersect_external_face(
            cylinder_side, {"cylinder", "side", {}});
        require(cylinder_section && cylinder_section->size() == 2 &&
                    std::ranges::all_of(*cylinder_section, [](const auto& path) {
                        if (path.size() < 2) return false;
                        double minimum_z = path.front()[1];
                        double maximum_z = path.front()[1];
                        for (const auto& point : path) {
                            minimum_z = std::min(minimum_z, point[1]);
                            maximum_z = std::max(maximum_z, point[1]);
                        }
                        return maximum_z - minimum_z > 11.9;
                    }),
                "Persisted cylinder side did not produce two finite Sketch-plane branches");
        auto cylinder_face_reference =
            zima::sketcher::Sketch::create_external_reference(
                zima::sketcher::ExternalReferenceKind::Face);
        cylinder_face_reference.source_document_id = "cylinder-part";
        cylinder_face_reference.source_owner_id = "cylinder";
        cylinder_face_reference.source_semantic_key = "side";
        cylinder_face_reference.cached_paths = *cylinder_section;
        cylinder_face_reference.infinite = false;
        section_sketch.add_external_reference(cylinder_face_reference);
        const auto persisted_section = zima::sketcher::Sketch::from_serialized(
            section_sketch.serialized());
        require(persisted_section.external_references ==
                    section_sketch.external_references,
                "Finite face-plane intersection branches did not round-trip");
        const auto last_valid_section =
            section_sketch.external_references.front().cached_paths;
        require(section_sketch.refresh_external_references(
                    "cylinder-part", {}) &&
                    section_sketch.external_references.front().broken &&
                    section_sketch.external_references.front().cached_paths ==
                        last_valid_section &&
                    section_sketch.refresh_external_references(
                        "cylinder-part", cylinder_side) &&
                    !section_sketch.external_references.front().broken,
                "Curved face reference did not preserve and recover its last valid section");
        refreshed_sources.vertices = {
            {2.0, -3.0, -2.0}, {2.0, 3.0, -2.0},
            {2.0, 3.0, 2.0}, {2.0, -3.0, 2.0}};
        refreshed_sources.triangles = {0, 1, 2, 0, 2, 3};
        refreshed_sources.triangle_references.assign(2,
            {"container-source", "face:stable-source", {}});
        require(text_sketch.refresh_external_references(
                    "part-source", refreshed_sources) &&
                    text_sketch.external_references[0].cached_points ==
                        std::vector<std::array<double, 2>>{{4.0, 5.0}, {9.0, 5.0}} &&
                    text_sketch.external_references[1].cached_points ==
                        std::vector<std::array<double, 2>>{{6.0, 7.0}} &&
                    text_sketch.external_references[2].cached_points ==
                        std::vector<std::array<double, 2>>{{-7.0, 8.0}, {13.0, 8.0}} &&
                    text_sketch.external_references[3].cached_points.size() == 2 &&
                    text_sketch.external_references[3].cached_paths.empty() &&
                    text_sketch.external_references[3].infinite &&
                    text_sketch.external_references[3].source_owner_id == "container-source" &&
                    text_sketch.external_references[3].source_semantic_key == "face:stable-source" &&
                    !text_sketch.external_references[0].broken &&
                    !text_sketch.external_references[1].broken &&
                    !text_sketch.external_references[2].broken &&
                    !text_sketch.external_references[3].broken,
                "Explicit Sketch external reference refresh lost exact source identity");
        require(text_sketch.find_point(externally_coincident_point)->x == 6.0 &&
                    text_sketch.find_point(externally_coincident_point)->y == 7.0 &&
                    std::abs(std::hypot(
                        text_sketch.find_point(externally_dimensioned_point)->x - 6.0,
                        text_sketch.find_point(externally_dimensioned_point)->y - 7.0) - 5.0) <
                        1.0e-8,
                "Explicit refresh did not regenerate external constraints and dimensions");
        const auto valid_external_cache = text_sketch.external_references;
        const zima::kernel::ViewerReferenceGeometry missing_sources;
        require(text_sketch.refresh_external_references(
                    "part-source", missing_sources) &&
                    text_sketch.external_references[0].broken &&
                    text_sketch.external_references[1].broken &&
                    text_sketch.external_references[2].broken &&
                    text_sketch.external_references[3].broken &&
                    text_sketch.external_references[0].cached_points ==
                        valid_external_cache[0].cached_points &&
                    text_sketch.external_references[1].cached_points ==
                        valid_external_cache[1].cached_points &&
                    text_sketch.external_references[2].cached_points ==
                        valid_external_cache[2].cached_points &&
                    text_sketch.external_references[3].cached_points ==
                        valid_external_cache[3].cached_points &&
                    !text_sketch.refresh_external_references(
                        "part-source", missing_sources),
                "Broken external references did not preserve their last valid cache");
        require(text_sketch.refresh_external_references(
                    "part-source", refreshed_sources) &&
                    !text_sketch.external_references[0].broken &&
                    !text_sketch.external_references[1].broken &&
                    !text_sketch.external_references[2].broken &&
                    !text_sketch.external_references[3].broken,
                "Restored external references did not recover deterministically");
        auto ambiguous_sources = refreshed_sources;
        ambiguous_sources.edges.push_back(refreshed_sources.edges.front());
        require(text_sketch.refresh_external_references(
                    "part-source", ambiguous_sources) &&
                    text_sketch.external_references[0].broken &&
                    !text_sketch.external_references[1].broken &&
                    !text_sketch.external_references[2].broken &&
                    !text_sketch.external_references[3].broken &&
                    text_sketch.external_references[0].cached_points ==
                        valid_external_cache[0].cached_points,
                "Ambiguous external edge identity was guessed instead of broken");
        require(text_sketch.refresh_external_references(
                    "part-source", refreshed_sources),
                "External edge did not recover after ambiguity was removed");
        auto perpendicular_axis_sources = refreshed_sources;
        perpendicular_axis_sources.axes.front().direction = {0.0, 0.0, 1.0};
        require(text_sketch.refresh_external_references(
                    "part-source", perpendicular_axis_sources) &&
                    text_sketch.external_references[2].broken &&
                    text_sketch.external_references[2].cached_points ==
                        valid_external_cache[2].cached_points,
                "Degenerate external axis projection did not preserve its cache");
        require(text_sketch.refresh_external_references(
                    "part-source", refreshed_sources) &&
                    !text_sketch.external_references[2].broken,
                "External axis did not recover after its projection became valid");
        auto edge_on_face_sources = refreshed_sources;
        edge_on_face_sources.vertices = {
            {-2.0, -2.0, 0.0}, {2.0, -2.0, 0.0},
            {2.0, 2.0, 0.0}, {-2.0, 2.0, 0.0}};
        require(text_sketch.refresh_external_references(
                    "part-source", edge_on_face_sources) &&
                    !text_sketch.external_references[3].broken &&
                    text_sketch.external_references[3].cached_points.empty() &&
                    text_sketch.external_references[3].cached_paths.size()==1 &&
                    !text_sketch.external_references[3].infinite,
                "Coplanar external face did not expose its finite boundary");
        require(text_sketch.refresh_external_references(
                    "part-source", refreshed_sources) &&
                    !text_sketch.external_references[3].broken,
                "External face did not recover after its projection became valid");
        const auto external_candidates = zima::viewer::filter_candidates(
            zima::viewer::ordered_viewer_candidates(
                text_sketch.viewer_mesh(), {4.0, 5.0, 10.0},
                {0.0, 0.0, -1.0}, 0.2),
            {zima::viewer::CandidateKind::SketchExternalReference});
        require(external_candidates.size() == 1 &&
                    external_candidates.front().semantic_key ==
                        "external_edge:" + external_edge_id,
                "Sketch external edge did not use the common viewer candidate list");
        const auto external_axis_candidates = zima::viewer::filter_candidates(
            zima::viewer::ordered_viewer_candidates(
                text_sketch.viewer_mesh(), {3.0, 8.0, 10.0},
                {0.0, 0.0, -1.0}, 0.2),
            {zima::viewer::CandidateKind::SketchExternalReference});
        require(external_axis_candidates.size() == 1 &&
                    external_axis_candidates.front().semantic_key ==
                        "external_axis:" + external_axis_id,
                "Sketch external axis did not use the common viewer candidate list");
        const auto external_face_candidates = zima::viewer::filter_candidates(
            zima::viewer::ordered_viewer_candidates(
                text_sketch.viewer_mesh(), {2.0, 0.0, 10.0},
                {0.0, 0.0, -1.0}, 0.2),
            {zima::viewer::CandidateKind::SketchExternalReference});
        require(std::ranges::any_of(external_face_candidates,[&](const auto& candidate) {
                    return candidate.semantic_key=="external_face:"+external_face_id;
                }),
                "Sketch external face did not use the common viewer candidate list");
        const auto before_invalid_face = text_sketch.serialized();
        bool invalid_face_rejected = false;
        try {
            external_face.id.clear();
            external_face.source_semantic_key = "face:open-path";
            external_face.cached_points.pop_back();
            text_sketch.add_external_reference(std::move(external_face));
        } catch (const std::runtime_error&) {
            invalid_face_rejected = true;
        }
        require(invalid_face_rejected &&
                    text_sketch.serialized() == before_invalid_face,
                "Invalid external face path partially changed the Sketch");
        const auto before_duplicate_reference = text_sketch.serialized();
        bool duplicate_reference_rejected = false;
        try {
            external_edge.id.clear();
            text_sketch.add_external_reference(std::move(external_edge));
        } catch (const std::invalid_argument&) {
            duplicate_reference_rejected = true;
        }
        require(duplicate_reference_rejected &&
                    text_sketch.serialized() == before_duplicate_reference,
                "Duplicate external reference partially changed the Sketch");
        text_sketch.remove_geometry(external_edge_id);
        require(text_sketch.external_references.size() == 3,
                "External reference was not removed as one Sketch entity");

        const auto xy_hit = sketch.intersect_ray({4.0, 7.0, 10.0}, {0.0, 0.0, -1.0});
        require(xy_hit && std::abs((*xy_hit)[0] - 4.0) < 1.0e-9 &&
                    std::abs((*xy_hit)[1] - 7.0) < 1.0e-9,
                "XY viewer ray did not project into Sketch coordinates");
        sketch.plane = zima::sketcher::SketchPlane::XZ;
        sketch.plane_offset = 3.0;
        const auto xz_hit = sketch.intersect_ray({4.0, 20.0, -7.0}, {0.0, -1.0, 0.0});
        require(xz_hit && std::abs((*xz_hit)[0] - 4.0) < 1.0e-9 &&
                    std::abs((*xz_hit)[1] - 7.0) < 1.0e-9,
                "XZ viewer ray did not project into Sketch coordinates");
        sketch.plane = zima::sketcher::SketchPlane::YZ;
        sketch.plane_offset = -2.0;
        const auto yz_hit = sketch.intersect_ray({10.0, 4.0, 7.0}, {-1.0, 0.0, 0.0});
        require(yz_hit && std::abs((*yz_hit)[0] - 4.0) < 1.0e-9 &&
                    std::abs((*yz_hit)[1] - 7.0) < 1.0e-9 &&
                    !sketch.intersect_ray({10.0, 4.0, 7.0}, {0.0, 1.0, 0.0}),
                "YZ viewer ray projection or parallel-ray rejection is invalid");
        auto placed_sketch = zima::sketcher::Sketch::create_default();
        placed_sketch.owner_container_id = "placed-sketch";
        placed_sketch.resolved_origin = {2.0, 3.0, 4.0};
        placed_sketch.resolved_x_axis = {1.0, 0.0, 0.0};
        placed_sketch.resolved_y_axis = {0.0, 0.0, 1.0};
        placed_sketch.resolved_normal = {0.0, -1.0, 0.0};
        const auto [snap_origin, snap_direction] =
            placed_sketch.normal_ray(4.0, 7.0);
        const auto placed_snap = placed_sketch.intersect_ray(
            snap_origin, snap_direction);
        require(placed_snap && std::abs((*placed_snap)[0] - 4.0) < 1.0e-9 &&
                    std::abs((*placed_snap)[1] - 7.0) < 1.0e-9,
                "Sketch snap ray ignored the resolved placed-plane normal");
        auto conflict = sketch;
        conflict.points.back().fixed = true;
        conflict.points.back().x = 5.0;
        const auto conflict_before = conflict.points;
        require(conflict.solve().status == zima::sketcher::SolveStatus::Conflicting &&
                    conflict.points == conflict_before,
                "Immovable conflicting sketch was accepted or partially moved");
        auto under_constrained = zima::sketcher::Sketch::create_default();
        under_constrained.points.push_back(
            zima::sketcher::Sketch::create_point(1.0, 2.0));
        const auto dof = under_constrained.solve();
        require(dof.status == zima::sketcher::SolveStatus::UnderConstrained &&
                    dof.remaining_degrees_of_freedom == 2,
                "Sketch Jacobian did not report two free point coordinates");
        const auto free_point_id = under_constrained.points.front().id;
        under_constrained.set_point_fixed(free_point_id, true);
        require(under_constrained.points.front().fixed &&
                    under_constrained.solve().status == zima::sketcher::SolveStatus::Solved &&
                    under_constrained.solve().remaining_degrees_of_freedom == 0,
                "Fixed point did not remove both coordinate degrees of freedom");
        under_constrained.set_point_fixed(free_point_id, false);
        require(!under_constrained.points.front().fixed &&
                    under_constrained.solve().remaining_degrees_of_freedom == 2,
                "Released point did not restore both coordinate degrees of freedom");
        auto solver_stress = zima::sketcher::Sketch::create_default();
        for (int index = 0; index < 40; ++index) {
            auto anchor = zima::sketcher::Sketch::create_point(
                index * 3.0, index * 2.0);
            anchor.fixed = true;
            auto moving = zima::sketcher::Sketch::create_point(
                index * 3.0 + 3.0, index * 2.0 + 0.75);
            const auto anchor_id = anchor.id;
            const auto moving_id = moving.id;
            solver_stress.points.push_back(std::move(anchor));
            solver_stress.points.push_back(std::move(moving));
            auto segment = zima::sketcher::Sketch::create_segment(
                anchor_id, moving_id);
            const auto segment_id = segment.id;
            solver_stress.segments.push_back(std::move(segment));
            solver_stress.constraints.push_back({
                "stress-h:" + std::to_string(index),
                zima::sketcher::ConstraintKind::Horizontal,
                anchor_id, moving_id, false, segment_id});
            solver_stress.dimensions.push_back({
                "stress-d:" + std::to_string(index), DimensionKind::Distance,
                anchor_id, moving_id, 5.0});
        }
        const auto stress_started = std::chrono::steady_clock::now();
        const auto stress_result = solver_stress.solve();
        const auto stress_elapsed = std::chrono::duration_cast<
            std::chrono::milliseconds>(
                std::chrono::steady_clock::now() - stress_started);
        require(stress_result.status == zima::sketcher::SolveStatus::Solved &&
                    stress_result.remaining_degrees_of_freedom == 0 &&
                    stress_result.maximum_residual < 1.0e-7 &&
                    stress_elapsed < std::chrono::seconds(2),
                "Solver stress matrix was slow, inaccurate, or reported wrong DOF");
        // Auxiliary curves are dashed; the separate construction centerline is dash-dot.
        auto auxiliary_curves = zima::sketcher::Sketch::create_default();
        const std::vector<std::string> auxiliary_curve_ids{
            auxiliary_curves.add_segment(0, 0, 10, 0),
            auxiliary_curves.add_circle(20, 0, 4),
            auxiliary_curves.add_arc(40, 0, 44, 0, 40, 4),
            auxiliary_curves.add_ellipse(60, 0, 65, 0, 60, 3),
            auxiliary_curves.add_elliptical_arc(80, 0, 85, 0, 80, 3, 85, 0, 80, 3),
            auxiliary_curves.add_bspline({{100, 0}, {105, 7}, {110, -3}, {115, 0}})};
        const auto auxiliary_curves_before = auxiliary_curves.serialized();
        const auto auxiliary_edges_before = auxiliary_curves.viewer_mesh().edges;
        for (const auto& curve_id : auxiliary_curve_ids)
            auxiliary_curves.set_geometry_construction(curve_id, true);
        const auto auxiliary_edges = zima::sketcher::Sketch::from_serialized(
            auxiliary_curves.serialized()).viewer_mesh().edges;
        require(auxiliary_edges.size() == auxiliary_curve_ids.size(),
                "Construction conversion changed the number of sketch curves");
        for (std::size_t i = 0; i < auxiliary_edges.size(); ++i) {
            require(auxiliary_edges[i].construction && !auxiliary_edges[i].dash_dot &&
                        !auxiliary_edges[i].infinite &&
                        auxiliary_edges[i].reference == auxiliary_edges_before[i].reference &&
                        auxiliary_edges[i].points == auxiliary_edges_before[i].points,
                    "Auxiliary curve lost its finite shape, identity, or dashed style");
        }
        for (const auto& curve_id : auxiliary_curve_ids)
            auxiliary_curves.set_geometry_construction(curve_id, false);
        require(auxiliary_curves.serialized() == auxiliary_curves_before,
                "Construction round-trip modified the original curve definitions");
        auxiliary_curves.set_segment_centerline(auxiliary_curve_ids.front(), true);
        require(!auxiliary_curves.viewer_mesh().edges.front().infinite &&
                    auxiliary_curves.viewer_mesh().edges.front().dash_dot,
                "The finite construction centerline contract was lost");
        // Every native curve supports the same finite construction role and
        // independent 3D visibility without modifying shape or identity.
        for (const auto& curve_id : auxiliary_curve_ids) {
            auxiliary_curves.set_geometry_centerline(curve_id, true);
            require(!auxiliary_curves.geometry_visible_in_3d(curve_id),"New construction curve unexpectedly defaults to visible in 3D");
            auxiliary_curves.set_geometry_visible_in_3d(curve_id,true);
        }
        auto construction_roundtrip = zima::sketcher::Sketch::from_serialized(auxiliary_curves.serialized());
        auto construction_display = construction_roundtrip.viewer_mesh();
        construction_roundtrip.filter_hidden_3d_geometry(construction_display);
        require(construction_display.edges.size() == auxiliary_curve_ids.size(),
                "Visible construction curves disappeared in 3D");
        for (std::size_t i = 0; i < auxiliary_curve_ids.size(); ++i) {
            const auto& edge=construction_display.edges[i];
            require(edge.dash_dot && !edge.infinite && edge.construction &&
                    edge.reference == auxiliary_edges_before[i].reference &&
                    edge.points == auxiliary_edges_before[i].points,
                    "Construction conversion changed shape, identity or finite style");
            construction_roundtrip.set_geometry_visible_in_3d(auxiliary_curve_ids[i], false);
        }
        auto hidden_roundtrip=zima::sketcher::Sketch::from_serialized(construction_roundtrip.serialized());
        auto hidden_display=hidden_roundtrip.viewer_mesh();
        hidden_roundtrip.filter_hidden_3d_geometry(hidden_display);
        require(hidden_display.edges.empty() && std::none_of(hidden_display.points.begin(),hidden_display.points.end(),
                    [](const auto& point){return point.reference.semantic_key.starts_with("point:");}),
                "Hidden construction still appears in 3D");
        require(hidden_roundtrip.viewer_mesh().edges.size()==auxiliary_curve_ids.size() &&
                hidden_roundtrip.placement_reference_geometry().edges.size()==auxiliary_curve_ids.size(),
                "3D hiding deleted editable geometry or persisted references");
        // Construction styling must preserve the circle's stable constraint graph.
        auto auxiliary_circle = zima::sketcher::Sketch::create_default();
        const auto auxiliary_circle_id = auxiliary_circle.add_circle(0.0, 0.0, 10.0);
        auxiliary_circle.set_point_fixed(auxiliary_circle.circles.front().center_point_id, true);
        const auto auxiliary_contact = auxiliary_circle.add_point(10.0, 0.0);
        static_cast<void>(auxiliary_circle.add_point_on_circle_constraint(
            auxiliary_contact, auxiliary_circle_id));
        auto auxiliary_radius = auxiliary_circle.create_circle_radius_dimension(auxiliary_circle_id);
        auxiliary_radius.locked = true;
        auxiliary_circle.apply_dimension(auxiliary_radius);
        const auto auxiliary_dof = auxiliary_circle.solve().remaining_degrees_of_freedom;
        const auto auxiliary_before = auxiliary_circle;
        auxiliary_circle.set_geometry_construction(auxiliary_circle_id, true);
        const auto auxiliary_mesh = auxiliary_circle.viewer_mesh();
        require(auxiliary_circle.circles.front().construction &&
                    auxiliary_circle.circles.front().id == auxiliary_circle_id &&
                    auxiliary_circle.circles.front().radius == auxiliary_before.circles.front().radius &&
                    auxiliary_circle.points == auxiliary_before.points &&
                    auxiliary_circle.dimensions == auxiliary_before.dimensions &&
                    auxiliary_circle.constraints == auxiliary_before.constraints &&
                    auxiliary_mesh.edges.front().construction && !auxiliary_mesh.edges.front().dash_dot,
                "Construction circle styling changed its geometry, dimensions, or constraints");
        auto auxiliary_loaded = zima::sketcher::Sketch::from_serialized(auxiliary_circle.serialized());
        require(auxiliary_loaded.circles.front().construction &&
                    auxiliary_loaded.solve().remaining_degrees_of_freedom == auxiliary_dof &&
                    auxiliary_loaded.move_point(auxiliary_contact, 0.0, 10.0) &&
                    std::abs(auxiliary_loaded.circles.front().radius - 10.0) < 1.0e-9 &&
                    auxiliary_loaded.solve().maximum_residual < 1.0e-7,
                "Construction circle lost its locked radius or point constraint after loading");
        auxiliary_circle.set_geometry_construction(auxiliary_circle_id, false);
        require(auxiliary_circle.serialized() == auxiliary_before.serialized(),
                "Toggling circle construction did not restore the unchanged sketch");
        auto point_tools = zima::sketcher::Sketch::create_default();
        const auto standalone_point = point_tools.add_point(100.0, 100.0);
        const auto snapped_point = point_tools.add_point(100.0 + 1.0e-8, 100.0);
        require(snapped_point == standalone_point && point_tools.points.size() == 1,
                "Standalone point creation did not use the common snap tolerance");
        point_tools.set_geometry_construction(standalone_point, true);
        require(point_tools.find_point(standalone_point)->construction,
                "Existing Sketch point could not be converted to construction geometry");
        const auto construction_segment = point_tools.add_segment(
            0.0, 0.0, 10.0, 0.0, 1.0e-6, true);
        point_tools.set_geometry_construction(construction_segment, false);
        require(!std::find_if(point_tools.segments.begin(), point_tools.segments.end(),
                    [&](const auto& value) {
                        return value.id == construction_segment;
                    })->construction,
                "Existing construction segment could not return to profile geometry");
        point_tools.set_geometry_construction(construction_segment, true);
        const auto removable_segment = point_tools.add_segment(
            20.0, 0.0, 30.0, 0.0);
        static_cast<void>(point_tools.add_segment_constraint(
            construction_segment, zima::sketcher::ConstraintKind::Horizontal));
        auto construction_dimension =
            point_tools.create_segment_dimension(construction_segment);
        point_tools.apply_dimension(std::move(construction_dimension));
        point_tools.remove_geometry(removable_segment);
        require(point_tools.find_point(standalone_point) != nullptr &&
                    point_tools.points.size() == 3 &&
                    point_tools.segments.size() == 1 &&
                    point_tools.segments.front().construction,
                "Deleting unrelated geometry removed a standalone point or construction flag");
        const auto loaded_point_tools = zima::sketcher::Sketch::from_serialized(
            point_tools.serialized());
        const auto constrained_packet = loaded_point_tools.viewer_mesh();
        const auto construction_point_packet = std::find_if(
            constrained_packet.points.begin(), constrained_packet.points.end(),
            [&](const auto& point) {
                return point.reference.semantic_key == "point:" + standalone_point;
            });
        require(loaded_point_tools.find_point(standalone_point) != nullptr &&
                    loaded_point_tools.find_point(standalone_point)->construction &&
                    construction_point_packet != constrained_packet.points.end() &&
                    construction_point_packet->construction &&
                    loaded_point_tools.segments.size() == 1 &&
                    loaded_point_tools.segments.front().construction &&
                    constrained_packet.edges.front().construction &&
                    constrained_packet.edges.front().overlay,
                "Standalone point or construction segment did not survive serialization");
        require(constrained_packet.constraint_markers.size() == 1 &&
                    constrained_packet.constraint_markers.front().label == "H" &&
                    constrained_packet.constraint_markers.front().reference.semantic_key ==
                        "constraint:" + loaded_point_tools.constraints.front().id &&
                    constrained_packet.constraint_markers.front()
                        .participant_semantic_keys ==
                        std::vector<std::string>{
                            "point:" + loaded_point_tools.segments.front().first_point_id,
                            "point:" + loaded_point_tools.segments.front().second_point_id,
                            "segment:" + loaded_point_tools.segments.front().id},
                "Sketch constraint did not publish its persistent View marker");
        require(zima::sketcher::constraint_marker_label(
                    zima::sketcher::ConstraintKind::Horizontal) == "H" &&
                    zima::sketcher::constraint_marker_label(
                        zima::sketcher::ConstraintKind::PointReference) == "K" &&
                    zima::sketcher::constraint_marker_label(
                        zima::sketcher::ConstraintKind::PointOnCircle) == "C" &&
                    zima::sketcher::constraint_marker_label(
                        zima::sketcher::ConstraintKind::Coincident).empty(),
                "Sketch relation list and View no longer share one marker vocabulary");
        auto coincident_marker_sketch = zima::sketcher::Sketch::create_default();
        const auto coincident_first_segment =
            coincident_marker_sketch.add_segment(0.0, 0.0, 5.0, 0.0);
        const auto coincident_second_segment =
            coincident_marker_sketch.add_segment(7.0, 2.0, 12.0, 2.0);
        const auto coincident_marker_first = coincident_marker_sketch.segments[0];
        const auto coincident_marker_second = coincident_marker_sketch.segments[1];
        const auto merged_marker_point = coincident_marker_sketch.merge_points(
            coincident_marker_first.second_point_id,
            coincident_marker_second.first_point_id);
        require(coincident_marker_sketch.points.size() == 3 &&
                    coincident_marker_sketch.constraints.empty() &&
                    coincident_marker_sketch.segments[0].second_point_id ==
                        merged_marker_point &&
                    coincident_marker_sketch.segments[1].first_point_id ==
                        merged_marker_point &&
                    coincident_marker_sketch.viewer_mesh()
                        .constraint_markers.empty(),
                "Point merge did not create one unmarked topology vertex");
        auto origin_marker_sketch = zima::sketcher::Sketch::create_default();
        origin_marker_sketch.owner_container_id = "origin-marker-extrusion";
        origin_marker_sketch.resolved_origin = {11.0, -7.0, 3.0};
        const auto marker_origin_bound_point =
            origin_marker_sketch.add_point(4.0, 5.0);
        const auto origin_constraint =
            origin_marker_sketch.add_point_reference_constraint(
            marker_origin_bound_point, "sketch_origin");
        const auto origin_marker_packet = origin_marker_sketch.viewer_mesh();
        const auto origin_marker = std::find_if(
            origin_marker_packet.constraint_markers.begin(),
            origin_marker_packet.constraint_markers.end(), [&](const auto& marker) {
                return marker.reference.semantic_key ==
                    "constraint:" + origin_constraint;
            });
        require(origin_marker != origin_marker_packet.constraint_markers.end() &&
                    origin_marker->label == "C" &&
                    origin_marker_sketch.constraints.size() == 1 &&
                    origin_marker_sketch.constraints.front().kind ==
                        zima::sketcher::ConstraintKind::PointReference &&
                    std::abs(origin_marker_sketch.find_point(
                        marker_origin_bound_point)->x) < 1.0e-9 &&
                    std::abs(origin_marker_sketch.find_point(
                        marker_origin_bound_point)->y) < 1.0e-9,
                "Origin point reference was not solved or has no selectable C marker");
        auto reopened_origin_marker=zima::sketcher::Sketch::from_serialized(origin_marker_sketch.serialized());
        require(std::ranges::any_of(reopened_origin_marker.viewer_mesh().constraint_markers,[&](const auto& marker){return marker.label=="C"&&marker.reference.semantic_key=="constraint:"+origin_constraint;}),"Origin C marker did not survive reopen");
        reopened_origin_marker.remove_constraint(origin_constraint);
        require(std::ranges::none_of(reopened_origin_marker.viewer_mesh().constraint_markers,[&](const auto& marker){return marker.reference.semantic_key=="constraint:"+origin_constraint;}),"Removed Origin C marker remains visible");
        {
            auto ellipse_contact=zima::sketcher::Sketch::create_default();
            static_cast<void>(ellipse_contact.add_ellipse(0,-3.0000035762780612,5.00000047684091,-3.0000042915337986,0,0));
            const auto ellipse=ellipse_contact.ellipses.front();
            static_cast<void>(ellipse_contact.add_point_on_line_constraint(ellipse.center_point_id,"sketch_axis:y"));
            static_cast<void>(ellipse_contact.add_point_reference_constraint(ellipse.minor_point_id,"sketch_origin"));
            const auto* minor=ellipse_contact.find_point(ellipse.minor_point_id);
            require(std::hypot(minor->x,minor->y)<1e-9&&ellipse_contact.solve().maximum_residual<1e-7,"Slightly rotated ellipse minor endpoint could not bind the exact Origin");
        }
        auto keypoint_marker_sketch = zima::sketcher::Sketch::create_default();
        const auto keypoint_circle =
            keypoint_marker_sketch.add_circle(0.0, 0.0, 5.0);
        const auto keypoint_segment =
            keypoint_marker_sketch.add_segment(5.0, 0.0, 9.0, 0.0);
        const auto keypoint_contact =
            keypoint_marker_sketch.segments.front().first_point_id;
        const auto keypoint_constraint =
            keypoint_marker_sketch.add_point_reference_constraint(
                keypoint_contact,
                "sketch_keypoint:circle:" + keypoint_circle + ":0");
        const auto keypoint_markers =
            keypoint_marker_sketch.viewer_mesh().constraint_markers;
        const auto k_marker=std::ranges::find_if(keypoint_markers,[](const auto& marker){return marker.label=="K";});
        const auto c_marker=std::ranges::find_if(keypoint_markers,[](const auto& marker){return marker.label=="C";});
        require(keypoint_markers.size() == 2 && k_marker!=keypoint_markers.end() && c_marker!=keypoint_markers.end() &&
                    k_marker->reference.semantic_key ==
                        "constraint:" + keypoint_constraint &&
                    std::ranges::find(
                        k_marker->participant_semantic_keys,
                        "circle:" + keypoint_circle) !=
                        k_marker->participant_semantic_keys.end() &&
                    std::ranges::find(
                        k_marker->participant_semantic_keys,
                        "segment:" + keypoint_segment) ==
                        k_marker->participant_semantic_keys.end() &&
                    std::ranges::find(k_marker->participant_semantic_keys,
                        "point:" + keypoint_contact) != k_marker->participant_semantic_keys.end(),
                "Exact curve keypoint reference did not expose independent C and K markers");
        point_tools.remove_point(point_tools.segments.front().first_point_id);
        require(point_tools.find_point(standalone_point) != nullptr &&
                    point_tools.points.size() == 1 && point_tools.segments.empty() &&
                    point_tools.constraints.empty() && point_tools.dimensions.empty(),
                "Deleting a control point did not remove only its attached geometry");
        auto projected = zima::sketcher::Sketch::create_default();
        const auto projected_segment = projected.add_segment(0.0, 0.0, 5.0, 7.0);
        auto projected_x = projected.create_segment_dimension(
            projected_segment, zima::sketcher::DimensionKind::DistanceX);
        projected_x.value = 8.0;
        projected.apply_dimension(projected_x);
        auto projected_y = projected.create_segment_dimension(
            projected_segment, zima::sketcher::DimensionKind::DistanceY);
        projected_y.value = 9.0;
        projected.apply_dimension(projected_y);
        const auto* projected_first = projected.find_point(
            projected.segments.front().first_point_id);
        const auto* projected_second = projected.find_point(
            projected.segments.front().second_point_id);
        require(std::abs(projected_second->x - projected_first->x - 8.0) < 1.0e-7 &&
                    std::abs(projected_second->y - projected_first->y - 9.0) < 1.0e-7,
                "Projected X/Y dimensions did not independently drive the segment");
        const auto projected_mesh = projected.viewer_mesh();
        require(projected_mesh.dimensions.size() == 2 &&
                    projected_mesh.dimensions[0].label_prefix.empty() &&
                    projected_mesh.dimensions[1].label_prefix.empty() &&
                    std::abs(projected_mesh.dimensions[0].line_first.y -
                        projected_mesh.dimensions[0].line_second.y) < 1.0e-9 &&
                    std::abs(projected_mesh.dimensions[1].line_first.x -
                        projected_mesh.dimensions[1].line_second.x) < 1.0e-9,
                "Projected dimensions did not create axis-aligned viewer geometry");
        require(projected.set_dimension_placement(
                    projected.dimensions.front().id, 4.0, 20.0),
                "Dimension placement edit was rejected");
        const auto placed_dimension_mesh = projected.viewer_mesh();
        require(std::abs(placed_dimension_mesh.dimensions.front().line_first.y -
                    projected.world_point(0.0, 20.0).y) < 1.0e-9,
                "Dragged horizontal dimension did not use persisted placement");
        const auto loaded_placed_dimensions = zima::sketcher::Sketch::from_serialized(
            projected.serialized());
        require(loaded_placed_dimensions.dimensions == projected.dimensions,
                "Dimension placement did not survive persistence");
        auto axis_dimensioned = zima::sketcher::Sketch::create_default();
        const auto axis_point = axis_dimensioned.add_point(6.0, -4.0);
        auto from_y_axis = axis_dimensioned.create_axis_dimension(
            axis_point, "sketch_axis:y");
        from_y_axis.value = 9.0;
        axis_dimensioned.apply_dimension(from_y_axis);
        auto from_x_axis = axis_dimensioned.create_axis_dimension(
            axis_point, "sketch_axis:x");
        from_x_axis.value = -7.0;
        axis_dimensioned.apply_dimension(from_x_axis);
        require(std::abs(axis_dimensioned.find_point(axis_point)->x - 9.0) < 1.0e-7 &&
                    std::abs(axis_dimensioned.find_point(axis_point)->y + 7.0) < 1.0e-7 &&
                    axis_dimensioned.viewer_mesh().dimensions.size() == 2 &&
                    axis_dimensioned.dimensions[0].first_point_id == axis_point &&
                    axis_dimensioned.dimensions[0].second_point_id.empty() &&
                    axis_dimensioned.dimensions[0].geometry_id == "sketch_axis:y" &&
                    axis_dimensioned.dimensions[1].first_point_id == axis_point &&
                    axis_dimensioned.dimensions[1].second_point_id.empty() &&
                    axis_dimensioned.dimensions[1].geometry_id == "sketch_axis:x",
                "Point-to-Sketch-axis dimensions did not preserve their exact axes");
        const auto edited_axis_dimension_id = axis_dimensioned.dimensions.front().id;
        require(axis_dimensioned.set_dimension_value(
                    edited_axis_dimension_id, 14.0) &&
                    axis_dimensioned.dimensions.size() == 2 &&
                    axis_dimensioned.viewer_mesh().dimensions.size() == 2 &&
                    std::abs(axis_dimensioned.find_point(axis_point)->x - 14.0) < 1.0e-7,
                "Editing a point offset from the Sketch origin hid its dimension");
        const auto loaded_axis_dimensions = zima::sketcher::Sketch::from_serialized(
            axis_dimensioned.serialized());
        require(loaded_axis_dimensions.dimensions == axis_dimensioned.dimensions,
                "Point-to-axis dimensions did not survive persistence");
        auto zero_axis_dimension = zima::sketcher::Sketch::create_default();
        const auto zero_axis_point = zero_axis_dimension.add_point(0.0, 0.0);
        auto zero_x_coordinate = zero_axis_dimension.create_axis_dimension(
            zero_axis_point, "sketch_axis:y");
        zero_axis_dimension.apply_dimension(zero_x_coordinate);
        const auto zero_axis_view = zero_axis_dimension.viewer_mesh();
        require(zero_axis_view.dimensions.size() == 1 &&
                    zero_axis_dimension.dimensions.front().geometry_id ==
                        "sketch_axis:y" &&
                    zero_axis_dimension.dimensions.front().second_point_id.empty() &&
                    std::ranges::find(
                        zero_axis_view.dimensions.front().participant_semantic_keys,
                        "sketch_axis:y") !=
                        zero_axis_view.dimensions.front()
                            .participant_semantic_keys.end() &&
                    std::ranges::find(
                        zero_axis_view.dimensions.front().participant_semantic_keys,
                        "origin:point") ==
                        zero_axis_view.dimensions.front()
                            .participant_semantic_keys.end(),
                "Zero coordinate dimension was disguised as an origin-point reference");
        require(zero_axis_dimension.set_dimension_value(
                    zero_x_coordinate.id, 6.0) &&
                    std::abs(zero_axis_dimension.find_point(
                        zero_axis_point)->x - 6.0) < 1.0e-8,
                "Zero coordinate-axis dimension could not drive its referenced point");
        auto angled = zima::sketcher::Sketch::create_default();
        const auto angled_segment = angled.add_segment(0.0, 0.0, 10.0, 0.0);
        auto angle_dimension = angled.create_segment_dimension(
            angled_segment, zima::sketcher::DimensionKind::Angle);
        angle_dimension.lower_limit = -45.0;
        angle_dimension.upper_limit = 45.0;
        angle_dimension.value = 30.0;
        angled.apply_dimension(angle_dimension);
        const auto* angle_first = angled.find_point(
            angled.segments.front().first_point_id);
        const auto* angle_second = angled.find_point(
            angled.segments.front().second_point_id);
        require(std::abs(std::atan2(angle_second->y - angle_first->y,
                                    angle_second->x - angle_first->x) *
                         180.0 / 3.14159265358979323846 - 30.0) < 1.0e-7 &&
                    std::abs(std::hypot(angle_second->x - angle_first->x,
                                        angle_second->y - angle_first->y) - 10.0) < 1.0e-7,
                "Angle dimension did not rotate the segment while preserving length");
        const auto angle_mesh = angled.viewer_mesh();
        require(angle_mesh.dimensions.size() == 1 &&
                    angle_mesh.dimensions.front().label_prefix == "∠ " &&
                    angle_mesh.dimensions.front().unit_suffix == "°",
                "Angle dimension did not produce degree viewer data");
        const auto angled_before_limit = angled;
        auto invalid_angle = angled.dimensions.front();
        invalid_angle.value = 60.0;
        bool angle_limit_rejected = false;
        try {
            angled.apply_dimension(invalid_angle);
        } catch (const std::runtime_error&) {
            angle_limit_rejected = true;
        }
        require(angle_limit_rejected && angled.points == angled_before_limit.points &&
                    angled.dimensions == angled_before_limit.dimensions,
                "Out-of-range angle partially changed the Sketch");
        const auto loaded_angle = zima::sketcher::Sketch::from_serialized(
            angled.serialized());
        require(loaded_angle.dimensions == angled.dimensions,
                "Angle dimension did not survive serialization");
        auto parallel_dimensioned = zima::sketcher::Sketch::create_default();
        const auto parallel_reference = parallel_dimensioned.add_segment(
            0.0, 0.0, 20.0, 0.0, 1.0e-6, true);
        const auto parallel_driven = parallel_dimensioned.add_segment(
            2.0, 5.0, 12.0, 5.0);
        auto line_distance = parallel_dimensioned.create_line_pair_dimension(
            parallel_reference, parallel_driven,
            zima::sketcher::DimensionKind::DistanceLine);
        line_distance.value = 8.0;
        parallel_dimensioned.apply_dimension(line_distance);
        const auto* parallel_first = parallel_dimensioned.find_point(
            parallel_dimensioned.segments[1].first_point_id);
        const auto* parallel_second = parallel_dimensioned.find_point(
            parallel_dimensioned.segments[1].second_point_id);
        require(std::abs(parallel_first->y - 8.0) < 1.0e-7 &&
                    std::abs(parallel_second->y - 8.0) < 1.0e-7 &&
                    parallel_dimensioned.viewer_mesh().dimensions.size() == 1 &&
                    parallel_dimensioned.dimensions.front().solution_side == 1,
                "Parallel-line distance did not translate the driven line");
        require(parallel_dimensioned.set_dimension_placement(
                    line_distance.id, 4.0, 11.0) &&
                    parallel_dimensioned.dimensions.front().solution_side == 1,
                "Moving a line-distance label changed its solution branch");
        const auto line_distance_view=
            parallel_dimensioned.viewer_mesh().dimensions.front();
        const auto reference_witness=parallel_dimensioned.local_point(
            line_distance_view.witness_first);
        const auto driven_witness=parallel_dimensioned.local_point(
            line_distance_view.witness_second);
        const auto reference_tip=parallel_dimensioned.local_point(
            line_distance_view.line_first);
        const auto driven_tip=parallel_dimensioned.local_point(
            line_distance_view.line_second);
        require(std::abs(reference_witness[0]-10.)<1e-9 &&
                    std::abs(reference_witness[1])<1e-9 &&
                    std::abs(driven_witness[0]-7.)<1e-9 &&
                    std::abs(driven_witness[1]-8.)<1e-9 &&
                    std::abs(reference_tip[0]-4.)<1e-9 &&
                    std::abs(reference_tip[1])<1e-9 &&
                    std::abs(driven_tip[0]-4.)<1e-9 &&
                    std::abs(driven_tip[1]-8.)<1e-9,
                "Line-distance witness lines do not start at the segment centres");
        require(parallel_dimensioned.set_dimension_value(
                    line_distance.id, -6.0) &&
                    std::abs(parallel_dimensioned.find_point(
                        parallel_dimensioned.segments[1].first_point_id)->y +
                        6.0) < 1.0e-7 &&
                    std::abs(parallel_dimensioned.find_point(
                        parallel_dimensioned.segments[1].second_point_id)->y +
                        6.0) < 1.0e-7 &&
                    parallel_dimensioned.dimensions.front().value == 6.0 &&
                    parallel_dimensioned.dimensions.front().solution_side == -1 &&
                    parallel_dimensioned.viewer_mesh().dimensions.front().value ==
                        6.0,
                "Negative line-distance input did not flip to the opposite side");
        require(parallel_dimensioned.set_dimension_value(
                    line_distance.id, 4.0) &&
                    std::abs(parallel_dimensioned.find_point(
                        parallel_dimensioned.segments[1].first_point_id)->y +
                        4.0) < 1.0e-7 &&
                    parallel_dimensioned.dimensions.front().solution_side == -1,
                "Positive line-distance edit unexpectedly changed its side");
        require(parallel_dimensioned.set_dimension_value(
                    line_distance.id, -3.0) &&
                    std::abs(parallel_dimensioned.find_point(
                        parallel_dimensioned.segments[1].first_point_id)->y -
                        3.0) < 1.0e-7 &&
                    parallel_dimensioned.dimensions.front().value == 3.0 &&
                    parallel_dimensioned.dimensions.front().solution_side == 1,
                "Repeated negative line-distance input did not flip the branch again");
        const auto loaded_line_distance = zima::sketcher::Sketch::from_serialized(
            parallel_dimensioned.serialized());
        require(loaded_line_distance.dimensions == parallel_dimensioned.dimensions,
                "Line-pair distance ownership did not survive serialization");
        parallel_dimensioned.remove_geometry(parallel_reference);
        require(parallel_dimensioned.dimensions.empty(),
                "Deleting a line did not remove its line-pair dimension");

        auto point_line_dimensioned = zima::sketcher::Sketch::create_default();
        const auto point_line_reference = point_line_dimensioned.add_segment(
            -10.0, 0.0, 10.0, 0.0);
        const auto point_line_point = point_line_dimensioned.add_point(3.0, 5.0);
        const auto reference_before = std::array{
            *point_line_dimensioned.find_point(
                point_line_dimensioned.segments.front().first_point_id),
            *point_line_dimensioned.find_point(
                point_line_dimensioned.segments.front().second_point_id)};
        auto point_line_dimension =
            point_line_dimensioned.create_point_line_dimension(
                point_line_point, point_line_reference);
        point_line_dimension.value = 8.0;
        point_line_dimensioned.apply_dimension(point_line_dimension);
        const auto* point_line_solved =
            point_line_dimensioned.find_point(point_line_point);
        require(point_line_solved != nullptr &&
                    std::abs(point_line_solved->x - 3.0) < 1.0e-8 &&
                    std::abs(point_line_solved->y - 8.0) < 1.0e-8 &&
                    *point_line_dimensioned.find_point(
                        point_line_dimensioned.segments.front().first_point_id) ==
                        reference_before[0] &&
                    *point_line_dimensioned.find_point(
                        point_line_dimensioned.segments.front().second_point_id) ==
                        reference_before[1] &&
                    point_line_dimensioned.viewer_mesh().dimensions.size() == 1 &&
                    point_line_dimensioned.dimensions.front().solution_side == 1,
                "Point-line distance did not move only the driven point normally");
        require(point_line_dimensioned.set_dimension_placement(
                    point_line_dimension.id, 6.0, 10.0) &&
                    point_line_dimensioned.dimensions.front().solution_side == 1,
                "Moving a point-line label changed its solution branch");
        require(point_line_dimensioned.set_dimension_value(
                    point_line_dimension.id, -20.0) &&
                    std::abs(point_line_dimensioned.find_point(
                        point_line_point)->y + 20.0) < 1.0e-7 &&
                    point_line_dimensioned.dimensions.front().value == 20.0 &&
                    point_line_dimensioned.dimensions.front().solution_side == -1 &&
                    point_line_dimensioned.viewer_mesh().dimensions.front().value ==
                        20.0,
                "Negative point-line input did not flip to the opposite side");
        require(point_line_dimensioned.set_dimension_value(
                    point_line_dimension.id, 15.0) &&
                    std::abs(point_line_dimensioned.find_point(
                        point_line_point)->y + 15.0) < 1.0e-7 &&
                    point_line_dimensioned.dimensions.front().solution_side == -1,
                "Positive point-line edit unexpectedly changed its side");
        require(point_line_dimensioned.set_dimension_value(
                    point_line_dimension.id, -12.0) &&
                    std::abs(point_line_dimensioned.find_point(
                        point_line_point)->y - 12.0) < 1.0e-7 &&
                    point_line_dimensioned.dimensions.front().value == 12.0 &&
                    point_line_dimensioned.dimensions.front().solution_side == 1,
                "Repeated negative point-line input did not flip the branch again");
        auto loaded_point_line_dimension =
            zima::sketcher::Sketch::from_serialized(
                point_line_dimensioned.serialized());
        require(loaded_point_line_dimension.dimensions ==
                    point_line_dimensioned.dimensions &&
                    loaded_point_line_dimension.solve().status !=
                        zima::sketcher::SolveStatus::Conflicting,
                "Point-line distance did not survive persistence and solve");
        auto point_axis_dimensioned = zima::sketcher::Sketch::create_default();
        const auto point_axis_point = point_axis_dimensioned.add_point(-4.0, 3.0);
        auto point_axis_dimension =
            point_axis_dimensioned.create_point_line_dimension(
                point_axis_point, "sketch_axis:y");
        point_axis_dimension.value = 7.0;
        point_axis_dimensioned.apply_dimension(point_axis_dimension);
        require(std::abs(point_axis_dimensioned.find_point(
                    point_axis_point)->x + 7.0) < 1.0e-8,
                "Point-line distance did not support a built-in Sketch axis");
        auto signed_coordinate = zima::sketcher::Sketch::create_default();
        const auto signed_coordinate_point = signed_coordinate.add_point(-4.0, 3.0);
        auto signed_coordinate_dimension = signed_coordinate.create_axis_dimension(
            signed_coordinate_point, "sketch_axis:y");
        require(signed_coordinate_dimension.value == -4.0,
                "Coordinate dimension lost its genuine signed value");
        signed_coordinate.apply_dimension(signed_coordinate_dimension);
        require(signed_coordinate.set_dimension_value(
                    signed_coordinate_dimension.id, -7.0) &&
                    std::abs(signed_coordinate.find_point(
                        signed_coordinate_point)->x + 7.0) < 1.0e-8 &&
                    signed_coordinate.dimensions.front().value == -7.0 &&
                    signed_coordinate.viewer_mesh().dimensions.front().value == -7.0,
                "Negative coordinate input did not preserve the signed coordinate");
        auto symmetric_dimensioned = zima::sketcher::Sketch::create_default();
        const auto symmetric_first = symmetric_dimensioned.add_point(0.0, 4.0);
        const auto symmetric_second = symmetric_dimensioned.add_point(10.0, 4.0);
        auto symmetric_dimension = symmetric_dimensioned.create_symmetric_dimension(
            symmetric_first, symmetric_second, "sketch_axis:x");
        symmetric_dimension.value = 20.0;
        symmetric_dimensioned.apply_dimension(symmetric_dimension);
        require(std::abs(symmetric_dimensioned.find_point(
                    symmetric_first)->y - 10.0) < 1.0e-8 &&
                    std::abs(symmetric_dimensioned.find_point(
                    symmetric_second)->y - 10.0) < 1.0e-8 &&
                    symmetric_dimensioned.viewer_mesh().dimensions.size() == 1 &&
                    symmetric_dimensioned.viewer_mesh().dimensions.front().label_prefix ==
                        "" &&
                    symmetric_dimensioned.viewer_mesh().dimensions.front()
                        .participant_semantic_keys.size() == 3,
                "Symmetric dimension did not use its full width without a diameter prefix");
        symmetric_dimensioned.dimensions.front().prefix = "⌀";
        const auto authored_symmetric = zima::sketcher::Sketch::from_serialized(
            symmetric_dimensioned.serialized());
        require(authored_symmetric.viewer_mesh().dimensions.front().label_prefix == "⌀" &&
                    authored_symmetric.viewer_mesh().dimensions.front().value == 20.0,
                "Symmetric dimension lost its authored prefix or doubled its width");
        auto construction_symmetric = zima::sketcher::Sketch::create_default();
        const auto construction_axis = construction_symmetric.add_segment(
            2.0, 0.0, 2.0, 10.0, 1.0e-6, true);
        const auto construction_symmetric_target =
            construction_symmetric.add_point(5.0, 4.0);
        auto construction_diameter = construction_symmetric.create_symmetric_dimension(
            construction_symmetric_target, {}, construction_axis);
        construction_diameter.value = 10.0;
        construction_symmetric.apply_dimension(construction_diameter);
        require(std::abs(construction_symmetric.find_point(
                    construction_symmetric_target)->x - 7.0) < 1.0e-8 &&
                    zima::sketcher::Sketch::from_serialized(
                        construction_symmetric.serialized()).dimensions ==
                        construction_symmetric.dimensions,
                "Symmetric dimension did not support a construction axis or persistence");

        // A common revolved-profile construction dimensions the intersection
        // of a sloped wall with one datum axis symmetrically about the other.
        // Editing that diameter must move the supporting wall as coupled
        // geometry; moving only the intersection point makes PointOnLine put
        // it straight back and falsely reports an overconstraint.
        auto intersection_symmetric = zima::sketcher::Sketch::create_default();
        const auto wall = intersection_symmetric.add_segment(
            13.0, 1.0, 17.0, -3.0);
        const auto intersection = intersection_symmetric.add_point(14.0, 0.0);
        static_cast<void>(intersection_symmetric.add_point_on_line_constraint(
            intersection, "sketch_axis:x"));
        static_cast<void>(intersection_symmetric.add_point_on_line_constraint(
            intersection, wall));
        auto intersection_diameter =
            intersection_symmetric.create_symmetric_dimension(
                intersection, {}, "sketch_axis:y");
        intersection_symmetric.apply_dimension(intersection_diameter);
        require(intersection_symmetric.set_dimension_value(
                    intersection_diameter.id, 40.0) &&
                    std::abs(intersection_symmetric.find_point(intersection)->x -
                        20.0) < 1.0e-7,
                "Editing a symmetric intersection dimension did not move its "
                "point-on-line support geometry");

        auto revolved_wall = zima::sketcher::Sketch::create_default();
        const auto wall_segment = revolved_wall.add_segment(
            11.5, 1.0, 16.13592489, -3.63592489);
        auto wall_angle = revolved_wall.create_line_symmetric_dimension(
            "sketch_axis:y", wall_segment, {},
            zima::sketcher::DimensionKind::AngleSymmetric);
        revolved_wall.apply_dimension(wall_angle);
        const auto revolved_wall_segment = std::ranges::find_if(
            revolved_wall.segments,
            [&](const auto& value) { return value.id == wall_segment; });
        const auto wall_anchor = revolved_wall_segment->first_point_id;
        const auto wall_other = revolved_wall_segment->second_point_id;
        auto wall_diameter = revolved_wall.create_symmetric_dimension(
            wall_anchor, {}, "sketch_axis:y");
        revolved_wall.apply_dimension(wall_diameter);
        const auto* direction_before_first =
            revolved_wall.find_point(wall_anchor);
        const auto* direction_before_second =
            revolved_wall.find_point(wall_other);
        const std::array direction_before{
            direction_before_second->x - direction_before_first->x,
            direction_before_second->y - direction_before_first->y};
        require(revolved_wall.set_dimension_value(wall_diameter.id, 30.0) &&
                    std::abs(revolved_wall.find_point(wall_anchor)->x -
                        15.0) < 1.0e-7 &&
                    (revolved_wall.find_point(wall_other)->x -
                         revolved_wall.find_point(wall_anchor)->x) *
                            direction_before[0] +
                        (revolved_wall.find_point(wall_other)->y -
                         revolved_wall.find_point(wall_anchor)->y) *
                            direction_before[1] > 0.0 &&
                    std::abs(std::ranges::find_if(
                        revolved_wall.dimensions, [&](const auto& value) {
                            return value.id == wall_angle.id;
                        })->value - wall_angle.value) < 1.0e-7,
                "Editing a revolve-profile symmetric diameter fought the "
                "symmetric angle on the same wall");

        auto three_point_angle = zima::sketcher::Sketch::create_default();
        const auto three_angle_first = three_point_angle.add_point(1.0, 2.0);
        const auto three_angle_vertex = three_point_angle.add_point(0.0, 2.0);
        const auto three_angle_second = three_point_angle.add_point(1.0, 3.0);
        auto three_point_dimension =
            three_point_angle.create_three_point_angle_dimension(
                three_angle_first, three_angle_vertex, three_angle_second);
        three_point_dimension.value = 90.0;
        three_point_angle.apply_dimension(three_point_dimension);
        const auto* solved_angle_second =
            three_point_angle.find_point(three_angle_second);
        require(std::abs(solved_angle_second->x) < 1.0e-8 &&
                    std::abs(solved_angle_second->y -
                        (2.0 + std::sqrt(2.0))) < 1.0e-8 &&
                    three_point_angle.viewer_mesh().dimensions.size() == 1 &&
                    three_point_angle.viewer_mesh().dimensions.front().kind ==
                        zima::kernel::ViewerDimensionKind::Angular &&
                    three_point_angle.viewer_mesh().dimensions.front()
                        .participant_semantic_keys ==
                        std::vector<std::string>{
                            "point:" + three_angle_first,
                            "point:" + three_angle_vertex,
                            "point:" + three_angle_second},
                "Three-point angle dimension did not solve or display");
        for (const double equivalent_angle : {270.0, -90.0, -270.0}) {
            auto equivalent = zima::sketcher::Sketch::create_default();
            const auto first = equivalent.add_point(1.0, 2.0);
            const auto vertex = equivalent.add_point(0.0, 2.0);
            const auto second = equivalent.add_point(0.0, 3.0);
            auto dimension = equivalent.create_three_point_angle_dimension(
                first, vertex, second);
            dimension.value = equivalent_angle;
            equivalent.apply_dimension(dimension);
            require(equivalent.solve().status !=
                        zima::sketcher::SolveStatus::Conflicting &&
                    zima::sketcher::Sketch::from_serialized(
                        equivalent.serialized()).dimensions == equivalent.dimensions,
                "Reflex and negative three-point angles are not geometrically equivalent");
        }
        auto point_directional = zima::sketcher::Sketch::create_default();
        const auto directional_reference = point_directional.add_point(2.0, 3.0);
        const auto horizontal_driven = point_directional.add_point(8.0, 7.0);
        static_cast<void>(point_directional.add_point_pair_constraint(
            directional_reference, horizontal_driven,
            zima::sketcher::ConstraintKind::Horizontal));
        require(std::abs(point_directional.find_point(horizontal_driven)->y - 3.0) <
                    1.0e-8 &&
                std::abs(point_directional.find_point(directional_reference)->y - 3.0) <
                    1.0e-8,
                "Point-pair horizontal constraint did not keep its reference point");
        const auto vertical_driven = point_directional.add_point(9.0, -2.0);
        static_cast<void>(point_directional.add_point_pair_constraint(
            directional_reference, vertical_driven,
            zima::sketcher::ConstraintKind::Vertical));
        require(std::abs(point_directional.find_point(vertical_driven)->x - 2.0) <
                    1.0e-8 &&
                zima::sketcher::Sketch::from_serialized(
                    point_directional.serialized()).constraints ==
                    point_directional.constraints,
                "Point-pair vertical constraint did not solve or persist");
        const auto directional_view = point_directional.viewer_mesh();
        require(directional_view.constraint_markers.size() == 2 &&
                    std::abs(directional_view.constraint_markers[0].position.x - 8.0) <
                        1.0e-8 &&
                    std::abs(directional_view.constraint_markers[1].position.x - 2.0) <
                        1.0e-8 &&
                    directional_view.constraint_markers[0]
                        .participant_semantic_keys ==
                        std::vector<std::string>{
                            "point:" + directional_reference,
                            "point:" + horizontal_driven},
                "Point-pair directional markers are not anchored at driven points");
        auto redundant_direction = zima::sketcher::Sketch::create_default();
        const auto redundant_first = redundant_direction.add_point(2.0, 2.0);
        const auto redundant_second = redundant_direction.add_point(3.0, 3.0);
        static_cast<void>(redundant_direction.merge_points(
            redundant_first, redundant_second));
        bool rejected_redundant_direction{};
        try {
            static_cast<void>(redundant_direction.add_point_pair_constraint(
                redundant_first, redundant_second,
                zima::sketcher::ConstraintKind::Horizontal));
        } catch (const std::invalid_argument&) {
            rejected_redundant_direction = true;
        }
        require(rejected_redundant_direction &&
                    redundant_direction.constraints.empty() &&
                    redundant_direction.points.size() == 1,
                "Redundant point-pair constraint was not rejected transactionally");
        auto combined_axis_snap = zima::sketcher::Sketch::create_default();
        static_cast<void>(combined_axis_snap.add_segment(3.0, 5.0, 3.0, 0.0));
        const auto combined_first =
            combined_axis_snap.segments.front().first_point_id;
        const auto combined_second =
            combined_axis_snap.segments.front().second_point_id;
        static_cast<void>(combined_axis_snap.add_point_on_line_constraint(
            combined_second, "sketch_axis:x"));
        static_cast<void>(combined_axis_snap.add_point_pair_constraint(
            combined_first, combined_second,
            zima::sketcher::ConstraintKind::Vertical));
        require(combined_axis_snap.constraints.size() == 2 &&
                    std::abs(combined_axis_snap.find_point(
                        combined_second)->y) < 1.0e-10,
                "Axis endpoint did not preserve combined C+V inference");
        auto redundant_dimension = zima::sketcher::Sketch::create_default();
        const auto fixed_dimension_point = redundant_dimension.add_point(5.0, 0.0);
        redundant_dimension.set_point_fixed(fixed_dimension_point, true);
        auto already_fixed_distance = redundant_dimension.create_point_dimension(
            "sketch_origin", fixed_dimension_point);
        bool rejected_redundant_dimension{};
        try {
            redundant_dimension.apply_dimension(already_fixed_distance);
        } catch (const std::invalid_argument&) {
            rejected_redundant_dimension = true;
        }
        require(rejected_redundant_dimension &&
                    redundant_dimension.dimensions.empty(),
                "Satisfied redundant driving dimension was not rejected transactionally");

        auto between_angle = zima::sketcher::Sketch::create_default();
        const auto angle_driven = between_angle.add_segment(0.0, 0.0, 0.0, 10.0);
        auto between = between_angle.create_line_pair_dimension(
            "sketch_axis:x", angle_driven,
            zima::sketcher::DimensionKind::AngleBetween);
        between.value = 35.0;
        between_angle.apply_dimension(between);
        const auto* between_first = between_angle.find_point(
            between_angle.segments.front().first_point_id);
        const auto* between_second = between_angle.find_point(
            between_angle.segments.front().second_point_id);
        require(std::abs(std::abs(std::atan2(
                    between_second->y - between_first->y,
                    between_second->x - between_first->x) *
                    180.0 / 3.14159265358979323846) - 35.0) < 1.0e-7 &&
                    between_angle.viewer_mesh().dimensions.size() == 1,
                "Angle between a line and the Sketch axis was not solved or displayed");
        require(between_angle.set_dimension_placement(between.id, 8.0, 8.0),
                "Angular dimension did not accept interactive placement");
        const auto near_sector = between_angle.viewer_mesh().dimensions.front();
        require(between_angle.set_dimension_placement(between.id, -12.0, -12.0),
                "Angular dimension did not update interactive placement");
        const auto opposite_sector = between_angle.viewer_mesh().dimensions.front();
        require(near_sector.kind == zima::kernel::ViewerDimensionKind::Angular &&
                    opposite_sector.kind ==
                        zima::kernel::ViewerDimensionKind::Angular &&
                    near_sector.line_first.x > 0.0 &&
                    opposite_sector.line_first.x < 0.0 &&
                    std::hypot(opposite_sector.line_first.x,
                        opposite_sector.line_first.y) >
                        std::hypot(near_sector.line_first.x,
                            near_sector.line_first.y),
                "Angular dimension preview did not follow cursor radius and opposite sector");
        auto reversed_axis_angle = zima::sketcher::Sketch::create_default();
        const auto reversed_axis_segment = reversed_axis_angle.add_segment(
            0.0, 0.0, 8.0, 8.0);
        auto reversed_axis_dimension = reversed_axis_angle.create_line_pair_dimension(
            "sketch_axis:x", reversed_axis_segment,
            zima::sketcher::DimensionKind::AngleBetween);
        reversed_axis_dimension.angle_presentation_reversed = true;
        reversed_axis_dimension.angle_sector = 0;
        reversed_axis_dimension.placement = std::array{6.0, -4.0};
        reversed_axis_dimension.value = -35.0;
        reversed_axis_angle.apply_dimension(reversed_axis_dimension);
        require(std::abs(reversed_axis_angle.viewer_mesh().dimensions.front().value +
                    35.0) < 1.0e-7 &&
                    reversed_axis_angle.dimensions.front()
                        .angle_presentation_reversed,
                "Reversed line-axis presentation lost its negative angular value");
        require(reversed_axis_angle.set_dimension_value(
                    reversed_axis_dimension.id, -60.0) &&
                    std::abs(reversed_axis_angle.viewer_mesh().dimensions.front().value +
                        60.0) < 1.0e-7 &&
                    reversed_axis_angle.dimensions.front().placement ==
                        reversed_axis_dimension.placement,
                "Negative line-axis angle could not be edited in presentation order");
        auto duplicate_angle = zima::sketcher::Sketch::create_default();
        const auto duplicate_first = duplicate_angle.add_segment(
            0.0, 0.0, 10.0, 0.0);
        const auto duplicate_second = duplicate_angle.add_segment(
            0.0, 0.0, 4.0, 8.0);
        auto first_angle_driver = duplicate_angle.create_line_pair_dimension(
            duplicate_first, duplicate_second,
            zima::sketcher::DimensionKind::AngleBetween);
        duplicate_angle.apply_dimension(first_angle_driver);
        const auto duplicate_before = duplicate_angle;
        bool rejected_reversed_angle{};
        try {
            auto reversed_angle = duplicate_angle.create_line_pair_dimension(
                duplicate_second, duplicate_first,
                zima::sketcher::DimensionKind::AngleBetween);
            duplicate_angle.apply_dimension(reversed_angle);
        } catch (const std::invalid_argument&) {
            rejected_reversed_angle = true;
        }
        require(rejected_reversed_angle &&
                    duplicate_angle.dimensions == duplicate_before.dimensions &&
                    duplicate_angle.points == duplicate_before.points,
                "Reversed duplicate angular driver was not rejected transactionally");

        auto constrained_angle = zima::sketcher::Sketch::create_default();
        const auto constrained_segment = constrained_angle.add_segment(
            0.0, 4.0, 10.0, 4.0);
        const auto constrained_geometry = constrained_angle.segments.front();
        static_cast<void>(constrained_angle.add_point_pair_constraint(
            constrained_geometry.first_point_id,
            constrained_geometry.second_point_id,
            zima::sketcher::ConstraintKind::Horizontal));
        const auto constrained_before = constrained_angle;
        bool rejected_constraint_implied_angle{};
        try {
            auto implied = constrained_angle.create_line_pair_dimension(
                "sketch_axis:x", constrained_segment,
                zima::sketcher::DimensionKind::AngleBetween);
            constrained_angle.apply_dimension(implied);
        } catch (const std::invalid_argument&) {
            rejected_constraint_implied_angle = true;
        }
        require(rejected_constraint_implied_angle &&
                    constrained_angle.dimensions.empty() &&
                    constrained_angle.points == constrained_before.points &&
                    constrained_angle.constraints == constrained_before.constraints,
                "Constraint-implied angular driver was not rejected transactionally");

        // Regression from Projects/part.prtz: two connected segments, the
        // first dimensioned from the fixed origin and the second endpoint on
        // the X axis.  Editing the existing length must let the angular
        // equation rotate the free second branch instead of reporting a
        // spurious solver conflict.
        auto editable_chain = zima::sketcher::Sketch::create_default();
        const auto chain_first = editable_chain.add_segment(
            0.0, 0.0, 261.996337890625, -318.6537628174258);
        const auto chain_second = editable_chain.add_segment(
            261.996337890625, -318.6537628174258, 576.8365734371087, 0.0);
        const auto chain_geometry = editable_chain.segments;
        static_cast<void>(editable_chain.add_point_reference_constraint(
            chain_geometry.front().first_point_id, "sketch_origin"));
        static_cast<void>(editable_chain.add_point_on_line_constraint(
            chain_geometry.back().second_point_id, "sketch_axis:x"));
        auto chain_length = editable_chain.create_point_dimension(
            chain_geometry.front().first_point_id,
            chain_geometry.front().second_point_id);
        try {
            editable_chain.apply_dimension(chain_length);
        } catch (const std::exception& error) {
            throw std::runtime_error(std::string{
                "part.prtz initial length dimension: "} + error.what());
        }
        auto chain_angle = editable_chain.create_line_pair_dimension(
            chain_first, chain_second,
            zima::sketcher::DimensionKind::AngleBetween);
        chain_angle.value = 95.91794857737798;
        chain_angle.angle_sector = 1;
        try {
            editable_chain.apply_dimension(chain_angle);
        } catch (const std::exception& error) {
            throw std::runtime_error(std::string{
                "part.prtz initial angular dimension: "} + error.what());
        }
        chain_length.value = 350.0;
        try {
            editable_chain.apply_dimension(chain_length);
        } catch (const std::exception& error) {
            throw std::runtime_error(std::string{
                "part.prtz edited length dimension: "} + error.what());
        }
        const auto* edited_chain_first = editable_chain.find_point(
            chain_geometry.front().first_point_id);
        const auto* edited_chain_second = editable_chain.find_point(
            chain_geometry.front().second_point_id);
        require(std::abs(std::hypot(
                    edited_chain_second->x - edited_chain_first->x,
                    edited_chain_second->y - edited_chain_first->y) - 350.0) <
                    1.0e-7,
                "Existing length dimension in the part.prtz chain could not be edited");
        auto shared_angles = zima::sketcher::Sketch::create_default();
        const auto shared_reference = shared_angles.add_segment(
            0.0, 0.0, 10.0, 0.0);
        const auto shared_middle = shared_angles.add_segment(
            0.0, 0.0, 7.66044443118978, 6.42787609686539);
        const auto shared_last = shared_angles.add_segment(
            0.0, 0.0, 0.0, 10.0);
        const auto shared_origin = shared_angles.segments.front().first_point_id;
        const auto shared_reference_end =
            shared_angles.segments.front().second_point_id;
        shared_angles.find_point(shared_origin)->fixed = true;
        shared_angles.find_point(shared_reference_end)->fixed = true;
        for (const auto& segment_id : {shared_middle, shared_last}) {
            auto length = shared_angles.create_segment_dimension(segment_id);
            shared_angles.apply_dimension(std::move(length));
            shared_angles.dimensions.back().locked = true;
        }
        auto shared_first_angle = shared_angles.create_line_pair_dimension(
            shared_reference, shared_middle,
            zima::sketcher::DimensionKind::AngleBetween);
        shared_first_angle.value = 40.0;
        shared_angles.apply_dimension(shared_first_angle);
        auto shared_second_angle = shared_angles.create_line_pair_dimension(
            shared_middle, shared_last,
            zima::sketcher::DimensionKind::AngleBetween);
        shared_second_angle.value = 50.0;
        shared_angles.apply_dimension(shared_second_angle);
        const auto shared_before = shared_angles;
        require(shared_angles.set_dimension_value(shared_first_angle.id, 30.0) &&
                    shared_angles.solve().maximum_residual < 1.0e-7,
                "First of two shared angular dimensions could not be edited");
        require(shared_angles.set_dimension_value(shared_second_angle.id, 70.0) &&
                    shared_angles.solve().maximum_residual < 1.0e-7,
                "Second of two shared angular dimensions could not be edited");
        require(shared_angles.set_dimension_value(shared_first_angle.id, 40.0) &&
                    shared_angles.set_dimension_value(shared_second_angle.id, 50.0) &&
                    shared_angles.solve().maximum_residual < 1.0e-7,
                "Shared angular dimensions could not return to their initial values");
        for (const auto& original_point : shared_before.points) {
            const auto* returned = shared_angles.find_point(original_point.id);
            require(returned != nullptr &&
                        std::hypot(returned->x - original_point.x,
                            returned->y - original_point.y) < 1.0e-6,
                    "Two shared angular dimensions accumulated coordinate drift");
        }
        require(zima::sketcher::Sketch::from_serialized(
                    shared_angles.serialized()).dimensions == shared_angles.dimensions,
                "Shared angular dimensions did not survive serialization");
        auto blocked_angle_edit = shared_before;
        for (auto& point : blocked_angle_edit.points) point.fixed = true;
        const auto blocked_angle_before = blocked_angle_edit;
        require(!blocked_angle_edit.set_dimension_value(shared_first_angle.id, 25.0) &&
                    blocked_angle_edit.points == blocked_angle_before.points &&
                    blocked_angle_edit.dimensions == blocked_angle_before.dimensions &&
                    blocked_angle_edit.constraints == blocked_angle_before.constraints,
                "Over-constrained angular edit partially changed fixed geometry");
        auto disconnected_angle = zima::sketcher::Sketch::create_default();
        const auto disconnected_reference = disconnected_angle.add_segment(
            0.0, 0.0, 10.0, 0.0);
        const auto disconnected_driven = disconnected_angle.add_segment(
            20.0, 5.0, 20.0, 15.0);
        auto disconnected = disconnected_angle.create_line_pair_dimension(
            disconnected_reference, disconnected_driven,
            zima::sketcher::DimensionKind::AngleBetween);
        disconnected.placement = std::array{14.0, 8.0};
        disconnected.angle_sector = 0;
        disconnected_angle.apply_dimension(disconnected);
        require(disconnected_angle.dimensions.size() == 1 &&
                    disconnected_angle.viewer_mesh().dimensions.size() == 1 &&
                    disconnected_angle.viewer_mesh().dimensions.front().kind ==
                        zima::kernel::ViewerDimensionKind::Angular,
                "Angular dimension between disconnected segments was not created");
        const auto disconnected_before = disconnected_angle;
        require(disconnected_angle.set_dimension_value(disconnected.id, 55.0),
                "Disconnected angular dimension rejected its value edit");
        require(disconnected_angle.dimensions.front().placement ==
                    disconnected.placement,
                "Disconnected angular dimension edit lost its placement");
        require(std::abs(disconnected_angle.viewer_mesh().dimensions.front().value -
                    55.0) < 1.0e-7,
                "Disconnected angular dimension viewer did not show its edited value");
        require(disconnected_angle.set_dimension_value(disconnected.id, 90.0),
                "Disconnected angular dimension rejected its return value");
        require(disconnected_angle.solve().maximum_residual < 1.0e-7,
                "Disconnected angular dimension retained residual after return");
        for (const auto& original_point : disconnected_before.points) {
            const auto* returned = disconnected_angle.find_point(original_point.id);
            require(returned != nullptr &&
                        std::hypot(returned->x - original_point.x,
                            returned->y - original_point.y) < 1.0e-6,
                    "Disconnected angular dimension accumulated coordinate drift");
        }
        auto supplementary_angle = zima::sketcher::Sketch::create_default();
        const auto supplementary_reference = supplementary_angle.add_segment(
            0.0, 0.0, 10.0, 0.0);
        const auto supplementary_driven = supplementary_angle.add_segment(
            0.0, 0.0, 5.0, 8.660254037844386);
        auto supplementary = supplementary_angle.create_line_pair_dimension(
            supplementary_reference, supplementary_driven,
            zima::sketcher::DimensionKind::AngleBetween);
        supplementary.value = 120.0;
        supplementary.angle_sector = 1;
        supplementary.placement = std::array{-5.0, 8.0};
        supplementary_angle.apply_dimension(supplementary);
        const auto supplementary_view = supplementary_angle.viewer_mesh();
        require(std::abs(supplementary_angle.dimensions.front().value - 120.0) <
                    1.0e-9 &&
                    supplementary_angle.dimensions.front().angle_sector == 1 &&
                    supplementary_view.dimensions.size() == 1 &&
                    std::abs(supplementary_view.dimensions.front().value - 120.0) <
                        1.0e-7,
                "Supplementary angular sector disagreed between model and viewer");
        require(supplementary_angle.set_dimension_placement(
                    supplementary.id, 8.0, 3.0),
                "Supplementary angular dimension could not be dragged");
        const auto dragged_supplementary_view =
            supplementary_angle.viewer_mesh();
        require(dragged_supplementary_view.dimensions.size() == 1 &&
                    std::abs(dragged_supplementary_view.dimensions.front().value -
                        120.0) < 1.0e-7 &&
                    std::abs(std::abs(
                        dragged_supplementary_view.dimensions.front().sweep_degrees) -
                        120.0) < 1.0e-7,
                "Dragging a locked angular sector switched to its supplement");
        auto point_line_angle = zima::sketcher::Sketch::create_default();
        const auto direction_first = point_line_angle.add_point(4.0, 3.0);
        const auto direction_second = point_line_angle.add_point(14.0, 3.0);
        auto mixed_angle = point_line_angle.create_point_line_angle_dimension(
            direction_first, direction_second, "sketch_axis:y");
        mixed_angle.value = 30.0;
        point_line_angle.apply_dimension(mixed_angle);
        const auto mixed_measured = point_line_angle.dimensions.front();
        const auto mixed_view = point_line_angle.viewer_mesh();
        require(mixed_measured.first_point_id == direction_first &&
                    mixed_measured.second_point_id == direction_second &&
                    mixed_measured.geometry_id == "sketch_axis:y" &&
                    mixed_measured.second_geometry_id.empty() &&
                    mixed_view.dimensions.size() == 1 &&
                    std::abs(mixed_view.dimensions.front().value - 30.0) < 1.0e-7,
                "Two-point plus axis angle lost its point anchors or value");
        auto four_point_angle = zima::sketcher::Sketch::create_default();
        const auto a = four_point_angle.add_point(0.0, 0.0);
        const auto b = four_point_angle.add_point(10.0, 0.0);
        const auto c = four_point_angle.add_point(20.0, 5.0);
        const auto d = four_point_angle.add_point(20.0, 15.0);
        auto four = four_point_angle.create_four_point_angle_dimension(a, b, c, d);
        four.value = 40.0;
        four_point_angle.apply_dimension(four);
        require(four_point_angle.dimensions.front().first_point_id == a &&
                    four_point_angle.dimensions.front().second_point_id == b &&
                    four_point_angle.dimensions.front().geometry_id == c &&
                    four_point_angle.dimensions.front().second_geometry_id == d &&
                    std::abs(four_point_angle.viewer_mesh().dimensions.front().value -
                        40.0) < 1.0e-7,
                "Four-point angle did not retain both point-defined directions");

        auto zero_origin_dimension = zima::sketcher::Sketch::create_default();
        const auto zero_origin_point =
            zero_origin_dimension.add_point(10.0, 0.0);
        auto zero_y = zero_origin_dimension.create_point_dimension(
            "sketch_origin", zero_origin_point,
            zima::sketcher::DimensionKind::DistanceY);
        zero_origin_dimension.apply_dimension(zero_y);
        const auto zero_origin_view = zero_origin_dimension.viewer_mesh();
        require(zero_origin_view.dimensions.size() == 1 &&
                    zero_origin_dimension.dimensions.front().first_point_id ==
                        "sketch_origin" &&
                    zero_origin_dimension.dimensions.front().second_point_id ==
                        zero_origin_point &&
                    zero_origin_dimension.dimensions.front().geometry_id.empty() &&
                    std::abs(zero_origin_view.dimensions.front().value) < 1.0e-12 &&
                    zero_origin_view.dimensions.front().label_prefix.empty() &&
                    std::abs(zero_origin_view.dimensions.front().line_first.x -
                        zero_origin_view.dimensions.front().line_second.x) < 1.0e-12 &&
                    std::abs(zero_origin_view.dimensions.front().line_first.y -
                        zero_origin_view.dimensions.front().line_second.y) < 1.0e-12,
                "Zero point-to-origin dimension was not preserved for display");
        require(zero_origin_dimension.set_dimension_value(zero_y.id, 4.0) &&
                    std::abs(zero_origin_dimension.find_point(
                        zero_origin_point)->y - 4.0) < 1.0e-8,
                "Zero point-to-origin driving dimension could not be edited");
        auto referenced_x_dimension = zima::sketcher::Sketch::create_default();
        const auto referenced_x_first = referenced_x_dimension.add_point(2.0, 3.0);
        const auto referenced_x_second = referenced_x_dimension.add_point(2.0, 7.0);
        auto referenced_x = referenced_x_dimension.create_point_dimension(
            referenced_x_first, referenced_x_second,
            zima::sketcher::DimensionKind::DistanceX);
        referenced_x_dimension.apply_dimension(referenced_x);
        const auto referenced_x_view = referenced_x_dimension.viewer_mesh();
        require(referenced_x_dimension.dimensions.front().first_point_id ==
                    referenced_x_first &&
                    referenced_x_dimension.dimensions.front().second_point_id ==
                    referenced_x_second &&
                    referenced_x_dimension.dimensions.front().geometry_id.empty() &&
                    std::ranges::find(
                        referenced_x_view.dimensions.front().participant_semantic_keys,
                        "origin:point") ==
                        referenced_x_view.dimensions.front()
                            .participant_semantic_keys.end(),
                "Projected X form replaced its selected point references with origin");
        require(referenced_x_dimension.set_dimension_value(referenced_x.id, 5.0) &&
                    std::abs(referenced_x_dimension.find_point(
                        referenced_x_second)->x -
                        referenced_x_dimension.find_point(
                            referenced_x_first)->x - 5.0) < 1.0e-8,
                "Projected X point-reference dimension could not be edited from zero");
        auto dragged = zima::sketcher::Sketch::create_default();
        const auto dragged_segment = dragged.add_segment(0.0, 0.0, 10.0, 0.0);
        auto measured = dragged.create_segment_dimension(dragged_segment);
        measured.driving = false;
        measured.lower_limit = 5.0;
        measured.upper_limit = 15.0;
        dragged.apply_dimension(measured);
        const auto dragged_point_id = dragged.segments.front().second_point_id;
        require(dragged.move_point(dragged_point_id, 12.0, 0.0) &&
                    std::abs(dragged.dimensions.front().value - 12.0) < 1.0e-9,
                "Dragging did not update a non-driving measured dimension");
        const auto dragged_before_limit = dragged;
        require(!dragged.move_point(dragged_point_id, 20.0, 0.0) &&
                    dragged.points == dragged_before_limit.points &&
                    dragged.dimensions == dragged_before_limit.dimensions,
                "Drag outside absolute dimension limits partially changed the Sketch");
        dragged.set_point_fixed(dragged_point_id, true);
        const auto dragged_before_fixed_move = dragged;
        require(!dragged.move_point(dragged_point_id, 8.0, 0.0) &&
                    dragged.points == dragged_before_fixed_move.points,
                "Fixed Sketch point accepted a drag move");
        auto rooted_drag = zima::sketcher::Sketch::create_default();
        const auto rooted_segment = rooted_drag.add_segment(0.0, 0.0, 10.0, 0.0);
        auto rooted_length = rooted_drag.create_segment_dimension(rooted_segment);
        rooted_drag.apply_dimension(std::move(rooted_length));
        rooted_drag.dimensions.front().locked = true;
        const auto rooted_first = rooted_drag.segments.front().first_point_id;
        const auto rooted_second = rooted_drag.segments.front().second_point_id;
        require(rooted_drag.move_point(rooted_second, 15.0, 0.0) &&
                    std::abs(rooted_drag.find_point(rooted_second)->x - 15.0) < 1.0e-8 &&
                    std::abs(rooted_drag.find_point(rooted_first)->x - 5.0) < 1.0e-8,
                "Locked dimension correction pulled the dragged root off the cursor instead of moving its free branch");
        auto axis_priority = zima::sketcher::Sketch::create_default();
        const auto axis_segment = axis_priority.add_segment(-10.0, 0.0, 10.0, 0.0);
        axis_priority.set_segment_centerline(axis_segment, true);
        const auto profile_point = axis_priority.add_point(0.0, 5.0);
        const auto axis_first = axis_priority.segments.front().first_point_id;
        auto axis_distance = axis_priority.create_point_dimension(
            axis_first, profile_point, zima::sketcher::DimensionKind::Distance);
        axis_priority.apply_dimension(axis_distance);
        const auto axis_before = *axis_priority.find_point(axis_first);
        require(axis_priority.set_dimension_value(axis_distance.id, 20.0) &&
                    *axis_priority.find_point(axis_first) == axis_before &&
                    std::abs(std::hypot(
                        axis_priority.find_point(profile_point)->x - axis_before.x,
                        axis_priority.find_point(profile_point)->y - axis_before.y) -
                        20.0) < 1.0e-8,
                "Ordinary profile correction moved a construction centerline instead of the profile branch");
        auto fork_drag = zima::sketcher::Sketch::create_default();
        const auto fork_left_segment = fork_drag.add_segment(-10.0, 0.0, 0.0, 0.0);
        const auto fork_right_segment = fork_drag.add_segment(0.0, 0.0, 10.0, 0.0);
        auto fork_left_length = fork_drag.create_segment_dimension(fork_left_segment);
        auto fork_right_length = fork_drag.create_segment_dimension(fork_right_segment);
        fork_drag.apply_dimension(std::move(fork_left_length));
        fork_drag.apply_dimension(std::move(fork_right_length));
        for (auto& dimension : fork_drag.dimensions) dimension.locked = true;
        const auto fork_root = fork_drag.segments.front().second_point_id;
        const auto fork_left = fork_drag.segments.front().first_point_id;
        const auto fork_right = fork_drag.segments.back().second_point_id;
        require(fork_drag.move_point(fork_root, 5.0, 3.0) &&
                    std::abs(fork_drag.find_point(fork_root)->x - 5.0) < 1.0e-8 &&
                    std::abs(fork_drag.find_point(fork_root)->y - 3.0) < 1.0e-8 &&
                    std::abs(std::hypot(
                        fork_drag.find_point(fork_left)->x - 5.0,
                        fork_drag.find_point(fork_left)->y - 3.0) - 10.0) < 1.0e-8 &&
                    std::abs(std::hypot(
                        fork_drag.find_point(fork_right)->x - 5.0,
                        fork_drag.find_point(fork_right)->y - 3.0) - 10.0) < 1.0e-8,
                "Dragging a fork root did not propagate into both free branches");
        require(fork_drag.move_point(fork_root, 0.0, 0.0) &&
                    fork_drag.move_point(fork_root, 5.0, 3.0) &&
                    std::abs(fork_drag.find_point(fork_root)->x - 5.0) < 1.0e-8 &&
                    std::abs(fork_drag.find_point(fork_root)->y - 3.0) < 1.0e-8 &&
                    std::abs(std::hypot(
                        fork_drag.find_point(fork_left)->x - 5.0,
                        fork_drag.find_point(fork_left)->y - 3.0) - 10.0) < 1.0e-8 &&
                    std::abs(std::hypot(
                        fork_drag.find_point(fork_right)->x - 5.0,
                        fork_drag.find_point(fork_right)->y - 3.0) - 10.0) < 1.0e-8 &&
                    fork_drag.solve().maximum_residual < 1.0e-8,
                "Repeated forward/back fork dragging accumulated constraint drift");
        auto origin_rectangle = zima::sketcher::Sketch::create_default();
        const auto origin_rectangle_segments =
            origin_rectangle.add_rectangle(0.0, 0.0, 10.0, 10.0);
        const auto origin_corner =
            origin_rectangle.segments.front().first_point_id;
        static_cast<void>(origin_rectangle.add_point_reference_constraint(
            origin_corner, "sketch_origin"));
        const auto x_axis_corner =
            origin_rectangle.segments.front().second_point_id;
        const auto opposite_x_corner =
            origin_rectangle.segments[1].second_point_id;
        require(origin_rectangle.move_point(x_axis_corner, 15.0, 0.37) &&
                    std::abs(origin_rectangle.find_point(x_axis_corner)->x - 15.0) < 1.0e-8 &&
                    std::abs(origin_rectangle.find_point(x_axis_corner)->y) < 1.0e-8 &&
                    std::abs(origin_rectangle.find_point(opposite_x_corner)->x - 15.0) < 1.0e-8,
                "Origin-based rectangle corner could not move along the main X axis");
        const auto y_axis_corner =
            origin_rectangle.segments[2].second_point_id;
        const auto opposite_y_corner =
            origin_rectangle.segments[1].second_point_id;
        require(origin_rectangle.move_point(y_axis_corner, -0.42, 14.0) &&
                    std::abs(origin_rectangle.find_point(y_axis_corner)->x) < 1.0e-8 &&
                    std::abs(origin_rectangle.find_point(y_axis_corner)->y - 14.0) < 1.0e-8 &&
                    std::abs(origin_rectangle.find_point(opposite_y_corner)->y - 14.0) < 1.0e-8,
                "Origin-based rectangle corner could not move along the main Y axis");
        auto dimensioned_origin_rectangle = zima::sketcher::Sketch::create_default();
        static_cast<void>(dimensioned_origin_rectangle.add_rectangle(
            0.0, 0.0, 10.0, 10.0));
        static_cast<void>(dimensioned_origin_rectangle.add_point_reference_constraint(
            dimensioned_origin_rectangle.segments.front().first_point_id,
            "sketch_origin"));
        auto rectangle_height = dimensioned_origin_rectangle.create_segment_dimension(
            dimensioned_origin_rectangle.segments[1].id);
        const auto rectangle_height_id = rectangle_height.id;
        dimensioned_origin_rectangle.apply_dimension(std::move(rectangle_height));
        auto rectangle_width = dimensioned_origin_rectangle.create_segment_dimension(
            dimensioned_origin_rectangle.segments[2].id);
        const auto rectangle_width_id = rectangle_width.id;
        dimensioned_origin_rectangle.apply_dimension(std::move(rectangle_width));
        const auto dimensioned_x_corner =
            dimensioned_origin_rectangle.segments.front().second_point_id;
        require(dimensioned_origin_rectangle.move_point(
                    dimensioned_x_corner, 15.0, 0.31) &&
                    std::abs(dimensioned_origin_rectangle.find_point(
                        dimensioned_x_corner)->x - 15.0) < 1.0e-8 &&
                    std::abs(std::find_if(
                        dimensioned_origin_rectangle.dimensions.begin(),
                        dimensioned_origin_rectangle.dimensions.end(),
                        [&](const auto& value) {
                            return value.id == rectangle_width_id;
                        })->value - 15.0) < 1.0e-8 &&
                    std::abs(std::find_if(
                        dimensioned_origin_rectangle.dimensions.begin(),
                        dimensioned_origin_rectangle.dimensions.end(),
                        [&](const auto& value) {
                            return value.id == rectangle_height_id;
                        })->value - 10.0) < 1.0e-8,
                "Unlocked driving rectangle dimensions blocked an axis drag instead of updating their values");
        for(bool directional:{false,true})for(bool lock_width:{false,true})for(double sign:{-1.0,1.0}) {
            auto rectangle=zima::sketcher::Sketch::create_default();static_cast<void>(rectangle.add_rectangle(0,0,30,sign*19.253));
            static_cast<void>(rectangle.add_point_reference_constraint(rectangle.segments.front().first_point_id,"sketch_origin"));
            auto height=rectangle.create_segment_dimension(rectangle.segments[1].id,directional?DimensionKind::DistanceY:DimensionKind::Distance);height.locked=!lock_width;rectangle.apply_dimension(height);
            auto width=rectangle.create_segment_dimension(rectangle.segments[2].id,directional?DimensionKind::DistanceX:DimensionKind::Distance);width.locked=lock_width;rectangle.apply_dimension(width);
            const auto corner=rectangle.segments[1].second_point_id;
            for(int i=0;i<8;++i) {
                const double x=35+i,y=sign*(23+i);
                require(rectangle.move_point(corner,x,y),"Locked rectangle rejected drag along its free direction");
                require(std::abs(rectangle.find_point(corner)->x-(lock_width?30:x))<1e-7&&
                    std::abs(rectangle.find_point(corner)->y-(lock_width?y:sign*19.253))<1e-7&&rectangle.solve().maximum_residual<1e-7,
                    "Locked rectangle drag changed locked size or failed to follow the free coordinate");
            }
        }
        for(bool lock_x:{false,true})for(double sign:{-1.0,1.0}) {
            auto sketch=zima::sketcher::Sketch::create_default();const auto point=sketch.add_point(sign*10,sign*20);
            auto coordinate=sketch.create_axis_dimension(point,lock_x?"sketch_axis:y":"sketch_axis:x");coordinate.locked=true;sketch.apply_dimension(coordinate);
            require(sketch.move_point(point,sign*15,sign*25)&&std::abs(sketch.find_point(point)->x-sign*(lock_x?10:15))<1e-8&&
                std::abs(sketch.find_point(point)->y-sign*(lock_x?25:20))<1e-8,"Locked axis coordinate blocked its free drag direction");
        }
        auto locked_origin_rectangle = dimensioned_origin_rectangle;
        for (auto& dimension : locked_origin_rectangle.dimensions) {
            dimension.locked = true;
        }
        const auto locked_before = locked_origin_rectangle;
        require(!locked_origin_rectangle.move_point(
                    dimensioned_x_corner, 20.0, 0.0) &&
                    locked_origin_rectangle.points == locked_before.points &&
                    locked_origin_rectangle.dimensions == locked_before.dimensions,
                "Locked driving rectangle dimensions allowed a point drag");
        auto connected = zima::sketcher::Sketch::create_default();
        static_cast<void>(connected.add_segment(0.0, 0.0, 10.0, 0.0));
        static_cast<void>(connected.add_segment(10.0 + 1.0e-8, 0.0, 10.0, 10.0));
        require(connected.points.size() == 3 && connected.segments.size() == 2 &&
                    connected.segments[0].second_point_id ==
                        connected.segments[1].first_point_id,
                "Connected segment creation did not reuse the snapped endpoint");
        static_cast<void>(connected.add_segment_constraint(
            connected.segments.front().id, zima::sketcher::ConstraintKind::Horizontal));
        require(std::abs(connected.points[0].y - connected.points[1].y) < 1.0e-8,
                "Horizontal segment constraint did not solve through the model API");
        bool duplicate_constraint_rejected = false;
        try {
            static_cast<void>(connected.add_segment_constraint(
                connected.segments.front().id,
                zima::sketcher::ConstraintKind::Horizontal));
        } catch (const std::invalid_argument&) {
            duplicate_constraint_rejected = true;
        }
        require(duplicate_constraint_rejected,
                "Duplicate segment constraint was accepted");
        auto coincident = zima::sketcher::Sketch::create_default();
        auto coincident_first = zima::sketcher::Sketch::create_point(0.0, 0.0);
        auto coincident_second = zima::sketcher::Sketch::create_point(8.0, 6.0);
        const auto coincident_first_id = coincident_first.id;
        const auto coincident_second_id = coincident_second.id;
        coincident.points.push_back(std::move(coincident_first));
        coincident.points.push_back(std::move(coincident_second));
        const auto merged_point = coincident.merge_points(
            coincident_first_id, coincident_second_id);
        require(merged_point == coincident_first_id &&
                    coincident.points.size() == 1 &&
                    coincident.constraints.empty() &&
                    coincident.find_point(coincident_second_id) == nullptr,
                "Point merge did not replace two points with one topology node");
        const auto coincident_before_duplicate = coincident;
        bool duplicate_coincident_rejected = false;
        try {
            static_cast<void>(coincident.merge_points(
                coincident_second_id, coincident_first_id));
        } catch (const std::invalid_argument&) {
            duplicate_coincident_rejected = true;
        }
        require(duplicate_coincident_rejected &&
                    coincident.serialized() ==
                        coincident_before_duplicate.serialized(),
                "A repeated point merge changed the committed Sketch");
        auto anchored_merge = zima::sketcher::Sketch::create_default();
        const auto externally_anchored = anchored_merge.add_point(2.0, 3.0);
        static_cast<void>(anchored_merge.add_point_reference_constraint(
            externally_anchored, "sketch_origin"));
        const auto unanchored = anchored_merge.add_point(8.0, 6.0);
        const auto anchored_survivor = anchored_merge.merge_points(
            unanchored, externally_anchored);
        require(anchored_survivor == externally_anchored &&
                    anchored_merge.find_point(unanchored) == nullptr &&
                    anchored_merge.find_point(externally_anchored) != nullptr &&
                    std::abs(anchored_merge.find_point(
                        externally_anchored)->x) < 1.0e-9 &&
                    std::abs(anchored_merge.find_point(
                        externally_anchored)->y) < 1.0e-9,
                "Point merge did not preserve the externally anchored topology node");
        auto fixed_merge = zima::sketcher::Sketch::create_default();
        auto free_node = zima::sketcher::Sketch::create_point(1.0, 2.0);
        auto fixed_node = zima::sketcher::Sketch::create_point(7.0, 9.0);
        fixed_node.fixed = true;
        const auto free_node_id = free_node.id;
        const auto fixed_node_id = fixed_node.id;
        fixed_merge.points.push_back(std::move(free_node));
        fixed_merge.points.push_back(std::move(fixed_node));
        const auto fixed_survivor = fixed_merge.merge_points(
            free_node_id, fixed_node_id);
        require(fixed_survivor == fixed_node_id &&
                    fixed_merge.find_point(free_node_id) == nullptr &&
                    fixed_merge.find_point(fixed_node_id)->fixed &&
                    std::abs(fixed_merge.find_point(fixed_node_id)->x - 7.0) <
                        1.0e-9 &&
                    std::abs(fixed_merge.find_point(fixed_node_id)->y - 9.0) <
                        1.0e-9,
                "Point merge did not preserve the fixed topology node");
        // A profile endpoint can acquire the indirect support of an origin-
        // anchored centreline. Selection order must not add a hidden fixed
        // coordinate to the surviving native point (socket-mouth regression).
        for (const bool reverse : {false,true})
        for (const bool swap_axes : {false,true})
        for (const double sx : {-1.,1.})
        for (const double sy : {-1.,1.})
        for (const bool external : {false,true})
        for (const int dimension_state : {0,1,2}) {
            using namespace zima::sketcher;
            auto joined=Sketch::create_default();
            const auto xy=[&](double x,double y) {
                return swap_axes?std::array{sy*y,sx*x}:std::array{sx*x,sy*y};
            };
            const auto a=xy(.067,4),b=xy(1.74,4),c=xy(.067,2.327),o=xy(0,0),e=xy(0,4);
            const auto top=joined.add_segment(a[0],a[1],b[0],b[1]);
            const auto diagonal=joined.add_segment(b[0],b[1],c[0],c[1]);
            const auto upright=joined.add_segment(c[0],c[1],a[0],a[1]);
            const auto profile=joined.segments.front().first_point_id;
            const auto corner=joined.segments.front().second_point_id;
            const auto axis=joined.add_segment(o[0],o[1],e[0],e[1]);
            joined.segments.back().construction=true;joined.segments.back().centerline=true;
            const auto origin=joined.segments.back().first_point_id;
            const auto endpoint=joined.segments.back().second_point_id;
            static_cast<void>(joined.add_point_reference_constraint(origin,"sketch_origin"));
            static_cast<void>(joined.add_segment_constraint(axis,swap_axes?ConstraintKind::Horizontal:ConstraintKind::Vertical));
            static_cast<void>(joined.add_segment_constraint(top,swap_axes?ConstraintKind::Vertical:ConstraintKind::Horizontal));
            static_cast<void>(joined.add_segment_constraint(upright,swap_axes?ConstraintKind::Horizontal:ConstraintKind::Vertical));
            const auto equal=joined.add_segment_pair_constraint(top,upright,ConstraintKind::EqualLength);
            if(external) {
                auto support=Sketch::create_external_reference(ExternalReferenceKind::Point);
                support.source_document_id="socket-source";support.source_owner_id="socket-feature";
                support.source_semantic_key="socket-rim-vertex";support.cached_points={b};
                const auto id=support.id;joined.add_external_reference(support);
                static_cast<void>(joined.add_point_reference_constraint(corner,id));
            } else joined.find_point(corner)->fixed=true;
            if(dimension_state) {
                auto dimension=joined.create_segment_dimension(axis);
                dimension.driving=dimension_state==2;dimension.locked=dimension_state==2;
                joined.apply_dimension(dimension);
            }
            const auto sources=joined.external_references;
            const auto survivor=joined.merge_points(reverse?endpoint:profile,reverse?profile:endpoint);
            require(survivor==(reverse?endpoint:profile),"Indirect support changed first-selected point identity");
            const auto solved=joined.solve();
            require(solved.remaining_degrees_of_freedom==0&&solved.maximum_residual<1e-8,"Indirect centreline merge did not solve");
            require(joined.points.size()==4&&joined.find_point(reverse?profile:endpoint)==nullptr,"Centreline junction did not become one native point");
            require(std::hypot(joined.find_point(survivor)->x-e[0],joined.find_point(survivor)->y-e[1])<1e-8,"Centreline junction missed its supported position");
            require(joined.external_references==sources,"Merge changed a read-only external source");
            for(const auto delta:std::array<std::array<double,2>,3>{{{.2,.3},{-.3,.1},{.1,-.2}}}) {
                static_cast<void>(joined.move_point(survivor,e[0]+delta[0],e[1]+delta[1]));
                require(std::hypot(joined.find_point(survivor)->x-e[0],joined.find_point(survivor)->y-e[1])<1e-8,"Fully constrained centreline junction escaped during dragging");
                require(joined.solve().maximum_residual<1e-8&&joined.external_references==sources,"Repeated merge drag changed equations or source");
            }
            const auto restored=Sketch::from_serialized(joined.serialized());
            require(restored.find_point(survivor)&&restored.external_references==sources,"Native merge reopen lost point or external identity");
            auto editable=joined;editable.remove_constraint(equal);
            require(editable.solve().remaining_degrees_of_freedom==1,"Removing equal legs did not expose the expected editable degree of freedom");
            const auto lower=std::ranges::find(editable.segments,upright,&SketchSegment::id)->first_point_id;
            const auto before=*editable.find_point(lower);const auto drag=xy(0,.2);
            require(editable.move_point(lower,before.x+drag[0],before.y+drag[1]),"Underconstrained merged profile could not be dragged");
            require(std::hypot(editable.find_point(lower)->x-before.x,editable.find_point(lower)->y-before.y)>.1,"Merged profile drag reported success without movement");
            auto leg=editable.create_segment_dimension(upright);editable.apply_dimension(leg);
            for(const double length:{1.2,1.6,1.74}) {
                require(editable.set_dimension_value(leg.id,length),"Merged profile rejected a feasible successive dimension edit");
                const auto* a=editable.find_point(survivor);const auto* b=editable.find_point(lower);
                require(std::abs(std::hypot(a->x-b->x,a->y-b->y)-length)<1e-8,"Merged profile dimension did not match actual geometry");
                require(editable.solve().maximum_residual<1e-8&&editable.external_references==sources,"Merged profile edit changed its external source or equations");
                require(std::hypot(a->x-e[0],a->y-e[1])<1e-8,"Editing the merged profile moved its supported junction");
            }
            static_cast<void>(diagonal);
        }
        auto collapsing_merge = zima::sketcher::Sketch::create_default();
        const auto collapsing_segment =
            collapsing_merge.add_segment(0.0, 0.0, 5.0, 0.0);
        const auto collapsing_first =
            collapsing_merge.segments.front().first_point_id;
        const auto collapsing_second =
            collapsing_merge.segments.front().second_point_id;
        static_cast<void>(collapsing_merge.add_segment_constraint(
            collapsing_segment, zima::sketcher::ConstraintKind::Horizontal));
        auto collapsing_dimension =
            collapsing_merge.create_segment_dimension(collapsing_segment);
        collapsing_merge.apply_dimension(std::move(collapsing_dimension));
        static_cast<void>(collapsing_merge.add_import_block(
            "Collapsing Segment", "memory:collapsing-segment",
            {collapsing_segment}, {collapsing_first, collapsing_second}));
        const auto collapsed_survivor = collapsing_merge.merge_points(
            collapsing_first, collapsing_second);
        require(collapsed_survivor == collapsing_first &&
                    collapsing_merge.points.size() == 1 &&
                    collapsing_merge.find_point(collapsing_second) == nullptr &&
                    collapsing_merge.segments.empty() &&
                    collapsing_merge.constraints.empty() &&
                    collapsing_merge.dimensions.empty() &&
                    collapsing_merge.import_blocks.empty(),
                "Merging one Segment's endpoints did not consume the Segment and retain one point");
        auto dependent_merge = zima::sketcher::Sketch::create_default();
        const auto merge_reference_segment = dependent_merge.add_segment(
            0.0, 0.0, 5.0, 0.0);
        const auto merge_dependent_segment = dependent_merge.add_segment(
            8.0, 2.0, 12.0, 2.0);
        const auto merge_reference_id =
            dependent_merge.segments.front().second_point_id;
        const auto merge_absorbed_id =
            dependent_merge.segments[1].first_point_id;
        const auto merge_other_id =
            dependent_merge.segments[1].second_point_id;
        static_cast<void>(dependent_merge.add_segment_constraint(
            merge_dependent_segment,
            zima::sketcher::ConstraintKind::Horizontal));
        auto merged_length = dependent_merge.create_segment_dimension(
            merge_dependent_segment);
        merged_length.driving = false;
        const auto merged_length_id = merged_length.id;
        dependent_merge.apply_dimension(std::move(merged_length));
        const auto merge_direction_first = dependent_merge.add_point(20.0, 0.0);
        const auto merge_direction_second = dependent_merge.add_point(24.0, 4.0);
        auto merged_angle = dependent_merge.create_four_point_angle_dimension(
            merge_direction_first, merge_direction_second,
            merge_absorbed_id, merge_other_id);
        merged_angle.driving = false;
        const auto merged_angle_id = merged_angle.id;
        dependent_merge.apply_dimension(std::move(merged_angle));
        const auto merge_block = dependent_merge.add_import_block(
            "Merge dependencies", "memory:merge-dependencies",
            {merge_dependent_segment}, {merge_absorbed_id, merge_other_id});
        static_cast<void>(dependent_merge.merge_points(
            merge_reference_id, merge_absorbed_id));
        const auto reference_segment_after_merge = std::ranges::find_if(
            dependent_merge.segments, [&](const auto& value) {
                return value.id == merge_reference_segment;
            });
        const auto dependent_segment = std::ranges::find_if(
            dependent_merge.segments, [&](const auto& value) {
                return value.id == merge_dependent_segment;
            });
        const auto horizontal_after_merge = std::ranges::find_if(
            dependent_merge.constraints, [&](const auto& value) {
                return value.geometry_id == merge_dependent_segment;
            });
        const auto length_after_merge = std::ranges::find_if(
            dependent_merge.dimensions, [&](const auto& value) {
                return value.id == merged_length_id;
            });
        const auto angle_after_merge = std::ranges::find_if(
            dependent_merge.dimensions, [&](const auto& value) {
                return value.id == merged_angle_id;
            });
        const auto block_after_merge = std::ranges::find_if(
            dependent_merge.import_blocks, [&](const auto& value) {
                return value.id == merge_block;
            });
        require(dependent_segment != dependent_merge.segments.end() &&
                    reference_segment_after_merge !=
                        dependent_merge.segments.end() &&
                    dependent_segment->first_point_id == merge_reference_id &&
                    horizontal_after_merge != dependent_merge.constraints.end() &&
                    horizontal_after_merge->first_point_id == merge_reference_id &&
                    length_after_merge != dependent_merge.dimensions.end() &&
                    length_after_merge->first_point_id == merge_reference_id &&
                    angle_after_merge != dependent_merge.dimensions.end() &&
                    angle_after_merge->geometry_id == merge_reference_id &&
                    block_after_merge != dependent_merge.import_blocks.end() &&
                    std::ranges::find(block_after_merge->point_ids,
                        merge_reference_id) != block_after_merge->point_ids.end() &&
                    std::ranges::find(block_after_merge->point_ids,
                        merge_absorbed_id) == block_after_merge->point_ids.end() &&
                    dependent_merge.find_point(merge_absorbed_id) == nullptr,
                "Point merge did not rewire every dependent Sketch identity");
        // Reproduce Projects/02.prtz: origin--endpoint, midpoint--axis slider,
        // locked connecting rod and an unlocked angular dimension.
        auto midpoint_slider = zima::sketcher::Sketch::create_default();
        const auto base_id=midpoint_slider.add_segment(0,0,-18.63227268983931,-26.92917340451889);
        const auto base=midpoint_slider.segments.front();
        static_cast<void>(midpoint_slider.add_point_reference_constraint(base.first_point_id,"sketch_origin"));
        const auto rod_id=midpoint_slider.add_segment(-9.316136344919655,-13.464586702259445,-51.29233169555664,0);
        const auto rod=midpoint_slider.segments.back();
        static_cast<void>(midpoint_slider.add_midpoint_constraint(rod.first_point_id,base_id));
        static_cast<void>(midpoint_slider.add_point_on_line_constraint(rod.second_point_id,"sketch_axis:x"));
        auto rod_length=midpoint_slider.create_segment_dimension(rod_id,DimensionKind::Distance);
        rod_length.locked=true;midpoint_slider.apply_dimension(rod_length);
        for(const auto target : {std::array{-20.0,-30.0},std::array{-10.0,-20.0},std::array{-25.0,-40.0}}) {
            require(midpoint_slider.move_point(base.second_point_id,target[0],target[1]),
                "Locked midpoint-to-axis rod blocked a feasible endpoint drag");
            const auto* origin=midpoint_slider.find_point(base.first_point_id);
            const auto* middle=midpoint_slider.find_point(rod.first_point_id);
            const auto* slider=midpoint_slider.find_point(rod.second_point_id);
            require(std::hypot(origin->x,origin->y)<1e-7 &&
                    std::hypot(middle->x-target[0]*.5,middle->y-target[1]*.5)<1e-7 &&
                    std::abs(slider->y)<1e-7 && slider->x<middle->x &&
                    std::abs(std::hypot(slider->x-middle->x,slider->y-middle->y)-rod_length.value)<1e-7,
                "Midpoint slider drag violated the origin, midpoint, axis, length or solution branch");
        }
        // Preserve the exact saved Sketch from the reported 02.prtz, including
        // its unlocked symmetric angle and numerical origin residual.
        std::ifstream slider_file(std::filesystem::path(__FILE__).parent_path() /
            "fixtures/midpoint_axis_locked_rod.json");
        require(slider_file.good(),"Missing saved midpoint-slider regression fixture");
        const std::string slider_json((std::istreambuf_iterator<char>(slider_file)),{});
        auto saved_slider=zima::sketcher::Sketch::from_serialized(slider_json);
        const auto saved_end=saved_slider.segments.front().second_point_id;
        for(const auto target : {std::array{-20.0,-30.0},std::array{-10.0,-20.0},std::array{-25.0,-40.0}}) {
            require(saved_slider.move_point(saved_end,target[0],target[1]),
                "Saved 02.prtz midpoint-slider Sketch still rejects a reachable drag");
            const auto* end=saved_slider.find_point(saved_end);
            require(std::hypot(end->x-target[0],end->y-target[1])<1e-8 &&
                    saved_slider.dimensions.back().locked &&
                    std::abs(saved_slider.dimensions.back().value-44.08283192964711)<1e-12 &&
                    saved_slider.dimensions.front().driving && !saved_slider.dimensions.front().locked,
                "Saved Sketch drag changed the requested handle or dimension locks");
        }
        const auto feasible_slider=midpoint_slider;
        require(!midpoint_slider.move_point(base.second_point_id,-20,-100) &&
                midpoint_slider.points==feasible_slider.points,
            "Unreachable midpoint slider drag was accepted or partially committed");
        auto midpoint = zima::sketcher::Sketch::create_default();
        const auto midpoint_segment = midpoint.add_segment(0.0, 0.0, 8.0, 4.0);
        midpoint.find_point(midpoint.segments.front().first_point_id)->fixed = true;
        midpoint.find_point(midpoint.segments.front().second_point_id)->fixed = true;
        const auto midpoint_point = midpoint.add_point(30.0, -10.0);
        static_cast<void>(midpoint.add_midpoint_constraint(
            midpoint_point, midpoint_segment));
        const auto* solved_midpoint = midpoint.find_point(midpoint_point);
        require(midpoint.constraints.size() == 1 &&
                    midpoint.constraints.front().kind ==
                        zima::sketcher::ConstraintKind::Midpoint &&
                    midpoint.constraints.front().first_point_id == midpoint_point &&
                    midpoint.constraints.front().geometry_id == midpoint_segment &&
                    std::abs(solved_midpoint->x - 4.0) < 1.0e-8 &&
                    std::abs(solved_midpoint->y - 2.0) < 1.0e-8,
                "Midpoint constraint did not place a point at the segment midpoint");
        const auto loaded_midpoint = zima::sketcher::Sketch::from_serialized(
            midpoint.serialized());
        require(loaded_midpoint.constraints == midpoint.constraints &&
                    loaded_midpoint.points == midpoint.points,
                "Midpoint constraint did not survive Sketch serialization");
        auto midpoint_on_axis = zima::sketcher::Sketch::create_default();
        const auto midpoint_on_axis_segment =
            midpoint_on_axis.add_segment(0.0, 2.0, 10.0, 4.0);
        static_cast<void>(midpoint_on_axis.add_midpoint_on_line_constraint(
            midpoint_on_axis_segment, "sketch_axis:x"));
        const auto& midpoint_on_axis_geometry = midpoint_on_axis.segments.front();
        const auto* midpoint_on_axis_first = midpoint_on_axis.find_point(
            midpoint_on_axis_geometry.first_point_id);
        const auto* midpoint_on_axis_second = midpoint_on_axis.find_point(
            midpoint_on_axis_geometry.second_point_id);
        require(midpoint_on_axis.constraints.size() == 1 &&
                    midpoint_on_axis.constraints.front().kind ==
                        zima::sketcher::ConstraintKind::MidpointOnLine &&
                    std::abs((midpoint_on_axis_first->y +
                              midpoint_on_axis_second->y) * 0.5) < 1.0e-8,
                "Midpoint-on-line constraint did not place the segment midpoint");
        const auto loaded_midpoint_on_axis =
            zima::sketcher::Sketch::from_serialized(
                midpoint_on_axis.serialized());
        require(loaded_midpoint_on_axis.constraints ==
                    midpoint_on_axis.constraints,
                "Midpoint-on-line constraint did not survive serialization");
        auto centered_rectangle = zima::sketcher::Sketch::create_default();
        const auto centered_rectangle_edges = centered_rectangle.add_rectangle(
            2.0, 3.0, 12.0, -3.0);
        static_cast<void>(centered_rectangle.add_midpoint_on_line_constraint(
            centered_rectangle_edges[1], "sketch_axis:x"));
        const auto& centered_side = centered_rectangle.segments[1];
        const auto* centered_side_first = centered_rectangle.find_point(
            centered_side.first_point_id);
        const auto* centered_side_second = centered_rectangle.find_point(
            centered_side.second_point_id);
        require(centered_rectangle.constraints.back().kind ==
                    zima::sketcher::ConstraintKind::MidpointOnLine &&
                    std::abs((centered_side_first->y +
                        centered_side_second->y) * 0.5) < 1.0e-8,
                "Rectangle side midpoint did not remain attached to the Sketch axis");
        const std::array centered_rectangle_points{
            centered_rectangle.segments[0].first_point_id,
            centered_rectangle.segments[0].second_point_id,
            centered_rectangle.segments[1].second_point_id,
            centered_rectangle.segments[2].second_point_id};
        for (std::size_t handle_index = 0;
             handle_index < centered_rectangle_points.size(); ++handle_index) {
            const auto& point_id = centered_rectangle_points[handle_index];
            auto dragged_rectangle = centered_rectangle;
            const auto original_points = dragged_rectangle.points;
            const auto original_constraints = dragged_rectangle.constraints;
            const auto* before = dragged_rectangle.find_point(point_id);
            const double original_x = before->x;
            const double original_y = before->y;
            const double target_x = before->x + 1.0;
            const double target_y = before->y + (before->y > 0.0 ? 1.0 : -1.0);
            const bool moved = dragged_rectangle.move_point(
                point_id, target_x, target_y);
            require(moved &&
                        std::abs(dragged_rectangle.find_point(point_id)->x -
                            target_x) < 1.0e-8 &&
                        std::abs(dragged_rectangle.find_point(point_id)->y -
                            target_y) < 1.0e-8,
                    "Rectangle midpoint-on-axis blocked one of its corner handles");
            require(dragged_rectangle.move_point(
                        point_id, original_x, original_y) &&
                        dragged_rectangle.constraints == original_constraints &&
                        dragged_rectangle.solve().maximum_residual < 1.0e-8,
                    "Rectangle midpoint-on-axis did not survive a forward/back drag");
            for (const auto& original_point : original_points) {
                const auto* returned = dragged_rectangle.find_point(original_point.id);
                require(returned != nullptr &&
                            std::hypot(returned->x - original_point.x,
                                returned->y - original_point.y) < 1.0e-6,
                        "Rectangle midpoint-on-axis accumulated coordinate drift");
            }
        }
        bool duplicate_midpoint_rejected = false;
        try {
            static_cast<void>(midpoint.add_midpoint_constraint(
                midpoint_point, midpoint_segment));
        } catch (const std::invalid_argument&) {
            duplicate_midpoint_rejected = true;
        }
        bool endpoint_midpoint_rejected = false;
        try {
            static_cast<void>(midpoint.add_midpoint_constraint(
                midpoint.segments.front().first_point_id, midpoint_segment));
        } catch (const std::invalid_argument&) {
            endpoint_midpoint_rejected = true;
        }
        require(duplicate_midpoint_rejected && endpoint_midpoint_rejected &&
                    midpoint.constraints.size() == 1,
                "Duplicate or endpoint Midpoint constraint was accepted");
        auto driven_midpoint = zima::sketcher::Sketch::create_default();
        const auto driven_midpoint_segment =
            driven_midpoint.add_segment(0.0, 0.0, 10.0, 4.0);
        const auto driven_midpoint_point = driven_midpoint.add_point(20.0, 5.0);
        driven_midpoint.find_point(driven_midpoint_point)->fixed = true;
        const double driven_dx_before =
            driven_midpoint.points[1].x - driven_midpoint.points[0].x;
        const double driven_dy_before =
            driven_midpoint.points[1].y - driven_midpoint.points[0].y;
        static_cast<void>(driven_midpoint.add_midpoint_constraint(
            driven_midpoint_point, driven_midpoint_segment));
        const auto* driven_first = driven_midpoint.find_point(
            driven_midpoint.segments.front().first_point_id);
        const auto* driven_second = driven_midpoint.find_point(
            driven_midpoint.segments.front().second_point_id);
        require(std::abs((driven_first->x + driven_second->x) * 0.5 - 20.0) <
                        1.0e-8 &&
                    std::abs((driven_first->y + driven_second->y) * 0.5 - 5.0) <
                        1.0e-8 &&
                    std::abs(driven_second->x - driven_first->x -
                             driven_dx_before) < 1.0e-8 &&
                    std::abs(driven_second->y - driven_first->y -
                             driven_dy_before) < 1.0e-8,
                "Fixed Midpoint point did not translate its free segment rigidly");
        auto fixed_midpoint = zima::sketcher::Sketch::create_default();
        const auto fixed_midpoint_segment =
            fixed_midpoint.add_segment(0.0, 0.0, 10.0, 0.0);
        fixed_midpoint.find_point(
            fixed_midpoint.segments.front().first_point_id)->fixed = true;
        fixed_midpoint.find_point(
            fixed_midpoint.segments.front().second_point_id)->fixed = true;
        const auto fixed_midpoint_point = fixed_midpoint.add_point(2.0, 3.0);
        fixed_midpoint.find_point(fixed_midpoint_point)->fixed = true;
        const auto fixed_midpoint_before = fixed_midpoint;
        bool fixed_midpoint_rejected = false;
        try {
            static_cast<void>(fixed_midpoint.add_midpoint_constraint(
                fixed_midpoint_point, fixed_midpoint_segment));
        } catch (const std::runtime_error&) {
            fixed_midpoint_rejected = true;
        }
        require(fixed_midpoint_rejected &&
                    fixed_midpoint.points == fixed_midpoint_before.points &&
                    fixed_midpoint.constraints == fixed_midpoint_before.constraints,
                "Conflicting fixed Midpoint relation partially changed the Sketch");
        auto midpoint_without_point = loaded_midpoint;
        midpoint_without_point.remove_point(midpoint_point);
        require(midpoint_without_point.constraints.empty() &&
                    midpoint_without_point.segments.size() == 1,
                "Deleting a Midpoint point removed its unrelated segment");
        midpoint.remove_geometry(midpoint_segment);
        require(midpoint.constraints.empty() &&
                    midpoint.find_point(midpoint_point) != nullptr,
                "Deleting a Midpoint segment retained its constraint or deleted its point");
        auto symmetric = zima::sketcher::Sketch::create_default();
        const auto symmetry_axis = symmetric.add_segment(
            0.0, -5.0, 0.0, 5.0, 1.0e-6, true);
        const auto symmetry_source = symmetric.add_point(-3.0, 2.0);
        const auto symmetry_driven = symmetric.add_point(4.0, 1.0);
        static_cast<void>(symmetric.add_symmetric_constraint(
            symmetry_source, symmetry_driven, symmetry_axis));
        const auto* symmetry_result = symmetric.find_point(symmetry_driven);
        require(symmetric.constraints.size() == 1 &&
                    symmetric.constraints.front().kind ==
                        zima::sketcher::ConstraintKind::Symmetric &&
                    std::abs(symmetry_result->x - 3.0) < 1.0e-8 &&
                    std::abs(symmetry_result->y - 2.0) < 1.0e-8,
                "Explicit Symmetric constraint did not reflect its driven point");
        const auto loaded_symmetric = zima::sketcher::Sketch::from_serialized(
            symmetric.serialized());
        require(loaded_symmetric.constraints == symmetric.constraints &&
                    loaded_symmetric.points == symmetric.points,
                "Explicit Symmetric constraint did not survive serialization");
        auto base_axis_symmetric = zima::sketcher::Sketch::create_default();
        const auto base_axis_source = base_axis_symmetric.add_point(2.0, 3.0);
        const auto base_axis_driven = base_axis_symmetric.add_point(-1.0, -4.0);
        static_cast<void>(base_axis_symmetric.add_symmetric_constraint(
            base_axis_source, base_axis_driven, "sketch_axis:x"));
        require(std::abs(base_axis_symmetric.find_point(base_axis_driven)->x - 2.0) <
                    1.0e-8 &&
                    std::abs(base_axis_symmetric.find_point(base_axis_driven)->y + 3.0) <
                    1.0e-8,
                "Sketch X origin axis did not act as a Symmetric reference");
        bool duplicate_symmetric_rejected = false;
        try {
            static_cast<void>(symmetric.add_symmetric_constraint(
                symmetry_driven, symmetry_source, symmetry_axis));
        } catch (const std::invalid_argument&) {
            duplicate_symmetric_rejected = true;
        }
        require(duplicate_symmetric_rejected && symmetric.constraints.size() == 1,
                "Duplicate explicit Symmetric constraint was accepted");
        auto fixed_symmetric = zima::sketcher::Sketch::create_default();
        const auto fixed_symmetry_axis = fixed_symmetric.add_segment(
            0.0, -5.0, 0.0, 5.0, 1.0e-6, true);
        const auto fixed_symmetry_source = fixed_symmetric.add_point(-3.0, 2.0);
        const auto fixed_symmetry_driven = fixed_symmetric.add_point(4.0, 1.0);
        fixed_symmetric.find_point(fixed_symmetry_source)->fixed = true;
        fixed_symmetric.find_point(fixed_symmetry_driven)->fixed = true;
        const auto fixed_symmetric_before = fixed_symmetric;
        bool fixed_symmetric_rejected = false;
        try {
            static_cast<void>(fixed_symmetric.add_symmetric_constraint(
                fixed_symmetry_source, fixed_symmetry_driven,
                fixed_symmetry_axis));
        } catch (const std::runtime_error&) {
            fixed_symmetric_rejected = true;
        }
        require(fixed_symmetric_rejected &&
                    fixed_symmetric.points == fixed_symmetric_before.points &&
                    fixed_symmetric.constraints == fixed_symmetric_before.constraints,
                "Conflicting explicit Symmetric relation partially changed the Sketch");
        symmetric.remove_geometry(symmetry_axis);
        require(symmetric.constraints.empty() &&
                    symmetric.find_point(symmetry_source) != nullptr &&
                    symmetric.find_point(symmetry_driven) != nullptr,
                "Deleting a Symmetric axis retained its constraint or deleted its points");
        auto concentric = zima::sketcher::Sketch::create_default();
        const auto concentric_reference = concentric.add_circle(0.0, 0.0, 3.0);
        concentric.find_point(concentric.circles.front().center_point_id)->fixed = true;
        const auto concentric_arc = concentric.add_arc(
            10.0, 5.0, 14.0, 5.0, 10.0, 9.0);
        const auto concentric_ellipse = concentric.add_ellipse(
            -8.0, 6.0, -2.0, 6.0, -8.0, 8.0);
        const auto concentric_elliptical_arc = concentric.add_elliptical_arc(
            12.0, -10.0, 17.0, -10.0, 12.0, -7.0,
            17.0, -10.0, 12.0, -7.0);
        const auto arc_start_id = concentric.arcs.front().start_point_id;
        const auto arc_end_id = concentric.arcs.front().end_point_id;
        static_cast<void>(concentric.add_concentric_constraint(
            concentric_reference, concentric_arc));
        static_cast<void>(concentric.add_concentric_constraint(
            concentric_reference, concentric_ellipse));
        static_cast<void>(concentric.add_concentric_constraint(
            concentric_reference, concentric_elliptical_arc));
        const auto* concentric_center = concentric.find_point(
            concentric.circles.front().center_point_id);
        const auto* concentric_arc_center = concentric.find_point(
            concentric.arcs.front().center_point_id);
        const auto* concentric_ellipse_center = concentric.find_point(
            concentric.ellipses.front().center_point_id);
        const auto* concentric_elliptical_arc_center = concentric.find_point(
            concentric.elliptical_arcs.front().center_point_id);
        require(concentric.constraints.size() == 3 &&
                    std::hypot(concentric_arc_center->x - concentric_center->x,
                               concentric_arc_center->y - concentric_center->y) < 1.0e-8 &&
                    std::hypot(concentric_ellipse_center->x - concentric_center->x,
                               concentric_ellipse_center->y - concentric_center->y) < 1.0e-8 &&
                    std::hypot(
                        concentric_elliptical_arc_center->x - concentric_center->x,
                        concentric_elliptical_arc_center->y - concentric_center->y) <
                        1.0e-8 &&
                    std::abs(concentric.find_point(arc_start_id)->x - 4.0) < 1.0e-8 &&
                    std::abs(concentric.find_point(arc_start_id)->y) < 1.0e-8 &&
                    std::abs(concentric.find_point(arc_end_id)->x) < 1.0e-8 &&
                    std::abs(concentric.find_point(arc_end_id)->y - 4.0) < 1.0e-8,
                "Concentric did not translate every supported driven curve rigidly");
        const auto loaded_concentric = zima::sketcher::Sketch::from_serialized(
            concentric.serialized());
        require(loaded_concentric.constraints == concentric.constraints &&
                    loaded_concentric.points == concentric.points,
                "Concentric constraints did not survive Sketch serialization");
        bool duplicate_concentric_rejected = false;
        try {
            static_cast<void>(concentric.add_concentric_constraint(
                concentric_arc, concentric_reference));
        } catch (const std::invalid_argument&) {
            duplicate_concentric_rejected = true;
        }
        require(duplicate_concentric_rejected,
                "Reversed duplicate Concentric constraint was accepted");
        auto concentric_after_delete = loaded_concentric;
        concentric_after_delete.remove_geometry(concentric_arc);
        require(concentric_after_delete.constraints.size() == 2,
                "Deleting a concentric curve retained its owned constraint");
        auto fixed_concentric = zima::sketcher::Sketch::create_default();
        const auto fixed_concentric_reference =
            fixed_concentric.add_circle(0.0, 0.0, 2.0);
        const auto fixed_concentric_arc = fixed_concentric.add_arc(
            10.0, 0.0, 13.0, 0.0, 10.0, 3.0);
        fixed_concentric.find_point(
            fixed_concentric.arcs.front().start_point_id)->fixed = true;
        const auto fixed_concentric_before = fixed_concentric;
        bool fixed_concentric_rejected = false;
        try {
            static_cast<void>(fixed_concentric.add_concentric_constraint(
                fixed_concentric_reference, fixed_concentric_arc));
        } catch (const std::runtime_error&) {
            fixed_concentric_rejected = true;
        }
        require(fixed_concentric_rejected &&
                    fixed_concentric.points == fixed_concentric_before.points &&
                    fixed_concentric.constraints == fixed_concentric_before.constraints,
                "Blocked Concentric relation partially changed the Sketch");
        auto concentric_polygon = zima::sketcher::Sketch::create_default();
        const auto polygon_reference = concentric_polygon.add_circle(0.0, 0.0, 2.0);
        const auto driven_polygon = concentric_polygon.add_regular_polygon(
            10.0, 10.0, 14.0, 10.0, 6);
        static_cast<void>(concentric_polygon.add_concentric_constraint(
            polygon_reference, driven_polygon.support_circle_id));
        const auto* translated_polygon_center = concentric_polygon.find_point(
            concentric_polygon.circles[1].center_point_id);
        const auto* translated_polygon_vertex = concentric_polygon.find_point(
            driven_polygon.vertex_ids.front());
        require(std::hypot(translated_polygon_center->x, translated_polygon_center->y) <
                        1.0e-8 &&
                    std::abs(translated_polygon_vertex->x - 4.0) < 1.0e-8 &&
                    std::abs(translated_polygon_vertex->y) < 1.0e-8 &&
                    concentric_polygon.solve().status !=
                        zima::sketcher::SolveStatus::Conflicting,
                "Concentric did not translate PointOnCircle dependency closure");
        auto tangent = zima::sketcher::Sketch::create_default();
        const auto tangent_circle = tangent.add_circle(0.0, 5.0, 2.0);
        const auto tangent_line = tangent.add_segment(-5.0, 0.0, 5.0, 0.0);
        const auto tangent_line_first_id = tangent.segments.front().first_point_id;
        const auto tangent_line_second_id = tangent.segments.front().second_point_id;
        static_cast<void>(tangent.add_tangent_constraint(
            tangent_circle, tangent_line));
        const auto* tangent_line_first = tangent.find_point(tangent_line_first_id);
        const auto* tangent_line_second = tangent.find_point(tangent_line_second_id);
        require(tangent.constraints.size() == 3 &&
                    tangent.constraints.front().kind ==
                        zima::sketcher::ConstraintKind::Tangent &&
                    std::abs(tangent_line_first->x + 5.0) < 1.0e-8 &&
                    std::abs(tangent_line_first->y - 3.0) < 1.0e-8 &&
                    std::abs(tangent_line_second->x - 5.0) < 1.0e-8 &&
                    std::abs(tangent_line_second->y - 3.0) < 1.0e-8 &&
                    std::abs(tangent.circles.front().radius - 2.0) < 1.0e-8,
                "Tangent did not translate the driven segment rigidly");
        require(tangent.viewer_mesh().constraint_markers.front()
                    .participant_semantic_keys ==
                    std::vector<std::string>{
                        "circle:" + tangent_circle, "segment:" + tangent_line},
                "Tangent marker did not expose only its two geometries");
        const auto tangent_center_before = *tangent.find_point(
            tangent.circles.front().center_point_id);
        const auto tangent_first_before = *tangent.find_point(
            tangent.segments.front().first_point_id);
        require(tangent.translate_selection({}, {tangent_circle, tangent_line},
                    7.0, -2.0) &&
                    std::abs(tangent.find_point(
                        tangent.circles.front().center_point_id)->x -
                        (tangent_center_before.x + 7.0)) < 1.0e-9 &&
                    std::abs(tangent.find_point(
                        tangent.segments.front().first_point_id)->y -
                        (tangent_first_before.y - 2.0)) < 1.0e-9 &&
                    std::abs(tangent.circles.front().radius - 2.0) < 1.0e-9,
                "Rigid multi-selection drag changed shape or lost Tangent");
        const auto loaded_tangent = zima::sketcher::Sketch::from_serialized(
            tangent.serialized());
        require(loaded_tangent.constraints == tangent.constraints &&
                    loaded_tangent.points == tangent.points,
                "Tangent constraint did not survive Sketch serialization");
        auto axis_tangent = zima::sketcher::Sketch::create_default();
        const auto axis_circle = axis_tangent.add_circle(0.0, 2.0, 2.0);
        static_cast<void>(axis_tangent.add_tangent_constraint(
            "sketch_axis:x", axis_circle));
        const auto* axis_center = axis_tangent.find_point(
            axis_tangent.circles.front().center_point_id);
        require(axis_center != nullptr && std::abs(axis_center->y - 2.0) < 1.0e-8 &&
                    axis_tangent.constraints.front().geometry_id == "sketch_axis:x" &&
                    axis_tangent.solve().status !=
                        zima::sketcher::SolveStatus::Conflicting,
                "Circle tangent did not accept or solve against the base X axis");
        auto contact = zima::sketcher::Sketch::create_point(0.0, 0.0);
        const auto contact_id = contact.id;
        axis_tangent.points.push_back(std::move(contact));
        static_cast<void>(axis_tangent.add_point_on_circle_constraint(
            contact_id, axis_circle));
        static_cast<void>(axis_tangent.add_point_on_line_constraint(
            contact_id, "sketch_axis:x"));
        const auto* persisted_contact = axis_tangent.find_point(contact_id);
        require(persisted_contact != nullptr &&
                    std::abs(persisted_contact->x) < 1.0e-8 &&
                    std::abs(persisted_contact->y) < 1.0e-8 &&
                    std::ranges::count_if(axis_tangent.constraints,
                        [&](const auto& value) {
                            return value.first_point_id == contact_id;
                        }) == 2,
                "Circle C+T contact did not persist its own point on circle and axis");
        auto ui_circle_tangent = zima::sketcher::Sketch::create_default();
        const auto ui_circle = ui_circle_tangent.add_circle(0.0, 2.0, 2.0);
        auto ui_contact = zima::sketcher::Sketch::create_point(0.0, 0.0);
        const auto ui_contact_id = ui_contact.id;
        ui_circle_tangent.points.push_back(std::move(ui_contact));
        static_cast<void>(ui_circle_tangent.add_point_on_circle_constraint(
            ui_contact_id, ui_circle));
        static_cast<void>(ui_circle_tangent.add_point_on_line_constraint(
            ui_contact_id, "sketch_axis:x"));
        static_cast<void>(ui_circle_tangent.add_tangent_constraint(
            "sketch_axis:x", ui_circle, ui_contact_id));
        const auto ui_markers = ui_circle_tangent.viewer_mesh().constraint_markers;
        const auto ui_tangent_marker = std::ranges::find_if(
            ui_markers, [](const auto& marker) { return marker.label == "T"; });
        const auto persisted_tangent = std::ranges::find_if(
            ui_circle_tangent.constraints, [](const auto& value) {
                return value.kind == zima::sketcher::ConstraintKind::Tangent;
            });
        require(persisted_tangent != ui_circle_tangent.constraints.end() &&
                    persisted_tangent->first_point_id == ui_contact_id &&
                    ui_markers.size() == 3 &&
                    std::ranges::count_if(ui_markers, [](const auto& marker) {
                        return marker.label == "C";
                    }) == 2 &&
                    ui_tangent_marker != ui_markers.end() &&
                    std::abs(ui_tangent_marker->position.x) < 1.0e-8 &&
                    std::abs(ui_tangent_marker->position.y) < 1.0e-8,
                "Circle C+T did not expose its individual selectable relations");
        for (const double center_y : {-2.0, 2.0}) {
            auto signed_axis_contact = zima::sketcher::Sketch::create_default();
            const auto signed_circle = signed_axis_contact.add_circle(
                0.0, center_y, 2.0);
            auto signed_point = zima::sketcher::Sketch::create_point(0.0, 0.0);
            const auto signed_point_id = signed_point.id;
            signed_axis_contact.points.push_back(std::move(signed_point));
            // This is the order used by interactive circle creation: the
            // exact preview establishes T, then the persisted contact owns C
            // on the new circle and C on the selected base axis.
            static_cast<void>(signed_axis_contact.add_tangent_constraint(
                "sketch_axis:x", signed_circle, signed_point_id));
            static_cast<void>(signed_axis_contact.add_point_on_circle_constraint(
                signed_point_id, signed_circle));
            static_cast<void>(signed_axis_contact.add_point_on_line_constraint(
                signed_point_id, "sketch_axis:x"));
            require(signed_axis_contact.solve().status !=
                        zima::sketcher::SolveStatus::Conflicting &&
                    std::ranges::count_if(signed_axis_contact.constraints,
                        [&](const auto& value) {
                            return value.first_point_id == signed_point_id;
                        }) == 3,
                "Interactive circle C+T failed on one signed side of the base X axis");
        }
        for (const std::string axis_id : {std::string{"sketch_axis:x"},
                 std::string{"sketch_axis:y"}}) {
            for (const double side : {-1.0, 1.0}) {
                for (const bool reversed_order : {false, true}) {
                    auto radial_axis_contact =
                        zima::sketcher::Sketch::create_default();
                    constexpr double initial_radius = 4.0;
                    const double center_x = axis_id == "sketch_axis:x"
                        ? 3.0 : side * initial_radius;
                    const double center_y = axis_id == "sketch_axis:x"
                        ? side * initial_radius : -3.0;
                    const auto circle_id = radial_axis_contact.add_circle(
                        center_x, center_y, initial_radius);
                    auto contact = zima::sketcher::Sketch::create_point(
                        axis_id == "sketch_axis:x" ? center_x : 0.0,
                        axis_id == "sketch_axis:x" ? 0.0 : center_y);
                    const auto contact_id = contact.id;
                    radial_axis_contact.points.push_back(std::move(contact));
                    static_cast<void>(reversed_order
                        ? radial_axis_contact.add_tangent_constraint(
                              circle_id, axis_id, contact_id)
                        : radial_axis_contact.add_tangent_constraint(
                              axis_id, circle_id, contact_id));
                    static_cast<void>(radial_axis_contact
                        .add_point_on_circle_constraint(contact_id, circle_id));
                    static_cast<void>(radial_axis_contact
                        .add_point_on_line_constraint(contact_id, axis_id));
                    auto radius = radial_axis_contact
                        .create_circle_radius_dimension(circle_id);
                    radial_axis_contact.apply_dimension(radius);
                    const auto radial_before = radial_axis_contact;
                    const bool radius_edited =
                        radial_axis_contact.set_dimension_value(radius.id, 7.0);
                    require(radius_edited &&
                                radial_axis_contact.solve().maximum_residual < 1.0e-7,
                            "Circle C+T axis matrix rejected a radius edit");
                    const auto* edited_center = radial_axis_contact.find_point(
                        radial_axis_contact.circles.front().center_point_id);
                    const auto* edited_contact =
                        radial_axis_contact.find_point(contact_id);
                    require(std::abs(radial_axis_contact.circles.front().radius - 7.0) <
                                1.0e-9 &&
                                std::abs(axis_id == "sketch_axis:x"
                                    ? edited_center->y - side * 7.0
                                    : edited_center->x - side * 7.0) < 1.0e-7 &&
                                std::abs(axis_id == "sketch_axis:x"
                                    ? edited_contact->y : edited_contact->x) < 1.0e-8,
                            "Circle C+T radius edit lost its signed axis contact");
                    require(radial_axis_contact.set_dimension_value(
                                radius.id, initial_radius) &&
                                radial_axis_contact.solve().maximum_residual < 1.0e-7,
                            "Circle C+T axis matrix could not return its radius");
                    for (const auto& original_point : radial_before.points) {
                        const auto* returned =
                            radial_axis_contact.find_point(original_point.id);
                        require(returned != nullptr &&
                                    std::hypot(returned->x - original_point.x,
                                        returned->y - original_point.y) < 1.0e-6,
                                "Circle C+T axis matrix accumulated coordinate drift");
                    }
                    require(radial_axis_contact.constraints ==
                                radial_before.constraints &&
                                zima::sketcher::Sketch::from_serialized(
                                    radial_axis_contact.serialized()).constraints ==
                                    radial_axis_contact.constraints,
                            "Circle C+T axis matrix changed or lost its relations");
                }
            }
        }
        auto blocked_radial_contact = zima::sketcher::Sketch::create_default();
        const auto blocked_radial_circle =
            blocked_radial_contact.add_circle(0.0, 4.0, 4.0);
        auto blocked_contact = zima::sketcher::Sketch::create_point(0.0, 0.0);
        const auto blocked_contact_id = blocked_contact.id;
        blocked_radial_contact.points.push_back(std::move(blocked_contact));
        static_cast<void>(blocked_radial_contact.add_tangent_constraint(
            blocked_radial_circle, "sketch_axis:x", blocked_contact_id));
        static_cast<void>(blocked_radial_contact.add_point_on_circle_constraint(
            blocked_contact_id, blocked_radial_circle));
        static_cast<void>(blocked_radial_contact.add_point_on_line_constraint(
            blocked_contact_id, "sketch_axis:x"));
        auto blocked_radius = blocked_radial_contact.create_circle_radius_dimension(
            blocked_radial_circle);
        blocked_radial_contact.apply_dimension(blocked_radius);
        blocked_radial_contact.find_point(
            blocked_radial_contact.circles.front().center_point_id)->fixed = true;
        const auto blocked_radial_before = blocked_radial_contact;
        require(!blocked_radial_contact.set_dimension_value(
                    blocked_radius.id, 7.0) &&
                    blocked_radial_contact.points == blocked_radial_before.points &&
                    blocked_radial_contact.circles == blocked_radial_before.circles &&
                    blocked_radial_contact.constraints ==
                        blocked_radial_before.constraints &&
                    blocked_radial_contact.dimensions ==
                        blocked_radial_before.dimensions,
                "Blocked Circle C+T radius edit was not rejected atomically");
        for (const std::string axis_id : {std::string{"sketch_axis:x"},
                 std::string{"sketch_axis:y"}}) {
            for (const double side : {-1.0, 1.0}) {
                for (const bool reversed_order : {false, true}) {
                    auto elliptic_axis_contact =
                        zima::sketcher::Sketch::create_default();
                    constexpr double major_radius = 5.0;
                    constexpr double minor_radius = 2.0;
                    const double center_x = axis_id == "sketch_axis:x"
                        ? 3.0 : side * minor_radius;
                    const double center_y = axis_id == "sketch_axis:x"
                        ? side * minor_radius : -3.0;
                    const auto ellipse_id = axis_id == "sketch_axis:x"
                        ? elliptic_axis_contact.add_ellipse(
                              center_x, center_y,
                              center_x + major_radius, center_y,
                              center_x, center_y + minor_radius)
                        : elliptic_axis_contact.add_ellipse(
                              center_x, center_y,
                              center_x, center_y + major_radius,
                              center_x - minor_radius, center_y);
                    auto contact = zima::sketcher::Sketch::create_point(
                        axis_id == "sketch_axis:x" ? center_x : 0.0,
                        axis_id == "sketch_axis:x" ? 0.0 : center_y);
                    const auto contact_id = contact.id;
                    elliptic_axis_contact.points.push_back(std::move(contact));
                    static_cast<void>(reversed_order
                        ? elliptic_axis_contact.add_tangent_constraint(
                              ellipse_id, axis_id, contact_id)
                        : elliptic_axis_contact.add_tangent_constraint(
                              axis_id, ellipse_id, contact_id));
                    static_cast<void>(elliptic_axis_contact
                        .add_point_on_circle_constraint(contact_id, ellipse_id));
                    static_cast<void>(elliptic_axis_contact
                        .add_point_on_line_constraint(contact_id, axis_id));
                    auto minor_dimension = elliptic_axis_contact
                        .create_ellipse_radius_dimension(ellipse_id, false);
                    elliptic_axis_contact.apply_dimension(minor_dimension);
                    const auto elliptic_before = elliptic_axis_contact;
                    require(elliptic_axis_contact.set_dimension_value(
                                minor_dimension.id, 3.5) &&
                                elliptic_axis_contact.solve().maximum_residual < 1.0e-7,
                            "Ellipse C+T axis matrix rejected a minor-radius edit");
                    const auto* edited_center = elliptic_axis_contact.find_point(
                        elliptic_axis_contact.ellipses.front().center_point_id);
                    const auto* edited_contact =
                        elliptic_axis_contact.find_point(contact_id);
                    require(std::abs(elliptic_axis_contact.ellipses.front()
                                    .minor_radius - 3.5) < 1.0e-9 &&
                                std::abs(axis_id == "sketch_axis:x"
                                    ? edited_center->y - side * 3.5
                                    : edited_center->x - side * 3.5) < 1.0e-7 &&
                                std::abs(axis_id == "sketch_axis:x"
                                    ? edited_contact->y : edited_contact->x) < 1.0e-8,
                            "Ellipse C+T minor-radius edit lost its axis contact");
                    require(elliptic_axis_contact.set_dimension_value(
                                minor_dimension.id, minor_radius) &&
                                elliptic_axis_contact.solve().maximum_residual < 1.0e-7,
                            "Ellipse C+T axis matrix could not return its minor radius");
                    for (const auto& original_point : elliptic_before.points) {
                        const auto* returned =
                            elliptic_axis_contact.find_point(original_point.id);
                        require(returned != nullptr &&
                                    std::hypot(returned->x - original_point.x,
                                        returned->y - original_point.y) < 1.0e-6,
                                "Ellipse C+T axis matrix accumulated coordinate drift");
                    }
                }
            }
        }
        for (const double side : {1.0,-1.0}) {
            auto equal=zima::sketcher::Sketch::create_default();
            const auto first=equal.add_circle(0,0,2),second=equal.add_circle(10,0,2);
            for(const auto circle:std::vector(equal.circles)) {
                equal.set_point_fixed(circle.center_point_id,true);
                equal.apply_dimension(equal.create_circle_radius_dimension(circle.id));
            }
            const auto id=equal.add_common_tangent_segment(first,{0,side*2},second,{10,side*2});
            const auto line=std::ranges::find_if(equal.segments,[&](const auto& value){return value.id==id;});
            require(line!=equal.segments.end() && std::abs(equal.find_point(line->first_point_id)->y-side*2)<1e-7 &&
                std::abs(equal.find_point(line->second_point_id)->y-side*2)<1e-7,
                "Common tangent lost the selected branch of fixed equal circles");
            equal.validate();
        }
        {
            auto equal=zima::sketcher::Sketch::create_default();
            const auto first=equal.add_circle(0,0,2),second=equal.add_circle(10,0,2);
            static_cast<void>(equal.add_common_tangent_segment(first,{2,0},second,{8,0}));
            require(equal.segments.size()==1,"Facing clicks on equal circles failed to select a common tangent");
            equal.validate();
        }
        auto common_tangent = zima::sketcher::Sketch::create_default();
        const auto common_first = common_tangent.add_circle(0.0, 0.0, 2.0);
        const auto common_second = common_tangent.add_circle(10.0, 0.0, 3.0);
        const auto common_segment = common_tangent.add_common_tangent_segment(
            common_first, {0.0, 2.0}, common_second, {10.0, 3.0});
        const auto created_common = std::find_if(common_tangent.segments.begin(),
            common_tangent.segments.end(), [&](const auto& value) {
                return value.id == common_segment;
            });
        require(created_common != common_tangent.segments.end(),
            "Common tangent did not create its segment");
        require(std::count_if(common_tangent.constraints.begin(),
                    common_tangent.constraints.end(), [&](const auto& constraint) {
                        return constraint.kind ==
                                zima::sketcher::ConstraintKind::Tangent &&
                            (constraint.geometry_id == common_segment ||
                             constraint.second_geometry_id == common_segment);
                    }) == 2,
            "Common tangent does not persist both tangent relations");
        auto lower_common_tangent = zima::sketcher::Sketch::create_default();
        const auto lower_first = lower_common_tangent.add_circle(0.0, 0.0, 2.0);
        const auto lower_second = lower_common_tangent.add_circle(10.0, 0.0, 3.0);
        const auto lower_segment_id =
            lower_common_tangent.add_common_tangent_segment(
                lower_first, {0.0, -2.0}, lower_second, {10.0, -3.0});
        const auto lower_segment = std::ranges::find_if(
            lower_common_tangent.segments, [&](const auto& value) {
                return value.id == lower_segment_id;
            });
        require(lower_segment != lower_common_tangent.segments.end() &&
                lower_common_tangent.find_point(
                    lower_segment->first_point_id)->y < 0.0 &&
                lower_common_tangent.find_point(
                    lower_segment->second_point_id)->y < 0.0,
            "Common tangent ignored the lower click-selected branch");
        auto common_elliptic_tangent =
            zima::sketcher::Sketch::create_default();
        const auto common_ellipse = common_elliptic_tangent.add_ellipse(
            0.0, 0.0, 4.0, 0.0, 0.0, 2.0);
        const auto common_circle = common_elliptic_tangent.add_circle(
            12.0, 0.0, 3.0);
        static_cast<void>(common_elliptic_tangent.add_common_tangent_segment(
            common_ellipse, {0.0, 2.0}, common_circle, {12.0, 3.0}));
        require(common_elliptic_tangent.solve().status !=
                    zima::sketcher::SolveStatus::Conflicting &&
                std::count_if(common_elliptic_tangent.constraints.begin(),
                    common_elliptic_tangent.constraints.end(),
                    [](const auto& constraint) {
                        return constraint.kind ==
                            zima::sketcher::ConstraintKind::Tangent;
                    }) == 2,
            "Common ellipse/circle tangent is not parametrically stable");
        auto common_spline_tangent = zima::sketcher::Sketch::create_default();
        const auto common_first_spline = common_spline_tangent.add_bspline(
            {{-2.0, -2.0}, {2.0, -2.0}, {2.0, 2.0}, {-2.0, 2.0}},
            1, true);
        const auto common_second_spline = common_spline_tangent.add_bspline(
            {{8.0, -2.0}, {12.0, -2.0}, {12.0, 2.0}, {8.0, 2.0}},
            1, true);
        static_cast<void>(common_spline_tangent.add_common_tangent_segment(
            common_first_spline, {0.0, 2.0},
            common_second_spline, {10.0, 2.0}));
        require(common_spline_tangent.solve().status !=
                    zima::sketcher::SolveStatus::Conflicting,
            "Common B-spline tangent is not parametrically stable");
        bool duplicate_tangent_rejected = false;
        try {
            static_cast<void>(tangent.add_tangent_constraint(
                tangent_line, tangent_circle));
        } catch (const std::invalid_argument&) {
            duplicate_tangent_rejected = true;
        }
        require(duplicate_tangent_rejected,
                "Reversed duplicate Tangent constraint was accepted");
        auto tangent_from_contact = zima::sketcher::Sketch::create_default();
        const auto contact_circle = tangent_from_contact.add_circle(0.0, 0.0, 5.0);
        const auto contact_line = tangent_from_contact.add_segment(
            5.0, 0.0, 5.0, 8.0);
        const auto contact_segment = std::find_if(
            tangent_from_contact.segments.begin(),
            tangent_from_contact.segments.end(),
            [&](const auto& value) { return value.id == contact_line; });
        const auto contact_point_id = contact_segment->first_point_id;
        static_cast<void>(tangent_from_contact.add_point_on_circle_constraint(
            contact_point_id, contact_circle));
        static_cast<void>(tangent_from_contact.add_tangent_constraint(
            contact_circle, contact_line, contact_point_id));
        const auto contact_markers =
            tangent_from_contact.viewer_mesh().constraint_markers;
        require(tangent_from_contact.constraints.size() == 2 &&
                    tangent_from_contact.constraints[0].kind ==
                        zima::sketcher::ConstraintKind::PointOnCircle &&
                    tangent_from_contact.constraints[1].kind ==
                        zima::sketcher::ConstraintKind::Tangent &&
                    contact_markers.size() == 2 &&
                    contact_markers[0].label == "C" &&
                    contact_markers[1].label == "T" &&
                    contact_markers[0].reference.semantic_key !=
                        contact_markers[1].reference.semantic_key &&
                    std::abs(contact_markers[0].position.x - 5.0) < 1.0e-9 &&
                    std::abs(contact_markers[0].position.y) < 1.0e-9 &&
                    std::abs(contact_markers[1].position.x - 5.0) < 1.0e-9 &&
                    std::abs(contact_markers[1].position.y) < 1.0e-9 &&
                    tangent_from_contact.solve().status !=
                        zima::sketcher::SolveStatus::Conflicting,
                "Tangent continuation did not preserve its explicit C + T contact");

        // A point is the shared topological node of the Segment and its C
        // relation to the Circle.  Editing either geometric parameter must
        // drive the remaining dependency graph instead of treating that
        // shared node as two competing endpoints.
        auto dimensioned_tangent_chain =
            zima::sketcher::Sketch::create_default();
        const auto dimensioned_tangent_circle =
            dimensioned_tangent_chain.add_circle(0.0, 0.0, 5.0);
        const auto dimensioned_tangent_segment =
            dimensioned_tangent_chain.add_segment(5.0, 0.0, 5.0, 10.0);
        const auto dimensioned_tangent_contact =
            dimensioned_tangent_chain.segments.front().first_point_id;
        static_cast<void>(dimensioned_tangent_chain
            .add_point_on_circle_constraint(
                dimensioned_tangent_contact, dimensioned_tangent_circle));
        static_cast<void>(dimensioned_tangent_chain.add_tangent_constraint(
            dimensioned_tangent_circle, dimensioned_tangent_segment,
            dimensioned_tangent_contact));
        auto tangent_radius = dimensioned_tangent_chain
            .create_circle_radius_dimension(dimensioned_tangent_circle);
        dimensioned_tangent_chain.apply_dimension(tangent_radius);
        static_cast<void>(dimensioned_tangent_chain
            .add_point_reference_constraint(
                dimensioned_tangent_chain.circles.front().center_point_id,
                "sketch_origin"));
        const bool tangent_radius_edited =
            dimensioned_tangent_chain.set_dimension_value(
                tangent_radius.id, 7.0);
        if (!tangent_radius_edited) {
            auto diagnostic = dimensioned_tangent_chain;
            diagnostic.circles.front().radius = 7.0;
            diagnostic.dimensions.front().value = 7.0;
            const auto diagnostic_result = diagnostic.solve();
            throw std::runtime_error(
                "Circle C+T radius dimension did not drive its Segment contact; "
                "manual solve status=" +
                std::to_string(static_cast<int>(diagnostic_result.status)) +
                ", residual=" +
                std::to_string(diagnostic_result.maximum_residual));
        }
        const auto* radius_center = dimensioned_tangent_chain.find_point(
            dimensioned_tangent_chain.circles.front().center_point_id);
        const auto* radius_contact = dimensioned_tangent_chain.find_point(
            dimensioned_tangent_contact);
        const auto radius_other_id =
            dimensioned_tangent_chain.segments.front().second_point_id;
        const auto* radius_other = dimensioned_tangent_chain.find_point(
            radius_other_id);
        const double radial_x = radius_contact->x - radius_center->x;
        const double radial_y = radius_contact->y - radius_center->y;
        const double tangent_x = radius_other->x - radius_contact->x;
        const double tangent_y = radius_other->y - radius_contact->y;
        require(std::abs(std::hypot(radial_x, radial_y) - 7.0) < 1.0e-7 &&
                    std::abs(radial_x * tangent_x + radial_y * tangent_y) <
                        1.0e-7 &&
                    dimensioned_tangent_chain.solve().status !=
                        zima::sketcher::SolveStatus::Conflicting,
            "Circle radius edit lost its one-point C+T topology");
        auto tangent_length = dimensioned_tangent_chain
            .create_segment_dimension(dimensioned_tangent_segment);
        dimensioned_tangent_chain.apply_dimension(tangent_length);
        require(dimensioned_tangent_chain.set_dimension_value(
                    tangent_length.id, 14.0),
            "C+T Segment length dimension did not drive the free endpoint");
        const auto* length_contact = dimensioned_tangent_chain.find_point(
            dimensioned_tangent_contact);
        const auto* length_other = dimensioned_tangent_chain.find_point(
            radius_other_id);
        require(std::abs(std::hypot(
                    length_other->x - length_contact->x,
                    length_other->y - length_contact->y) - 14.0) < 1.0e-7 &&
                    dimensioned_tangent_chain.solve().status !=
                        zima::sketcher::SolveStatus::Conflicting,
            "Edited C+T Segment length did not converge");
        auto dragged_tangent_chain = dimensioned_tangent_chain;
        require(dragged_tangent_chain.move_point(
                    radius_other_id, 12.0, 15.0),
            "Dragging the free C+T Segment endpoint did not move its contact");
        const auto* dragged_center = dragged_tangent_chain.find_point(
            dragged_tangent_chain.circles.front().center_point_id);
        const auto* dragged_contact = dragged_tangent_chain.find_point(
            dimensioned_tangent_contact);
        const auto* dragged_other = dragged_tangent_chain.find_point(
            radius_other_id);
        const double dragged_radial_x =
            dragged_contact->x - dragged_center->x;
        const double dragged_radial_y =
            dragged_contact->y - dragged_center->y;
        const double dragged_line_x = dragged_other->x - dragged_contact->x;
        const double dragged_line_y = dragged_other->y - dragged_contact->y;
        require(std::hypot(dragged_other->x - 12.0,
                    dragged_other->y - 15.0) < 1.0e-7 &&
                    std::abs(std::hypot(
                        dragged_radial_x, dragged_radial_y) - 7.0) < 1.0e-7 &&
                    std::abs(dragged_radial_x * dragged_line_x +
                        dragged_radial_y * dragged_line_y) < 1.0e-7,
            "Dragged C+T chain lost its cursor point, radius, or tangency");

        auto radial_contact_drag = zima::sketcher::Sketch::create_default();
        const auto radial_circle =
            radial_contact_drag.add_circle(0.0, 0.0, 5.0);
        const auto radial_segment =
            radial_contact_drag.add_segment(5.0, 0.0, 5.0, 10.0);
        const auto radial_contact =
            radial_contact_drag.segments.front().first_point_id;
        const auto radial_other =
            radial_contact_drag.segments.front().second_point_id;
        static_cast<void>(radial_contact_drag.add_point_on_circle_constraint(
            radial_contact, radial_circle));
        static_cast<void>(radial_contact_drag.add_tangent_constraint(
            radial_circle, radial_segment, radial_contact));
        require(radial_contact_drag.move_point(radial_contact, 8.0, 0.0),
            "Dragging a C+T contact did not resize its free Circle");
        const auto* radial_center = radial_contact_drag.find_point(
            radial_contact_drag.circles.front().center_point_id);
        const auto* moved_radial_contact =
            radial_contact_drag.find_point(radial_contact);
        const auto* moved_radial_other =
            radial_contact_drag.find_point(radial_other);
        require(std::hypot(radial_center->x, radial_center->y) < 1.0e-7 &&
                    std::abs(radial_contact_drag.circles.front().radius - 8.0) <
                        1.0e-7 &&
                    std::hypot(moved_radial_contact->x - 8.0,
                        moved_radial_contact->y) < 1.0e-7 &&
                    std::hypot(moved_radial_other->x - 8.0,
                        moved_radial_other->y - 10.0) < 1.0e-7,
            "C+T contact drag moved the Circle centre or lost its tangent arm");

        auto angular_tangent = zima::sketcher::Sketch::create_default();
        const auto angular_circle = angular_tangent.add_circle(0.0, 0.0, 5.0);
        const auto angular_segment =
            angular_tangent.add_segment(5.0, 0.0, 5.0, 10.0);
        const auto angular_contact =
            angular_tangent.segments.front().first_point_id;
        static_cast<void>(angular_tangent.add_point_on_circle_constraint(
            angular_contact, angular_circle));
        static_cast<void>(angular_tangent.add_tangent_constraint(
            angular_circle, angular_segment, angular_contact));
        auto angular_dimension = angular_tangent.create_segment_dimension(
            angular_segment, zima::sketcher::DimensionKind::Angle);
        angular_tangent.apply_dimension(angular_dimension);
        require(angular_tangent.set_dimension_value(
                    angular_dimension.id, 45.0),
            "Angular dimension did not drive a Circle C+T Segment");
        const auto* angular_center = angular_tangent.find_point(
            angular_tangent.circles.front().center_point_id);
        const auto* moved_angular_contact =
            angular_tangent.find_point(angular_contact);
        const auto* moved_angular_first = angular_tangent.find_point(
            angular_tangent.segments.front().first_point_id);
        const auto* moved_angular_second = angular_tangent.find_point(
            angular_tangent.segments.front().second_point_id);
        const double angular_dx =
            moved_angular_second->x - moved_angular_first->x;
        const double angular_dy =
            moved_angular_second->y - moved_angular_first->y;
        const double angular_radial_x =
            moved_angular_contact->x - angular_center->x;
        const double angular_radial_y =
            moved_angular_contact->y - angular_center->y;
        require(std::hypot(angular_center->x, angular_center->y) < 1.0e-7 &&
                    std::abs(angular_tangent.circles.front().radius - 5.0) <
                        1.0e-7 &&
                    std::abs(std::atan2(angular_dy, angular_dx) *
                            180.0 / 3.14159265358979323846 - 45.0) < 1.0e-7 &&
                    std::abs(angular_radial_x * angular_dx +
                        angular_radial_y * angular_dy) < 1.0e-7 &&
                    angular_tangent.solve().status !=
                        zima::sketcher::SolveStatus::Conflicting,
            "Edited C+T angle moved the Circle or lost angle/tangency");
        for (const double side : {-1.0, 1.0}) {
            for (const bool contact_is_first : {false, true}) {
                auto ordered_chain = zima::sketcher::Sketch::create_default();
                const auto ordered_circle =
                    ordered_chain.add_circle(0.0, 0.0, 4.0);
                const std::array contact{side * 4.0, 0.0};
                const std::array other{side * 4.0, 6.0};
                const auto ordered_segment = contact_is_first
                    ? ordered_chain.add_segment(
                          contact[0], contact[1], other[0], other[1])
                    : ordered_chain.add_segment(
                          other[0], other[1], contact[0], contact[1]);
                const auto& ordered_geometry = ordered_chain.segments.front();
                const auto ordered_contact = contact_is_first
                    ? ordered_geometry.first_point_id
                    : ordered_geometry.second_point_id;
                const auto ordered_other = contact_is_first
                    ? ordered_geometry.second_point_id
                    : ordered_geometry.first_point_id;
                static_cast<void>(ordered_chain.add_point_on_circle_constraint(
                    ordered_contact, ordered_circle));
                static_cast<void>(contact_is_first
                    ? ordered_chain.add_tangent_constraint(
                          ordered_circle, ordered_segment, ordered_contact)
                    : ordered_chain.add_tangent_constraint(
                          ordered_segment, ordered_circle, ordered_contact));
                auto ordered_radius =
                    ordered_chain.create_circle_radius_dimension(ordered_circle);
                ordered_chain.apply_dimension(ordered_radius);
                static_cast<void>(ordered_chain.add_point_reference_constraint(
                    ordered_chain.circles.front().center_point_id,
                    "sketch_origin"));
                auto ordered_length =
                    ordered_chain.create_segment_dimension(ordered_segment);
                ordered_chain.apply_dimension(ordered_length);
                require(ordered_chain.set_dimension_value(
                            ordered_radius.id, 6.0) &&
                            ordered_chain.set_dimension_value(
                                ordered_length.id, 9.0),
                    "C+T radius/length edit depends on selection or endpoint order");
                const auto* ordered_center = ordered_chain.find_point(
                    ordered_chain.circles.front().center_point_id);
                const auto* ordered_contact_point =
                    ordered_chain.find_point(ordered_contact);
                const auto* ordered_other_point =
                    ordered_chain.find_point(ordered_other);
                const double ordered_rx =
                    ordered_contact_point->x - ordered_center->x;
                const double ordered_ry =
                    ordered_contact_point->y - ordered_center->y;
                const double ordered_tx =
                    ordered_other_point->x - ordered_contact_point->x;
                const double ordered_ty =
                    ordered_other_point->y - ordered_contact_point->y;
                require(std::abs(std::hypot(ordered_rx, ordered_ry) - 6.0) <
                            1.0e-7 &&
                            std::abs(std::hypot(ordered_tx, ordered_ty) - 9.0) <
                                1.0e-7 &&
                            std::abs(ordered_rx * ordered_tx +
                                ordered_ry * ordered_ty) < 1.0e-7,
                    "Ordered C+T matrix lost radius, length, or tangency");
            }
        }
        auto tangent_after_delete = loaded_tangent;
        tangent_after_delete.remove_geometry(tangent_circle);
        require(tangent_after_delete.constraints.size()==1 &&
                    tangent_after_delete.constraints.front().kind==zima::sketcher::ConstraintKind::PointOnLine &&
                    tangent_after_delete.constraints.front().geometry_id==tangent_line &&
                    tangent_after_delete.segments.size() == 1,
                "Deleting tangent geometry retained its constraint");
        auto tangent_polygon = zima::sketcher::Sketch::create_default();
        const auto polygon_tangent_line = tangent_polygon.add_segment(
            -10.0, 0.0, 10.0, 0.0);
        const auto tangent_polygon_result = tangent_polygon.add_regular_polygon(
            0.0, 5.0, 2.0, 5.0, 6);
        static_cast<void>(tangent_polygon.add_tangent_constraint(
            polygon_tangent_line, tangent_polygon_result.support_circle_id));
        const auto* tangent_polygon_center = tangent_polygon.find_point(
            tangent_polygon.circles.front().center_point_id);
        const auto* tangent_polygon_vertex = tangent_polygon.find_point(
            tangent_polygon_result.vertex_ids.front());
        require(std::abs(tangent_polygon_center->x) < 1.0e-8 &&
                    std::abs(tangent_polygon_center->y - 2.0) < 1.0e-8 &&
                    std::abs(tangent_polygon_vertex->x - 2.0) < 1.0e-8 &&
                    std::abs(tangent_polygon_vertex->y - 2.0) < 1.0e-8,
                "Tangent did not translate the driven circular dependency closure");
        auto tangent_arc = zima::sketcher::Sketch::create_default();
        const auto arc_tangent_line = tangent_arc.add_segment(
            -5.0, 0.0, 5.0, 0.0);
        const auto driven_tangent_arc = tangent_arc.add_arc(
            0.0, 5.0, -2.0, 5.0, 2.0, 5.0);
        static_cast<void>(tangent_arc.add_tangent_constraint(
            arc_tangent_line, driven_tangent_arc));
        require(std::abs(tangent_arc.find_point(
                    tangent_arc.arcs.front().center_point_id)->y - 2.0) < 1.0e-8 &&
                    std::abs(tangent_arc.find_point(
                        tangent_arc.arcs.front().start_point_id)->y - 2.0) < 1.0e-8 &&
                    tangent_arc.solve().status !=
                        zima::sketcher::SolveStatus::Conflicting,
                "Tangent did not preserve a driven circular arc");
        auto endpoint_tangent_arc = zima::sketcher::Sketch::create_default();
        const auto endpoint_arc = endpoint_tangent_arc.add_arc(
            0.0, 0.0, 0.0, -5.0, 5.0, 0.0);
        const auto endpoint_segment = endpoint_tangent_arc.add_segment(
            5.0, 0.0, 5.0, 5.0);
        const auto endpoint_arc_value = std::ranges::find_if(
            endpoint_tangent_arc.arcs, [&](const auto& value) {
                return value.id == endpoint_arc;
            });
        const auto endpoint_segment_value = std::ranges::find_if(
            endpoint_tangent_arc.segments, [&](const auto& value) {
                return value.id == endpoint_segment;
            });
        require(endpoint_arc_value->end_point_id ==
                    endpoint_segment_value->first_point_id,
                "Endpoint Tangent fixture did not share one topology point");
        const auto tangent_free_endpoint =
            endpoint_segment_value->second_point_id;
        static_cast<void>(endpoint_tangent_arc.add_tangent_constraint(
            endpoint_arc, endpoint_segment));
        require(endpoint_tangent_arc.move_point(
                    tangent_free_endpoint, 7.0, 8.0),
                "Dragging a Segment tangent to an Arc endpoint was rejected");
        const auto* dragged_endpoint_arc_center = endpoint_tangent_arc.find_point(
            endpoint_tangent_arc.arcs.front().center_point_id);
        const auto* dragged_endpoint_arc_contact = endpoint_tangent_arc.find_point(
            endpoint_tangent_arc.arcs.front().end_point_id);
        const auto* dragged_endpoint_tangent_end = endpoint_tangent_arc.find_point(
            tangent_free_endpoint);
        const double moved_radius_x =
            dragged_endpoint_arc_contact->x - dragged_endpoint_arc_center->x;
        const double moved_radius_y =
            dragged_endpoint_arc_contact->y - dragged_endpoint_arc_center->y;
        const double moved_tangent_x =
            dragged_endpoint_tangent_end->x - dragged_endpoint_arc_contact->x;
        const double moved_tangent_y =
            dragged_endpoint_tangent_end->y - dragged_endpoint_arc_contact->y;
        require(std::abs(dragged_endpoint_tangent_end->x - 7.0) < 1.0e-8 &&
                    std::abs(dragged_endpoint_tangent_end->y - 8.0) < 1.0e-8 &&
                    std::abs(std::hypot(moved_radius_x, moved_radius_y) -
                        5.0) < 1.0e-7 &&
                    std::abs(moved_radius_x * moved_tangent_x +
                        moved_radius_y * moved_tangent_y) < 1.0e-7 &&
                    endpoint_tangent_arc.solve().status !=
                        zima::sketcher::SolveStatus::Conflicting,
                "Dragged Segment endpoint lost its Arc endpoint tangency");
        auto outside_tangent_arc = zima::sketcher::Sketch::create_default();
        const auto outside_tangent_line = outside_tangent_arc.add_segment(
            -5.0, 0.0, 5.0, 0.0);
        const auto outside_arc = outside_tangent_arc.add_arc(
            0.0, 5.0, 2.0, 5.0, -2.0, 5.0);
        const auto outside_tangent_before = outside_tangent_arc;
        bool outside_tangent_rejected = false;
        try {
            static_cast<void>(outside_tangent_arc.add_tangent_constraint(
                outside_tangent_line, outside_arc));
        } catch (const std::invalid_argument&) {
            outside_tangent_rejected = true;
        }
        require(outside_tangent_rejected &&
                    outside_tangent_arc.points == outside_tangent_before.points &&
                    outside_tangent_arc.arcs == outside_tangent_before.arcs &&
                    outside_tangent_arc.constraints ==
                        outside_tangent_before.constraints,
                "Tangent accepted a contact outside the selected arc");
        auto outside_tangent_segment = zima::sketcher::Sketch::create_default();
        const auto short_tangent_line = outside_tangent_segment.add_segment(
            10.0, 0.0, 20.0, 0.0);
        const auto distant_tangent_circle = outside_tangent_segment.add_circle(
            0.0, 5.0, 2.0);
        bool outside_segment_rejected = false;
        try {
            static_cast<void>(outside_tangent_segment.add_tangent_constraint(
                short_tangent_line, distant_tangent_circle));
        } catch (const std::invalid_argument&) {
            outside_segment_rejected = true;
        }
        require(outside_segment_rejected &&
                    outside_tangent_segment.constraints.empty(),
                "Tangent accepted a contact outside the finite segment");
        auto fixed_tangent = zima::sketcher::Sketch::create_default();
        const auto fixed_tangent_circle = fixed_tangent.add_circle(0.0, 5.0, 2.0);
        const auto fixed_tangent_line = fixed_tangent.add_segment(
            -5.0, 0.0, 5.0, 0.0);
        fixed_tangent.find_point(
            fixed_tangent.segments.front().first_point_id)->fixed = true;
        const auto fixed_tangent_before = fixed_tangent;
        bool fixed_tangent_rejected = false;
        try {
            static_cast<void>(fixed_tangent.add_tangent_constraint(
                fixed_tangent_circle, fixed_tangent_line));
        } catch (const std::runtime_error&) {
            fixed_tangent_rejected = true;
        }
        require(fixed_tangent_rejected &&
                    fixed_tangent.points == fixed_tangent_before.points &&
                    fixed_tangent.constraints == fixed_tangent_before.constraints,
                "Blocked Tangent relation partially changed the Sketch");
        auto tangent_ellipse = zima::sketcher::Sketch::create_default();
        const auto ellipse_tangent_line = tangent_ellipse.add_segment(
            -10.0, 0.0, 10.0, 0.0);
        const auto driven_tangent_ellipse = tangent_ellipse.add_ellipse(
            0.0, 5.0, 4.0, 5.0, 0.0, 7.0);
        static_cast<void>(tangent_ellipse.add_tangent_constraint(
            ellipse_tangent_line, driven_tangent_ellipse));
        const auto* driven_ellipse_center = tangent_ellipse.find_point(
            tangent_ellipse.ellipses.front().center_point_id);
        const auto* driven_ellipse_major = tangent_ellipse.find_point(
            tangent_ellipse.ellipses.front().major_point_id);
        const auto* driven_ellipse_minor = tangent_ellipse.find_point(
            tangent_ellipse.ellipses.front().minor_point_id);
        require(std::abs(driven_ellipse_center->y - 2.0) < 1.0e-8 &&
                    std::abs(driven_ellipse_major->y - 2.0) < 1.0e-8 &&
                    std::abs(driven_ellipse_minor->y - 4.0) < 1.0e-8,
                "Tangent did not translate a driven ellipse rigidly");
        const auto loaded_tangent_ellipse =
            zima::sketcher::Sketch::from_serialized(tangent_ellipse.serialized());
        require(loaded_tangent_ellipse.constraints == tangent_ellipse.constraints &&
                    loaded_tangent_ellipse.ellipses == tangent_ellipse.ellipses,
                "Ellipse Tangent constraint did not survive serialization");
        auto rotated_tangent_ellipse = zima::sketcher::Sketch::create_default();
        const auto rotated_tangent_line = rotated_tangent_ellipse.add_segment(
            -10.0, 0.0, 10.0, 0.0);
        constexpr double root_half = 0.70710678118654752440;
        const auto rotated_ellipse = rotated_tangent_ellipse.add_ellipse(
            0.0, 8.0,
            4.0 * root_half, 8.0 + 4.0 * root_half,
            -2.0 * root_half, 8.0 + 2.0 * root_half);
        static_cast<void>(rotated_tangent_ellipse.add_tangent_constraint(
            rotated_tangent_line, rotated_ellipse));
        require(std::abs(rotated_tangent_ellipse.find_point(
                    rotated_tangent_ellipse.ellipses.front().center_point_id)->y -
                    std::sqrt(10.0)) < 1.0e-8,
                "Tangent used an axis-aligned approximation for a rotated ellipse");
        auto tangent_elliptical_arc = zima::sketcher::Sketch::create_default();
        const auto elliptical_arc_tangent_line =
            tangent_elliptical_arc.add_segment(-10.0, 0.0, 10.0, 0.0);
        const auto driven_tangent_elliptical_arc =
            tangent_elliptical_arc.add_elliptical_arc(
                0.0, 5.0, 4.0, 5.0, 0.0, 7.0,
                -4.0, 5.0, 4.0, 5.0);
        static_cast<void>(tangent_elliptical_arc.add_tangent_constraint(
            elliptical_arc_tangent_line, driven_tangent_elliptical_arc));
        require(std::abs(tangent_elliptical_arc.find_point(
                    tangent_elliptical_arc.elliptical_arcs.front().center_point_id)->y -
                    2.0) < 1.0e-8 &&
                    tangent_elliptical_arc.solve().status !=
                        zima::sketcher::SolveStatus::Conflicting,
                "Tangent did not preserve a driven elliptical arc");
        auto outside_tangent_elliptical_arc =
            zima::sketcher::Sketch::create_default();
        const auto outside_elliptical_arc_line =
            outside_tangent_elliptical_arc.add_segment(-10.0, 0.0, 10.0, 0.0);
        const auto outside_elliptical_arc =
            outside_tangent_elliptical_arc.add_elliptical_arc(
                0.0, 5.0, 4.0, 5.0, 0.0, 7.0,
                4.0, 5.0, -4.0, 5.0);
        bool outside_elliptical_arc_rejected = false;
        try {
            static_cast<void>(outside_tangent_elliptical_arc.add_tangent_constraint(
                outside_elliptical_arc_line, outside_elliptical_arc));
        } catch (const std::invalid_argument&) {
            outside_elliptical_arc_rejected = true;
        }
        require(outside_elliptical_arc_rejected &&
                    outside_tangent_elliptical_arc.constraints.empty(),
                "Tangent accepted contact outside an elliptical arc");
        auto external_circle_tangent = zima::sketcher::Sketch::create_default();
        const auto external_reference_circle =
            external_circle_tangent.add_circle(0.0, 0.0, 2.0);
        const auto external_driven_circle =
            external_circle_tangent.add_circle(8.0, 0.0, 3.0);
        static_cast<void>(external_circle_tangent.add_tangent_constraint(
            external_reference_circle, external_driven_circle));
        require(!external_circle_tangent.constraints.front().tangent_internal &&
                    std::abs(external_circle_tangent.find_point(
                        external_circle_tangent.circles[1].center_point_id)->x -
                        5.0) < 1.0e-8 &&
                    external_circle_tangent.solve().status !=
                        zima::sketcher::SolveStatus::Conflicting,
                "External circle Tangent did not translate the driven circle");
        auto internal_circle_tangent = zima::sketcher::Sketch::create_default();
        const auto internal_reference_circle =
            internal_circle_tangent.add_circle(0.0, 0.0, 5.0);
        const auto internal_driven_circle =
            internal_circle_tangent.add_circle(2.0, 0.0, 2.0);
        static_cast<void>(internal_circle_tangent.add_tangent_constraint(
            internal_reference_circle, internal_driven_circle));
        require(internal_circle_tangent.constraints.front().tangent_internal &&
                    std::abs(internal_circle_tangent.find_point(
                        internal_circle_tangent.circles[1].center_point_id)->x -
                        3.0) < 1.0e-8,
                "Internal circle Tangent did not select the nearest valid branch");
        const auto loaded_internal_circle_tangent =
            zima::sketcher::Sketch::from_serialized(
                internal_circle_tangent.serialized());
        require(loaded_internal_circle_tangent.constraints ==
                    internal_circle_tangent.constraints &&
                    loaded_internal_circle_tangent.constraints.front().tangent_internal,
                "Internal Tangent mode did not survive Sketch serialization");
        auto external_arc_tangent = zima::sketcher::Sketch::create_default();
        const auto external_reference_arc = external_arc_tangent.add_arc(
            0.0, 0.0, 0.0, -2.0, 0.0, 2.0);
        const auto external_driven_arc = external_arc_tangent.add_arc(
            8.0, 0.0, 8.0, 3.0, 8.0, -3.0);
        static_cast<void>(external_arc_tangent.add_tangent_constraint(
            external_reference_arc, external_driven_arc));
        require(std::abs(external_arc_tangent.find_point(
                    external_arc_tangent.arcs[1].center_point_id)->x - 5.0) <
                        1.0e-8 &&
                    std::abs(external_arc_tangent.find_point(
                        external_arc_tangent.arcs[1].start_point_id)->x - 5.0) <
                        1.0e-8 &&
                    std::abs(external_arc_tangent.find_point(
                        external_arc_tangent.arcs[1].end_point_id)->x - 5.0) <
                        1.0e-8,
                "Arc-pair Tangent did not preserve the driven arc closure");
        auto outside_curve_pair = zima::sketcher::Sketch::create_default();
        const auto outside_reference_arc = outside_curve_pair.add_arc(
            0.0, 0.0, 0.0, -2.0, 0.0, 2.0);
        const auto outside_driven_arc = outside_curve_pair.add_arc(
            8.0, 0.0, 8.0, -3.0, 8.0, 3.0);
        const auto outside_curve_pair_before = outside_curve_pair;
        bool outside_curve_pair_rejected = false;
        try {
            static_cast<void>(outside_curve_pair.add_tangent_constraint(
                outside_reference_arc, outside_driven_arc));
        } catch (const std::invalid_argument&) {
            outside_curve_pair_rejected = true;
        }
        require(outside_curve_pair_rejected &&
                    outside_curve_pair.points == outside_curve_pair_before.points &&
                    outside_curve_pair.constraints.empty(),
                "Curve-pair Tangent accepted contact outside an arc domain");
        auto fixed_curve_pair = zima::sketcher::Sketch::create_default();
        const auto fixed_reference_circle =
            fixed_curve_pair.add_circle(0.0, 0.0, 2.0);
        const auto fixed_driven_circle =
            fixed_curve_pair.add_circle(8.0, 0.0, 3.0);
        fixed_curve_pair.find_point(
            fixed_curve_pair.circles[1].center_point_id)->fixed = true;
        // The first selection is a seed preference, not a fixed support.
        // A fixed second circle must allow the free first centre to move.
        auto free_first_curve_pair = fixed_curve_pair;
        static_cast<void>(free_first_curve_pair.add_tangent_constraint(
            fixed_reference_circle, fixed_driven_circle));
        zima::test::verify_circle_contacts(free_first_curve_pair);
        require(free_first_curve_pair.find_point(free_first_curve_pair.circles[1].center_point_id)->x == 8.0 &&
                    free_first_curve_pair.find_point(free_first_curve_pair.circles[1].center_point_id)->y == 0.0 &&
                    std::abs(free_first_curve_pair.circles[0].radius - 2.0) < 1e-8 &&
                    std::abs(free_first_curve_pair.circles[1].radius - 3.0) < 1e-8,
                "Tangent changed a fixed second centre or feasible entered radii");
        // Make the rejected case geometrically impossible, rather than
        // relying on the old first-selection-only movement restriction.
        fixed_curve_pair.find_point(fixed_curve_pair.circles[0].center_point_id)->fixed = true;
        for(const auto& circle_id : {fixed_reference_circle, fixed_driven_circle}) {
            auto size = fixed_curve_pair.create_circle_radius_dimension(circle_id);
            size.locked = true;
            fixed_curve_pair.apply_dimension(size);
        }
        const auto fixed_curve_pair_before = fixed_curve_pair;
        bool fixed_curve_pair_rejected = false;
        try {
            static_cast<void>(fixed_curve_pair.add_tangent_constraint(
                fixed_reference_circle, fixed_driven_circle));
        } catch (const std::runtime_error&) {
            fixed_curve_pair_rejected = true;
        }
        require(fixed_curve_pair_rejected &&
                    fixed_curve_pair.points == fixed_curve_pair_before.points &&
                    fixed_curve_pair.constraints ==
                        fixed_curve_pair_before.constraints,
                "Blocked curve-pair Tangent partially changed the Sketch");
        auto elliptic_curve_pair = zima::sketcher::Sketch::create_default();
        const auto elliptic_curve_circle =
            elliptic_curve_pair.add_circle(0.0, 0.0, 2.0);
        const auto elliptic_curve_ellipse = elliptic_curve_pair.add_ellipse(
            8.0, 0.0, 12.0, 0.0, 8.0, 2.0);
        static_cast<void>(elliptic_curve_pair.add_tangent_constraint(
            elliptic_curve_circle, elliptic_curve_ellipse));
        const auto* translated_ellipse_center = elliptic_curve_pair.find_point(
            elliptic_curve_pair.ellipses.front().center_point_id);
        require(elliptic_curve_pair.constraints.size() == 1 &&
                    translated_ellipse_center != nullptr &&
                    std::abs(translated_ellipse_center->x - 6.0) < 1.0e-5 &&
                    std::abs(translated_ellipse_center->y) < 1.0e-5 &&
                    elliptic_curve_pair.solve().status !=
                        zima::sketcher::SolveStatus::Conflicting,
                "Circle-to-ellipse Tangent did not create and solve the contact");
        auto loaded_elliptic_tangent =
            zima::sketcher::Sketch::from_serialized(
                elliptic_curve_pair.serialized());
        require(loaded_elliptic_tangent.constraints ==
                    elliptic_curve_pair.constraints &&
                    loaded_elliptic_tangent.solve().status !=
                        zima::sketcher::SolveStatus::Conflicting,
                "Elliptic curve-pair Tangent did not survive serialization");
        auto spline_tangent = zima::sketcher::Sketch::create_default();
        const auto tangent_spline = spline_tangent.add_bspline({
            {0.0, 0.0}, {10.0, 20.0}, {20.0, -10.0}, {30.0, 0.0}});
        const auto spline_tangent_handle_id =
            spline_tangent.bsplines.front().control_point_ids[1];
        const auto spline_tangent_line = spline_tangent.add_segment(
            0.0, 0.0, 10.0, 0.0);
        const auto spline_tangent_id = spline_tangent.add_tangent_constraint(
            tangent_spline, spline_tangent_line);
        const auto spline_tangent_direction = spline_tangent.curve_tangent_at_point(
            tangent_spline, 0.0, 0.0);
        const auto spline_tangent_segment = std::ranges::find_if(
            spline_tangent.segments, [&](const auto& value) {
                return value.id == spline_tangent_line;
            });
        const auto* spline_tangent_first = spline_tangent.find_point(
            spline_tangent_segment->first_point_id);
        const auto* spline_tangent_second = spline_tangent.find_point(
            spline_tangent_segment->second_point_id);
        const auto spline_tangent_line_end_id =
            spline_tangent_segment->second_point_id;
        const auto* spline_tangent_handle = spline_tangent.find_point(
            spline_tangent_handle_id);
        const double tangent_segment_length = std::hypot(
            spline_tangent_second->x - spline_tangent_first->x,
            spline_tangent_second->y - spline_tangent_first->y);
        const double spline_tangent_cross = spline_tangent_direction
            ? std::abs(
                (spline_tangent_second->x - spline_tangent_first->x) /
                    tangent_segment_length * (*spline_tangent_direction)[1] -
                (spline_tangent_second->y - spline_tangent_first->y) /
                    tangent_segment_length * (*spline_tangent_direction)[0])
            : 1.0;
        const auto loaded_spline_tangent =
            zima::sketcher::Sketch::from_serialized(spline_tangent.serialized());
        require(spline_tangent_direction && spline_tangent_cross < 1.0e-6 &&
                    spline_tangent_first != nullptr &&
                    spline_tangent_second != nullptr &&
                    std::abs(spline_tangent_first->x) < 1.0e-9 &&
                    std::abs(spline_tangent_first->y) < 1.0e-9 &&
                    std::abs(spline_tangent_second->x - 10.0) < 1.0e-9 &&
                    std::abs(spline_tangent_second->y) < 1.0e-9 &&
                    spline_tangent_handle != nullptr &&
                    std::abs(spline_tangent_handle->y) < 1.0e-6 &&
                    spline_tangent.solve().status !=
                        zima::sketcher::SolveStatus::Conflicting &&
                    loaded_spline_tangent.constraints.size() == 1 &&
                    loaded_spline_tangent.constraints.front().id ==
                        spline_tangent_id &&
                    loaded_spline_tangent.constraints.front().kind ==
                        zima::sketcher::ConstraintKind::Tangent,
                "B-spline Tangent did not solve or survive serialization");
        const auto spline_tangent_before_drag = spline_tangent;
        require(spline_tangent.move_point(
                    spline_tangent_line_end_id, 10.0, 10.0) &&
                spline_tangent.solve().status !=
                    zima::sketcher::SolveStatus::Conflicting,
            "Connected line could not drive an open B-spline endpoint tangent");
        const auto* rotated_spline_handle = spline_tangent.find_point(
            spline_tangent_handle_id);
        const auto* rotated_line_end = spline_tangent.find_point(
            spline_tangent_line_end_id);
        require(rotated_spline_handle != nullptr && rotated_line_end != nullptr &&
                    std::abs((rotated_spline_handle->x) * rotated_line_end->y -
                        (rotated_spline_handle->y) * rotated_line_end->x) < 1.0e-6,
            "Line-driven B-spline endpoint handle lost Tangent");
        require(spline_tangent.move_point(
                    spline_tangent_line_end_id, 10.0, 0.0),
            "Connected B-spline tangent could not return to its initial branch");
        double spline_tangent_drift{};
        for (const auto& original : spline_tangent_before_drag.points) {
            const auto* restored = spline_tangent.find_point(original.id);
            spline_tangent_drift = std::max(spline_tangent_drift,
                restored == nullptr
                    ? std::numeric_limits<double>::infinity()
                    : std::hypot(restored->x - original.x,
                                 restored->y - original.y));
        }
        require(spline_tangent_drift < 1.0e-6,
            "Connected B-spline tangent accumulated forward/back branch drift");
        auto fixed_spline_handle = spline_tangent_before_drag;
        fixed_spline_handle.find_point(spline_tangent_handle_id)->fixed = true;
        const auto fixed_spline_before = fixed_spline_handle.serialized();
        require(!fixed_spline_handle.move_point(
                    spline_tangent_line_end_id, 10.0, 10.0) &&
                fixed_spline_handle.serialized() == fixed_spline_before,
            "Fixed B-spline tangent handle did not reject the driven line atomically");
        auto parallel = zima::sketcher::Sketch::create_default();
        const auto reference_segment = parallel.add_segment(0.0, 0.0, 10.0, 0.0);
        const auto driven_segment = parallel.add_segment(0.0, 5.0, 3.0, 9.0);
        const double driven_length_before = 5.0;
        static_cast<void>(parallel.add_segment_pair_constraint(
            reference_segment, driven_segment,
            zima::sketcher::ConstraintKind::Parallel));
        const auto* parallel_c = parallel.find_point(parallel.segments[1].first_point_id);
        const auto* parallel_d = parallel.find_point(parallel.segments[1].second_point_id);
        require(std::abs(parallel_d->y - parallel_c->y) < 1.0e-8 &&
                    std::abs(std::hypot(parallel_d->x - parallel_c->x,
                                        parallel_d->y - parallel_c->y) -
                             driven_length_before) < 1.0e-8,
                "Parallel constraint changed driven length or missed direction");
        bool reversed_parallel_rejected = false;
        try {
            static_cast<void>(parallel.add_segment_pair_constraint(
                driven_segment, reference_segment,
                zima::sketcher::ConstraintKind::Parallel));
        } catch (const std::invalid_argument&) {
            reversed_parallel_rejected = true;
        }
        require(reversed_parallel_rejected,
                "Reversed duplicate Parallel constraint was accepted");
        const auto loaded_parallel = zima::sketcher::Sketch::from_serialized(
            parallel.serialized());
        require(loaded_parallel.constraints == parallel.constraints,
                "Segment-pair owners did not survive serialization");
        parallel.remove_geometry(reference_segment);
        require(parallel.constraints.empty(),
                "Deleting one segment retained its pair constraint");
        auto perpendicular = zima::sketcher::Sketch::create_default();
        const auto perpendicular_reference =
            perpendicular.add_segment(0.0, 0.0, 10.0, 0.0);
        const auto perpendicular_driven =
            perpendicular.add_segment(4.0, 4.0, 9.0, 6.0);
        static_cast<void>(perpendicular.add_segment_pair_constraint(
            perpendicular_reference, perpendicular_driven,
            zima::sketcher::ConstraintKind::Perpendicular));
        const auto* perpendicular_c = perpendicular.find_point(
            perpendicular.segments[1].first_point_id);
        const auto* perpendicular_d = perpendicular.find_point(
            perpendicular.segments[1].second_point_id);
        require(std::abs(perpendicular_d->x - perpendicular_c->x) < 1.0e-8,
                "Perpendicular constraint did not rotate the driven segment");
        auto equal_length = zima::sketcher::Sketch::create_default();
        const auto length_reference = equal_length.add_segment(0.0, 0.0, 10.0, 0.0);
        const auto length_driven = equal_length.add_segment(0.0, 5.0, 3.0, 9.0);
        static_cast<void>(equal_length.add_segment_pair_constraint(
            length_reference, length_driven,
            zima::sketcher::ConstraintKind::EqualLength));
        const auto* equal_c = equal_length.find_point(
            equal_length.segments[1].first_point_id);
        const auto* equal_d = equal_length.find_point(
            equal_length.segments[1].second_point_id);
        const double equal_dx = equal_d->x - equal_c->x;
        const double equal_dy = equal_d->y - equal_c->y;
        require(std::abs(std::hypot(equal_dx, equal_dy) - 10.0) < 1.0e-8 &&
                    std::abs(equal_dx * 4.0 - equal_dy * 3.0) < 1.0e-8,
                "EqualLength changed driven direction or missed reference length");
        auto fixed_equal = zima::sketcher::Sketch::create_default();
        const auto fixed_reference = fixed_equal.add_segment(0.0, 0.0, 10.0, 0.0);
        const auto fixed_driven = fixed_equal.add_segment(0.0, 5.0, 3.0, 9.0);
        fixed_equal.find_point(fixed_equal.segments[1].first_point_id)->fixed = true;
        fixed_equal.find_point(fixed_equal.segments[1].second_point_id)->fixed = true;
        const auto fixed_equal_before = fixed_equal;
        bool fixed_equal_rejected = false;
        try {
            static_cast<void>(fixed_equal.add_segment_pair_constraint(
                fixed_reference, fixed_driven,
                zima::sketcher::ConstraintKind::EqualLength));
        } catch (const std::runtime_error&) {
            fixed_equal_rejected = true;
        }
        require(fixed_equal_rejected && fixed_equal.points == fixed_equal_before.points &&
                    fixed_equal.constraints == fixed_equal_before.constraints,
                "Conflicting fixed EqualLength relation partially changed the Sketch");
        auto equal_radius = zima::sketcher::Sketch::create_default();
        const auto radius_reference = equal_radius.add_circle(0.0, 0.0, 5.0);
        const auto radius_driven = equal_radius.add_circle(12.0, 0.0, 2.0);
        static_cast<void>(equal_radius.add_equal_radius_constraint(
            radius_reference, radius_driven));
        require(equal_radius.constraints.size() == 1 &&
                    equal_radius.constraints.front().kind ==
                        zima::sketcher::ConstraintKind::EqualRadius &&
                    std::abs(equal_radius.circles[1].radius - 5.0) < 1.0e-8 &&
                    std::abs(equal_radius.find_point(
                        equal_radius.circles[1].center_point_id)->x - 12.0) < 1.0e-8,
                "EqualRadius moved the driven centre or missed the reference radius");
        const auto loaded_equal_radius = zima::sketcher::Sketch::from_serialized(
            equal_radius.serialized());
        require(loaded_equal_radius.constraints == equal_radius.constraints &&
                    loaded_equal_radius.circles == equal_radius.circles,
                "EqualRadius did not survive Sketch serialization");
        auto equal_radius_after_delete = loaded_equal_radius;
        equal_radius_after_delete.remove_geometry(radius_driven);
        require(equal_radius_after_delete.constraints.empty(),
                "Deleting an EqualRadius owner retained its constraint");
        bool duplicate_equal_radius_rejected = false;
        try {
            static_cast<void>(equal_radius.add_equal_radius_constraint(
                radius_driven, radius_reference));
        } catch (const std::invalid_argument&) {
            duplicate_equal_radius_rejected = true;
        }
        require(duplicate_equal_radius_rejected,
                "Reversed duplicate EqualRadius constraint was accepted");
        auto equal_arc_radius = zima::sketcher::Sketch::create_default();
        const auto arc_radius_reference = equal_arc_radius.add_circle(
            0.0, 0.0, 4.0);
        const auto arc_radius_driven = equal_arc_radius.add_arc(
            10.0, 0.0, 12.0, 0.0, 10.0, 2.0);
        static_cast<void>(equal_arc_radius.add_equal_radius_constraint(
            arc_radius_reference, arc_radius_driven));
        require(std::abs(equal_arc_radius.arcs.front().radius - 4.0) < 1.0e-8 &&
                    std::abs(equal_arc_radius.find_point(
                        equal_arc_radius.arcs.front().start_point_id)->x - 14.0) <
                        1.0e-8 &&
                    std::abs(equal_arc_radius.find_point(
                        equal_arc_radius.arcs.front().end_point_id)->y - 4.0) <
                        1.0e-8,
                "EqualRadius did not resize the driven arc and its endpoints");
        auto equal_polygon_radius = zima::sketcher::Sketch::create_default();
        const auto polygon_radius_reference =
            equal_polygon_radius.add_circle(-10.0, 0.0, 6.0);
        const auto equal_radius_polygon = equal_polygon_radius.add_regular_polygon(
            10.0, 0.0, 12.0, 0.0, 6);
        static_cast<void>(equal_polygon_radius.add_equal_radius_constraint(
            polygon_radius_reference, equal_radius_polygon.support_circle_id));
        const auto* equal_polygon_center = equal_polygon_radius.find_point(
            equal_polygon_radius.circles[1].center_point_id);
        require(std::all_of(
                    equal_radius_polygon.vertex_ids.begin(),
                    equal_radius_polygon.vertex_ids.end(),
                    [&](const auto& point_id) {
                        const auto* point = equal_polygon_radius.find_point(point_id);
                        return std::abs(std::hypot(
                            point->x - equal_polygon_center->x,
                            point->y - equal_polygon_center->y) - 6.0) < 1.0e-7;
                    }) &&
                    equal_polygon_radius.solve().status !=
                        zima::sketcher::SolveStatus::Conflicting,
                "EqualRadius did not resize a PointOnCircle dependency closure");
        auto fixed_equal_radius = zima::sketcher::Sketch::create_default();
        const auto fixed_radius_reference =
            fixed_equal_radius.add_circle(0.0, 0.0, 4.0);
        const auto fixed_radius_arc = fixed_equal_radius.add_arc(
            10.0, 0.0, 12.0, 0.0, 10.0, 2.0);
        fixed_equal_radius.find_point(
            fixed_equal_radius.arcs.front().start_point_id)->fixed = true;
        // One fixed endpoint still leaves a free center and a valid radius
        // solution. The coupled fit must retain that endpoint, not reject a
        // geometrically possible mixed Circle/Arc relation.
        auto anchored_equal_radius=fixed_equal_radius;
        const auto anchored_start=*anchored_equal_radius.find_point(anchored_equal_radius.arcs.front().start_point_id);
        static_cast<void>(anchored_equal_radius.add_equal_radius_constraint(fixed_radius_reference,fixed_radius_arc));
        const auto* retained_start=anchored_equal_radius.find_point(anchored_start.id);
        const auto* moved_center=anchored_equal_radius.find_point(anchored_equal_radius.arcs.front().center_point_id);
        require(retained_start->x==anchored_start.x&&retained_start->y==anchored_start.y&&
            std::abs(anchored_equal_radius.arcs.front().radius-4)<1e-7&&
            std::abs(std::hypot(retained_start->x-moved_center->x,retained_start->y-moved_center->y)-4)<1e-7&&
            std::abs(anchored_equal_radius.circles.front().radius-4)<1e-7,
            "Mixed EqualRadius moved its fixed endpoint or failed the radial equations");
        // Fixing the center too makes the changed radius genuinely impossible.
        fixed_equal_radius.find_point(fixed_equal_radius.arcs.front().center_point_id)->fixed=true;
        const auto fixed_equal_radius_before = fixed_equal_radius;
        bool fixed_equal_radius_rejected = false;
        try {
            static_cast<void>(fixed_equal_radius.add_equal_radius_constraint(
                fixed_radius_reference, fixed_radius_arc));
        } catch (const std::runtime_error&) {
            fixed_equal_radius_rejected = true;
        }
        require(fixed_equal_radius_rejected &&
                    fixed_equal_radius.points == fixed_equal_radius_before.points &&
                    fixed_equal_radius.arcs == fixed_equal_radius_before.arcs &&
                    fixed_equal_radius.constraints ==
                        fixed_equal_radius_before.constraints,
                "Blocked EqualRadius relation partially changed the Sketch");
        auto dimensioned_equal_radius = zima::sketcher::Sketch::create_default();
        const auto dimensioned_radius_reference =
            dimensioned_equal_radius.add_circle(0.0, 0.0, 5.0);
        const auto dimensioned_radius_driven =
            dimensioned_equal_radius.add_circle(12.0, 0.0, 2.0);
        dimensioned_equal_radius.apply_dimension(
            dimensioned_equal_radius.create_circle_radius_dimension(
                dimensioned_radius_driven));
        const auto dimensioned_equal_radius_before = dimensioned_equal_radius;
        bool dimensioned_equal_radius_rejected = false;
        try {
            static_cast<void>(dimensioned_equal_radius.add_equal_radius_constraint(
                dimensioned_radius_reference, dimensioned_radius_driven));
        } catch (const std::runtime_error&) {
            dimensioned_equal_radius_rejected = true;
        }
        require(dimensioned_equal_radius_rejected &&
                    dimensioned_equal_radius.circles ==
                        dimensioned_equal_radius_before.circles &&
                    dimensioned_equal_radius.constraints ==
                        dimensioned_equal_radius_before.constraints,
                "Conflicting radius dimension did not reject EqualRadius transactionally");
        auto unsupported_equal_radius = zima::sketcher::Sketch::create_default();
        const auto unsupported_equal_circle =
            unsupported_equal_radius.add_circle(0.0, 0.0, 3.0);
        const auto unsupported_equal_ellipse = unsupported_equal_radius.add_ellipse(
            10.0, 0.0, 14.0, 0.0, 10.0, 2.0);
        bool unsupported_equal_radius_rejected = false;
        try {
            static_cast<void>(unsupported_equal_radius.add_equal_radius_constraint(
                unsupported_equal_circle, unsupported_equal_ellipse));
        } catch (const std::invalid_argument&) {
            unsupported_equal_radius_rejected = true;
        }
        require(unsupported_equal_radius_rejected,
                "EqualRadius accepted an unsupported ellipse");
        const auto before_collapsing_constraint = connected;
        bool collapsing_constraint_rejected = false;
        try {
            static_cast<void>(connected.add_segment_constraint(
                connected.segments.front().id,
                zima::sketcher::ConstraintKind::Vertical));
        } catch (const std::runtime_error&) {
            collapsing_constraint_rejected = true;
        }
        require(collapsing_constraint_rejected &&
                    connected.points == before_collapsing_constraint.points &&
                    connected.constraints == before_collapsing_constraint.constraints,
                "Conflicting segment constraint collapsed or partially changed geometry");
        auto segment_dimension = connected.create_segment_dimension(
            connected.segments.front().id);
        segment_dimension.lower_limit = 5.0;
        segment_dimension.upper_limit = 15.0;
        const auto segment_dimension_id = segment_dimension.id;
        connected.apply_dimension(segment_dimension);
        require(connected.dimensions.size() == 1 &&
                    connected.dimensions.front().id == segment_dimension_id,
                "Segment dimension was not inserted with stable identity");
        segment_dimension.value = 12.0;
        connected.apply_dimension(segment_dimension);
        const auto* dimension_first = connected.find_point(
            connected.dimensions.front().first_point_id);
        const auto* dimension_second = connected.find_point(
            connected.dimensions.front().second_point_id);
        require(connected.dimensions.size() == 1 &&
                    std::abs(std::hypot(
                        dimension_second->x - dimension_first->x,
                        dimension_second->y - dimension_first->y) - 12.0) < 1.0e-7,
                "Editing a stable Sketch dimension did not drive segment length");
        const auto before_out_of_range = connected;
        segment_dimension.value = 20.0;
        bool out_of_range_rejected = false;
        try {
            connected.apply_dimension(segment_dimension);
        } catch (const std::runtime_error&) {
            out_of_range_rejected = true;
        }
        require(out_of_range_rejected && connected.points == before_out_of_range.points &&
                    connected.dimensions == before_out_of_range.dimensions,
                "Out-of-range dimension changed the Sketch transaction");
        auto rectangle = zima::sketcher::Sketch::create_default();
        const auto rectangle_ids = rectangle.add_rectangle(0.0, 0.0, 30.0, 20.0);
        require(rectangle_ids.size() == 4 && rectangle.points.size() == 4 &&
                    rectangle.segments.size() == 4 && rectangle.constraints.size() == 4 &&
                    rectangle.segments[0].second_point_id ==
                        rectangle.segments[1].first_point_id &&
                    rectangle.segments[3].second_point_id ==
                        rectangle.segments[0].first_point_id,
                "Rectangle did not create one closed constrained point graph");
        require(std::all_of(rectangle.constraints.begin(),
                            rectangle.constraints.end(), [](const auto& value) {
                    return value.geometry_id.empty() &&
                        (value.kind == zima::sketcher::ConstraintKind::Horizontal ||
                         value.kind == zima::sketcher::ConstraintKind::Vertical);
                }) &&
                    rectangle.constraints[0].first_point_id ==
                        rectangle.segments[0].first_point_id &&
                    rectangle.constraints[0].second_point_id ==
                        rectangle.segments[0].second_point_id &&
                    rectangle.constraints[3].first_point_id ==
                        rectangle.segments[0].first_point_id &&
                    rectangle.constraints[3].second_point_id ==
                        rectangle.segments[2].second_point_id,
                "Rectangle directions were not persisted as ordered point-pair H/V relations");
        auto axis_snapped_rectangle = zima::sketcher::Sketch::create_default();
        const auto axis_snapped_ids = axis_snapped_rectangle.add_rectangle(
            5.0, 0.0, 30.0, 20.0);
        const auto& axis_snapped_first = *std::find_if(
            axis_snapped_rectangle.segments.begin(),
            axis_snapped_rectangle.segments.end(), [&](const auto& segment) {
                return segment.id == axis_snapped_ids.front();
            });
        static_cast<void>(axis_snapped_rectangle.add_point_on_line_constraint(
            axis_snapped_first.first_point_id, "sketch_axis:x"));
        require(std::count_if(axis_snapped_rectangle.constraints.begin(),
                    axis_snapped_rectangle.constraints.end(), [](const auto& value) {
                        return value.kind ==
                                zima::sketcher::ConstraintKind::PointOnLine &&
                            value.geometry_id == "sketch_axis:x";
                    }) == 1,
                "Rectangle first corner did not retain its axis coincidence");
        auto vertically_dimensioned_rectangle =
            zima::sketcher::Sketch::create_default();
        const auto vertically_dimensioned_ids =
            vertically_dimensioned_rectangle.add_rectangle(
                0.0, 0.0, 30.0, -20.0);
        const auto& initially_vertical_segment = *std::find_if(
            vertically_dimensioned_rectangle.segments.begin(),
            vertically_dimensioned_rectangle.segments.end(),
            [&](const auto& segment) {
                return segment.id == vertically_dimensioned_ids.front();
            });
        static_cast<void>(
            vertically_dimensioned_rectangle.add_point_reference_constraint(
                initially_vertical_segment.first_point_id, "sketch_origin"));
        auto vertical_dimension =
            vertically_dimensioned_rectangle.create_segment_dimension(
                vertically_dimensioned_ids[3],
                zima::sketcher::DimensionKind::DistanceY);
        vertically_dimensioned_rectangle.apply_dimension(vertical_dimension);
        const auto vertical_dimension_id = vertical_dimension.id;
        require(vertically_dimensioned_rectangle.set_dimension_value(
                    vertical_dimension_id, 35.0),
                "Rectangle vertical dimension rejected an edited value");
        const auto& resized_vertical_segment = *std::find_if(
            vertically_dimensioned_rectangle.segments.begin(),
            vertically_dimensioned_rectangle.segments.end(),
            [&](const auto& segment) {
                return segment.id == vertically_dimensioned_ids[3];
            });
        const auto* resized_vertical_first =
            vertically_dimensioned_rectangle.find_point(
                resized_vertical_segment.first_point_id);
        const auto* resized_vertical_second =
            vertically_dimensioned_rectangle.find_point(
                resized_vertical_segment.second_point_id);
        require(resized_vertical_first != nullptr &&
                    resized_vertical_second != nullptr &&
                    std::abs((resized_vertical_second->y -
                    resized_vertical_first->y) - 35.0) < 1.0e-7,
                "Editing a rectangle vertical dimension did not resize it");
        auto doubly_dimensioned_rectangle =
            zima::sketcher::Sketch::create_default();
        const auto doubly_dimensioned_ids =
            doubly_dimensioned_rectangle.add_rectangle(
                0.0, 0.0, 121.26486206054688, -70.0);
        auto height_dimension =
            doubly_dimensioned_rectangle.create_segment_dimension(
                doubly_dimensioned_ids[1]);
        height_dimension.value = 70.0;
        doubly_dimensioned_rectangle.apply_dimension(height_dimension);
        auto width_dimension =
            doubly_dimensioned_rectangle.create_segment_dimension(
                doubly_dimensioned_ids[2]);
        doubly_dimensioned_rectangle.apply_dimension(width_dimension);
        require(doubly_dimensioned_rectangle.set_dimension_value(
                    width_dimension.id, 100.0),
                "Rectangle width rejected an edited ordinary length dimension");
        const auto& resized_width_segment = *std::find_if(
            doubly_dimensioned_rectangle.segments.begin(),
            doubly_dimensioned_rectangle.segments.end(),
            [&](const auto& segment) {
                return segment.id == doubly_dimensioned_ids[2];
            });
        const auto* resized_width_first = doubly_dimensioned_rectangle.find_point(
            resized_width_segment.first_point_id);
        const auto* resized_width_second = doubly_dimensioned_rectangle.find_point(
            resized_width_segment.second_point_id);
        require(resized_width_first != nullptr && resized_width_second != nullptr &&
                    std::abs(std::hypot(
                        resized_width_second->x - resized_width_first->x,
                        resized_width_second->y - resized_width_first->y) -
                        100.0) < 1.0e-7,
                "Editing the 121.265 mm rectangle width did not resize it");
        const auto rectangle_before_invalid = rectangle;
        bool flat_rectangle_rejected = false;
        try {
            static_cast<void>(rectangle.add_rectangle(0.0, 0.0, 10.0, 0.0));
        } catch (const std::invalid_argument&) {
            flat_rectangle_rejected = true;
        }
        require(flat_rectangle_rejected && rectangle.points == rectangle_before_invalid.points &&
                    rectangle.segments == rectangle_before_invalid.segments,
                "Degenerate rectangle partially changed the Sketch");
        auto oriented_rectangle = zima::sketcher::Sketch::create_default();
        const auto rectangle_axis = oriented_rectangle.add_segment(
            -20.0, 0.0, 20.0, 0.0, 1.0e-6, true);
        const auto oriented_ids = oriented_rectangle.add_oriented_rectangle(
            0.0, 4.0, 12.0, 7.0, rectangle_axis);
        require(oriented_ids.size() == 4 &&
                    oriented_rectangle.segments.size() == 5 &&
                    std::count_if(oriented_rectangle.constraints.begin(),
                        oriented_rectangle.constraints.end(), [](const auto& value) {
                            return value.kind ==
                                zima::sketcher::ConstraintKind::Symmetric;
                        }) == 2 &&
                    std::count_if(oriented_rectangle.constraints.begin(),
                        oriented_rectangle.constraints.end(), [](const auto& value) {
                            return value.kind ==
                                zima::sketcher::ConstraintKind::Parallel;
                        }) == 1,
                "Oriented rectangle did not persist its axis symmetry and direction");
        const auto* oriented_a = oriented_rectangle.find_point(
            oriented_rectangle.segments[2].first_point_id);
        const auto* oriented_b = oriented_rectangle.find_point(
            oriented_rectangle.segments[2].second_point_id);
        require(std::abs(oriented_a->y + oriented_b->y) < 1.0e-7 &&
                    std::abs(oriented_a->x - oriented_b->x) < 1.0e-7,
                "Oriented rectangle was not mirrored around its construction axis");
        auto base_axis_rectangle = zima::sketcher::Sketch::create_default();
        const auto base_axis_ids = base_axis_rectangle.add_oriented_rectangle(
            0.0, 4.0, 12.0, 7.0, "sketch_axis:x");
        require(base_axis_ids.size() == 4 &&
                    base_axis_rectangle.segments.size() == 4 &&
                    std::count_if(base_axis_rectangle.constraints.begin(),
                        base_axis_rectangle.constraints.end(), [](const auto& value) {
                            return value.kind ==
                                zima::sketcher::ConstraintKind::Symmetric &&
                                value.geometry_id == "sketch_axis:x";
                        }) == 2,
                "Oriented rectangle did not accept the persisted Sketch X axis");
        const auto loaded_oriented = zima::sketcher::Sketch::from_serialized(
            oriented_rectangle.serialized());
        require(loaded_oriented.segments == oriented_rectangle.segments &&
                    loaded_oriented.constraints == oriented_rectangle.constraints,
                "Oriented rectangle did not survive Sketch persistence");
        // Exercise the same oriented Rectangle definition on both sides and
        // directions of the two native axes and an oblique construction axis.
        // The UI regression drives this API through RMB-over-candidate; this
        // matrix independently verifies that later dimensions and manipulation
        // keep the selected axis relationship editable.
        for(int axis_kind=0;axis_kind<3;++axis_kind)for(const bool reverse:{false,true}) {
            auto value=zima::sketcher::Sketch::create_default();
            const std::array unit=axis_kind==0?std::array{1.,0.}:axis_kind==1?std::array{0.,1.}:
                std::array{2./std::sqrt(5.),1./std::sqrt(5.)};
            const std::array normal{-unit[1],unit[0]};const double side=reverse?-6.:6.;
            const std::array first{-3.*unit[0]+side*normal[0],-3.*unit[1]+side*normal[1]};
            const std::array guide{first[0]+(reverse?-14.:14.)*unit[0],first[1]+(reverse?-14.:14.)*unit[1]};
            const auto axis=axis_kind==0?std::string("sketch_axis:x"):axis_kind==1?std::string("sketch_axis:y"):
                value.add_segment(-25.*unit[0],-25.*unit[1],25.*unit[0],25.*unit[1],1e-6,true);
            const auto ids=value.add_oriented_rectangle(first[0],first[1],guide[0],guide[1],axis);
            const auto verify_oriented=[&](const auto& sketch) {
                std::vector<const zima::sketcher::SketchSegment*> edges;
                for(const auto& id:ids) {
                    const auto found=std::ranges::find(sketch.segments,id,&zima::sketcher::SketchSegment::id);
                    require(found!=sketch.segments.end(),"Oriented rectangle edit lost a native edge");edges.push_back(&*found);
                }
                const auto* p0=sketch.find_point(edges[0]->first_point_id);const auto* p1=sketch.find_point(edges[0]->second_point_id);
                const auto* p2=sketch.find_point(edges[1]->second_point_id);const auto* p3=sketch.find_point(edges[2]->second_point_id);
                std::array current_origin{0.,0.},current_unit=unit;
                if(axis_kind==2) {
                    const auto guide_edge=std::ranges::find(sketch.segments,axis,&zima::sketcher::SketchSegment::id);
                    require(guide_edge!=sketch.segments.end(),"Oriented rectangle lost its construction axis");
                    const auto* a=sketch.find_point(guide_edge->first_point_id);const auto* b=sketch.find_point(guide_edge->second_point_id);
                    const double length=std::hypot(b->x-a->x,b->y-a->y);current_origin={a->x,a->y};
                    current_unit={(b->x-a->x)/length,(b->y-a->y)/length};
                }
                const auto along=[&](const auto* p){return (p->x-current_origin[0])*current_unit[0]+(p->y-current_origin[1])*current_unit[1];};
                const auto across=[&](const auto* p){return -(p->x-current_origin[0])*current_unit[1]+(p->y-current_origin[1])*current_unit[0];};
                require(p0&&p1&&p2&&p3&&std::abs(along(p0)-along(p3))<1e-7&&
                    std::abs(along(p1)-along(p2))<1e-7&&std::abs(across(p0)+across(p3))<1e-7&&
                    std::abs(across(p1)+across(p2))<1e-7,"Oriented rectangle edit violated axis symmetry");
                auto solved_copy=sketch;const auto solved=solved_copy.solve();require(solved.status!=zima::sketcher::SolveStatus::Invalid&&
                    solved.status!=zima::sketcher::SolveStatus::Conflicting&&solved.maximum_residual<1e-8,
                    "Oriented rectangle edit no longer solves");
            };
            verify_oriented(value);
            for(const auto& point_id:{value.segments[value.segments.size()-4].first_point_id,
                    value.segments[value.segments.size()-4].second_point_id,
                    value.segments[value.segments.size()-3].second_point_id,
                    value.segments[value.segments.size()-2].second_point_id}) {
                auto dragged=value;const auto before=*dragged.find_point(point_id);
                require(dragged.move_point(point_id,before.x+1.25*unit[0]+.4*normal[0],
                    before.y+1.25*unit[1]+.4*normal[1]),"Underconstrained oriented rectangle point cannot be dragged");
                const auto* after=dragged.find_point(point_id);require(std::hypot(after->x-before.x,after->y-before.y)>1e-5,
                    "Oriented rectangle drag reported success without movement");verify_oriented(dragged);
            }
            auto dimensioned=value;auto length=dimensioned.create_segment_dimension(ids[0]);
            dimensioned.apply_dimension(length);auto width=dimensioned.create_segment_dimension(ids[1]);dimensioned.apply_dimension(width);
            for(const double target:{18.,11.,16.}) {
                require(dimensioned.set_dimension_value(length.id,target),"Oriented rectangle length dimension cannot be edited repeatedly");
                const auto& edge=*std::ranges::find(dimensioned.segments,ids[0],&zima::sketcher::SketchSegment::id);
                const auto* a=dimensioned.find_point(edge.first_point_id);const auto* b=dimensioned.find_point(edge.second_point_id);
                require(std::abs(std::hypot(b->x-a->x,b->y-a->y)-target)<1e-7,"Oriented rectangle length edit has a wrong value");verify_oriented(dimensioned);
            }
            require(dimensioned.set_dimension_value(width.id,9.),"Oriented rectangle width dimension cannot be edited");verify_oriented(dimensioned);
            auto referenced=value;auto reference=referenced.create_segment_dimension(ids[0]);reference.driving=false;referenced.apply_dimension(reference);
            const auto reference_point=referenced.segments[referenced.segments.size()-4].second_point_id;
            const auto before=*referenced.find_point(reference_point);
            require(referenced.move_point(reference_point,before.x+2.*unit[0],before.y+2.*unit[1]),
                "Reference-dimensioned oriented rectangle cannot be dragged");
            const auto& reference_edge=*std::ranges::find(referenced.segments,ids[0],&zima::sketcher::SketchSegment::id);
            const auto* ra=referenced.find_point(reference_edge.first_point_id);const auto* rb=referenced.find_point(reference_edge.second_point_id);
            require(std::abs(referenced.dimensions.front().value-std::hypot(rb->x-ra->x,rb->y-ra->y))<1e-7,
                "Oriented rectangle reference dimension did not follow manipulation");verify_oriented(referenced);
            auto fixed=value;for(const auto& id:ids) {
                const auto& edge=*std::ranges::find(fixed.segments,id,&zima::sketcher::SketchSegment::id);
                const auto first_point_id=edge.first_point_id,second_point_id=edge.second_point_id;
                fixed.set_point_fixed(first_point_id,true);fixed.set_point_fixed(second_point_id,true);
            }
            const auto fixed_before=fixed.serialized();const auto* locked=fixed.find_point(fixed.segments.back().first_point_id);
            require(!fixed.move_point(locked->id,locked->x+unit[0],locked->y+unit[1])&&fixed.serialized()==fixed_before,
                "Fully constrained oriented rectangle escaped through dragging");
            const auto reopened=zima::sketcher::Sketch::from_serialized(dimensioned.serialized());verify_oriented(reopened);
        }
        auto polyline_arc = zima::sketcher::Sketch::create_default();
        const auto tangent_segment = polyline_arc.add_segment(
            0.0, 0.0, 10.0, 0.0);
        const auto tangent_start = polyline_arc.segments.front().second_point_id;
        const auto tangent_arc_id = polyline_arc.add_tangent_arc(
            tangent_start, 20.0, 10.0, tangent_segment);
        const auto created_arc = std::find_if(
            polyline_arc.arcs.begin(), polyline_arc.arcs.end(),
            [&](const auto& value) { return value.id == tangent_arc_id; });
        const auto* tangent_center = polyline_arc.find_point(
            created_arc->center_point_id);
        const auto* tangent_contact = polyline_arc.find_point(tangent_start);
        require(created_arc != polyline_arc.arcs.end() &&
                    std::abs(tangent_center->x - tangent_contact->x) < 1.0e-7 &&
                    std::count_if(polyline_arc.constraints.begin(),
                        polyline_arc.constraints.end(), [](const auto& value) {
                            return value.kind == zima::sketcher::ConstraintKind::Tangent;
                        }) == 1 &&
                    std::ranges::find_if(polyline_arc.constraints,
                        [](const auto& value) {
                            return value.kind ==
                                zima::sketcher::ConstraintKind::Tangent;
                        })->first_point_id == tangent_start,
                "Polyline arc did not start tangentially from its preceding segment");
        auto tangent_source_length =
            polyline_arc.create_segment_dimension(tangent_segment);
        polyline_arc.apply_dimension(tangent_source_length);
        const bool tangent_source_length_edited =
            polyline_arc.set_dimension_value(
                tangent_source_length.id, 15.0);
        if (!tangent_source_length_edited) {
            auto diagnostic = polyline_arc;
            diagnostic.dimensions.front().value = 15.0;
            const auto diagnostic_result = diagnostic.solve();
            throw std::runtime_error(
                "Segment length at a shared Arc T contact was not editable; "
                "manual solve status=" +
                std::to_string(static_cast<int>(diagnostic_result.status)) +
                ", residual=" +
                std::to_string(diagnostic_result.maximum_residual));
        }
        const auto* resized_tangent_source_first = polyline_arc.find_point(
            polyline_arc.segments.front().first_point_id);
        const auto* resized_tangent_source_contact = polyline_arc.find_point(
            tangent_start);
        require(std::abs(std::hypot(
                    resized_tangent_source_contact->x -
                        resized_tangent_source_first->x,
                    resized_tangent_source_contact->y -
                        resized_tangent_source_first->y) - 15.0) < 1.0e-7 &&
                    polyline_arc.solve().status !=
                        zima::sketcher::SolveStatus::Conflicting,
            "Edited Segment length at the Arc T contact did not converge");
        const auto reversed_arc = polyline_arc.add_tangent_arc(
            polyline_arc.arcs.front().end_point_id,
            25.0, 5.0, tangent_arc_id, true);
        require(!reversed_arc.empty() && polyline_arc.arcs.size() == 2,
                "Reversed tangent polyline arc did not continue an arc chain");

        // Solver-training matrix for the new interactive polyline-arc states.
        // Exercise both horizontal/vertical base axes and both tangent
        // orientations so the result cannot depend on one favorable side.
        for (const bool vertical_axis : {false, true}) {
            for (const double side : {-1.0, 1.0}) {
                auto trained_arc = zima::sketcher::Sketch::create_default();
                const std::array segment_start = vertical_axis
                    ? std::array{10.0 * side, 0.0}
                    : std::array{0.0, 10.0 * side};
                const std::array contact = vertical_axis
                    ? std::array{10.0 * side, 10.0}
                    : std::array{10.0, 10.0 * side};
                const std::array endpoint = vertical_axis
                    ? std::array{0.0, 20.0}
                    : std::array{20.0, 0.0};
                const auto source = trained_arc.add_segment(
                    segment_start[0], segment_start[1],
                    contact[0], contact[1]);
                const auto source_geometry = trained_arc.segments.front();
                const auto arc_id = trained_arc.add_tangent_arc(
                    source_geometry.second_point_id,
                    endpoint[0], endpoint[1], source);
                const auto arc = std::ranges::find_if(
                    trained_arc.arcs, [&](const auto& value) {
                        return value.id == arc_id;
                    });
                require(arc != trained_arc.arcs.end(),
                    "Training tangent arc was not created");
                const auto trained_center_id = arc->center_point_id;
                static_cast<void>(trained_arc.add_point_on_line_constraint(
                    trained_center_id,
                    vertical_axis ? "sketch_axis:y" : "sketch_axis:x"));
                const auto before_round_trip = trained_arc.serialized();
                const auto solved_training_arc = trained_arc.solve();
                const auto* center = trained_arc.find_point(trained_center_id);
                require(solved_training_arc.status !=
                            zima::sketcher::SolveStatus::Conflicting &&
                        center != nullptr &&
                        std::abs(vertical_axis ? center->x : center->y) < 1.0e-7 &&
                        zima::sketcher::Sketch::from_serialized(
                            before_round_trip).solve().status ==
                            solved_training_arc.status,
                    "Tangent polyline arc center-on-axis training state is unstable");
            }
        }

        auto aligned_arc = zima::sketcher::Sketch::create_default();
        const auto aligned_source = aligned_arc.add_segment(0.0, 0.0, 10.0, 0.0);
        const auto aligned_contact =
            aligned_arc.segments.front().second_point_id;
        const auto aligned_reference = aligned_arc.add_point(30.0, 10.0);
        const auto aligned_arc_id = aligned_arc.add_tangent_arc(
            aligned_contact, 20.0, 10.0, aligned_source);
        const auto aligned_geometry = std::ranges::find_if(
            aligned_arc.arcs, [&](const auto& value) {
                return value.id == aligned_arc_id;
            });
        const auto aligned_end_id = aligned_geometry->end_point_id;
        static_cast<void>(aligned_arc.add_point_pair_constraint(
            aligned_reference, aligned_end_id,
            zima::sketcher::ConstraintKind::Horizontal));
        const auto aligned_before_drag = aligned_arc;
        auto free_reference_drag = aligned_arc;
        require(free_reference_drag.move_point(aligned_end_id, 24.0, 13.0) &&
                    std::abs(free_reference_drag.find_point(
                        aligned_reference)->y - 13.0) < 1.0e-7,
            "Free H reference did not follow the dragged tangent arc endpoint");
        const bool aligned_forward = aligned_arc.move_point(
            aligned_end_id, 24.0, 10.0);
        const auto* aligned_after_forward = aligned_arc.find_point(aligned_end_id);
        const double aligned_forward_y = aligned_after_forward
            ? aligned_after_forward->y : 9999.0;
        const auto aligned_forward_status = aligned_arc.solve().status;
        const bool aligned_back = aligned_arc.move_point(
            aligned_end_id, 20.0, 10.0);
        double aligned_round_trip_drift{};
        for (const auto& original : aligned_before_drag.points) {
            const auto* restored = aligned_arc.find_point(original.id);
            aligned_round_trip_drift = std::max(aligned_round_trip_drift,
                restored == nullptr
                    ? std::numeric_limits<double>::infinity()
                    : std::hypot(restored->x - original.x,
                                 restored->y - original.y));
        }
        require(aligned_forward &&
                aligned_after_forward != nullptr &&
                std::abs(aligned_forward_y - 10.0) < 1.0e-7 &&
                aligned_forward_status !=
                    zima::sketcher::SolveStatus::Conflicting &&
                aligned_back &&
                aligned_round_trip_drift < 1.0e-6 &&
                aligned_arc.constraints == aligned_before_drag.constraints,
            "H-aligned tangent arc endpoint did not preserve its solver branch");
        auto fixed_connected_arc = aligned_before_drag;
        fixed_connected_arc.find_point(
            fixed_connected_arc.segments.front().first_point_id)->fixed = true;
        const auto fixed_connected_before = fixed_connected_arc.serialized();
        require(!fixed_connected_arc.move_point(
                    aligned_end_id, 24.0, 10.0) &&
                fixed_connected_arc.serialized() == fixed_connected_before,
            "Fixed connected tangent arm did not reject radius propagation atomically");

        auto connected_elliptical_arc =
            zima::sketcher::Sketch::create_default();
        const auto connected_ellipse_id =
            connected_elliptical_arc.add_elliptical_arc(
                0.0, 0.0, 10.0, 0.0, 0.0, 5.0,
                10.0, 0.0, 0.0, 5.0);
        const auto connected_ellipse_geometry =
            connected_elliptical_arc.elliptical_arcs.front();
        const auto connected_ellipse_line =
            connected_elliptical_arc.add_segment(
                10.0, -10.0, 10.0, 0.0);
        static_cast<void>(connected_elliptical_arc.add_tangent_constraint(
            connected_ellipse_id, connected_ellipse_line));
        const auto connected_ellipse_before = connected_elliptical_arc;
        require(connected_elliptical_arc.move_point(
                    connected_ellipse_geometry.major_point_id, 0.0, 12.0) &&
                connected_elliptical_arc.solve().status !=
                    zima::sketcher::SolveStatus::Conflicting &&
                connected_elliptical_arc.move_point(
                    connected_ellipse_geometry.major_point_id, 10.0, 0.0),
            "Connected elliptical-arc major handle could not rotate and return");
        double connected_ellipse_drift{};
        for (const auto& original : connected_ellipse_before.points) {
            const auto* restored = connected_elliptical_arc.find_point(original.id);
            connected_ellipse_drift = std::max(connected_ellipse_drift,
                restored == nullptr
                    ? std::numeric_limits<double>::infinity()
                    : std::hypot(restored->x - original.x,
                                 restored->y - original.y));
        }
        require(connected_ellipse_drift < 1.0e-6 &&
                    connected_elliptical_arc.constraints ==
                        connected_ellipse_before.constraints,
            "Connected elliptical-arc handle accumulated branch drift");
        {
            auto equal_corners=zima::sketcher::Sketch::create_default();
            const auto a=equal_corners.add_segment(10,0,0,0);
            const auto b=equal_corners.add_segment(0,0,0,10);
            const auto c=equal_corners.add_segment(40,0,30,0);
            const auto d=equal_corners.add_segment(30,0,30,10);
            const auto first=equal_corners.add_corner_fillet(a,b,2.0).arc_id;
            const auto second=equal_corners.add_corner_fillet(c,d,3.0).arc_id;
            const auto relation=equal_corners.add_equal_radius_constraint(first,second);
            require(std::abs(*equal_corners.circular_radius(second)-2.0)<1e-7,
                "Equal corner radii did not drive the persisted corner parameter");
            static_cast<void>(equal_corners.add_corner_fillet(a,b,4.0));
            require(equal_corners.solve().status!=zima::sketcher::SolveStatus::Conflicting &&
                std::abs(*equal_corners.circular_radius(second)-4.0)<1e-7,
                "Corner equality did not follow the changed reference");
            equal_corners.validate();
            auto loaded_equal=zima::sketcher::Sketch::from_serialized(equal_corners.serialized());
            loaded_equal.corner_radii.front().radius=3.0;
            require(loaded_equal.solve().status!=zima::sketcher::SolveStatus::Conflicting &&
                std::abs(*loaded_equal.circular_radius(second)-3.0)<1e-7,
                "Corner equality did not survive serialization");
            for (const bool reverse : {false, true}) {
                auto driven=equal_corners;
                if (reverse) std::swap(driven.constraints.back().geometry_id,
                    driven.constraints.back().second_geometry_id);
                driven.corner_radii.back().dimension_visible=true;
                static_cast<void>(driven.add_corner_fillet(c,d,5.0));
                require(std::abs(*driven.circular_radius(first)-5.0)<1e-7 &&
                    std::abs(*driven.circular_radius(second)-5.0)<1e-7,
                    "Driving corner radius did not control equality in both selection orders");
                auto reopened=zima::sketcher::Sketch::from_serialized(driven.serialized());
                require(reopened.solve().status!=zima::sketcher::SolveStatus::Conflicting &&
                    std::abs(*reopened.circular_radius(first)-5.0)<1e-7,
                    "Driving corner equality did not survive serialization");
            }
            auto conflicting=equal_corners;
            conflicting.corner_radii.front().dimension_visible=true;
            conflicting.corner_radii.back().dimension_visible=true;
            conflicting.corner_radii.front().radius=5.0;
            require(conflicting.solve().status==zima::sketcher::SolveStatus::Conflicting &&
                std::abs(conflicting.corner_radii.back().radius-4.0)<1e-7,
                "Corner equality overwrote a driving radius dimension");
            const auto mesh=equal_corners.viewer_mesh();
            require(std::ranges::any_of(mesh.constraint_markers,[&](const auto& marker) {
                return std::ranges::find(marker.participant_semantic_keys,"corner_radius:"+first)!=marker.participant_semantic_keys.end() &&
                    std::ranges::find(marker.participant_semantic_keys,"corner_radius:"+second)!=marker.participant_semantic_keys.end();
            }),"Equal corner marker lost its persisted source highlights");
        }

        for(const bool chain:{false,true})for(const bool reverse:{false,true})
            for(std::size_t driver=0;driver<4;++driver)for(const bool fixed:{false,true})for(const int dimension_kind:{-2,-1,0,1,2})
                for(const bool dimension_locked:{false,true}) {
                auto rounded=zima::sketcher::Sketch::create_default();
                const auto sides=rounded.add_rectangle(0,0,60,40);
                std::vector<std::string> corners;
                for(std::size_t i=0;i<4;++i)corners.push_back(rounded.add_corner_fillet(sides[i],sides[(i+1)%4],3).arc_id);
                for(std::size_t i=1;i<4;++i) {
                    const auto first=chain?corners[i-1]:corners[0];
                    static_cast<void>(rounded.add_equal_radius_constraint(reverse?corners[i]:first,reverse?first:corners[i]));
                }
                for(auto& point:rounded.points)point.fixed=fixed;
                std::string dimension_id;
                if(dimension_kind==0)rounded.corner_radii[driver].dimension_visible=true;
                else if(dimension_kind==-2)rounded.corner_radii[(driver+1)%4].dimension_visible=true;
                else if(dimension_kind>0) {
                    auto dimension=dimension_kind==1?rounded.create_arc_radius_dimension(corners[driver]):rounded.create_arc_diameter_dimension(corners[driver]);
                    dimension.locked=dimension_locked;dimension_id=dimension.id;rounded.apply_dimension(dimension);
                }
                std::vector<std::string> reference_dimensions;
                for(const bool diameter:{false,true}) {
                    auto reference=diameter?rounded.create_arc_diameter_dimension(corners[(driver+1)%4]):rounded.create_arc_radius_dimension(corners[(driver+2)%4]);
                    reference.driving=false;reference_dimensions.push_back(reference.id);rounded.apply_dimension(reference);
                }
                const auto original_points=rounded.points;
                const auto original_constraints=rounded.constraints;
                for(const double radius:{5.,0.,2.,0.,4.}) {
                    if(dimension_kind<=0)static_cast<void>(rounded.add_corner_fillet(sides[driver],sides[(driver+1)%4],radius));
                    else require(rounded.set_dimension_value(dimension_id,radius*(dimension_kind==2?2:1)),"Four-corner radius dimension edit failed");
                    require(std::ranges::all_of(rounded.corner_radii,[&](const auto& corner){return std::abs(corner.radius-radius)<1e-7;}),
                        "Four rounded rectangle corners did not follow one driving radius");
                    require(rounded.points==original_points&&rounded.constraints==original_constraints,
                        "Equal corner radius edit changed the original rectangle or identities");
                    auto reopened=zima::sketcher::Sketch::from_serialized(rounded.serialized());
                    require(reopened.solve().status!=zima::sketcher::SolveStatus::Conflicting&&reopened.corner_radii==rounded.corner_radii,
                        "Four equal corner radii did not survive reopening");
                    const auto profile=reopened.evaluated_profile_sketch();
                    require(profile.arcs.size()==(radius==0?0:4)&&std::ranges::all_of(profile.arcs,[&](const auto& arc){return std::abs(arc.radius-radius)<1e-7;}),
                        "Materialized rounded rectangle disagrees with its driving radius");
                    for(const auto& arc:profile.arcs)for(const auto& id:{arc.start_point_id,arc.end_point_id}) {
                        const auto* center=profile.find_point(arc.center_point_id);const auto* point=profile.find_point(id);
                        require(center&&point&&std::abs(std::hypot(point->x-center->x,point->y-center->y)-radius)<1e-7,
                            "Equal corner endpoint violates the independent circle equation");
                    }
                    for(std::size_t i=0;i<reference_dimensions.size();++i) {
                        const auto reference=std::ranges::find_if(rounded.dimensions,[&](const auto& dimension){return dimension.id==reference_dimensions[i];});
                        require(reference!=rounded.dimensions.end()&&!reference->driving&&std::abs(reference->value-radius*(i==1?2:1))<1e-7,
                            "Equal corner reference radius/diameter did not measure the entire driven component");
                    }
                }
                const auto saved=rounded.serialized();bool rejected=false;
                if(dimension_kind<=0)try {static_cast<void>(rounded.add_corner_fillet(sides[driver],sides[(driver+1)%4],30));}catch(const std::exception&){rejected=true;}
                else rejected=!rounded.set_dimension_value(dimension_id,30*(dimension_kind==2?2:1));
                require(rejected&&rounded.serialized()==saved,"Impossible equal corner radius was not rejected atomically");
                const auto point=rounded.points.back();
                const bool moved=rounded.move_point(point.id,point.x,point.y+1);
                if(fixed)require(!moved&&rounded.serialized()==saved,"Fixed rounded rectangle escaped its constraints when dragged");
                else {
                    const auto* actual=rounded.find_point(point.id);
                    require(moved&&actual&&std::hypot(actual->x-point.x,actual->y-point.y)>1e-5,
                        "Free rounded rectangle point drag reported success without movement");
                    require(std::ranges::all_of(rounded.corner_radii,[](const auto& corner){return std::abs(corner.radius-4)<1e-7;}),
                        "Rectangle drag broke the connected equal-radius component");
                }
            }
        for(const bool external:{false,true})for(const bool reverse:{false,true}) {
            auto rounded=zima::sketcher::Sketch::create_default();
            const auto sides=rounded.add_rectangle(0,0,60,40);
            std::vector<std::string> ids;
            for(std::size_t i=0;i<4;++i)ids.push_back(rounded.add_corner_fillet(sides[i],sides[(i+1)%4],3).arc_id);
            for(std::size_t i=1;i<4;++i)static_cast<void>(rounded.add_equal_radius_constraint(ids[0],ids[i]));
            std::string support;
            if(external) {
                auto reference=zima::sketcher::Sketch::create_external_reference(zima::sketcher::ExternalReferenceKind::Edge);
                reference.source_document_id="radius-support-document";reference.source_owner_id="radius-support-owner";reference.source_semantic_key="edge:circle";
                for(int i=0;i<=32;++i){const double a=2*std::numbers::pi*i/32.;reference.cached_points.push_back({100+3*std::cos(a),100+3*std::sin(a)});}
                support=reference.id;rounded.add_external_reference(reference);
            } else support=rounded.add_circle(100,100,3);
            static_cast<void>(rounded.add_equal_radius_constraint(reverse?support:ids[0],reverse?ids[0]:support));
            const auto sources=rounded.external_references;
            for(const double value:{5.,0.,2.}) {
                const auto before=rounded.serialized();bool rejected=false;
                try {static_cast<void>(rounded.add_corner_fillet(sides[2],sides[3],value));}catch(const std::exception&){rejected=true;}
                if(external||value==0)require(rejected&&rounded.serialized()==before,"Immutable or zero-circle equality edit was not rejected atomically");
                else require(!rejected&&std::abs(*rounded.circular_radius(support)-value)<1e-6&&
                    std::ranges::all_of(rounded.corner_radii,[&](const auto& r){return std::abs(r.radius-value)<1e-6;}),"Corner gesture failed to drive a free native circular support");
                require(rounded.external_references==sources,"Corner gesture modified read-only external geometry");
            }
        }
        for(const bool locked:{false,true})for(const bool diameter:{false,true}) {
            auto rounded=zima::sketcher::Sketch::create_default();const auto sides=rounded.add_rectangle(0,0,60,40);
            const auto first=rounded.add_corner_fillet(sides[0],sides[1],3).arc_id;
            const auto second=rounded.add_corner_fillet(sides[2],sides[3],3).arc_id;
            static_cast<void>(rounded.add_equal_radius_constraint(first,second));
            auto dimension=diameter?rounded.create_arc_diameter_dimension(first):rounded.create_arc_radius_dimension(first);
            dimension.locked=locked;rounded.apply_dimension(dimension);
            for(const double value:{5.,0.}) {
                const auto before=rounded.serialized();bool rejected=false;
                try {static_cast<void>(rounded.add_corner_fillet(sides[2],sides[3],value));}catch(const std::exception&){rejected=true;}
                require(rejected&&rounded.serialized()==before,"Corner gesture escaped another member's driving R/D constraint");
            }
        }
        for(const std::size_t count:{3u,8u,16u})for(const bool reverse:{false,true})for(const bool diameter:{false,true}) {
            auto group=zima::sketcher::Sketch::create_default();std::vector<std::string> ids;
            for(std::size_t i=0;i<count;++i)ids.push_back(group.add_circle(20*static_cast<double>(i),0,3));
            for(std::size_t i=1;i<count;++i)static_cast<void>(group.add_equal_radius_constraint(reverse?ids[i]:ids[i-1],reverse?ids[i-1]:ids[i]));
            auto dimension=diameter?group.create_circle_diameter_dimension(ids.back()):group.create_circle_radius_dimension(ids.back());
            group.apply_dimension(dimension);
            for(const double radius:{5.,2.,4.}) {
                require(group.set_dimension_value(dimension.id,radius*(diameter?2:1)),"Long equal-radius chain rejected its driving dimension");
                require(std::ranges::all_of(group.circles,[&](const auto& circle){return std::abs(circle.radius-radius)<1e-7;}),
                    "Long equal-radius chain propagated only to a directly connected pair");
            }
        }
        auto corner_fillet = zima::sketcher::Sketch::create_default();
        const auto fillet_first = corner_fillet.add_segment(
            10.0, 0.0, 0.0, 0.0);
        const auto fillet_second = corner_fillet.add_segment(
            0.0, 0.0, 0.0, 10.0);
        const auto fillet_corner_id =
            corner_fillet.segments.front().second_point_id;
        require(corner_fillet.points.size() == 3 &&
                    corner_fillet.segments.front().second_point_id ==
                        corner_fillet.segments[1].first_point_id,
                "Connected segments created two points at one Sketch position");
        const auto fillet = corner_fillet.add_corner_fillet(
            fillet_first, fillet_second, 2.0);
        const auto free_corner_dof = corner_fillet.solve();
        require(free_corner_dof.status ==
                    zima::sketcher::SolveStatus::UnderConstrained &&
                    free_corner_dof.remaining_degrees_of_freedom == 7,
                "Unannotated corner radius did not expose its seven source/parameter DOF");
        const auto evaluated_fillet = corner_fillet.evaluated_profile_sketch();
        const auto trimmed_first = std::find_if(
            evaluated_fillet.segments.begin(), evaluated_fillet.segments.end(),
            [&](const auto& segment) { return segment.id == fillet_first; });
        const auto trimmed_second = std::find_if(
            evaluated_fillet.segments.begin(), evaluated_fillet.segments.end(),
            [&](const auto& segment) { return segment.id == fillet_second; });
        const auto first_tangent_id = trimmed_first->first_point_id ==
                corner_fillet.segments[0].first_point_id
            ? trimmed_first->second_point_id : trimmed_first->first_point_id;
        const auto second_tangent_id = trimmed_second->first_point_id ==
                corner_fillet.segments[1].second_point_id
            ? trimmed_second->second_point_id : trimmed_second->first_point_id;
        const auto* fillet_first_point =
            evaluated_fillet.find_point(first_tangent_id);
        const auto* fillet_second_point =
            evaluated_fillet.find_point(second_tangent_id);
        require(!fillet.arc_id.empty() && corner_fillet.arcs.empty() &&
                    corner_fillet.corner_radii.size() == 1 &&
                    corner_fillet.corner_radii.front().id == fillet.arc_id &&
                    corner_fillet.corner_radii.front().vertex_id ==
                        fillet_corner_id &&
                    corner_fillet.segments.front().second_point_id ==
                        fillet_corner_id &&
                    corner_fillet.segments[1].first_point_id ==
                        fillet_corner_id &&
                    evaluated_fillet.arcs.size() == 1 &&
                    evaluated_fillet.arcs.front().id == fillet.arc_id &&
                    fillet_first_point != nullptr && fillet_second_point != nullptr &&
                    trimmed_first != evaluated_fillet.segments.end() &&
                    trimmed_second != evaluated_fillet.segments.end() &&
                    first_tangent_id != fillet_corner_id &&
                    second_tangent_id != fillet_corner_id &&
                    corner_fillet.find_point(fillet_corner_id) != nullptr &&
                    std::abs(std::hypot(fillet_first_point->x, fillet_first_point->y) -
                        2.0) < 1.0e-7 &&
                    std::abs(std::hypot(fillet_second_point->x, fillet_second_point->y) -
                        2.0) < 1.0e-7 &&
                    std::count_if(evaluated_fillet.constraints.begin(),
                        evaluated_fillet.constraints.end(), [](const auto& value) {
                            return value.kind == zima::sketcher::ConstraintKind::Tangent;
                        }) == 2,
                "Sketch corner radius did not preserve its source graph and "
                "evaluate stable trimmed tangent geometry");
        const auto loaded_fillet = zima::sketcher::Sketch::from_serialized(
            corner_fillet.serialized());
        require(loaded_fillet.corner_radii == corner_fillet.corner_radii &&
                    loaded_fillet.points == corner_fillet.points &&
                    loaded_fillet.segments == corner_fillet.segments,
                "Sketch corner radius did not survive persistence");
        auto coincident_corner_fillet = zima::sketcher::Sketch::create_default();
        const auto coincident_fillet_first = coincident_corner_fillet.add_segment(
            10.0, 0.0, 0.0, 0.0);
        const auto coincident_fillet_second = coincident_corner_fillet.add_segment(
            0.01, 0.0, 0.0, 10.0);
        const auto first_corner_point =
            coincident_corner_fillet.segments[0].second_point_id;
        const auto second_corner_point =
            coincident_corner_fillet.segments[1].first_point_id;
        require(first_corner_point != second_corner_point,
                "Coincident-corner fixture unexpectedly reused one point ID");
        static_cast<void>(coincident_corner_fillet.merge_points(
            first_corner_point, second_corner_point));
        static_cast<void>(coincident_corner_fillet.add_corner_fillet(
            coincident_fillet_first, coincident_fillet_second, 2.0));
        require(coincident_corner_fillet.corner_radii.size() == 1 &&
                    coincident_corner_fillet.segments[0].second_point_id ==
                        coincident_corner_fillet.segments[1].first_point_id &&
                    coincident_corner_fillet.find_point(second_corner_point) == nullptr &&
                    std::none_of(coincident_corner_fillet.constraints.begin(),
                        coincident_corner_fillet.constraints.end(),
                        [](const auto& constraint) {
                            return constraint.kind ==
                                zima::sketcher::ConstraintKind::Coincident;
                        }),
                "Corner fillet did not normalize two C-connected segment endpoints");
        const auto fillet_mesh = corner_fillet.viewer_mesh();
        const auto visible_first = corner_fillet.visible_segment_endpoints(
            fillet_first);
        require(std::count_if(fillet_mesh.points.begin(), fillet_mesh.points.end(),
                    [&](const auto& point) {
                        return point.reference.semantic_key ==
                            "point:" + fillet_corner_id;
                    }) == 1 &&
                    std::count_if(fillet_mesh.points.begin(), fillet_mesh.points.end(),
                        [](const auto& point) {
                            return point.reference.semantic_key.starts_with(
                                "corner_radius_handle:");
                        }) == 2 &&
                    std::none_of(fillet_mesh.points.begin(), fillet_mesh.points.end(),
                        [&](const auto& point) {
                            return point.reference.semantic_key.starts_with("point:") &&
                                corner_fillet.find_point(
                                    point.reference.semantic_key.substr(6)) == nullptr;
                        }) &&
                    std::any_of(fillet_mesh.edges.begin(), fillet_mesh.edges.end(),
                        [&](const auto& edge) {
                            return edge.reference.semantic_key ==
                                "corner_radius:" + fillet.arc_id;
                        }) &&
                    visible_first &&
                    std::abs((visible_first->first[0] +
                        visible_first->second[0]) * 0.5 - 6.0) < 1.0e-7 &&
                    std::any_of(fillet_mesh.points.begin(), fillet_mesh.points.end(),
                        [&](const auto& point) {
                            return point.reference.semantic_key ==
                                    "sketch_midpoint:" + fillet_first &&
                                std::abs(point.position.x - 5.0) < 1.0e-7;
                        }),
                "Corner radius View exposed derived points or lost its child arc");
        auto ordinary_segment_sketch =
            zima::sketcher::Sketch::create_default();
        const auto ordinary_segment_id = ordinary_segment_sketch.add_segment(
            10.0, 0.0, 0.0, 0.0);
        const auto ordinary_segment_dimension =
            ordinary_segment_sketch.create_segment_dimension(
                ordinary_segment_id, DimensionKind::Distance);
        auto inactive_corner = corner_fillet;
        inactive_corner.corner_radii.front().suppressed = true;
        const auto inactive_corner_dimension =
            inactive_corner.create_segment_dimension(
                fillet_first, DimensionKind::Distance);
        const auto trimmed_distance = corner_fillet.create_segment_dimension(
            fillet_first, DimensionKind::Distance);
        const auto trimmed_x = corner_fillet.create_segment_dimension(
            fillet_first, DimensionKind::DistanceX);
        const auto trimmed_y = corner_fillet.create_segment_dimension(
            fillet_second, DimensionKind::DistanceY);
        require(ordinary_segment_dimension.geometry_id.empty() &&
                    std::abs(ordinary_segment_dimension.value - 10.0) < 1.0e-9 &&
                    inactive_corner_dimension.geometry_id.empty() &&
                    std::abs(inactive_corner_dimension.value - 10.0) < 1.0e-9 &&
                    trimmed_distance.geometry_id == fillet_first &&
                    std::abs(trimmed_distance.value - 8.0) < 1.0e-9 &&
                    trimmed_x.geometry_id == fillet_first &&
                    std::abs(trimmed_x.value + 8.0) < 1.0e-9 &&
                    trimmed_y.geometry_id == fillet_second &&
                    std::abs(trimmed_y.value - 8.0) < 1.0e-9,
                "Segment dimensions did not distinguish active trimmed length "
                "from ordinary point-to-point geometry");

        auto dimensioned_corner = corner_fillet;
        dimensioned_corner.find_point(fillet_corner_id)->fixed = true;
        auto driving_trimmed = dimensioned_corner.create_segment_dimension(
            fillet_first, DimensionKind::Distance);
        driving_trimmed.value = 7.0;
        driving_trimmed.placement = std::array{5.0, -3.0};
        const auto driving_trimmed_id = driving_trimmed.id;
        dimensioned_corner.apply_dimension(driving_trimmed);
        const auto applied_visible =
            dimensioned_corner.visible_segment_endpoints(fillet_first);
        require(applied_visible &&
                    std::abs(std::hypot(
                        applied_visible->second[0] - applied_visible->first[0],
                        applied_visible->second[1] - applied_visible->first[1]) -
                        7.0) < 1.0e-7 &&
                    dimensioned_corner.set_dimension_value(
                        driving_trimmed_id, 6.0),
                "Visible corner-segment length did not converge on apply/edit");
        const auto edited_visible =
            dimensioned_corner.visible_segment_endpoints(fillet_first);
        require(edited_visible.has_value(),
                "Edited corner segment lost its visible endpoints");
        const auto edited_solve = dimensioned_corner.solve();
        const auto dimensioned_mesh = dimensioned_corner.viewer_mesh();
        const auto rendered_trimmed = std::find_if(
            dimensioned_mesh.dimensions.begin(),
            dimensioned_mesh.dimensions.end(), [&](const auto& dimension) {
                return dimension.reference.semantic_key ==
                    "dimension:" + driving_trimmed_id;
            });
        const auto expected_first = dimensioned_corner.world_point(
            edited_visible->first[0], edited_visible->first[1]);
        const auto expected_second = dimensioned_corner.world_point(
            edited_visible->second[0], edited_visible->second[1]);
        const auto world_distance = [](const auto& first, const auto& second) {
            return std::hypot(
                std::hypot(first.x - second.x, first.y - second.y),
                first.z - second.z);
        };
        require(edited_solve.status !=
                    zima::sketcher::SolveStatus::Conflicting &&
                    edited_solve.maximum_residual < 1.0e-7 &&
                    std::abs(std::hypot(
                        edited_visible->second[0] - edited_visible->first[0],
                        edited_visible->second[1] - edited_visible->first[1]) -
                        6.0) < 1.0e-7 &&
                    rendered_trimmed != dimensioned_mesh.dimensions.end() &&
                    std::abs(rendered_trimmed->value - 6.0) < 1.0e-7 &&
                    world_distance(rendered_trimmed->witness_first,
                        expected_first) < 1.0e-7 &&
                    world_distance(rendered_trimmed->witness_second,
                        expected_second) < 1.0e-7,
                "Edited visible corner-segment dimension disappeared or used "
                "the virtual sharp corner in the Viewer");

        auto signed_x_corner = corner_fillet;
        signed_x_corner.find_point(fillet_corner_id)->fixed = true;
        auto signed_x = signed_x_corner.create_segment_dimension(
            fillet_first, DimensionKind::DistanceX);
        signed_x.value = -7.0;
        const auto signed_x_id = signed_x.id;
        signed_x_corner.apply_dimension(signed_x);
        require(signed_x_corner.set_dimension_value(signed_x_id, 6.0),
                "Positive magnitude did not retain the visible X dimension orientation");
        const auto signed_x_visible =
            signed_x_corner.visible_segment_endpoints(fillet_first);
        auto signed_y_corner = corner_fillet;
        signed_y_corner.find_point(fillet_corner_id)->fixed = true;
        auto signed_y = signed_y_corner.create_segment_dimension(
            fillet_second, DimensionKind::DistanceY);
        signed_y.value = 7.0;
        const auto signed_y_id = signed_y.id;
        signed_y_corner.apply_dimension(signed_y);
        require(signed_y_corner.set_dimension_value(signed_y_id, 6.0),
                "Positive visible Y dimension did not accept an edit");
        const auto signed_y_visible =
            signed_y_corner.visible_segment_endpoints(fillet_second);
        require(signed_x_visible && signed_y_visible &&
                    std::abs(signed_x_visible->second[0] -
                        signed_x_visible->first[0] + 6.0) < 1.0e-7 &&
                    std::abs(signed_y_visible->second[1] -
                        signed_y_visible->first[1] - 6.0) < 1.0e-7,
                "Visible corner-segment X/Y dimensions lost their signed orientation");

        auto reference_corner = corner_fillet;
        auto reference_trimmed = reference_corner.create_segment_dimension(
            fillet_first, DimensionKind::Distance);
        reference_trimmed.driving = false;
        const auto reference_trimmed_id = reference_trimmed.id;
        reference_corner.apply_dimension(reference_trimmed);
        const auto reference_outer_id =
            reference_corner.segments.front().first_point_id;
        require(reference_corner.move_point(reference_outer_id, 12.0, 0.0),
                "Reference visible corner-segment fixture could not be moved");
        const auto refreshed_reference = std::find_if(
            reference_corner.dimensions.begin(),
            reference_corner.dimensions.end(), [&](const auto& dimension) {
                return dimension.id == reference_trimmed_id;
            });
        require(refreshed_reference != reference_corner.dimensions.end() &&
                    !refreshed_reference->driving &&
                    refreshed_reference->geometry_id == fillet_first &&
                    std::abs(refreshed_reference->value - 10.0) < 1.0e-7,
                "Reference dimension did not refresh from the visible trimmed length");
        const auto handle_candidates = zima::viewer::filter_candidates(
            zima::viewer::ordered_viewer_candidates(
                fillet_mesh, {2.0, 0.0, 10.0}, {0.0, 0.0, -1.0}, 0.2),
            {zima::viewer::CandidateKind::SketchPoint});
        require(std::any_of(handle_candidates.begin(), handle_candidates.end(),
                    [](const auto& candidate) {
                        return candidate.semantic_key.starts_with(
                            "corner_radius_handle:");
                    }),
                "Corner radius tangent handle was not offered as a Sketch control point");
        corner_fillet.corner_radii.front().dimension_visible = true;
        corner_fillet.corner_radii.front().dimension_placement =
            std::array{3.0, 3.0};
        const auto radius_dimension_mesh = corner_fillet.viewer_mesh();
        const auto driven_corner_dof = corner_fillet.solve();
        require(std::any_of(radius_dimension_mesh.dimensions.begin(),
                    radius_dimension_mesh.dimensions.end(), [&](const auto& dimension) {
                        return dimension.reference.semantic_key ==
                                "corner_dimension:" + fillet.arc_id &&
                            std::abs(dimension.value - 2.0) < 1.0e-9;
                    }) && corner_fillet.dimensions.empty() &&
                    driven_corner_dof.remaining_degrees_of_freedom == 6,
                "Corner radius annotation was mixed into generic Sketch dimensions");
        static_cast<void>(corner_fillet.add_corner_fillet(
            fillet_first, fillet_second, 0.0));
        const auto sharp_mesh = corner_fillet.viewer_mesh();
        require(corner_fillet.corner_radii.size() == 1 &&
                    corner_fillet.corner_radii.front().id == fillet.arc_id &&
                    corner_fillet.corner_radii.front().radius == 0.0 &&
                    corner_fillet.dimensions.empty() &&
                    corner_fillet.corner_radii.front().dimension_visible &&
                    corner_fillet.arcs.empty() &&
                    corner_fillet.points.size() == 3 &&
                    corner_fillet.segments[0].second_point_id == fillet_corner_id &&
                    corner_fillet.segments[1].first_point_id == fillet_corner_id &&
                    std::none_of(sharp_mesh.edges.begin(), sharp_mesh.edges.end(),
                        [&](const auto& edge) {
                            return edge.reference.semantic_key ==
                                "corner_radius:" + fillet.arc_id;
                        }) &&
                    std::none_of(sharp_mesh.points.begin(), sharp_mesh.points.end(),
                        [](const auto& point) {
                            return point.reference.semantic_key.starts_with(
                                "corner_radius_handle:");
                        }) &&
                    std::any_of(sharp_mesh.dimensions.begin(),
                        sharp_mesh.dimensions.end(), [&](const auto& dimension) {
                            return dimension.reference.semantic_key ==
                                    "corner_dimension:" + fillet.arc_id &&
                                dimension.value == 0.0;
                        }),
                "R0 did not preserve its dimension and restore the sharp source corner");
        auto polygon = zima::sketcher::Sketch::create_default();
        const auto polygon_result = polygon.add_regular_polygon(
            0.0, 0.0, 10.0, 0.0, 6);
        const auto point_on_circle_count = std::count_if(
            polygon.constraints.begin(), polygon.constraints.end(), [](const auto& value) {
                return value.kind == zima::sketcher::ConstraintKind::PointOnCircle;
            });
        const auto equal_length_count = std::count_if(
            polygon.constraints.begin(), polygon.constraints.end(), [](const auto& value) {
                return value.kind == zima::sketcher::ConstraintKind::EqualLength;
            });
        require(polygon_result.vertex_ids.size() == 6 &&
                    polygon_result.segment_ids.size() == 6 &&
                    polygon.points.size() == 7 && polygon.segments.size() == 6 &&
                    polygon.circles.size() == 1 &&
                    polygon.circles.front().construction &&
                    point_on_circle_count == 6 && equal_length_count == 5,
                "Regular polygon lost its support circle or parametric constraints");
        const auto polygon_center_id = polygon.circles.front().center_point_id;
        require(polygon.move_point(polygon_center_id, 5.0, -3.0),
                "Regular polygon centre could not be moved transactionally");
        auto polygon_radius = polygon.create_circle_radius_dimension(
            polygon_result.support_circle_id);
        polygon_radius.value = 20.0;
        polygon.apply_dimension(std::move(polygon_radius));
        const auto* polygon_center = polygon.find_point(polygon_center_id);
        for (std::size_t index = 0; index < polygon_result.vertex_ids.size(); ++index) {
            const auto* vertex = polygon.find_point(polygon_result.vertex_ids[index]);
            const auto* next_vertex = polygon.find_point(
                polygon_result.vertex_ids[(index + 1) % polygon_result.vertex_ids.size()]);
            require(std::abs(std::hypot(
                        vertex->x - polygon_center->x,
                        vertex->y - polygon_center->y) - 20.0) < 1.0e-7 &&
                        std::abs(std::hypot(
                            next_vertex->x - vertex->x,
                            next_vertex->y - vertex->y) - 20.0) < 1.0e-7,
                    "Regular hexagon did not regenerate from its support radius");
        }
        const auto loaded_polygon = zima::sketcher::Sketch::from_serialized(
            polygon.serialized());
        require(loaded_polygon.constraints == polygon.constraints &&
                    loaded_polygon.circles == polygon.circles &&
                    loaded_polygon.segments == polygon.segments,
                "Regular polygon constraints did not survive serialization");
        auto rotating_polygon = zima::sketcher::Sketch::create_default();
        const auto rotating_polygon_result = rotating_polygon.add_regular_polygon(
            0.0, 0.0, 10.0, 0.0, 6);
        const auto rotating_center_id =
            rotating_polygon.circles.front().center_point_id;
        rotating_polygon.find_point(rotating_center_id)->fixed = true;
        auto rotating_radius = rotating_polygon.create_circle_radius_dimension(
            rotating_polygon_result.support_circle_id);
        rotating_radius.value = 15.0;
        rotating_polygon.apply_dimension(std::move(rotating_radius));
        rotating_polygon.dimensions.front().locked = true;
        const auto rotating_before = rotating_polygon;
        const auto rotating_vertex_id = rotating_polygon_result.vertex_ids.front();
        require(rotating_polygon.move_point(rotating_vertex_id, 0.0, 15.0) &&
                    std::abs(rotating_polygon.find_point(rotating_vertex_id)->x) <
                        1.0e-7 &&
                    std::abs(rotating_polygon.find_point(rotating_vertex_id)->y -
                        15.0) < 1.0e-7 &&
                    std::abs(rotating_polygon.circles.front().radius - 15.0) <
                        1.0e-9 &&
                    rotating_polygon.solve().maximum_residual < 1.0e-7,
                "Regular polygon could not rotate while preserving its driven size");
        const auto* rotating_center = rotating_polygon.find_point(rotating_center_id);
        for (std::size_t index = 0;
             index < rotating_polygon_result.vertex_ids.size(); ++index) {
            const auto* vertex = rotating_polygon.find_point(
                rotating_polygon_result.vertex_ids[index]);
            const auto* next_vertex = rotating_polygon.find_point(
                rotating_polygon_result.vertex_ids[
                    (index + 1) % rotating_polygon_result.vertex_ids.size()]);
            require(std::abs(std::hypot(vertex->x - rotating_center->x,
                                vertex->y - rotating_center->y) - 15.0) < 1.0e-7 &&
                        std::abs(std::hypot(next_vertex->x - vertex->x,
                                next_vertex->y - vertex->y) - 15.0) < 1.0e-7,
                    "Rotated regular polygon lost radius or equal side length");
        }
        require(rotating_polygon.move_point(rotating_vertex_id, 15.0, 0.0) &&
                    rotating_polygon.solve().maximum_residual < 1.0e-7,
                "Regular polygon could not return from a rotation drag");
        for (const auto& original_point : rotating_before.points) {
            const auto* returned = rotating_polygon.find_point(original_point.id);
            require(returned != nullptr &&
                        std::hypot(returned->x - original_point.x,
                            returned->y - original_point.y) < 1.0e-6,
                    "Regular polygon accumulated drift after rotation and return");
        }
        require(rotating_polygon.constraints == rotating_before.constraints &&
                    rotating_polygon.dimensions == rotating_before.dimensions,
                "Regular polygon rotation changed persisted relations");
        auto blocked_polygon = rotating_before;
        for (const auto& vertex_id : rotating_polygon_result.vertex_ids) {
            blocked_polygon.find_point(vertex_id)->fixed = true;
        }
        const auto blocked_polygon_before = blocked_polygon;
        require(!blocked_polygon.move_point(rotating_vertex_id, 0.0, 15.0) &&
                    blocked_polygon.points == blocked_polygon_before.points &&
                    blocked_polygon.constraints == blocked_polygon_before.constraints &&
                    blocked_polygon.dimensions == blocked_polygon_before.dimensions,
                "Fully anchored polygon drag was not rejected atomically");
        for (const unsigned side_count : {4U, 6U, 8U}) {
            auto polygon_matrix = zima::sketcher::Sketch::create_default();
            constexpr double center_x = 3.0;
            constexpr double center_y = -2.0;
            constexpr double radius = 12.0;
            const auto matrix_result = polygon_matrix.add_regular_polygon(
                center_x, center_y, center_x + radius, center_y, side_count);
            polygon_matrix.find_point(
                polygon_matrix.circles.front().center_point_id)->fixed = true;
            auto matrix_radius = polygon_matrix.create_circle_radius_dimension(
                matrix_result.support_circle_id);
            matrix_radius.value = radius;
            polygon_matrix.apply_dimension(std::move(matrix_radius));
            polygon_matrix.dimensions.front().locked = true;
            const auto matrix_before = polygon_matrix;
            const auto matrix_root = matrix_result.vertex_ids.front();
            require(polygon_matrix.move_point(
                        matrix_root, center_x, center_y - radius) &&
                        polygon_matrix.solve().maximum_residual < 1.0e-7,
                    "Regular polygon orientation matrix rejected a valid rotation");
            const auto* matrix_center = polygon_matrix.find_point(
                polygon_matrix.circles.front().center_point_id);
            for (std::size_t index = 0; index < matrix_result.vertex_ids.size(); ++index) {
                const auto* vertex = polygon_matrix.find_point(
                    matrix_result.vertex_ids[index]);
                const auto* next_vertex = polygon_matrix.find_point(
                    matrix_result.vertex_ids[
                        (index + 1) % matrix_result.vertex_ids.size()]);
                const double expected_side = 2.0 * radius * std::sin(
                    3.14159265358979323846 / static_cast<double>(side_count));
                require(std::abs(std::hypot(vertex->x - matrix_center->x,
                                    vertex->y - matrix_center->y) - radius) < 1.0e-7 &&
                            std::abs(std::hypot(next_vertex->x - vertex->x,
                                    next_vertex->y - vertex->y) - expected_side) <
                                1.0e-7,
                        "Regular polygon orientation matrix changed its shape");
            }
            require(polygon_matrix.move_point(
                        matrix_root, center_x + radius, center_y) &&
                        polygon_matrix.solve().maximum_residual < 1.0e-7,
                    "Regular polygon orientation matrix could not return");
            for (const auto& original_point : matrix_before.points) {
                const auto* returned = polygon_matrix.find_point(original_point.id);
                require(returned != nullptr &&
                            std::hypot(returned->x - original_point.x,
                                returned->y - original_point.y) < 1.0e-6,
                        "Regular polygon orientation matrix accumulated drift");
            }
        }
        for (const unsigned side_count : {4U, 6U, 8U})
        for (const bool vertical : {false, true})
        for (const bool direction_pair : {false, true}) {
            auto directed = zima::sketcher::Sketch::create_default();
            constexpr double center_x = 3.0;
            constexpr double center_y = -2.0;
            constexpr double initial_radius = 12.0;
            const double start_angle = vertical
                ? -std::numbers::pi / static_cast<double>(side_count)
                : -std::numbers::pi * 0.5 -
                    std::numbers::pi / static_cast<double>(side_count);
            const auto result = directed.add_regular_polygon(
                center_x, center_y,
                center_x + initial_radius * std::cos(start_angle),
                center_y + initial_radius * std::sin(start_angle), side_count);
            directed.find_point(
                directed.circles.front().center_point_id)->fixed = true;
            if (direction_pair) {
                const auto axis = vertical
                    ? directed.add_segment(-40.0, -10.0, -40.0, 10.0,
                        1.0e-6, true)
                    : directed.add_segment(-50.0, 20.0, -30.0, 20.0,
                        1.0e-6, true);
                const auto support = std::ranges::find(
                    directed.segments, axis, &zima::sketcher::SketchSegment::id);
                directed.find_point(support->first_point_id)->fixed = true;
                directed.find_point(support->second_point_id)->fixed = true;
                static_cast<void>(directed.add_segment_pair_constraint(
                    axis, result.segment_ids.front(),
                    zima::sketcher::ConstraintKind::Parallel));
            } else {
                static_cast<void>(directed.add_segment_constraint(
                    result.segment_ids.front(), vertical
                        ? zima::sketcher::ConstraintKind::Vertical
                        : zima::sketcher::ConstraintKind::Horizontal));
            }
            const auto orientation = [&](const auto& value) {
                double twice_area{};
                for (std::size_t index = 0; index < result.vertex_ids.size(); ++index) {
                    const auto* first = value.find_point(result.vertex_ids[index]);
                    const auto* second = value.find_point(
                        result.vertex_ids[(index + 1) % result.vertex_ids.size()]);
                    twice_area += first->x * second->y - first->y * second->x;
                }
                return twice_area;
            };
            const double original_orientation = orientation(directed);
            for (const double radius : {18.0, 7.0, 19.0, 11.0}) {
                require(directed.move_point(result.vertex_ids.front(),
                            center_x + radius * std::cos(0.37),
                            center_y + radius * std::sin(0.37)),
                    "Direction-constrained regular polygon rejected radial drag");
                const auto* center = directed.find_point(
                    directed.circles.front().center_point_id);
                const auto* first = directed.find_point(
                    directed.segments.front().first_point_id);
                const auto* second = directed.find_point(
                    directed.segments.front().second_point_id);
                require(center != nullptr &&
                        std::abs(directed.circles.front().radius - radius) < 1.0e-7 &&
                        std::abs(vertical ? second->x - first->x
                                          : second->y - first->y) < 1.0e-7 &&
                        original_orientation * orientation(directed) > 0.0 &&
                        directed.solve().maximum_residual < 1.0e-7,
                    "Direction-constrained regular polygon folded or lost H/V");
                const double side = 2.0 * radius * std::sin(
                    std::numbers::pi / static_cast<double>(side_count));
                for (std::size_t index = 0; index < result.vertex_ids.size(); ++index) {
                    const auto* vertex = directed.find_point(result.vertex_ids[index]);
                    const auto* next = directed.find_point(
                        result.vertex_ids[(index + 1) % result.vertex_ids.size()]);
                    require(std::abs(std::hypot(vertex->x - center->x,
                                        vertex->y - center->y) - radius) < 1.0e-7 &&
                                std::abs(std::hypot(next->x - vertex->x,
                                        next->y - vertex->y) - side) < 1.0e-7,
                        "Direction-constrained regular polygon lost its regular shape");
                }
                directed = zima::sketcher::Sketch::from_serialized(
                    directed.serialized());
            }
            auto locked = directed;
            auto size = locked.create_circle_radius_dimension(
                result.support_circle_id);
            size.locked = true;
            locked.apply_dimension(std::move(size));
            const auto unchanged = locked.serialized();
            require(!locked.move_point(result.vertex_ids.front(),
                        center_x + 14.0, center_y + 14.0) &&
                    locked.serialized() == unchanged,
                "Locked direction-constrained polygon accepted an impossible drag");
        }
        const auto polygon_before_invalid = polygon;
        bool invalid_polygon_rejected = false;
        try {
            static_cast<void>(polygon.add_regular_polygon(
                0.0, 0.0, 10.0, 0.0, 5));
        } catch (const std::invalid_argument&) {
            invalid_polygon_rejected = true;
        }
        require(invalid_polygon_rejected && polygon.points == polygon_before_invalid.points &&
                    polygon.constraints == polygon_before_invalid.constraints,
                "Unsupported regular polygon partially changed the Sketch");
        auto mirrored = zima::sketcher::Sketch::create_default();
        const auto mirror_axis = mirrored.add_segment(
            0.0, -20.0, 0.0, 20.0, 1.0e-6, true);
        const auto mirror_first = mirrored.add_segment(2.0, 1.0, 4.0, 1.0);
        const auto mirror_second = mirrored.add_segment(4.0, 1.0, 4.0, 3.0);
        static_cast<void>(mirrored.add_segment_constraint(
            mirror_first, zima::sketcher::ConstraintKind::Horizontal));
        static_cast<void>(mirrored.add_segment_constraint(
            mirror_second, zima::sketcher::ConstraintKind::Vertical));
        static_cast<void>(mirrored.add_segment_pair_constraint(
            mirror_first, mirror_second,
            zima::sketcher::ConstraintKind::EqualLength));
        auto mirror_context=zima::sketcher::Sketch::create_external_reference(
            zima::sketcher::ExternalReferenceKind::Point);
        mirror_context.source_document_id="read-only-mirror-context";
        mirror_context.source_owner_id="source-point";mirror_context.source_semantic_key="point";
        mirror_context.cached_points={{3,2}};mirrored.add_external_reference(mirror_context);
        const auto mirror_read_only=mirrored.external_references;
        const std::vector<std::string> mixed_sources{mirror_context.id,mirror_first,
            mirrored.constraints.front().id,"sketch_origin",mirror_second,"unsupported-object"};
        require(mirrored.mirror_source_geometry_ids(mixed_sources)==std::vector<std::string>{mirror_first,mirror_second},
            "Mixed mirror selection retained references or unsupported objects");
        const auto mirrored_pair = mirrored.mirror_geometry(mixed_sources, mirror_axis);
        require(mirrored.external_references==mirror_read_only,"Mirror modified its read-only selection context");
        require(mirrored_pair.geometry_ids.size() == 2,
                "Sketch mirror did not return two new segment identities");
        const auto mirrored_first = std::find_if(
            mirrored.segments.begin(), mirrored.segments.end(), [&](const auto& value) {
                return value.id == mirrored_pair.geometry_ids[0];
            });
        const auto mirrored_second = std::find_if(
            mirrored.segments.begin(), mirrored.segments.end(), [&](const auto& value) {
                return value.id == mirrored_pair.geometry_ids[1];
            });
        require(mirrored_first != mirrored.segments.end() &&
                    mirrored_second != mirrored.segments.end(),
                "Sketch mirror did not return its new segment identities");
        const auto* mirrored_start = mirrored.find_point(
            mirrored_first->first_point_id);
        const auto* mirrored_corner = mirrored.find_point(
            mirrored_first->second_point_id);
        const auto* mirrored_end = mirrored.find_point(
            mirrored_second->second_point_id);
        require(mirrored_first->second_point_id == mirrored_second->first_point_id &&
                    std::abs(mirrored_start->x + 2.0) < 1.0e-9 &&
                    std::abs(mirrored_corner->x + 4.0) < 1.0e-9 &&
                    std::abs(mirrored_end->x + 4.0) < 1.0e-9 &&
                    mirrored.constraints.size() == 6,
                "Sketch mirror lost reflected coordinates, shared topology, or constraints");
        require(std::count_if(
                    mirrored.constraints.begin(), mirrored.constraints.end(),
                    [](const auto& constraint) {
                        return constraint.kind ==
                            zima::sketcher::ConstraintKind::Symmetric;
                    }) == 3 &&
                    std::none_of(
                        mirrored.constraints.begin(), mirrored.constraints.end(),
                        [&](const auto& constraint) {
                            return constraint.geometry_id == mirrored_first->id ||
                                constraint.geometry_id == mirrored_second->id ||
                                constraint.second_geometry_id == mirrored_first->id ||
                                constraint.second_geometry_id == mirrored_second->id;
                        }),
                "Sketch mirror copied source constraints instead of creating symmetry");
        const auto source_circle = mirrored.add_circle(10.0, 10.0, 4.0, true);
        const auto source_arc = mirrored.add_arc(
            3.0, 0.0, 5.0, 0.0, 3.0, 2.0);
        const auto source_ellipse = mirrored.add_ellipse(
            4.0, 0.0, 7.0, 0.0, 4.0, 2.0);
        const auto source_elliptical_arc = mirrored.add_elliptical_arc(
            6.0, -5.0, 9.0, -5.0, 6.0, -3.0,
            9.0, -5.0, 6.0, -3.0);
        const auto source_spline = mirrored.add_bspline(
            {{{2.0, 5.0}, {3.0, 6.0}, {4.0, 6.0}, {5.0, 5.0}}});
        const auto mirrored_curves = mirrored.mirror_geometry(
            {mirror_context.id,source_circle,source_arc,mirrored.constraints.front().id,
             source_ellipse,source_elliptical_arc,"unsupported-object",source_spline}, mirror_axis);
        require(mirrored.external_references==mirror_read_only,"Curve mirror modified an external reference");
        require(mirrored_curves.geometry_ids.size() == 5,
                "Sketch mirror did not return five new curve identities");
        const auto reflected_circle = std::find_if(
            mirrored.circles.begin(), mirrored.circles.end(), [&](const auto& value) {
                return value.id == mirrored_curves.geometry_ids[0];
            });
        const auto reflected_arc = std::find_if(
            mirrored.arcs.begin(), mirrored.arcs.end(), [&](const auto& value) {
                return value.id == mirrored_curves.geometry_ids[1];
            });
        const auto reflected_ellipse = std::find_if(
            mirrored.ellipses.begin(), mirrored.ellipses.end(), [&](const auto& value) {
                return value.id == mirrored_curves.geometry_ids[2];
            });
        const auto reflected_spline = std::find_if(
            mirrored.bsplines.begin(), mirrored.bsplines.end(), [&](const auto& value) {
                return value.id == mirrored_curves.geometry_ids[4];
            });
        const auto reflected_elliptical_arc = std::find_if(
            mirrored.elliptical_arcs.begin(), mirrored.elliptical_arcs.end(),
            [&](const auto& value) {
                return value.id == mirrored_curves.geometry_ids[3];
            });
        require(reflected_circle != mirrored.circles.end() &&
                    reflected_arc != mirrored.arcs.end() &&
                    reflected_ellipse != mirrored.ellipses.end() &&
                    reflected_elliptical_arc != mirrored.elliptical_arcs.end() &&
                    reflected_spline != mirrored.bsplines.end(),
                "Sketch mirror did not preserve the selected curve kinds");
        const auto* reflected_circle_center = mirrored.find_point(
            reflected_circle->center_point_id);
        const auto* reflected_arc_start = mirrored.find_point(
            reflected_arc->start_point_id);
        const auto* reflected_ellipse_center = mirrored.find_point(
            reflected_ellipse->center_point_id);
        const auto* reflected_elliptical_arc_start = mirrored.find_point(
            reflected_elliptical_arc->start_point_id);
        const auto* reflected_spline_first = mirrored.find_point(
            reflected_spline->control_point_ids.front());
        const auto source_ellipse_value = std::find_if(
            mirrored.ellipses.begin(), mirrored.ellipses.end(), [&](const auto& value) {
                return value.id == source_ellipse;
            });
        require(reflected_circle->construction &&
                    std::abs(reflected_circle_center->x + 10.0) < 1.0e-9 &&
                    std::abs(reflected_arc_start->x + 3.0) < 1.0e-9 &&
                    std::abs(reflected_arc_start->y - 2.0) < 1.0e-9 &&
                    std::abs(reflected_ellipse_center->x + 4.0) < 1.0e-9 &&
                    std::abs(reflected_elliptical_arc_start->x + 9.0) < 1.0e-9 &&
                    std::abs(reflected_elliptical_arc_start->y + 5.0) < 1.0e-9 &&
                    std::abs(reflected_spline_first->x + 2.0) < 1.0e-9 &&
                    source_ellipse_value != mirrored.ellipses.end() &&
                    reflected_ellipse->reversed != source_ellipse_value->reversed,
                "Sketch mirror changed curve type, orientation, or construction state");
        const auto source_circle_value = std::find_if(
            mirrored.circles.begin(), mirrored.circles.end(), [&](const auto& value) {
                return value.id == source_circle;
            });
        const auto source_circle_center_id = source_circle_value->center_point_id;
        const auto reflected_circle_center_id = reflected_circle->center_point_id;
        const auto axis_value = std::find_if(
            mirrored.segments.begin(), mirrored.segments.end(), [&](const auto& value) {
                return value.id == mirror_axis;
            });
        const auto axis_first_id = axis_value->first_point_id;
        const auto axis_second_id = axis_value->second_point_id;
        require(mirrored.move_point(source_circle_center_id, 6.0, 4.0) &&
                    std::abs(mirrored.find_point(reflected_circle_center_id)->x + 6.0) <
                        1.0e-8 &&
                    std::abs(mirrored.find_point(reflected_circle_center_id)->y - 4.0) <
                        1.0e-8,
                "Moving mirror source did not solve its persisted symmetry constraint");
        require(mirrored.move_point(axis_first_id, 2.0, -20.0) &&
                    mirrored.move_point(axis_second_id, 2.0, 20.0) &&
                    std::abs(mirrored.find_point(reflected_circle_center_id)->x + 2.0) <
                        1.0e-8 &&
                    std::abs(mirrored.find_point(reflected_circle_center_id)->y - 4.0) <
                        1.0e-8,
                "Moving mirror axis did not regenerate its driven geometry");
        const auto mirror_source_point = mirrored.add_point(11.0, 13.0);
        const auto mirrored_point = mirrored.mirror_geometry(
            {mirror_context.id,mirror_source_point,"unsupported-object"}, "sketch_axis:x");
        require(mirrored_point.geometry_ids.empty() &&
                    mirrored_point.point_ids.size() == 1 &&
                    std::abs(mirrored.find_point(mirrored_point.point_ids.front())->x -
                        11.0) < 1.0e-9 &&
                    std::abs(mirrored.find_point(mirrored_point.point_ids.front())->y +
                        13.0) < 1.0e-9 &&
                    mirrored.move_point(mirror_source_point, 12.0, 14.0) &&
                    std::abs(mirrored.find_point(mirrored_point.point_ids.front())->x -
                        12.0) < 1.0e-8 &&
                    std::abs(mirrored.find_point(mirrored_point.point_ids.front())->y +
                        14.0) < 1.0e-8,
                "Point mirror about a persisted Sketch axis is not associative");
        const auto loaded_mirror = zima::sketcher::Sketch::from_serialized(
            mirrored.serialized());
        require(loaded_mirror.constraints == mirrored.constraints &&
                    loaded_mirror.ellipses == mirrored.ellipses &&
                    loaded_mirror.elliptical_arcs == mirrored.elliptical_arcs &&
                    loaded_mirror.viewer_mesh().axes.size() == 2,
                "Mirror symmetry or reflected ellipse orientation did not round-trip");
        const auto mirror_before_context_only=mirrored.serialized();
        bool context_only_rejected=false;
        try{static_cast<void>(mirrored.mirror_geometry({mirror_context.id,"unsupported-object"},"sketch_axis:x"));}
        catch(const std::invalid_argument&){context_only_rejected=true;}
        require(context_only_rejected&&mirrored.serialized()==mirror_before_context_only,
            "Reference-only mirror changed the document");
        const auto mirror_before_invalid = mirrored;
        bool mirror_axis_source_rejected = false;
        try {
            static_cast<void>(mirrored.mirror_geometry({mirror_axis}, mirror_axis));
        } catch (const std::invalid_argument&) {
            mirror_axis_source_rejected = true;
        }
        require(mirror_axis_source_rejected &&
                    mirrored.points == mirror_before_invalid.points &&
                    mirrored.segments == mirror_before_invalid.segments,
                "Invalid Sketch mirror partially changed its source graph");
        auto removable_rectangle = rectangle;
        auto removable_dimension = removable_rectangle.create_segment_dimension(
            removable_rectangle.segments.front().id);
        removable_rectangle.apply_dimension(removable_dimension);
        const auto removed_segment_id = removable_rectangle.segments.front().id;
        removable_rectangle.remove_geometry(removed_segment_id);
        require(removable_rectangle.segments.size() == 3 &&
                    removable_rectangle.constraints.size() == 4 &&
                    removable_rectangle.dimensions.size() == 1 &&
                    removable_rectangle.dimensions.front().geometry_id.empty() &&
                    removable_rectangle.dimensions.front().first_point_id ==
                        removable_dimension.first_point_id &&
                    removable_rectangle.dimensions.front().second_point_id ==
                        removable_dimension.second_point_id &&
                    removable_rectangle.points.size() == 4,
                "Segment deletion lost shared corners or its point-owned dimension");
        auto circle_sketch = zima::sketcher::Sketch::create_default();
        const auto circle_id = circle_sketch.add_circle(5.0, 7.0, 10.0);
        auto radius_dimension =
            circle_sketch.create_circle_radius_dimension(circle_id);
        radius_dimension.lower_limit = 2.0;
        radius_dimension.upper_limit = 20.0;
        radius_dimension.value = 15.0;
        circle_sketch.apply_dimension(radius_dimension);
        require(circle_sketch.circles.size() == 1 &&
                    std::abs(circle_sketch.circles.front().radius - 15.0) < 1.0e-9 &&
                    circle_sketch.dimensions.front().geometry_id == circle_id,
                "Radius dimension did not drive its stable circle");
        auto reference_radius = circle_sketch.dimensions.front();
        reference_radius.driving = false;
        reference_radius.value = 3.0;
        circle_sketch.apply_dimension(reference_radius);
        require(!circle_sketch.dimensions.front().driving &&
                    std::abs(circle_sketch.dimensions.front().value - 15.0) < 1.0e-9 &&
                    std::abs(circle_sketch.circles.front().radius - 15.0) < 1.0e-9,
                "Converting a driving radius to a reference dimension changed geometry");
        circle_sketch.circles.front().radius = 12.0;
        require(circle_sketch.solve().status !=
                    zima::sketcher::SolveStatus::Conflicting &&
                    std::abs(circle_sketch.dimensions.front().value - 12.0) < 1.0e-9,
                "Reference radius did not refresh after its measured geometry changed");
        reference_radius = circle_sketch.dimensions.front();
        reference_radius.driving = true;
        reference_radius.value = 15.0;
        circle_sketch.apply_dimension(reference_radius);
        require(!circle_sketch.set_dimension_value(
                    circle_sketch.dimensions.front().id, -1.0),
                "Negative radius dimension was accepted by the data model");
        const auto circle_packet = circle_sketch.viewer_mesh();
        const auto circle_axis_crossings = circle_sketch.curve_line_intersections(
            circle_id, {0.0, 7.0}, {1.0, 0.0}, false);
        require(circle_packet.edges.size() == 1 &&
                    circle_packet.edges.front().points.size() == 97 &&
                    circle_packet.edges.front().reference.semantic_key ==
                        "circle:" + circle_id &&
                    std::count_if(circle_packet.points.begin(),
                        circle_packet.points.end(), [&](const auto& point) {
                            return point.reference.semantic_key.starts_with(
                                "sketch_curve_keypoint:circle:" + circle_id + ":");
                        }) == 4 &&
                    circle_packet.dimensions.size() == 1 &&
                    circle_packet.dimensions.front().label_prefix == "R" &&
                    circle_axis_crossings.size() == 2 &&
                    std::abs(circle_axis_crossings.front()[1] - 7.0) < 1.0e-9,
                "Circle or radius dimension did not produce stable viewer data");
        const auto loaded_circle = zima::sketcher::Sketch::from_serialized(
            circle_sketch.serialized());
        require(loaded_circle.circles == circle_sketch.circles &&
                    loaded_circle.dimensions == circle_sketch.dimensions,
                "Circle and radius dimension did not survive serialization");
        auto cardinal_lock = zima::sketcher::Sketch::create_default();
        const auto cardinal_circle = cardinal_lock.add_circle(0.0, 0.0, 10.0);
        const auto cardinal_point = cardinal_lock.add_point(10.0, 0.0);
        static_cast<void>(cardinal_lock.add_point_reference_constraint(
            cardinal_point,
            "sketch_keypoint:circle:" + cardinal_circle + ":0"));
        cardinal_lock.circles.front().radius = 14.0;
        require(cardinal_lock.solve().status !=
                    zima::sketcher::SolveStatus::Conflicting &&
                    std::abs(cardinal_lock.find_point(cardinal_point)->x - 14.0) <
                        1.0e-8 &&
                    std::abs(cardinal_lock.find_point(cardinal_point)->y) < 1.0e-8 &&
                    zima::sketcher::Sketch::from_serialized(
                        cardinal_lock.serialized()).constraints ==
                        cardinal_lock.constraints,
                "Persisted curve keypoint did not retain its circle quadrant");
        bool zero_circle_rejected = false;
        try {
            static_cast<void>(circle_sketch.add_circle(0.0, 0.0, 0.0));
        } catch (const std::invalid_argument&) {
            zero_circle_rejected = true;
        }
        require(zero_circle_rejected,
                "Zero-radius circle was accepted");
        auto diameter_sketch = zima::sketcher::Sketch::create_default();
        const auto diameter_circle_id = diameter_sketch.add_circle(0.0, 0.0, 10.0);
        auto diameter_dimension = diameter_sketch.create_circle_diameter_dimension(
            diameter_circle_id);
        diameter_dimension.lower_limit = 10.0;
        diameter_dimension.upper_limit = 40.0;
        diameter_dimension.value = 30.0;
        diameter_sketch.apply_dimension(diameter_dimension);
        require(std::abs(diameter_sketch.circles.front().radius - 15.0) < 1.0e-9 &&
                    diameter_sketch.dimensions.front().kind ==
                        zima::sketcher::DimensionKind::Diameter,
                "Diameter dimension did not drive half its value as circle radius");
        const auto diameter_packet = diameter_sketch.viewer_mesh();
        require(diameter_packet.dimensions.size() == 1 &&
                    diameter_packet.dimensions.front().kind ==
                        zima::kernel::ViewerDimensionKind::Diameter &&
                    diameter_packet.dimensions.front().label_prefix == "⌀" &&
                    std::abs(diameter_packet.dimensions.front().witness_first.x) <
                        1.0e-9 &&
                    std::abs(diameter_packet.dimensions.front().witness_first.y) <
                        1.0e-9 &&
                    std::abs(std::hypot(
                        diameter_packet.dimensions.front().witness_second.x,
                        diameter_packet.dimensions.front().witness_second.y) -
                        15.0) < 1.0e-9 &&
                    std::abs(diameter_packet.dimensions.front().value - 30.0) < 1.0e-9,
                "Diameter dimension did not produce stable viewer data");
        bool second_radial_driver_rejected = false;
        try {
            diameter_sketch.apply_dimension(
                diameter_sketch.create_circle_radius_dimension(diameter_circle_id));
        } catch (const std::invalid_argument&) {
            second_radial_driver_rejected = true;
        }
        require(second_radial_driver_rejected,
                "Circle accepted simultaneous driving radius and diameter dimensions");
        const auto diameter_center_id = diameter_sketch.circles.front().center_point_id;
        require(diameter_sketch.move_point(diameter_center_id, 7.0, -3.0) &&
                    std::abs(diameter_sketch.circles.front().radius - 15.0) < 1.0e-9,
                "Moving a Circle center changed its radius");
        // A manually attached native C point is both the radial and angular
        // manipulation handle.  Exercise repeated outward, inward and angular
        // drags with no dimension and with every applicable R/D role.
        for(int radial_role=0;radial_role<4;++radial_role)
        for(bool diameter:{false,true}) {
            if(radial_role==0&&diameter)continue;
            auto sliding_circle = zima::sketcher::Sketch::create_default();
            const auto sliding_circle_id = sliding_circle.add_circle(0.0, 0.0, 10.0);
            const auto sliding_center_id=sliding_circle.circles.front().center_point_id;
            sliding_circle.set_point_fixed(sliding_center_id,true);
            const auto sliding_point_id = sliding_circle.add_point(10.0, 0.0);
            const auto contact_id=sliding_circle.add_point_on_circle_constraint(
                sliding_point_id, sliding_circle_id,true);
            if(radial_role) {
                auto dimension=diameter
                    ?sliding_circle.create_circle_diameter_dimension(sliding_circle_id)
                    :sliding_circle.create_circle_radius_dimension(sliding_circle_id);
                dimension.driving=radial_role!=2;
                dimension.locked=radial_role==3;
                sliding_circle.apply_dimension(dimension);
            }
            for(const auto target:std::array{
                    std::array{30.,40.},std::array{-6.,8.},std::array{0.,-20.}}) {
                const double requested=std::hypot(target[0],target[1]);
                require(sliding_circle.move_point(
                            sliding_point_id,target[0],target[1]),
                    "Native Circle C point rejected a permitted repeated drag");
                const double expected=radial_role==3?10.:requested;
                const auto* moved=sliding_circle.find_point(sliding_point_id);
                require(std::abs(sliding_circle.circles.front().radius-expected)<1.e-7&&
                            std::abs(std::hypot(moved->x,moved->y)-expected)<1.e-7&&
                            std::abs(moved->x-target[0]*expected/requested)<1.e-7&&
                            std::abs(moved->y-target[1]*expected/requested)<1.e-7,
                    "Native Circle C point selected the wrong radial/angular drag branch");
                const auto solved=sliding_circle.solve();
                require(solved.status!=zima::sketcher::SolveStatus::Conflicting&&
                            solved.status!=zima::sketcher::SolveStatus::Invalid&&
                            solved.maximum_residual<1.e-7,
                    "Native Circle C point drag violated its geometric equations");
            }
            const auto reopened=zima::sketcher::Sketch::from_serialized(
                sliding_circle.serialized());
            require(reopened.circles.front().id==sliding_circle_id&&
                        std::ranges::any_of(reopened.constraints,[&](const auto& constraint) {
                            return constraint.id==contact_id&&
                                constraint.first_point_id==sliding_point_id&&
                                constraint.geometry_id==sliding_circle_id;
                        }),
                "Native Circle C point lost reference identity after reopening");
            auto fixed=reopened;fixed.set_point_fixed(sliding_point_id,true);
            const auto before=fixed.serialized();
            require(!fixed.move_point(sliding_point_id,50.,0.)&&
                        fixed.serialized()==before,
                "Fully constrained Circle C point escaped or changed the document");
        }
        const auto loaded_diameter = zima::sketcher::Sketch::from_serialized(
            diameter_sketch.serialized());
        require(loaded_diameter.circles == diameter_sketch.circles &&
                    loaded_diameter.dimensions == diameter_sketch.dimensions,
                "Diameter dimension did not survive serialization");
        auto removable_circle = zima::sketcher::Sketch::create_default();
        const auto removable_circle_id = removable_circle.add_circle(2.0, 3.0, 5.0);
        removable_circle.apply_dimension(
            removable_circle.create_circle_radius_dimension(removable_circle_id));
        removable_circle.remove_geometry(removable_circle_id);
        require(removable_circle.circles.empty() && removable_circle.dimensions.empty() &&
                    removable_circle.points.empty(),
                "Circle deletion retained its owned dimension or orphan centre");
        auto shared_centre = zima::sketcher::Sketch::create_default();
        const auto shared_circle_id = shared_centre.add_circle(0.0, 0.0, 4.0);
        static_cast<void>(shared_centre.add_arc(0.0, 0.0, 4.0, 0.0, 0.0, 4.0));
        shared_centre.remove_geometry(shared_circle_id);
        require(shared_centre.circles.empty() && shared_centre.arcs.size() == 1 &&
                    shared_centre.points.size() == 3,
                "Deleting Circle removed a centre still shared by an Arc");
        auto arc_sketch = zima::sketcher::Sketch::create_default();
        const auto arc_id = arc_sketch.add_arc(0.0, 0.0, 10.0, 0.0, 0.0, 10.0);
        require(arc_sketch.arcs.size() == 1 &&
                    arc_sketch.points.size() == 3 &&
                    !arc_sketch.arcs.front().start_point_id.empty() &&
                    !arc_sketch.arcs.front().end_point_id.empty() &&
                    std::abs(arc_sketch.arcs.front().radius - 10.0) < 1.0e-9 &&
                    std::abs(arc_sketch.arcs.front().start_angle) < 1.0e-9 &&
                    std::abs(arc_sketch.arcs.front().end_angle -
                        3.14159265358979323846 / 2.0) < 1.0e-9,
                "Three-point arc parameters are incorrect");
        auto joined_arc_sketch = arc_sketch;
        const auto shared_arc_endpoint = joined_arc_sketch.arcs.front().end_point_id;
        static_cast<void>(joined_arc_sketch.add_segment(0.0, 10.0, -5.0, 10.0));
        require(joined_arc_sketch.segments.back().first_point_id == shared_arc_endpoint,
                "Segment did not reuse the Arc's stable endpoint reference");
        const auto arc_packet = arc_sketch.viewer_mesh();
        require(arc_packet.edges.size() == 1 &&
                    arc_packet.edges.front().points.size() == 25 &&
                    arc_packet.edges.front().reference.semantic_key == "arc:" + arc_id &&
                    std::count_if(arc_packet.points.begin(),
                        arc_packet.points.end(), [&](const auto& point) {
                            return point.reference.semantic_key.starts_with(
                                "sketch_curve_keypoint:arc:" + arc_id + ":");
                        }) == 2,
                "Arc did not produce an adaptive stable viewer curve");
        auto clockwise_arc = zima::sketcher::Sketch::create_default();
        static_cast<void>(clockwise_arc.add_arc(
            0.0, 0.0, 10.0, 0.0, 0.0, 10.0, false, 1.0e-6, true));
        const auto clockwise_packet = clockwise_arc.viewer_mesh();
        require(clockwise_packet.edges.size() == 1 &&
                    clockwise_packet.edges.front().points.size() >
                        arc_packet.edges.front().points.size() &&
                    std::abs(clockwise_packet.edges.front().points.front().x) < 1.0e-7 &&
                    std::abs(clockwise_packet.edges.front().points.front().y - 10.0) < 1.0e-7,
                "Clockwise arc did not persist the complementary directed sweep");
        auto arc_radius = arc_sketch.create_arc_radius_dimension(arc_id);
        arc_radius.lower_limit = 5.0;
        arc_radius.upper_limit = 25.0;
        arc_radius.value = 18.0;
        arc_sketch.apply_dimension(arc_radius);
        require(std::abs(arc_sketch.arcs.front().radius - 18.0) < 1.0e-9 &&
                    arc_sketch.dimensions.front().geometry_id == arc_id,
                "Radius dimension did not drive its stable arc");
        const auto dimensioned_arc_packet = arc_sketch.viewer_mesh();
        require(dimensioned_arc_packet.dimensions.size() == 1 &&
                    dimensioned_arc_packet.dimensions.front().label_prefix == "R" &&
                    std::abs(dimensioned_arc_packet.dimensions.front().value - 18.0) < 1.0e-9,
                "Arc radius dimension did not produce stable viewer data");
        auto arc_diameter_sketch = zima::sketcher::Sketch::create_default();
        const auto arc_diameter_id = arc_diameter_sketch.add_arc(
            0.0, 0.0, 6.0, 0.0, 0.0, 6.0);
        auto arc_diameter = arc_diameter_sketch.create_arc_diameter_dimension(
            arc_diameter_id);
        arc_diameter.value = 20.0;
        arc_diameter_sketch.apply_dimension(arc_diameter);
        const auto arc_diameter_packet = arc_diameter_sketch.viewer_mesh();
        require(std::abs(arc_diameter_sketch.arcs.front().radius - 10.0) < 1.0e-9 &&
                    arc_diameter_packet.dimensions.size() == 1 &&
                    arc_diameter_packet.dimensions.front().label_prefix == "⌀" &&
                    std::abs(arc_diameter_packet.dimensions.front().value - 20.0) < 1.0e-9,
                "Diameter dimension did not drive or display its stable arc");
        auto moved_arc = zima::sketcher::Sketch::create_default();
        static_cast<void>(moved_arc.add_arc(
            0.0, 0.0, 10.0, 0.0, 0.0, 10.0));
        const auto moved_arc_center = moved_arc.arcs.front().center_point_id;
        const auto moved_arc_start = moved_arc.arcs.front().start_point_id;
        const auto moved_arc_end = moved_arc.arcs.front().end_point_id;
        require(moved_arc.move_point(moved_arc_center, 5.0, 3.0) &&
                    std::abs(moved_arc.find_point(moved_arc_start)->x - 15.0) < 1.0e-9 &&
                    std::abs(moved_arc.find_point(moved_arc_end)->y - 13.0) < 1.0e-9 &&
                    std::abs(moved_arc.arcs.front().radius - 10.0) < 1.0e-9,
                "Moving an Arc center changed its radius or failed to translate endpoints");
        require(moved_arc.move_point(moved_arc_end, 5.0, 23.0) &&
                    std::abs(moved_arc.arcs.front().radius - 20.0) < 1.0e-9 &&
                    std::abs(moved_arc.find_point(moved_arc_start)->x - 25.0) < 1.0e-9 &&
                    std::abs(moved_arc.find_point(moved_arc_end)->y - 23.0) < 1.0e-9,
                "Moving an Arc endpoint did not edit its radius and sweep");
        auto driven_arc = zima::sketcher::Sketch::create_default();
        const auto driven_arc_id = driven_arc.add_arc(
            0.0, 0.0, 10.0, 0.0, 0.0, 10.0);
        driven_arc.apply_dimension(
            driven_arc.create_arc_radius_dimension(driven_arc_id));
        const auto driven_arc_end = driven_arc.arcs.front().end_point_id;
        require(driven_arc.move_point(driven_arc_end, -20.0, 0.0) &&
                    std::abs(driven_arc.find_point(driven_arc_end)->x + 20.0) < 1.0e-9 &&
                    std::abs(driven_arc.arcs.front().radius - 20.0) < 1.0e-9 &&
                    std::abs(driven_arc.dimensions.front().value - 20.0) < 1.0e-9,
                "Dragging an unlocked dimensioned Arc endpoint did not edit its radius");
        auto locked_arc = zima::sketcher::Sketch::create_default();
        const auto locked_arc_id = locked_arc.add_arc(
            0.0, 0.0, 10.0, 0.0, 0.0, 10.0);
        auto locked_arc_radius = locked_arc.create_arc_radius_dimension(
            locked_arc_id);
        locked_arc_radius.locked = true;
        locked_arc.apply_dimension(locked_arc_radius);
        const auto locked_arc_end = locked_arc.arcs.front().end_point_id;
        require(locked_arc.move_point(locked_arc_end, -20.0, 0.0) &&
                    std::abs(locked_arc.find_point(locked_arc_end)->x + 10.0) <
                        1.0e-9 &&
                    std::abs(locked_arc.arcs.front().radius - 10.0) < 1.0e-9,
                "Dragging a locked Arc radius did not reduce to angular motion");
        moved_arc.set_point_fixed(moved_arc_start, true);
        require(moved_arc.move_point(moved_arc_end, -15.0, 3.0) &&
                    std::abs(moved_arc.find_point(moved_arc_start)->x - 25.0) < 1.0e-9 &&
                    std::abs(moved_arc.arcs.front().radius - 20.0) < 1.0e-9,
                "Arc sweep edit moved a fixed start point or changed radius");
        const auto arc_before_limit_error = arc_sketch;
        auto invalid_arc_radius = arc_sketch.dimensions.front();
        invalid_arc_radius.value = 30.0;
        bool arc_limit_rejected = false;
        try {
            arc_sketch.apply_dimension(invalid_arc_radius);
        } catch (const std::runtime_error&) {
            arc_limit_rejected = true;
        }
        require(arc_limit_rejected && arc_sketch.arcs == arc_before_limit_error.arcs &&
                    arc_sketch.dimensions == arc_before_limit_error.dimensions,
                "Out-of-range arc radius partially changed the Sketch");
        const auto loaded_arc = zima::sketcher::Sketch::from_serialized(
            arc_sketch.serialized());
        require(loaded_arc.arcs == arc_sketch.arcs &&
                    loaded_arc.dimensions == arc_sketch.dimensions,
                "Arc and radius dimension did not survive serialization");
        const auto arc_before_invalid = arc_sketch;
        bool invalid_arc_rejected = false;
        try {
            static_cast<void>(arc_sketch.add_arc(0.0, 0.0, 0.0, 0.0, 1.0, 0.0));
        } catch (const std::invalid_argument&) {
            invalid_arc_rejected = true;
        }
        require(invalid_arc_rejected && arc_sketch.arcs == arc_before_invalid.arcs &&
                    arc_sketch.points == arc_before_invalid.points,
                "Degenerate arc partially changed the Sketch");
        auto ellipse_sketch = zima::sketcher::Sketch::create_default();
        const auto ellipse_id = ellipse_sketch.add_ellipse(
            0.0, 0.0, 20.0, 0.0, 0.0, 8.0);
        const auto initial_ellipse_packet = ellipse_sketch.viewer_mesh();
        require(ellipse_sketch.ellipses.size() == 1 &&
                    ellipse_sketch.points.size() == 3 &&
                    initial_ellipse_packet.edges.front().reference.semantic_key ==
                        "ellipse:" + ellipse_id &&
                    std::count_if(initial_ellipse_packet.points.begin(),
                        initial_ellipse_packet.points.end(),
                        [&](const auto& point) {
                            return point.reference.semantic_key.starts_with(
                                "sketch_curve_keypoint:ellipse:" + ellipse_id + ":");
                        }) == 4,
                "Ellipse did not persist stable axis references or viewer identity");
        const auto ellipse_center = ellipse_sketch.ellipses.front().center_point_id;
        const auto ellipse_major = ellipse_sketch.ellipses.front().major_point_id;
        const auto ellipse_minor = ellipse_sketch.ellipses.front().minor_point_id;
        const auto ellipse_attached = ellipse_sketch.add_point(15.0, 6.0);
        static_cast<void>(ellipse_sketch.add_point_on_circle_constraint(
            ellipse_attached, ellipse_id));
        const auto* attached_before_translation =
            ellipse_sketch.find_point(ellipse_attached);
        require(std::abs(
                    attached_before_translation->x * attached_before_translation->x /
                        (20.0 * 20.0) +
                    attached_before_translation->y * attached_before_translation->y /
                        (8.0 * 8.0) - 1.0) < 1.0e-7,
                "Point-on-curve did not project onto an Ellipse");
        const auto ellipse_tangent = ellipse_sketch.curve_tangent_at_point(
            ellipse_id, 20.0, 0.0);
        require(ellipse_tangent && std::abs((*ellipse_tangent)[0]) < 1.0e-9 &&
                    std::abs(std::abs((*ellipse_tangent)[1]) - 1.0) < 1.0e-9,
                "Ellipse point did not expose its exact tangent direction");
        const auto attached_x = attached_before_translation->x;
        const auto attached_y = attached_before_translation->y;
        require(ellipse_sketch.move_point(ellipse_center, 5.0, 4.0) &&
                    std::abs(ellipse_sketch.ellipses.front().major_radius - 20.0) < 1.0e-9 &&
                    std::abs(ellipse_sketch.ellipses.front().minor_radius - 8.0) < 1.0e-9 &&
                    std::abs(ellipse_sketch.find_point(ellipse_major)->x - 25.0) < 1.0e-9 &&
                    std::abs(ellipse_sketch.find_point(ellipse_minor)->y - 12.0) < 1.0e-9 &&
                    std::abs(ellipse_sketch.find_point(ellipse_attached)->x -
                        (attached_x + 5.0)) < 1.0e-8 &&
                    std::abs(ellipse_sketch.find_point(ellipse_attached)->y -
                        (attached_y + 4.0)) < 1.0e-8,
                "Moving an Ellipse center changed its size or failed to translate axes");
        require(ellipse_sketch.move_point(ellipse_major, 5.0, 34.0) &&
                    std::abs(ellipse_sketch.ellipses.front().major_radius - 30.0) < 1.0e-9 &&
                    std::abs(ellipse_sketch.find_point(ellipse_minor)->x + 3.0) < 1.0e-9,
                "Moving the Ellipse major axis did not rotate its minor axis");
        const auto loaded_ellipse = zima::sketcher::Sketch::from_serialized(
            ellipse_sketch.serialized());
        require(loaded_ellipse.ellipses == ellipse_sketch.ellipses &&
                    loaded_ellipse.points == ellipse_sketch.points,
                "Ellipse did not survive current Sketch serialization");
        auto ellipse_major_dimension =
            ellipse_sketch.create_ellipse_radius_dimension(ellipse_id, true);
        ellipse_major_dimension.value = 25.0;
        ellipse_sketch.apply_dimension(ellipse_major_dimension);
        auto ellipse_minor_dimension =
            ellipse_sketch.create_ellipse_radius_dimension(ellipse_id, false);
        ellipse_minor_dimension.value = 6.0;
        ellipse_sketch.apply_dimension(ellipse_minor_dimension);
        auto ellipse_rotation_dimension =
            ellipse_sketch.create_ellipse_rotation_dimension(ellipse_id);
        ellipse_rotation_dimension.value = 30.0;
        ellipse_rotation_dimension.lower_limit = -45.0;
        ellipse_rotation_dimension.upper_limit = 45.0;
        ellipse_sketch.apply_dimension(ellipse_rotation_dimension);
        const auto dimensioned_ellipse_packet = ellipse_sketch.viewer_mesh();
        require(std::abs(ellipse_sketch.ellipses.front().major_radius - 25.0) < 1.0e-9 &&
                    std::abs(ellipse_sketch.ellipses.front().minor_radius - 6.0) < 1.0e-9 &&
                    std::abs(ellipse_sketch.ellipses.front().rotation -
                        3.14159265358979323846 / 6.0) < 1.0e-9 &&
                    dimensioned_ellipse_packet.dimensions.size() == 3 &&
                    dimensioned_ellipse_packet.dimensions[0].label_prefix == "a=" &&
                    dimensioned_ellipse_packet.dimensions[0].kind ==
                        zima::kernel::ViewerDimensionKind::Radius &&
                    dimensioned_ellipse_packet.dimensions[1].label_prefix == "b=" &&
                    dimensioned_ellipse_packet.dimensions[1].kind ==
                        zima::kernel::ViewerDimensionKind::Radius &&
                    dimensioned_ellipse_packet.dimensions[2].kind ==
                        zima::kernel::ViewerDimensionKind::Angular &&
                    dimensioned_ellipse_packet.dimensions[2].unit_suffix == " °",
                "Ellipse dimensions did not drive geometry or viewer data");
        const auto ellipse_before_rotation_limit = ellipse_sketch;
        auto invalid_ellipse_rotation = ellipse_rotation_dimension;
        invalid_ellipse_rotation.value = 60.0;
        bool ellipse_rotation_limit_rejected = false;
        try {
            ellipse_sketch.apply_dimension(invalid_ellipse_rotation);
        } catch (const std::runtime_error&) {
            ellipse_rotation_limit_rejected = true;
        }
        require(ellipse_rotation_limit_rejected &&
                    ellipse_sketch.ellipses == ellipse_before_rotation_limit.ellipses &&
                    ellipse_sketch.points == ellipse_before_rotation_limit.points,
                "Out-of-range Ellipse rotation partially changed geometry");
        const bool ellipse_rotation_set = ellipse_sketch.set_dimension_value(
            ellipse_rotation_dimension.id, -30.0);
        require(ellipse_rotation_set &&
                    std::abs(ellipse_sketch.ellipses.front().rotation +
                        3.14159265358979323846 / 6.0) < 1.0e-9,
                "Generic dimension API did not drive Ellipse rotation");
        const auto loaded_dimensioned_ellipse = zima::sketcher::Sketch::from_serialized(
            ellipse_sketch.serialized());
        require(loaded_dimensioned_ellipse.dimensions == ellipse_sketch.dimensions,
                "Ellipse semiaxis dimensions did not survive serialization");
        ellipse_sketch.remove_point(ellipse_attached);
        ellipse_sketch.remove_geometry(ellipse_id);
        require(ellipse_sketch.ellipses.empty() && ellipse_sketch.points.empty() &&
                    ellipse_sketch.dimensions.empty(),
                "Ellipse deletion retained dimensions or orphan axis points");
        auto elliptical_arc_sketch = zima::sketcher::Sketch::create_default();
        const double elliptical_start = 0.3;
        const double elliptical_end = 2.2;
        const auto elliptical_arc_id = elliptical_arc_sketch.add_elliptical_arc(
            0.0, 0.0, 8.0, 0.0, 0.0, 4.0,
            8.0 * std::cos(elliptical_start),
            4.0 * std::sin(elliptical_start),
            8.0 * std::cos(elliptical_end),
            4.0 * std::sin(elliptical_end));
        const auto elliptical_center =
            elliptical_arc_sketch.elliptical_arcs.front().center_point_id;
        const auto elliptical_major =
            elliptical_arc_sketch.elliptical_arcs.front().major_point_id;
        const auto elliptical_minor =
            elliptical_arc_sketch.elliptical_arcs.front().minor_point_id;
        const auto elliptical_start_point =
            elliptical_arc_sketch.elliptical_arcs.front().start_point_id;
        const auto initial_elliptical_arc_packet =
            elliptical_arc_sketch.viewer_mesh();
        require(std::count_if(
                    initial_elliptical_arc_packet.points.begin(),
                    initial_elliptical_arc_packet.points.end(),
                    [&](const auto& point) {
                        return point.reference.semantic_key.starts_with(
                            "sketch_curve_keypoint:elliptical_arc:" +
                            elliptical_arc_id + ":");
                    }) == 1,
                "Elliptical Arc did not expose in-domain cardinal keypoints");
        require(elliptical_arc_sketch.move_point(elliptical_center, 2.0, 3.0) &&
                    std::abs(elliptical_arc_sketch.find_point(
                        elliptical_major)->x - 10.0) < 1.0e-9,
                "Moving an elliptical Arc center did not translate its exact controls");
        require(elliptical_arc_sketch.move_point(elliptical_major, 2.0, 13.0) &&
                    std::abs(elliptical_arc_sketch.find_point(
                        elliptical_minor)->x + 2.0) < 1.0e-9,
                "Moving an elliptical Arc major axis did not rotate its exact controls");
        constexpr double moved_parameter = 0.6;
        require(elliptical_arc_sketch.move_point(
                    elliptical_start_point,
                    2.0 - 4.0 * std::sin(moved_parameter),
                    3.0 + 10.0 * std::cos(moved_parameter)) &&
                    std::abs(
                        elliptical_arc_sketch.elliptical_arcs.front().start_parameter -
                        moved_parameter) < 1.0e-8,
                "Moving an elliptical Arc endpoint did not update its exact parameter");
        require(elliptical_arc_sketch.viewer_mesh().edges.front().reference.semantic_key ==
                    "elliptical_arc:" + elliptical_arc_id,
                "Elliptical Arc did not preserve its viewer identity after editing");
        elliptical_arc_sketch.remove_geometry(elliptical_arc_id);
        require(elliptical_arc_sketch.elliptical_arcs.empty() &&
                    elliptical_arc_sketch.points.empty(),
                "Elliptical Arc deletion retained orphan control points");
        auto reversed_elliptical_arc = zima::sketcher::Sketch::create_default();
        const auto reversed_elliptical_arc_id =
            reversed_elliptical_arc.add_elliptical_arc(
                0.0, 0.0, 8.0, 0.0, 0.0, -4.0,
                8.0, 0.0, 0.0, -4.0, true);
        require(reversed_elliptical_arc.elliptical_arcs.size() == 1 &&
                    reversed_elliptical_arc.elliptical_arcs.front().reversed &&
                    std::abs(
                        reversed_elliptical_arc.elliptical_arcs.front().
                            start_parameter) < 1.0e-9 &&
                    std::abs(
                        reversed_elliptical_arc.elliptical_arcs.front().
                            end_parameter - 0.5 * std::numbers::pi) < 1.0e-9 &&
                    reversed_elliptical_arc.viewer_mesh().edges.front().
                        reference.semantic_key ==
                        "elliptical_arc:" + reversed_elliptical_arc_id,
                "Clockwise five-point Elliptical Arc lost its selected side");
        auto spline_sketch = zima::sketcher::Sketch::create_default();
        const auto spline_id = spline_sketch.add_bspline({
            {0.0, 0.0}, {10.0, 20.0}, {20.0, -10.0}, {30.0, 0.0}});
        const auto spline_packet = spline_sketch.viewer_mesh();
        require(spline_sketch.bsplines.size() == 1 &&
                    spline_packet.edges.size() == 1 &&
                    spline_packet.edges.front().points.size() == 129 &&
                    spline_packet.edges.front().reference.semantic_key ==
                        "bspline:" + spline_id &&
                    std::abs(spline_packet.edges.front().points.front().x) < 1.0e-9 &&
                    std::abs(spline_packet.edges.front().points.back().x - 30.0) < 1.0e-9,
                "Cubic B-spline did not preserve stable identity or clamped endpoints");
        const auto moved_spline_point =
            spline_sketch.bsplines.front().control_point_ids[1];
        require(spline_sketch.move_point(moved_spline_point, 10.0, 30.0) &&
                    spline_sketch.viewer_mesh().edges.front().points[64].y >
                        spline_packet.edges.front().points[64].y,
                "Dragging a B-spline control point did not update the viewer curve");
        const auto spline_attached = spline_sketch.add_point(15.0, 12.0);
        static_cast<void>(spline_sketch.add_point_on_circle_constraint(
            spline_attached, spline_id));
        const auto projected_spline_point = spline_sketch.project_point_to_curve(
            spline_id, spline_sketch.find_point(spline_attached)->x,
            spline_sketch.find_point(spline_attached)->y);
        require(projected_spline_point &&
                    std::hypot(
                        spline_sketch.find_point(spline_attached)->x -
                            (*projected_spline_point)[0],
                        spline_sketch.find_point(spline_attached)->y -
                            (*projected_spline_point)[1]) < 1.0e-8,
                "Point-on-curve did not bind a point to a B-spline");
        const auto spline_crossings = spline_sketch.curve_line_intersections(
            spline_id, {0.0, 0.0}, {30.0, 0.0}, true);
        require(!spline_crossings.empty(),
                "B-spline did not expose line-curve placement intersections");
        const auto loaded_spline = zima::sketcher::Sketch::from_serialized(
            spline_sketch.serialized());
        require(loaded_spline.bsplines == spline_sketch.bsplines &&
                    loaded_spline.points == spline_sketch.points,
                "B-spline did not survive current Sketch serialization");
        auto interpolating_spline = zima::sketcher::Sketch::create_default();
        const std::vector<std::array<double, 2>> interpolation_points{
            {0.0, 0.0}, {7.0, 11.0}, {15.0, -4.0}, {24.0, 13.0}, {31.0, 2.0}};
        const auto interpolating_id = interpolating_spline.add_bspline(
            interpolation_points, 3, false, false, 1.0e-6, true);
        const auto interpolation_packet = interpolating_spline.viewer_mesh();
        const auto& interpolation_edge = interpolation_packet.edges.front();
        const auto curve_contains = [&](const std::array<double, 2>& expected) {
            return std::ranges::any_of(interpolation_edge.points,
                [&](const auto& sampled) {
                    return std::hypot(sampled.x - expected[0],
                               sampled.y - expected[1]) < 1.0e-9;
                });
        };
        require(interpolating_spline.bsplines.size() == 1 &&
                    interpolating_spline.bsplines.front().interpolating &&
                    std::ranges::all_of(interpolation_points, curve_contains) &&
                    interpolation_edge.reference.semantic_key ==
                        "bspline:" + interpolating_id,
                "Interpolating spline did not pass through every persisted point");
        const auto moved_interpolation_point =
            interpolating_spline.bsplines.front().control_point_ids[2];
        require(interpolating_spline.move_point(
                    moved_interpolation_point, 15.0, 6.0),
                "Interpolating spline point could not be moved");
        const auto moved_interpolation_packet = interpolating_spline.viewer_mesh();
        require(std::ranges::any_of(moved_interpolation_packet.edges.front().points,
                    [](const auto& sampled) {
                        return std::hypot(sampled.x - 15.0, sampled.y - 6.0) < 1.0e-9;
                    }),
                "Moved interpolation point no longer lay on its spline");
        const auto loaded_interpolation = zima::sketcher::Sketch::from_serialized(
            interpolating_spline.serialized());
        require(loaded_interpolation.bsplines == interpolating_spline.bsplines &&
                    loaded_interpolation.points == interpolating_spline.points,
                "Interpolating spline did not survive current Sketch serialization");
        auto three_point_interpolation = zima::sketcher::Sketch::create_default();
        static_cast<void>(three_point_interpolation.add_bspline(
            {{0.0, 0.0}, {5.0, 8.0}, {12.0, 0.0}},
            2, false, false, 1.0e-6, true));
        require(three_point_interpolation.bsplines.size() == 1 &&
                    three_point_interpolation.arcs.empty() &&
                    three_point_interpolation.dimensions.empty(),
                "Three-point interpolation was incorrectly converted to a radius geometry");
        for (bool interpolating : {false,true}) {
            auto joined=zima::sketcher::Sketch::create_default();
            const auto first=joined.add_bspline({{0,0},{4,0},{6,2},{10,0}},
                3,false,false,1e-6,interpolating);
            const auto second=joined.add_bspline({{10,0},{12,5},{18,4},{20,0}},
                3,false,false,1e-6,interpolating);
            const auto contact=joined.bsplines[0].control_point_ids.back();
            require(contact==joined.bsplines[1].control_point_ids.front(),
                "Connected splines retained duplicate endpoint identities");
            const auto tangent=joined.add_tangent_constraint(first,second);
            const auto check=[&](const auto& sketch) {
                const auto* c=sketch.find_point(contact);
                const auto* a=sketch.find_point(sketch.bsplines[0].control_point_ids[2]);
                const auto* b=sketch.find_point(sketch.bsplines[1].control_point_ids[1]);
                const double ax=a->x-c->x,ay=a->y-c->y,bx=b->x-c->x,by=b->y-c->y;
                return std::abs(ax*by-ay*bx)<1e-7 && ax*bx+ay*by<0;
            };
            require(check(joined),"Spline pair tangent did not align endpoint derivatives");
            const auto arm=joined.bsplines[1].control_point_ids[1];
            require(joined.move_point(arm,joined.find_point(arm)->x,
                    joined.find_point(arm)->y+3),"Spline handle drag was rejected");
            const auto solved=joined.solve();
            require(solved.status!=zima::sketcher::SolveStatus::Conflicting && check(joined),
                "Spline tangent did not follow a moved handle");
            auto restored=zima::sketcher::Sketch::from_serialized(joined.serialized());
            require(check(restored) && restored.constraints.back().id==tangent,
                "Spline tangent did not survive persistence");
            auto loop=zima::sketcher::Sketch::create_default();
            const auto id=loop.add_bspline({{0,0},{10,0},{10,10},{-5,5},{0,0}},
                3,false,false,1e-6,interpolating);
            require(loop.points.size()==4 && loop.bsplines[0].control_point_ids.front()==
                    loop.bsplines[0].control_point_ids.back(),
                "Closed spline must reuse its first point");
            static_cast<void>(loop.add_tangent_constraint(id,id));
            const auto& ids=loop.bsplines.front().control_point_ids;
            const auto* a=loop.find_point(ids[1]);
            const auto* b=loop.find_point(ids[ids.size()-2]);
            require(std::abs(a->y)<1e-8 && std::abs(b->y)<1e-8 && a->x*b->x<0,
                "Self tangent did not smooth the shared spline endpoint");
            auto disconnected=zima::sketcher::Sketch::create_default();
            const auto d1=disconnected.add_bspline({{0,0},{1,1},{2,1},{3,0}},3);
            const auto d2=disconnected.add_bspline({{4,0},{5,1},{6,1},{7,0}},3);
            const auto before=disconnected.serialized();
            bool rejected=false;
            try {static_cast<void>(disconnected.add_tangent_constraint(d1,d2));}
            catch(const std::exception&){rejected=true;}
            require(rejected && disconnected.serialized()==before,
                "Spline tangent without C must reject without changing geometry");
        }
        auto periodic_spline = zima::sketcher::Sketch::create_default();
        const auto periodic_id = periodic_spline.add_bspline({
            {-20.0, 0.0}, {-15.0, 15.0}, {0.0, 22.0}, {15.0, 15.0},
            {20.0, 0.0}, {10.0, -18.0}, {-10.0, -18.0}}, 3, true);
        const auto periodic_packet = periodic_spline.viewer_mesh();
        require(periodic_spline.bsplines.front().closed &&
                    periodic_packet.edges.front().reference.semantic_key ==
                        "bspline:" + periodic_id &&
                    periodic_packet.edges.front().points.front().x ==
                        periodic_packet.edges.front().points.back().x &&
                    periodic_packet.edges.front().points.front().y ==
                        periodic_packet.edges.front().points.back().y &&
                    zima::sketcher::Sketch::from_serialized(
                        periodic_spline.serialized()).bsplines == periodic_spline.bsplines,
                "Closed periodic B-spline did not close or survive serialization");
        for (bool interpolating : {false,true}) {
            auto closed = periodic_spline;
            closed.bsplines.front().interpolating=interpolating;
            const auto mesh=closed.viewer_mesh();
            const auto& samples=mesh.edges.front().points;
            const auto& first=samples.front();
            const auto& last=samples.back();
            const auto& next=samples[1];
            const auto& before=samples[samples.size()-2];
            const double ax=next.x-first.x, ay=next.y-first.y;
            const double bx=last.x-before.x, by=last.y-before.y;
            require(std::hypot(first.x-last.x,first.y-last.y)<1e-9 &&
                    (ax*bx+ay*by)/(std::hypot(ax,ay)*std::hypot(bx,by))>0.99,
                "Periodic spline has a gap or discontinuous seam tangent");
        }
        spline_sketch.remove_point(spline_attached);
        spline_sketch.remove_geometry(spline_id);
        require(spline_sketch.bsplines.empty() && spline_sketch.points.empty(),
                "B-spline deletion retained orphan control points");

        auto trimmed_cross = zima::sketcher::Sketch::create_default();
        const auto trimmed_target = trimmed_cross.add_segment(-10.0, 4.0, 10.0, 4.0);
        static_cast<void>(trimmed_cross.add_segment(0.0, -10.0, 0.0, 10.0));
        const auto trimmed_target_points = std::array{
            trimmed_cross.segments.front().first_point_id,
            trimmed_cross.segments.front().second_point_id};
        const auto cross_topology = zima::sketcher::sketch_trim_topology(
            trimmed_cross, false);
        const auto target_piece_count = std::count_if(
            cross_topology.begin(), cross_topology.end(), [&](const auto& piece) {
                return piece.geometry_id == trimmed_target;
            });
        const auto right_piece = zima::sketcher::nearest_sketch_trim_piece(
            cross_topology, {7.0, 4.0}, 0.25);
        require(target_piece_count == 2 && right_piece &&
                    right_piece->geometry_id == trimmed_target,
                "Sketch trim topology did not split or pick a crossed segment");
        const auto cross_mapping = zima::sketcher::apply_sketch_trim(
            trimmed_cross, {*right_piece});
        const auto retained_target = std::find_if(
            trimmed_cross.segments.begin(), trimmed_cross.segments.end(),
            [&](const auto& segment) { return segment.id == trimmed_target; });
        require(cross_mapping.geometry_mapping.at(trimmed_target) ==
                    std::vector<std::string>{trimmed_target} &&
                    retained_target != trimmed_cross.segments.end() &&
                    retained_target->first_point_id == trimmed_target_points[0] &&
                    std::abs(trimmed_cross.find_point(
                        retained_target->second_point_id)->x) < 1.0e-6,
                "Segment trim lost stable identity, original endpoint, or exact survivor");

        auto axis_trim = zima::sketcher::Sketch::create_default();
        const auto axis_target = axis_trim.add_segment(-8.0, 3.0, 8.0, 3.0);
        const auto axis_topology = zima::sketcher::sketch_trim_topology(axis_trim, true);
        require(std::count_if(axis_topology.begin(), axis_topology.end(),
                    [&](const auto& piece) { return piece.geometry_id == axis_target; }) == 2,
                "Sketch base Y axis did not create a trim boundary");

        auto construction_trim = zima::sketcher::Sketch::create_default();
        const auto construction_target = construction_trim.add_segment(
            -8.0, 4.0, 8.0, 4.0);
        const auto construction_cutter = construction_trim.add_segment(
            0.0, -1.0, 0.0, 1.0, 1.0e-6, true);
        const auto construction_topology =
            zima::sketcher::sketch_trim_topology(construction_trim, false);
        require(std::count_if(construction_topology.begin(), construction_topology.end(),
                    [&](const auto& piece) {
                        return piece.geometry_id == construction_target;
                    }) == 2 &&
                std::none_of(construction_topology.begin(), construction_topology.end(),
                    [&](const auto& piece) {
                        return piece.geometry_id == construction_cutter;
                    }),
                "Construction line did not cut normal geometry or became trimmable");

        auto whole_trim = zima::sketcher::Sketch::create_default();
        const auto whole_id = whole_trim.add_segment(2.0, 2.0, 7.0, 2.0);
        const auto whole_topology = zima::sketcher::sketch_trim_topology(
            whole_trim, false);
        require(whole_topology.size() == 1 &&
                    whole_topology.front().geometry_id == whole_id,
                "Uncut Sketch geometry did not expose one complete trim piece");
        const auto whole_mapping = zima::sketcher::apply_sketch_trim(
            whole_trim, {whole_topology.front()});
        require(whole_trim.segments.empty() && whole_trim.points.empty() &&
                    whole_mapping.geometry_mapping.at(whole_id).empty(),
                "Trimming an uncut Sketch entity did not remove it completely");

        auto circle_trim = zima::sketcher::Sketch::create_default();
        const auto trim_circle_id = circle_trim.add_circle(0.0, 0.0, 10.0);
        static_cast<void>(circle_trim.add_segment(-15.0, 0.0, 15.0, 0.0));
        const auto trim_circle_center = circle_trim.circles.front().center_point_id;
        const auto circle_topology = zima::sketcher::sketch_trim_topology(
            circle_trim, false);
        const auto upper_circle_piece = zima::sketcher::nearest_sketch_trim_piece(
            circle_topology, {0.0, 10.0}, 0.5);
        require(upper_circle_piece && upper_circle_piece->geometry_id == trim_circle_id,
                "Circle trim topology did not expose the selected semicircle");
        static_cast<void>(zima::sketcher::apply_sketch_trim(
            circle_trim, {*upper_circle_piece}));
        const auto trimmed_circle_arc = std::find_if(
            circle_trim.arcs.begin(), circle_trim.arcs.end(), [&](const auto& arc) {
                return arc.id == trim_circle_id;
            });
        require(circle_trim.circles.empty() &&
                    trimmed_circle_arc != circle_trim.arcs.end() &&
                    trimmed_circle_arc->center_point_id == trim_circle_center &&
                    std::abs(trimmed_circle_arc->radius - 10.0) < 1.0e-7 &&
                    std::abs(trimmed_circle_arc->end_angle -
                        trimmed_circle_arc->start_angle -
                        3.14159265358979323846) < 1.0e-4,
                "Circle trim did not reconstruct one stable exact-radius Arc");

        auto attached_contact_trim = zima::sketcher::Sketch::create_default();
        const auto attached_circle =
            attached_contact_trim.add_circle(0.0, 0.0, 10.0);
        const auto right_contact =
            attached_contact_trim.add_point(10.0, 0.0);
        const auto left_contact =
            attached_contact_trim.add_point(-10.0, 0.0);
        static_cast<void>(attached_contact_trim.add_point_on_circle_constraint(
            right_contact, attached_circle));
        static_cast<void>(attached_contact_trim.add_point_on_circle_constraint(
            left_contact, attached_circle));
        const auto attached_topology = zima::sketcher::sketch_trim_topology(
            attached_contact_trim, false);
        const auto attached_upper = zima::sketcher::nearest_sketch_trim_piece(
            attached_topology, {0.0, 10.0}, 0.25);
        require(attached_upper &&
                    attached_upper->geometry_id == attached_circle &&
                    std::count_if(attached_topology.begin(),
                        attached_topology.end(), [&](const auto& piece) {
                            return piece.geometry_id == attached_circle;
                        }) == 2,
                "Persisted point-on-curve contacts did not split trim topology");
        static_cast<void>(zima::sketcher::apply_sketch_trim(
            attached_contact_trim, {*attached_upper}));
        require(attached_contact_trim.arcs.size() == 1 &&
                    ((attached_contact_trim.arcs.front().start_point_id ==
                          right_contact &&
                      attached_contact_trim.arcs.front().end_point_id ==
                          left_contact) ||
                     (attached_contact_trim.arcs.front().start_point_id ==
                          left_contact &&
                      attached_contact_trim.arcs.front().end_point_id ==
                          right_contact)) &&
                    attached_contact_trim.constraints.empty(),
                "Trim reconstruction lost persisted contact point identities");

        // Mirror persists point symmetry, not duplicate C rows.  The reflected
        // tangent endpoints nevertheless lie exactly on the reflected circle
        // and must therefore split its trim topology.  Exercise both segment
        // endpoint orders used by interactive creation and later edits.
        for(const bool reverse_endpoints:{false,true}) {
            auto mirrored_tangent_trim=zima::sketcher::Sketch::create_default();
            constexpr double center_x=30.;
            constexpr double center_y=-36.39238741766315;
            constexpr double radius=7.679739211000449;
            const auto source_circle=mirrored_tangent_trim.add_circle(center_x,center_y,radius);
            const auto source_hole=mirrored_tangent_trim.add_circle(
                center_x,center_y,3.5);
            {
                const auto source=std::ranges::find(
                    mirrored_tangent_trim.circles,source_circle,
                    &zima::sketcher::SketchCircle::id);
                const auto hole=std::ranges::find(
                    mirrored_tangent_trim.circles,source_hole,
                    &zima::sketcher::SketchCircle::id);
                // add_circle() already reuses an exact existing centre under
                // the native point strategy.  Merge only when a future input
                // path legitimately creates two separate coincident points.
                if(source->center_point_id!=hole->center_point_id)
                    static_cast<void>(mirrored_tangent_trim.merge_points(
                        source->center_point_id,hole->center_point_id));
            }
            const std::array left_outer{center_x-18.81904359069296,-6.7707900817850035};
            const std::array left_contact{center_x-7.2262673488485705,-38.992282521690015};
            const std::array right_outer{center_x+18.81904359069296,-6.7707900817850035};
            const std::array right_contact{center_x+7.2262673488485705,-38.992282521690015};
            const auto add_leg=[&](const auto& outer,const auto& contact) {
                return reverse_endpoints
                    ? mirrored_tangent_trim.add_segment(contact[0],contact[1],outer[0],outer[1])
                    : mirrored_tangent_trim.add_segment(outer[0],outer[1],contact[0],contact[1]);
            };
            const auto left=add_leg(left_outer,left_contact);
            const auto right=add_leg(right_outer,right_contact);
            const auto contact_id=[&](const std::string& segment_id,const auto& contact) {
                const auto segment=std::ranges::find(
                    mirrored_tangent_trim.segments,segment_id,&zima::sketcher::SketchSegment::id);
                const auto* first=mirrored_tangent_trim.find_point(segment->first_point_id);
                return std::hypot(first->x-contact[0],first->y-contact[1])<1.e-9
                    ? segment->first_point_id:segment->second_point_id;
            };
            const auto source_left_contact=contact_id(left,left_contact);
            const auto source_right_contact=contact_id(right,right_contact);
            static_cast<void>(mirrored_tangent_trim.add_point_on_circle_constraint(
                source_left_contact,source_circle));
            static_cast<void>(mirrored_tangent_trim.add_point_on_circle_constraint(
                source_right_contact,source_circle));
            const auto mirrored=mirrored_tangent_trim.mirror_geometry(
                {source_circle,source_hole,left,right},"sketch_axis:x");
            require(mirrored.geometry_ids.size()==4,
                "Tangent-circle mirror fixture lost geometry");
            const auto reflected_circle=mirrored.geometry_ids.front();
            const auto reflected_hole=mirrored.geometry_ids[1];
            const auto verify_topology=[&](const auto& sketch,const char* phase,
                    std::size_t expected_pieces) {
                const auto topology=zima::sketcher::sketch_trim_topology(sketch,false);
                const auto pieces=[&](const std::string& id) {
                    return std::ranges::count_if(topology,[&](const auto& piece) {
                        return piece.geometry_id==id;
                    });
                };
                const auto source_pieces=pieces(source_circle);
                const auto reflected_pieces=pieces(reflected_circle);
                if(source_pieces!=expected_pieces||
                        reflected_pieces!=expected_pieces)
                    throw std::runtime_error(std::string(phase)+
                        ": mirrored tangent endpoints are not trim boundaries (source="+
                        std::to_string(source_pieces)+", reflected="+
                        std::to_string(reflected_pieces)+")");
            };
            verify_topology(mirrored_tangent_trim,"created",2);
            {
                auto trimmed=mirrored_tangent_trim;
                static_cast<void>(trimmed.add_tangent_constraint(
                    source_circle,left,source_left_contact));
                static_cast<void>(trimmed.add_tangent_constraint(
                    source_circle,right,source_right_contact));
                const auto topology=zima::sketcher::sketch_trim_topology(trimmed,true);
                const auto piece=std::ranges::find_if(topology,[&](const auto& candidate) {
                    return candidate.geometry_id==source_circle;
                });
                require(piece!=topology.end(),
                    "Tangent source circle has no removable Trim piece");
                static_cast<void>(zima::sketcher::apply_sketch_trim(trimmed,{*piece}));
                trimmed.refresh_curve_dependencies();
                const auto arc=std::ranges::find(
                    trimmed.arcs,source_circle,&zima::sketcher::SketchArc::id);
                require(arc!=trimmed.arcs.end()&&
                    ((arc->start_point_id==source_left_contact&&
                      arc->end_point_id==source_right_contact)||
                     (arc->start_point_id==source_right_contact&&
                      arc->end_point_id==source_left_contact)),
                    "Trim replaced shared tangent Arc/Segment junctions with duplicate points");
                const auto tangent_count=std::ranges::count_if(
                    trimmed.constraints,[&](const auto& constraint) {
                        if(constraint.kind!=zima::sketcher::ConstraintKind::Tangent||
                                constraint.first_point_id.empty())return false;
                        const bool owns_arc=constraint.geometry_id==source_circle||
                            constraint.second_geometry_id==source_circle;
                        const bool owns_leg=constraint.geometry_id==left||
                            constraint.second_geometry_id==left||
                            constraint.geometry_id==right||
                            constraint.second_geometry_id==right;
                        return owns_arc&&owns_leg&&
                            (constraint.first_point_id==source_left_contact||
                             constraint.first_point_id==source_right_contact);
                    });
                require(tangent_count==2,
                    "Trim did not retain both T relations on shared Arc/Segment points");
                require(std::ranges::none_of(trimmed.constraints,[&](const auto& constraint) {
                    return constraint.kind==zima::sketcher::ConstraintKind::PointOnCircle&&
                        constraint.geometry_id==source_circle&&
                        (constraint.first_point_id==source_left_contact||
                         constraint.first_point_id==source_right_contact);
                }),"Trim retained redundant C on native shared tangent points");
                const auto solved=trimmed.solve();
                require(solved.status!=zima::sketcher::SolveStatus::Conflicting&&
                    solved.status!=zima::sketcher::SolveStatus::Invalid,
                    "Tangent Arc/Segment Trim junctions do not solve");
                const auto tangent_equation=[&](const std::string& leg_id,
                        const std::string& contact_id) {
                    const auto leg=std::ranges::find(
                        trimmed.segments,leg_id,&zima::sketcher::SketchSegment::id);
                    const auto* contact=trimmed.find_point(contact_id);
                    const auto* first=trimmed.find_point(leg->first_point_id);
                    const auto* second=trimmed.find_point(leg->second_point_id);
                    const auto* other=leg->first_point_id==contact_id?second:first;
                    const auto* center=trimmed.find_point(arc->center_point_id);
                    return (contact->x-center->x)*(other->x-contact->x)+
                        (contact->y-center->y)*(other->y-contact->y);
                };
                require(std::abs(tangent_equation(left,source_left_contact))<1.e-7&&
                        std::abs(tangent_equation(right,source_right_contact))<1.e-7,
                    "Trim retained T rows but not their independent tangent equations");
                auto without_tangent=trimmed;
                const auto removed_tangent=std::ranges::find_if(
                    without_tangent.constraints,[](const auto& constraint) {
                        return constraint.kind==zima::sketcher::ConstraintKind::Tangent;
                    });
                require(removed_tangent!=without_tangent.constraints.end(),
                    "Trimmed shared junction has no removable T relation");
                const auto removed_tangent_id=removed_tangent->id;
                without_tangent.remove_constraint(removed_tangent_id);
                require(without_tangent.find_point(source_left_contact)&&
                        without_tangent.find_point(source_right_contact)&&
                        ((without_tangent.arcs.front().start_point_id==source_left_contact&&
                          without_tangent.arcs.front().end_point_id==source_right_contact)||
                         (without_tangent.arcs.front().start_point_id==source_right_contact&&
                          without_tangent.arcs.front().end_point_id==source_left_contact)),
                    "Removing T after Trim deleted or disconnected the shared native points");
            }
            {
                auto trimmed=mirrored_tangent_trim;
                const auto topology=zima::sketcher::sketch_trim_topology(trimmed,false);
                const auto piece=std::ranges::find_if(topology,[&](const auto& candidate) {
                    return candidate.geometry_id==reflected_circle;
                });
                require(piece!=topology.end(),
                    "Reflected tangent circle has no removable Trim piece");
                const auto reflected_contact=[&](const std::string& segment_id) {
                    const auto segment=std::ranges::find(
                        trimmed.segments,segment_id,&zima::sketcher::SketchSegment::id);
                    const auto circle=std::ranges::find(
                        trimmed.circles,reflected_circle,&zima::sketcher::SketchCircle::id);
                    const auto* center=trimmed.find_point(circle->center_point_id);
                    const auto radial_error=[&](const std::string& point_id) {
                        const auto* point=trimmed.find_point(point_id);
                        return std::abs(std::hypot(point->x-center->x,
                            point->y-center->y)-circle->radius);
                    };
                    return radial_error(segment->first_point_id)<
                        radial_error(segment->second_point_id)
                        ? segment->first_point_id:segment->second_point_id;
                };
                const std::array expected_contacts{
                    reflected_contact(mirrored.geometry_ids[2]),
                    reflected_contact(mirrored.geometry_ids[3])};
                static_cast<void>(zima::sketcher::apply_sketch_trim(trimmed,{*piece}));
                trimmed.refresh_curve_dependencies();
                const auto arc=std::ranges::find(
                    trimmed.arcs,reflected_circle,&zima::sketcher::SketchArc::id);
                require(arc!=trimmed.arcs.end()&&
                    ((arc->start_point_id==expected_contacts[0]&&
                      arc->end_point_id==expected_contacts[1])||
                     (arc->start_point_id==expected_contacts[1]&&
                      arc->end_point_id==expected_contacts[0])),
                    "Trim replaced shared Arc/Segment junctions with duplicate points");
                const auto solved=trimmed.solve();
                require(solved.status!=zima::sketcher::SolveStatus::Conflicting&&
                    solved.status!=zima::sketcher::SolveStatus::Invalid,
                    "Shared Arc/Segment Trim junctions do not solve");
                const auto reopened=zima::sketcher::Sketch::from_serialized(
                    trimmed.serialized());
                const auto reopened_arc=std::ranges::find(
                    reopened.arcs,reflected_circle,&zima::sketcher::SketchArc::id);
                require(reopened_arc!=reopened.arcs.end()&&
                    ((reopened_arc->start_point_id==expected_contacts[0]&&
                      reopened_arc->end_point_id==expected_contacts[1])||
                     (reopened_arc->start_point_id==expected_contacts[1]&&
                      reopened_arc->end_point_id==expected_contacts[0])),
                    "Shared Arc/Segment Trim junction identities did not reopen");
                const auto source_hole_circle=std::ranges::find(
                    trimmed.circles,source_hole,
                    &zima::sketcher::SketchCircle::id);
                const auto reflected_hole_circle=std::ranges::find(
                    trimmed.circles,reflected_hole,
                    &zima::sketcher::SketchCircle::id);
                require(source_hole_circle!=trimmed.circles.end()&&
                        reflected_hole_circle!=trimmed.circles.end(),
                    "Mirror-Trim fixture lost its symmetric holes");
                for(const bool reverse_selection:{false,true})
                    for(const bool locked:{false,true}) {
                        auto dimensioned=trimmed;
                        const auto first=reverse_selection
                            ? reflected_hole_circle->center_point_id
                            : source_hole_circle->center_point_id;
                        const auto second=reverse_selection
                            ? source_hole_circle->center_point_id
                            : reflected_hole_circle->center_point_id;
                        const auto before_dof=
                            dimensioned.solve().remaining_degrees_of_freedom;
                        auto span=dimensioned.create_point_dimension(
                            first,second,
                            zima::sketcher::DimensionKind::DistanceY);
                        span.locked=locked;
                        dimensioned.apply_dimension(span);
                        require(dimensioned.solve().remaining_degrees_of_freedom+1==
                                before_dof,
                            "Symmetric-hole span was falsely redundant");
                        for(const double increase:{8.,-5.,3.}) {
                            const double requested=std::abs(span.value)+increase;
                            require(dimensioned.set_dimension_value(
                                        span.id,requested),
                                "Symmetric-hole span edit was rejected");
                            const auto* first_point=dimensioned.find_point(first);
                            const auto* second_point=dimensioned.find_point(second);
                            require(first_point&&second_point&&
                                    std::abs(std::abs(second_point->y-
                                        first_point->y)-requested)<1.e-7,
                                "Symmetric-hole span edit did not move the holes");
                        }
                        auto reopened_dimensioned=
                            zima::sketcher::Sketch::from_serialized(
                                dimensioned.serialized());
                        require(reopened_dimensioned.dimensions.size()==1&&
                                reopened_dimensioned.dimensions.front().id==span.id&&
                                reopened_dimensioned.dimensions.front().locked==locked&&
                                reopened_dimensioned.solve().maximum_residual<1.e-7,
                            "Symmetric-hole span did not reopen and solve");
                        const auto unchanged=dimensioned.serialized();
                        bool duplicate_rejected=false;
                        try {
                            auto duplicate=dimensioned.create_point_dimension(
                                second,first,
                                zima::sketcher::DimensionKind::DistanceY);
                            dimensioned.apply_dimension(duplicate);
                        } catch(const std::exception&) {
                            duplicate_rejected=true;
                        }
                        require(duplicate_rejected&&
                                dimensioned.serialized()==unchanged,
                            "Duplicate symmetric-hole span changed the Sketch");
                    }
                // This is the user sequence from 02.prtz: Mirror the complete
                // circular/tangent graph, Trim its surrounding circle, then
                // add the first driving radius to either mirrored hole.  The
                // EqualRadius relation owns equality, not the actual size.
                for(const auto& driven_hole:{source_hole,reflected_hole})
                    for(const bool diameter:{false,true}) {
                        auto dimensioned=trimmed;
                        auto hole_size=diameter
                            ? dimensioned.create_circle_diameter_dimension(driven_hole)
                            : dimensioned.create_circle_radius_dimension(driven_hole);
                        dimensioned.apply_dimension(hole_size);
                        for(const double radius_value:{4.0,2.75,3.5}) {
                            require(dimensioned.set_dimension_value(hole_size.id,
                                        diameter?2*radius_value:radius_value),
                                diameter
                                    ? "Mirror-Trim hole diameter edit was rejected"
                                    : "Mirror-Trim hole radius edit was rejected");
                            const auto source_value=std::ranges::find(
                                dimensioned.circles,source_hole,
                                &zima::sketcher::SketchCircle::id);
                            const auto reflected_value=std::ranges::find(
                                dimensioned.circles,reflected_hole,
                                &zima::sketcher::SketchCircle::id);
                            require(source_value!=dimensioned.circles.end()&&
                                    reflected_value!=dimensioned.circles.end()&&
                                    std::abs(source_value->radius-radius_value)<1.e-7&&
                                    std::abs(reflected_value->radius-radius_value)<1.e-7,
                                "Mirror-Trim hole size did not propagate across the axis");
                        }
                        const auto reopened_dimensioned=
                            zima::sketcher::Sketch::from_serialized(
                                dimensioned.serialized());
                        require(reopened_dimensioned.dimensions.size()==1&&
                                reopened_dimensioned.dimensions.front().id==
                                    hole_size.id&&
                                reopened_dimensioned.dimensions.front().kind==
                                    (diameter
                                        ? zima::sketcher::DimensionKind::Diameter
                                        : zima::sketcher::DimensionKind::Radius),
                            "Mirror-Trim hole size dimension did not reopen");
                    }
            }
            auto radial=mirrored_tangent_trim.create_circle_radius_dimension(
                source_circle);
            mirrored_tangent_trim.apply_dimension(radial);
            require(mirrored_tangent_trim.set_dimension_value(
                        radial.id,radius+0.5),
                "Mirrored tangent-circle topology rejected a radius edit");
            // Enlarging the circle exposes the second crossing on both legs;
            // the reflected topology must follow the same four boundaries.
            verify_topology(mirrored_tangent_trim,"radius edit",4);
            require(mirrored_tangent_trim.set_dimension_value(radial.id,radius),
                "Mirrored tangent-circle topology rejected a successive radius edit");
            verify_topology(mirrored_tangent_trim,"radius restore",2);
            const auto left_segment=std::ranges::find(
                mirrored_tangent_trim.segments,left,
                &zima::sketcher::SketchSegment::id);
            const auto left_outer_id=left_segment->first_point_id==source_left_contact
                ? left_segment->second_point_id:left_segment->first_point_id;
            const auto left_outer_point=*mirrored_tangent_trim.find_point(left_outer_id);
            require(mirrored_tangent_trim.move_point(left_outer_id,
                        left_outer_point.x-1,left_outer_point.y+0.5),
                "Mirrored tangent-circle topology rejected a free endpoint drag");
            verify_topology(mirrored_tangent_trim,"endpoint drag",2);
            const auto reopened=zima::sketcher::Sketch::from_serialized(
                mirrored_tangent_trim.serialized());
            verify_topology(reopened,"reopened",2);
        }

        auto tangent_line_trim = zima::sketcher::Sketch::create_default();
        const auto tangent_line_circle =
            tangent_line_trim.add_circle(0.0, 0.0, 10.0);
        const auto trim_tangent_line_id =
            tangent_line_trim.add_segment(-15.0, 10.0, 15.0, 10.0);
        const auto trim_tangent_contact_id =
            tangent_line_trim.add_point(0.0, 10.0);
        static_cast<void>(tangent_line_trim.add_tangent_constraint(
            tangent_line_circle, trim_tangent_line_id,
            trim_tangent_contact_id));
        static_cast<void>(tangent_line_trim.add_point_on_circle_constraint(
            trim_tangent_contact_id, tangent_line_circle));
        const auto tangent_line_topology =
            zima::sketcher::sketch_trim_topology(tangent_line_trim, false);
        const auto tangent_line_left_piece =
            zima::sketcher::nearest_sketch_trim_piece(
                tangent_line_topology, {-8.0, 10.0}, 0.25);
        require(tangent_line_left_piece &&
                    tangent_line_left_piece->geometry_id == trim_tangent_line_id,
                "Tangent C+T contact did not split the line trim topology");
        static_cast<void>(zima::sketcher::apply_sketch_trim(
            tangent_line_trim, {*tangent_line_left_piece}));
        const auto trimmed_tangent_line = std::ranges::find_if(
            tangent_line_trim.segments,
            [&](const auto& value) {
                return value.id == trim_tangent_line_id;
            });
        require(trimmed_tangent_line != tangent_line_trim.segments.end() &&
                    (trimmed_tangent_line->first_point_id ==
                         trim_tangent_contact_id ||
                     trimmed_tangent_line->second_point_id ==
                         trim_tangent_contact_id) &&
                    std::count_if(tangent_line_trim.points.begin(),
                        tangent_line_trim.points.end(), [&](const auto& point) {
                            return std::hypot(point.x, point.y - 10.0) < 1.0e-8;
                        }) == 1 &&
                    std::count_if(tangent_line_trim.constraints.begin(),
                        tangent_line_trim.constraints.end(), [](const auto& value) {
                            return value.kind ==
                                zima::sketcher::ConstraintKind::PointOnCircle;
                        }) == 1 &&
                    std::none_of(tangent_line_trim.constraints.begin(),
                        tangent_line_trim.constraints.end(), [](const auto& value) {
                            return value.kind ==
                                zima::sketcher::ConstraintKind::PointOnLine;
                        }) &&
                    std::count_if(tangent_line_trim.constraints.begin(),
                        tangent_line_trim.constraints.end(), [](const auto& value) {
                            return value.kind ==
                                zima::sketcher::ConstraintKind::Tangent;
                        }) == 1,
                "Trimming a tangent line did not retain one shared endpoint on the circle");

        // Splitting both owners must retain a native endpoint T and the
        // center's K/origin anchor, with their persisted constraint IDs.
        for (const bool explicit_contact : {true, false}) {
            auto split = zima::sketcher::Sketch::create_default();
            const auto arc = split.add_arc(0,0,10,0,-10,0);
            const auto center = split.arcs.front().center_point_id;
            const auto contact = split.arcs.front().end_point_id;
            const auto line = split.add_segment(-10,-10,-10,0);
            const auto anchor = split.add_point_reference_constraint(center,"sketch_origin");
            const auto tangent = split.add_tangent_constraint(arc,line,contact);
            if (!explicit_contact) {
                auto t=std::ranges::find(split.constraints,tangent,&zima::sketcher::SketchConstraint::id);
                t->first_point_id.clear();
            }
            static_cast<void>(split.add_segment(-5,0,-5,15));
            static_cast<void>(split.add_segment(5,0,5,15));
            static_cast<void>(split.add_segment(-12,-6,-8,-6));
            static_cast<void>(split.add_segment(-12,-4,-8,-4));
            const auto topology=zima::sketcher::sketch_trim_topology(split,false);
            const auto arc_piece=zima::sketcher::nearest_sketch_trim_piece(topology,{0,10},.1);
            const auto line_piece=zima::sketcher::nearest_sketch_trim_piece(topology,{-10,-5},.1);
            require(arc_piece && line_piece && arc_piece->geometry_id==arc && line_piece->geometry_id==line,
                "Native tangent split fixture has no middle trim pieces");
            const auto original=split;
            const auto mapping=zima::sketcher::apply_sketch_trim(split,{*arc_piece,*line_piece});
            const auto t=std::ranges::find(split.constraints,tangent,&zima::sketcher::SketchConstraint::id);
            require(mapping.geometry_mapping.at(arc).size()==2 && mapping.geometry_mapping.at(line).size()==2 &&
                t!=split.constraints.end() &&
                t->geometry_id==mapping.geometry_mapping.at(arc).back() &&
                t->second_geometry_id==mapping.geometry_mapping.at(line).back() &&
                std::ranges::find(split.constraints,anchor,&zima::sketcher::SketchConstraint::id)!=split.constraints.end() &&
                split.find_point(contact) && split.find_point(center),
                "Trim lost native tangent, stable point anchor or remapping of both split owners");
            split.validate();
            const auto solved=split.solve();
            require(solved.status!=zima::sketcher::SolveStatus::Invalid && solved.status!=zima::sketcher::SolveStatus::Conflicting,
                "Preserved native tangent constraints cannot be solved after trim");
            require(zima::sketcher::Sketch::from_serialized(split.serialized()).constraints==split.constraints,
                "Trim relations did not survive save/reload");
            auto remove_contact=original;
            const auto end_piece=zima::sketcher::nearest_sketch_trim_piece(topology,{-8,6},.1);
            require(end_piece && end_piece->geometry_id==arc,"Missing contact-removal trim fixture");
            static_cast<void>(zima::sketcher::apply_sketch_trim(remove_contact,{*end_piece}));
            require(std::ranges::find(remove_contact.constraints,tangent,&zima::sketcher::SketchConstraint::id)==remove_contact.constraints.end(),
                "Trim retained tangent after its actual arc contact disappeared");
        }

        {
            // Ordinary Segment snapping at K uses PointReference, unlike
            // the explicit Common tangent command's PointOnCircle contacts.
            auto bridge = zima::sketcher::Sketch::create_default();
            const auto left = bridge.add_circle(15, 20, 5);
            const auto right = bridge.add_circle(45, 20, 5);
            const auto left_hole = bridge.add_circle(15, 20, 2);
            const auto right_hole = bridge.add_circle(45, 20, 2);
            static_cast<void>(bridge.add_equal_radius_constraint(left, right));
            static_cast<void>(bridge.add_equal_radius_constraint(left_hole, right_hole));
            for (const int quarter : {1, 3}) {
                const double y = quarter == 1 ? 25 : 15;
                static_cast<void>(bridge.add_segment(15, y, 45, y));
                const auto segment = bridge.segments.back();
                static_cast<void>(bridge.add_point_reference_constraint(
                    segment.first_point_id,
                    "sketch_keypoint:circle:" + left + ":" + std::to_string(quarter)));
                static_cast<void>(bridge.add_point_reference_constraint(
                    segment.second_point_id,
                    "sketch_keypoint:circle:" + right + ":" + std::to_string(quarter)));
            }
            for (const auto position : {std::array{20.0, 20.0}, std::array{40.0, 20.0}}) {
                const auto pieces = zima::sketcher::sketch_trim_topology(bridge, true);
                const auto piece = zima::sketcher::nearest_sketch_trim_piece(pieces, position, 0.1);
                require(piece.has_value(), "K bridge does not offer the circle remainder");
                static_cast<void>(zima::sketcher::apply_sketch_trim(bridge, {*piece}));
            }
            require(bridge.arcs.size() == 2 && bridge.circles.size() == 2,
                "K bridge trim did not leave two arcs");
            std::set<std::string> endpoints;
            for (const auto& segment : bridge.segments) {
                endpoints.insert(segment.first_point_id);
                endpoints.insert(segment.second_point_id);
            }
            for (const auto& arc : bridge.arcs)
                require(endpoints.contains(arc.start_point_id) && endpoints.contains(arc.end_point_id),
                    "K bridge lost shared endpoint identity after trim");
            const auto result = bridge.solve();
            require(result.status != zima::sketcher::SolveStatus::Invalid &&
                    result.status != zima::sketcher::SolveStatus::Conflicting,
                "K bridge retains broken circle references after trim");
            for (const auto& endpoint : endpoints) for (const bool reverse : {false, true}) {
                auto loaded = zima::sketcher::Sketch::from_serialized(bridge.serialized());
                const auto* point = loaded.find_point(endpoint);
                const double x = point->x - 2, y = point->y + 2;
                require(loaded.move_point(endpoint, x, y),
                    ("K bridge cannot move its connected endpoint after trim and reload at " +
                        std::to_string(x) + "," + std::to_string(y)).c_str());
                const auto segment = std::ranges::find_if(loaded.segments, [&](const auto& value) {
                    return value.first_point_id == endpoint || value.second_point_id == endpoint;
                });
                const auto arc = std::ranges::find_if(loaded.arcs, [&](const auto& value) {
                    return value.start_point_id == endpoint || value.end_point_id == endpoint;
                });
                const auto segment_id = segment->id, arc_id = arc->id;
                static_cast<void>(loaded.add_tangent_constraint(
                    reverse ? segment_id : arc_id, reverse ? arc_id : segment_id));
                const auto tangent_contact = *loaded.find_point(endpoint);
                require(loaded.move_point(endpoint, tangent_contact.x + 0.5, tangent_contact.y + 0.5),
                    "Tangent at the trimmed endpoint blocked the next drag");
                const auto solved = loaded.solve();
                require(solved.status != zima::sketcher::SolveStatus::Invalid &&
                        solved.status != zima::sketcher::SolveStatus::Conflicting &&
                        solved.maximum_residual < 1.0e-7,
                    "Trimmed K bridge cannot make the moved arc and segment tangent");
                require(std::abs(loaded.arcs[0].radius - loaded.arcs[1].radius) < 1.0e-7 &&
                        std::abs(loaded.circles[0].radius - 2) < 1.0e-7 &&
                        std::abs(loaded.circles[1].radius - 2) < 1.0e-7,
                    "Trim/drag lost equal radii or changed unrelated hole radii");
            }
        }
        for (const bool reverse : {false, true}) {
            auto sketch = zima::sketcher::Sketch::create_default();
            const auto circle = sketch.add_circle(0, 0, 5);
            const auto segment = sketch.add_segment(5, 0, 9, 2);
            static_cast<void>(sketch.add_point_reference_constraint(
                sketch.segments.front().first_point_id, "sketch_keypoint:circle:" + circle + ":0"));
            static_cast<void>(sketch.add_tangent_constraint(
                reverse ? segment : circle, reverse ? circle : segment));
            const auto* a = sketch.find_point(sketch.segments.front().first_point_id);
            const auto* b = sketch.find_point(sketch.segments.front().second_point_id);
            require(std::abs(a->x - b->x) < 1.0e-7 && std::abs(a->x - 5) < 1.0e-7,
                "Tangent at a circle K endpoint did not rotate the line about its contact");
        }

        {
            auto slot = zima::sketcher::Sketch::create_default();
            const auto left = slot.add_arc(0, 0, 0, 5, 0, -5);
            const auto right = slot.add_arc(30, 0, 30, -5, 30, 5);
            const auto top = slot.add_segment(0, 5, 30, 5);
            const auto bottom = slot.add_segment(0, -5, 30, -5);
            static_cast<void>(slot.add_point_reference_constraint(slot.arcs[0].center_point_id, "sketch_origin"));
            static_cast<void>(slot.add_point_on_line_constraint(slot.arcs[1].center_point_id, "sketch_axis:x"));
            static_cast<void>(slot.add_equal_radius_constraint(left, right));
            for (const auto& arc : {left, right}) for (const auto& line : {top, bottom})
                static_cast<void>(slot.add_tangent_constraint(arc, line));
            for (const auto& arc : {left, right}) {
                auto dimensioned = slot;
                auto radius = dimensioned.create_arc_radius_dimension(arc);
                dimensioned.apply_dimension(radius);
                require(dimensioned.set_dimension_value(radius.id, 7),
                    arc == left ? "Equal-radius slot cannot edit its left radius dimension"
                                : "Equal-radius slot cannot edit its right radius dimension");
                require(std::abs(dimensioned.arcs[0].radius - 7) < 1e-7 &&
                        std::abs(dimensioned.arcs[1].radius - 7) < 1e-7,
                    "Slot radius dimension did not resize both equal arcs");
            }
            for (const double radial_delta : {-2.0, 0.0, 2.0})
            for (const auto& segment : slot.segments) for (const auto& point_id : {segment.first_point_id, segment.second_point_id}) {
                auto moved = slot;
                const auto* point = moved.find_point(point_id);
                const double x = point->x + 0.25, y = point->y + radial_delta * (point->y > 0 ? 1 : -1);
                require(moved.move_point(point_id, x, y),
                    "Four-tangent equal-radius slot cannot drag its rim with normal mouse offset");
                require(std::abs(moved.arcs[0].radius - (5 + radial_delta)) < 1e-7 &&
                        std::abs(moved.arcs[1].radius - (5 + radial_delta)) < 1e-7,
                    "Four-tangent slot drag did not resize both arcs");
                const auto* contact = moved.find_point(point_id);
                require(std::abs(contact->y - y) < 1e-7 &&
                        std::abs(contact->x - (x < 1 ? 0 : x)) < 1e-7,
                    "Slot drag did not follow the permitted contact motion");
                require(moved.solve().maximum_residual < 1e-7,
                    "Slot drag violated a persisted constraint");
                moved.validate();
            }
        }

        auto tangent_bridge_trim = zima::sketcher::Sketch::create_default();
        const auto left_bridge_circle =
            tangent_bridge_trim.add_circle(-15.0, 0.0, 5.0);
        const auto right_bridge_circle =
            tangent_bridge_trim.add_circle(15.0, 0.0, 5.0);
        const auto left_bridge_center =
            tangent_bridge_trim.circles[0].center_point_id;
        const auto upper_bridge =
            tangent_bridge_trim.add_segment(-15.0, 5.0, 15.0, 5.0);
        const auto lower_bridge =
            tangent_bridge_trim.add_segment(-15.0, -5.0, 15.0, -5.0);
        const auto upper_left_contact =
            tangent_bridge_trim.segments[0].first_point_id;
        const auto upper_right_contact =
            tangent_bridge_trim.segments[0].second_point_id;
        const auto lower_left_contact =
            tangent_bridge_trim.segments[1].first_point_id;
        const auto lower_right_contact =
            tangent_bridge_trim.segments[1].second_point_id;
        static_cast<void>(tangent_bridge_trim.add_point_on_circle_constraint(
            upper_left_contact, left_bridge_circle));
        static_cast<void>(tangent_bridge_trim.add_point_on_circle_constraint(
            upper_right_contact, right_bridge_circle));
        static_cast<void>(tangent_bridge_trim.add_tangent_constraint(
            left_bridge_circle, upper_bridge));
        static_cast<void>(tangent_bridge_trim.add_tangent_constraint(
            right_bridge_circle, upper_bridge));
        static_cast<void>(tangent_bridge_trim.add_point_on_circle_constraint(
            lower_left_contact, left_bridge_circle));
        static_cast<void>(tangent_bridge_trim.add_point_on_circle_constraint(
            lower_right_contact, right_bridge_circle));
        static_cast<void>(tangent_bridge_trim.add_tangent_constraint(
            left_bridge_circle, lower_bridge));
        static_cast<void>(tangent_bridge_trim.add_tangent_constraint(
            right_bridge_circle, lower_bridge));
        const auto bridge_topology = zima::sketcher::sketch_trim_topology(
            tangent_bridge_trim, false);
        const auto left_outer_bridge_piece =
            zima::sketcher::nearest_sketch_trim_piece(
                bridge_topology, {-20.0, 0.0}, 0.5);
        const auto right_outer_bridge_piece =
            zima::sketcher::nearest_sketch_trim_piece(
                bridge_topology, {20.0, 0.0}, 0.5);
        require(left_outer_bridge_piece && right_outer_bridge_piece &&
                    left_outer_bridge_piece->geometry_id == left_bridge_circle &&
                    right_outer_bridge_piece->geometry_id == right_bridge_circle,
                "Two-circle tangent bridge did not expose both Trim pieces");
        static_cast<void>(zima::sketcher::apply_sketch_trim(
            tangent_bridge_trim,
            {*left_outer_bridge_piece, *right_outer_bridge_piece}));
        const std::array bridge_contact_ids{
            upper_left_contact, upper_right_contact,
            lower_left_contact, lower_right_contact};
        require(tangent_bridge_trim.arcs.size() == 2 &&
                    std::count_if(tangent_bridge_trim.constraints.begin(),
                        tangent_bridge_trim.constraints.end(), [](const auto& value) {
                            return value.kind ==
                                zima::sketcher::ConstraintKind::PointOnCircle;
                        }) == 0 &&
                    std::count_if(tangent_bridge_trim.constraints.begin(),
                        tangent_bridge_trim.constraints.end(), [](const auto& value) {
                            return value.kind ==
                                zima::sketcher::ConstraintKind::Tangent;
                        }) == 4 &&
                    tangent_bridge_trim.points.size() == 6 &&
                    std::ranges::all_of(tangent_bridge_trim.arcs,
                        [&](const auto& arc) {
                            return std::ranges::find(
                                    bridge_contact_ids, arc.start_point_id) !=
                                    bridge_contact_ids.end() &&
                                std::ranges::find(
                                    bridge_contact_ids, arc.end_point_id) !=
                                    bridge_contact_ids.end();
                        }),
                "Two-circle Trim did not preserve four single shared C+T topology points");
        tangent_bridge_trim.validate();
        const auto unrelated_drag_point = tangent_bridge_trim.add_point(42.0, 17.0);
        require(tangent_bridge_trim.move_point(
                    unrelated_drag_point, 44.0, 19.0),
                "Fresh Trim blocked a point in an unrelated Sketch branch");
        require(tangent_bridge_trim.move_point(
                    left_bridge_center, -16.0, 1.0),
                "Freshly trimmed C+T bridge made the whole Sketch immovable");
        // Reproduce the interactive command exactly: unequal circles and two
        // segments created by Common tangent, followed by trimming both outer
        // circle pieces into one closed C+T loop.
        auto commanded_bridge_trim = zima::sketcher::Sketch::create_default();
        const auto commanded_left =
            commanded_bridge_trim.add_circle(-15.0, 0.0, 7.0);
        const auto commanded_right =
            commanded_bridge_trim.add_circle(15.0, 0.0, 5.0);
        const auto commanded_left_center =
            commanded_bridge_trim.circles[0].center_point_id;
        const auto commanded_right_center =
            commanded_bridge_trim.circles[1].center_point_id;
        const auto commanded_center_distance =
            commanded_bridge_trim.create_point_dimension(
                commanded_left_center, commanded_right_center,
                zima::sketcher::DimensionKind::DistanceX);
        commanded_bridge_trim.apply_dimension(commanded_center_distance);
        static_cast<void>(commanded_bridge_trim.add_common_tangent_segment(
            commanded_left, {-15.0, 7.0}, commanded_right, {15.0, 5.0}));
        static_cast<void>(commanded_bridge_trim.add_common_tangent_segment(
            commanded_left, {-15.0, -7.0}, commanded_right, {15.0, -5.0}));
        const auto commanded_topology =
            zima::sketcher::sketch_trim_topology(commanded_bridge_trim, false);
        const auto commanded_left_outer =
            zima::sketcher::nearest_sketch_trim_piece(
                commanded_topology, {-22.0, 0.0}, 1.0);
        const auto commanded_right_outer =
            zima::sketcher::nearest_sketch_trim_piece(
                commanded_topology, {20.0, 0.0}, 1.0);
        require(commanded_left_outer && commanded_right_outer,
            "Command-created tangent bridge did not expose outer Trim pieces");
        static_cast<void>(zima::sketcher::apply_sketch_trim(
            commanded_bridge_trim,
            {*commanded_left_outer, *commanded_right_outer}));
        const auto commanded_left_radius =
            commanded_bridge_trim.create_arc_radius_dimension(commanded_left);
        const auto commanded_right_radius =
            commanded_bridge_trim.create_arc_radius_dimension(commanded_right);
        commanded_bridge_trim.apply_dimension(commanded_left_radius);
        commanded_bridge_trim.apply_dimension(commanded_right_radius);
        const auto commanded_free = commanded_bridge_trim.add_point(40.0, 20.0);
        require(commanded_bridge_trim.move_point(commanded_free, 42.0, 21.0),
            "Command-created trimmed C+T loop blocked an unrelated point");
        require(commanded_bridge_trim.set_dimension_value(
                    commanded_left_radius.id, 8.0),
            "Trimmed left Arc radius dimension was not editable");
        require(commanded_bridge_trim.set_dimension_value(
                    commanded_right_radius.id, 6.0),
            "Trimmed right Arc radius dimension was not editable");
        require(commanded_bridge_trim.set_dimension_value(
                    commanded_center_distance.id, 34.0),
            "Trimmed tangent-loop center distance dimension was not editable");

        auto split_trim = zima::sketcher::Sketch::create_default();
        const auto split_target = split_trim.add_segment(-10.0, 2.0, 10.0, 2.0);
        static_cast<void>(split_trim.add_segment(
            -3.0, -1.0, -3.0, 1.0, 1.0e-6, true));
        static_cast<void>(split_trim.add_segment(
            3.0, -1.0, 3.0, 1.0, 1.0e-6, true));
        static_cast<void>(split_trim.add_segment_constraint(
            split_target, zima::sketcher::ConstraintKind::Horizontal));
        const auto split_topology = zima::sketcher::sketch_trim_topology(
            split_trim, false);
        const auto middle_piece = zima::sketcher::nearest_sketch_trim_piece(
            split_topology, {0.0, 2.0}, 0.2);
        require(middle_piece && middle_piece->geometry_id == split_target,
                "Two trim boundaries did not expose the middle segment piece");
        const auto split_mapping = zima::sketcher::apply_sketch_trim(
            split_trim, {*middle_piece});
        const auto& split_survivors = split_mapping.geometry_mapping.at(split_target);
        require(split_survivors.size() == 2 &&
                    split_survivors.front() == split_target &&
                    split_survivors[0] != split_survivors[1] &&
                    std::count_if(split_trim.constraints.begin(),
                        split_trim.constraints.end(), [](const auto& constraint) {
                            return constraint.kind ==
                                zima::sketcher::ConstraintKind::Horizontal;
                        }) == 2,
                "Split trim lost unique stable IDs or reusable H/V constraints");

        auto path_trim = zima::sketcher::Sketch::create_default();
        static_cast<void>(path_trim.add_segment(-8.0, -3.0, 8.0, -3.0));
        static_cast<void>(path_trim.add_segment(-8.0, 3.0, 8.0, 3.0));
        const auto path_topology = zima::sketcher::sketch_trim_topology(
            path_trim, false);
        const auto crossed = zima::sketcher::sketch_trim_pieces_crossed_by_path(
            path_topology, {{{0.0, -5.0}, {0.0, 5.0}}}, 0.1);
        require(crossed.size() == 2 &&
                    crossed[0].geometry_id != crossed[1].geometry_id,
                "Sketch trim drag path did not select every crossed piece once");

        auto spline_trim = zima::sketcher::Sketch::create_default();
        const auto trim_spline_id = spline_trim.add_bspline({
            {-12.0, 0.0}, {-4.0, 0.0}, {4.0, 0.0}, {12.0, 0.0}});
        static_cast<void>(spline_trim.add_segment(
            0.0, -2.0, 0.0, 2.0, 1.0e-6, true));
        const auto spline_trim_topology = zima::sketcher::sketch_trim_topology(
            spline_trim, false);
        const auto spline_piece = zima::sketcher::nearest_sketch_trim_piece(
            spline_trim_topology, {7.0, 0.0}, 0.25);
        require(spline_piece && spline_piece->geometry_id == trim_spline_id,
                "B-spline did not participate in persisted trim topology");
        static_cast<void>(zima::sketcher::apply_sketch_trim(
            spline_trim, {*spline_piece}));
        require(spline_trim.bsplines.size() == 1 &&
                    spline_trim.bsplines.front().id == trim_spline_id &&
                    !spline_trim.bsplines.front().closed,
                "B-spline trim did not reconstruct a valid open survivor");
        spline_trim.validate();

        auto ellipse_cutter = zima::sketcher::Sketch::create_default();
        const auto trim_ellipse_id = ellipse_cutter.add_ellipse(
            0.0, 0.0, 8.0, 0.0, 0.0, 4.0);
        const auto ellipse_cut_target = ellipse_cutter.add_segment(
            -12.0, 0.0, 12.0, 0.0);
        const auto ellipse_cut_topology = zima::sketcher::sketch_trim_topology(
            ellipse_cutter, false);
        const auto upper_ellipse_piece =
            zima::sketcher::nearest_sketch_trim_piece(
                ellipse_cut_topology, {0.0, 4.0}, 0.25);
        require(upper_ellipse_piece &&
                    upper_ellipse_piece->geometry_id == trim_ellipse_id &&
                std::count_if(ellipse_cut_topology.begin(), ellipse_cut_topology.end(),
                    [&](const auto& piece) {
                        return piece.geometry_id == trim_ellipse_id;
                    }) == 2 &&
                std::count_if(ellipse_cut_topology.begin(), ellipse_cut_topology.end(),
                    [&](const auto& piece) {
                        return piece.geometry_id == ellipse_cut_target;
                    }) == 3,
                "Ellipse did not expose exact trimmable pieces at its crossings");
        static_cast<void>(zima::sketcher::apply_sketch_trim(
            ellipse_cutter, {*upper_ellipse_piece}));
        require(ellipse_cutter.ellipses.empty() &&
                    ellipse_cutter.elliptical_arcs.size() == 1 &&
                    ellipse_cutter.elliptical_arcs.front().id == trim_ellipse_id &&
                    std::abs(ellipse_cutter.elliptical_arcs.front().major_radius - 8.0) <
                        1.0e-9 &&
                    std::abs(ellipse_cutter.elliptical_arcs.front().minor_radius - 4.0) <
                        1.0e-9 &&
                    ellipse_cutter.viewer_mesh().edges.back().reference.semantic_key ==
                        "elliptical_arc:" + trim_ellipse_id,
                "Ellipse trim did not preserve exact parameters and stable identity");
        const auto loaded_trimmed_ellipse = zima::sketcher::Sketch::from_serialized(
            ellipse_cutter.serialized());
        require(loaded_trimmed_ellipse.elliptical_arcs ==
                    ellipse_cutter.elliptical_arcs,
                "Trimmed elliptical arc did not survive Sketch serialization");
        static_cast<void>(ellipse_cutter.add_segment(
            0.0, -6.0, 0.0, 6.0, 1.0e-6, true));
        const auto retrim_topology = zima::sketcher::sketch_trim_topology(
            ellipse_cutter, false);
        const auto right_elliptical_piece =
            zima::sketcher::nearest_sketch_trim_piece(
                retrim_topology, {5.5, -2.8}, 0.5);
        require(right_elliptical_piece &&
                    right_elliptical_piece->geometry_id == trim_ellipse_id,
                "Persisted elliptical arc was not offered for a later trim");
        static_cast<void>(zima::sketcher::apply_sketch_trim(
            ellipse_cutter, {*right_elliptical_piece}));
        require(ellipse_cutter.elliptical_arcs.size() == 1 &&
                    ellipse_cutter.elliptical_arcs.front().id == trim_ellipse_id,
                "Repeated elliptical-arc trim lost stable geometry identity");
        ellipse_cutter.validate();

        auto oblique_ellipse_trim = zima::sketcher::Sketch::create_default();
        const auto oblique_ellipse_id = oblique_ellipse_trim.add_ellipse(
            0.0, 0.0, 8.0, 0.0, 0.0, 4.0);
        constexpr double first_parameter = 0.37;
        constexpr double second_parameter = 2.41;
        const std::array<double, 2> first_ellipse_point{
            8.0 * std::cos(first_parameter), 4.0 * std::sin(first_parameter)};
        const std::array<double, 2> second_ellipse_point{
            8.0 * std::cos(second_parameter), 4.0 * std::sin(second_parameter)};
        const auto oblique_chord = oblique_ellipse_trim.add_segment(
            first_ellipse_point[0], first_ellipse_point[1],
            second_ellipse_point[0], second_ellipse_point[1]);
        const auto oblique_topology = zima::sketcher::sketch_trim_topology(
            oblique_ellipse_trim, false);
        const auto removed_oblique_piece =
            zima::sketcher::nearest_sketch_trim_piece(
                oblique_topology, {-7.5, -1.0}, 2.0);
        require(removed_oblique_piece &&
                    removed_oblique_piece->geometry_id == oblique_ellipse_id,
                "Oblique analytical Ellipse crossing was not refined for Trim");
        static_cast<void>(zima::sketcher::apply_sketch_trim(
            oblique_ellipse_trim, {*removed_oblique_piece}));
        const auto chord_value = std::find_if(
            oblique_ellipse_trim.segments.begin(),
            oblique_ellipse_trim.segments.end(),
            [&](const auto& value) { return value.id == oblique_chord; });
        const auto& oblique_arc = oblique_ellipse_trim.elliptical_arcs.front();
        const std::set<std::string> chord_points{
            chord_value->first_point_id, chord_value->second_point_id};
        const std::set<std::string> arc_points{
            oblique_arc.start_point_id, oblique_arc.end_point_id};
        require(chord_points == arc_points,
                "Refined Ellipse trim did not preserve shared exact chord endpoints");

        auto stale_trim = zima::sketcher::Sketch::create_default();
        static_cast<void>(stale_trim.add_segment(-5.0, 2.0, 5.0, 2.0));
        auto stale_piece = zima::sketcher::sketch_trim_topology(
            stale_trim, false).front();
        stale_piece.start += 0.1;
        const auto stale_before = stale_trim.serialized();
        bool stale_rejected = false;
        try {
            static_cast<void>(zima::sketcher::apply_sketch_trim(
                stale_trim, {stale_piece}));
        } catch (const std::invalid_argument&) {
            stale_rejected = true;
        }
        require(stale_rejected && stale_trim.serialized() == stale_before,
                "Invalid or stale trim piece partially changed the Sketch");

        // Keep the complete create/edit/commit/reload path covered without
        // reconstructing the model through OCCT while loading.
        auto document = zima::document::PartDocument::create_default();
        auto committed_sketch = zima::sketcher::Sketch::create_default();
        committed_sketch.name = "Slice profile";
        committed_sketch.plane = zima::sketcher::SketchPlane::XZ;
        const auto bottom = committed_sketch.add_segment(
            0.0, 0.0, 20.0, 0.0);
        const auto right = committed_sketch.add_segment(
            20.0, 0.0, 20.0, 10.0);
        const auto top = committed_sketch.add_segment(
            20.0, 10.0, 0.0, 10.0);
        const auto left = committed_sketch.add_segment(
            0.0, 10.0, 0.0, 0.0);
        const auto construction = committed_sketch.add_segment(
            0.0, 5.0, 20.0, 5.0, 1.0e-6, true);
        committed_sketch.set_segment_centerline(construction, true);
        const auto circle = committed_sketch.add_circle(
            10.0, 5.0, 2.0, true);
        const auto arc = committed_sketch.add_arc(
            10.0, 5.0, 12.0, 5.0, 10.0, 7.0, true);
        require(committed_sketch.segments.size() == 5 &&
                    committed_sketch.circles.size() == 1 &&
                    committed_sketch.arcs.size() == 1 &&
                    committed_sketch.segments.back().id == construction &&
                    committed_sketch.circles.front().id == circle &&
                    committed_sketch.arcs.front().id == arc &&
                    committed_sketch.segments.front().id == bottom &&
                    committed_sketch.segments[1].id == right &&
                    committed_sketch.segments[2].id == top &&
                    committed_sketch.segments[3].id == left &&
                    committed_sketch.segments.back().construction &&
                    committed_sketch.segments.back().centerline &&
                    committed_sketch.circles.front().construction &&
                    committed_sketch.arcs.front().construction,
                "Sketch slice geometry did not preserve stable IDs and construction state");
        static_cast<void>(committed_sketch.add_segment_constraint(
            bottom, zima::sketcher::ConstraintKind::Horizontal));
        auto profile_dimension = committed_sketch.create_segment_dimension(bottom);
        profile_dimension.driving = false;
        committed_sketch.apply_dimension(profile_dimension);
        auto external = zima::sketcher::Sketch::create_external_reference(
            zima::sketcher::ExternalReferenceKind::Edge);
        external.source_document_id = "source-part";
        external.source_owner_id = "source-feature";
        external.source_semantic_key = "edge:stable-profile";
        external.cached_points = {{0.0, 0.0}, {20.0, 0.0}};
        const auto external_id = external.id;
        committed_sketch.add_external_reference(external);
        committed_sketch.validate();
        const auto centerline_round_trip = zima::sketcher::Sketch::from_serialized(
            committed_sketch.serialized());
        require(centerline_round_trip.segments.back().centerline,
                "Sketch centerline lost its construction role on round-trip");

        const auto before_cancel = committed_sketch.serialized();
        auto cancelled_edit = committed_sketch;
        static_cast<void>(cancelled_edit.add_point(100.0, 100.0));
        require(committed_sketch.serialized() == before_cancel &&
                    cancelled_edit.serialized() != before_cancel,
                "Sketch Cancel path changed persisted input");
        const auto sketch_id = committed_sketch.id;
        document.sketches.push_back(committed_sketch);
        document.insert_history_entry(
            zima::document::PartHistoryKind::Sketch, sketch_id);
        auto extrusion = zima::document::PartDocument::create_extrusion_container(
            sketch_id);
        extrusion.extrusion.height = 12.0;
        document.history.push_back(extrusion);
        document.insert_history_entry(
            zima::document::PartHistoryKind::Feature, extrusion.id);
        const auto feature_ops = document.kernel_operations();
        require(std::any_of(feature_ops.begin(), feature_ops.end(),
                    [&](const auto& operation) {
                        return operation.owner_id == extrusion.id;
                    }),
                "Extrusion did not consume the committed Sketch profile");

        const auto document_path =
            std::filesystem::path{"zima-cad-cpp-sketch-slice-contract.prt"};
        document.save(document_path);
        const auto reloaded_document =
            zima::document::PartDocument::load(document_path);
        std::filesystem::remove(document_path);
        require(reloaded_document.sketches.size() == 1 &&
                    reloaded_document.sketches.front().id == sketch_id &&
                    reloaded_document.sketches.front().external_references.front().id ==
                        external_id &&
                    reloaded_document.history.size() == 1 &&
                    reloaded_document.history.front().extrusion.sketch_id == sketch_id,
                "Committed Sketch and Extrusion did not round-trip without OCCT");

        {
            auto symmetric_sketch = zima::sketcher::Sketch::create_default();
            const auto axis_id = symmetric_sketch.add_segment(
                0.0, 0.0, 20.0, 0.0, 1.0e-6, true);
            const auto first_line_id = symmetric_sketch.add_segment(
                0.0, 5.0, 10.0, 5.0);
            // Single-line symmetric distance: axis parallel to first line,
            // value is doubled as if a mirrored line existed.
            auto single_distance = symmetric_sketch.create_line_symmetric_dimension(
                axis_id, first_line_id, std::string{},
                DimensionKind::DistanceLineSymmetric);
            symmetric_sketch.apply_dimension(single_distance);
            require(std::abs(symmetric_sketch.dimensions.front().value - 10.0) <
                        1.0e-7,
                    "Single-line symmetric distance was not doubled");
            require(symmetric_sketch.set_dimension_value(single_distance.id, 16.0),
                    "Symmetric distance value could not be updated");
            const auto* driven_first = symmetric_sketch.find_point(
                symmetric_sketch.segments[1].first_point_id);
            require(std::abs(std::abs(driven_first->y) - 8.0) < 1.0e-6,
                    "Driving a single-line symmetric distance did not move the "
                    "line to half the requested value from the axis");
            const auto edited_distance_mesh = symmetric_sketch.viewer_mesh();
            require(edited_distance_mesh.dimensions.size() == 1 &&
                        std::abs(edited_distance_mesh.dimensions.front().value-16.0) <
                            1.0e-7 &&
                        std::abs(edited_distance_mesh.dimensions.front().line_first.y+
                            edited_distance_mesh.dimensions.front().line_second.y) <
                            1.0e-7,
                    "A-B-A linear dimension was not drawn across both sides "
                    "of its symmetry axis");
            const auto distance_endpoint =
                symmetric_sketch.segments[1].second_point_id;
            const auto* distance_before =
                symmetric_sketch.find_point(distance_endpoint);
            require(symmetric_sketch.move_point(distance_endpoint,
                        distance_before->x, distance_before->y+2.0),
                    "A-B-A linear dimension prevented dragging its unlocked line");
            require(!symmetric_sketch.set_dimension_value(single_distance.id, -4.0),
                    "Negative symmetric distance was incorrectly accepted");

            auto single_angle_sketch = zima::sketcher::Sketch::create_default();
            const auto single_angle_axis = single_angle_sketch.add_segment(
                -20.0, 0.0, 20.0, 0.0, 1.0e-6, true);
            const auto single_angle_line = single_angle_sketch.add_segment(
                0.0, 0.0, 8.660254037844387, 5.0);
            auto single_angle = single_angle_sketch.create_line_symmetric_dimension(
                single_angle_axis, single_angle_line, std::string{},
                DimensionKind::AngleSymmetric);
            single_angle.placement = std::array{12.0, 0.0};
            single_angle_sketch.apply_dimension(single_angle);
            const auto single_angle_mesh = single_angle_sketch.viewer_mesh();
            require(single_angle_mesh.dimensions.size() == 1 &&
                        std::abs(single_angle_mesh.dimensions.front().value-60.0) <
                            1.0e-6 &&
                        std::abs(single_angle_mesh.dimensions.front().line_first.x-
                            single_angle_mesh.dimensions.front().line_second.x) <
                            1.0e-6 &&
                        std::abs(single_angle_mesh.dimensions.front().line_first.y+
                            single_angle_mesh.dimensions.front().line_second.y) <
                            1.0e-6,
                    "A-B-A symmetric angle was not rendered as one mirrored "
                    "total-angle dimension about its axis");
            require(single_angle_sketch.set_dimension_value(single_angle.id, 80.0),
                    "A-B-A symmetric angle value could not be edited");
            const auto edited_single_angle = std::ranges::find_if(
                single_angle_sketch.dimensions, [&](const auto& dimension) {
                    return dimension.id == single_angle.id;
                });
            require(edited_single_angle != single_angle_sketch.dimensions.end() &&
                        std::abs(edited_single_angle->value-80.0) < 1.0e-7,
                    "A-B-A symmetric angle edit did not persist its value");
            const auto movable_endpoint =
                single_angle_sketch.segments[1].second_point_id;
            const auto* before_drag =
                single_angle_sketch.find_point(movable_endpoint);
            const double drag_x = before_drag->x;
            const double drag_y = before_drag->y + 3.0;
            require(single_angle_sketch.move_point(
                        movable_endpoint, drag_x, drag_y),
                    "A-B-A dimension prevented dragging its unlocked line");
            require(std::abs(std::ranges::find_if(
                        single_angle_sketch.dimensions,
                        [&](const auto& dimension) {
                            return dimension.id == single_angle.id;
                        })->value-80.0) > 1.0e-4,
                    "Dragging an unlocked A-B-A line did not update its "
                    "symmetric angle value");

            auto reversed_axis_angle = zima::sketcher::Sketch::create_default();
            const auto reversed_axis = reversed_axis_angle.add_segment(
                20.0, 0.0, -20.0, 0.0, 1.0e-6, true);
            const auto reversed_line = reversed_axis_angle.add_segment(
                0.0, 0.0, 7.064, 7.078);
            auto reversed_dimension =
                reversed_axis_angle.create_line_symmetric_dimension(
                    reversed_axis, reversed_line, std::string{},
                    DimensionKind::AngleSymmetric);
            require(reversed_dimension.value > 90.0 &&
                        reversed_dimension.value < 91.0,
                    "Reversing the symmetry-axis endpoints created a reflex "
                    "A-B-A angle instead of the same included angle");
            reversed_axis_angle.apply_dimension(reversed_dimension);
            const auto reversed_mesh = reversed_axis_angle.viewer_mesh();
            require(reversed_mesh.dimensions.size() == 1 &&
                        reversed_mesh.dimensions.front().value < 180.0,
                    "Reversed symmetry axis rendered a reflex angular dimension");
            require(!reversed_axis_angle.set_dimension_value(
                        reversed_dimension.id, 200.0),
                    "Symmetric angle incorrectly accepted a reflex value");

            // Regression from 02.prtz: the outer endpoint is fixed by the
            // intersection of an external profile edge and the Sketch X
            // axis.  Editing the included angle must slide the other endpoint
            // along the revolution axis, not try to move the fixed corner.
            auto countersink_angle = zima::sketcher::Sketch::create_default();
            auto outer_edge = zima::sketcher::Sketch::create_external_reference(
                zima::sketcher::ExternalReferenceKind::Edge);
            outer_edge.source_document_id = "part";
            outer_edge.source_owner_id = "cylinder";
            outer_edge.source_semantic_key = "edge:outer";
            outer_edge.cached_points = {{5.0, -20.0}, {5.0, 0.0}};
            const auto outer_edge_id = outer_edge.id;
            countersink_angle.add_external_reference(outer_edge);
            const auto axis = countersink_angle.add_segment(
                0.0, 0.0, 0.0, 3.0, 1.0e-9, true);
            const auto wall = countersink_angle.add_segment(
                5.0, 0.0, 0.0, 3.0);
            const auto outer_point = countersink_angle.segments.back().first_point_id;
            const auto axis_point = countersink_angle.segments.front().second_point_id;
            static_cast<void>(countersink_angle.add_point_on_line_constraint(
                axis_point, "sketch_axis:y"));
            static_cast<void>(countersink_angle.add_point_on_line_constraint(
                outer_point, outer_edge_id));
            static_cast<void>(countersink_angle.add_point_on_line_constraint(
                outer_point, "sketch_axis:x"));
            auto countersink_dimension =
                countersink_angle.create_line_symmetric_dimension(
                    axis, wall, std::string{}, DimensionKind::AngleSymmetric);
            countersink_angle.apply_dimension(countersink_dimension);
            require(countersink_angle.set_dimension_value(
                        countersink_dimension.id, 90.0),
                    "02.prtz countersink symmetric angle could not be edited");
            const auto* anchored_outer = countersink_angle.find_point(outer_point);
            require(anchored_outer != nullptr &&
                        std::abs(anchored_outer->x-5.0) < 1.0e-6 &&
                        std::abs(anchored_outer->y) < 1.0e-6,
                    "Editing the countersink angle moved its externally fixed corner");

            auto base_axis_angle = zima::sketcher::Sketch::create_default();
            const auto base_axis_line = base_axis_angle.add_segment(
                -8.0, 4.0, 8.0, 8.0);
            auto base_symmetric = base_axis_angle.create_line_symmetric_dimension(
                "sketch_axis:x", base_axis_line, std::string{},
                DimensionKind::AngleSymmetric);
            base_axis_angle.apply_dimension(base_symmetric);
            require(base_axis_angle.set_dimension_value(base_symmetric.id, 70.0),
                    "Base Sketch axis A-B-A angle could not be edited");
            const auto base_endpoint =
                base_axis_angle.segments.front().second_point_id;
            const auto* base_before = base_axis_angle.find_point(base_endpoint);
            require(base_axis_angle.move_point(base_endpoint,
                        base_before->x, base_before->y+2.0),
                    "Base Sketch axis blocked dragging an A-B-A line endpoint");

            auto degenerate_sketch = zima::sketcher::Sketch::create_default();
            const auto degenerate_axis = degenerate_sketch.add_segment(
                0.0, 0.0, 20.0, 0.0, 1.0e-6, true);
            const auto degenerate_line = degenerate_sketch.add_segment(
                2.0, 4.0, 12.0, 4.0);
            bool parallel_distance_rejected = false;
            try {
                degenerate_sketch.create_line_symmetric_dimension(
                    degenerate_axis, degenerate_line, std::string{},
                    DimensionKind::AngleSymmetric);
            } catch (const std::invalid_argument&) {
                parallel_distance_rejected = true;
            }
            require(parallel_distance_rejected,
                    "Symmetric angle accepted a line parallel to the axis");
            const auto parallel_distance =
                degenerate_sketch.create_line_symmetric_dimension(
                    degenerate_axis, degenerate_line, std::string{},
                    DimensionKind::DistanceLineSymmetric);
            require(std::abs(parallel_distance.value - 8.0) < 1.0e-7,
                    "Symmetric distance did not double-measure a line parallel "
                    "to the axis");

            auto perpendicular_sketch = zima::sketcher::Sketch::create_default();
            const auto perpendicular_axis = perpendicular_sketch.add_segment(
                0.0, 0.0, 20.0, 0.0, 1.0e-6, true);
            const auto perpendicular_line = perpendicular_sketch.add_segment(
                5.0, 0.0, 5.0, 10.0);
            bool perpendicular_distance_rejected = false;
            try {
                perpendicular_sketch.create_line_symmetric_dimension(
                    perpendicular_axis, perpendicular_line, std::string{},
                    DimensionKind::DistanceLineSymmetric);
            } catch (const std::invalid_argument&) {
                perpendicular_distance_rejected = true;
            }
            require(perpendicular_distance_rejected,
                    "Symmetric distance accepted a line not parallel to the axis");

            auto two_line_sketch = zima::sketcher::Sketch::create_default();
            const auto two_line_axis = two_line_sketch.add_segment(
                0.0, 0.0, 20.0, 0.0, 1.0e-6, true);
            const auto two_line_first = two_line_sketch.add_segment(
                0.0, 0.0, 8.660254037844387, 5.0);
            const auto two_line_second = two_line_sketch.add_segment(
                0.0, 0.0, 5.0, 8.660254037844387);
            auto summed_angle = two_line_sketch.create_line_symmetric_dimension(
                two_line_axis, two_line_first, two_line_second,
                DimensionKind::AngleSymmetric);
            require(std::abs(summed_angle.value - 90.0) < 1.0e-6,
                    "Two-line symmetric angle was not the sum of individual angles");
            two_line_sketch.apply_dimension(summed_angle);
            require(two_line_sketch.viewer_mesh().dimensions.size() == 2,
                    "Two-line symmetric angle did not render one icon per line");
            require(two_line_sketch.set_dimension_value(summed_angle.id, 120.0),
                    "Two-line symmetric angle value could not be updated");
            const auto* first_point = two_line_sketch.find_point(
                two_line_sketch.segments[1].first_point_id);
            const auto* first_end = two_line_sketch.find_point(
                two_line_sketch.segments[1].second_point_id);
            const auto* second_point = two_line_sketch.find_point(
                two_line_sketch.segments[2].first_point_id);
            const auto* second_end = two_line_sketch.find_point(
                two_line_sketch.segments[2].second_point_id);
            const double first_angle = std::abs(std::atan2(
                first_end->y - first_point->y, first_end->x - first_point->x) *
                180.0 / 3.14159265358979323846);
            const double second_angle = std::abs(std::atan2(
                second_end->y - second_point->y,
                second_end->x - second_point->x) * 180.0 / 3.14159265358979323846);
            require(std::abs(first_angle - 60.0) < 1.0e-4 &&
                        std::abs(second_angle - 60.0) < 1.0e-4,
                    "Driving a two-line symmetric angle did not move each line to "
                    "half the requested total");
            const auto loaded_symmetric = zima::sketcher::Sketch::from_serialized(
                two_line_sketch.serialized());
            require(loaded_symmetric.dimensions == two_line_sketch.dimensions,
                    "Symmetric line dimension did not survive serialization");
        }

        for(const auto kind:{zima::sketcher::ConstraintKind::Horizontal,zima::sketcher::ConstraintKind::Vertical})
        for(const bool reverse:{false,true}) {
            auto s=zima::sketcher::Sketch::create_default();const auto p=s.add_point(5,8);
            auto e=zima::sketcher::Sketch::create_external_reference(zima::sketcher::ExternalReferenceKind::Point);
            e.source_document_id="external";e.source_owner_id="source";e.source_semantic_key="point:source";
            e.cached_points={{2,3}};s.add_external_reference(e);const auto refs=s.external_references;
            static_cast<void>(s.add_point_pair_constraint(reverse?p:e.id,reverse?e.id:p,kind));
            require(std::abs(kind==zima::sketcher::ConstraintKind::Horizontal?s.find_point(p)->y-3:s.find_point(p)->x-2)<1e-8,
                "External point H/V did not drive the native point in both selection orders");
            require(s.external_references==refs,"External point H/V modified its reference");
            auto saved=zima::sketcher::Sketch::from_serialized(s.serialized());
            saved.external_references.front().cached_points={{7,9}};static_cast<void>(saved.solve());
            require(std::abs(kind==zima::sketcher::ConstraintKind::Horizontal?saved.find_point(p)->y-9:saved.find_point(p)->x-7)<1e-8,
                "External point H/V did not follow the refreshed reference after reopening");
        }
        {
            auto s=zima::sketcher::Sketch::create_default();
            const auto arc=s.add_arc(-17.769718691882524,-17.794563149026544,
                .4132225810589758,-8.489928806411118,-7.742301481043377,0);
            const auto end=s.arcs.front().end_point_id;
            static_cast<void>(s.add_point_on_line_constraint(end,"sketch_axis:x"));
            static_cast<void>(s.add_tangent_constraint("sketch_axis:x",arc));
            require(std::abs(s.find_point(end)->y)<1e-8 &&
                std::abs(s.find_point(end)->x-s.find_point(s.arcs.front().center_point_id)->x)<1e-8,
                "FORM-like Arc endpoint on the axis did not become its tangent contact");
        }
        // Coincidence preserves first-selected identity while starting at
        // an existing sliding contact instead of pinning a stale free end.
        for (const bool reversed : {false, true}) {
            auto s = zima::sketcher::Sketch::create_default();
            const auto axis = s.add_segment(0, 0, 0, -34, 1e-8, true);
            const auto endpoint = s.segments.front().second_point_id;
            const auto edge = s.add_segment(5, -32, 0, -32);
            const auto anchor = s.segments.back().first_point_id;
            const auto contact = s.segments.back().second_point_id;
            s.set_point_fixed(anchor, true);
            static_cast<void>(s.add_segment_constraint(axis, zima::sketcher::ConstraintKind::Vertical));
            static_cast<void>(s.add_point_on_line_constraint(contact, axis));
            static_cast<void>(s.add_segment_pair_constraint(axis, edge,
                zima::sketcher::ConstraintKind::Perpendicular));
            const auto survivor = reversed?contact:endpoint;
            require(s.merge_points(survivor, reversed?endpoint:contact)==survivor,
                "Contact merge changed the first-selected native identity");
            require(s.points.size()==3 && std::abs(s.find_point(survivor)->y+32)<1e-7,
                "Contact merge pinned a free axis endpoint at its old position");
            const auto reopened=zima::sketcher::Sketch::from_serialized(s.serialized());
            require(reopened.segments.front().second_point_id==survivor &&
                reopened.segments.back().second_point_id==survivor,
                "Merged axis and profile endpoints did not persist as one node");
        }
        // A symmetric line distance owns parallelism throughout edits.
        for (const bool vertical : {false, true}) {
            for (const double side : {-1.0, 1.0}) {
                for (const bool reversed : {false, true}) {
                    auto s = zima::sketcher::Sketch::create_default();
                    const auto axis = vertical ? "sketch_axis:y" : "sketch_axis:x";
                    const auto line = vertical
                        ? s.add_segment(side*4, reversed?10:0, side*4, reversed?0:10)
                        : s.add_segment(reversed?10:0, side*4, reversed?0:10, side*4);
                    auto d = s.create_line_symmetric_dimension(axis, line, {},
                        DimensionKind::DistanceLineSymmetric);
                    d.locked = true;
                    s.apply_dimension(d);
                    const auto first = s.segments.front().first_point_id;
                    const auto second = s.segments.front().second_point_id;
                    const auto check = [&] {
                        const auto* a = s.find_point(first);
                        const auto* b = s.find_point(second);
                        require(std::abs(vertical?a->x-b->x:a->y-b->y)<1e-7,
                            "Symmetric distance allowed a tilted line");
                        require(std::abs(2*std::abs(vertical?a->x:a->y)-
                            s.dimensions.front().value)<1e-7,
                            "Symmetric distance endpoint equation changed");
                    };
                    for (const double value : {10.0, 12.0, 8.0}) {
                        require(s.set_dimension_value(d.id, value),
                            "Symmetric distance repeated edit failed");
                        check();
                        const auto* b = s.find_point(second);
                        // Tangential dragging remains a real degree of freedom.
                        const double along = vertical?b->y:b->x;
                        require(s.move_point(second, vertical?b->x:b->x+1,
                            vertical?b->y+1:b->y), "Parallel line could not slide");
                        check();
                        require(std::abs((vertical?s.find_point(second)->y:
                            s.find_point(second)->x)-along)>0.5,
                            "Symmetric distance silently prevented valid movement");
                    }
                    auto reopened = zima::sketcher::Sketch::from_serialized(s.serialized());
                    require(reopened.dimensions.front().locked,
                        "Symmetric distance lock was not persisted");
                    s.dimensions.front().locked=false;
                    const auto* free_end=s.find_point(second);
                    require(s.move_point(second,free_end->x+(vertical?1:0),
                        free_end->y+(vertical?0:1)),
                        "Unlocked symmetric line could not change its offset");
                    check();
                    s.dimensions.front().driving=false;
                    const auto reference_before=s.serialized();
                    const auto* reference_end=s.find_point(second);
                    require(!s.move_point(second,reference_end->x+(vertical?1:0),
                        reference_end->y+(vertical?0:1)) && s.serialized()==reference_before,
                        "Undefined tilted reference dimension was committed");
                    s.dimensions.front().driving=true;
                    s.dimensions.front().locked=true;
                    s.set_point_fixed(first,true);s.set_point_fixed(second,true);
                    const auto fixed_before=s.serialized();
                    require(!s.move_point(second,100,100)&&s.serialized()==fixed_before,
                        "Fully constrained symmetric line escaped during dragging");
                    const auto before = s.serialized();
                    bool rejected = false;
                    try { static_cast<void>(s.add_segment_constraint(line,
                        vertical?zima::sketcher::ConstraintKind::Horizontal:zima::sketcher::ConstraintKind::Vertical)); }
                    catch (const std::exception&) { rejected = true; }
                    require(rejected && s.serialized()==before,
                        "Incompatible orientation was not rejected atomically");
                }
            }
        }
        std::cout << "C++ Sketcher contracts passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
