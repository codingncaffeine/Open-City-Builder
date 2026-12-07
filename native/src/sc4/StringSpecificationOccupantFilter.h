// cSC4StringSpecificationOccupantFilter (class 0x0bceb6c2, table 0x00aa442c, 0x48 bytes): an occupant filter built from
// text, the way the GetOccupantCount command describes what to count. Each argument is one term:
//  * "Position:x z", "Rect:x0 z0 x1 z1", "BBox:x0 y0 z0 x1 y1 z1", "Cell:x z", "CellRect:x0 z0 x1 z1": the box the
//    occupants are looked for in (the y range open for the flat forms); the cell forms divide by 16 as the original does.
//  * a type word (Network, PowerPole, PowerLine, Building, Flora, Prop, Vehicle, Pedestrian, Aircraft, Watercraft, Pylon,
//    Fire, Automaton, Construction, Foundation, LotBaseTexture, LotRetainingWall): an occupant type to accept.
//  * "0x...": an occupant group to accept.
//  * SurfaceLevel / SubwayLevel / PlumbingLevel: a view level to accept.
// An occupant passes when each list that is not empty has a match. The box starts as the empty box at -FLT_MAX.
// Layout: +0xc box minimum, +0x18 box maximum, +0x24 the types, +0x30 the groups, +0x3c the view levels.
#pragma once
#include <cstdint>
#include <vector>

#include "rz/cRZString.h"
#include "sc4/OccupantManager.h"

namespace sc4 {

constexpr std::uint32_t kGZCLSID_cSC4StringSpecificationOccupantFilter = 0x0bceb6c2;

class cSC4StringSpecificationOccupantFilter final : public cSC4OccupantFilter {
public:
    cSC4StringSpecificationOccupantFilter();                                          // @ 0x005ebb10
    explicit cSC4StringSpecificationOccupantFilter(const std::vector<cRZString>& terms);   // @ 0x005eb850
    ~cSC4StringSpecificationOccupantFilter() override = default;                     // deleting @ 0x005eb900

    bool IsOccupantIncluded(cISC4Occupant* occupant) override;                       // @ 0x005e9f20
    std::uint32_t GetGZCLSID() const override { return kGZCLSID_cSC4StringSpecificationOccupantFilter; }   // @ 0x005eb8f0

    // The terms of one space-separated line (RZParseDelimitedText, at most 64), then BuildSpecification (0x005eba70).
    void ParseSpecification(const cIGZString& text);
    void BuildSpecification(const std::vector<cRZString>& terms);                     // @ 0x005ea610
    // The occupants in the box that pass (the occupant manager's GetOccupantsByBBox with this filter, 0x005e9ee0).
    bool GetOccupants(OccupantList& out, std::uint32_t maxCount);

    const float* BoxMinimum() const { return minimum_; }
    const float* BoxMaximum() const { return maximum_; }
    const std::vector<std::uint32_t>& Types() const { return types_; }
    const std::vector<std::uint32_t>& Groups() const { return groups_; }
    const std::vector<std::uint32_t>& ViewLevels() const { return viewLevels_; }

private:
    float minimum_[3];                        // +0x0c
    float maximum_[3];                        // +0x18
    std::vector<std::uint32_t> types_;        // +0x24
    std::vector<std::uint32_t> groups_;       // +0x30
    std::vector<std::uint32_t> viewLevels_;   // +0x3c
};

}  // namespace sc4
