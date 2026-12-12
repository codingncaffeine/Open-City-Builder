#include "sc4/ConfigRuleManager.h"

#include <cstdio>
#include <cctype>
#include <cstdarg>
#include <cstdlib>
#include <ctime>
#include <utility>

#include "rz/PathUtils.h"
#include "rz/cRZDate.h"
#include "rz/cRZString.h"
#include "rz/cRZTextFile.h"
#include "sc4/RenderProperties.h"
#include "sc4/SCResParser.h"

namespace sc4 {

ConfigRuleServices& GetConfigRuleServices() {
    static ConfigRuleServices services;
    return services;
}

void cSC4PropertySet::Apply(cSC4RenderProperties* properties) const {   // i386 0x0050f8d0: vslots 0x24 / 0x28 / 0x2c
    if (!properties) return;
    for (const auto& [index, value] : bools) properties->SetBoolValue(static_cast<std::uint32_t>(index), value);
    for (const auto& [index, value] : ints) properties->SetIntValue(static_cast<std::uint32_t>(index), value);
    for (const auto& [index, value] : floats) properties->SetFloatValue(static_cast<std::uint32_t>(index), value);
}

// ===================================================================================================================
// cSC4RuleParser and its commands (SC4RuleParser.cpp)
// ===================================================================================================================

namespace {

using nSCRes::Args;
using nSCRes::cEnumParseInfo;
using nSCRes::cParseError;

constexpr cEnumParseInfo kParseConfigFlags[] = {   // 0x00bdf040
    {"hardwareDriver", 0}, {"DXT", 1}, {"fullscreen", 2}, {"MMX", 3}, {"FPU", 4}, {"backingStore", 5}, {"forcedFSAA", 6}, {nullptr, 0},
};
constexpr cEnumParseInfo kParseConfigStrings[] = {   // 0x00bdf080
    {"userName", 0}, {"appName", 1}, {"version", 2}, {"osVersion", 3}, {"computerName", 4}, {"CPU", 5}, {"sglDriverName", 6},
    {"sglDriverVersion", 7}, {"driverName", 8}, {"driverVersion", 9}, {"cardName", 10}, {"cardVersion", 11}, {"cardIdentity", 12},
    {"soundDriverName", 13}, {"soundCardName", 14}, {"buildType", 15}, {nullptr, 0},
};
constexpr cEnumParseInfo kParseConfigNumbers[] = {   // 0x00bdf120
    {"cpuSpeed", 0}, {"memory", 1}, {"freeMemory", 2}, {"screenWidth", 3}, {"screenHeight", 4}, {"screenBPP", 5}, {"videoMemory", 6},
    {"textureMemory", 7}, {"textureStages", 8}, {"bogoFPS", 9}, {"bogoMPPS", 10}, {nullptr, 0},
};

class cSC4RuleParser final : public nSCRes::cCommandParser {
public:
    void RegisterCommands() override;     // i386 0x003df230
    void ParseBegin() override {          // i386 0x003df79e (the render properties are the manager's)
        cCommandParser::ParseBegin();
        depth = 0;
        result.rules.clear();
        result.groups.clear();
        currentGroup = -1;
        result.cardFound = false;
    }
    cSC4ConfigRule& CurrentRule() {       // i386 0x00763f7e
        if (ruleStack.empty()) throw cParseError("Not inside a rule");
        return result.rules[static_cast<std::size_t>(ruleStack.back())];
    }
    cSC4PropertySet& CurrentSetting() {
        if (currentGroup < 0) throw cParseError("Not inside an option group");
        cSC4OptionGroup& group = result.groups[static_cast<std::size_t>(currentGroup)];
        if (currentSetting < 0 || static_cast<std::size_t>(currentSetting) >= group.settings.size())
            throw cParseError("Property before an option");
        return group.settings[static_cast<std::size_t>(currentSetting)];
    }

    cSC4RenderProperties* properties = nullptr;   // +0xc4
    int depth = 0;                                 // +0x94
    std::vector<int> ruleStack;                    // +0xa4
    int currentGroup = -1, currentSetting = -1;    // +0xbc / +0xc0
    std::uint32_t vendorId = 0, deviceId = 0;      // +0xc8 / +0xcc
    ConfigRuleParse result;
};

// AddOptionToSet (i386 0x003df39c): the name is looked up as a bool, an int, then a float render property (vslots 0x30 / 0x34 /
// 0x38); false when none knows it.
bool AddOptionToSet(cSC4RenderProperties* properties, cSC4PropertySet& set, const std::string& name, const std::string& value) {
    if (!properties) return false;
    std::uint32_t index = properties->BoolPropertyIDFromName(name.c_str());
    if (static_cast<std::int32_t>(index) >= 0) {
        set.bools.emplace_back(static_cast<int>(index), nSCRes::ParseBool(value));
        return true;
    }
    index = properties->IntPropertyIDFromName(name.c_str());
    if (static_cast<std::int32_t>(index) >= 0) {
        set.ints.emplace_back(static_cast<int>(index), nSCRes::ParseInt(value));
        return true;
    }
    index = properties->FloatPropertyIDFromName(name.c_str());
    if (static_cast<std::int32_t>(index) < 0) return false;
    set.floats.emplace_back(static_cast<int>(index), nSCRes::ParseFloat(value));
    return true;
}

const std::string& Arg(const Args& args, const std::vector<int>& indices, std::size_t n) { return args[static_cast<std::size_t>(indices[n])]; }

// ---- inside a rule ------------------------------------------------------------------------------------------------
class cPropertyCommand final : public nSCRes::cSimpleCommandT<cSC4RuleParser> {   // i386 0x00765176
public:
    using cSimpleCommandT::Parse;
    void Parse(Args& args, cSC4RuleParser* p) override {
        std::vector<int> at;
        nSCRes::FindNonSwitchIndices(at, args, 2);
        if (!AddOptionToSet(p->properties, p->CurrentRule().properties, Arg(args, at, 0), Arg(args, at, 1)))
            throw cParseError("Unknown render property");
    }
};
class cOptionCommand final : public nSCRes::cSimpleCommandT<cSC4RuleParser> {   // i386 0x00764dc4
public:
    using cSimpleCommandT::Parse;
    void Parse(Args& args, cSC4RuleParser* p) override {
        std::vector<int> at;
        nSCRes::FindNonSwitchIndices(at, args, 2);
        const int group = static_cast<int>(nSCRes::ParseUint(Arg(args, at, 0)));
        const int setting = static_cast<int>(nSCRes::ParseUint(Arg(args, at, 1)));
        p->CurrentRule().options.emplace_back(group, setting);
    }
};
template <bool kHas>
class cFlagCommand final : public nSCRes::cSimpleCommandT<cSC4RuleParser> {   // has i386 0x00764850, hasNo 0x00764922
public:
    using cSimpleCommandT::Parse;
    void Parse(Args& args, cSC4RuleParser* p) override {
        std::vector<int> at;
        nSCRes::FindNonSwitchIndices(at, args, 1);
        const int flag = nSCRes::ParseEnum(Arg(args, at, 0), kParseConfigFlags);
        cSC4ConfigRule& rule = p->CurrentRule();
        rule.flagValues.set(static_cast<std::size_t>(flag), kHas);
        rule.flagMask.set(static_cast<std::size_t>(flag), true);
    }
};
template <bool kMatch>
class cStringCommand final : public nSCRes::cSimpleCommandT<cSC4RuleParser> {   // stringMatch 0x00767724, stringNotMatch 0x00767822
public:
    using cSimpleCommandT::Parse;
    void Parse(Args& args, cSC4RuleParser* p) override {
        std::vector<int> at;
        nSCRes::FindNonSwitchIndices(at, args, 2);
        const int key = nSCRes::ParseEnum(Arg(args, at, 0), kParseConfigStrings);
        (kMatch ? p->CurrentRule().stringMatch : p->CurrentRule().stringNotMatch).emplace_back(key, Arg(args, at, 1));
    }
};
template <bool kAtLeast>
class cNumberCommand final : public nSCRes::cSimpleCommandT<cSC4RuleParser> {   // atLeast 0x0076586e, atMost 0x00765956
public:
    using cSimpleCommandT::Parse;
    void Parse(Args& args, cSC4RuleParser* p) override {
        std::vector<int> at;
        nSCRes::FindNonSwitchIndices(at, args, 2);
        const int key = nSCRes::ParseEnum(Arg(args, at, 0), kParseConfigNumbers);
        const int value = static_cast<int>(nSCRes::ParseFloat(Arg(args, at, 1)));
        (kAtLeast ? p->CurrentRule().atLeast : p->CurrentRule().atMost).emplace_back(key, value);
    }
};

// rule / partialRule (i386 0x00768144, EndBlock 0x0076340e). A rule without a name takes its predecessor's.
class cRuleCommand final : public nSCRes::cBlockCommandT<cSC4RuleParser> {
public:
    using cBlockCommandT::Parse;
    using cBlockCommandT::EndBlock;
    void RegisterCommands() override {   // i386 0x0076606c
        RegisterCommand("property", new cPropertyCommand);
        RegisterCommand("option", new cOptionCommand);
        RegisterCommand("has", new cFlagCommand<true>);
        RegisterCommand("hasNo", new cFlagCommand<false>);
        RegisterCommand("stringMatch", new cStringCommand<true>);
        RegisterCommand("stringNotMatch", new cStringCommand<false>);
        RegisterCommand("atLeast", new cNumberCommand<true>);
        RegisterCommand("atMost", new cNumberCommand<false>);
    }
    void Parse(Args& args, cSC4RuleParser* p) override {
        StartBlock(p);
        cSC4ConfigRule rule;
        std::vector<int> at;
        nSCRes::FindNonSwitchIndices(at, args, 0);
        if (at.empty()) {
            // Windows: an unnamed rule is logged as its predecessor's name plus '>' ("Fast card>", "Fast card>>")
            if (!p->result.rules.empty()) rule.name = p->result.rules.back().name + ">";
        } else {
            rule.name = Arg(args, at, 0);
        }
        std::vector<int> unused;
        // partialRule, or a rule with -partial (the switch is only taken from "rule")
        rule.partial = args[0] == "partialRule" || nSCRes::FindSwitchArgumentIndices(unused, args, "partial", 0);
        if (nSCRes::FindSwitchArgumentIndices(unused, args, "any", 0)) rule.any = true;
        rule.depth = p->depth;
        p->ruleStack.push_back(static_cast<int>(p->result.rules.size()));
        p->result.rules.push_back(std::move(rule));
        ++p->depth;
    }
    void EndBlock(cSC4RuleParser* p) override {
        --p->depth;
        if (!p->ruleStack.empty()) p->ruleStack.pop_back();
    }
};

// ---- option groups ------------------------------------------------------------------------------------------------
class cOptionGroupOptionCommand final : public nSCRes::cSimpleCommandT<cSC4RuleParser> {   // i386 0x0076680e
public:
    using cSimpleCommandT::Parse;
    void Parse(Args& args, cSC4RuleParser* p) override {
        std::vector<int> at;
        nSCRes::FindNonSwitchIndices(at, args, 1);
        p->currentSetting = static_cast<int>(nSCRes::ParseUint(Arg(args, at, 0)));
        if (p->currentGroup < 0) throw cParseError("Not inside an option group");
        cSC4OptionGroup& group = p->result.groups[static_cast<std::size_t>(p->currentGroup)];
        if (group.settings.size() <= static_cast<std::size_t>(p->currentSetting)) group.settings.resize(static_cast<std::size_t>(p->currentSetting) + 1);
    }
};
class cOptionGroupPropertyCommand final : public nSCRes::cSimpleCommandT<cSC4RuleParser> {   // i386 0x0076526a
public:
    using cSimpleCommandT::Parse;
    void Parse(Args& args, cSC4RuleParser* p) override {
        std::vector<int> at;
        nSCRes::FindNonSwitchIndices(at, args, 2);
        if (!AddOptionToSet(p->properties, p->CurrentSetting(), Arg(args, at, 0), Arg(args, at, 1)))
            throw cParseError("Unknown render property");
    }
};
class cOptionGroupCommand final : public nSCRes::cBlockCommandT<cSC4RuleParser> {   // i386 0x007673c2, EndBlock 0x007632d6
public:
    using cBlockCommandT::Parse;
    using cBlockCommandT::EndBlock;
    void RegisterCommands() override {   // i386 0x007662a2
        RegisterCommand("option", new cOptionGroupOptionCommand);
        RegisterCommand("property", new cOptionGroupPropertyCommand);
    }
    void Parse(Args& args, cSC4RuleParser* p) override {
        StartBlock(p);
        std::vector<int> at;
        nSCRes::FindNonSwitchIndices(at, args, 1);
        p->currentGroup = static_cast<int>(nSCRes::ParseUint(Arg(args, at, 0)));
        p->currentSetting = -1;
        if (p->result.groups.size() <= static_cast<std::size_t>(p->currentGroup)) p->result.groups.resize(static_cast<std::size_t>(p->currentGroup) + 1);
    }
    void EndBlock(cSC4RuleParser* p) override { p->currentGroup = -1; }
};

// ---- the video card names -----------------------------------------------------------------------------------------
class cCardCommand final : public nSCRes::cSimpleCommandT<cSC4RuleParser> {   // i386 0x00767a3e
public:
    using cSimpleCommandT::Parse;
    void Parse(Args& args, cSC4RuleParser* p) override {
        std::vector<int> at;
        nSCRes::FindNonSwitchIndices(at, args, 2);
        if (p->result.vendorName.empty() || p->result.cardFound) return;
        const std::uint32_t id = static_cast<std::uint32_t>(nSCRes::ParseUint(Arg(args, at, 0)));
        if (id == p->deviceId) {
            p->result.cardFound = true;
            p->result.cardName = Arg(args, at, 1);
        }
    }
};
class cVendorCommand final : public nSCRes::cBlockCommandT<cSC4RuleParser> {   // i386 0x00767920
public:
    using cBlockCommandT::Parse;
    using cBlockCommandT::EndBlock;
    void RegisterCommands() override { RegisterCommand("card", new cCardCommand); }   // i386 0x00766370
    void Parse(Args& args, cSC4RuleParser* p) override {
        StartBlock(p);
        std::vector<int> at;
        nSCRes::FindNonSwitchIndices(at, args, 2);
        if (p->result.cardFound) return;
        p->result.vendorName.clear();
        for (std::size_t i = 1; i < at.size(); ++i)
            if (static_cast<std::uint32_t>(nSCRes::ParseUint(Arg(args, at, i))) == p->vendorId) p->result.vendorName = Arg(args, at, 0);
    }
};

void cSC4RuleParser::RegisterCommands() {
    cCommandParser::RegisterCommands();
    RegisterCommand("rule", new cRuleCommand);
    RegisterCommand("partialRule", new cRuleCommand);
    RegisterCommand("optionGroup", new cOptionGroupCommand);
    RegisterCommand("vendor", new cVendorCommand);
}

}  // namespace

bool ParseConfigRuleFiles(const std::vector<std::pair<std::string, bool>>& files, cSC4RenderProperties* properties, std::uint32_t vendorId,
                          std::uint32_t deviceId, bool firstTime, ConfigRuleParse& out, std::string* error) {
    auto* parser = new cSC4RuleParser();
    parser->AddRef();   // the file parser's SetParser takes another and runs Init (the commands)
    parser->properties = properties;
    parser->vendorId = vendorId;
    parser->deviceId = deviceId;
    parser->SetVariable("prefsFirstTime", firstTime ? "1" : "0");
    bool ok = false;
    {
        nSCRes::cFileParser files_;
        files_.SetParser(parser);
        for (const auto& [path, required] : files) files_.AddInputFilePath(path.c_str(), required ? 1 : 0);
        ok = files_.ParseFiles();
        if (error) *error = files_.ErrorString();
        if (ok) out = std::move(parser->result);
    }
    parser->Release();   // the file parser shut it down
    return ok;
}

// ===================================================================================================================
// cSC4ConfigRuleManager
// ===================================================================================================================

void cSC4ConfigRuleManager::Init(cSC4RenderProperties* properties) {
    properties_ = properties;
    GatherInformation();
    if (!ParseConfigFile()) SetFallbackRules();
}

// i386 0x00510ab8: the flags clear, the build type, then the platform's answers.
void cSC4ConfigRuleManager::GatherInformation() {
    info_ = ConfigInformation{};
    if (GetConfigRuleServices().gatherInformation) GetConfigRuleServices().gatherInformation(info_, properties_);
}

// i386 0x00510718: the vendor and device ids come from cardVersion ("Vendor: 10de, Device: 0250, ...": hex at 8 and 22, when the
// text is longer than 26); the card's identity starts as its name and becomes "vendor, card" when Video Cards.sgr names it.
bool cSC4ConfigRuleManager::ParseConfigFile() {
    std::uint32_t vendorId = 0, deviceId = 0;
    const std::string& version = info_.strings[kConfigCardVersion];
    if (version.size() > 0x1a) {
        vendorId = static_cast<std::uint32_t>(std::strtoul(version.substr(8, 4).c_str(), nullptr, 16));
        deviceId = static_cast<std::uint32_t>(std::strtoul(version.substr(22, 4).c_str(), nullptr, 16));
    }
    const ConfigRuleServices& services = GetConfigRuleServices();
    const std::string data = services.dataDirectory ? services.dataDirectory() : std::string();
    const std::string user = services.userDataDirectory ? services.userDataDirectory() : std::string();
    const bool firstTime = services.firstTime && services.firstTime();
    info_.strings[kConfigCardIdentity] = info_.strings[kConfigCardName];
    ConfigRuleParse parse;
    std::string error;
    const bool ok = ParseConfigRuleFiles({{data + "Graphics Rules.sgr", true}, {user + "Graphics Options.sgr", false}}, properties_,
                                         vendorId, deviceId, firstTime, parse, &error);
    if (std::getenv("SC4_CONFIGDEBUG"))
        std::fprintf(stderr, "config rules: parse %s (%s): %zu rules, %zu option groups, card %s\n", ok ? "ok" : "FAILED", error.c_str(),
                     parse.rules.size(), parse.groups.size(), parse.cardFound ? (parse.vendorName + ", " + parse.cardName).c_str() : "not named");
    if (!ok) return false;
    rules_.swap(parse.rules);
    groups_.swap(parse.groups);
    if (parse.cardFound) info_.strings[kConfigCardIdentity] = parse.vendorName + ", " + parse.cardName;
    return true;
}

// i386 0x0051159a: no rules file: software rendering loses clouds, shadows, decals and the second texture stage; hardware keeps
// all but the second stage, which a card with two texture stages gets back.
void cSC4ConfigRuleManager::SetFallbackRules() {
    fallback_ = true;
    rules_.clear();
    auto boolIndex = [&](const char* name) {
        return properties_ ? static_cast<int>(properties_->BoolPropertyIDFromName(name)) : -1;
    };
    cSC4ConfigRule software;
    software.name = "Fallback software";
    software.flagValues.reset(kConfigHardwareDriver);
    software.flagMask.set(kConfigHardwareDriver);
    for (const char* name : {"RenderCloudsAndFog", "RenderShadows", "RenderDecals", "UseSecondStage"})
        software.properties.bools.emplace_back(boolIndex(name), false);
    rules_.push_back(software);
    cSC4ConfigRule hardware;
    hardware.name = "Fallback hardware";
    hardware.properties.bools = {{boolIndex("RenderCloudsAndFog"), true}, {boolIndex("RenderShadows"), true},
                                 {boolIndex("RenderDecals"), true}, {boolIndex("UseSecondStage"), false}};
    rules_.push_back(hardware);
    cSC4ConfigRule stages;
    stages.name = "Fallback second stage";
    stages.depth = 1;
    stages.atLeast.emplace_back(kConfigTextureStages, 2);
    stages.properties.bools.emplace_back(boolIndex("UseSecondStage"), true);
    rules_.push_back(stages);
    for (cSC4ConfigRule& rule : rules_) {   // a name no render property knows (-1) is dropped, not written out of range
        auto& b = rule.properties.bools;
        for (std::size_t i = b.size(); i-- > 0;) if (b[i].first < 0) b.erase(b.begin() + static_cast<long>(i));
    }
}

cSC4ConfigRuleManager::cSC4ConfigRuleManager() = default;
cSC4ConfigRuleManager::~cSC4ConfigRuleManager() = default;

void cSC4ConfigRuleManager::LogLine(const char* format, ...) {
    if (!log_ || !log_->IsOpen()) return;
    char line[1024];
    va_list args;
    va_start(args, format);
    const int n = std::vsnprintf(line, sizeof line, format, args);
    va_end(args);
    log_->WriteLine(line, static_cast<std::uint32_t>(n < 0 ? 0 : n < int(sizeof line) ? n : int(sizeof line) - 1));
}

// Windows 0x007d18e0: unless "-writeLog:off", the configuration log "<computer name>-config-log.txt" in the application
// folder (here the user data folder: an installed game folder is read-only on Linux) is written (machine information, the rules applied, the options and render properties) and closed; a folder the
// file cannot be created in leaves the log closed and every line unwritten, as the original's failed open does.
void cSC4ConfigRuleManager::SetOptionsFromConfiguration() {
    const ConfigRuleServices& services = GetConfigRuleServices();
    std::string value;
    if (services.writeLogSwitch && services.writeLogSwitch(value)) {
        for (char& c : value) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        if (value == "off") { ApplyRules(); return; }
    }
    const std::string folder = services.userDataDirectory ? services.userDataDirectory() : std::string();
    if (folder.empty()) { ApplyRules(); return; }   // no platform folder (unit tests): no log
    logPath_ = folder + info_.strings[kConfigComputerName] + "-config-log.txt";
    log_ = std::make_unique<cRZTextFile>(logPath_.c_str());
    log_->Open(2, 1, 1);
    LogConfigInfo();
    ApplyRules();
    LogOptionsAndProperties();
    if (log_->IsOpen()) log_->Close();
}

namespace {
const char* const kFlagNames[kConfigFlagCount] = {"hardwareDriver", "DXT", "fullscreen", "MMX", "FPU", "backingStore", "forcedFSAA"};
const char* const kStringNames[kConfigStringCount] = {"userName", "appName", "version", "osVersion", "computerName", "CPU",
    "sglDriverName", "sglDriverVersion", "driverName", "driverVersion", "cardName", "cardVersion", "cardIdentity",
    "soundDriverName", "soundCardName", "buildType"};
const char* const kNumberNames[kConfigNumberCount] = {"cpuSpeed", "memory", "freeMemory", "screenWidth", "screenHeight",
    "screenBPP", "videoMemory", "textureMemory", "textureStages", "bogoFPS", "bogoMPPS"};
}  // namespace

// Windows 0x007cef40.
void cSC4ConfigRuleManager::LogConfigInfo() {
    if (!log_ || !log_->IsOpen()) return;
    const std::time_t now = std::time(nullptr);
    std::tm local{};
    localtime_r(&now, &local);
    LogLine("Log generated on %s, %02d:%02d", cRZDate().DateString(0).c_str(), local.tm_hour, local.tm_min);
    LogLine("");
    LogLine("Flags");
    LogLine("-----");
    for (int i = 0; i < kConfigFlagCount; ++i) LogLine("%s = %s", kFlagNames[i], info_.flags.test(static_cast<std::size_t>(i)) ? "true" : "false");
    LogLine("");
    LogLine("Strings");
    LogLine("-------");
    for (int i = 0; i < kConfigStringCount; ++i) LogLine("%s = %s", kStringNames[i], info_.strings[static_cast<std::size_t>(i)].c_str());
    LogLine("");
    LogLine("Numbers");
    LogLine("-------");
    for (int i = 0; i < kConfigNumberCount; ++i) LogLine("%s = %g", kNumberNames[i], static_cast<double>(info_.numbers[static_cast<std::size_t>(i)]));
    LogLine("");
}

// Windows 0x007ce260: each Graphic Options group's current setting (the preference byte) and automatic one, then every
// render property.
void cSC4ConfigRuleManager::LogOptionsAndProperties() {
    if (!log_ || !log_->IsOpen()) return;
    LogLine("Options");
    LogLine("-------");
    const ConfigRuleServices& services = GetConfigRuleServices();
    if (const std::uint8_t* prefs = services.preferences ? services.preferences() : nullptr) {
        static const struct { const char* label; int group; std::size_t offset; } kOptions[] = {
            {"Visual Effects       ", 0, 0xf0d}, {"Cars/Sims            ", 1, 0xf0e}, {"Shadows              ", 2, 0xf0f},
            {"Atmospheric effects  ", 4, 0xf11}, {"Water effects        ", 5, 0xf12}, {"Software/Hardware    ", 6, 0xf13},
            {"Cursor               ", 7, 0xf14}, {"VariableSpeedAutomata ", 10, 0xf18}, {"Translucent UI       ", 8, 0xf15},
            {"Graphic Detail       ", 9, 0xf16}, {"Building Load Speed  ", 15, 0xf28}, {"Texture Quality      ", 3, 0xf10}};
        for (const auto& o : kOptions)
            LogLine("%scurrent: %3d recommended: %3d", o.label, prefs[o.offset], GetOptionGroupAutoSetting(o.group));
    }
    LogLine("");
    LogLine("Properties");
    LogLine("-------");
    if (properties_) {
        for (std::uint32_t i = 0; i < properties_->NumBoolProperties(); ++i)
            LogLine("%s = %s", properties_->NameFromBoolPropertyID(i), properties_->BoolValue(i) ? "true" : "false");
        LogLine("");
        for (std::int32_t i = 0; i < properties_->NumIntProperties(); ++i)
            LogLine("%s = %d", properties_->NameFromIntPropertyID(static_cast<std::uint32_t>(i)), properties_->IntValue(static_cast<std::uint32_t>(i)));
        LogLine("");
        for (std::int32_t i = 0; i < properties_->NumFloatProperties(); ++i)
            LogLine("%s = %g", properties_->NameFromFloatPropertyID(static_cast<std::uint32_t>(i)), static_cast<double>(properties_->FloatValue(static_cast<std::uint32_t>(i))));
    } else {
        LogLine("");
        LogLine("");
    }
    LogLine("");
}

// i386 0x0050fd20.
void cSC4ConfigRuleManager::ApplyRules() {
    applied_.clear();
    LogLine("Rules");
    LogLine("-----");
    std::vector<int> levels;   // the depth of each full rule that applied and is still open
    std::size_t i = 0;
    while (i < rules_.size()) {
        if (!levels.empty() && rules_[i].depth <= levels.back()) {
            // back at (or above) the level of a full rule that applied: its later siblings are skipped
            while (i < rules_.size() && rules_[i].depth >= levels.back()) ++i;
            levels.pop_back();
            continue;
        }
        const cSC4ConfigRule& rule = rules_[i];
        if (!RuleApplies(rule)) {   // its children are skipped
            const int depth = rule.depth;
            do ++i; while (i < rules_.size() && depth < rules_[i].depth);
            continue;
        }
        applied_.push_back(rule.name);
        LogLine("applying %s", rule.name.c_str());
        rule.properties.Apply(properties_);
        for (const auto& [group, setting] : rule.options) {
            if (group < 0) continue;
            LogLine("  option %d = %d", group, setting);
            if (groups_.size() <= static_cast<std::size_t>(group)) groups_.resize(static_cast<std::size_t>(group) + 1);
            groups_[static_cast<std::size_t>(group)].autoSetting = setting;
        }
        // a rule that forces the software driver takes the hardware flag away for the rules after it (bool property 0)
        if (properties_ && properties_->NumBoolProperties() > 0 && properties_->BoolValue(0)) info_.flags.reset(kConfigHardwareDriver);
        if (!rule.partial) levels.push_back(rule.depth);
        ++i;
    }
    LogLine("");
    if (std::getenv("SC4_CONFIGDEBUG")) {
        for (const std::string& name : applied_) std::fprintf(stderr, "config rules: applied %s\n", name.c_str());
        for (std::size_t g = 0; g < groups_.size(); ++g)
            std::fprintf(stderr, "config rules: option group %zu automatic setting %d (%zu settings)\n", g, groups_[g].autoSetting, groups_[g].settings.size());
    }
}

void cSC4ConfigRuleManager::ApplyOptionGroupSetting(int group, int setting) {
    if (group < 0 || setting < 0 || static_cast<std::size_t>(group) >= groups_.size()) return;
    const cSC4OptionGroup& g = groups_[static_cast<std::size_t>(group)];
    if (static_cast<std::size_t>(setting) >= g.settings.size()) return;
    g.settings[static_cast<std::size_t>(setting)].Apply(properties_);
    if (std::getenv("SC4_CONFIGDEBUG")) std::fprintf(stderr, "config rules: option group %d setting %d applied\n", group, setting);
}

int cSC4ConfigRuleManager::GetOptionGroupAutoSetting(int group) const {
    if (group < 0 || static_cast<std::size_t>(group) >= groups_.size()) return 0;
    return groups_[static_cast<std::size_t>(group)].autoSetting;
}

bool cSC4ConfigRuleManager::RuleApplies(const cSC4ConfigRule& rule) const { return rule.any ? RuleAppliesMatchAny(rule) : RuleAppliesMatchAll(rule); }

namespace {
bool Matches(const std::string& text, const std::string& pattern) { return WildcardMatch(cRZString(text.c_str()), cRZString(pattern.c_str()), false); }
}  // namespace

bool cSC4ConfigRuleManager::RuleAppliesMatchAll(const cSC4ConfigRule& rule) const {
    if (rule.flagValues != (rule.flagMask & info_.flags)) return false;
    for (const auto& [key, value] : rule.atLeast)
        if (info_.numbers[static_cast<std::size_t>(key)] < static_cast<float>(value)) return false;
    for (const auto& [key, value] : rule.atMost)
        if (static_cast<float>(value) < info_.numbers[static_cast<std::size_t>(key)]) return false;
    for (const auto& [key, pattern] : rule.stringMatch)
        if (!Matches(info_.strings[static_cast<std::size_t>(key)], pattern)) return false;
    for (const auto& [key, pattern] : rule.stringNotMatch)
        if (Matches(info_.strings[static_cast<std::size_t>(key)], pattern)) return false;
    return true;
}

bool cSC4ConfigRuleManager::RuleAppliesMatchAny(const cSC4ConfigRule& rule) const {
    if (rule.flagMask != ((rule.flagMask & info_.flags) ^ rule.flagValues)) return true;   // some flag condition holds
    for (const auto& [key, value] : rule.atLeast)
        if (static_cast<float>(value) <= info_.numbers[static_cast<std::size_t>(key)]) return true;
    for (const auto& [key, value] : rule.atMost)
        if (info_.numbers[static_cast<std::size_t>(key)] <= static_cast<float>(value)) return true;
    for (const auto& [key, pattern] : rule.stringMatch)
        if (Matches(info_.strings[static_cast<std::size_t>(key)], pattern)) return true;
    for (const auto& [key, pattern] : rule.stringNotMatch)
        if (!Matches(info_.strings[static_cast<std::size_t>(key)], pattern)) return true;
    return false;
}

}  // namespace sc4
