#include "workspace_internal.hpp"
#include <zima/document/sheet_transition.hpp>
#include <zima/kernel/feature_side_identity.hpp>

namespace zima::app::workspace_detail {


QTreeWidgetItem* add_construction_origin_tree_item(QTreeWidgetItem* parent,
    const zima::document::ContainerOrigin& container_origin,
    const std::string& container_name,
    const zima::assembly::InstancePath& instance_path,
    bool point_kind_container) {
    auto* origin = new QTreeWidgetItem(parent, {QObject::tr("Počátek kontejneru")});
    origin->setIcon(0, resource_icon("origin-feature"));
    origin->setData(0, Qt::UserRole, QString::fromStdString(container_origin.id));
    origin->setData(0, Qt::UserRole + 1,
        QString::fromStdString(instance_path.encoded()));
    origin->setData(0, Qt::UserRole + 3, "construction-origin");
    for (const auto& origin_child : container_origin.children) {
        const auto label = origin_child.kind == zima::document::OriginChildKind::Point
            ? QObject::tr("Point (%1)").arg(QString::fromStdString(container_name))
            : QString::fromStdString(origin_child.name);
        auto* child = new QTreeWidgetItem(origin, {label});
        child->setIcon(0, resource_icon(
            origin_child.kind == zima::document::OriginChildKind::Point ? "point" :
            origin_child.kind == zima::document::OriginChildKind::Axis ? "axis" : "plane"));
        child->setData(0, Qt::UserRole, QString::fromStdString(origin_child.id));
        child->setData(0, Qt::UserRole + 1,
            QString::fromStdString(instance_path.encoded()));
        child->setData(0, Qt::UserRole + 3, "origin-reference");
        // A Point-kind container's ":point" origin child IS the container's
        // own committed point (construction_viewer_mesh()'s Point branch
        // publishes it into the reference geometry as owner=container_origin
        // .id, semantic_key="point" -- no "origin:" prefix, unlike the
        // document's own root origin point or an Axis/Plane container's
        // local frame markers). Keeping the "origin:" prefix here for a
        // Point container made this node's semantic_key never match that
        // geometry entry, so picking it as a 2nd/3rd reference (the classic
        // "2 points define an axis"/"3 points define a plane" shortcut)
        // silently contributed zero constraint and never satisfied the
        // shortcut-completion check.
        const bool matches_own_point =
            point_kind_container &&
            origin_child.kind == zima::document::OriginChildKind::Point;
        child->setData(0, Qt::UserRole + 5, matches_own_point
            ? QStringLiteral("point")
            : QString::fromStdString(std::string("origin:") + origin_child.key));
        child->setData(0, Qt::UserRole + 6,
            QString::fromStdString(container_origin.id));
    }
    return origin;
}

QString feature_icon_name(zima::document::FeatureKind kind) {
    using zima::document::FeatureKind;
    switch (kind) {
        case FeatureKind::Sketch: return QStringLiteral("sketch");


        case FeatureKind::Extrusion: return QStringLiteral("protrusion");
        case FeatureKind::Feature: return QStringLiteral("protrusion");
        case FeatureKind::Revolution: return QStringLiteral("revolve");
        case FeatureKind::Sweep2D: return QStringLiteral("sweep2d");
        case FeatureKind::HelicalSweep: return QStringLiteral("helical-sweep");
        case FeatureKind::Sweep3D: return QStringLiteral("sweep");
        case FeatureKind::ImportedStep: return QStringLiteral("import-step");
        case FeatureKind::Fillet: return QStringLiteral("fillet");
        case FeatureKind::Chamfer: return QStringLiteral("chamfer");
        case FeatureKind::Shell: return QStringLiteral("shell");
        case FeatureKind::Infill: return QStringLiteral("infill");
        case FeatureKind::Hole: return QStringLiteral("hole");
        case FeatureKind::Bend: return QStringLiteral("bend");
        case FeatureKind::LineBend: return QStringLiteral("bend");
        case FeatureKind::Unbend: return QStringLiteral("unbend");
        case FeatureKind::BendBack: return QStringLiteral("bend-back");
        case FeatureKind::Straighten: return QStringLiteral("straighten");
        case FeatureKind::RestoreShape: return QStringLiteral("restore-shape");
        case FeatureKind::Flat: return QStringLiteral("flat");
        case FeatureKind::SheetFromBody: return QStringLiteral("sheet-from-body");
        case FeatureKind::SheetProfile: return QStringLiteral("sheet-profile");
        case FeatureKind::MechKeyway: return QStringLiteral("keyway");
        case FeatureKind::MechGroove: return QStringLiteral("groove");
        case FeatureKind::MechVPulley: return QStringLiteral("v-pulley");
        case FeatureKind::MechSpline: return QStringLiteral("mech-spline");
        case FeatureKind::Block: return QStringLiteral("part-block");
        case FeatureKind::MechGear: return QStringLiteral("mech");
        case FeatureKind::TwistedSheet: return QStringLiteral("sheet-twist");
        case FeatureKind::SheetForm: return QStringLiteral("sheet-form");
        case FeatureKind::BoundarySurface: return QStringLiteral("boundary-surface");
        case FeatureKind::SurfaceThicken: return QStringLiteral("surface-thicken");
        case FeatureKind::SurfaceSewing: return QStringLiteral("surface-sewing");
        case FeatureKind::Loft: return QStringLiteral("loft");
        case FeatureKind::GeneralSurface: return QStringLiteral("boundary-surface");
        case FeatureKind::SurfaceIntersection: return QStringLiteral("sketch-3d");
        case FeatureKind::SurfaceTrim: return QStringLiteral("boundary-surface");
        case FeatureKind::SheetTab: return QStringLiteral("sheet-transition-tab");
        case FeatureKind::SheetTransition: return QStringLiteral("sheet-transition");
        case FeatureKind::Holes: return QStringLiteral("holes");
        case FeatureKind::Thread: return QStringLiteral("hole");
        case FeatureKind::ShaftThread: return QStringLiteral("thread");
        case FeatureKind::DrillPoint: return QStringLiteral("drill-point");
    }
    return {};
}

QString feature_icon_name(const zima::document::HistoryContainer& feature) {
    if(feature.feature_kind==zima::document::FeatureKind::ImportedStep) {
        if(feature.imported_step.source_path.starts_with("data:model/gltf-binary;base64,"))return "import";
        const auto source=QString::fromStdString(feature.imported_step.source_path);
        if(source.endsWith(".iges",Qt::CaseInsensitive)||source.endsWith(".igs",Qt::CaseInsensitive))return "import-iges";
        if(source.endsWith(".stl",Qt::CaseInsensitive))return "import-stl";
        if(source.endsWith(".step",Qt::CaseInsensitive)||source.endsWith(".stp",Qt::CaseInsensitive))return "import-step";
        return "import";
    }
    if(feature.feature_kind==zima::document::FeatureKind::HelicalSweep&&feature.helical.curve_only)
        return QStringLiteral("helical-curve");
    if(feature.feature_kind==zima::document::FeatureKind::Shell&&feature.shell.thickness==0.)
        return QStringLiteral("surface-from-solid");
    if(feature.feature_kind==zima::document::FeatureKind::SheetTransition&&zima::document::rectangular_sheet_transition(feature))
        return QStringLiteral("sheet-transition-rectangular");
    if(feature.feature_kind==zima::document::FeatureKind::DerivedCopy)return feature.derived_copy.pattern?"pattern":"mirror";
    if(feature.feature_kind==zima::document::FeatureKind::Revolution&&feature.revolution.sheet_metal)
        return QStringLiteral("sheet-revolve");
    if(feature.feature_kind==zima::document::FeatureKind::Extrusion&&feature.extrusion.sheet_cut)
        return QStringLiteral("sheet-cut");
    if(feature.feature_kind==zima::document::FeatureKind::Feature) {
        using zima::document::FeatureType;
        switch(feature.feature.type) {
            case FeatureType::Point:return QStringLiteral("point");
            case FeatureType::Axis:return QStringLiteral("axis");
            case FeatureType::Plane:return QStringLiteral("plane");
            case FeatureType::Sketch:return QStringLiteral("sketch");
            case FeatureType::Projection:return QStringLiteral("projection");
            case FeatureType::Wrapping:return QStringLiteral("wrap");
            case FeatureType::Modeling: {
                if(feature.feature.planar_surface())
                    return QStringLiteral("boundary-surface");
                bool extrusion=false,rotation=false;
                for(std::size_t side=0;side<2;++side) {
                    const auto op=feature.feature.effective_side(side).operation;
                    extrusion|=op==zima::document::FeatureSideOperation::Extrusion;
                    rotation|=op==zima::document::FeatureSideOperation::Revolution;
                }
                return extrusion?(rotation?"protrusion-revolve":"protrusion"):(rotation?"revolve":"sketch");
            }
        }
    }
    return feature_icon_name(feature.feature_kind);
}

void add_history_container_tree_children(QTreeWidgetItem* parent,
    const zima::document::HistoryContainer& container,
    const zima::assembly::InstancePath& instance_path,
    const zima::sketcher::Sketch* owned_sketch,
    bool assembly_owned,const zima::kernel::ViewerReferenceGeometry* calculated_references) {
    const auto add_calculated_axes=[&] {
        if(!calculated_references)return;
        int profile_number=0,individual_centroid_number=0,circle_number=0;
        for(const auto& axis:calculated_references->axes) {
            const auto& ref=axis.reference;const auto& key=ref.semantic_key;
            if(ref.owner_id!=container.id&&ref.owner_id!=container.feature_id)continue;
            const bool origin=key.starts_with("centerline:from:origin:");
            const bool individual_centroid=key.starts_with("centerline:from:centroid:region:");
            const bool centroid=!individual_centroid&&key.starts_with("centerline:from:centroid:");
            const bool profile=container.feature_kind==zima::document::FeatureKind::Feature&&key.starts_with("axis:profile:from:");
            const bool circle=container.feature_kind==zima::document::FeatureKind::Feature&&
                container.feature.planar_surface()&&key.starts_with("axis:circle:");
            if(!origin&&!centroid&&!individual_centroid&&!profile&&!circle)continue;
            auto label=origin?QObject::tr("Osa počátku profilu"):
                centroid?QObject::tr("Osa těžiště profilu"):
                individual_centroid?QObject::tr("Osa těžiště profilu %1").arg(++individual_centroid_number):
                circle?QObject::tr("Osa")+QStringLiteral(" — ")+
                    QObject::tr("Kružnice")+QStringLiteral(" ")+
                    QString::number(++circle_number):
                    QObject::tr("Profile axis %1").arg(++profile_number);
            if(const auto index=key.find("feature-side:");index!=std::string::npos)
                if(const auto side=zima::kernel::feature_side_parent(key.substr(index)))
                    label+=QStringLiteral(" — ")+(side->side==zima::kernel::FeatureSide::End?QObject::tr("Strana 1"):QObject::tr("Strana 2"));
            auto* row=new QTreeWidgetItem(parent,{label});
            row->setIcon(0,resource_icon("axis"));
            row->setData(0,Qt::UserRole,QString::fromStdString(ref.owner_id));
            row->setData(0,Qt::UserRole+1,QString::fromStdString(instance_path.encoded()));
            row->setData(0,Qt::UserRole+3,"origin-reference");
            row->setData(0,Qt::UserRole+5,QString::fromStdString(key));
            row->setData(0,Qt::UserRole+6,QString::fromStdString(ref.owner_id));
        }
    };
    if (container.feature_kind != zima::document::FeatureKind::Thread &&
        container.feature_kind != zima::document::FeatureKind::DrillPoint &&
        container.feature_kind != zima::document::FeatureKind::SheetFromBody) {
        add_construction_origin_tree_item(
            parent, container.container_origin, container.name, instance_path);
    }
    if(container.feature_kind==zima::document::FeatureKind::DerivedCopy) {
        auto* link=new QTreeWidgetItem(parent,{QObject::tr("Zdroj")});
        link->setData(0,Qt::UserRole,QString::fromStdString(container.id));
        link->setData(0,Qt::UserRole+1,QString::fromStdString(instance_path.encoded()));
        link->setData(0,Qt::UserRole+3,"mirror-source");
        link->setIcon(0,resource_icon("part"));return;
    }
    // Sheet from Body is a history boundary, not a modeling container with a
    // nested entity. Its generated Flats/Bends are ordinary following rows.
    if(container.feature_kind==zima::document::FeatureKind::SheetFromBody)
        return;
    if (container.feature_kind == zima::document::FeatureKind::Sweep3D) {
        auto* path = new QTreeWidgetItem(parent, {QObject::tr("Dráha")});
        path->setData(0, Qt::UserRole, QString::fromStdString(container.sweep3d.path.id));
        path->setData(0, Qt::UserRole + 1, QString::fromStdString(instance_path.encoded()));
        path->setData(0, Qt::UserRole + 3, "sweep3d-path");
        path->setIcon(0, resource_icon("sketch-3d"));
        add_construction_tree_children(path, container.sweep3d.path, instance_path);
        path->setExpanded(true);
        for (const auto& profile : container.sweep3d.profiles) {
            const auto point = std::ranges::find(container.sweep3d.path.curve_points,
                profile.point_id, &zima::document::ConstructionObject::id);
            const auto number = std::distance(container.sweep3d.path.curve_points.begin(), point) + 1;
            const auto station = number == 1 ? QStringLiteral("1")
                : QStringLiteral("%1.%2").arg(number).arg(profile.incoming ? 1 : 2);
            auto* sketch = new QTreeWidgetItem(parent, {QObject::tr("Skica %1").arg(station)});
            sketch->setIcon(0, resource_icon("sketch"));
            sketch->setData(0, Qt::UserRole, QString::fromStdString(profile.id));
            sketch->setData(0, Qt::UserRole + 1, QString::fromStdString(instance_path.encoded()));
            sketch->setData(0, Qt::UserRole + 3, "sweep3d-profile");
        }
        return;
    }
    if(container.feature_kind==zima::document::FeatureKind::Loft) {
        for(const auto* family:{&container.loft.profiles,&container.loft.guides})for(const auto& id:*family) {
            const auto found=std::ranges::find_if(container.loft.sketches,[&](const auto& value){return value.sketch_feature->id==id;});
            if(found==container.loft.sketches.end())continue;
            auto* child=new QTreeWidgetItem(parent,{QString::fromStdString(found->sketch_feature->name)});
            child->setIcon(0,resource_icon("sketch"));child->setData(0,Qt::UserRole,QString::fromStdString(container.id));
            child->setData(0,Qt::UserRole+1,QString::fromStdString(instance_path.encoded()));child->setData(0,Qt::UserRole+3,"loft-sketch");
            child->setData(0,Qt::UserRole+6,static_cast<int>(found-container.loft.sketches.begin()));
            add_construction_origin_tree_item(child,found->sketch_feature->container_origin,found->sketch_feature->name,instance_path);
        }
        return;
    }
    if(container.feature_kind==zima::document::FeatureKind::GeneralSurface) {
        for(std::size_t i=0;i<container.general_surface.boundaries.size();++i) {
            const auto& boundary=container.general_surface.boundaries[i];
            const auto name=boundary.curve?boundary.curve->name:zima::sketcher::Sketch::from_serialized(boundary.sketch_serialized).name;
            auto* child=new QTreeWidgetItem(parent,{QString::fromStdString(name)});
            child->setIcon(0,resource_icon(boundary.curve?"sketch-3d":"sketch"));
            child->setData(0,Qt::UserRole,QString::fromStdString(container.id));
            child->setData(0,Qt::UserRole+1,QString::fromStdString(instance_path.encoded()));
            child->setData(0,Qt::UserRole+3,"general-surface-boundary");child->setData(0,Qt::UserRole+6,static_cast<int>(i));
            if(boundary.curve) {
                add_construction_tree_children(child,*boundary.curve,instance_path);
                // This owned Curve has no independently editable Origin.
                delete child->takeChild(0);
            }else add_construction_origin_tree_item(child,boundary.sketch_feature->container_origin,
                boundary.sketch_feature->name,instance_path);
        }
        return;
    }
    if(container.feature_kind==zima::document::FeatureKind::SheetTransition){
        auto* main_origin=parent->child(0);
        auto* end_plane=new QTreeWidgetItem(parent,{QObject::tr("Koncová rovina")});
        end_plane->setIcon(0,resource_icon("plane"));
        end_plane->setData(0,Qt::UserRole,QString::fromStdString(container.id));
        end_plane->setData(0,Qt::UserRole+1,QString::fromStdString(instance_path.encoded()));
        end_plane->setData(0,Qt::UserRole+3,"origin-reference");
        end_plane->setData(0,Qt::UserRole+5,"plane:end");
        end_plane->setData(0,Qt::UserRole+6,QString::fromStdString(container.id));

        auto* end_origin=add_construction_origin_tree_item(main_origin,zima::document::sheet_transition_end_origin(container),container.name,instance_path);
        end_origin->setText(0,QObject::tr("Druhý počátek"));
        for(unsigned i=0;i<2;++i){
            const auto sketch=zima::sketcher::Sketch::from_serialized(container.sheet_transition.sketches[i]);
            auto* child=new QTreeWidgetItem(sketch.plane_reference_owner_id==container.sheet_transition.end_origin_id?end_origin:main_origin,{QString::fromStdString(sketch.name)});
            child->setIcon(0,resource_icon("sketch"));child->setData(0,Qt::UserRole,QString::fromStdString(container.id));
            child->setData(0,Qt::UserRole+1,QString::fromStdString(instance_path.encoded()));child->setData(0,Qt::UserRole+3,"part-transition-sketch");child->setData(0,Qt::UserRole+6,i);
        }
        return;
    }
    if(container.feature_kind==zima::document::FeatureKind::Sweep2D){
        for(std::size_t i=0;i<=container.sweep2d.profiles.size();++i){
            const auto label=i==0?QObject::tr("Dráha"):QObject::tr("Průřez %1").arg(i);
            auto* child=new QTreeWidgetItem(parent,{label});child->setIcon(0,resource_icon("sketch"));
            child->setData(0,Qt::UserRole,QString::fromStdString(container.id));child->setData(0,Qt::UserRole+1,QString::fromStdString(instance_path.encoded()));
            child->setData(0,Qt::UserRole+3,"part-sweep2d-sketch");child->setData(0,Qt::UserRole+6,static_cast<int>(i));}
        return;
    }
    if(container.feature_kind==zima::document::FeatureKind::HelicalSweep){
        const std::array<QString,3> names{QObject::tr("Základní obrys"),QObject::tr("Radiální dráha"),QObject::tr("Průřez")};
        for(unsigned i=0;i<(container.helical.curve_only ? 2u : 3u);++i){
            if(i==1&&container.helical.spiral)continue;
            auto* child=new QTreeWidgetItem(parent,{names[i]});child->setIcon(0,resource_icon("sketch"));
            child->setData(0,Qt::UserRole,QString::fromStdString(container.id));child->setData(0,Qt::UserRole+1,QString::fromStdString(instance_path.encoded()));
            child->setData(0,Qt::UserRole+3,"part-helical-sketch");child->setData(0,Qt::UserRole+6,static_cast<int>(i));}
        return;
    }
    if (container.feature_kind==zima::document::FeatureKind::Fillet ||
        container.feature_kind==zima::document::FeatureKind::Chamfer) {
        const auto configure=[&](QTreeWidgetItem* item,std::size_t route,
                std::optional<std::size_t> segment) {
            item->setData(0,Qt::UserRole,QString::fromStdString(container.id));
            item->setData(0,Qt::UserRole+1,QString::fromStdString(instance_path.encoded()));
            item->setData(0,Qt::UserRole+3,"part-treatment-component");
            item->setData(0,Qt::UserRole+5,QString("route:%1").arg(route)+
                (segment ? QString(":segment:%1").arg(*segment) : QString{}));
            item->setData(0,Qt::UserRole+6,static_cast<int>(route));
            item->setData(0,Qt::UserRole+7,segment ? static_cast<int>(*segment) : -1);
        };
        for (std::size_t route=0;route<container.edge_treatment.routes.size();++route) {
            auto* item=new QTreeWidgetItem(parent,{QObject::tr("Trasa %1").arg(route+1)});
            item->setIcon(0,resource_icon("sketch-polyline"));
            configure(item,route,std::nullopt);
            for (std::size_t segment=0;segment<container.edge_treatment.routes[route].size();++segment) {
                auto* child=new QTreeWidgetItem(item,{QObject::tr("Segment %1").arg(segment+1)});
                child->setIcon(0,resource_icon("sketch-segment"));
                configure(child,route,segment);
            }
        }
        return;
    }
    if (container.feature_kind == zima::document::FeatureKind::Thread) {
        const auto add_component=[&](const QString& label,const char* icon,const char* role) {
            auto* child=new QTreeWidgetItem(parent,{label});
            child->setIcon(0,resource_icon(icon));
            child->setData(0,Qt::UserRole,QString::fromStdString(container.id));
            child->setData(0,Qt::UserRole+1,QString::fromStdString(instance_path.encoded()));
            child->setData(0,Qt::UserRole+3,"part-opening-component");
            child->setData(0,Qt::UserRole+5,role);
        };
        add_component(QObject::tr("Otvor"),"hole","bore");
        if (container.thread.enabled)
            add_component(QObject::tr("Závit %1").arg(QString::fromStdString(container.thread.designation)),"thread","thread");
        if (container.thread.chamfer_enabled)
            add_component(QObject::tr("Sražení"),"chamfer","chamfer");
        if (container.hole.drill_point_enabled &&
            container.thread.end_condition_forward==zima::document::EndCondition::Length)
            add_component(QObject::tr("Špička"),"drill-point","tip");
        return;
    }
    if (container.feature_kind == zima::document::FeatureKind::Hole) {
        const auto add_hole_part = [&](const QString& label,
                const char* icon, const char* role) {
            auto* child = new QTreeWidgetItem(parent, {label});
            child->setIcon(0, resource_icon(icon));
            child->setData(0, Qt::UserRole,
                QString::fromStdString(container.id));
            child->setData(0, Qt::UserRole + 3, "part-hole-component");
            child->setData(0, Qt::UserRole + 5, role);
        };
        add_hole_part(QObject::tr("Rovina XY – otvor"), "plane", "bore-plane");
        add_hole_part(QObject::tr("Skica otvoru – kružnice"), "sketch", "bore-sketch");
        add_hole_part(QObject::tr("Válcové odebrání"), "protrusion", "bore");
        if (container.hole.entrance_chamfer > 0.0) {
            add_hole_part(QObject::tr("Rovina XZ – sražení"), "plane",
                "chamfer-plane");
            add_hole_part(QObject::tr("Skica sražení"), "sketch",
                "chamfer-sketch");
            add_hole_part(QObject::tr("Rotační sražení"), "revolve", "chamfer");
        }
        if (container.hole.drill_point_enabled) {
            add_hole_part(QObject::tr("Rovina XZ – špička"), "plane",
                "tip-plane");
            add_hole_part(QObject::tr("Skica špičky"), "sketch", "tip-sketch");
            add_hole_part(QObject::tr("Rotační špička"), "revolve", "tip");
        } else if (container.hole.exit_chamfer_enabled) {
            add_hole_part(QObject::tr("Rovina XZ – konec"), "plane",
                "tip-plane");
            add_hole_part(QObject::tr("Skica sražení konce"), "sketch",
                "tip-sketch");
            add_hole_part(QObject::tr("Rotační sražení konce"), "revolve",
                "tip");
        }
        if (container.hole.thread_enabled) {
            add_hole_part(QObject::tr("Závitový drát"), "cylinder", "thread");
        }
    }
    if (owned_sketch != nullptr &&
        (container.feature_kind != zima::document::FeatureKind::Feature ||
         container.feature.uses_sketch())) {
        const bool imported_dxf=(container.feature_kind==zima::document::FeatureKind::Sketch||
            (container.feature_kind==zima::document::FeatureKind::Feature&&
             container.feature.type==zima::document::FeatureType::Sketch))&&
            std::ranges::any_of(owned_sketch->import_blocks,[](const auto& block) {
                return QString::fromStdString(block.source_path).endsWith(".dxf",Qt::CaseInsensitive);
            });
        if(imported_dxf)parent->setIcon(0,resource_tree_icon("import-dxf"));
        auto* plane = new QTreeWidgetItem(parent, {QObject::tr("Rovina")});
        plane->setIcon(0, resource_icon("plane"));
        plane->setData(0, Qt::UserRole,
            QString::fromStdString(owned_sketch->id));
        plane->setData(0, Qt::UserRole + 3,
            assembly_owned ? "assembly-sketch-plane" : "part-sketch-plane");
        auto* sketch = new QTreeWidgetItem(parent,
            {QString::fromStdString(owned_sketch->name)});
        sketch->setIcon(0, resource_icon(imported_dxf?"geometry":"sketch"));
        sketch->setData(0, Qt::UserRole,
            QString::fromStdString(owned_sketch->id));
        sketch->setData(0, Qt::UserRole + 3,
            assembly_owned ? "assembly-sketch" : "part-sketch");
    }
    if (container.feature_kind == zima::document::FeatureKind::Sketch ||
        (container.feature_kind == zima::document::FeatureKind::Feature &&
         container.feature.type == zima::document::FeatureType::Sketch)) return;
    if(container.feature_kind==zima::document::FeatureKind::Feature &&
        container.feature.type==zima::document::FeatureType::Modeling) {
        for(std::size_t side=0;side<(container.feature.symmetric?1u:2u);++side) {
            const auto operation=container.feature.effective_side(side).operation;
            if(operation==zima::document::FeatureSideOperation::None)continue;
            const bool rotation=operation==zima::document::FeatureSideOperation::Revolution;
            const auto name=rotation?QObject::tr("Rotace"):QObject::tr("Tažení");
            const auto direction=container.feature.symmetric?QObject::tr("Obě strany"):
                side==0?QObject::tr("Strana 1"):QObject::tr("Strana 2");
            auto* row=new QTreeWidgetItem(parent,{name+QStringLiteral(" — ")+direction});
            row->setIcon(0,resource_tree_icon(rotation?"revolve":"protrusion",container.is_surface_result()));
            row->setData(0,Qt::UserRole,QString::fromStdString(container.id));
            row->setData(0,Qt::UserRole+1,QString::fromStdString(instance_path.encoded()));
            row->setData(0,Qt::UserRole+3,"feature-operation");
            row->setData(0,Qt::UserRole+6,QString::fromStdString(container.id));
            row->setData(0,Qt::UserRole+5,static_cast<int>(side));
        }
        add_calculated_axes();
        return;
    }
    const QString feature_label = container.feature_kind ==
            zima::document::FeatureKind::Thread
        ? QObject::tr("Plochy závitu")
        : QString::fromStdString(container.name);
    auto* feature = new QTreeWidgetItem(parent, {feature_label});
    feature->setIcon(0, resource_tree_icon(container.feature_kind==zima::document::FeatureKind::ImportedStep
        ?QStringLiteral("geometry"):container.feature_kind==zima::document::FeatureKind::Thread &&
            !container.thread.enabled ? QStringLiteral("hole") : feature_icon_name(container)));
    feature->setData(0, Qt::UserRole, QString::fromStdString(
        assembly_owned ? container.id : container.feature_id));
    feature->setData(0, Qt::UserRole + 1,
        QString::fromStdString(instance_path.encoded()));
    feature->setData(0, Qt::UserRole + 3,
        assembly_owned ? "assembly-cut" : "part-container-entity");
    feature->setData(0, Qt::UserRole + 6,
        QString::fromStdString(container.id));
    const bool primitive_primary_axis =
        container.feature_kind == zima::document::FeatureKind::Hole;
    add_calculated_axes();
    if (primitive_primary_axis ||
        (owned_sketch != nullptr &&
         (container.feature_kind == zima::document::FeatureKind::Extrusion ||
          container.feature_kind == zima::document::FeatureKind::Flat ||
          container.feature_kind == zima::document::FeatureKind::Revolution))) {
        std::vector<std::array<double, 2>> centers;
        const auto append_center = [&](const std::string& point_id) {
            const auto* point = owned_sketch->find_point(point_id);
            if (point == nullptr || std::any_of(centers.begin(), centers.end(),
                    [&](const auto& center) {
                        return std::hypot(center[0]-point->x,
                                         center[1]-point->y) <= 1.0e-7;
                    })) return;
            centers.push_back({point->x, point->y});
        };
        if (primitive_primary_axis ||
            container.feature_kind == zima::document::FeatureKind::Revolution) {
            centers.push_back({});
        } else {
            for (const auto& circle : owned_sketch->circles)
                if(!circle.construction)append_center(circle.center_point_id);
            for (const auto& ellipse : owned_sketch->ellipses)
                if(!ellipse.construction)append_center(ellipse.center_point_id);
        }
        for (std::size_t index = 0; index < centers.size(); ++index) {
            const std::string semantic = index == 0 ? "axis:primary"
                : "axis:profile:" + std::to_string(index + 1);
            auto* axis = new QTreeWidgetItem(parent, {
                index == 0 ? QObject::tr("Osa")
                           : QObject::tr("Osa %1").arg(index + 1)});
            axis->setIcon(0, resource_icon("axis"));
            axis->setData(0, Qt::UserRole,
                QString::fromStdString(container.id));
            axis->setData(0, Qt::UserRole + 1,
                QString::fromStdString(instance_path.encoded()));
            axis->setData(0, Qt::UserRole + 3, "origin-reference");
            axis->setData(0, Qt::UserRole + 5,
                QString::fromStdString(semantic));
            axis->setData(0, Qt::UserRole + 6,
                QString::fromStdString(container.id));
        }
    }
}

void add_construction_tree_children(QTreeWidgetItem* parent,
    const zima::document::ConstructionObject& object,
    const zima::assembly::InstancePath& instance_path) {
    add_construction_origin_tree_item(
        parent, object.container_origin, object.name, instance_path,
        object.kind == zima::document::ConstructionKind::Point);
    if (object.kind == zima::document::ConstructionKind::Point) {
        return;
    }
    if (object.kind == zima::document::ConstructionKind::Curve3D) {
        for (const auto& point : object.curve_points) {
            auto* point_item = new QTreeWidgetItem(
                parent, {QString::fromStdString(point.name)});
            point_item->setIcon(0, resource_icon("point"));
            point_item->setData(0, Qt::UserRole,
                QString::fromStdString(point.id));
            point_item->setData(0, Qt::UserRole + 1,
                QString::fromStdString(instance_path.encoded()));
            point_item->setData(0, Qt::UserRole + 3, "curve3d-point");
            point_item->setData(0, Qt::UserRole + 4,
                QString::fromStdString(object.id));
            add_construction_tree_children(point_item, point, instance_path);
        }
        auto* entity = new QTreeWidgetItem(
            parent, {QString::fromStdString(object.name)});
        entity->setIcon(0, resource_icon("sketch-3d"));
        entity->setData(0, Qt::UserRole,
            QString::fromStdString(object.entity_id));
        entity->setData(0, Qt::UserRole + 1,
            QString::fromStdString(instance_path.encoded()));
        entity->setData(0, Qt::UserRole + 3, "construction-entity");
        entity->setData(0, Qt::UserRole + 5,
            "curve3d");
        return;
    }
    const bool axis = object.kind == zima::document::ConstructionKind::Axis;
    auto* entity = new QTreeWidgetItem(
        parent, {QString::fromStdString(object.name)});
    entity->setIcon(0, resource_icon(axis ? "axis" : "plane"));
    entity->setData(0, Qt::UserRole, QString::fromStdString(object.entity_id));
    entity->setData(0, Qt::UserRole + 1,
        QString::fromStdString(instance_path.encoded()));
    entity->setData(0, Qt::UserRole + 3, "construction-entity");
    entity->setData(0, Qt::UserRole + 5, axis ? "axis" : "plane");
}

} // namespace zima::app::workspace_detail
