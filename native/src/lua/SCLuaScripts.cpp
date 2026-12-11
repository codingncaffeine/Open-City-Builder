#include "sc4/DllMods.h"
#include <string_view>
#include <string>
#include "lua/SCLuaScripts.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>

#include "rz/cRZCmdLine.h"
#include <filesystem>
#include <fstream>
#include <algorithm>
#include <cctype>
#include <iterator>
#include <tuple>
#include "rz/nRZHash.h"

namespace SCLuaHelp {
namespace {

IScriptResources* g_resources = nullptr;
cISCLua* (*g_lookup)(lua_State*) = nullptr;

constexpr int kLuaTypeString = 4;
// A package header is looked for in scripts longer than kPackageSignaturePrefixLen + 10 bytes, within their first 512.
constexpr int kPackageHeaderMinSize = 23;
constexpr std::size_t kPackageHeaderWindow = 0x200;

// The id of a package script ("--#-package:<hex>#" at its very start), or 0.
std::uint32_t PackageId(const std::vector<char>& text) {
    if (static_cast<int>(text.size()) <= kPackageHeaderMinSize || text[0] != '-' || text[1] != '-' || text[2] != '#') return 0;
    // the original ends the window with a NUL at min(size, 512) - 1 and scans "--#%[^#]s"
    const std::size_t window = (text.size() < kPackageHeaderWindow ? text.size() : kPackageHeaderWindow) - 1;
    std::string header;
    for (std::size_t i = 3; i < window && text[i] != '#' && text[i] != '\0'; ++i) header.push_back(text[i]);
    if (header.empty()) return 0;
    cRZCmdLine commandLine(header.c_str());
    cRZString value;
    if (!commandLine.IsSwitchPresent(cRZString("package"), value, true)) return 0;
    return static_cast<std::uint32_t>(std::strtoul(value.ToChar(), nullptr, 16));
}

}  // namespace

void SetScriptResources(IScriptResources* resources) { g_resources = resources; }

namespace {
// The replaced texts (the original keeps them in the cached binary resource objects the loader reads).
using KeyTuple = std::tuple<std::uint32_t, std::uint32_t, std::uint32_t>;
std::map<KeyTuple, std::vector<char>>& Overrides() {
    static std::map<KeyTuple, std::vector<char>> overrides;
    return overrides;
}
KeyTuple Tuple(const cGZPersistResourceKey& key) { return {key.type, key.group, key.instance}; }
bool ReadScriptText(const cGZPersistResourceKey& key, std::vector<char>& text) {
    auto it = Overrides().find(Tuple(key));
    if (it != Overrides().end()) {
        text = it->second;
        return true;
    }
    return g_resources && g_resources->ReadScript(key, text);
}
}  // namespace

int UpdateResourcesFromDirectory(std::uint32_t group, const char* directory) {
    if (!directory) return 0;
    std::vector<std::filesystem::path> files;
    std::error_code error;
    for (std::filesystem::directory_iterator it(directory, error), end; !error && it != end; it.increment(error)) {
        std::string extension = it->path().extension().string();
        for (char& c : extension) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        if (extension == ".lua" && it->is_regular_file(error)) files.push_back(it->path());
    }
    std::sort(files.begin(), files.end());
    int used = 0;
    for (const std::filesystem::path& file : files) {
        const cGZPersistResourceKey key = ScriptKey(group, file.filename().string().c_str());
        std::vector<char> existing;
        if (!ReadScriptText(key, existing)) continue;   // no such script: the file is not used
        std::ifstream in(file, std::ios::binary);
        if (!in) continue;
        std::vector<char> text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        if (text.empty()) {   // the original counts an empty file as used and leaves the resource alone
            ++used;
            continue;
        }
        Overrides()[Tuple(key)] = std::move(text);
        ++used;
    }
    return static_cast<int>(files.size()) - used;
}
void SetScriptHostLookup(cISCLua* (*lookup)(lua_State*)) { g_lookup = lookup; }

std::string ScriptBaseName(const char* path) {
    std::string name = path ? path : "";
    const std::size_t slash = name.find_last_of("/\\:");
    if (slash != std::string::npos) name.erase(0, slash + 1);
    const std::size_t dot = name.rfind('.');
    if (dot != std::string::npos) name.erase(dot);
    return name;
}

cGZPersistResourceKey ScriptKey(std::uint32_t group, const char* name) {
    cGZPersistResourceKey key;
    key.type = kScriptResourceType;
    key.group = group;
    key.instance = nRZHash::CRC24(ScriptBaseName(name).c_str(), false) | 0xff000000u;   // SC4GetResourceIDFromString
    return key;
}

int LoadResourceScript(cISCLua* lua, const cGZPersistResourceKey& key, const char* chunkName) {
    std::vector<char> text;
    if (!ReadScriptText(key, text)) return 2;
    if (text.empty()) return 0;
    return lua->DoBuffer(text.data(), static_cast<int>(text.size()), chunkName);
}

int LoadResourceScript(cISCLua* lua, std::uint32_t group, const char* name) {
    const std::string base = ScriptBaseName(name);
    return LoadResourceScript(lua, ScriptKey(group, name), base.c_str());
}

namespace {
bool g_printMaxisDebug = false;

// _SC4LuaExtensions.dll's IsMaxisScriptDebugOutput: the start-up chatter of Maxis' scripts.
bool IsMaxisScriptDebugOutput(std::string_view text) {
    if (text == "Executing _system.lua..." ||
        text == "NOTE! All tables supporting inheritance through '_parent' field \n\thave to be created via 'TTT' prefix.")
        return true;
    if (text.starts_with("dofile() -- '")) return true;
    return text.starts_with("Tutorial \"") && (text.ends_with("steps.") || text.ends_with("steps. - Not registerd."));
}

// One package script: with _SC4LuaExtensions.dll its chunk is named by its key and the compile is reported.
int LoadPackageScript(cISCLua* lua, const cGZPersistResourceKey& key) {
    if (!native::DllModsOn().luaExtensions) return LoadResourceScript(lua, key, "");
    char name[64];
    std::snprintf(name, sizeof name, "TGI=0x%08x,0x%08x,0x%08x", key.type, key.group, key.instance);
    const int result = LoadResourceScript(lua, key, name);
    if (result == 0 && g_scriptCompiledHook) g_scriptCompiledHook(lua, key);
    return result;
}
}  // namespace

void SetPrintMaxisScriptDebugOutput(bool shown) { g_printMaxisDebug = shown; }

int LoadPackageScripts(cISCLua* lua, std::uint32_t group, std::uint32_t firstPackage) {
    lua->PushNumber(static_cast<double>(group));
    lua->SetGlobal(kResourceGroupGlobal);

    std::vector<cGZPersistResourceKey> keys;
    if (g_resources) g_resources->ListScriptKeys(keys);
    std::map<std::int32_t, std::size_t> packages;   // signed id -> index of the first key that carries it
    for (std::size_t i = 0; i < keys.size(); ++i) {
        if (keys[i].group != group) continue;
        std::vector<char> text;
        if (!ReadScriptText(keys[i], text)) continue;
        const std::uint32_t id = PackageId(text);
        if (id != 0) packages.emplace(static_cast<std::int32_t>(id), i);
    }

    int loaded = 0;
    if (firstPackage != 0) {
        auto first = packages.find(static_cast<std::int32_t>(firstPackage));
        if (first != packages.end() && LoadPackageScript(lua, keys[first->second]) == 0) {
            packages.erase(first);
            loaded = 1;
        }
    }
    for (const auto& package : packages) {
        if (LoadPackageScript(lua, keys[package.second]) == 0) ++loaded;
    }
    // The original subtracts from the map's size after the erase above, so a first package that ran is counted against the
    // result (-1 when everything ran). Its two callers pass no first package.
    return static_cast<int>(packages.size()) - loaded;
}

int LUAExtension_print(lua_State* state) {
    cISCLua* lua = g_lookup ? g_lookup(state) : nullptr;
    if (!lua) return 0;
    static const bool echo = std::getenv("SC4_LUADEBUG") != nullptr;
    const bool log = native::DllModsOn().luaExtensions;   // _SC4LuaExtensions.dll's print: the whole line to the log
    const int count = lua->GetTop();
    lua->GetGlobal("tostring");
    std::string line;
    for (int i = 1; i <= count; ++i) {
        lua->PushValue(-1);
        lua->PushValue(i);
        lua->RawCall(1, 1);
        const char* text = lua->ToString(-1);
        if (!text) lua->Error("`tostring' must return a string to `print'");
        if (echo && !log) std::fprintf(stderr, "lua: print: %s\n", text);   // the original outputs nothing
        if (log && text) {
            if (i == 1 && !g_printMaxisDebug && IsMaxisScriptDebugOutput(text)) {
                lua->Pop(1);
                return 0;
            }
            if (i > 1) line += '\t';
            line += text;
        }
        lua->Pop(1);
    }
    if (log) std::fprintf(stderr, "lua: print: %s\n", line.c_str());
    return 0;
}

int LUAExtension_dofile_from_resource(lua_State* state) {
    cISCLua* lua = g_lookup ? g_lookup(state) : nullptr;
    if (!lua) return 0;
    if (lua->GetTop() > 0 && lua->Type(-1) == kLuaTypeString) {
        lua->GetGlobal(kResourceGroupGlobal);
        const std::uint32_t group = lua->IsNumber(-1) ? static_cast<std::uint32_t>(static_cast<std::int64_t>(lua->ToNumber(-1))) : 0;
        lua->Pop(1);
        const char* name = lua->ToString(-1);
        if (name && LoadResourceScript(lua, group, name) == 0) {
            lua->PushNumber(0.0);
            return 1;
        }
    }
    lua->PushNil();
    return 1;
}

}  // namespace SCLuaHelp
