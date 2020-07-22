#include "apex/vehicle.hpp"

namespace apex {
namespace {
// Synthetic entries. Dimensions are metres, torque is N m, spring and damping are SI.
constexpr VehicleSpec fleet[]{
  {"mica-s2","Mica S2",Drive::front,Differential::open,
   960,2.39,1.47,.62,.48,.309,1.03,26000,3450,.19,6200,.54,-.020,.008,
   190,7250,4.38,2550,.67,.65,.03,48,0xda5636},
  {"lumen-r","Lumen R",Drive::rear,Differential::limited,
   1080,2.52,1.56,.51,.44,.328,1.27,34400,4040,.16,9200,.56,-.036,.004,
   294,8050,4.10,2850,.59,.59,.21,61,0x98c34d},
  {"garnet-4","Garnet 4",Drive::all,Differential::limited,
   1350,2.62,1.62,.57,.54,.342,1.52,35300,4360,.23,7700,.55,-.028,.006,
   357,7480,4.24,2960,.64,.73,.14,63,0xdba237},
  {"tarn-gt","Tarn GT",Drive::rear,Differential::limited,
   1490,2.79,1.70,.47,.43,.345,1.78,48000,5600,.15,14300,.47,-.046,.004,
   482,7950,3.72,3450,.60,.60,.54,78,0x499ad1},
  {"fallow-160","Fallow 160",Drive::front,Differential::limited,
   1145,2.47,1.53,.65,.53,.321,1.25,29300,3770,.24,5200,.59,-.017,.010,
   223,6930,4.55,2500,.69,.76,.02,55,0xe4cd9b},
  {"scoria-x","Scoria X",Drive::all,Differential::locked,
   1530,2.74,1.73,.54,.64,.377,1.95,32500,4840,.28,5200,.53,-.012,.008,
   410,6650,4.52,3160,.62,.96,.09,78,0xd65d81},
  {"ibis-12","Ibis 12",Drive::rear,Differential::open,
   1240,2.66,1.58,.48,.50,.339,1.49,31100,3720,.22,7200,.60,-.023,.007,
   319,7020,3.94,2640,.58,.79,.06,67,0x7dbbaa},
  {"vektor-v","Vektor V",Drive::all,Differential::limited,
   1600,2.82,1.76,.52,.45,.354,1.93,50200,5900,.16,12700,.48,-.047,.004,
   535,8450,3.68,3730,.64,.63,.49,81,0x8b83d0},
};
}
std::span<const VehicleSpec> vehicles() { return fleet; }
std::string_view drive_name(Drive drive) {
    switch (drive) {
    case Drive::front: return "FWD";
    case Drive::rear: return "RWD";
    case Drive::all: return "AWD";
    }
    return "UNKNOWN";
}
std::string_view compound_name(Compound compound) {
    switch (compound) {
    case Compound::road: return "Road";
    case Compound::gravel: return "Gravel";
    case Compound::rain: return "Rain";
    }
    return "Unknown";
}
}
