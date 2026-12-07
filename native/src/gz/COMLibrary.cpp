#include "gz/COMLibrary.h"

#include <dlfcn.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>


bool cGZCOMLibrary::QueryInterface(std::uint32_t iid, void** out) {
    if (iid != 1 && iid != kGZIID_cIGZCOMLibrary) return false;
    *out = this;
    AddRef();
    return true;
}

bool cGZCOMLibrary::Load(cIGZCOM* com) {
    if (loaded_) return true;
    const bool debug = std::getenv("SC4_DEBUG") != nullptr;
    void* module = dlopen(path_.ToChar(), RTLD_NOW | RTLD_LOCAL);
    if (!module) {
        if (debug) std::fprintf(stderr, "Failed to load the requested library \"%s\": %s\n", path_.ToChar(), dlerror());
        return false;
    }
    loaded_ = true;
    handle_ = module;
    ownsModule_ = true;
    using GetDirector = cIGZCOMDirector* (*)();
    auto entry = reinterpret_cast<GetDirector>(dlsym(module, "GZDllGetGZCOMDirector"));
    if (!entry) {
        MarkUnloaded();
        return false;
    }
    cIGZCOMDirector* director = entry();
    if (!director) {
        if (debug) std::fprintf(stderr, "cGZCOMLibrary::Load: Failed to aquire GZCOM director from library: \"%s\"\n", path_.ToChar());
        MarkUnloaded();
        return false;
    }
    director_ = director;
    if (director->InitializeCOM(com, path_)) return true;
    if (debug) std::fprintf(stderr, "cGZCOMLibrary::Load: GZCOM Director failed initialization in library: \"%s\"\n", path_.ToChar());
    MarkUnloaded();
    return false;
}

void cGZCOMLibrary::MarkUnloaded() {
    if (!loaded_) return;
    director_ = nullptr;
    if (ownsModule_ && handle_) dlclose(handle_);
    handle_ = nullptr;
    ownsModule_ = false;
    loaded_ = false;
}

bool cGZCOMLibrary::operator<(const cGZCOMLibrary& other) const {
    cRZString theirs;
    other.GetPath(theirs);
    const std::size_t mine = path_.Strlen(), their = theirs.Strlen();
    const std::size_t common = mine < their ? mine : their;
    if (common != 0) {
        const int order = std::memcmp(path_.Data(), theirs.Data(), common);
        if (order != 0) return order < 0;
    }
    return their > mine;
}
