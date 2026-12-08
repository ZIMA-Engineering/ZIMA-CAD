// Compare the complete native result under one and four readers. The resolver
// and ownership sinks are application-thread callbacks, never worker work.
void verify_assembly_native_reads(zima::kernel::OcctKernel& kernel) {
    using namespace zima;using assembly::AssemblyDocument;
    namespace fs=std::filesystem;
    struct ReadThreads {
        std::optional<std::string> previous;
        static void set(const char* value) {
#ifdef _WIN32
            _putenv_s("ZIMA_NATIVE_SOURCE_READ_THREADS",value?value:"");
#else
            if(value)setenv("ZIMA_NATIVE_SOURCE_READ_THREADS",value,1);
            else unsetenv("ZIMA_NATIVE_SOURCE_READ_THREADS");
#endif
        }
        ReadThreads(){if(const auto* p=std::getenv("ZIMA_NATIVE_SOURCE_READ_THREADS"))previous=p;}
        ~ReadThreads(){set(previous?previous->c_str():nullptr);}
    } restore;
    auto root=AssemblyDocument::create_default();
    const auto directory=fs::temp_directory_path()/("zima-native-reads-"+root.document_id);
    require(fs::create_directory(directory),"Native read fixture directory already exists");
    struct Cleanup {fs::path path;~Cleanup(){std::error_code e;fs::remove_all(path,e);}} cleanup{directory};
    auto part=document::PartDocument::create_default();
    auto sketch=sketcher::Sketch::create_default();
    static_cast<void>(sketch.add_rectangle(0,0,10,20));
    auto feature=document::PartDocument::create_extrusion_container(sketch.id);
    sketch.owner_container_id=feature.id;feature.extrusion.height=30;
    part.sketches.push_back(sketch);part.history.push_back(feature);
    const auto boundaries=kernel.evaluate_history(part.kernel_operations());
    const auto geometry=document::component_source(part,boundaries);
    std::vector<assembly::PartOccurrence> parts;
    for(int i=0;i<12;++i) {
        part.document_id="native-reader-source-"+std::to_string(i);
        const auto file=directory/(std::to_string(i)+".prtz");
        part.save(file,boundaries);
        auto occurrence=AssemblyDocument::create_part_occurrence("Source",part.document_id,file,geometry);
        occurrence.placement={i*40.,3.,5.,12.,-19.,i*7.};parts.push_back(occurrence);
    }
    // A corrupt saved source must not override its current open document.
    {std::ofstream stale(parts[2].source_path);stale<<"stale native bytes";}
    auto nested=AssemblyDocument::create_default();nested.components={parts[0],parts[7]};
    const auto nested_path=directory/"nested.asmz";nested.save(nested_path);
    root.components={parts[0],parts[1],parts[2],parts[3],
        AssemblyDocument::create_assembly_occurrence("Nested",nested.document_id,nested_path,nested),
        parts[4],parts[5],parts[6],parts[7],parts[8],parts[9],parts[10],parts[11]};
    auto repeated=parts[0];repeated.occurrence_id="repeated-native-source";
    root.components.push_back(repeated);
    auto missing=parts[1];missing.occurrence_id="missing-native-source";
    missing.source_path=directory/"missing.prtz";missing.source_document_id="missing-source";
    root.components.push_back(missing);
    const auto path=directory/"root.asmz";root.save(path);
    const auto caller=std::this_thread::get_id();
    std::vector<std::string> expected_sinks,expected_resolvers;
    std::optional<AssemblyDocument> serial;
    for(const char* threads:{"1","4"}) {
        ReadThreads::set(threads);
        std::vector<std::string> sinks,resolvers;
        document::NativeReadCapture capture;
        document::NativeReadCapture::Scope capture_scope(capture);
        auto loaded=AssemblyDocument::load(path,[&](auto& source) {
            require(std::this_thread::get_id()==caller,"Native reader called live resolver on a worker");
            resolvers.push_back(source.source_document_id);
            if(source.source_document_id!=parts[2].source_document_id)return false;
            source.calculated_source=geometry;source.source_name="Current unsaved Part";
            return true;
        },true,[&](auto retained) {
            require(std::this_thread::get_id()==caller,"Native reader called Part sink on a worker");
            require(retained.native_cache&&!retained.boundaries.empty(),"Native reader lost retained native cache");
            sinks.push_back(retained.document.document_id);
        },[&](auto retained) {
            require(std::this_thread::get_id()==caller,"Native reader called Assembly sink on a worker");
            sinks.push_back(retained.document.document_id);
        });
        require(loaded.components[2].source_name=="Current unsaved Part"&&
                loaded.components.back().source_missing,"Native hydration lost live authority or missing source state");
        require(loaded.components.front().calculated_source.shares_with(loaded.components[loaded.components.size()-2].calculated_source),
            "Native hydration duplicated repeated Part geometry");
        require(capture.unchanged(),"Native hydration modified source files");
        if(!serial) {
            expected_sinks=sinks;expected_resolvers=resolvers;serial=std::move(loaded);
        } else {
            require(sinks==expected_sinks&&resolvers==expected_resolvers,
                "Parallel native hydration changed callback order or source count");
            require(loaded.serialized()==serial->serialized(),"Parallel native hydration changed authored data");
            kernel::BodyResult actual,expected;
            actual.mesh=loaded.build_drawing_scene();expected.mesh=serial->build_drawing_scene();
            require(document::serialize_body_result(actual)==document::serialize_body_result(expected),
                "Parallel native hydration changed exact geometry, references, transforms or presentation");
            {std::ofstream changed(parts[7].source_path,std::ios::app);changed<<'\n';}
            require(!capture.unchanged(),"Parallel native hydration escaped native read invalidation");
        }
    }
    // Read failures are consumed in component order even when later jobs finish
    // first. No worker may outlive hydration's captured state on an exception.
    auto invalid=root;invalid.components={parts[0],parts[1],parts[2]};
    invalid.components[1].source_document_id="wrong-native-identity";
    bool rejected=false;
    try {invalid.hydrate_sources(path);}catch(const std::runtime_error& error) {
        rejected=std::string(error.what()).find("Part source document identity mismatch")!=std::string::npos;
    }
    require(rejected,"Parallel native reads lost deterministic first-error reporting");
    std::cout<<"Native source reads: serial/parallel exact scenes, live authority, sharing, missing sources, callback order and read capture passed\n";
}
