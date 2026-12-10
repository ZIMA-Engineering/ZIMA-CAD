void settling_confirmation(const document::PartDocument& source,
        const std::vector<kernel::BodyResult>& source_cache,
        const document::PartDocument& valid,
        const std::vector<kernel::BodyResult>& valid_cache,
        const document::HistoryContainer& groove,const std::string& body) {
    kernel::OcctKernel engine;
    for(bool edit:{false,true}) {
        workspace::Workspace live;live.add_part(edit?valid:source,edit?valid_cache:source_cache);
        const auto id=source.document_id;auto& session=live.open_part(id)->session;
        auto pending=groove;pending.mech_groove.depth+=.1;
        const auto before=session.document().serialized();const auto revision=session.revision();
        workspace::ModelingConfirmation confirmation;unsigned executions{};
        const auto submit=[&](bool expect_failure) {
            bool inject=true,rejected=false;
            workspace::CalculationExecutionScope fault([&](auto run) {
                ++executions;
                if(inject){inject=false;throw workspace::PartReferenceConvergenceError();}
                run();
            });
            workspace::ModelingConfirmationAttempt attempt(confirmation,live,id);
            try {static_cast<void>(workspace::commit_mech_groove(live,engine,id,pending));}
            catch(const std::exception&){rejected=true;}
            check(rejected==expect_failure&&attempt.failed()==expect_failure,
                "Settling exception bypassed the shared two-OK acknowledgement");
        };
        submit(true);
        check(session.document().serialized()==before&&session.revision()==revision,
            "Failed settling changed the live document");
        pending.mech_groove.width+=.1;submit(true);
        session.update_calculated_boundaries(session.calculated_boundaries());submit(true);
        confirmation.clear();submit(true);
        const auto calls=kernel::body_calculation_count.load();const auto runs=executions;
        submit(false);
        check(kernel::body_calculation_count.load()==calls&&executions==runs,
            "Acknowledged settling failure repeated calculation");
        check(session.revision()==revision+1&&session.document().reference_errors.contains(groove.id)&&
            session.calculated_boundaries().back().calculation_errors.contains(groove.id),
            "Settling failure did not persist as one unresolved transaction");
        const auto saved=*session.document().find_container(groove.id);
        check(saved.placement==groove.placement,"Settling failure moved the retained Groove frame");
        GProp_GProps properties;
        BRepGProp::VolumeProperties(kernel::read_calculated_body_shape(
            session.calculated_boundaries().back().body_outputs.at(body)),properties);
        near(properties.Mass(),volume(source_cache,body),"Failed settling published pending cut material");
        QTemporaryDir dir("build/groove-settling-XXXXXX");check(dir.isValid(),"Settling fixture directory failed");
        const auto file=std::filesystem::path(dir.path().toStdString())/"unresolved.prtz";
        session.document().save(file,session.calculated_boundaries());
        std::vector<kernel::BodyResult> reopened_cache;
        auto reopened=document::PartDocument::load(file,&reopened_cache);
        check(reopened.find_container(groove.id)->placement==saved.placement&&
            reopened.reference_errors.contains(groove.id)&&reopened_cache.back().calculation_errors.contains(groove.id),
            "Native reopen lost unresolved settling state or its frame");
        for(int repeat=0;repeat<2;++repeat) {
            check(session.undo(),"Settling failure Undo failed");
            check(session.redo()&&session.document().find_container(groove.id)->placement==saved.placement,
                "Settling failure Redo lost its frame");
        }
        auto repaired=workspace::calculate_part_with_resolved_references(engine,reopened,&reopened_cache);
        check(reopened.reference_errors.empty()&&repaired.back().calculation_errors.empty(),
            "Explicit regeneration did not retry the acknowledged settling failure");
        near(volume(repaired,body),volume(source_cache,body)-removed(saved.mech_groove),
            "Repaired settling failure produced incorrect Groove material");
    }
}
