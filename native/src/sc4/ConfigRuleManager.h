// cSC4ConfigRuleManager (GZCOM class 0x0a1d8285, iid 0x0a1d8284; i386 0x0050ea0c..0x005118d2) and cSC4RuleParser (SC4RuleParser.cpp,
// i386 0x003df1d4.. / 0x00763..0x00768): the machine rules of "Graphics Rules.sgr" (the game's data folder, which includes "Video
// Cards.sgr") and the player's "Graphics Options.sgr" (the user data folder).
//
// The rules file is the nSCRes command language with these commands:
//   rule NAME [-any] [-partial] ... end / partialRule [NAME] [-any] ... end   (blocks; they nest)
//     has FLAG / hasNo FLAG, stringMatch KEY PATTERN / stringNotMatch KEY PATTERN (wildcards, case-insensitive),
//     atLeast KEY N / atMost KEY N, property NAME VALUE (a render property), option GROUP SETTING
//   optionGroup GROUP ... end: option SETTING starts that setting's properties, property NAME VALUE adds to it
//   vendor NAME ID... ... end: card ID NAME names the card whose PCI ids the machine information carries
// ApplyRules walks the rules in order: a rule whose conditions hold applies its properties and option settings; a full rule
// that applied ends its level (its later siblings are skipped), a partial one does not; a rule that fails skips its children.
// Each option group's settings are property sets: the Graphic Options choices (ApplyOptionGroupSetting) and the rules' option
// lines (the automatic setting, GetOptionGroupAutoSetting) both go through them.
// The machine information (GatherInformation) is the platform's: ConfigRuleServices::gatherInformation fills it.
#pragma once
#include "platform/Hook.h"
#include <bitset>
#include <memory>
#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "sc4/App.h"

class cRZTextFile;

namespace sc4 {

class cSC4RenderProperties;

// tSC4ConfigFlags / tSC4ConfigStrings / tSC4ConfigNumbers: the tables _kParseConfigFlags 0x00bdf040, _kParseConfigStrings
// 0x00bdf080, _kParseConfigNumbers 0x00bdf120.
enum ConfigFlag : int {
    kConfigHardwareDriver = 0, kConfigDXT, kConfigFullscreen, kConfigMMX, kConfigFPU, kConfigBackingStore, kConfigForcedFSAA,
    kConfigFlagCount
};
enum ConfigString : int {
    kConfigUserName = 0, kConfigAppName, kConfigVersion, kConfigOSVersion, kConfigComputerName, kConfigCPU, kConfigSGLDriverName,
    kConfigSGLDriverVersion, kConfigDriverName, kConfigDriverVersion, kConfigCardName, kConfigCardVersion, kConfigCardIdentity,
    kConfigSoundDriverName, kConfigSoundCardName, kConfigBuildType, kConfigStringCount
};
enum ConfigNumber : int {
    kConfigCPUSpeed = 0, kConfigMemory, kConfigFreeMemory, kConfigScreenWidth, kConfigScreenHeight, kConfigScreenBPP,
    kConfigVideoMemory, kConfigTextureMemory, kConfigTextureStages, kConfigBogoFPS, kConfigBogoMPPS, kConfigNumberCount
};

// The manager's machine information (+0x24 flags, +0x28 16 strings, +0x34 11 numbers).
struct ConfigInformation {
    std::bitset<kConfigFlagCount> flags;
    std::vector<std::string> strings = std::vector<std::string>(kConfigStringCount);
    std::vector<float> numbers = std::vector<float>(kConfigNumberCount, 0.0f);
};

// cSC4PropertySet (0x24 bytes): render property index -> value, per type; Apply (i386 0x0050f8d0) sets them in that order.
struct cSC4PropertySet {
    std::vector<std::pair<int, bool>> bools;     // +0
    std::vector<std::pair<int, int>> ints;       // +0xc
    std::vector<std::pair<int, float>> floats;   // +0x18
    void Apply(cSC4RenderProperties* properties) const;
};

// cSC4ConfigRule (0x74 bytes).
struct cSC4ConfigRule {
    std::string name;                                       // +0
    int depth = 0;                                          // +4: how many rule blocks enclose it
    bool partial = false;                                   // +8
    bool any = false;                                       // +9
    std::bitset<kConfigFlagCount> flagValues, flagMask;     // +0xc / +0x10 (has sets both bits, hasNo only the mask)
    std::vector<std::pair<int, std::string>> stringMatch;   // +0x14
    std::vector<std::pair<int, std::string>> stringNotMatch;// +0x20
    std::vector<std::pair<int, int>> atLeast;               // +0x2c
    std::vector<std::pair<int, int>> atMost;                // +0x38
    cSC4PropertySet properties;                             // +0x44
    std::vector<std::pair<int, int>> options;               // +0x68: option group -> its automatic setting
};

// cSC4OptionGroup: the automatic setting (+0) and each setting's property set (+4).
struct cSC4OptionGroup {
    int autoSetting = 0;
    std::vector<cSC4PropertySet> settings;
};

struct ConfigRuleServices {
    platform::Hook<"ConfigRuleServices::gatherInformation", void(ConfigInformation& info, cSC4RenderProperties* properties)> gatherInformation;
    platform::Hook<"ConfigRuleServices::dataDirectory", std::string()> dataDirectory;       // SL::DataDirectory, with its trailing separator
    platform::Hook<"ConfigRuleServices::userDataDirectory", std::string()> userDataDirectory;   // SL::UserDataDirectory, with its trailing separator
    platform::Hook<"ConfigRuleServices::firstTime", bool()> firstTime;
    // the "-writeLog" switch's value (true when the switch is present)
    platform::Hook<"ConfigRuleServices::writeLogSwitch", bool(std::string& value)> writeLogSwitch;
    platform::Hook<"ConfigRuleServices::preferences", const std::uint8_t*()> preferences;   // cISC4App vslot 0x98 (null without an app)                  // the preference byte +0xf0c (video auto-configure): "prefsFirstTime"
};
ConfigRuleServices& GetConfigRuleServices();

// What one parse of the rule files produced (cSC4RuleParser +0x98 rules, +0xb0 option groups, +0xd0 card found, +0xd8 vendor,
// +0xe4 card).
struct ConfigRuleParse {
    std::vector<cSC4ConfigRule> rules;
    std::vector<cSC4OptionGroup> groups;
    bool cardFound = false;
    std::string vendorName, cardName;
};
// Parses the files in order ({path, required}) with the vendor / device ids to look the card up by; false when a required file
// failed. The variable prefsFirstTime is set first.
bool ParseConfigRuleFiles(const std::vector<std::pair<std::string, bool>>& files, cSC4RenderProperties* properties,
                          std::uint32_t vendorId, std::uint32_t deviceId, bool firstTime, ConfigRuleParse& out, std::string* error = nullptr);

class cSC4ConfigRuleManager final : public IVideoOptionStore {
public:
    cSC4ConfigRuleManager();
    ~cSC4ConfigRuleManager();
    static constexpr std::uint32_t kCLSID = 0x0a1d8285, kIID = 0x0a1d8284;

    // IVideoOptionStore = cISC4ConfigRuleManager: vslots 0xc Init, 0x10 SetOptionsFromConfiguration, 0x18
    // ApplyOptionGroupSetting, 0x1c GetOptionGroupAutoSetting.
    void SetRenderProperties(cSC4RenderProperties* properties) override { Init(properties); }
    void Initialize() override { SetOptionsFromConfiguration(); }
    void SetOption(int group, int setting) override { ApplyOptionGroupSetting(group, setting); }
    int GetOption(int group) override { return GetOptionGroupAutoSetting(group); }

    void Init(cSC4RenderProperties* properties);                 // i386 0x005118d2
    void SetOptionsFromConfiguration();                          // i386 0x00510576
    void ApplyOptionGroupSetting(int group, int setting);        // i386 0x0050f9ae
    int GetOptionGroupAutoSetting(int group) const;              // i386 0x0050fa2a

    void GatherInformation();                                    // i386 0x00510ab8
    bool ParseConfigFile();                                      // i386 0x00510718
    void SetFallbackRules();                                     // i386 0x0051159a
    void ApplyRules();                                           // i386 0x0050fd20
    bool RuleApplies(const cSC4ConfigRule& rule) const;          // i386 0x0050fbee
    bool RuleAppliesMatchAll(const cSC4ConfigRule& rule) const;  // i386 0x0050fa60
    bool RuleAppliesMatchAny(const cSC4ConfigRule& rule) const;  // i386 0x0050f73e

    ConfigInformation& Information() { return info_; }
    const std::vector<cSC4ConfigRule>& Rules() const { return rules_; }
    std::vector<cSC4ConfigRule>& MutableRules() { return rules_; }
    const std::vector<cSC4OptionGroup>& Groups() const { return groups_; }
    std::vector<cSC4OptionGroup>& MutableGroups() { return groups_; }
    const std::vector<std::string>& Applied() const { return applied_; }   // dev: the rule names ApplyRules took, in order
    bool UsedFallbackRules() const { return fallback_; }
    const std::string& LogPath() const { return logPath_; }   // the configuration log written by SetOptionsFromConfiguration

    void LogConfigInfo();                                        // Windows 0x007cef40
    void LogOptionsAndProperties();                              // Windows 0x007ce260

private:
    std::vector<cSC4ConfigRule> rules_;          // +0xc
    std::vector<cSC4OptionGroup> groups_;        // +0x18
    ConfigInformation info_;                     // +0x24 / +0x28 / +0x34
    cSC4RenderProperties* properties_ = nullptr; // +0x40
    std::vector<std::string> applied_;
    bool fallback_ = false;
    std::unique_ptr<cRZTextFile> log_;           // +0x6c: "<computer name>-config-log.txt"
    std::string logPath_;
    void LogLine(const char* format, ...);       // +0x58 Sprintf, then cRZTextFile::WriteLine (CRLF)
};

}  // namespace sc4
