#include <zima/workspace/file_rename_operations.hpp>
#include <zima/workspace/frame_source_stamp.hpp>
#include <openssl/evp.h>
#include <array>
#include <memory>

#include <zima/workspace/native_documents.hpp>
#include <zima/workspace/family_operations.hpp>
#include <zima/document/file_path.hpp>
#include <algorithm>
#include <cctype>
#include <fstream>
#include <nlohmann/json.hpp>
#include <map>
#include <set>
#include <type_traits>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace zima::workspace::frame {
std::string source_stamp(const std::filesystem::path& path){
    std::ifstream input(path,std::ios::binary);
    std::unique_ptr<EVP_MD_CTX,decltype(&EVP_MD_CTX_free)> hash(EVP_MD_CTX_new(),EVP_MD_CTX_free);
    if(!input||!hash||EVP_DigestInit_ex(hash.get(),EVP_sha256(),nullptr)!=1)return {};
    std::array<char,32768> data;
    while(input){
        input.read(data.data(),data.size());
        if(EVP_DigestUpdate(hash.get(),data.data(),input.gcount())!=1)return {};
    }
    unsigned char bytes[EVP_MAX_MD_SIZE];
    unsigned size=0;
    if(input.bad()||!input.eof()||EVP_DigestFinal_ex(hash.get(),bytes,&size)!=1)return {};
    constexpr char digits[]="0123456789abcdef";
    std::string hex;
    hex.reserve(2*size);
    for(unsigned i=0;i<size;++i){hex+=digits[bytes[i]>>4];hex+=digits[bytes[i]&15];}
    return hex;
}
} // namespace zima::workspace::frame

namespace zima::workspace {
namespace fs = std::filesystem;
namespace {
fs::path normalized_path(const fs::path& path) { return path.empty() ? path : fs::absolute(path).lexically_normal(); }
std::string extension(const fs::path& path) {
    auto result = document::path_to_utf8(path.extension());
    std::ranges::transform(result, result.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return result;
}
bool regular(const fs::path& path) { return fs::is_regular_file(fs::symlink_status(path)); }
bool batch_document(const fs::path& path) {
    const auto ext = extension(path);
    return ext == ".prtz" || ext == ".asmz" || ext == ".drwz" || ext == ".toolz";
}
bool inside(const fs::path& root, const fs::path& path) {
    const auto relative = path.lexically_relative(root);
    if (relative.empty() || *relative.begin() == ".." || *relative.begin() == ".") return false;
    for (const auto& segment : path.parent_path()) {
        auto value = document::path_to_utf8(segment);
        std::ranges::transform(value,value.begin(),[](unsigned char c){ return char(std::tolower(c)); });
        if (value == "0000-index" || value == ".zima-revisions" || value.starts_with(".zima-rename-")) return false;
    }
    return true;
}
bool linked_entry(const fs::path& path) {
#ifdef _WIN32
    const auto attributes = GetFileAttributesW(path.c_str());
    if (attributes == INVALID_FILE_ATTRIBUTES) throw FileRenameError("file_io_error", "Cannot inspect file attributes.");
    return (attributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
#else
    return fs::is_symlink(fs::symlink_status(path));
#endif
}
struct DestinationOrder {
    bool operator()(const fs::path& a, const fs::path& b) const {
#ifdef _WIN32
        return CompareStringOrdinal(a.c_str(),-1,b.c_str(),-1,TRUE) == CSTR_LESS_THAN;
#else
        return a < b;
#endif
    }
};
template<class T> const auto& model(const T& value) {
    if constexpr (std::is_same_v<T, DrawingState>) return value.document();
    else return value.session.document();
}
template<class T> const auto& session(const T& value) {
    if constexpr (std::is_same_v<T, DrawingState>) return value;
    else return value.session;
}
struct Receipt {
    std::string id;
    fs::path path;
    std::shared_ptr<const int> identity;
    std::uint64_t revision{}, generation{}, allocations{};
    std::size_t kind{};
    std::string drawing_source_id;
    bool operator==(const Receipt&) const = default;
};
std::vector<Receipt> receipts(const Workspace& live) {
    std::vector<Receipt> result;
    for (const auto& state : live.documents()) std::visit([&](const auto& value) {
        const auto source_id = [&]() -> std::string {
            if constexpr (std::is_same_v<std::decay_t<decltype(value)>, DrawingState>)
                return value.document().source_document_id;
            else return {};
        }();
        result.push_back({model(value).document_id, normalized_path(value.path), value.runtime_identity,
            session(value).revision(), session(value).data_generation(),
            model(value).dimension_identifiers.allocation_count(), state.index(), source_id});
    }, state);
    return result;
}
struct Stamp {
    fs::path path;
    std::uintmax_t size;
    fs::file_time_type modified;
    bool operator==(const Stamp&) const = default;
};
Stamp stamp(const fs::path& path) {
    if (!regular(path)) throw FileRenameError("file_not_found", "A native rename input is missing or is not a regular file.");
    return {path, fs::file_size(path), fs::last_write_time(path)};
}

}
struct FileRenameJob::Impl {
    std::function<std::string(const fs::path&)> write_error;
    void check_library(const fs::path& path) const {
        if(write_error)if(const auto error=write_error(path);!error.empty())
            throw FileRenameError("protected_dependency",error.c_str());
    }
    BatchRenameRequest batch;
    std::set<fs::path, DestinationOrder> moving;
    void require_writable(const fs::path& p) const {
        if (!inside(batch.root,p) || !batch.writable(p))
            throw FileRenameError("protected_dependency", "A dependency is outside the writable project.");
    }
    void plan_batch();
    std::string id, token;
    fs::path from, to;
    std::vector<Receipt> open;
    std::vector<document::FileRelocation> moves;
    std::vector<Stamp> observed;
    std::vector<fs::path> candidates;
    struct File {
        fs::path source, target, staged, backup;
        bool backed_up{}, published{};
    };
    std::vector<File> files;
    void write_stage(File& file, const PreparedNativeDocument& loaded) {
        const auto dir = scratch(file.source.parent_path());
        file.staged = dir / "new" / file.target.filename();
        file.backup = dir / "original" / file.source.filename();
        loaded.write(file.staged,file.target);
        if(loaded.type()==NativeDocumentType::Part){
            for(auto& move:moves)if(move.from==file.source){
                move.previous_stamp=frame::source_stamp(file.source);
                move.staged_stamp=frame::source_stamp(file.staged);
                if(move.previous_stamp.empty()||move.staged_stamp.empty())
                    throw FileRenameError("staging_failed", "Staged native document identity does not match its source.");
            }
        }
        if (read_native_document(file.staged,{},false).id() != loaded.id())
            throw FileRenameError("staging_failed", "Staged native document identity does not match its source.");
    }
    std::map<fs::path, fs::path> directories;
    bool inspected{}, staged{}, finished{}, retain_recovery{};

    ~Impl() {
        if (retain_recovery) return;
        for (const auto& [parent, scratch] : directories) {
            // Only directories created by this exact job are eligible for cleanup.
            if (!scratch.is_absolute() || scratch.parent_path() != parent ||
                scratch.filename() != fs::path(".zima-rename-" + token)) continue;
            std::error_code error; fs::remove_all(scratch, error);
        }
    }
    fs::path scratch(const fs::path& parent) {
        if (const auto found = directories.find(parent); found != directories.end()) return found->second;
        const auto path = parent / (".zima-rename-" + token);
        if (!path.is_absolute() || path.parent_path() != parent || !fs::create_directory(path))
            throw FileRenameError("staging_failed", "Cannot create a private native rename staging directory.");
        directories.emplace(parent, path);
        fs::create_directory(path / "new"); fs::create_directory(path / "original");
        return path;
    }
    std::vector<fs::path> inputs() const {
        std::set<fs::path> paths{from};
        if (!batch.root.empty()) {
            for (fs::recursive_directory_iterator it(batch.root), end; it != end; ++it) {
                const auto& p = it->path();
                if (linked_entry(p)) {
                    it.disable_recursion_pending();
                    if (batch_document(p)) throw FileRenameError("protected_dependency", "Linked project files cannot be checked.");
                    continue;
                }
                if (it->is_directory()) {
                    auto name = document::path_to_utf8(p.filename());
                    std::ranges::transform(name,name.begin(),[](unsigned char c){ return char(std::tolower(c)); });
                    if (name == "0000-index" || name == ".zima-revisions" ||
                        (directories.contains(p.parent_path()) && directories.at(p.parent_path()) == p))
                        it.disable_recursion_pending();
                    else if (name.starts_with(".zima-rename-"))
                        throw FileRenameError("pending_rename", "Review the previous rename recovery directory first.");
                } else if (batch_document(p) && it->is_regular_file()) paths.insert(p);
            }
        }
        for (const auto& move : moves) paths.insert(move.from);
        for (const auto& state : open)
            if (!state.path.empty() && (batch.root.empty() || batch_document(state.path)) && regular(state.path))
                paths.insert(state.path);
        std::vector<fs::path> ordered{from};
        for (const auto& path : paths) if (path != from) ordered.push_back(path);
        return ordered;
    }
    void destination_available(const fs::path& target,const fs::path& source) const {
        if (!batch.root.empty() && moving.contains(target)) {
            if (!regular(target) && fs::exists(fs::symlink_status(target)))
                throw FileRenameError("destination_exists", "The native rename destination already exists.");
            return; // A permutation. All originals are moved aside before publication.
        }
        if (!batch.root.empty() && fs::is_symlink(fs::symlink_status(target)))
            throw FileRenameError("destination_exists", "The native rename destination already exists.");
        bool same_spelling=false;
#ifdef _WIN32
        same_spelling=CompareStringOrdinal(target.c_str(),-1,source.c_str(),-1,TRUE)==CSTR_EQUAL;
#endif
        // The transaction stages originals away before publication, so a
        // case-only rename is safe on a case-insensitive filesystem. A hard
        // link with another spelling is still a genuine occupied destination.
        if (fs::exists(target)&&!(same_spelling&&fs::equivalent(target,source)))
            throw FileRenameError("destination_exists", "The native rename destination already exists.");
        for (const auto& state : open) if (state.path == target&&state.path!=source)
            throw FileRenameError("destination_open", "Another open document already uses the native rename destination.");
    }
};
FileRenameJob::FileRenameJob(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}
FileRenameJob::FileRenameJob(FileRenameJob&&) noexcept = default;
FileRenameJob& FileRenameJob::operator=(FileRenameJob&&) noexcept = default;
FileRenameJob::~FileRenameJob() = default;

FileRenameJob prepare_document_file_rename(const Workspace& live, const std::string& id,
        const std::string& filename, const fs::path& working_directory,
        const std::function<std::string(const std::string&)>& normalize_name) {
    const auto* state = live.find(id);
    if (!state) throw FileRenameError("document_not_found", "The document is not open.");
    if(family_owner(live,id)!=id)
        throw FileRenameError("family_instance", "Rename the family variant through its name, not its owning native file.");
    if (filename.empty() || filename == "." || filename == ".." || filename.back() == '.' || filename.back() == ' ' ||
        filename.find_first_of("\\/:*?\"<>|") != std::string::npos ||
        std::ranges::any_of(filename, [](unsigned char c) { return c < 32; }))
        throw FileRenameError("invalid_filename", "Enter a filename without directories or forbidden characters.");
    auto impl = std::make_unique<FileRenameJob::Impl>();
    impl->write_error=live.part_write_error;
    impl->id = id; impl->open = receipts(live);
    static_cast<void>(working_directory);
    impl->from = std::visit([](const auto& value) { return normalized_path(value.path); }, *state);
    if (impl->from.empty()) throw FileRenameError("path_required", "The document has no saved native file.");
    if (static_cast<std::size_t>(native_document_type(impl->from)) != state->index())
        throw FileRenameError("document_type_mismatch", "Document type does not match target path");
    static_cast<void>(stamp(impl->from));
    auto name = fs::u8path(filename);
    if (name.extension().empty()) name += impl->from.extension();
    if (extension(name) != extension(impl->from))
        throw FileRenameError("document_type_mismatch", "Renaming a native file must preserve its document extension.");
    if (assembly::is_skeleton_file(impl->from) && !assembly::is_skeleton_file(name))
        name = fs::u8path(document::path_to_utf8(name.stem()) + "_skeleton" + document::path_to_utf8(name.extension()));
    if(normalize_name)name=fs::u8path(normalize_name(document::path_to_utf8(name)));
    impl->to = impl->from.parent_path() / name;
    impl->check_library(impl->from);
    impl->check_library(impl->to);
    if(const auto* drawing=live.open_drawing(id);drawing&&impl->to!=impl->from&&
            !drawing->document().source_document_id.empty()) {
        const auto& source=drawing->document();
        if(source.source_document_id.find(":family:")!=std::string::npos)
            throw FileRenameError("family_instance", "Rename the family variant through its name, not its owning native file.");
        if(source.source_path.empty())throw FileRenameError("path_required", "The document has no saved native file.");
        const auto from=(source.source_path.is_absolute()?source.source_path:impl->from.parent_path()/source.source_path).lexically_normal();
        if(native_document_type(from)==NativeDocumentType::Drawing)
            throw FileRenameError("document_type_mismatch", "Document type does not match target path");
        auto target=from.parent_path()/impl->to.stem();target+=from.extension();
        if(assembly::is_skeleton_file(from)&&!assembly::is_skeleton_file(target)) {
            impl->to=impl->to.parent_path()/fs::u8path(document::path_to_utf8(impl->to.stem())+"_skeleton"+document::path_to_utf8(impl->to.extension()));
            target=from.parent_path()/impl->to.stem();target+=from.extension();
        }
        static_cast<void>(stamp(from));
        if(target!=from)impl->destination_available(target,from);
        impl->moves.push_back({source.source_document_id,from,target});
    }
    for (const auto& open_state : live.documents()) if (const auto* owner = std::get_if<AssemblyState>(&open_state)) {
        const auto count = std::ranges::count_if(owner->session.document().components, [&](const auto& component) {
            auto target=component.source_document_id==id?impl->to:component.source_path;
            for(const auto& move:impl->moves)if(move.document_id==component.source_document_id)target=move.to;
            return !component.derived_copy && component.source_kind == assembly::ComponentSourceKind::Part &&
                assembly::is_skeleton_file(target);
        });
        if (count > 1) throw FileRenameError("duplicate_skeleton", "An Assembly can contain only one Skeleton.");
    }
    if (impl->to != impl->from) impl->destination_available(impl->to,impl->from);
    impl->token = document::PartDocument::create_default().document_id;
    impl->moves.push_back({id, impl->from, impl->to});
    return FileRenameJob(std::move(impl));
}
FileRenameJob prepare_batch_file_rename(const Workspace& live, BatchRenameRequest request) {
    if (request.root.empty() || !request.writable || request.files.empty())
        throw FileRenameError("invalid_batch", "Incomplete rename request.");
    auto impl = std::make_unique<FileRenameJob::Impl>();
    impl->write_error=live.part_write_error;
    impl->open = receipts(live);
    impl->batch = std::move(request);
    impl->token = document::PartDocument::create_default().document_id;
    return FileRenameJob(std::move(impl));
}

void FileRenameJob::Impl::plan_batch() {
    batch.root = normalized_path(batch.root);
    if (!fs::is_directory(batch.root) || linked_entry(batch.root) || fs::canonical(batch.root) != batch.root)
        throw FileRenameError("protected_dependency", "Invalid project directory.");
    std::map<fs::path,fs::path,DestinationOrder> targets;
    std::map<fs::path,fs::path,DestinationOrder> destinations;
    std::set<std::string> ids;
    for (const auto& entry : batch.files) {
        const auto src = normalized_path(entry.from), dst = normalized_path(entry.to);
        const auto name = document::path_to_utf8(dst.stem());
        auto device = name.substr(0,name.find('.'));
        std::ranges::transform(device,device.begin(),[](unsigned char c){return char(std::toupper(c));});
        if (!batch_document(src) || src.extension() != dst.extension() || src.parent_path() != dst.parent_path() ||
            device=="CON" || device=="NUL" || device=="AUX" || device=="PRN" ||
            (device.size()==4 && (device.starts_with("COM") || device.starts_with("LPT")) &&
                device.back()>='1' && device.back()<='9') ||
            name.empty() || name.back() == '.' || name.back() == ' ' || name.find_first_of("\\/:*?\"<>|") != std::string::npos ||
            std::ranges::any_of(name, [](unsigned char c){ return c < 32; }) ||
            assembly::is_skeleton_file(src) != assembly::is_skeleton_file(dst))
            throw FileRenameError("invalid_filename", "Invalid batch filename or document type.");
        require_writable(src);
        if (!regular(src) || linked_entry(src) || fs::canonical(src) != src || fs::hard_link_count(src) != 1)
            throw FileRenameError("protected_dependency", "Linked project files cannot be renamed.");
        if (!targets.emplace(src,dst).second || !destinations.emplace(dst,src).second)
            throw FileRenameError("destination_exists", "The native rename destination already exists.");
        if (src != dst) moving.insert(src);
    }
    if (moving.empty()) throw FileRenameError("invalid_batch", "No files would change.");
    const auto final_source=[&](const fs::path& at) -> fs::path {
        if(const auto found=destinations.find(at);found!=destinations.end())return found->second;
        if(moving.contains(at)||!regular(at))return {};
        return at;
    };
    // Validate companions by document identity. An unrelated drawing with the
    // same stem must never be silently assigned to another model.
    for (const auto& [src,dst] : targets) {
        if (src == dst) continue;
        const auto before = stamp(src);
        const auto loaded = read_native_document(src,{},false);
        if (!ids.insert(loaded.id()).second)
            throw FileRenameError("duplicate_document_identity", "Different native files have the renamed document identity.");
        for (const auto& state : open)
            if (state.id == loaded.id() && state.path != src)
                throw FileRenameError("duplicate_document_identity", "Different native files have the renamed document identity.");
        if (loaded.type() == NativeDocumentType::Drawing) {
            for(const auto* suffix:{".prtz",".asmz",".toolz"}){
                auto sibling=dst;sibling.replace_extension(suffix);
                const auto model=final_source(sibling);
                if(!model.empty()&&!loaded.is_drawing_for(read_native_document(model,{},false).id()))
                    throw FileRenameError("drawing_pair","The drawing and model must match.");
            }
        } else {
            auto drawing = src; drawing.replace_extension(".drwz");
            if (regular(drawing)) {
                const auto pair = targets.find(drawing);
                if (pair == targets.end() || pair->second.stem() != dst.stem() ||
                    !read_native_document(drawing,{},false).is_drawing_for(loaded.id()))
                    throw FileRenameError("drawing_pair", "The drawing and model must match.");
            }
            auto next=dst;next.replace_extension(".drwz");
            const auto future=final_source(next);
            if(!future.empty()&&!read_native_document(future,{},false).is_drawing_for(loaded.id()))
                throw FileRenameError("drawing_pair","The drawing and model must match.");
        }
        if (stamp(src) != before) throw FileRenameError("stale_file", "The file changed during the scan.");
        observed.push_back(before);
        destination_available(dst,src);
        moves.push_back({loaded.id(),src,dst});
    }
    id = moves.front().document_id; from = moves.front().from; to = moves.front().to;
}

std::vector<RenamePath> FileRenameJob::preview() const {
    std::vector<RenamePath> result;
    if (impl_->inspected || impl_->staged) for (const auto& file : impl_->files) result.push_back({file.source,file.target});
    return result;
}
void FileRenameJob::inspect() { prepare_files(true); }
void FileRenameJob::stage() {
    if (!impl_->batch.root.empty() && !impl_->inspected) inspect();
    prepare_files(false);
}
void FileRenameJob::prepare_files(bool preview_only) {
    auto& job = *impl_;
    if (job.staged || job.finished || !job.directories.empty())
        throw FileRenameError("invalid_operation_state", "Native rename staging can run only once.");
    if (preview_only && (job.batch.root.empty() || job.inspected))
        throw FileRenameError("invalid_operation_state", "Only a new batch can be inspected.");
    if (job.inspected) {
        for (const auto& before : job.observed) if (stamp(before.path) != before)
            throw FileRenameError("stale_file", "A native rename input changed during staging.");
        if (job.inputs() != job.candidates)
            throw FileRenameError("stale_file", "The set of native dependency files changed during staging.");
        for (const auto& move : job.moves) job.destination_available(move.to,move.from);
        std::stable_partition(job.files.begin(),job.files.end(),[](const auto& file){return extension(file.source)==".prtz";});
        for (auto& file : job.files) {
            job.require_writable(file.source);
            auto loaded = read_native_document(file.source,{},false);
            loaded.rebase_native_files(job.moves);
            job.write_stage(file,loaded);
        }
        job.staged = true;
        return;
    }
    if (!job.batch.root.empty()) job.plan_batch();
    if (job.from == job.to) { job.staged = true; return; }
    // The same-name Drawing follows its Part/Assembly even when closed.
    if (job.batch.root.empty() && native_document_type(job.from) != NativeDocumentType::Drawing) {
        auto companion = job.from; companion.replace_extension(".drwz");
        if (regular(companion)) {
            const auto before = stamp(companion);
            auto drawing = read_native_document(companion);
            if (stamp(companion) != before) throw FileRenameError("stale_file", "A native rename input changed during staging.");
            auto target = job.to; target.replace_extension(".drwz");
            job.destination_available(target,companion);
            job.moves.push_back({drawing.id(), companion, target});
        }
    }
    job.candidates = job.inputs();
    std::map<std::string, fs::path> identities;
    std::set<fs::path> targets;
    auto inputs=job.candidates;
    std::stable_partition(inputs.begin(),inputs.end(),[](const auto& input){return extension(input)==".prtz";});
    for (const auto& input : inputs) {
        const auto before = stamp(input);
        auto loaded = read_native_document(input,{},false);
        const auto move=std::ranges::find(job.moves,input,&document::FileRelocation::from);
        if(move!=job.moves.end()&&loaded.id()!=move->document_id)
            throw FileRenameError("stale_document", "The saved native file has a different document identity.");
        for (const auto& state : job.open)
            if (state.path == input && state.id != loaded.id())
                throw FileRenameError("stale_document", "The saved native file has a different document identity.");
        if (const auto old = identities.find(loaded.id()); old != identities.end()) {
            if (fs::equivalent(old->second, input)) { job.observed.push_back(before); continue; }
            if (std::ranges::any_of(job.moves, [&](const auto& move) { return move.document_id == loaded.id(); }))
                throw FileRenameError("duplicate_document_identity", "Different native files have the renamed document identity.");
        }
        identities.emplace(loaded.id(), input);
        const fs::path target=move==job.moves.end()?input:move->to;
        const bool changed = loaded.rebase_native_files(job.moves);
        if (stamp(input) != before) throw FileRenameError("stale_file", "A native rename input changed during staging.");
        job.observed.push_back(before);
        if (!changed && target == input) continue;
        job.check_library(input);
        job.check_library(target);
        if (!job.batch.root.empty()) {
            job.require_writable(input);
            if (fs::hard_link_count(input) != 1)
                throw FileRenameError("protected_dependency", "Linked files cannot be changed.");
        }
        if (!targets.insert(target).second)
            throw FileRenameError("destination_exists", "The native rename destination already exists.");
        job.files.push_back({input,target,{},{}});
        if (!preview_only) job.write_stage(job.files.back(),loaded);
    }
    if (job.inputs() != job.candidates)
        throw FileRenameError("stale_file", "The set of native dependency files changed during staging.");
    if (preview_only) job.inspected = true;
    else job.staged = true;
}
FileRenameResult FileRenameJob::commit(Workspace& live) {
    auto& job = *impl_;
    FileRenameResult result; result.document_id = job.id; result.from = job.from; result.to = job.to;
    const auto fail = [&](const char* code, std::string message, const fs::path& path) {
        result.code = code; result.message = std::move(message); result.failed_path = path;
        return result;
    };
    if (!job.staged || job.finished)
        return fail("invalid_operation_state", "Native rename has not been staged or has already finished.", job.from);
    if (receipts(live) != job.open)
        return fail("stale_document", "Open documents changed before native file rename.", job.from);
    if (job.from == job.to) { job.finished = true; return result; }
    for(const auto& file:job.files) {
        if(live.part_write_error)for(const auto& path:{file.source,file.target})
            if(const auto error=live.part_write_error(path);!error.empty())
                return fail("protected_dependency",error,path);
        live.reserve_file(file.source);
        live.reserve_file(file.target);
    }
    try {
        for (const auto& before : job.observed)
            if (stamp(before.path) != before)
                return fail("stale_file", "A native rename input changed before publication.", before.path);
        if (job.inputs() != job.candidates)
            return fail("stale_file", "The set of native dependency files changed before publication.", job.from);
        for (const auto& move : job.moves) job.destination_available(move.to,move.from);
        if (!job.batch.root.empty()) for (const auto& file : job.files) {
            job.require_writable(file.source);
            if (fs::canonical(file.source) != file.source || fs::hard_link_count(file.source) != 1 || linked_entry(file.source))
                return fail("stale_file", "A native rename input changed before publication.", file.source);
        }
    } catch (const FileRenameError& error) { return fail(error.code.c_str(), error.what(), job.from); }
      catch (const fs::filesystem_error& error) { return fail("file_io_error", error.what(), error.path1()); }

    // Complete allocation and all history validation before moving an original file.
    document::FileRelocationEdits edits(job.moves);
    std::vector<std::pair<fs::path*, fs::path>> path_edits;
    std::vector<PartState*> current_source_caches;
    for (auto& state : live.documents()) std::visit([&](auto& value) {
        using T = std::decay_t<decltype(value)>;
        if constexpr (std::is_same_v<T, PartState>) {
            if (value.source_geometry && value.source_generation == value.session.data_generation())
                current_source_caches.push_back(&value);
            value.session.prepare_native_file_rebase(edits);
            if(value.frame_edits)
                edits.frame_source_stamp(value.session.document().document_id,value.frame_edits->disk_stamp);
        }
        else if constexpr (std::is_same_v<T, AssemblyState>) value.session.prepare_native_file_rebase(edits, normalized_path(value.path));
        else value.prepare_native_file_rebase(edits);
        for (const auto& move : job.moves)
            if (model(value).document_id == move.document_id) path_edits.emplace_back(&value.path, move.to);
    }, state);
    // Result storage must also be allocated before publication.
    for (const auto& file : job.files) result.updated_files.push_back(file.target);
    job.finished = true;
    const fs::path* failed_path = &job.from;
    try {
        for (auto& file : job.files) {
            failed_path = &file.source;
            fs::rename(file.source, file.backup); file.backed_up = true;
        }
        for (auto& file : job.files) {
            failed_path = &file.target;
            if (job.batch.root.empty()) fs::rename(file.staged, file.target);
            else fs::create_hard_link(file.staged, file.target); // Atomic no-replace on the same volume.
            file.published = true;
        }
    } catch (const std::exception& error) {
        for (auto it = job.files.rbegin(); it != job.files.rend(); ++it) if (it->published) {
            std::error_code rollback;
            if (job.batch.root.empty()) fs::rename(it->target, it->staged, rollback);
            else if (fs::equivalent(it->target,it->staged,rollback)) fs::remove(it->target,rollback);
            else { job.retain_recovery = true; continue; }
            if (rollback) job.retain_recovery = true;
            else it->published = false;
        }
        for (auto it = job.files.rbegin(); it != job.files.rend(); ++it) if (it->backed_up) {
            std::error_code rollback;
            const bool occupied = fs::exists(it->source, rollback);
            if (occupied || rollback) job.retain_recovery = true;
            else { fs::rename(it->backup, it->source, rollback); if (rollback) job.retain_recovery = true; }
        }
        result.updated_files.clear();
        if (job.retain_recovery) {
            result.changed = true;
            for (const auto& file : job.files) if (file.published) result.updated_files.push_back(file.target);
            for (const auto& [parent, scratch] : job.directories) result.recovery_paths.push_back(scratch);
        }
        return fail(job.retain_recovery ? "file_rename_recovery_required" : "file_io_error", error.what(), *failed_path);
    }
    edits.apply();
    // Only file metadata changed. Preserve already current shared source geometry.
    for (auto* state : current_source_caches) state->source_generation = state->session.data_generation();
    for (auto& [path, target] : path_edits) path->swap(target);
    result.changed = true;
    return result;
}
} // namespace zima::workspace
