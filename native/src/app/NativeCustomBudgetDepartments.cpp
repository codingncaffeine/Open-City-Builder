// NativeCustomBudgetDepartments — CustomBudgetDepartments.dll natively (phase 11c), on when the DLL is in a Plugins folder
// (sc4/DllMods.h). A building exemplar declares new budget departments and line items through the game's "Budget Item:"
// properties with the purposes 0x87bd3990 (expense) or 0x46261226 (income), the department's budget window (0x90222b81)
// and name (0x4252085f), and optionally a cost algorithm per line (0x9ee1240f: fixed, residential population, population
// by wealth, tourism, or a Lua function). Each placed building adds its cost to its line; the variable lines are worked out
// again every month; the lines' algorithms are kept in the city file (record 0xfe005706 / 0xfe005707 / 0, the DLL's own
// format, so a city saved by either build reads in the other). Reference (read, never copied): sc4-custom-budget-departments
// (LGPL-3.0). The Colossus Addon Mod's gambling department (0x9cf71ea3) is one of these.
#include "app/NativeCustomBudgetDepartments.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "app/NativeCity.h"
#include "gz/cIGZIStream.h"
#include "gz/cIGZOStream.h"
#include "lua/ISCLua.h"
#include "rz/cRZMessage2Standard.h"
#include "rz/cRZString.h"
#include "sc4/AdvisorSystem.h"
#include "sc4/App.h"
#include "sc4/Budget.h"
#include "sc4/BudgetSimulator.h"
#include "sc4/BuildingOccupant.h"
#include "sc4/DBSegment.h"
#include "sc4/DemandSimulator.h"
#include "sc4/DllMods.h"
#include "sc4/Exemplar.h"
#include "sc4/Occupant.h"
#include "sc4/Region.h"
#include "sc4/RegionalCity.h"
#include "sc4/ResidentialSimulator.h"
#include "sc4/ServiceLocator.h"
#include "sc4/cSC4City.h"
#include "sc4/cSC4Demand.h"

namespace native {
namespace {

using sc4::cISCPropertyHolder;

constexpr std::uint32_t kMsgPostCityInit = 0x26d31ec1, kMsgPostCityShutdown = 0x26d31ec3, kMsgInsertOccupant = 0x99ef1142,
                        kMsgRemoveOccupant = 0x99ef1143, kMsgLoad = 0x26c63341, kMsgSave = 0x26c63344, kMsgSimNewMonth = 0x66956816;
constexpr std::uint32_t kOccupantTypeBuilding = 0x278128a0;
constexpr std::uint32_t kPropDepartment = 0xea54d283, kPropLine = 0xea54d284, kPropPurpose = 0xea54d285, kPropCost = 0xea54d286,
                        kPropBudgetGroup = 0x90222b81, kPropNameKey = 0x4252085f, kPropAlgorithm = 0x9ee1240f,
                        kPropTotalPopFactor = 0x9ee12410, kPropWealthFactors = 0x9ee12411, kPropTourismFactors = 0x9ee12412,
                        kPropLuaFunction = 0x9ee12413, kPropExemplarName = 0x20;
constexpr std::uint32_t kPurposeExpense = 0x87bd3990, kPurposeIncome = 0x46261226;
constexpr std::uint32_t kRecordType = 0xfe005706, kRecordGroup = 0xfe005707, kRecordInstance = 0;
constexpr std::uint32_t kDisplayShowSecondaryInfo = 2, kLineItemIncome = 1;
constexpr std::uint32_t kLowWealth = 0x1010, kMediumWealth = 0x1020, kHighWealth = 0x1030;

bool On() { return DllModsOn().customBudgetDepartments; }

bool IsValidBudgetGroup(std::uint32_t group) {
    switch (group) {
        case 0x0a5a72d1: case 0x6a357b96: case 0xea597195: case 0x6a357b7f: case 0x4a357b40: case 0xaa369059: case 0x4a357eaf:
            return true;
        default:
            return false;
    }
}

const cIGZVariant* Property(const cISCPropertyHolder* holder, std::uint32_t id) {
    const sc4::cISCProperty* p = holder ? holder->GetProperty(id) : nullptr;
    return p ? p->GetPropertyValue() : nullptr;
}
bool Uint32s(const cISCPropertyHolder* holder, std::uint32_t id, std::vector<std::uint32_t>& out) {
    const cIGZVariant* v = Property(holder, id);
    if (!v || v->GetType() != (cIGZVariant::kTypeUint32 | cIGZVariant::kTypeArrayFlag)) return false;
    out.assign(v->RefUint32(), v->RefUint32() + v->GetCount());
    return true;
}
bool Sint64s(const cISCPropertyHolder* holder, std::uint32_t id, std::vector<std::int64_t>& out) {
    const cIGZVariant* v = Property(holder, id);
    if (!v || v->GetType() != (cIGZVariant::kTypeSint64 | cIGZVariant::kTypeArrayFlag)) return false;
    out.assign(v->RefSint64(), v->RefSint64() + v->GetCount());
    return true;
}
// A Uint32 list of N-value groups keyed by their first value; false unless the count is a whole number of groups.
bool Groups(const cISCPropertyHolder* holder, std::uint32_t id, std::size_t n, std::unordered_map<std::uint32_t, std::vector<std::uint32_t>>& out) {
    std::vector<std::uint32_t> values;
    if (!Uint32s(holder, id, values) || values.size() < n || values.size() % n != 0) return false;
    for (std::size_t i = 0; i < values.size(); i += n) out.try_emplace(values[i], values.begin() + i + 1, values.begin() + i + n);
    return true;
}
std::string ExemplarName(const cISCPropertyHolder* holder) {
    cRZString name;
    const cIGZVariant* v = Property(holder, kPropExemplarName);
    return v && v->GetValString(name) ? std::string(name.ToChar(), name.Strlen()) : std::string("<unnamed exemplar>");
}

// ---- the population the variable algorithms read (PopulationProvider) ------------------------------------------------
struct Population {
    sc4::cSC4ResidentialSimulator* residential = nullptr;
    sc4::cSC4DemandSimulator* demand = nullptr;
    std::int64_t region[3] = {};   // low, medium, high wealth residents of the region's other established cities
    bool initialized = false;

    void Init() {
        if (initialized) return;
        initialized = true;
        sc4::cSC4City* city = HostCity();
        cSC4App* app = SL::spSC4 ? dynamic_cast<cSC4App*>(SL::spSC4) : nullptr;
        if (!city || !app) return;
        residential = dynamic_cast<sc4::cSC4ResidentialSimulator*>(city->GetComponent(sc4::CityComponent::ResidentialSimulator));
        demand = dynamic_cast<sc4::cSC4DemandSimulator*>(city->GetComponent(sc4::CityComponent::DemandSimulator));
        auto* current = dynamic_cast<cSC4RegionalCity*>(app->GetRegionalCity());
        cISC4Region* map = app->GetRegion();
        if (!residential || !demand || !current || !map) return;
        int cx = 0, cz = 0;
        current->GetPosition(cx, cz);
        std::vector<cISC4Region::cLocation> locations;
        map->GetCityLocations(locations);
        for (const auto& location : locations) {
            if (location.x == cx && location.z == cz) continue;
            auto* slot = map->GetCity(location.x, location.z);
            auto* other = slot ? dynamic_cast<cSC4RegionalCity*>(slot->get()) : nullptr;
            if (!other || !other->GetEstablished()) continue;
            region[0] += other->GetPopulation(kLowWealth);
            region[1] += other->GetPopulation(kMediumWealth);
            region[2] += other->GetPopulation(kHighWealth);
        }
    }
    void Shutdown() { *this = Population{}; }
    int CityResidential() const { return residential ? residential->GetPopulation() : 0; }
    int City(std::uint32_t demandId) const {
        sc4::cSC4Demand* d = demand ? demand->GetDemand(demandId, 0) : nullptr;
        return d ? static_cast<int>(d->QuerySupplyValue()) : 0;
    }
    std::int64_t Region(std::uint32_t demandId) const {
        return demandId == kLowWealth ? region[0] : demandId == kMediumWealth ? region[1] : demandId == kHighWealth ? region[2] : 0;
    }
};
Population g_population;
cISCLua* g_lua = nullptr;   // the city's advisor scripts, for the Lua function algorithm

// ---- the cost algorithms (their numbers are saved: Fixed 0, ResidentialTotalPopulation 1, ResidentialWealthGroupPopulation 2,
// Tourism 3, LuaFunction 4) ---------------------------------------------------------------------------------------------
enum class Algorithm : std::uint32_t { Fixed = 0, TotalPopulation = 1, WealthPopulation = 2, Tourism = 3, Lua = 4 };

struct Transaction {
    Algorithm algorithm = Algorithm::Fixed;
    std::int64_t perBuilding = 0;
    bool income = false;
    float factor[3] = {};            // total: [0]; wealth: low, medium, high; tourism: [0] national and international
    std::int64_t geopolitics = 0;    // tourism
    std::string luaFunction;

    std::int64_t Total(std::int64_t buildings) const {
        if (buildings <= 0) return 0;
        std::int64_t total = perBuilding * buildings;
        switch (algorithm) {
            case Algorithm::Fixed: break;
            case Algorithm::TotalPopulation:
                total += static_cast<std::int64_t>(static_cast<double>(g_population.CityResidential()) * factor[0]);
                break;
            case Algorithm::WealthPopulation: {
                const std::uint32_t ids[3] = {kLowWealth, kMediumWealth, kHighWealth};
                for (int i = 0; i < 3; ++i) total += static_cast<std::int64_t>(static_cast<double>(g_population.City(ids[i])) * factor[i]);
                break;
            }
            case Algorithm::Tourism: {
                std::int64_t sum = 0;
                for (std::uint32_t id : {kLowWealth, kMediumWealth, kHighWealth}) {
                    sum += g_population.City(id);
                    sum += static_cast<std::int64_t>(static_cast<double>(g_population.Region(id)) * static_cast<double>(factor[0]));
                }
                if (geopolitics != 0) total += sum / geopolitics;   // the DLL divides unchecked; a 0 factor adds nothing here
                break;
            }
            case Algorithm::Lua: total = CallLua(buildings); break;
        }
        return total;
    }
    // LuaFunctionAlgorithm::Calculate: FUNCTION(perBuilding, buildings) -> the line's total (0 on any error).
    std::int64_t CallLua(std::int64_t buildings) const {
        if (!g_lua) return 0;
        const int top = g_lua->GetTop();
        g_lua->GetGlobal(luaFunction.c_str());
        std::int64_t total = 0;
        const char* error = nullptr;
        if (!g_lua->IsFunction(-1)) {
            error = g_lua->IsNil(-1) ? "The function was not found." : "The function has the wrong type.";
        } else {
            g_lua->PushNumber(static_cast<double>(perBuilding));
            g_lua->PushNumber(static_cast<double>(buildings));
            if (g_lua->CallProtected(2, 1) != 0) error = "The game returned an error when calling the function.";
            else if (!g_lua->IsNumber(-1)) error = "The function return value must be a Number.";
            else {
                const double value = g_lua->ToNumber(-1);
                if (value >= -9.2233720368547758e18 && value < 9.2233720368547758e18) total = static_cast<std::int64_t>(value);
                else error = "the result cannot be represented as a signed 64-bit integer.";
            }
        }
        if (error) std::fprintf(stderr, "custom budget departments: error calling Lua function '%s': %s\n", luaFunction.c_str(), error);
        g_lua->SetTop(top);
        return total;
    }
    bool Variable() const { return algorithm != Algorithm::Fixed; }

    // The record: version 1, the per-building amount, the income byte, the algorithm number and its fields.
    bool Read(cIGZIStream& s) {
        std::uint32_t version = 0, type = 0;
        std::uint8_t flag = 0;
        if (!s.GetUint32(version) || version != 1 || !s.GetSint64(perBuilding) || !s.GetVoid(&flag, 1) || !s.GetUint32(type)) return false;
        income = flag != 0;
        algorithm = static_cast<Algorithm>(type);
        switch (algorithm) {
            case Algorithm::TotalPopulation: return s.GetFloat32(factor[0]);
            case Algorithm::WealthPopulation: return s.GetFloat32(factor[0]) && s.GetFloat32(factor[1]) && s.GetFloat32(factor[2]);
            case Algorithm::Tourism: return s.GetFloat32(factor[0]) && s.GetSint64(geopolitics);
            case Algorithm::Lua: {
                cRZString name;
                const bool ok = s.GetGZStr(name);
                luaFunction.assign(name.ToChar(), name.Strlen());
                return ok;
            }
            default: return true;
        }
    }
    bool Write(cIGZOStream& s) const {
        const std::uint8_t flag = income ? 1 : 0;
        if (!s.SetUint32(1) || !s.SetSint64(perBuilding) || !s.SetVoid(&flag, 1) || !s.SetUint32(static_cast<std::uint32_t>(algorithm))) return false;
        switch (algorithm) {
            case Algorithm::TotalPopulation: return s.SetFloat32(factor[0]);
            case Algorithm::WealthPopulation: return s.SetFloat32(factor[0]) && s.SetFloat32(factor[1]) && s.SetFloat32(factor[2]);
            case Algorithm::Tourism: return s.SetFloat32(factor[0]) && s.SetSint64(geopolitics);
            case Algorithm::Lua: return s.SetGZStr(cRZString(luaFunction.c_str()));
            default: return true;
        }
    }
};

// TransactionAlgorithmFactory::Create: a line's numerator / denominator pairs ("Rational64ToFloat": numerator a 32-bit value,
// denominator 1..2^31-1); false on a missing or bad entry, which drops the line as the DLL's exception does.
bool LineData(const cISCPropertyHolder* holder, std::uint32_t property, std::uint32_t line, std::size_t group, std::vector<std::int64_t>& out) {
    std::vector<std::int64_t> values;
    if (!Sint64s(holder, property, values) || values.size() < group || values.size() % group != 0) return false;
    for (std::size_t i = 0; i < values.size(); i += group)
        if (values[i] == static_cast<std::int64_t>(line)) {
            out.assign(values.begin() + i + 1, values.begin() + i + group);
            return true;
        }
    return false;
}
bool Ratio(std::int64_t numerator, std::int64_t denominator, float& out) {
    if (numerator < INT32_MIN || numerator > INT32_MAX || denominator <= 0 || denominator > INT32_MAX) return false;
    out = numerator == 0 ? 0.0f : static_cast<float>(static_cast<double>(static_cast<std::int32_t>(numerator)) /
                                                     static_cast<double>(static_cast<std::int32_t>(denominator)));
    return true;
}
std::unique_ptr<Transaction> MakeTransaction(const cISCPropertyHolder* holder, std::uint32_t line, std::int64_t cost, bool income) {
    auto t = std::make_unique<Transaction>();
    t->perBuilding = cost;
    t->income = income;
    std::unordered_map<std::uint32_t, std::vector<std::uint32_t>> algorithms;
    if (Groups(holder, kPropAlgorithm, 2, algorithms))
        if (auto found = algorithms.find(line); found != algorithms.end()) t->algorithm = static_cast<Algorithm>(found->second[0]);
    std::vector<std::int64_t> data;
    bool ok = true;
    switch (t->algorithm) {
        case Algorithm::Fixed: break;
        case Algorithm::TotalPopulation:
            ok = LineData(holder, kPropTotalPopFactor, line, 3, data) && Ratio(data[0], data[1], t->factor[0]);
            break;
        case Algorithm::WealthPopulation:
            ok = LineData(holder, kPropWealthFactors, line, 7, data) && Ratio(data[0], data[1], t->factor[0]) &&
                 Ratio(data[2], data[3], t->factor[1]) && Ratio(data[4], data[5], t->factor[2]);
            break;
        case Algorithm::Tourism:
            ok = LineData(holder, kPropTourismFactors, line, 4, data) && Ratio(data[0], data[1], t->factor[0]);
            if (ok) t->geopolitics = data[2];
            break;
        case Algorithm::Lua: {
            cRZString name;
            const cIGZVariant* v = Property(holder, kPropLuaFunction);
            ok = v && v->GetValString(name) && name.Strlen() > 0;
            if (ok) t->luaFunction.assign(name.ToChar(), name.Strlen());
            break;
        }
        default: ok = false; break;
    }
    if (!ok) {
        std::fprintf(stderr, "custom budget departments: %s: line 0x%08x: the cost algorithm %u has no valid data, line skipped\n",
                     ExemplarName(holder).c_str(), line, static_cast<unsigned>(t->algorithm));
        return nullptr;
    }
    return t;
}

// ---- the departments a building declares (LoadCustomBudgetDepartmentInfo) ------------------------------------------
struct Item {
    bool income = false;
    std::uint32_t department = 0, line = 0, group = 0, nameGroup = 0, nameInstance = 0;
    std::int64_t cost = 0;
};
std::vector<Item> Items(const cISCPropertyHolder* holder) {
    std::vector<Item> items;
    std::vector<std::uint32_t> purposes;
    if (!Uint32s(holder, kPropPurpose, purposes)) return items;
    bool custom = false;
    for (std::uint32_t p : purposes) custom = custom || p == kPurposeExpense || p == kPurposeIncome;
    if (!custom) return items;
    std::vector<std::uint32_t> departments, lines;
    std::vector<std::int64_t> costs;
    std::unordered_map<std::uint32_t, std::vector<std::uint32_t>> groups, names;
    const char* missing = !Uint32s(holder, kPropDepartment, departments) ? "Budget Item: Department"
                          : !Uint32s(holder, kPropLine, lines)          ? "Budget Item: Line"
                          : !Sint64s(holder, kPropCost, costs)          ? "Budget Item: Cost"
                          : !Groups(holder, kPropBudgetGroup, 2, groups) ? "Budget: Custom Department Budget Group"
                          : !Groups(holder, kPropNameKey, 3, names)      ? "Budget: Custom Department Name Key"
                                                                          : nullptr;
    if (missing) {
        std::fprintf(stderr, "custom budget departments: %s: no valid %s property\n", ExemplarName(holder).c_str(), missing);
        return items;
    }
    const std::size_t count = departments.size();
    if (purposes.size() != count || lines.size() != count || costs.size() != count || names.size() != groups.size()) {
        std::fprintf(stderr, "custom budget departments: %s: the budget item properties have different value counts\n", ExemplarName(holder).c_str());
        return items;
    }
    for (std::size_t i = 0; i < count; ++i) {
        if (purposes[i] != kPurposeExpense && purposes[i] != kPurposeIncome) continue;
        const auto group = groups.find(departments[i]);
        const auto name = names.find(departments[i]);
        if (group == groups.end() || name == names.end()) {
            std::fprintf(stderr, "custom budget departments: %s: department 0x%08x has no %s entry\n", ExemplarName(holder).c_str(),
                         departments[i], group == groups.end() ? "budget group" : "name key");
            continue;
        }
        items.push_back(Item{purposes[i] == kPurposeIncome, departments[i], lines[i], group->second[0], name->second[0],
                             name->second[1], costs[i]});
    }
    return items;
}

// ---- the manager (CustomBudgetDepartmentManager) --------------------------------------------------------------------
std::map<std::uint32_t, std::map<std::uint32_t, std::unique_ptr<Transaction>>> g_departments;   // department -> line -> transaction
sc4::cSC4BudgetSimulator* g_budget = nullptr;

Transaction* FindTransaction(const Item& item) {
    auto department = g_departments.find(item.department);
    if (department == g_departments.end()) return nullptr;
    auto line = department->second.find(item.line);
    return line == department->second.end() ? nullptr : line->second.get();
}
Transaction* GetOrCreateTransaction(const cISCPropertyHolder* holder, const Item& item) {
    if (Transaction* t = FindTransaction(item)) return t;
    std::unique_ptr<Transaction> t = MakeTransaction(holder, item.line, item.cost, item.income);
    if (!t) return nullptr;
    return (g_departments[item.department][item.line] = std::move(t)).get();
}
void RemoveTransaction(const Item& item) {
    auto department = g_departments.find(item.department);
    if (department == g_departments.end()) return;
    if (department->second.erase(item.line) == 1 && department->second.empty()) g_departments.erase(department);
}
sc4::cSC4DepartmentBudget* GetOrCreateDepartment(const Item& item) {
    sc4::cSC4DepartmentBudget* department = g_budget->GetDepartmentBudget(item.department);
    if (department || !IsValidBudgetGroup(item.group)) return department;
    department = g_budget->CreateDepartmentBudget(item.department, item.group);
    if (department) {
        department->SetFixedFunding(true);
        department->SetDepartmentName(item.nameGroup, item.nameInstance);
    }
    return department;
}
sc4::cSC4LineItem* GetOrCreateLine(sc4::cISC4BuildingOccupant* building, sc4::cSC4DepartmentBudget* department, const Item& item) {
    sc4::cSC4LineItem* line = department->GetLineItem(item.line);
    if (line || !building) return line;
    line = department->CreateLineItem(item.line, false);
    if (line) {
        line->SetName(0, building->GetBuildingType());
        if (item.income) line->SetType(kLineItemIncome);
    }
    return line;
}

void InsertOccupant(sc4::cISC4Occupant* occupant) {
    if (!occupant || occupant->GetType() != kOccupantTypeBuilding || !g_budget) return;
    cISCPropertyHolder* holder = occupant->AsPropertyHolder();
    const std::vector<Item> items = Items(holder);
    if (items.empty()) return;
    void* raw = nullptr;
    if (!occupant->QueryInterface(sc4::kGZIID_cISC4BuildingOccupant, &raw) || !raw) return;
    auto* building = static_cast<sc4::cISC4BuildingOccupant*>(raw);
    for (const Item& item : items) {
        Transaction* t = GetOrCreateTransaction(holder, item);
        if (!t) continue;
        sc4::cSC4DepartmentBudget* department = GetOrCreateDepartment(item);
        sc4::cSC4LineItem* line = department ? GetOrCreateLine(building, department, item) : nullptr;
        if (!line) {
            RemoveTransaction(item);
            continue;
        }
        const std::int64_t buildings = line->GetSecondaryInfoField() + 1;
        line->SetSecondaryInfoField(buildings);
        if (item.income) line->SetIncome(t->Total(buildings));
        else line->SetFullExpenses(t->Total(buildings));
        if (buildings > 1) line->SetDisplayFlag(kDisplayShowSecondaryInfo, true);
    }
    building->Release();
}

void RemoveOccupant(sc4::cISC4Occupant* occupant) {
    if (!occupant || occupant->GetType() != kOccupantTypeBuilding || !g_budget) return;
    for (const Item& item : Items(occupant->AsPropertyHolder())) {
        sc4::cSC4DepartmentBudget* department = g_budget->GetDepartmentBudget(item.department);
        sc4::cSC4LineItem* line = department ? department->GetLineItem(item.line) : nullptr;
        if (!line) continue;
        std::int64_t buildings = line->GetSecondaryInfoField();
        Transaction* t = FindTransaction(item);
        if (item.income) t ? line->SetIncome(t->Total(buildings - 1)) : line->AddToIncome(-item.cost);
        else t ? line->SetFullExpenses(t->Total(buildings - 1)) : line->AddToFullExpenses(-item.cost);
        if (buildings > 1) {
            line->SetSecondaryInfoField(--buildings);
            if (buildings == 1) line->SetDisplayFlag(kDisplayShowSecondaryInfo, false);
        } else {
            department->RemoveLineItem(item.line);
            if (t) RemoveTransaction(item);
        }
    }
}

void SimNewMonth() {
    if (!g_budget) return;
    for (auto& [id, lines] : g_departments) {
        sc4::cSC4DepartmentBudget* department = g_budget->GetDepartmentBudget(id);
        if (!department) continue;
        for (auto& [lineId, t] : lines) {
            if (!t || !t->Variable()) continue;
            sc4::cSC4LineItem* line = department->GetLineItem(lineId);
            if (!line) continue;
            const std::int64_t total = t->Total(line->GetSecondaryInfoField());
            if (t->income) line->SetIncome(total);
            else line->SetFullExpenses(total);
        }
    }
}

sc4::cISC4DBSegment* Segment(void* raw) {
    auto* segment = static_cast<cIGZPersistDBSegment*>(raw);
    void* out = nullptr;
    return segment && segment->QueryInterface(0x499899da, &out) ? static_cast<sc4::cISC4DBSegment*>(out) : nullptr;
}

// The record: version 1, the department count, then per department its id, its line count and per line the line id and
// the transaction.
void Load(void* raw) {
    sc4::cISC4DBSegment* segment = Segment(raw);
    if (!segment) return;
    sc4::cISC4DBSegmentIStream* stream = nullptr;
    if (segment->OpenIStream(cGZPersistResourceKey{kRecordType, kRecordGroup, kRecordInstance}, &stream) && stream) {
        std::uint32_t version = 0, departments = 0;
        if (stream->GetUint32(version) && version == 1 && stream->GetUint32(departments)) {
            g_departments.clear();
            for (std::uint32_t i = 0; i < departments; ++i) {
                std::uint32_t id = 0, lines = 0;
                stream->GetUint32(id);
                stream->GetUint32(lines);
                auto& department = g_departments[id];
                for (std::uint32_t j = 0; j < lines; ++j) {
                    std::uint32_t lineId = 0;
                    stream->GetUint32(lineId);
                    auto t = std::make_unique<Transaction>();
                    t->Read(*stream);
                    department[lineId] = std::move(t);
                }
            }
            std::fprintf(stderr, "custom budget departments: %zu departments read from the city\n", g_departments.size());
        }
        segment->CloseIStream(stream);
        stream->Release();
    }
    segment->Release();
}
void Save(void* raw) {
    if (g_departments.empty()) return;
    sc4::cISC4DBSegment* segment = Segment(raw);
    if (!segment) return;
    sc4::cISC4DBSegmentOStream* stream = nullptr;
    if (segment->OpenOStream(cGZPersistResourceKey{kRecordType, kRecordGroup, kRecordInstance}, &stream, true) && stream) {
        if (stream->SetUint32(1)) {
            stream->SetUint32(static_cast<std::uint32_t>(g_departments.size()));
            for (const auto& [id, lines] : g_departments) {
                stream->SetUint32(id);
                stream->SetUint32(static_cast<std::uint32_t>(lines.size()));
                for (const auto& [lineId, t] : lines) {
                    stream->SetUint32(lineId);
                    t->Write(*stream);
                }
            }
        }
        segment->CloseOStream(stream);
        stream->Release();
    }
    segment->Release();
}

class Target final : public cIGZMessageTarget2 {
public:
    bool QueryInterface(std::uint32_t iid, void** out) override {
        if (iid != 1 && iid != sc4::kGZIID_cIGZMessageTarget2) { *out = nullptr; return false; }
        *out = static_cast<cIGZMessageTarget2*>(this);
        return true;
    }
    std::uint32_t AddRef() override { return 2; }
    std::uint32_t Release() override { return 1; }
    bool DoMessage(cIGZMessage2* message) override {
        if (!On()) return true;
        auto* standard = static_cast<cRZMessage2Standard*>(message);
        switch (message->GetType()) {
            case kMsgPostCityInit: {
                sc4::cSC4City* city = HostCity();
                g_budget = city ? dynamic_cast<sc4::cSC4BudgetSimulator*>(city->GetComponent(sc4::CityComponent::BudgetSimulator)) : nullptr;
                sc4::cSC4AdvisorSystem* advisors = sc4::cSC4AdvisorSystem::Instance();
                g_lua = advisors ? advisors->GetScriptingContext() : nullptr;
                if (city) g_population.Init();
                break;
            }
            case kMsgPostCityShutdown:
                g_budget = nullptr;
                g_lua = nullptr;
                g_population.Shutdown();
                g_departments.clear();
                break;
            case kMsgInsertOccupant: InsertOccupant(static_cast<sc4::cISC4Occupant*>(standard->GetVoid1())); break;
            case kMsgRemoveOccupant: RemoveOccupant(static_cast<sc4::cISC4Occupant*>(standard->GetVoid1())); break;
            case kMsgLoad: Load(standard->GetVoid1()); break;
            case kMsgSave: Save(standard->GetVoid1()); break;
            case kMsgSimNewMonth: SimNewMonth(); break;
            default: break;
        }
        return true;
    }
} g_target;

}  // namespace

void InstallCustomBudgetDepartments() {
    if (!SL::spMS2) return;
    for (std::uint32_t type : {kMsgPostCityInit, kMsgPostCityShutdown, kMsgInsertOccupant, kMsgRemoveOccupant, kMsgLoad, kMsgSave, kMsgSimNewMonth})
        SL::spMS2->AddNotification(&g_target, type);
}

}  // namespace native
