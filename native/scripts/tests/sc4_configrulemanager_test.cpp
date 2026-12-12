// cSC4ConfigRuleManager + cSC4RuleParser (i386 0x0050ea0c..0x005118d2, SC4RuleParser.cpp): the rule language, ApplyRules'
// level logic, the option groups and the card lookup, against rule files written here (no game data).
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>

#include "sc4/ConfigRuleManager.h"
#include "sc4/RenderProperties.h"

static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); ++failures; } } while (0)

static void Write(const std::string& path, const char* text) { std::ofstream(path) << text; }

using namespace sc4;

static std::string g_dir;
static ConfigInformation g_info;

static void Services() {
    ConfigRuleServices& s = GetConfigRuleServices();
    s.gatherInformation = [](ConfigInformation& info, cSC4RenderProperties*) { info = g_info; };
    s.dataDirectory = [] { return g_dir + "/data/"; };
    s.userDataDirectory = [] { return g_dir + "/user/"; };
    s.firstTime = [] { return true; };
}

static bool Contains(const std::vector<std::string>& names, const char* name) {
    for (const std::string& n : names) if (n == name) return true;
    return false;
}

int main() {
    const char* tmp = std::getenv("TMPDIR");
    g_dir = std::string(tmp && *tmp ? tmp : "/tmp") + "/sc4_configrules";
    std::system(("mkdir -p '" + g_dir + "/data' '" + g_dir + "/user'").c_str());
    std::remove((g_dir + "/user/Graphics Options.sgr").c_str());
    Services();

    // a machine: hardware, 1024 MB, 2400 MHz, an NVIDIA card by PCI ids
    g_info = ConfigInformation{};
    g_info.flags.set(kConfigHardwareDriver);
    g_info.flags.set(kConfigDXT);
    g_info.numbers[kConfigMemory] = 1024;
    g_info.numbers[kConfigCPUSpeed] = 2400;
    g_info.numbers[kConfigVideoMemory] = 256;
    g_info.numbers[kConfigTextureStages] = 8;
    g_info.strings[kConfigOSVersion] = "Linux 7.3";
    g_info.strings[kConfigComputerName] = "TESTBOX";
    g_info.strings[kConfigCardName] = "NVIDIA GeForce RTX";
    g_info.strings[kConfigCardVersion] = "Vendor: 10de, Device: 0250, Revision: a1";

    Write(g_dir + "/data/Graphics Rules.sgr", R"(
set Shadows 2
set CarsSims 1
set Low 1
set Medium 2
set High 3
optionGroup $Shadows
   option $Low
      property shadowQuality 0
      property shadowModelThreshold 40
   option $Medium
      property shadowQuality 3
      property shadowModelThreshold 22
   option $High
      property shadowQuality 5
      property shadowModelThreshold 12
      property RenderShadows true
end
rule "Standard software"
   hasNo hardwareDriver
   option $Shadows $Low
end
rule "Standard hardware"
   option $Shadows $Low
   option $CarsSims $Low
   property texBindMaxFree 4
   partialRule "strong machine"
      atLeast memory 512
      atLeast cpuSpeed 2000
      option $Shadows $High
   end
   partialRule "weak machine"
      atMost memory 256
      option $CarsSims $High
      partialRule "weak child"
         property dirtyRectMergeFrames 5
      end
   end
   partialRule "huge machine" -any
      atLeast memory 4096
      atLeast cpuSpeed 9999
      property dirtyRectMergeFrames 6
   end
   partialRule "Fast card" -any
      stringMatch cardIdentity "NVidia*Geforce*"
      stringMatch cardIdentity "ATI*9700*"
      option $CarsSims $Medium
   end
   partialRule "not an intel"
      stringNotMatch cardIdentity "Intel*"
      property dirtyRectMergeFrames 2
   end
   rule "first full child"
      has DXT
      property TextureBits 16
   end
   rule "second full child"
      property TextureBits 8
   end
end
rule "after hardware"
   property dirtyRectMergeFrames 9
end
sinclude "Video Cards.sgr"
)");
    Write(g_dir + "/data/Video Cards.sgr", R"(
vendor "ATI" 0x1002
   card 0x0250 "Not this one"
end
vendor "NVidia" 0x10de 0x12d2
   card 0x0100 "GeForce 256"
   card 0x0250 "GeForce4 Ti 4600"
end
)");

    {
        cSC4RenderProperties properties;
        cSC4ConfigRuleManager manager;
        manager.Init(&properties);
        CHECK(!manager.UsedFallbackRules());
        // the card is named from the PCI ids (vendor 10de, device 0250): "vendor, card" (the ATI block's 0250 is another vendor)
        CHECK(manager.Information().strings[kConfigCardIdentity] == "NVidia, GeForce4 Ti 4600");
        CHECK(manager.Rules().size() == 11);
        CHECK(manager.Rules()[2].depth == 1 && manager.Rules()[2].partial && !manager.Rules()[2].any);
        CHECK(manager.Rules()[6].any && manager.Rules()[5].any && manager.Rules()[4].depth == 2);
        CHECK(manager.Groups().size() == 3 && manager.Groups()[2].settings.size() == 4);
        manager.SetOptionsFromConfiguration();
        const auto& applied = manager.Applied();
        // software fails (hasNo hardwareDriver); hardware applies; its partial children each test on their own; the first full
        // child that applies ends that level (the second is skipped); a full rule that applied ends the top level too
        CHECK(!Contains(applied, "Standard software"));
        CHECK(Contains(applied, "Standard hardware") && Contains(applied, "strong machine") && !Contains(applied, "weak machine"));
        CHECK(!Contains(applied, "weak child"));     // a rule that fails skips its children
        CHECK(!Contains(applied, "huge machine"));   // -any: none of its conditions holds
        CHECK(Contains(applied, "Fast card") && Contains(applied, "not an intel"));
        CHECK(Contains(applied, "first full child") && !Contains(applied, "second full child"));
        CHECK(!Contains(applied, "after hardware"));
        {   // the configuration log (Windows 0x007d18e0 / 0x007cef40 / 0x007ce260): "<computer name>-config-log.txt", CR LF lines
            std::ifstream in(manager.LogPath(), std::ios::binary);
            const std::string log((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
            CHECK(manager.LogPath() == g_dir + "/user/" + g_info.strings[kConfigComputerName] + "-config-log.txt");
            CHECK(log.rfind("Log generated on ", 0) == 0);
            CHECK(log.find("\r\n\r\nFlags\r\n-----\r\nhardwareDriver = true\r\n") != std::string::npos);
            CHECK(log.find("\r\nStrings\r\n-------\r\nuserName = ") != std::string::npos);
            CHECK(log.find("\r\nNumbers\r\n-------\r\ncpuSpeed = ") != std::string::npos);
            CHECK(log.find("\r\nRules\r\n-----\r\napplying Standard hardware\r\n") != std::string::npos);
            CHECK(log.find("applying Fast card\r\n  option 1 = 2\r\n") != std::string::npos);
            CHECK(log.find("\r\nOptions\r\n-------\r\n\r\nProperties\r\n-------\r\nforcesoftwaredriver = ") != std::string::npos);   // no app: no option lines
            CHECK(log.find("dirtyrectmergeframes = 2\r\n") != std::string::npos);
            std::remove(manager.LogPath().c_str());
            GetConfigRuleServices().writeLogSwitch = [](std::string& value) { value = "Off"; return true; };   // -writeLog:off
            manager.SetOptionsFromConfiguration();
            CHECK(!std::ifstream(g_dir + "/user/TESTBOX-config-log.txt").good());
            GetConfigRuleServices().writeLogSwitch = nullptr;
        }
        CHECK(manager.GetOptionGroupAutoSetting(2) == 3);   // the strong machine's High after the hardware rule's Low
        CHECK(manager.GetOptionGroupAutoSetting(1) == 2);   // the fast card's Medium
        CHECK(manager.GetOptionGroupAutoSetting(9) == 0);   // no such group
        CHECK(properties.IntValue(properties.IntPropertyIDFromName("dirtyRectMergeFrames")) == 2);
        CHECK(properties.IntValue(properties.IntPropertyIDFromName("TextureBits")) == 16);
        CHECK(properties.FloatValue(properties.FloatPropertyIDFromName("texBindMaxFree")) == 4.0f);
        // the Graphic Options setting runs that setting's property lines
        manager.ApplyOptionGroupSetting(2, 2);
        CHECK(properties.IntValue(12) == 3 && properties.FloatValue(7) == 22.0f);
        manager.ApplyOptionGroupSetting(2, 3);
        CHECK(properties.IntValue(12) == 5 && properties.FloatValue(7) == 12.0f);
        CHECK(properties.BoolValue(properties.BoolPropertyIDFromName("RenderShadows")));
        manager.ApplyOptionGroupSetting(2, 1);
        CHECK(properties.IntValue(12) == 0 && properties.FloatValue(7) == 40.0f);
        manager.ApplyOptionGroupSetting(2, 7);   // out of range: nothing
        CHECK(properties.IntValue(12) == 0);
    }

    {   // a software machine: the software rule is the full rule at the top level, so the hardware rule never runs
        g_info.flags.reset(kConfigHardwareDriver);
        g_info.strings[kConfigCardVersion] = "short";   // 26 characters or fewer: no ids, the identity stays the card name
        cSC4RenderProperties properties;
        cSC4ConfigRuleManager manager;
        manager.Init(&properties);
        CHECK(manager.Information().strings[kConfigCardIdentity] == "NVIDIA GeForce RTX");
        manager.SetOptionsFromConfiguration();
        CHECK(Contains(manager.Applied(), "Standard software") && !Contains(manager.Applied(), "Standard hardware"));
        CHECK(manager.GetOptionGroupAutoSetting(2) == 1);
        g_info.flags.set(kConfigHardwareDriver);
    }

    {   // -any with nothing true does not apply; the player's options file is read after the rules
        Write(g_dir + "/user/Graphics Options.sgr", "rule \"player\"\n   property dirtyRectMergeFrames 7\nend\n");
        cSC4RenderProperties properties;
        cSC4ConfigRuleManager manager;
        manager.Init(&properties);
        CHECK(manager.Rules().size() == 12 && manager.Rules().back().name == "player");
        std::remove((g_dir + "/user/Graphics Options.sgr").c_str());
    }

    {   // an unknown render property fails the required rules file: the fallback rules
        Write(g_dir + "/data/Graphics Rules.sgr", "rule \"broken\"\n   property noSuchProperty 1\nend\n");
        cSC4RenderProperties properties;
        cSC4ConfigRuleManager manager;
        manager.Init(&properties);
        CHECK(manager.UsedFallbackRules());
        CHECK(manager.Rules().size() == 3 && manager.Rules()[2].depth == 1);
        manager.SetOptionsFromConfiguration();
        // hardware: clouds, shadows and decals on; the second stage back for 8 texture stages
        CHECK(Contains(manager.Applied(), "Fallback hardware") && Contains(manager.Applied(), "Fallback second stage"));
        CHECK(properties.BoolValue(properties.BoolPropertyIDFromName("RenderShadows")));
        CHECK(properties.BoolValue(properties.BoolPropertyIDFromName("UseSecondStage")));
    }

    {   // no rules file at all: the fallback rules too
        std::remove((g_dir + "/data/Graphics Rules.sgr").c_str());
        cSC4RenderProperties properties;
        cSC4ConfigRuleManager manager;
        manager.Init(&properties);
        CHECK(manager.UsedFallbackRules());
    }

    std::system(("rm -rf '" + g_dir + "'").c_str());
    if (failures == 0) std::puts("sc4_configrulemanager: all passed");
    return failures ? 1 : 0;
}
