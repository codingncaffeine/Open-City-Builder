// NativeCustomBudgetDepartments — CustomBudgetDepartments.dll's budget departments declared by building exemplars,
// natively (phase 11c), on when the DLL is in a Plugins folder.
#pragma once

namespace native {

// Subscribes to city init / shutdown, building insert / remove, city load / save and the new month. Call once the message
// server exists.
void InstallCustomBudgetDepartments();

}  // namespace native
