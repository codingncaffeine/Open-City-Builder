#include <cstdint>

#include "sc4/Pedestrian.h"
#include "sc4/RiotPolice.h"
#include "sc4/PlainSerializableAdapter.h"

namespace sc4 {
IPedestrianHost* NewStubIPedestrianHost();   // tools/hosts/IfaceIPedestrianHost.cpp
extern IPedestrianHost* g_loadPedestrianHost;   // tools/city_probe_hostglobals.cpp; the game sets the native one
}  // namespace sc4

cIGZSerializable* CreateCityProbeSerializable7(std::uint32_t classId) {
    switch (classId) {
        case 0x896e75af: {
            auto* object = new sc4::cSC4Pedestrian(sc4::g_loadPedestrianHost ? sc4::g_loadPedestrianHost : sc4::NewStubIPedestrianHost());
            object->AddRef();
            return object;
        }
        case sc4::kGZCLSID_cSC4PedestrianOneShot: {   // the crime layer's standing figures
            auto* object = new sc4::cSC4PedestrianOneShot(sc4::g_loadPedestrianHost ? sc4::g_loadPedestrianHost : sc4::NewStubIPedestrianHost());
            object->AddRef();
            return object;
        }
        case sc4::kGZCLSID_cSC4RiotPolice: {   // a patrol car's figures; Read finds the car
            auto* object = new sc4::cSC4RiotPolice(nullptr, sc4::g_loadPedestrianHost ? sc4::g_loadPedestrianHost : sc4::NewStubIPedestrianHost());
            object->AddRef();
            return object;
        }
        default: return nullptr;
    }
}
