// cSC4StringSpecificationOccupantFilter (GOG Windows 0x005e9f20, 0x005ea610, 0x005eb850, 0x005eba70, 0x005ebb10).
#include "sc4/StringSpecificationOccupantFilter.h"

#include <cfloat>
#include <cstdlib>

#include "rz/RZStringUtils.h"
#include "sc4/OccupantFilters2.h"
#include "sc4/ServiceLocator.h"

namespace sc4 {

namespace {

constexpr float kLowest = -FLT_MAX, kHighest = FLT_MAX;   // 0xff7fffff / 0x7f7fffff

// Find(prefix, 0, case-insensitive) == 0: the term begins with the word.
bool StartsWith(const cRZString& term, const char* word) { return term.FindChars(word, 0, false) == 0; }

// The term after its prefix, split on spaces one number at a time (cRZString::SplitToken(" "), _atoi).
class Numbers {
public:
    Numbers(const cRZString& term, std::size_t prefixLength) {
        rest_.AssignFromCString(prefixLength <= term.Strlen() ? term.Data() + prefixLength : "");
    }
    int Next() { return std::atoi(rest_.SplitToken(" ").ToChar()); }
    // the cell forms: the signed divide by 16 the original does ((v + (v >> 31 & 15)) >> 4)
    int NextCell() { return Next() / 16; }

private:
    cRZString rest_;
};

// The type words and their occupant types (the 0x00aa426c table and the four immediates before it).
struct TypeWord {
    const char* word;
    std::uint32_t type;
};
constexpr TypeWord kTypeWords[] = {
    {"Network", 0xc772bf98},      {"PowerPole", 0x2890d4de},    {"PowerLine", 0x0990b2ea},  {"Building", 0x278128a0},
    {"Flora", 0x74758926},        {"Prop", 0xa823821e},         {"Vehicle", 0xc7cc75f1},    {"Pedestrian", 0x496e5783},
    {"Aircraft", 0x480e6151},     {"Watercraft", 0x897f7ec2},   {"Pylon", 0xa9b6d7de},      {"Fire", 0x69d25c5f},
    {"Automaton", 0x49d57875},    {"Construction", 0x096e763c}, {"Foundation", 0x68fd0c69},
    {"LotBaseTexture", 0x497f6d9d}, {"LotRetainingWall", 0x895d1169},
};

template <class List>
bool Contains(const List& list, std::uint32_t value) {
    for (std::uint32_t entry : list)
        if (entry == value) return true;
    return false;
}

}  // namespace

cSC4StringSpecificationOccupantFilter::cSC4StringSpecificationOccupantFilter()
    : minimum_{kLowest, kLowest, kLowest}, maximum_{kLowest, kLowest, kLowest} {
    ParseSpecification(cRZString());
}

cSC4StringSpecificationOccupantFilter::cSC4StringSpecificationOccupantFilter(const std::vector<cRZString>& terms)
    : minimum_{1.0f, 1.0f, 1.0f}, maximum_{0.0f, 0.0f, 0.0f} {
    BuildSpecification(terms);
}

void cSC4StringSpecificationOccupantFilter::ParseSpecification(const cIGZString& text) {
    cRZString parts[0x40];
    unsigned count = 0x40;
    RZParseDelimitedText(text.ToChar(), text.Strlen(), ' ', parts, count);
    std::vector<cRZString> terms(parts, parts + count);
    BuildSpecification(terms);
}

void cSC4StringSpecificationOccupantFilter::BuildSpecification(const std::vector<cRZString>& terms) {
    minimum_[0] = minimum_[1] = minimum_[2] = kLowest;
    maximum_[0] = maximum_[1] = maximum_[2] = kLowest;
    types_.clear();
    groups_.clear();
    viewLevels_.clear();
    for (const cRZString& term : terms) {
        if (StartsWith(term, "Position:")) {
            Numbers numbers(term, 9);
            minimum_[0] = float(numbers.Next());
            minimum_[1] = kLowest;
            minimum_[2] = float(numbers.Next());
            maximum_[0] = minimum_[0];
            maximum_[1] = kHighest;
            maximum_[2] = minimum_[2];
        }
        if (StartsWith(term, "Rect:")) {
            Numbers numbers(term, 5);
            minimum_[0] = float(numbers.Next());
            minimum_[1] = kLowest;
            minimum_[2] = float(numbers.Next());
            maximum_[0] = float(numbers.Next());
            maximum_[1] = kHighest;
            maximum_[2] = float(numbers.Next());
        }
        if (StartsWith(term, "BBox:")) {
            Numbers numbers(term, 5);
            for (float& value : minimum_) value = float(numbers.Next());
            for (float& value : maximum_) value = float(numbers.Next());
        }
        if (StartsWith(term, "Cell:")) {
            Numbers numbers(term, 5);
            minimum_[0] = float(numbers.NextCell());
            minimum_[1] = kLowest;
            minimum_[2] = float(numbers.NextCell());
            maximum_[0] = minimum_[0];
            maximum_[1] = kHighest;
            maximum_[2] = minimum_[2];
        }
        if (StartsWith(term, "CellRect:")) {
            Numbers numbers(term, 9);
            minimum_[0] = float(numbers.NextCell());
            minimum_[1] = kLowest;
            minimum_[2] = float(numbers.NextCell());
            maximum_[0] = float(numbers.NextCell());
            maximum_[1] = kHighest;
            maximum_[2] = float(numbers.NextCell());
        }
        for (const TypeWord& word : kTypeWords) {   // the first word the term begins with
            if (!StartsWith(term, word.word)) continue;
            types_.push_back(word.type);
            break;
        }
        if (StartsWith(term, "0x")) groups_.push_back(RZAtoUint32HexA(term.ToChar()));
        if (StartsWith(term, "SurfaceLevel")) viewLevels_.push_back(1);
        if (StartsWith(term, "SubwayLevel")) viewLevels_.push_back(2);
        if (StartsWith(term, "PlumbingLevel")) viewLevels_.push_back(3);
    }
}

bool cSC4StringSpecificationOccupantFilter::IsOccupantIncluded(cISC4Occupant* occupant) {
    bool typeMatch = types_.empty();
    bool groupMatch = groups_.empty();
    bool levelMatch = viewLevels_.empty();
    if (!types_.empty()) typeMatch = Contains(types_, occupant->GetType());
    for (std::uint32_t group : groups_) {
        if (!occupant->IsOccupantGroup(group)) continue;
        groupMatch = true;
        break;
    }
    if (!viewLevels_.empty()) {
        IOccupantFilterWorld* world = OccupantFilterWorld();
        const int level = world ? world->OccupantViewLevel(occupant) : 0;   // SC4GetOccupantViewLevel 0x005e9ca0
        levelMatch = Contains(viewLevels_, std::uint32_t(level));
    }
    return typeMatch && groupMatch && levelMatch;
}

bool cSC4StringSpecificationOccupantFilter::GetOccupants(OccupantList& out, std::uint32_t maxCount) {
    void* raw = nullptr;
    if (!SL::spOccupantManager || !SL::spOccupantManager->QueryInterface(kGZIID_cISC4OccupantManager, &raw) || !raw) return false;
    auto* manager = static_cast<cISC4OccupantManager*>(raw);
    manager->Release();   // borrowed: the city keeps it
    return manager->GetOccupantsByBBox(out, minimum_, maximum_, static_cast<cISC4OccupantFilter*>(this), maxCount);
}

}  // namespace sc4

// GOG Windows 0x005ebbd0, the class's GZCOM creator: a filter with an empty specification (0x005ebb10). Overrides the weak
// default in gz/GZCOM.cpp.
void* GZCOM_CreatecSC4StringSpecificationOccupantFilter() {
    return static_cast<void*>(new sc4::cSC4StringSpecificationOccupantFilter());
}
