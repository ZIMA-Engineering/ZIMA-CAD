#pragma once
#include <zima/document/file_path.hpp>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <optional>
#include <string>

namespace zima::document {
// An explicit, short-lived read transaction can retain the native bytes it
// consumed. Reuse checks bytes, including missing files, never timestamps alone.
class NativeReadCapture {
    std::map<std::filesystem::path,std::optional<std::string>> files_;
    static std::optional<std::string> read(const std::filesystem::path& path) {
        std::ifstream file(native_file_io_path(path),std::ios::binary|std::ios::ate);
        if(!file)return std::nullopt;
        const auto size=file.tellg();if(size<0)return std::nullopt;
        std::string bytes(static_cast<std::size_t>(size),'\0');file.seekg(0);
        if(!file.read(bytes.data(),static_cast<std::streamsize>(bytes.size())))return std::nullopt;
        return bytes;
    }
public:
    class Scope {
        friend class NativeReadCapture;
        NativeReadCapture& capture_;
        Scope* previous_;
        inline static thread_local Scope* active_{};
    public:
        explicit Scope(NativeReadCapture& capture):capture_(capture),previous_(active_){active_=this;}
        ~Scope(){active_=previous_;}
        Scope(const Scope&)=delete;
        Scope& operator=(const Scope&)=delete;
    };
    static void observe(const std::filesystem::path& path) {
        if(!Scope::active_||path.empty())return;
        const auto key=std::filesystem::absolute(path).lexically_normal();
        bool read_once=false;std::optional<std::string> bytes;
        for(auto* scope=Scope::active_;scope;scope=scope->previous_) {
            if(scope->capture_.files_.contains(key))continue;
            if(!read_once){bytes=read(key);read_once=true;}
            scope->capture_.files_.emplace(key,bytes);
        }
    }
    // A validated native cache retains the same dependency evidence as a fresh
    // load. Nested captures must also reach the outer projection transaction.
    static void retain(const NativeReadCapture& capture) {
        for(auto* scope=Scope::active_;scope;scope=scope->previous_)
            scope->capture_.files_.insert(capture.files_.begin(),capture.files_.end());
    }
    // Split a hydration transaction by native file. Family variants of the
    // same file must each retain the bytes seen before that file was opened.
    std::shared_ptr<const NativeReadCapture> for_file(const std::filesystem::path& path) const {
        const auto row=files_.find(std::filesystem::absolute(path).lexically_normal());
        if(row==files_.end()||!row->second)return {};
        auto result=std::make_shared<NativeReadCapture>();
        result->files_.insert(*row);
        return result;
    }
    bool unchanged() const {
        for(const auto& [path,bytes]:files_)if(read(path)!=bytes)return false;
        return true;
    }
    bool contains(const std::filesystem::path& path) const {
        return !path.empty()&&files_.contains(std::filesystem::absolute(path).lexically_normal());
    }
};
}
