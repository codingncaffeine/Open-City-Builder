// The demolition utility's host on the native application (src/sc4/Demolition.h; demolition.md §4). What is not wired is
// marked PARTIAL where the original calls it.
#include "app/NativeCitySystems.h"
#include "app/NativeDemolition.h"
#include "app/NativeLotConstruction.h"
#include "platform/Unwired.h"
#include "app/NativeZoneDeveloperHost.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <list>
#include <map>
#include <set>
#include <memory>
#include <vector>

#include "app/NativeAudio.h"
#include "app/NativeCity.h"
#include "app/NativeEffects.h"
#include "app/NativeMods.h"
#include "app/NativeZoneDeveloperHost.h"
#include "gz/cGZPersistResourceManager.h"
#include "sc4/PowerPoleOccupant.h"
#include "sc4/BuildingOccupant.h"
#include "sc4/CommonIIDs.h"
#include "sc4/Demolition.h"
#include "sc4/FoundationOccupant.h"
#include "sc4/Exemplar.h"
#include "sc4/FloraOccupant.h"
#include "sc4/Lot.h"
#include "sc4/LotConfiguration.h"
#include "sc4/LotConfigurationManager.h"
#include "sc4/LotDeveloper.h"
#include "sc4/NeighborsSimulator.h"
#include "sc4/NetworkManager.h"
#include "sc4/NetworkOccupant.h"
#include "sc4/OccupantManager.h"
#include "sc4/PropManager.h"
#include "sc4/RenderProperties.h"
#include "sc4/ServiceLocator.h"
#include "sc4/ViewUtilities.h"
#include "sc4/VisualEffect.h"
#include "sc4/ZoneDeveloper.h"
#include "sc4/cSC4City.h"
#include "sc4/cSC4ZoneManager.h"
#include "sc4/OccupantFilters.h"
#include "sc4/cSTETerrain.h"

namespace native {
namespace {
using namespace sc4;

constexpr std::uint32_t kIIDOccupant = 0x26bb767e;   // cISC4Occupant

bool Debug() { static const bool on = std::getenv("SC4_DEMOLISHDEBUG") != nullptr; return on; }

cIGZUnknown* Component(CityComponent c) {
    cSC4City* city = HostCity();
    return city ? city->GetComponent(c) : nullptr;
}
template <class T> T* Serializable(CityComponent c, std::uint32_t clsid) {
    cIGZUnknown* object = Component(c);
    void* raw = nullptr;
    if (!object || !object->QueryInterface(0xe4fda3d4, &raw) || !raw) return nullptr;
    auto* serializable = static_cast<cIGZSerializable*>(raw);
    T* out = serializable->GetGZCLSID() == clsid ? dynamic_cast<T*>(serializable) : nullptr;
    serializable->Release();
    return out;
}
template <class T> T* Plain(CityComponent c) {
    cIGZUnknown* object = Component(c);
    void* raw = nullptr;
    return object && object->QueryInterface(kGZIID_PlainObject, &raw) ? static_cast<T*>(raw) : nullptr;
}
cISC4OccupantManager* Occupants() {
    cIGZUnknown* object = Component(CityComponent::OccupantManager);
    void* raw = nullptr;
    if (!object || !object->QueryInterface(kGZIID_cISC4OccupantManager, &raw) || !raw) return nullptr;
    auto* manager = static_cast<cISC4OccupantManager*>(raw);
    manager->Release();
    return manager;
}
cSTETerrain* Terrain() {
    cIGZUnknown* object = Component(CityComponent::Terrain);
    void* raw = nullptr;
    if (!object || !object->QueryInterface(0xab953253, &raw) || !raw) return nullptr;
    auto* serializable = static_cast<cIGZSerializable*>(raw);
    serializable->Release();
    return static_cast<cSTETerrain*>(serializable);
}
cSC4PropManager* Props() { return Plain<cSC4PropManager>(CityComponent::PropManager); }
cSC4Demolition* Service() {
    return Plain<cSC4Demolition>(CityComponent::DemolitionUtility);   // initialised by the city's Init (component dispatch)
}
cSC4LotDeveloper* LotDeveloper() { return Serializable<cSC4LotDeveloper>(CityComponent::LotDeveloper, kGZCLSID_cSC4LotDeveloper); }
cSC4ZoneDeveloper* ZoneDeveloper() { return Serializable<cSC4ZoneDeveloper>(CityComponent::ZoneDeveloper, cSC4ZoneDeveloper::kZoneDeveloperClassId); }
cSC4ZoneManager* Zones() { return Serializable<cSC4ZoneManager>(CityComponent::ZoneManager, kZoneManagerClassId); }
cSC4NetworkManager* Networks() { return Serializable<cSC4NetworkManager>(CityComponent::NetworkManager, kGZCLSID_cSC4NetworkManager); }
cSC4NeighborsSimulator* Neighbors() { return Serializable<cSC4NeighborsSimulator>(CityComponent::NeighborsSimulator, kGZCLSID_cSC4NeighborsSimulator); }

// ---- the occupants and lots of one call ---------------------------------------------------------------------------------
class Occupant final : public IDemolishable {
public:
    explicit Occupant(cISC4Occupant* occupant) : occupant_(occupant) { occupant_->AddRef(); }
    ~Occupant() override { occupant_->Release(); }
    cISC4Occupant* Get() const { return occupant_; }
    std::uint32_t Type() override { return occupant_->GetType(); }
    bool HasRemovalFlag(std::uint32_t flag) override { return occupant_->IsFlagSet(flag); }   // occupant slot 32
    std::uint32_t Flags() override { return occupant_->GetFlags(); }
    void Remove() override { occupant_->Shutdown(); }                                          // occupant slot 4
    void BoundingBox(float out[6]) override { occupant_->GetBoundingBox(out, out + 3); }
    sc4::cISCPropertyHolder* Properties() override { return occupant_->AsPropertyHolder(); }
    bool TestFlag(std::uint32_t group) override { return occupant_->IsOccupantGroup(group); }
    // QI 0xa821ef94 then vslot 0x58 IsOfType(network type): the demolition effect's road / rail pick (type 2 highway, 1 rail).
    bool NetworkHasFlag(int type, bool* isNetwork) override {
        auto* piece = dynamic_cast<cSC4NetworkOccupant*>(occupant_);
        if (isNetwork) *isNetwork = piece != nullptr;
        return piece && piece->IsOfType(static_cast<std::uint32_t>(type));
    }
private:
    cISC4Occupant* occupant_;
};

class Lot final : public IDemolishableLot {
public:
    explicit Lot(cSC4Lot* lot) : lot_(lot) { lot_->AddRef(); }
    ~Lot() override { lot_->Release(); }
    cSC4Lot* Get() const { return lot_; }
    bool IsInitialized() override { return lot_->IsInitialized(); }
    DemolitionCellRect Bounds() override {
        std::int32_t r[4] = {};
        lot_->GetBoundingRect(r);
        return DemolitionCellRect{r[0], r[1], r[2], r[3]};
    }
    bool IsPlopped() override { return lot_->IsInDemolishableState(); }   // lot slot 39 IsInDemolishableState
    std::vector<IDemolishable*> Occupants() override;
    int TypeCode() override { return lot_->GetState(); }                   // slot 33 GetState (1 empty, 6 destroyed)
    int ZoneClass() override { return lot_->GetCondition(); }
    int ZoneType() override { return lot_->GetZoneType(); }
    std::uint8_t Orientation() override { return lot_->GetFacing(); }
    void Size(std::uint8_t& width, std::uint8_t& depth) override { lot_->GetSize(width, depth); }
    IDemolishable* BuildingOccupant() override;
    bool BuildingRemovable(int level) override;
    // The lot configuration (slot 9) and its IsCompatibleWithWater (configuration slot 14): ExplodeLot instead of the plain
    // removal when the lot has no water-compatible configuration and the caller asked for 0x300.
    bool HasBuildingObject() override { return lot_->GetLotConfiguration() != nullptr; }
    bool BuildingPlain() override;
    bool BlocksTerrainChange() override { return lot_->GetVerticesAreLocked(); }
private:
    cSC4Lot* lot_;
};

// One call's adapters: an occupant / lot always maps to the same adapter, and all of them go when the call returns.
struct Arena {
    std::map<cISC4Occupant*, std::unique_ptr<Occupant>> occupants;
    std::map<cSC4Lot*, std::unique_ptr<Lot>> lots;
    IDemolishable* Of(cISC4Occupant* occupant) {
        if (!occupant) return nullptr;
        auto& slot = occupants[occupant];
        if (!slot) slot = std::make_unique<Occupant>(occupant);
        return slot.get();
    }
    IDemolishableLot* Of(cSC4Lot* lot) {
        if (!lot) return nullptr;
        auto& slot = lots[lot];
        if (!slot) slot = std::make_unique<Lot>(lot);
        return slot.get();
    }
} g_arena;
int g_depth = 0;
struct Scope {
    Scope() { ++g_depth; }
    ~Scope() {
        if (--g_depth == 0) {
            g_arena.occupants.clear();
            g_arena.lots.clear();
        }
    }
};
cISC4Occupant* Raw(IDemolishable* o) { return static_cast<Occupant*>(o)->Get(); }
cSC4Lot* Raw(IDemolishableLot* l) { return static_cast<Lot*>(l)->Get(); }

std::vector<IDemolishable*> Lot::Occupants() {   // lot slot 49 GetLotOccupants
    std::vector<cIGZUnknown*> objects;
    lot_->GetLotOccupants(objects);
    std::vector<IDemolishable*> out;
    for (cIGZUnknown* object : objects) {
        void* raw = nullptr;
        if (!object || !object->QueryInterface(kIIDOccupant, &raw) || !raw) continue;
        auto* occupant = static_cast<cISC4Occupant*>(raw);
        out.push_back(g_arena.Of(occupant));
        occupant->Release();
    }
    return out;
}
IDemolishable* Lot::BuildingOccupant() {   // lot slot 48 GetBuilding
    cIGZUnknown* building = lot_->GetBuilding();
    void* raw = nullptr;
    if (!building || !building->QueryInterface(kIIDOccupant, &raw) || !raw) return nullptr;
    auto* occupant = static_cast<cISC4Occupant*>(raw);
    IDemolishable* out = g_arena.Of(occupant);
    occupant->Release();
    return out;
}
bool Lot::BuildingRemovable(int level) {
    IDemolishable* building = BuildingOccupant();
    return !building || Raw(building)->CanRemove(level);
}
bool Lot::BuildingPlain() {
    cSC4LotConfiguration* configuration = NativeLotConfiguration(lot_->GetLotConfiguration());
    return configuration && configuration->IsCompatibleWithWater();
}

// The default occupant filter (cSC4DefaultOccupantFilter): not the interfaces 0x4a10afc2 / 0x8a139184 nor the groups 0x4217,
// 0x4208, 0x421d.
bool DefaultFilterIncludes(cISC4Occupant* occupant) {
    for (std::uint32_t iid : {0x4a10afc2u, 0x8a139184u}) {
        void* raw = nullptr;
        if (occupant->QueryInterface(iid, &raw) && raw) {
            static_cast<cIGZUnknown*>(raw)->Release();
            return false;
        }
    }
    for (std::uint32_t group : {0x4217u, 0x4208u, 0x421du})
        if (occupant->IsOccupantGroup(group)) return false;
    return true;
}

// The demolition filter Φ (demolition.md §4.2; cSC4DemolitionOccupantFilter::IsOccupantIncluded, i386 0x006326f6). Its position
// rectangle (+0xf, +0x10..+0x1c) is applied by OccupantsInRect in rect-scan mode; a foundation passes on GetUsage (vslot 0x24) == 1.
bool PhiIncludes(cISC4Occupant* occupant, const DemolitionFilterState& state) {
    // step 1, i386 0x0063270c: refused only when the realistic filter refuses (it runs the default filter first) while the
    // default filter alone accepts; an occupant the default filter refuses (a pipe) goes on to the later steps.
    const bool byDefault = DefaultFilterIncludes(occupant);
    if (byDefault && !NativeRealisticOccupant(occupant)) {
        if (Debug()) std::fprintf(stderr, "demolition: %08x refused by the realistic filter\n", occupant->GetType());
        return false;
    }
    IDemolishable* adapter = g_arena.Of(occupant);
    if (state.user && !state.user->IsOccupantIncluded(adapter)) return false;
    if (state.active && !occupant->CanRemove(state.mode)) {
        if (Debug()) {
            std::set<std::uint32_t> groups;
            occupant->GetOccupantGroups(groups);
            std::uint32_t zot = 0;
            const bool hasZot = occupant->AsPropertyHolder() && cSCPropertyHelp::GetPropertyValue(occupant->AsPropertyHolder(), 0x48e95539, zot);
            std::fprintf(stderr, "demolition: %08x refused: CanRemove(%d) false, flags %08x zot %d/%u groups", occupant->GetType(), state.mode,
                         occupant->GetFlags(), hasZot, zot);
            for (std::uint32_t g : groups) std::fprintf(stderr, " %x", g);
            std::fprintf(stderr, "\n");
        }
        return false;
    }
    switch (occupant->GetType()) {
    case kDemolishTypeFoundation: {   // i386 0x006326f6: cISC4FoundationOccupant (0xc8fce101) vslot 0x24 GetUsage must be 1
        auto* foundation = dynamic_cast<sc4::cSC4FoundationOccupant*>(occupant);
        return foundation && foundation->GetUsage() == 1;
    }
    case kDemolishTypeBuilding: case kDemolishTypePole: case kDemolishTypeSpecial: case kDemolishTypeProp:
    case kDemolishTypeNetwork: case kDemolishTypeFlora: break;
    default: return false;
    }
    if (state.view && !state.view->IsOccupantIncluded(adapter)) return false;
    // i386 0x00632823: below the surface (view level != 1) a network piece of any surface network type (flags 0x1f4f: every
    // type but pipe 4, power 5 and subway 7; cISC4NetworkOccupant vslot 0x24 HasAnyNetworkFlag) is kept: the bulldozer in the
    // pipe view takes pipes, not the roads drawn over them.
    if (occupant->GetType() == kDemolishTypeNetwork && CityViewLevel() != 1) {
        auto* piece = dynamic_cast<sc4::cSC4NetworkOccupant*>(occupant);
        if (piece && piece->HasAnyNetworkFlag(0x1f4fu)) return false;
    }
    return true;
}

// The demolition utility as a message target: the original registers its +4 view on SL::spMS2 in Init for the tuning reload
// (0xc53d10aa), city init (0x26d31ec1) and demolish request (0xa9ded179) messages; cSC4Demolition::DoMessage answers them.
class DemolitionTarget final : public cIGZMessageTarget2 {
public:
    bool QueryInterface(std::uint32_t, void**) override { return false; }
    std::uint32_t AddRef() override { return 2; }
    std::uint32_t Release() override { return 1; }
    bool DoMessage(cIGZMessage2* message) override {
        cSC4Demolition* demolition = Service();
        if (message->GetType() == sc4::kMessageDemolishRequest) {
            // Windows 0x00466ff0: the payload is a heap block { lot (one reference), flag } the handler gives back.
            struct Request { cSC4Lot* lot; bool clearZone; };
            auto* request = static_cast<Request*>(static_cast<cIGZMessage2Standard*>(message)->GetVoid1());
            if (!request) return true;   // port guard: the original reads the block without a test
            if (request->lot) {
                if (demolition) {
                    Scope scope;
                    demolition->DoMessage(message->GetType(), g_arena.Of(request->lot), request->clearZone);
                }
                request->lot->Release();
            }
            delete request;
            return true;
        }
        if (demolition) demolition->DoMessage(message->GetType());
        return true;   // the original answers true for every message
    }
};
DemolitionTarget g_demolitionTarget;

// ---- the host ------------------------------------------------------------------------------------------------------------
// The view's occupant filter as the demolition filter's view part (IDemolishFilter vslots 0x18 / 0x20 = the occupant filter's).
class ViewDemolishFilter final : public IDemolishFilter {
public:
    ~ViewDemolishFilter() override { Set(nullptr); }
    void Set(cISC4OccupantFilter* filter, cIGZUnknown* held = nullptr) {
        if (held_) held_->Release();
        filter_ = filter;
        held_ = held;
    }
    bool IsOccupantIncluded(IDemolishable* occupant) override { return filter_ && filter_->IsOccupantIncluded(Raw(occupant)); }
    bool IsOccupantTypeIncluded(std::uint32_t type) override { return filter_ && filter_->IsOccupantTypeIncluded(type); }
private:
    cISC4OccupantFilter* filter_ = nullptr;
    cIGZUnknown* held_ = nullptr;
};

class Host final : public IDemolitionHost {
    ViewDemolishFilter viewFilter_;
public:
    void AddNotification(std::uint32_t message) override { if (SL::spMS2) SL::spMS2->AddNotification(&g_demolitionTarget, message); }
    void RemoveNotification(std::uint32_t message) override { if (SL::spMS2) SL::spMS2->RemoveNotification(&g_demolitionTarget, message); }
    void PostOccupantMessage(std::uint32_t message, IDemolishable* occupant, bool) override { Raw(occupant)->PostOccupantMessage(message, 0); }
    sc4::cISCPropertyHolder* TuningExemplar(std::uint32_t group, std::uint32_t instance) override {
        static std::map<std::uint64_t, cISCResExemplar*> cache;   // kept for the process, like the original's tuning reads
        const std::uint64_t key = (static_cast<std::uint64_t>(group) << 32) | instance;
        auto it = cache.find(key);
        if (it == cache.end()) {
            void* raw = nullptr;
            if (!SL::spRM || !SL::spRM->GetResource(cGZPersistResourceKey{0x6534284a, group, instance}, 0xa52160f5, &raw, 0, nullptr)) raw = nullptr;
            it = cache.emplace(key, static_cast<cISCResExemplar*>(raw)).first;
        }
        return it->second ? it->second->AsISCPropertyHolder() : nullptr;
    }
    void CityCells(int& x, int& z) override {
        cSC4City* city = HostCity();
        x = city ? city->CellCountX() : 0;
        z = city ? city->CellCountZ() : 0;
    }
    // DemolishRegion (i386 0x000aedd8): SL::spView3D vslot 0x48 GetCurrentViewFilterInfo, the view's occupant filter (the pipe view
    // lets the bulldozer reach pipes only). The adapter lives until the next sweep asks again.
    IDemolishFilter* ViewOccupantFilter() override {
        viewFilter_.Set(nullptr);
        cIGZUnknown* held = CityViewFilter();   // one reference
        auto* filter = held ? dynamic_cast<cISC4OccupantFilter*>(held) : nullptr;
        if (!filter) {
            if (held) held->Release();
            return nullptr;
        }
        viewFilter_.Set(filter, held);
        return &viewFilter_;
    }
    void ViewBeginSweep() override {}
    bool OccupantAllowedByFilter(IDemolishable* occupant, const DemolitionFilterState& state) override { return PhiIncludes(Raw(occupant), state); }
    bool LocalFilterIncludes(IDemolishable* occupant) override { return DefaultFilterIncludes(Raw(occupant)); }
    // §4.4 step 4: the occupants Φ accepts whose position lies in the cells (x0 * 16 .. (x1 + 1) * 16, all sides inclusive).
    std::vector<IDemolishable*> OccupantsInRect(const DemolitionCellRect& cells, const DemolitionFilterState& state) override {
        std::vector<IDemolishable*> out;
        cISC4OccupantManager* occupants = Occupants();
        if (!occupants) return out;
        const int a[2] = {cells.x0, cells.z0}, b[2] = {cells.x1, cells.z1};
        OccupantList found;
        if (occupants->GetOccupantsByStandardCityCells(found, a, b, 0u, 0xffffffffu)) {
            const float x0 = static_cast<float>(cells.x0) * 16.0f, z0 = static_cast<float>(cells.z0) * 16.0f;
            const float x1 = static_cast<float>(cells.x1 + 1) * 16.0f, z1 = static_cast<float>(cells.z1 + 1) * 16.0f;
            for (cISC4Occupant* occupant : found) {
                float p[3] = {};
                occupant->GetPosition(p);
                if (state.rectScan && (p[0] < x0 || x1 < p[0] || p[2] < z0 || z1 < p[2])) continue;
                if (PhiIncludes(occupant, state)) out.push_back(g_arena.Of(occupant));
            }
        }
        occupants->ReleaseOccupantList(found);
        return out;
    }
    // occupant manager i386 vslot 0xa4 GetOccupantsByStandardCityCells(list, a, b, cSC4OccupantImmovabilityFilter, mode): at most
    // one occupant in the area mode (1), all of them in the per-vertex mode (-1).
    std::vector<IDemolishable*> OccupantsForTerrain(const DemolitionCellRect& cells, int mode) override {
        std::vector<IDemolishable*> out;
        cISC4OccupantManager* occupants = Occupants();
        if (!occupants) return out;
        const int a[2] = {cells.x0, cells.z0}, b[2] = {cells.x1, cells.z1};
        sc4::cSC4OccupantImmovabilityFilter filter;
        filter.AddRef();
        OccupantList found;
        if (occupants->GetOccupantsByStandardCityCells(found, a, b, &filter, static_cast<std::uint32_t>(mode)))
            for (cISC4Occupant* occupant : found) out.push_back(g_arena.Of(occupant));
        occupants->ReleaseOccupantList(found);
        return out;
    }
    bool RemoveOccupant(IDemolishable* occupant, bool shutdown, bool) override {
        cISC4OccupantManager* occupants = Occupants();
        return occupants && occupants->RemoveOccupant(Raw(occupant), shutdown, 0);
    }
    void ReleaseOccupantList(std::vector<IDemolishable*>&) override {}   // the call's arena owns the adapters
    void OccupantManagerCentre(int x, int z, float& a, float& b) override {
        a = static_cast<float>(x) * 16.0f + 8.0f;
        b = static_cast<float>(z) * 16.0f + 8.0f;
    }
    IDemolishableLot* LotAtCell(int x, int z) override { return g_arena.Of(NativeLotAtCell(x, z, false)); }
    IDemolishableLot* LotOfOccupant(IDemolishable* occupant) override {
        float p[3] = {};
        Raw(occupant)->GetPosition(p);
        return g_arena.Of(NativeLotAtCell(static_cast<int>(p[0] / 16.0f), static_cast<int>(p[2] / 16.0f), false));
    }
    std::vector<IDemolishableLot*> LotsInRect(const DemolitionCellRect& cells) override {
        std::vector<IDemolishableLot*> out;
        std::list<cRZAutoRefCount<cSC4Lot>> lots;
        if (cSC4ZoneDeveloper* developer = ZoneDeveloper(); developer && developer->GetLotsInCellRect(lots, cells.x0, cells.z0, cells.x1, cells.z1, false))
            for (const auto& lot : lots) out.push_back(g_arena.Of(lot.get()));
        return out;
    }
    void RemoveLot(IDemolishableLot* lot) override { NativeDeleteLot(Raw(lot)); }
    void CreateLotAt(int x, int z, std::uint8_t orientation) override {
        cSC4ZoneDeveloper* developer = ZoneDeveloper();
        cSC4Lot* made = nullptr;
        if (developer && developer->CreateLotIfPossible(x, z, 1, 1, orientation, made, false, false, nullptr) && made) made->Release();
    }
    int ZoneTypeAt(int x, int z) override { cSC4ZoneManager* zones = Zones(); return zones ? zones->GetZoneType(x, z) : 0; }
    void ClearZones(const DemolitionCellRect& cells) override {   // zone manager slot 11 PlaceZone(region(rect), 0, 1, 1, 0, 1, 1, 0, 0, 0)
        cSC4ZoneManager* zones = Zones();
        if (!zones) return;
        SC4CellRegion<int> region = SC4CellRegion<int>::Make(SC4Rect<int>{cells.x0, cells.z0, cells.x1, cells.z1}, true);
        zones->PlaceZone(region, 0, true, true, false, true, true, nullptr, nullptr, nullptr);
    }
    void LotPrepareRemoval(IDemolishableLot* lot) override { if (cSC4LotDeveloper* d = LotDeveloper()) d->StartDemolishLot(Raw(lot)); }
    void LotFinishRemoval(IDemolishableLot* lot) override { if (cSC4LotDeveloper* d = LotDeveloper()) d->EndDemolishLot(Raw(lot)); }
    void LotSkipRemoval(IDemolishableLot* lot, bool burnt) override { if (cSC4LotDeveloper* d = LotDeveloper()) d->ExplodeLot(Raw(lot), burnt); }
    void NetworkBatch(bool begin) override { if (cSC4NetworkManager* n = Networks()) n->QueueRemovals(begin); }
    void UpdateNetworkManager(const std::vector<IDemolishable*>& networks) override {   // slot 6 DestroyNetworkOccupants
        cSC4NetworkManager* manager = Networks();
        if (!manager) return;
        ilist<cISC4Occupant*> list;
        for (IDemolishable* network : networks) list.push_back(Raw(network));
        manager->DestroyNetworkOccupants(list);
    }
    void NotifyNeighborsNetworkChange(IDemolishable* network) override { if (cSC4NeighborsSimulator* n = Neighbors()) n->DeleteOccupantConnection(Raw(network)); }
    float TerrainHeight(int x, int z) override { cSTETerrain* t = Terrain(); return t ? t->GetAltitudeAtVertex(x, z) : 0.0f; }
    bool TerrainCellSkipped(int x, int z) override {   // terrain vslot 0x128 IsWaterVertex(x, z)
        cSTETerrain* t = Terrain();
        return t && t->IsWaterVertex(static_cast<std::uint32_t>(x), static_cast<std::uint32_t>(z));
    }
    void TerrainLevelCell(int x, int z, float height) override {   // terrain vslot 0x190 SetAltitudeAtVertex(x, z, height)
        if (cSTETerrain* t = Terrain()) t->SetAltitudeAtVertex(x, z, height);
    }
    void TerrainLevelRect(const DemolitionCellRect& cells, float height, std::uint32_t reason) override {   // vslot 0x198
        if (cSTETerrain* t = Terrain()) t->SetAltitude(sc4::TerrainRect{cells.x0, cells.z0, cells.x1, cells.z1}, height, false, reason);
    }
    void TerrainUpdateRect(const DemolitionCellRect& cells, std::uint32_t reason) override {   // vslot 0x228 RedisplayTerrain(1, 1, rect, reason)
        if (cSTETerrain* t = Terrain()) t->RedisplayTerrain(true, true, sc4::TerrainRect{cells.x0, cells.z0, cells.x1, cells.z1}, reason);
    }
    float TerrainHeightAtMetres(float x, float z) override { cSTETerrain* t = Terrain(); return t ? t->GetAltitude(x, z) : 0.0f; }
    bool PropManagerAvailable() override { return Props() != nullptr; }
    bool PropManagerRemove(IDemolishable* prop) override { cSC4PropManager* p = Props(); return p && p->RemovePropA(Raw(prop)); }
    bool NetworkCost(IDemolishable* network, std::int64_t& cost) override {   // network occupant slot 63
        auto* occupant = dynamic_cast<cSC4NetworkOccupant*>(Raw(network));
        if (!occupant) return false;
        cost = occupant->GetCostOfDemolition();
        return true;
    }
    bool BuildingCost(IDemolishable* building, std::int64_t& cost) override {   // GetCostOfOccupantDemolition: property 0x099afacd
        cost = 0;
        cSCPropertyHelp::GetPropertyValue(Raw(building)->AsPropertyHolder(), 0x99afacd, cost);
        return true;
    }
    bool FloraCost(IDemolishable*, std::int64_t& cost) override { cost = 0; return true; }   // flora slot 22: always 0
    // Power poles through cISC4PowerPoleOccupant (QI 0xa8c86142): vslot 10 GetCostOfDemolition, 4 GetNumberOfConnections, 7
    // GetConnectionOccupant, 6 BreakAllConnectionsAtDestination (i386 vtable of cSC4PowerPoleOccupant).
    bool PoleCost(IDemolishable* pole, std::int64_t& cost) override {
        auto* occupant = dynamic_cast<cSC4PowerPoleOccupant*>(Raw(pole));
        if (!occupant) return false;
        cost = occupant->GetCostOfDemolition();
        return true;
    }
    std::vector<IDemolishable*> PoleConnections(IDemolishable* pole) override {
        std::vector<IDemolishable*> out;
        auto* occupant = dynamic_cast<cSC4PowerPoleOccupant*>(Raw(pole));
        if (!occupant) return out;
        for (int i = 0; i < occupant->GetNumberOfConnections(); ++i)
            if (auto* other = dynamic_cast<cSC4PowerPoleOccupant*>(occupant->GetConnectionOccupant(i)))
                out.push_back(g_arena.Of(static_cast<cISC4Occupant*>(other)));
        return out;
    }
    void PoleDetach(IDemolishable* pole) override {
        if (auto* occupant = dynamic_cast<cSC4PowerPoleOccupant*>(Raw(pole))) occupant->BreakAllConnectionsAtDestination(true);
    }
    // a connected pole left without connections goes with the demolished one
    bool IsPlainOccupant(IDemolishable* occupant) override {
        auto* other = dynamic_cast<cSC4PowerPoleOccupant*>(Raw(occupant));
        return other && other->GetNumberOfConnections() == 0;
    }
    IDemolitionEffect* CreateEffect(std::uint32_t effectSet, std::uint32_t index) override;
    void ReleaseEffect(IDemolitionEffect* effect) override;
    // The group effect (demolish_group_small / medium / large: its rumble) at the region's centre.
    void PlayGroupEffect(std::uint32_t index, float x, float height, float z) override {
        cSC4VisualEffect* effect = CreateKeyedEffect(kEffectSetDemolish, index);
        if (!effect) return;
        cS3DTransform source;
        source.flags = 1;
        source.changeCounter = 1;
        source.translation[0] = x;
        source.translation[1] = height;
        source.translation[2] = z;
        effect->SetSourceTransform(source);
        effect->Start(0);
        effect->Release();
    }
    void PlaySound(std::uint32_t soundId) override { PlayGameSound(soundId); }   // the occupant's own demolition sound (0x0a93036f)
    // Windows 0x004672e0: an occupant whose extent times the viewport units per world unit (view utilities +0x15c) is under
    // the render property kDemolishModelThreshold (float 8, default 12) gets no demolition effect.
    float RenderMinimumSize() override {
        auto* properties = dynamic_cast<sc4::cSC4RenderProperties*>(SL::spRenderProperties);
        return properties && properties->NumFloatProperties() > 8 ? properties->FloatValue(8) : 12.0f;
    }
    bool DemolitionEffectsOff() override { return BuiltinModOn("nodemolitionanim"); }
    float ViewScale() override {
        const float world = SL::spViewUtilities ? SL::spViewUtilities->ViewportUnitsToWorldUnits(1.0f) : 0.0f;
        return world > 0.0f ? 1.0f / world : 1.0f;
    }
} g_host;

// A demolition effect (effect set 0x6a3589a0, by index) placed on the occupant it is attached to.
class Effect final : public IDemolitionEffect {
public:
    explicit Effect(cSC4VisualEffect* effect) : effect_(effect) {}
    ~Effect() override { effect_->Release(); }
    // cSC4VisualEffect::SetModelFromOccupant: the occupant's model becomes the source of the effect's geometry-sourced pieces;
    // an occupant without a model gets the effect at its position.
    bool Attach(IDemolishable* occupant) override {
        if (effect_->SetModelFromOccupant(Raw(occupant))) return true;
        float p[3] = {};
        Raw(occupant)->GetPosition(p);
        cS3DTransform source;
        source.flags = 1;
        source.changeCounter = 1;
        source.translation[0] = p[0];
        source.translation[1] = p[1];
        source.translation[2] = p[2];
        effect_->SetSourceTransform(source);
        return true;
    }
    // DoDemolishOccupantEffect (Windows 0x004673b0): the click's ViewportPositionToRay (0x007f9080) as vector parameter 9
    // (origin, direction) through effect vslot 0x2c; a lot of a zone other than none / plopped gets float parameter 4 =
    // kColorGray50 (white * 0.5, initialized at 0x00a71c30) through vslot 0x30.
    void SetViewpoint(int x, int y) override {
        cS3DVector3 ray[2];
        if (SL::spViewUtilities) SL::spViewUtilities->ViewportPositionToRay(x, y, &ray[0].x, &ray[1].x);
        effect_->SetVectorParams(9, ray, 2);
    }
    void SetGrayTint() override {
        static const float kColorGray50[3] = {0.5f, 0.5f, 0.5f};
        effect_->SetFloatParams(4, kColorGray50, 3);
    }
    void Play() override { effect_->Start(0); }
private:
    cSC4VisualEffect* effect_;
};
IDemolitionEffect* Host::CreateEffect(std::uint32_t effectSet, std::uint32_t index) {
    cSC4VisualEffect* effect = CreateKeyedEffect(effectSet, index);
    return effect ? new Effect(effect) : nullptr;
}
void Host::ReleaseEffect(IDemolitionEffect* effect) { delete static_cast<Effect*>(effect); }

}  // namespace

// The city's demolition utility (initialised), for the tutorial's bulldozing of a misplaced building.
sc4::cSC4Demolition* NativeDemolitionService() { return Service(); }

IDemolitionHost* NativeDemolitionHost() { return &g_host; }
cISC4Occupant* DemolitionOccupant(IDemolishable* occupant) { return occupant ? Raw(occupant) : nullptr; }
cSC4NetworkManager* CityNetworkManager() { return Networks(); }
cSC4NeighborsSimulator* CityNeighborsSimulator() { return Neighbors(); }

bool DemolishRegion(bool commit, const DemolitionRegion& region, int privilege, std::uint32_t flags, bool dezone, std::int64_t* cost,
                    cISC4Occupant* clicked, int viewX, int viewY, IDemolishFilter* filter, std::vector<cISC4Occupant*>* demolished) {
    cSC4Demolition* demolition = Service();
    if (!demolition) return false;
    Scope scope;
    std::set<IDemolishable*> taken;
    const bool ok = demolition->DemolishRegion(commit, region, privilege, flags, dezone, filter, cost, demolished ? &taken : nullptr,
                                               g_arena.Of(clicked), viewX, viewY);
    if (demolished) {   // the call's set as the game's occupants (one reference each), before the call's adapters go
        demolished->clear();
        for (IDemolishable* adapter : taken) {
            cISC4Occupant* occupant = Raw(adapter);
            if (!occupant) continue;
            occupant->AddRef();
            demolished->push_back(occupant);
        }
    }
    if (Debug()) {
        std::map<std::uint32_t, std::pair<int, int>> byType;   // type -> seen, gone from the occupant manager (flag 1 cleared)
        for (auto& [occupant, adapter] : g_arena.occupants) {
            auto& tally = byType[occupant->GetType()];
            ++tally.first;
            if (!occupant->IsFlagSet(1)) ++tally.second;
        }
        std::fprintf(stderr, "demolition: %zu lots;", g_arena.lots.size());
        for (auto& [type, tally] : byType) std::fprintf(stderr, " %08x %d/%d", type, tally.second, tally.first);
        std::fprintf(stderr, "\n");
    }
    if (Debug())
        std::fprintf(stderr, "demolition: region %d,%d..%d,%d commit %d privilege %d flags %x -> %d cost %lld\n", region.bounds.x0, region.bounds.z0,
                     region.bounds.x1, region.bounds.z1, commit, privilege, flags, ok, cost ? static_cast<long long>(*cost) : 0LL);
    return ok;
}

bool NativeHasDemolition() { return Service() != nullptr; }

bool DemolishOccupant(bool commit, cISC4Occupant* occupant, std::uint32_t flags, std::int64_t* cost) {
    cSC4Demolition* demolition = Service();
    if (!demolition || !occupant) return false;
    Scope scope;
    std::vector<IDemolishable*> released;
    return demolition->DemolishOccupant(commit, g_arena.Of(occupant), flags, cost, false, &released);
}

bool DemolishLots(bool commit, cSC4Lot* const* lots, int count, int privilege, std::uint32_t flags, bool dezone, std::int64_t* cost) {
    cSC4Demolition* demolition = Service();
    if (!demolition) return false;
    Scope scope;
    std::list<IDemolishableLot*> list;
    for (int i = 0; i < count; ++i)
        if (lots[i]) list.push_back(g_arena.Of(lots[i]));
    return demolition->DemolishLots(commit, list, privilege, flags, dezone, nullptr, cost, nullptr);
}

int NativeModifyTerrainHeight(bool apply, bool perVertex, int x0, int z0, int x1, int z1, float height, cSC4Lot* exempt,
                              std::uint32_t reason) {
    cSC4Demolition* demolition = Service();
    if (!demolition) return 0;
    Scope scope;
    const int changed = demolition->ModifyTerrainHeight(apply, perVertex, x0, z0, x1, z1, height, exempt ? g_arena.Of(exempt) : nullptr, reason);
    if (std::getenv("SC4_LEVELDEBUG"))
        std::fprintf(stderr, "demolition: ModifyTerrainHeight apply %d per-vertex %d vertices %d,%d..%d,%d height %.2f reason %u -> %d\n", apply,
                     perVertex, x0, z0, x1, z1, height, reason, changed);
    return changed;
}

}  // namespace native
