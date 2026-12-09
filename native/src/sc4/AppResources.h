// The application's resource set-up (0x1000b0a3c SetupResources, 0x1000b1f30 SetupPackedFileSegment): every database
// file of the game becomes a segment of the persist resource manager.
#pragma once
#include "rz/cRZString.h"

#include <string>

// @ 0x1000b1f30: opens the database at `path` as a segment and registers it with the resource manager. `multiFile`
// makes it a segment over a directory of databases (class 0x090f8619) instead of one packed file (class 0x086d4a89);
// `onlyDatabases` skips files that are not DBPF databases.
void SetupPackedFileSegment(const cRZString& path, bool multiFile, bool onlyDatabases);
// Native (phase 11): registers the built-in mods' packed file, called by cSC4App::SetupResources after the shipped data and
// before the plugin folders. Header only, so SetupResources links without the code that sets it.
inline void (*g_builtinModsHook)() = nullptr;
// Native (phase 11a): a plugin folder that mod installers write to by default (empty: none), registered between the
// game's Plugins folder and the user's, only when it already exists; databases only, never created, never code plugins.
inline std::string (*g_installerPluginsHook)() = nullptr;
// Native (phase 11): called at the end of cSC4App::SetupResources, every segment registered (the exemplar patch scan).
inline void (*g_resourcesReadyHook)() = nullptr;
