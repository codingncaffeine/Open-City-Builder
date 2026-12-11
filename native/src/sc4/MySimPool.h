// cSC4MySimPool (i386 0x0054e108..0x00550242, SC4Advisors/source/SC4MySimPool.cpp): the sims a player can move into the city.
// The templates are the game's MySim exemplars (type 0x6534284a, group 0x6a297266, exemplar type 0x26) plus the sims imported
// earlier, listed in "<MySim directory>MySims.dat". Import (0x0054e72a) and FindTheSimsInstallation (0x00550242) bring sims over
// from an installation of The Sims; the Mac build finds it with LaunchServices (creator 'TSms'), the PC build in the registry.
#pragma once
#include <string>
#include <cstdint>
#include <vector>

#include "rz/cRZString.h"

class cRZFile;

namespace sc4 {

class cISCPropertyHolder;

// cISC4MySimPool::tMySimTemplate (0x20 bytes)
struct tMySimTemplate {
    std::uint32_t bitmapId = 0;   // +0x00 portrait image instance (group 0x46a006b0); 0 = the bitmap file below
    cRZString bitmapFile;         // +0x04 portrait file in the MySim directory (imported sims)
    cRZString name;               // +0x10
    bool male = false;            // +0x1c
    std::uint8_t zodiac = 0;      // +0x1d 0..11
};

// What the pool asks the game for.
class IMySimPoolHost {
public:
    virtual ~IMySimPoolHost() = default;
    virtual void MySimDirectory(cIGZString& out) = 0;   // SL::spSC4 vslot 0xec GetMySimDirectory
    // SC4LoadExemplarString(out, group, instance, property): the localized string the exemplar's property points at
    virtual bool LoadExemplarString(cIGZString& out, cISCPropertyHolder* exemplar, std::uint32_t property) = 0;
    // The Sims' registry values HKLM\SOFTWARE\Maxis\The Sims SIMS_DATA, else InstallPath (Windows RegQueryValue at
    // 0x005fab10), as a native folder path; false when there is none.
    virtual bool TheSimsRegistryPath(const char* value, std::string& out) { (void)value; (void)out; return false; }
    // Import's face: the gimex factory loads `jpg` (color type 9); a face whose every pixel is within 10 of the top-left one in
    // each channel is refused; else (5,2)-(41,43) is copied into a 36x41 buffer of its color type, three pixels in each corner are
    // set to magenta (255,0,255) and the buffer is saved to `bmp` (quality 100).
    virtual bool MakeImportFace(const std::string& jpg, const std::string& bmp) { (void)jpg; (void)bmp; return false; }
};
IMySimPoolHost* MySimPoolHost();
void SetMySimPoolHost(IMySimPoolHost* host);

class cSC4MySimPool {
public:
    cSC4MySimPool() = default;                                    // 0x0054e1c0
    virtual ~cSC4MySimPool() = default;                           // 0x0054e108
    // vslot 0x1c: the game's templates and the imported sims (read once), copied into `out`
    virtual void GetMySimTemplates(std::vector<tMySimTemplate>& out);   // 0x0054e6a6
    // vslot 0x20 (Windows 0x0043bc40): imports the exported families of The Sims; `count` = how many sims.
    virtual bool Import(std::uint32_t& count);
    // vslot 0x24 (Windows 0x0043b200): The Sims' data folder from the registry (SIMS_DATA, else InstallPath), with a trailing
    // separator, when that folder exists.
    virtual bool FindTheSimsInstallation();

    // the MySims.dat reader (0x0054e220): magic 0x4a32e4aa, then per sim: name (byte length + bytes), male byte, zodiac byte,
    // bitmap file name (byte length + bytes) + ".bmp"
    static void ReadImports(const std::vector<std::uint8_t>& bytes, std::vector<tMySimTemplate>& out);

private:
    void LoadImports();                                           // 0x0054e220
    void ImportFamily(const cRZString& iniPath, const std::string& userData, const std::string& mySimDirectory,
                      const cRZString& maleText, cRZFile& out, std::uint32_t& count);
    bool loaded_ = false;                                         // +0x08
    std::vector<tMySimTemplate> templates_;                       // +0x0c
    cRZString simsPath_;                                          // +0x18 the installation The Sims is in
};

}  // namespace sc4
