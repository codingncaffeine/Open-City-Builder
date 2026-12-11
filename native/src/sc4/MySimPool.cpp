#include "sc4/MySimPool.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

#include "gz/cGZPersistResourceKey.h"
#include "gz/cIGZPersistResourceKeyList.h"
#include "gz/cIGZPersistResourceManager.h"
#include "platform/Unwired.h"
#include "rz/cRZFile.h"
#include "rz/cRZIniFile.h"
#include "sc4/SLString.h"
#include "rz/cRZSysServPtr.h"
#include "sc4/Exemplar.h"
#include "sc4/SCPropertyHelp.h"

namespace sc4 {
namespace {
using ResourceManagerPtr = cRZSysServPtr<cIGZPersistResourceManager, 0x056b906e, 0x656b8efc>;
IMySimPoolHost* g_host = nullptr;

constexpr std::uint32_t kExemplarType = 0x6534284a, kMySimGroup = 0x6a297266;
constexpr std::uint32_t kPropExemplarType = 0x10, kExemplarTypeMySim = 0x26;
constexpr std::uint32_t kPropBitmap = 0xea296f8d, kPropNameString = 0xca416b3f, kPropName = 0xea296f8f;
constexpr std::uint32_t kPropMale = 0xea296f91, kPropZodiac = 0xea296f90;
constexpr std::uint32_t kImportsMagic = 0x4a32e4aa;
// _kZodiacStringIDs (Windows 0x00a85aa4, after the magic): the sign names in group 0x6a231eaa
constexpr std::uint32_t kZodiacGroup = 0x6a231eaa;
constexpr std::uint32_t kZodiacStringIds[12] = {0xea822e90, 0xca822e93, 0xca822e97, 0xaa822e9b, 0xca822ea4, 0xaa822ea8,
                                                0xca822eac, 0xca822eaf, 0xca822eb3, 0x6a822eb6, 0x6a822eb9, 0xea822ebd};

// 0x0054e524: a MySim exemplar of the game's packages becomes a template (bitmap, localized name or the plain name, sex,
// zodiac sign).
void EnumKeysCallback(const cGZPersistResourceKey& key, void* context) {
    if (key.group != kMySimGroup) return;
    auto* templates = static_cast<std::vector<tMySimTemplate>*>(context);
    ResourceManagerPtr manager;
    if (!manager.get()) return;
    void* raw = nullptr;
    if (!manager->GetResource(key, kGZIID_cISCResExemplar, &raw, 0, nullptr) || !raw) return;
    auto* exemplar = static_cast<cISCResExemplar*>(raw);
    cISCPropertyHolder* holder = exemplar->AsISCPropertyHolder();
    std::uint32_t type = 0;
    if (holder && cSCPropertyHelp::GetPropertyValue(holder, kPropExemplarType, type) && type == kExemplarTypeMySim) {
        tMySimTemplate sim;
        sim.bitmapFile = cRZString("");
        cSCPropertyHelp::GetPropertyValue(holder, kPropBitmap, sim.bitmapId);
        if (!g_host || !g_host->LoadExemplarString(sim.name, holder, kPropNameString))
            cSCPropertyHelp::GetPropertyValue(holder, kPropName, sim.name);
        bool male = false;
        cSCPropertyHelp::GetPropertyValue(holder, kPropMale, male);
        sim.male = male;
        cSCPropertyHelp::GetPropertyValue(holder, kPropZodiac, sim.zodiac);
        templates->push_back(sim);
    }
    exemplar->Release();
}
}  // namespace

IMySimPoolHost* MySimPoolHost() { return g_host; }
void SetMySimPoolHost(IMySimPoolHost* host) { g_host = host; }

void cSC4MySimPool::GetMySimTemplates(std::vector<tMySimTemplate>& out) {
    if (!loaded_) {
        ResourceManagerPtr manager;
        cIGZPersistResourceKeyList* keys = nullptr;
        if (manager.get() && manager->GetAvailableResourceListForType(&keys, kExemplarType) != 0 && keys) {
            keys->EnumKeys(&EnumKeysCallback, &templates_);
        }
        if (keys) keys->Release();
        LoadImports();
        loaded_ = true;
    }
    out = templates_;
}

void cSC4MySimPool::ReadImports(const std::vector<std::uint8_t>& bytes, std::vector<tMySimTemplate>& out) {
    std::size_t at = 0;
    auto read = [&](void* to, std::size_t n) {
        if (at + n > bytes.size()) return false;
        if (n) std::memcpy(to, bytes.data() + at, n);
        at += n;
        return true;
    };
    std::uint32_t magic = 0;
    if (!read(&magic, 4) || magic != kImportsMagic) return;
    tMySimTemplate sim;   // one record reused, as the original (its bitmap id stays 0)
    for (;;) {
        std::uint8_t length = 0, flag = 0;
        char text[256];
        if (!read(&length, 1) || !read(text, length)) break;
        sim.name = cRZString(std::string(text, length).c_str());
        if (!read(&flag, 1)) break;
        sim.male = flag != 0;
        if (!read(&flag, 1)) break;
        sim.zodiac = flag;
        if (!read(&length, 1) || !read(text, length)) break;
        sim.bitmapFile = cRZString(std::string(text, length).c_str());
        sim.bitmapFile.AppendString(cRZString(".bmp"));
        out.push_back(sim);
    }
}

void cSC4MySimPool::LoadImports() {
    if (!g_host) return;
    cRZString directory;
    g_host->MySimDirectory(directory);
    std::string path(directory.ToChar());
    path += "MySims.dat";
    cRZFile file{cRZString(path.c_str())};
    if (!file.Open(1, 2, 1)) return;
    std::vector<std::uint8_t> bytes(file.Length());
    if (!bytes.empty() && !file.Read(bytes.data(), static_cast<std::uint32_t>(bytes.size()))) bytes.clear();
    file.Close();
    ReadImports(bytes, templates_);
}

// Windows 0x0043bc40 (Mac i386 0x0054e7f4). For UserData, UserData2 .. UserData99 of The Sims' data folder: every Export/*.pub
// family file is decoded (its first length - 4 bytes, each XORed with the previous encoded byte, starting with 0xbf) into a .ini
// beside it; the .ini names the family's web page folder (FamilyDescription / WebPages) and its members (FamilyInfo:
// sims_family_name, sims_family_nummembers, sims_familymember<N>_name / _gender / _zodiac / _guid). Each member whose face
// (UserData<n>/Web Pages/<folder>/FamilyGFX/family<N>_face.jpg) converts becomes a MySims.dat record: "<name> <family>", male when
// the gender is the localized "Male" string, the zodiac sign whose localized name matches (0 when none does) and the face file
// "<name>_<guid hex>" in the MySim folder. MySims.dat is written anew (magic first) with only this import's sims; the .ini goes.
bool cSC4MySimPool::Import(std::uint32_t& count) {
    count = 0;
    const cSLString maleText(0xea231e96, 0x6a7630c6, true);
    if (!FindTheSimsInstallation() || !g_host) return false;
    cRZString directory;
    g_host->MySimDirectory(directory);
    const std::string mySimDirectory(directory.ToChar(), directory.Strlen());
    std::error_code error;
    if (!std::filesystem::is_directory(mySimDirectory, error)) std::filesystem::create_directories(mySimDirectory, error);
    cRZFile out{cRZString((mySimDirectory + "MySims.dat").c_str())};
    if (!out.Open(2, 1, 1)) return false;
    const std::uint32_t magic = kImportsMagic;
    if (!out.Write(&magic, 4)) return false;
    const std::string sims(simsPath_.ToChar(), simsPath_.Strlen());

    for (int folder = 1; folder != 100; ++folder) {
        const std::string userData = folder == 1 ? sims + "UserData" : sims + "UserData" + std::to_string(folder);
        if (!std::filesystem::is_directory(userData, error)) continue;
        std::vector<std::string> families;
        for (std::filesystem::directory_iterator it(userData + "/Export", error), end; !error && it != end; it.increment(error)) {
            std::string extension = it->path().extension().string();
            for (char& c : extension) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            if (extension == ".pub") families.push_back(it->path().string());
        }
        error.clear();
        std::sort(families.begin(), families.end());
        for (const std::string& pub : families) {
            const std::string ini = pub.substr(0, pub.size() - 4) + ".ini";
            bool decoded = false;
            {
                cRZFile in{cRZString(pub.c_str())};
                if (in.Open(1, 2, 1) && in.Length() >= 4) {
                    std::vector<std::uint8_t> bytes(in.Length() - 4);
                    const bool read = bytes.empty() || in.Read(bytes.data(), static_cast<std::uint32_t>(bytes.size()));
                    in.Close();
                    if (read) {
                        std::uint8_t previous = 0xbf;
                        for (std::uint8_t& b : bytes) {
                            const std::uint8_t encoded = b;
                            b = static_cast<std::uint8_t>(previous ^ encoded);
                            previous = encoded;
                        }
                        cRZFile text{cRZString(ini.c_str())};
                        if (text.Open(2, 1, 1)) {
                            decoded = bytes.empty() || text.Write(bytes.data(), static_cast<std::uint32_t>(bytes.size()));
                            text.Close();
                        }
                    }
                }
            }
            if (decoded) ImportFamily(cRZString(ini.c_str()), userData, mySimDirectory, maleText, out, count);
            cRZFile::Remove(cRZString(ini.c_str()));
        }
    }
    out.Close();
    if (count == 0) return false;
    if (loaded_) {   // the templates are read again, with the new imports
        templates_.clear();
        loaded_ = false;
    }
    return true;
}

void cSC4MySimPool::ImportFamily(const cRZString& iniPath, const std::string& userData, const std::string& mySimDirectory,
                                 const cRZString& maleText, cRZFile& out, std::uint32_t& count) {
    cRZIniFile ini(iniPath);
    cRZString webPages;
    if (!ini.ReadEntry(cRZString("FamilyDescription"), cRZString("WebPages"), webPages)) return;
    std::string folder(webPages.ToChar(), webPages.Strlen());
    if (!folder.empty() && folder.back() == '/') folder.pop_back();
    const std::string faces = userData + "/Web Pages/" + folder + "/FamilyGFX/";
    int members = 0;
    if (!ini.ReadNumber(cRZString("FamilyInfo"), cRZString("sims_family_nummembers"), members)) return;
    cRZString familyName;
    ini.ReadEntry(cRZString("FamilyInfo"), cRZString("sims_family_name"), familyName);
    char key[64];
    for (int member = 1; member <= members; ++member) {
        cRZString name, gender, zodiac;
        std::snprintf(key, sizeof key, "sims_familymember%d_name", member);
        if (!ini.ReadEntry(cRZString("FamilyInfo"), cRZString(key), name)) continue;
        std::snprintf(key, sizeof key, "sims_familymember%d_gender", member);
        if (!ini.ReadEntry(cRZString("FamilyInfo"), cRZString(key), gender)) continue;
        std::snprintf(key, sizeof key, "sims_familymember%d_zodiac", member);
        if (!ini.ReadEntry(cRZString("FamilyInfo"), cRZString(key), zodiac)) continue;
        zodiac.MakeLower();
        int guid = 0;
        std::snprintf(key, sizeof key, "sims_familymember%d_guid", member);
        if (!ini.ReadNumber(cRZString("FamilyInfo"), cRZString(key), guid)) continue;
        char faceName[512];
        std::snprintf(faceName, sizeof faceName, "%s_%x", name.ToChar(), static_cast<unsigned>(guid));
        char jpg[64];
        std::snprintf(jpg, sizeof jpg, "family%d_face.jpg", member);
        if (!g_host->MakeImportFace(faces + jpg, mySimDirectory + faceName + ".bmp")) continue;

        std::string fullName(name.ToChar(), name.Strlen());
        fullName += " ";
        fullName.append(familyName.ToChar(), familyName.Strlen());
        std::uint8_t length = static_cast<std::uint8_t>(fullName.size());
        out.Write(&length, 1);
        out.Write(fullName.data(), length);
        const std::uint8_t male = gender.IsEqualToStringRef(maleText, false) ? 1 : 0;
        out.Write(&male, 1);
        std::uint8_t sign = 0;   // an unknown sign is reported to no one and stays 0
        for (std::uint8_t i = 0; i < 12; ++i) {
            cSLString signName(kZodiacGroup, kZodiacStringIds[i], true);
            signName.MakeLower();
            if (std::strcmp(signName.ToChar(), zodiac.ToChar()) == 0) {
                sign = i;
                break;
            }
        }
        out.Write(&sign, 1);
        length = static_cast<std::uint8_t>(std::strlen(faceName));
        out.Write(&length, 1);
        out.Write(faceName, length);
        ++count;
    }
}

bool cSC4MySimPool::FindTheSimsInstallation() {
    simsPath_ = cRZString("");
    if (!g_host) return false;
    std::string path;
    if (!g_host->TheSimsRegistryPath("SIMS_DATA", path) && !g_host->TheSimsRegistryPath("InstallPath", path)) return false;
    if (!path.empty() && path.back() != '/') path += '/';
    std::error_code error;
    if (!std::filesystem::is_directory(path, error)) return false;
    simsPath_ = cRZString(path.c_str());
    return true;
}

}  // namespace sc4
