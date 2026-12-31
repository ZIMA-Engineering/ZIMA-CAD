#pragma once
#include <QString>
#include <QUrl>

namespace zima::browser {
inline QString official_url() {
    return QStringLiteral("https://zima-cad.org");
}
inline QString default_home() {
    return official_url() + QStringLiteral("/0500-support/");
}
inline bool allowed_url(const QUrl& url) {
    return url.isValid() && !url.host().isEmpty() && url.userInfo().isEmpty()
        && (url.scheme() == "http" || url.scheme() == "https");
}
struct Preferences {
    QString home{default_home()};
    QString language{QStringLiteral("en")};
    bool open_on_start{};
    bool ask_download_path{};
    bool block_third_party_cookies{true};
    bool save_passwords{true};
    bool autofill_passwords{true};
};
inline QUrl home_url(const Preferences& preferences) {
    if(preferences.home.isEmpty())return QUrl(QStringLiteral("about:blank"));
    if(preferences.home!=default_home())return QUrl(preferences.home);
    const auto& language=preferences.language;
    const bool supported=language=="cs"||language=="en"||language=="de"||language=="fr"||language=="ru"||language=="pl"||language=="it"
        ||language=="es"||language=="pt"||language=="zh"||language=="ja"||language=="ar"||language=="fa"||language=="he"||language=="tr"||language=="hi";
    return QUrl(default_home()+"0000-index/index_"+(supported?language:QStringLiteral("en"))+".html");
}
}
