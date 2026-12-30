#pragma once
#include <zima/workspace/relation_operations.hpp>
#include <zima/workspace/measurement_operations.hpp>
#include <functional>
#include <span>
#include <random>
#include <set>

namespace zima::workspace::tolerance {
using document::ToleranceTerm;
using document::ToleranceStudy;
using document::ManufacturingTolerance;
using Ref=kernel::MeasurementReference;
using Geometry=measurement::MeasurementGeometry;
using Resolve=std::function<std::optional<Geometry>(const Ref&)>;
using Range=std::optional<std::pair<double,double>>;
struct Dimension {
    ToleranceTerm term;
    std::string id, source;
    bool angular{};
    double scale{1.};
};
std::optional<double> general(const ManufacturingTolerance&,std::string_view kind,double size);
Range deviations(const kernel::DimensionTextStyle&,bool angular=false);
std::vector<Dimension> dimensions(const document::PartDocument&,const std::map<std::string,RelationDimension>&);
std::vector<Dimension> dimensions(const assembly::AssemblyDocument&,const std::map<std::string,RelationDimension>&);
void append_inputs(document::RelationInputs&,const std::vector<Dimension>&);

struct Result {
    double nominal{}, min{}, max{}, mean{}, sigma{};
    bool complete{}, normal{true};
    std::vector<double> influence,variance;
    std::vector<ToleranceTerm> variables;
};
Result evaluate(std::span<const ToleranceTerm>);
struct Simulation {
    std::size_t trials{},failed{},interference{};
    double min{},max{};
    std::array<std::size_t,32> bins{};
};
Simulation simulate(const Result&,std::optional<double> low,std::optional<double> high,
                    std::size_t n,std::uint64_t seed,const std::function<bool()>& cancel={});
struct Distance {
    double value{};
    kernel::Vec3 first,second,axis;
};
std::optional<Distance> distance(const Geometry&,const Geometry&,std::optional<kernel::Vec3> direction={});
struct Catalogue {
    std::vector<Dimension> values;
    std::vector<ToleranceTerm> contacts;
};
Catalogue catalogue(const Workspace&,const std::string& id,const std::set<std::string>& paths={});
std::vector<std::vector<ToleranceTerm>> chains(const Catalogue&,const Ref&,const Ref&,const Distance&,const Resolve&);
}
