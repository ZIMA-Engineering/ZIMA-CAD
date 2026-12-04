#pragma once

#include <compare>
#include <concepts>
#include <functional>
#include <map>
#include <memory>
#include <ostream>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

namespace zima::kernel {

// Reference identity retains its complete authored text. Copies share an
// immutable value; assignment/clear replace only this handle. No global pool,
// numeric hash identity, document lifetime or external cache is involved.
class ReferencePath {
    std::shared_ptr<const std::string> value_;
public:
    ReferencePath() = default;
    ReferencePath(std::string value) {
        if(!value.empty())value_=std::make_shared<const std::string>(std::move(value));
    }
    ReferencePath(std::string_view value):ReferencePath(std::string(value)) {}
    ReferencePath(const char* value):ReferencePath(std::string_view(value)) {}
    [[nodiscard]] const std::string& get() const {
        static const std::string empty;
        return value_?*value_:empty;
    }
    operator const std::string&() const { return get(); }
    operator std::string_view() const { return get(); }
    [[nodiscard]] const char* data() const { return get().data(); }
    [[nodiscard]] const char* c_str() const { return get().c_str(); }
    [[nodiscard]] bool empty() const { return !value_; }
    [[nodiscard]] std::size_t size() const { return get().size(); }
    [[nodiscard]] char operator[](std::size_t i) const { return get()[i]; }
    [[nodiscard]] auto begin() const { return get().begin(); }
    [[nodiscard]] auto end() const { return get().end(); }
    [[nodiscard]] bool starts_with(std::string_view prefix) const { return get().starts_with(prefix); }
    [[nodiscard]] bool ends_with(std::string_view suffix) const { return get().ends_with(suffix); }
    [[nodiscard]] auto find(std::string_view value,std::size_t start=0) const { return get().find(value,start); }
    [[nodiscard]] auto find(char value,std::size_t start=0) const { return get().find(value,start); }
    [[nodiscard]] auto rfind(std::string_view value,std::size_t start=std::string::npos) const { return get().rfind(value,start); }
    [[nodiscard]] auto rfind(char value,std::size_t start=std::string::npos) const { return get().rfind(value,start); }
    [[nodiscard]] auto substr(std::size_t start=0,std::size_t count=std::string::npos) const { return get().substr(start,count); }
    void clear() { value_.reset(); }
    [[nodiscard]] bool shares_with(const ReferencePath& other) const { return value_==other.value_; }
    bool operator==(const ReferencePath& other) const { return shares_with(other)||get()==other.get(); }
    auto operator<=>(const ReferencePath& other) const { return get()<=>other.get(); }
    template<class Text> requires (!std::same_as<std::remove_cvref_t<Text>,ReferencePath> && std::convertible_to<const Text&,std::string_view>)
    bool operator==(const Text& other) const { return std::string_view(get())==std::string_view(other); }
    template<class Text> requires (!std::same_as<std::remove_cvref_t<Text>,ReferencePath> && std::convertible_to<const Text&,std::string_view>)
    auto operator<=>(const Text& other) const { return std::string_view(get())<=>std::string_view(other); }
    friend std::string operator+(const ReferencePath& a,const ReferencePath& b) { return a.get()+b.get(); }
    template<class Text> requires (!std::same_as<std::remove_cvref_t<Text>,ReferencePath> && std::convertible_to<const Text&,std::string_view>)
    friend std::string operator+(const Text& a,const ReferencePath& b) { return std::string(std::string_view(a))+b.get(); }
    template<class Text> requires (!std::same_as<std::remove_cvref_t<Text>,ReferencePath> && std::convertible_to<const Text&,std::string_view>)
    friend std::string operator+(const ReferencePath& a,const Text& b) { return a.get()+std::string(std::string_view(b)); }
    friend std::ostream& operator<<(std::ostream& stream,const ReferencePath& value) { return stream<<value.get(); }
};

// Keep the native representation an ordinary exact JSON string.
template<class Json> void to_json(Json& json,const ReferencePath& value) { json=value.get(); }
template<class Json> void from_json(const Json& json,ReferencePath& value) { value=ReferencePath(json.template get<std::string>()); }

// Prefixing is scoped to one occurrence publication. Equal suffixes reuse the
// same full path, including nonconsecutive repeated source occurrences.
class ReferencePathPrefix {
    std::string prefix_;
    std::map<std::string,ReferencePath,std::less<>> paths_;
    ReferencePath previous_source_,previous_result_;
    bool previous_valid_{};
public:
    explicit ReferencePathPrefix(std::string prefix):prefix_(std::move(prefix)) {}
    ReferencePath operator()(const ReferencePath& source) {
        if(previous_valid_&&source==previous_source_)return previous_result_;
        auto found=paths_.find(std::string_view(source));
        if(found==paths_.end())found=paths_.emplace(source.get(),ReferencePath(prefix_+source.get())).first;
        previous_source_=source;previous_result_=found->second;previous_valid_=true;
        return previous_result_;
    }
};

} // namespace zima::kernel

template<> struct std::hash<zima::kernel::ReferencePath> {
    std::size_t operator()(const zima::kernel::ReferencePath& value) const noexcept {
        return std::hash<std::string_view>{}(std::string_view(value));
    }
};
