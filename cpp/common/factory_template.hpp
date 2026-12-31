#pragma once
#include <filesystem>
#include <string>

namespace zima::distribution {
inline std::string start_drawing(const std::string& language,bool inches) {
    return std::string(inches?"START_DRAWING_in_":"START_DRAWING_")+language+".drwz";
}

// One complete native starter contains every language of its title family.
// A physical file at the requested path always wins, including older starters.
inline constexpr auto inch_master="START_DRAWING_in.drwz";
struct InchStarter { const char *language,*sheet,*variant; };
inline constexpr InchStarter inch_starters[]{
    {"cs","List 1","CS"},{"en","Sheet 1","EN"},{"de","Blatt 1","DE"},
    {"fr","Feuille 1","FR"},{"ru","Лист 1","RU"},{"it","Foglio 1","IT"},{"pl","Arkusz 1","PL"}
};
inline const InchStarter* inch_variant(const std::filesystem::path& requested) {
    for(const auto& item:inch_starters)
        if(requested.filename()==start_drawing(item.language,true)) {
            if(!std::filesystem::exists(requested)&&
               std::filesystem::is_regular_file(requested.parent_path()/inch_master))return &item;
            break;
        }
    return nullptr;
}

// A configured path (including an explicitly selected ISO sheet) wins.
// Fall back when a private template directory has only the old localized file.
inline std::string default_drawing(const std::filesystem::path& directory,const std::string& language,bool inches) {
    if(inches) {
        const auto requested=directory/std::filesystem::u8path(start_drawing(language,true));
        if(std::filesystem::is_regular_file(requested)||inch_variant(requested))return start_drawing(language,true);
    }
    if(!std::filesystem::is_regular_file(directory/start_drawing(language,false))&&
        (language=="es"||language=="pt"||language=="zh"||language=="ja"||language=="ar"||language=="fa"||language=="he"||language=="tr"||language=="hi"))
        return start_drawing("en",inches);
    return start_drawing(language,false);
}

// Retarget removed factory settings only when no custom file occupies that path.
inline std::filesystem::path updated_factory_template(const std::filesystem::path& directory,
        const std::filesystem::path& requested,bool inches) {
    const auto resolved=requested.is_absolute()?requested:directory/requested;
    if(std::filesystem::exists(resolved))return requested;
    const auto name=requested.filename().string();
    if(name!="START_PART.prtz"&&name!="START_ASSEMBLY.asmz"&&name!="START_SKELETON.prtz")return requested;
    const auto replacement=requested.parent_path()/
        (requested.stem().string()+(inches?"_in":"_mm")+requested.extension().string());
    if(std::filesystem::is_regular_file(replacement.is_absolute()?replacement:directory/replacement))return replacement;
    return requested;
}
}
