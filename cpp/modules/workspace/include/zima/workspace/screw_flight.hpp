#pragma once
#include <zima/kernel/screw_flight.hpp>
#include <zima/document/part_document.hpp>

namespace zima::workspace {
// The generator operates on an empty template Part. The result uses the
// existing independent Flat or embedded BREP representation.
kernel::ScrewFlight flight_inputs(const document::PartDocument&);
void generate_flight(document::PartDocument&,const kernel::ScrewFlight&,bool flat,const std::string& name);
std::string flight_dxf(const kernel::ScrewFlight&);
}
