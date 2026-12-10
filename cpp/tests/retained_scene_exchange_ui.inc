// Actual GL ownership and appearance checks for the single retained-scene slot.
void retained_scene_exchange() {
    kernel::ViewerMesh full;
    full.vertices={{-2,-2,0},{2,-2,0},{2,2,0},{-2,2,0}};
    full.triangles={0,1,2,0,2,3};
    full.triangle_references={{"body","first",{}},{"body","second",{}}};
    auto input=full;input.triangles.resize(3);input.triangle_references.resize(1);
    viewer::MeshView view;view.resize(600,450);view.show();
    view.set_candidate_filter([](const auto&){return false;});
    view.set_display_mode(viewer::DisplayMode::Shaded);
    view.set_mesh(full);view.set_standard_view(viewer::StandardView::Top);
    for(int frame=0;frame<4;++frame)render(); // Finish the ordinary camera animation.
    const auto camera=view.camera_state();const auto full_frame=view.grabFramebuffer();
    require(view.retain_scene_on_replacement("full"),"Cannot retain full scene");
    view.set_mesh(input,false);render();const auto input_frame=view.grabFramebuffer();
    require(input_frame!=full_frame,"Retention fixture needs different inputs");
    const auto uploads=view.property("gpuMeshUploadCount").toULongLong();
    require(view.restore_retained_scene("full","input"),"Cannot exchange retained full scene");render();
    require(view.has_retained_scene("input"),"Full restore lost the retained input");
    require(view.grabFramebuffer()==full_frame,"Full restore changed the original pixels");
    require(view.property("gpuMeshUploadCount").toULongLong()==uploads,
        "Scene exchange uploaded unchanged material");
    view.set_original_face_selection(true);
    require(!view.restore_retained_scene("input","full")&&view.has_retained_scene("input")&&
            view.mesh().triangles==full.triangles,
        "Incompatible reference-selection flags restored or discarded a cached scene");
    view.set_original_face_selection(false);
    view.set_body_surface_styles({"#CC4422",.15,.7});render();
    require(view.restore_retained_scene("input","full"),"Cannot restore input with current appearance");render();
    require(view.mesh().triangles==input.triangles&&view.mesh().triangle_references==input.triangle_references&&
            view.camera_state()==camera,"Input exchange changed identities or camera");
    const auto styled_input=view.grabFramebuffer();
    require(styled_input!=input_frame,"Current appearance did not reach restored input");
    view.setProperty("forceMeshUpload",true);render();
    require(view.grabFramebuffer()==styled_input,"Retained input differs from fresh upload with changed appearance");
    require(view.restore_retained_scene("full","input"),"Cannot exchange back to full scene");render();
    const auto styled_full=view.grabFramebuffer();view.setProperty("forceMeshUpload",true);render();
    require(view.grabFramebuffer()==styled_full,"Retained full scene differs from fresh current appearance");

    // A packet differing only in markers borrows the retained upload. Keeping
    // both would leave one with invalid GL ownership, so retain only the restore.
    require(view.retain_scene_on_replacement("full"),"Cannot arm borrowed-upload fixture");
    auto markers=full;markers.points.push_back({{0,0,0},{"point","point",{}}});
    const auto before_borrow=view.property("gpuMeshUploadCount").toULongLong();
    view.set_mesh(std::move(markers),false);render();
    require(view.property("gpuMeshUploadCount").toULongLong()==before_borrow,
        "Marker-only fixture failed to borrow the existing upload");
    require(view.restore_retained_scene("full","borrowed-input"),"Borrowed full scene restore failed");render();
    require(!view.has_retained_scene("borrowed-input")&&view.grabFramebuffer()==styled_full,
        "Borrowed upload was retained twice or corrupted restored material");
    require(view.camera_state()==camera,"Borrowed exchange changed the camera");
    std::cout<<"Retained scene exchange: owned/borrowed GL buffers, changed appearance, current identities, flags and camera passed\n";
}
