// SPDX-License-Identifier: GPL-3.0-or-later
// Explicit offline calculation for the optional Files metadata index.
// Run on an unmodified catalogue. No source documents are written.
#include <zima/document/catalogue.hpp>
#include <zima/document/metadata.hpp>
#include <zima/document/relation_program.hpp>
#include <zima/workspace/family_operations.hpp>
#include <QCryptographicHash>
#include <QFile>
#include <algorithm>
#include <filesystem>
#include <iostream>

namespace fs = std::filesystem;
using namespace zima;

int main(int argc,char** argv) {
    if(argc < 2) {
        std::cerr << "Usage: zima_catalogue_parameters DIRECTORY_OR_FILE ...\n";
        return 2;
    }
    std::vector<fs::path> paths;
    for(int i=1;i<argc;++i) {
        const auto path=fs::u8path(argv[i]);
        if(fs::is_regular_file(path))paths.push_back(path);
        else for(const auto& item:fs::recursive_directory_iterator(path))
            if(item.is_regular_file()&&item.path().extension()==".prtz")paths.push_back(item.path());
    }
    std::ranges::sort(paths);
    bool failed=false;
    for(const auto& path:paths)try {
        document::CatalogueMetadata meta;
        (void)document::read_catalogue_parameters(path,meta);
        if(meta.family_table.empty()||meta.relations.empty())continue;
        const auto table=document::parse_family_table(meta.family_table);
        if(table.instances.empty())continue;
        const auto targets=document::RelationProgram(meta.relations).target_expressions();
        const auto base=document::PartDocument::load(path);
        QFile input(QString::fromStdU16String(path.u16string()));
        QCryptographicHash hash(QCryptographicHash::Sha256);
        if(!input.open(QIODevice::ReadOnly)||!hash.addData(&input))
            throw std::runtime_error("Unreadable catalogue file");
        const auto key=hash.result().toHex().toStdString();
        auto rows=nlohmann::json::object();
        for(const auto& row:table.instances)try {
            std::vector<kernel::BodyResult> bodies;
            const auto part=workspace::family_part_source(base,bodies,base.document_id+":family:"+row.id);
            if(!bodies.empty()&&!bodies.back().calculation_errors.empty())
                throw std::runtime_error("Unresolved member");
            auto values=nlohmann::json::object();
            for(const auto& [name,expression]:targets) {
                if(auto it=part.user_parameters.find(name);it!=part.user_parameters.end())
                    values[name]=it->second;
            }
            if(!values.empty())rows[row.id]=std::move(values);
        } catch(const std::exception& e) {
            std::cerr<<path<<" "<<row.name<<" "<<e.what()<<'\n';
            failed=true;
        }
        if(!rows.empty())std::cout<<nlohmann::json::array({key,rows}).dump()<<std::endl;
    } catch(const std::exception& e) {
        std::cerr<<path<<" "<<e.what()<<'\n';
        failed=true;
    }
    return failed?1:0;
}
