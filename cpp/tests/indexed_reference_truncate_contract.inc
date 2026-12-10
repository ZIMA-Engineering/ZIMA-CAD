namespace indexed_reference_truncate_contract {
static void verify() {
    using namespace zima::kernel;
    for(bool indexed:{false,true})for(bool reader:{false,true}) {
        FaceReference material{"material","face","occurrence"};
        material.sheet_role=SheetFaceRole::SideA;material.sheet_thickness=2.5;
        FaceReference annotation{"datum","plane","occurrence"};
        FaceReferenceArray values(32768,material);
        values.push_back(annotation);values.push_back(annotation);
        if(indexed)values.compact();
        const auto retained=reader?values:FaceReferenceArray{};
        const auto original_identity=values.storage_identity();
        values.truncate(values.size());
        require(values.storage_identity()==original_identity&&values.indexed()==indexed,
            "Unchanged reference prefix detached or expanded storage");
        values.truncate(32768);
        require(values.size()==32768&&values.indexed()==indexed,
            "Reference suffix removal expanded material records");
        require(std::ranges::all_of(std::as_const(values),[&](const auto& value) {
            return SameFaceReferenceRecord{}(material,value);
        }),"Reference suffix removal changed surviving metadata");
        if(reader)require(retained.size()==32770&&SameFaceReferenceRecord{}(retained.back(),annotation),
            "Reference suffix removal changed a retained snapshot");
        // A long editing session must not accumulate discarded exact records.
        values.compact();
        for(int step=0;step<256;++step) {
            auto changed=annotation;changed.semantic_key=std::to_string(step);
            values.append_repeated(3,std::move(changed));values.truncate(32768);
            require(values.record_count()==1,"Removed annotation records accumulated across edits");
        }
        values.append_repeated(3,annotation);
        values.truncate(32769);
        require(values.indexed()&&values.size()==32769&&SameFaceReferenceRecord{}(std::as_const(values).back(),annotation),
            "Repeated reference suffix replacement changed its order");
        const auto checkpoint=values;
        values[0].sheet_role=SheetFaceRole::SideB;
        require(SameFaceReferenceRecord{}(checkpoint[0],material)&&
                SameFaceReferenceRecord{}(std::as_const(values)[1],material),
            "Editing a surviving reference changed another record or snapshot");
        const auto before=values.size();
        bool rejected=false;
        try{values.truncate(before+1);}catch(const std::out_of_range&){rejected=true;}
        require(rejected&&values.size()==before,"Reference truncation accepted growth");
        values.truncate(0);
        require(values.empty()&&checkpoint.size()==32769,
            "Clearing a reference prefix changed its retained snapshot");
    }
}
}
