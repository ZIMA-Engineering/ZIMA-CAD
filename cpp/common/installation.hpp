#pragma once
#include <filesystem>
#include <optional>
#include <vector>
#ifdef __APPLE__
#include <QByteArray>
#include <QStandardPaths>
#include <utility>
#endif

namespace zima::distribution {
namespace fs = std::filesystem;
struct Installation {
    fs::path root;
    fs::path runtime;
    fs::path config;
    fs::path platform_config;
};

#ifdef __APPLE__
inline fs::path macos_bundle_resources(const fs::path& executable) {
    const auto folder = fs::weakly_canonical(executable).parent_path();
    const auto contents = folder.parent_path();
    if (folder.filename() == "MacOS" && contents.filename() == "Contents"
        && contents.parent_path().extension() == ".app") return contents / "Resources";
    return {};
}

inline void configure_macos_occt_resources(const fs::path& executable) {
    const auto bundle = macos_bundle_resources(executable);
    if (bundle.empty() || !fs::is_directory(bundle / "occt")) return;
    const std::pair<const char*, const char*> variables[]{
        {"CSF_ShadersDirectory", "Shaders"}, {"CSF_XSMessage", "XSMessage"},
        {"CSF_SHMessage", "SHMessage"}, {"CSF_XSTEPDefaults", "XSTEPResource"},
        {"CSF_STEPDefaults", "XSTEPResource"}, {"CSF_IGESDefaults", "XSTEPResource"},
        {"CSF_PluginDefaults", "StdResource"}, {"CSF_StandardDefaults", "StdResource"},
        {"CSF_XCAFDefaults", "StdResource"}, {"CSF_XmlOcafResource", "XmlOcafResource"},
    };
    for (const auto& [name, directory] : variables) {
        qputenv(name, QByteArray::fromStdString((bundle / "occt" / directory).string()));
    }
}
#endif

// Only the running executable establishes installation ownership. Project/CWD
// files and environment variables cannot redirect the writable portable root.
inline std::optional<Installation> locate_installation(const fs::path& executable) {
    const auto folder = fs::weakly_canonical(executable).parent_path();
#ifdef __APPLE__
    const auto resources = macos_bundle_resources(executable);
    if (!resources.empty() && fs::is_regular_file(resources / "config/config.ini")) {
        const auto data = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
        const auto root = fs::u8path(data.toStdString()) / "ZIMA-CAD";
        return Installation{root, resources, root / "config/config.ini",
                            root / "config/macos/config.ini"};
    }
#endif
#ifdef _WIN32
    const auto runtime = folder;
    const fs::path platform = "windows";
#else
    if (folder.filename() != "bin") return {};
    const auto runtime = folder.parent_path();
    const fs::path platform = "linux";
#endif
    if (runtime.parent_path().filename() != platform) return {};
    auto root = runtime.parent_path().parent_path();
    if (root.filename() == "custom") root = root.parent_path();
    if (!fs::is_regular_file(root / "launcher.ini") ||
        !fs::is_regular_file(runtime / "version.json") ||
        !fs::is_regular_file(runtime / "config/config.ini")) return {};
    return Installation{root, runtime, root / "config/config.ini", root / "config" / platform / "config.ini"};
}
inline std::vector<fs::path> config_layers(const Installation& installed) {
    return {installed.runtime / "config/config.ini", installed.config, installed.platform_config};
}
} // namespace zima::distribution
