void verify_start_drawings(const std::filesystem::path& directory,const std::filesystem::path& templates) {
    using namespace zima;
    for(const auto* locale:{"cs","en","de","fr","ru"}) {
        workspace::NativeTemplateSettings settings;settings.directory=templates;
        settings.drawing_template=std::string("START_DRAWING_")+locale+".drwz";
        const auto source=templates/settings.drawing_template;
        const auto before=bytes(source);
        auto first=workspace::drawing_from_template(settings);
        auto second=workspace::drawing_from_template(settings);
        const auto original=drawing::DrawingDocument::load(source);
        require(first.document_id!=second.document_id&&first.document_id!=original.document_id,
            "New Drawings reused a template document identity");
        const auto& sheet=first.sheets.front();
        require(sheet.title_block_locale==locale&&!sheet.title_block_images.empty()&&
            !sheet.frame_definition.empty()&&!sheet.title_block_definition.empty(),
            "Start Drawing lost embedded library definitions or language");
        auto format=workspace::sheet_settings(sheet);format.format=drawing::SheetFormat::A3;
        const auto sheet_id=second.sheets.front().id;
        require(workspace::set_drawing_sheet(second,sheet_id,format),
            "Factory A4 sheet could not switch to A3");
        const auto& resized=second.sheets.front();
        require(resized.width_mm()==420&&resized.height_mm()==297&&resized.frame_variant=="ze-frame-variant-A3"&&
            !resized.frame_lines.empty()&&resized.title_block_locale==locale&&resized.title_block_definition==sheet.title_block_definition,
            "Changing a localized factory format lost its frame or title block");
        static_cast<void>(workspace::embedded_drawing_part(resized.title_block_definition));
        if(sheet.title_block_locale=="cs") {
            // Reconstruct the two byte-exact definitions shipped inside v9
            // Drawings without keeping a second 12 MB copy of the template.
            const auto shipped=[](const std::string& definition,const char* original_fingerprint) {
                auto data=nlohmann::json::parse(definition);
                data.erase("calculated_scope");data.erase("flexibility");
                data["format_version"]=81;
                data["calculation_definition_fingerprint"]=original_fingerprint;
                return data.dump();
            };
            auto previous=first;
            auto& legacy=previous.sheets.front();
            legacy.frame_definition=shipped(sheet.frame_definition,
                "9a743bf2f36387a844cff5e4ca0045f55259c03dd5143b19f578d606c9ecc4df");
            legacy.title_block_definition=shipped(sheet.title_block_definition,
                "d63a345a8425906c83cf54e5841d55ff007ccb3b1ff7b9be42421431faf8c09c");
            const auto old_frame=legacy.frame_definition,old_title=legacy.title_block_definition;
            const auto old_id=legacy.id;
            require(workspace::set_drawing_sheet(previous,old_id,format)&&
                legacy.frame_variant==resized.frame_variant&&legacy.frame_definition==old_frame&&
                legacy.title_block_definition==old_title,"Released Drawing lost its embedded factory definitions");
            static_cast<void>(workspace::embedded_drawing_part(old_title));
            fails([&]{static_cast<void>(workspace::embedded_drawing_part(old_frame+" "));},
                  "The factory exception accepted a different legacy payload");
            fails([&]{static_cast<void>(document::PartDocument::from_serialized(nlohmann::json::parse(old_frame)));},
                  "The factory exception leaked into the standalone Part reader");
        }
        first.sheets.front().default_scale=.25;first.sheets.front().thin_line_mm=.18;
        first.sheets.front().local_parameters["custom"]=locale;
        const auto custom=directory/(std::string("custom-")+locale+".drwz");first.save(custom);
        settings.drawing_template=custom;settings.directory=directory;
        const auto copied=workspace::drawing_from_template(settings);
        require(copied.sheets.front().default_scale==.25&&copied.sheets.front().thin_line_mm==.18&&
            copied.sheets.front().local_parameters.at("custom")==locale&&
            copied.sheets.front().frame_definition==sheet.frame_definition&&
            copied.sheets.front().title_block_definition==sheet.title_block_definition,
            "Personal Start Drawing lost authored sheet settings or embedded definitions");
        const auto output=directory/(std::string("created-")+locale+".drwz");copied.save(output);
        settings.drawing_frame_template=templates.parent_path()/"formats/ZE-DRAWING-FRAME.frmz";
        settings.drawing_frame_variant="ze-frame-variant-A3";
        const auto reframed=workspace::drawing_from_template(settings);
        const auto& changed=reframed.sheets.front();
        require(changed.format==drawing::SheetFormat::A3&&changed.title_block_lines.size()==sheet.title_block_lines.size(),
            "Explicit New Drawing frame replacement failed");
        for(std::size_t i=0;i<changed.title_block_lines.size();++i) {
            const auto& a=changed.title_block_lines[i];const auto& b=sheet.title_block_lines[i];
            require(a.first.x==b.first.x&&a.first.y==b.first.y&&a.second.x==b.second.x&&a.second.y==b.second.y,
                "Changing the start frame moved the title-block right-hand anchor");
        }
        require(drawing::DrawingDocument::load(output).document_id==copied.document_id&&bytes(source)==before,
            "Creating/reopening a Drawing changed the template or its new identity");
        first.source_document_id="source";first.source_path="source.prtz";first.save(custom);
        fails([&]{static_cast<void>(workspace::drawing_from_template(settings));},
            "Start Drawing silently accepted a model dependency");
        require(!std::filesystem::exists(std::filesystem::path(custom.string()+".1")),
            "Saving a Start Drawing created a numbered backup");
    }
}
