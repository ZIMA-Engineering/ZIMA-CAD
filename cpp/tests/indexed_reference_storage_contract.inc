static void indexed_reference_storage_contract() {
    using namespace zima::kernel;
    static_assert(std::random_access_iterator<FaceReferenceArray::const_iterator>);
    static_assert(std::ranges::random_access_range<const FaceReferenceArray>);
    FaceReference face{std::string("owner\0id",8),"surface:exact","32:occurrence"};
    face.surface=std::make_shared<const SurfaceGeometry>();face.measured_area=17.25;
    face.contour_surface=face.surface;face.continuation_group=std::make_shared<const std::string>("shared");
    face.sheet_owner="material";face.display_owner_id="authored";face.sheet_role=SheetFaceRole::SideA;face.sheet_thickness=2.;
    std::vector<FaceReference> oracle(128,face);
    for(unsigned field=0;field<14;++field) {
        auto value=face;
        switch(field) {
        case 0:value.owner_id+="x";break;case 1:value.semantic_key+="x";break;
        case 2:value.instance_path="another";break;case 3:value.surface=std::make_shared<const SurfaceGeometry>(*face.surface);break;
        case 4:value.measured_area.reset();break;case 5:value.surface_result=true;break;
        case 6:value.sheet_role=SheetFaceRole::SideB;break;case 7:value.sheet_thickness=3.;break;
        case 8:value.sheet_owner+="x";break;case 9:value.display_owner_id+="x";break;
        case 10:value.contour_surface.reset();break;case 11:value.continuation_group=std::make_shared<const std::string>("shared");break;
        case 12:value.measured_area=-0.;break;
        case 13:value.exact_surface=std::make_shared<const ExactSurfaceGeometry>();break;
        }
        oracle.push_back(value);oracle.push_back(value);
    }
    FaceReferenceArray refs=oracle;refs.compact();
    const auto equivalent=[&](const FaceReferenceArray& actual,const std::vector<FaceReference>& expected) {
        check(actual.size()==expected.size(),"Indexed reference count changed");
        for(std::size_t i=0;i<expected.size();++i)check(SameFaceReferenceRecord{}(actual[i],expected[i]),"Indexed storage changed complete reference metadata");
    };
    equivalent(refs,oracle);check(refs.indexed()&&refs.record_count()==15,"Distinct reference metadata was merged");
    const auto snapshot=refs;check(snapshot.storage_identity()==refs.storage_identity(),"Published reference copy did not share storage");
    refs[17].owner_id="changed";oracle[17].owner_id="changed";equivalent(refs,oracle);
    check(snapshot[17].owner_id==face.owner_id&&snapshot[18].owner_id==face.owner_id,"One triangle mutation escaped its snapshot");
    refs.compact();refs.push_back(std::as_const(refs)[0]);oracle.push_back(oracle[0]);equivalent(refs,oracle);
    refs.compact();refs.append_repeated(3,std::as_const(refs)[0]);oracle.insert(oracle.end(),3,oracle[0]);equivalent(refs,oracle);
    FaceReferenceArray emplaced;emplaced.append_repeated(2,face);
    emplaced.emplace_back(std::as_const(emplaced).front());equivalent(emplaced,std::vector<FaceReference>(3,face));
    const auto transformed_source=refs;FaceReferenceArray target;
    target.reserve_indexed(refs.size()*2);
    target.append_transformed(refs,[](auto& r){r.display_owner_id="translated";});
    auto expected=oracle;for(auto& r:expected)r.display_owner_id="translated";equivalent(target,expected);equivalent(transformed_source,oracle);
    target.transform_records([](auto& r){r.sheet_thickness+=1;});for(auto& r:expected)r.sheet_thickness+=1;equivalent(target,expected);
    target.append_transformed(target,[](auto& r){r.sheet_owner="other";});
    auto suffix=expected;for(auto& r:suffix)r.sheet_owner="other";expected.insert(expected.end(),suffix.begin(),suffix.end());equivalent(target,expected);
    // Alternate ordinary vector editing with immutable publication. Check each
    // full record independently, including erasure, insertion and source lifetime.
    for(unsigned action=0;action<120;++action) {
        target.compact();const auto before=target;
        switch(action%6) {
        case 0:target.resize(target.size()+2,face);expected.resize(expected.size()+2,face);break;
        case 1:target.erase(target.begin()+3,target.begin()+5);expected.erase(expected.begin()+3,expected.begin()+5);break;
        case 2:target.insert(target.begin()+1,3,face);expected.insert(expected.begin()+1,3,face);break;
        case 3:target.pop_back();expected.pop_back();break;
        case 4:target.at(2).semantic_key=std::to_string(action);expected.at(2).semantic_key=std::to_string(action);break;
        case 5:target.assign(expected.begin(),expected.end());break;
        }
        equivalent(target,expected);check(before.indexed(),"Mutable access expanded another snapshot");
    }
    target.compact();const auto published=target;
    std::array<bool,4> good{true,true,true,true};std::vector<std::thread> readers;
    for(std::size_t n=0;n<good.size();++n)readers.emplace_back([&,n,local=published]()mutable {
        for(int pass=0;pass<40;++pass) {
            const auto stable=local;local[0].owner_id=std::to_string(n)+":"+std::to_string(pass);local.compact();
            for(std::size_t i=1;i<expected.size();++i)good[n]=good[n]&&SameFaceReferenceRecord{}(std::as_const(local)[i],expected[i]);
            good[n]=good[n]&&stable.indexed();
        }
    });
    for(auto& reader:readers)reader.join();equivalent(published,expected);
    check(std::ranges::all_of(good,[](bool ok){return ok;}),"Concurrent reference snapshots changed each other");
    FaceReferenceArray moved=std::move(target);target.clear();equivalent(moved,expected);
    std::cout<<"Indexed reference storage: exact identity and all metadata, random access, detached single-triangle edits, aliasing, repeated vector edits, transformed append, source lifetime and concurrent snapshots passed\n";
}
