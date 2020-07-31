#include "apex/race.hpp"

namespace apex {
std::span<const Event> events() {
    static constexpr Event rounds[]{
        {"Club License","saltglass",Format::trial,1,1,76,0},
        {"Breakwater Dash","brine",Format::sprint,1,4,72,.22},
        {"Red Dust Trophy","rustwell",Format::circuit,1,5,92,0},
        {"Quarry Notes","switchyard",Format::stage,1,4,84,.13},
        {"Under the Canopy","larchgate",Format::mixed,1,5,116,.68},
        {"Green Torrent","mossline",Format::stage,1,4,94,.70},
        {"Terminal at Dusk","oxide",Format::mixed,1,6,108,.88},
        {"Last Shift","foundry",Format::sprint,1,5,76,.28},
        {"Summit Relay","cairn",Format::endurance,2,5,186,.32},
        {"Traverse Trial","scree",Format::trial,1,1,96,.26},
        {"Ashfall Knockout","ashfall",Format::elimination,3,4,120,.06},
        {"Crater Final","cinder",Format::stage,1,5,106,.40},
    };
    return rounds;
}
Rules event_rules(const Event& e,double difficulty,unsigned seed) {
    return {e.format,e.laps,e.grid,e.wetness,difficulty,seed,false};
}
}
