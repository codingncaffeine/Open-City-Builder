// NativeExemplarPatches — exemplar patches (phase 11): the community's way to change single properties of an exemplar
// without replacing the whole record, which NAM 50, CAM 3 and many newer plugins rely on (on Windows through the
// sc4-resource-loading-hooks DLL, LGPL; this is our own implementation of its documented format).
//
// An exemplar patch is a cohort (type 0x05342861) in group 0xb03697d1, any instance, with property 0x0062e78a "Exemplar
// Patch Targets" = group, instance pairs (uint32 list, even length). Every other property of the cohort except the name
// (0x20) goes into each target exemplar (type 0x6534284a) as the game loads it, replacing a property with the same id.
// Several patches on one exemplar apply in the resource list's order (by key within a file), so a later one wins a property
// both set; two patch cohorts with one key are one patch (the record that wins the key). A targets property that is not a
// uint32 list of pairs is reported and the cohort skipped.
#pragma once

#include <cstdint>
#include <map>
#include <tuple>
#include <vector>

namespace native {

// Installs the scan (at the first exemplar load after the resource set-up, every plugin registered) and the hook that
// applies the patches as exemplars load. Call before the app sets up its resources.
void InstallExemplarPatches();

// The patch table, as a scan builds it: for each target exemplar (group, instance), the patch cohorts' keys in order.
using PatchTargets = std::map<std::pair<std::uint32_t, std::uint32_t>, std::vector<std::tuple<std::uint32_t, std::uint32_t, std::uint32_t>>>;
const PatchTargets& ExemplarPatchTargets();

}  // namespace native
