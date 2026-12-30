#include <zima/workspace/appearance_operations.hpp>
#include <zima/workspace/document_operations.hpp>
#include "appearance_dialog.hpp"
#include "appearance_history_scene.hpp"
#include "assembly_annotation_scene.hpp"
#include "assembly_workspace_window.hpp"
#include <QAction>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QMessageBox>
#include <QSaveFile>
#include <QTreeWidget>
#include <algorithm>
#include <cstdio>
#include <zima/document/appearance.hpp>
#include <zima/document/body_history.hpp>
#include <zima/kernel/surface_texture.hpp>
namespace zima::app {
using kernel::Appearance;
using kernel::SurfaceStyle;
using workspace::part_appearance;
void AssemblyWorkspaceWindow::show_body_color_dialog() {
  if (properties_dialog_ || tree_edit_dialog_ || !section_dialog_.isNull())
    return;
  const auto active = workspace_.active_document_id(),
             displayed = workspace_.displayed_document_id();
  auto *part = workspace_.open_part(active);
  std::string path, owner_id, occurrence_id, body_id;
  Appearance initial;
  std::optional<workspace::SourceAppearanceEdit> source_edit;
  std::set<std::string> preview_sources;
  if (part) {
    initial = part_appearance(part->session.document());
    body_id = part->session.document().body_history.active_body_id();
    path = displayed == active ? std::string{} : workspace_.active_occurrence_path();
  } else {
    std::vector<assembly::InstancePath> selected;
    for(auto* item:tree_->selectedItems()) {
      const auto encoded=item->data(0,Qt::UserRole+1).toString().toStdString();if(encoded.empty())continue;
      const auto candidate=assembly::InstancePath::decode(encoded);
      const auto address=workspace_.resolve_occurrence(displayed,candidate);
      if(address&&address->owner_assembly_document_id==active&&address->source_kind==assembly::ComponentSourceKind::Part)
        selected.push_back(candidate);
    }
    if(selected.empty())if(const auto one=selected_occurrence_path())selected.push_back(assembly::InstancePath::decode(*one));
    if(selected.empty())return;
    try {source_edit=workspace::prepare_source_appearance_edit(workspace_,displayed,selected);}
    catch(const std::exception& e){QMessageBox::information(this,tr("Barvy a vzhled"),tr(e.what()));return;}
    if(source_edit->sources.empty())return;
    initial.body=source_edit->sources.front().initial.body;
    for(const auto& source:source_edit->sources)preview_sources.insert(source.document_id);
  }
  const auto edit = source_edit?workspace::AppearanceEdit{}:workspace::prepare_appearance_edit(workspace_, active, occurrence_id, body_id);
  if(!source_edit)initial = edit.initial;
  const auto style_edited=std::make_shared<bool>(false);
  const auto palette_path = QFileInfo(application_settings_.config_path)
                                .absoluteDir()
                                .filePath("appearances.json");
  auto palette = document::default_surface_palette();
  const auto texture_folder=QFileInfo(application_settings_.base_config_path).absoluteDir().filePath("textures");
  if(QDir(texture_folder).exists())try {
    auto textures=texture_surface_palette(texture_folder);
    palette.insert(palette.end(),textures.begin(),textures.end());
  } catch(const std::exception& e) {
    QMessageBox::warning(this,tr("Paleta vzhledů"),QString::fromUtf8(e.what()));
  }
  const auto builtin_count = palette.size();
  const auto factory_palette = QFileInfo(application_settings_.base_config_path)
                                   .absoluteDir().filePath("appearances.json");
  QFile file(QFileInfo::exists(palette_path) ? palette_path : factory_palette);
  if (file.exists())
    try {
      if (!file.open(QIODevice::ReadOnly))
        throw std::runtime_error("Nelze otevřít paletu");
      auto custom = document::deserialize_palette(file.readAll().toStdString());
      palette.insert(palette.end(), custom.begin(), custom.end());
    } catch (const std::exception &e) {
      QMessageBox::warning(this, tr("Paleta vzhledů"),
                           QString::fromUtf8(e.what()));
      return;
    }
  const auto initial_custom = document::serialize_palette(
      std::vector<kernel::NamedStyle>(palette.begin()+builtin_count,palette.end()));
  const auto generations=[this] {
    std::vector<std::pair<const int*,std::uint64_t>> result;
    for(const auto& state:workspace_.documents()) {
      if(const auto* source=std::get_if<workspace::PartState>(&state))
        result.emplace_back(source->runtime_identity.get(),source->session.data_generation());
      else if(const auto* source=std::get_if<workspace::AssemblyState>(&state))
        result.emplace_back(source->runtime_identity.get(),source->session.data_generation());
    }
    return result;
  };
  const auto geometry_allocations=[this] {
    std::vector<const void*> result;
    for(const auto& state:workspace_.documents())
      if(const auto* source=std::get_if<workspace::PartState>(&state))
        result.push_back(source->session.calculated_boundaries().data());
    return result;
  };
  auto expected_generations=std::make_shared<decltype(generations())>(generations());
  const auto original_geometry=geometry_allocations();
  const auto publication=viewer_->base_mesh_revision();
  const auto active_path=workspace_.active_occurrence_path();
  const auto selection_contract=viewer_->selection_contract();
  const auto candidate_filter=viewer_->candidate_filter();
  const bool advance_on_hover=viewer_->advances_selection_on_hover();
  const auto retain_scene=[this,active,displayed,active_path,publication,generations,expected_generations] {
    return viewer_->base_mesh_revision()==publication&&workspace_.active_document_id()==active&&
        workspace_.displayed_document_id()==displayed&&workspace_.active_occurrence_path()==active_path&&
        generations()==*expected_generations;
  };
  auto *dialog = new AppearanceDialog(
      initial, body_id, std::move(palette),
      [this, path,preview_sources,style_edited](const Appearance &a) {
        *style_edited=true;
        update_viewer_body_colors(&a, path,nullptr,preview_sources.empty()?nullptr:&preview_sources);
      },
      [this, edit, palette_path, builtin_count, initial_custom,retain_scene,generations,
       expected_generations,geometry_allocations,original_geometry,source_edit,style_edited](const Appearance &a, const auto &palette) {
        std::vector<kernel::NamedStyle> custom(palette.begin() + builtin_count,
                                               palette.end());
        const auto serialized = document::serialize_palette(custom);
        if (serialized != initial_custom) {
          if (!QDir().mkpath(QFileInfo(palette_path).absolutePath()))
            throw std::runtime_error("Nelze vytvořit adresář palety vzhledů");
          QSaveFile file(palette_path);
          if (!file.open(QIODevice::WriteOnly))
            throw std::runtime_error("Nelze uložit paletu vzhledů");
          const auto bytes = QByteArray::fromStdString(serialized);
          if (file.write(bytes) != bytes.size() || !file.commit())
            throw std::runtime_error("Uložení palety selhalo");
        }
        const bool same_input=retain_scene();
        const auto* part=workspace_.open_part(edit.document_id);
        const auto before=part?part->session.revision():0;
        const bool changed=source_edit?(*style_edited&&workspace::commit_source_appearance(workspace_,*source_edit,a.body)):
            workspace::commit_appearance(workspace_, edit, a);
        // Only this appearance transaction may advance the retained scene's
        // generation proof. A Family transaction that replaces calculated
        // inputs, or any unrelated change, keeps the full refresh path.
        if(same_input&&geometry_allocations()==original_geometry)
          *expected_generations=generations();
        update_viewer_body_colors();
        if(changed) {
          viewer_->setProperty("appearanceHistoryScene",QVariant{});
          if(part&&retain_scene()&&!active_fem_body()&&!active_cam_body()&&!active_render_body())
            remember_appearance_history_scene(workspace_,*viewer_,before);
        }
      },
      [this, path](const std::vector<std::string> &keys) {
        std::vector<viewer::ViewerCandidate> faces;
        for (const auto &key : keys) {
          const auto split = key.find("::");
          if (split == std::string::npos)
            continue;
          faces.push_back({viewer::CandidateKind::Face, 0, 0,
                           key.substr(0, split), key.substr(split + 2), path,
                           viewer::CandidateGeometry::Display});
        }
        viewer_->set_inspected_faces(std::move(faces));
      },
      this,source_edit.has_value(),builtin_count);
  properties_dialog_ = dialog;
  dialog->setAttribute(Qt::WA_DeleteOnClose);
  viewer_->clear_selection();
  viewer_->set_result_face_selection(!source_edit);
  viewer_->set_selection_contract(source_edit?std::vector<viewer::CandidateKind>{}:std::vector<viewer::CandidateKind>{viewer::CandidateKind::Face});
  const auto owners = initial.owner_bodies;
  viewer_->set_candidate_filter([path, body_id, owners,whole_parts=source_edit.has_value()](const auto &c) {
    if(whole_parts)return false;
    if (c.kind != viewer::CandidateKind::Face || c.instance_path != path ||
        c.geometry != viewer::CandidateGeometry::Display ||
        c.owner_id.empty() || c.semantic_key.empty())
      return false;
    if (c.semantic_key == "plane" || c.semantic_key.starts_with("origin:"))
      return false;
    if (body_id.empty())
      return true;
    const auto found = owners.find(c.owner_id);
    return found != owners.end() && found->second == body_id;
  });
  connect(dialog, &QObject::destroyed, this, [this,retain_scene,selection_contract,
      candidate_filter,advance_on_hover] {
    properties_dialog_ = nullptr;
    viewer_->set_result_face_selection(false);
    viewer_->set_inspected_faces({});
    viewer_->set_candidate_filter({});
    viewer_->clear_selection();
    if(retain_scene()) {
      // Appearance has no geometric draft to roll back. Restore the exact
      // selection scope and current styles without republishing material or
      // refreshing every inactive Assembly dependency on dialog close.
      update_viewer_body_colors();
      viewer_->set_selection_contract(selection_contract);
      viewer_->set_candidate_filter(candidate_filter,advance_on_hover);
      // A metadata-only commit deliberately retains the scene. Update history
      // availability here as well; the full scene path normally owns it.
      undo_action_->setEnabled(workspace::can_step_document_history(workspace_,
          workspace_.active_document_id(),workspace::HistoryDirection::Undo));
      redo_action_->setEnabled(workspace::can_step_document_history(workspace_,
          workspace_.active_document_id(),workspace::HistoryDirection::Redo));
      refresh_tabs();rebuild_application_toolbar();update_body_color_actions();
    }else refresh_scene();
  });
  dialog->show();
}
void AssemblyWorkspaceWindow::update_body_color_actions() {
  bool enabled=workspace_.open_part(workspace_.active_document_id())!=nullptr;
  if(!enabled&&tree_)for(auto* item:tree_->selectedItems()) {
    const auto path=item->data(0,Qt::UserRole+1).toString().toStdString();if(path.empty())continue;
    const auto address=workspace_.resolve_occurrence(workspace_.displayed_document_id(),assembly::InstancePath::decode(path));
    if(address&&address->owner_assembly_document_id==workspace_.active_document_id()&&address->source_kind==assembly::ComponentSourceKind::Part){enabled=true;break;}
  }
  if(custom_body_color_action_)custom_body_color_action_->setEnabled(enabled);
}
void AssemblyWorkspaceWindow::update_viewer_body_colors(
    const Appearance *preview, const std::string &preview_path,
    std::optional<zima::kernel::ViewerMesh>* assembled_scene,const std::set<std::string>* preview_sources) {
  const bool profile_appearance=qEnvironmentVariableIsSet("ZIMA_CPP_PROFILE_COMMAND");
  QElapsedTimer appearance_timer;if(profile_appearance)appearance_timer.start();
  const auto appearance_phase=[&](const char* name) {
    if(profile_appearance) {
      std::fprintf(stderr,"Assembly appearance %s: %.3f ms\n",name,appearance_timer.nsecsElapsed()/1e6);
      appearance_timer.restart();
    }
  };
  if (assembled_scene) assembled_scene->reset();
  std::optional<AssemblyAppearanceStamp> style_stamp;
  bool root_styles=false;
  const auto* active_part=workspace_.open_part(workspace_.active_document_id());
  const QStringList style_context{QString::fromStdString(workspace_.active_document_id()),
      QString::fromStdString(workspace_.active_occurrence_path()),
      active_part?QString::fromStdString(active_part->session.document().body_history.active_body_id()):QString{}};
  if(!preview&&!cam_setup_preview_&&!active_cam_body()&&!active_fem_body()&&!active_render_body()&&
      workspace_.open_assembly(workspace_.displayed_document_id())) {
    style_stamp.emplace();style_stamp->displayed=workspace_.displayed_document_id();
    for(const auto& state:workspace_.documents()) {
      if(const auto* part=std::get_if<workspace::PartState>(&state))
        style_stamp->sources.emplace_back(part->runtime_identity,part->session.data_generation());
      else if(const auto* assembly=std::get_if<workspace::AssemblyState>(&state))
        style_stamp->sources.emplace_back(assembly->runtime_identity,assembly->session.data_generation());
    }
    // The main View's styles are published only by this method and survive a
    // mesh publication. Opening/closing a reference command changes none of
    // these inputs. In-place editing additionally keys the exact active
    // document, occurrence and Body. Appearance/CAM/result previews rebuild.
    if(applied_assembly_appearance_==style_stamp&&
       (property("appliedAssemblyAppearanceContext").toStringList()==style_context||
        (workspace_.active_document_id()==style_stamp->displayed&&workspace_.active_occurrence_path().empty()&&
         property("appliedAssemblyRootStyles").toBool())))return;
  }
  applied_assembly_appearance_.reset();
  // Occurrence paths depend on the displayed source and its calculated data,
  // not on opening or closing a command. Changed inputs and transient
  // appearance edits rebuild the styles below.
  SurfaceStyle base;
  std::map<std::string, SurfaceStyle> instances, owners, faces;
  const auto add = [&](const Appearance &a, const std::string &path) {
    std::array<double,12> source_from_scene{1,0,0,0,0,1,0,0,0,0,1,0};
    const bool textured=a.body.texture||std::ranges::any_of(a.bodies,[](const auto& entry){return entry.second.texture.has_value();})||
        std::ranges::any_of(a.groups,[](const auto& group){return group.style.texture.has_value();});
    if(textured&&!path.empty()) {
      const auto occurrence=assembly::InstancePath::decode(path);
      const auto frame=workspace_.occurrence_appearance_frame(workspace_.displayed_document_id(),occurrence);
      const auto local=[&](kernel::Vec3 p){
        if(frame)return frame->local(p);
        return workspace_.occurrence_point_from_scene(workspace_.displayed_document_id(),occurrence,p);
      };
      const auto o=local({}),x=local({1,0,0}),y=local({0,1,0}),z=local({0,0,1});
      source_from_scene={x.x-o.x,y.x-o.x,z.x-o.x,o.x,x.y-o.y,y.y-o.y,z.y-o.y,o.y,x.z-o.z,y.z-o.z,z.z-o.z,o.z};
    }
    const auto mapped=[&](const SurfaceStyle& style){return kernel::surface_style_in_frame(style,source_from_scene);};
    const auto prefix = path + "\x1f";
    // A sorted map keeps a complete occurrence prefix in one contiguous
    // range. Replacement must clear that range, not scan every other Part's
    // accumulated styles again for each occurrence.
    const auto clear_occurrence = [&](auto &styles) {
      const auto first = styles.lower_bound(prefix);
      auto last = first;
      while (last != styles.end() && last->first.starts_with(prefix)) ++last;
      styles.erase(first, last);
    };
    clear_occurrence(owners);
    clear_occurrence(faces);
    if (path.empty())
      base = mapped(a.body);
    else
      instances[path] = mapped(a.body);
    for (const auto &[owner, body] : a.owner_bodies)
      if (const auto it = a.bodies.find(body); it != a.bodies.end())
        owners[prefix + owner] = mapped(it->second);
    for (const auto &g : a.groups)
      for (const auto &key : g.faces) {
        const auto split = key.find("::");
        if (split != std::string::npos)
          faces[prefix + key.substr(0, split) + "\x1f" +
                key.substr(split + 2)] = mapped(g.style);
      }
  };
  const auto displayed = workspace_.displayed_document_id();
  if (const auto *part = workspace_.open_part(displayed))
    add(part_appearance(part->session.document()), {});
  else if (const auto* assembly = workspace_.open_assembly(displayed)) {
    const auto generation=assembly->session.data_generation();
    // A parked tab already inventoried these exact source paths. Reuse that
    // small inventory after source refresh, while reading current styles below.
    // A changed generation or a closed/reopened source cannot qualify.
    if(const auto saved=retained_assembly_scenes_.find(displayed);
        saved!=retained_assembly_scenes_.end()&&retained_assembly_scene_current(saved->second,*assembly)&&
        saved->second.appearance_paths)
      appearance_preview_paths_=AppearancePreviewPaths{assembly->runtime_identity,generation,*saved->second.appearance_paths};
    if(appearance_preview_paths_&&appearance_preview_paths_->source==assembly->runtime_identity&&
            current_assembly_annotation_material(workspace_,*viewer_))
        appearance_preview_paths_->generation=generation;
    if (!appearance_preview_paths_ ||
        appearance_preview_paths_->source!=assembly->runtime_identity ||
        appearance_preview_paths_->generation!=generation) {
      // Local Sketch edits do not change component appearance paths. The
      // validated material packet supplies the same exact occurrence IDs
      // without flattening every component just to enumerate those paths.
      std::optional<kernel::ViewerMesh> rebuilt;
      if(!current_assembly_annotation_material(workspace_,*viewer_))
        rebuilt=workspace_.authoritative_viewer_mesh(displayed);
      appearance_phase("scene preparation");
      const auto& scene=rebuilt?*rebuilt:viewer_->mesh();
      AppearancePreviewPaths resolved{assembly->runtime_identity,generation,{}};
      // Triangle runs usually share one exact occurrence path. Reuse only
      // the inventory lookup, never an appearance or a geometry calculation.
      const kernel::ReferencePath* previous_path=nullptr;
      const auto add_path=[&](const kernel::ReferencePath& path) {
        if(path.empty()||(previous_path&&*previous_path==path))return;
        resolved.paths.insert(path);
        previous_path=&path;
      };
      for (const auto &f : scene.triangle_references)
        add_path(f.instance_path);
      for (const auto &edge : scene.edges)
        add_path(edge.reference.instance_path);
      appearance_preview_paths_=std::move(resolved);
      if (assembled_scene&&rebuilt) *assembled_scene = std::move(*rebuilt);
      appearance_phase("occurrence path inventory");
    }
    for (const auto &path : appearance_preview_paths_->paths) {
      if(preview&&preview_sources)if(const auto address=workspace_.resolve_occurrence(displayed,assembly::InstancePath::decode(path));
          address&&preview_sources->contains(address->source_document_id)) {add(*preview,path);continue;}
      if (const auto a = workspace_.occurrence_appearance(
              displayed, assembly::InstancePath::decode(path)))
        add(*a, path);
    }
    if (active_part && !workspace_.active_occurrence_path().empty()) {
      const auto& path=workspace_.active_occurrence_path();
      const auto style=part_appearance(active_part->session.document());
      // The active Part normally paints the exact occurrence style already
      // published above. Only in that case can the root reuse this style set
      // on return. Keep differing overrides and previews on their own path.
      if(style_stamp&&appearance_preview_paths_->paths.contains(path)&&
          workspace_.occurrence_appearance(displayed,assembly::InstancePath::decode(path))==style)
        root_styles=true;
      else add(style,path);
    }
    appearance_phase("source styles");
  }
  if (preview&&!preview_sources)
    add(*preview, preview_path);
  apply_cam_surface_styles(base,instances,owners,faces);
  viewer_->set_body_surface_styles(base, std::move(instances),
                                   std::move(owners), std::move(faces));
  appearance_phase("style publication");
  applied_assembly_appearance_=std::move(style_stamp);
  setProperty("appliedAssemblyAppearanceContext",style_context);
  setProperty("appliedAssemblyRootStyles",root_styles);
  viewer_->setProperty("appearanceStyleBuildCount",viewer_->property("appearanceStyleBuildCount").toULongLong()+1);
}
} // namespace zima::app
