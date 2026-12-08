#include "app/NativeMods.h"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "app/NativeBoot.h"
#include "app/NativeUi.h"
#include "app/NativeWinMgr.h"
#include "gz/ScriptTerp.h"
#include "gz/WinBtn.h"
#include "gz/WinGen.h"
#include "gz/WinProc.h"
#include "rz/cRZString.h"
#include "sc4/AppResources.h"
#include "sc4/DialogWinProcs.h"

namespace native {

namespace {

// ---- the mods ------------------------------------------------------------------------------------------------------
// One property of one exemplar set to the given values (value type as the game stores it: 0x300 uint32, 0x700 sint32,
// 0x800 sint64, 0x900 float, 0xb00 bool; `list` = a list property).
struct PropertyPatch {
    std::uint32_t group, instance, property;
    std::uint16_t valueType;
    bool list;
    std::vector<double> values;
};
struct BuiltinMod {
    const char* key;       // in mods.conf
    const char* name;      // the row's caption
    const char* tip;       // the check box's tooltip
    std::vector<PropertyPatch> patches;
};

constexpr std::uint32_t kExemplarType = 0x6534284a;
constexpr std::uint32_t kJobPairs = 0x27812841;

const std::vector<BuiltinMod>& Mods() {
    static const std::vector<BuiltinMod> mods = {
        {"operahouse", "Opera House Fix",
         "The Opera House's audience capacity is large enough that it stops limiting the city's growth (Opera House Fix by "
         "Toroca). Bulldoze and rebuild an existing Opera House to use it.",
         {{0x8a3858d8, 0x032b0000, 0x2a499f85, 0x300, false, {303174145}},
          {0x8a3858d8, 0x032b0000, 0x8922041b, 0x300, false, {25000}},
          {0x8a3858d8, 0x032b0000, 0xea54d283, 0x300, true, {152604492}},
          {0x8a3858d8, 0x032b0000, 0xea54d284, 0x300, true, {0}},
          {0x8a3858d8, 0x032b0000, 0xea54d285, 0x300, true, {3931526326}},
          {0x8a3858d8, 0x032b0000, 0xea54d286, 0x800, true, {6875}}}},
        {"ihjobs", "High-Tech Industry $$$ Jobs Fix",
         "High-tech industry offers the high-wealth jobs it was designed to: its job mix becomes 10/78/12 instead of 10/80/10, "
         "whose two equal shares made the game drop the $$$ jobs.",
         {{0xc7bb4816, 0x00004401, 0x47bb3f30, 0x300, true, {8208, 10, 8224, 78, 8240, 12, 19456, 100, 18688, 100}}}},
        {"hippotankdemand", "Clinic and Power Plant Jobs Fix",
         "The Medical Clinic, Solar Power Plant and Nuclear Power Plant employ every wealth level they ask for: their job "
         "mixes lose the equal shares the game drops (HippoTank Demand Fix).",
         {{0x07bddf1c, 0x03110000, kJobPairs, 0x300, true, {8208, 2, 8224, 5, 8240, 1, 6160, 2, 6176, 5, 6192, 1}},
          {0xc8dbccba, 0x1f3f0000, kJobPairs, 0x300, true, {8208, 22, 8224, 18, 8240, 8, 6160, 22, 6176, 18, 6192, 8}},
          {0xc8dbccba, 0x1f440000, kJobPairs, 0x300, true, {8208, 11, 8224, 12, 8240, 9, 6160, 11, 6176, 12, 6192, 9}}}},
        {"spaceport", "Space Port Fix",
         "The Space Port supports the high-tech industry demand it promises (Space Port Fix).",
         {{0x8a3858d8, 0x03840000, 0x27812840, 0x300, true, {19456, 150000}}}},
        {"crime", "Crime Doesn't Pay",
         "Police stations stop more of the crime in their reach, so a well-policed city stays safe as it grows (Crime "
         "Doesn't Pay).",
         {{0xe7e2c2db, 0xc8e8f6c5, 0x8a0cbaab, 0x900, true, {0.0, 0.0, 100.0, 0.5, 200.0, 0.75, 255.0, 1.0}}}},
        {"area51", "Area 5.1 and Air Force Base Together",
         "Area 5.1 and the Air Force Base can be built in the same city (Area 5.1 exclusion fix).",
         {{0x8a3858d8, 0x03960000, 0xea2e078b, 0x300, false, {3806634496.0}}}},
        {"nokickout", "No Kickout of Lower Wealth",
         "Wealthier development no longer replaces lower-wealth buildings on its own; bulldoze a lot to let it upgrade "
         "(No Kickout Lower Wealth by Cori).",
         {{0xe7e2c2db, 0xe8da7677, 0x47e2c380, 0x300, true, {8192, 54576}},
          {0xe7e2c2db, 0xe8da7677, 0x47e2c540, 0xb00, false, {0}},
          {0xe7e2c2db, 0xe8da7677, 0x47e2c551, 0x700, false, {1}}}},
        {"lessabandonment", "Less Abandonment",
         "Middle and high-wealth buildings only grow where the area is desirable enough to keep them, so fewer of them are "
         "abandoned later (Less Abandonment by Bones1).",
         {{0x67cd5fa1, 0x00001020, 0x87cd6355, 0x700, false, {90}}, {0x67cd5fa1, 0x00001030, 0x87cd6355, 0x700, false, {120}},
          {0x67cd5fa1, 0x00003120, 0x87cd6355, 0x700, false, {90}}, {0x67cd5fa1, 0x00003130, 0x87cd6355, 0x700, false, {120}},
          {0x67cd5fa1, 0x00003320, 0x87cd6355, 0x700, false, {90}}, {0x67cd5fa1, 0x00003330, 0x87cd6355, 0x700, false, {120}},
          {0x67cd5fa1, 0x00004400, 0x87cd6355, 0x700, false, {90}}}},
        {"privateschool", "Private School Fix",
         "Private schools hold 10,000 students and reach 896 m, so they stop crowding as the city grows (after RippleJet's "
         "Private Schools mod). Bulldoze and rebuild an existing private school to use it.",
         {{0x8a3858d8, 0x03180000, 0x8922041b, 0x300, false, {10000}}, {0x8a3858d8, 0x03180000, 0x4aa60ebc, 0x300, false, {10000}},
          {0x8a3858d8, 0x03180000, 0x691b42b3, 0x900, false, {896}},
          {0x8a3858d8, 0x03790000, 0x8922041b, 0x300, false, {10000}}, {0x8a3858d8, 0x03790000, 0x4aa60ebc, 0x300, false, {10000}},
          {0x8a3858d8, 0x03790000, 0x691b42b3, 0x900, false, {896}},
          {0x8a3858d8, 0x037a0000, 0x8922041b, 0x300, false, {10000}}, {0x8a3858d8, 0x037a0000, 0x4aa60ebc, 0x300, false, {10000}},
          {0x8a3858d8, 0x037a0000, 0x691b42b3, 0x900, false, {896}}}},
    };
    return mods;
}

// ---- the player's choices: <documents>/mods.conf, one "key=1" per mod that is on ---------------------------------------
std::string ChoicesPath() { return DocumentsDirectory() + "/mods.conf"; }

std::set<std::string> LoadChoices() {
    std::set<std::string> on;
    std::ifstream in(ChoicesPath());
    std::string line;
    while (std::getline(in, line)) {
        const auto eq = line.find('=');
        if (eq != std::string::npos && line.substr(eq + 1) == "1") on.insert(line.substr(0, eq));
    }
    return on;
}

void SaveChoices(const std::set<std::string>& on) {
    std::ofstream out(ChoicesPath(), std::ios::trunc);
    for (const BuiltinMod& mod : Mods()) out << mod.key << '=' << (on.count(mod.key) ? 1 : 0) << '\n';
}

// ---- binary exemplars ("EQZB1###": parent cohort key, then id / type / key type / values) ----------------------------
std::size_t ValueSize(std::uint16_t type) {
    switch (type) {
        case 0x100: case 0xb00: case 0xc00: return 1;
        case 0x200: return 2;
        case 0x800: return 8;
        default: return 4;
    }
}

struct RawProperty {
    std::uint32_t id = 0;
    std::vector<std::uint8_t> bytes;   // the whole property as stored
};

bool ParseExemplar(const std::vector<std::uint8_t>& data, std::vector<std::uint8_t>& head, std::vector<RawProperty>& props) {
    if (data.size() < 24 || std::memcmp(data.data(), "EQZB", 4) != 0) return false;
    head.assign(data.begin(), data.begin() + 20);
    std::uint32_t count;
    std::memcpy(&count, &data[20], 4);
    std::size_t at = 24;
    for (std::uint32_t i = 0; i < count; ++i) {
        if (at + 9 > data.size()) return false;
        RawProperty p;
        std::uint16_t type, keyType;
        std::memcpy(&p.id, &data[at], 4);
        std::memcpy(&type, &data[at + 4], 2);
        std::memcpy(&keyType, &data[at + 6], 2);
        std::size_t size;
        if (keyType == 0x80) {
            if (at + 13 > data.size()) return false;
            std::uint32_t n;
            std::memcpy(&n, &data[at + 9], 4);
            size = 13 + static_cast<std::size_t>(n) * ValueSize(type);
        } else {
            size = 9 + ValueSize(type);
        }
        if (at + size > data.size()) return false;
        p.bytes.assign(data.begin() + static_cast<std::ptrdiff_t>(at), data.begin() + static_cast<std::ptrdiff_t>(at + size));
        props.push_back(std::move(p));
        at += size;
    }
    return true;
}

std::vector<std::uint8_t> EncodeProperty(const PropertyPatch& patch) {
    std::vector<std::uint8_t> out(8);
    const std::uint16_t keyType = patch.list ? 0x80 : 0;
    std::memcpy(&out[0], &patch.property, 4);
    std::memcpy(&out[4], &patch.valueType, 2);
    std::memcpy(&out[6], &keyType, 2);
    out.push_back(0);   // the unused byte after the key type
    if (patch.list) {
        const auto n = static_cast<std::uint32_t>(patch.values.size());
        out.resize(out.size() + 4);
        std::memcpy(&out[out.size() - 4], &n, 4);
    }
    for (double v : patch.values) {
        const std::size_t size = ValueSize(patch.valueType);
        out.resize(out.size() + size);
        std::uint8_t* at = &out[out.size() - size];
        if (patch.valueType == 0x900) {
            const float f = static_cast<float>(v);
            std::memcpy(at, &f, 4);
        } else if (patch.valueType == 0xb00) {
            *at = v != 0.0 ? 1 : 0;
        } else {
            const auto i = static_cast<std::int64_t>(v);
            std::memcpy(at, &i, size);   // little-endian: the low bytes
        }
    }
    return out;
}

// ---- the packed file of the mods that are on ------------------------------------------------------------------------
std::string PackedFilePath() { return DocumentsDirectory() + "/builtin-mods.dat"; }

void WritePackedFile(const std::map<std::pair<std::uint32_t, std::uint32_t>, std::vector<std::uint8_t>>& records, const std::string& path) {
    std::vector<std::uint8_t> file(96, 0);
    std::memcpy(file.data(), "DBPF", 4);
    const std::uint32_t major = 1, indexMajor = 7;
    std::memcpy(&file[4], &major, 4);
    std::memcpy(&file[0x20], &indexMajor, 4);
    struct Entry { std::uint32_t type, group, instance, offset, size; };
    std::vector<Entry> index;
    for (const auto& [key, bytes] : records) {
        index.push_back({kExemplarType, key.first, key.second, static_cast<std::uint32_t>(file.size()), static_cast<std::uint32_t>(bytes.size())});
        file.insert(file.end(), bytes.begin(), bytes.end());
    }
    const auto count = static_cast<std::uint32_t>(index.size()), indexOffset = static_cast<std::uint32_t>(file.size()),
               indexSize = count * 20;
    for (const Entry& e : index) {
        const std::uint32_t words[5] = {e.type, e.group, e.instance, e.offset, e.size};
        file.insert(file.end(), reinterpret_cast<const std::uint8_t*>(words), reinterpret_cast<const std::uint8_t*>(words) + 20);
    }
    std::memcpy(&file[0x24], &count, 4);
    std::memcpy(&file[0x28], &indexOffset, 4);
    std::memcpy(&file[0x2c], &indexSize, 4);
    std::ofstream(path, std::ios::binary | std::ios::trunc).write(reinterpret_cast<const char*>(file.data()), static_cast<std::streamsize>(file.size()));
}

// Called by cSC4App::SetupResources after the shipped data: the exemplars the chosen mods change, read from the player's
// game data, patched, and registered as one more packed file.
void RegisterChosenMods() {
    const std::set<std::string> on = LoadChoices();
    std::map<std::pair<std::uint32_t, std::uint32_t>, std::vector<std::uint8_t>> records;
    for (const BuiltinMod& mod : Mods()) {
        if (!on.count(mod.key)) continue;
        std::map<std::pair<std::uint32_t, std::uint32_t>, std::vector<const PropertyPatch*>> byRecord;
        for (const PropertyPatch& patch : mod.patches) byRecord[{patch.group, patch.instance}].push_back(&patch);
        for (const auto& [key, patches] : byRecord) {
            std::vector<std::uint8_t> data = records.count(key) ? records[key] : std::vector<std::uint8_t>();
            if (data.empty() && !LoadResourceBytes(kExemplarType, key.first, key.second, data)) {
                std::fprintf(stderr, "mods: %s: exemplar %08x %08x not found, skipped\n", mod.key, key.first, key.second);
                continue;
            }
            std::vector<std::uint8_t> head;
            std::vector<RawProperty> props;
            if (!ParseExemplar(data, head, props)) {
                std::fprintf(stderr, "mods: %s: exemplar %08x %08x is not a binary exemplar, skipped\n", mod.key, key.first, key.second);
                continue;
            }
            for (const PropertyPatch* patch : patches) {
                RawProperty replacement{patch->property, EncodeProperty(*patch)};
                bool replaced = false;
                for (RawProperty& p : props)
                    if (p.id == patch->property) { p = replacement; replaced = true; }
                if (!replaced) props.push_back(std::move(replacement));
            }
            std::vector<std::uint8_t> out = head;
            const auto count = static_cast<std::uint32_t>(props.size());
            out.resize(24);
            std::memcpy(&out[20], &count, 4);
            for (const RawProperty& p : props) out.insert(out.end(), p.bytes.begin(), p.bytes.end());
            records[key] = std::move(out);
        }
        if (std::getenv("SC4_DEBUG")) std::fprintf(stderr, "mods: %s on\n", mod.key);
    }
    const std::string path = PackedFilePath();
    std::error_code error;
    if (records.empty()) {
        std::filesystem::remove(path, error);
        return;
    }
    WritePackedFile(records, path);
    SetupPackedFileSegment(cRZString(path.c_str()), false, false);
}

// ---- the UI scripts -------------------------------------------------------------------------------------------------
constexpr std::uint32_t kOptionsScript = 0x0a7df315;
constexpr std::uint32_t kModsScript = 0x4f43b0d5;            // the Mods window's script: no package holds this instance
constexpr std::uint32_t kModsButton = 0x4f43b0d6;            // the Play Options dialog's Mods button
constexpr std::uint32_t kModsRoot = 0x4f43b0d7, kModsOk = 0x4f43b0d8, kModsCancel = 0x4f43b0d9;
constexpr std::uint32_t kModsCheckBoxBase = 0x4f43b100;      // + row
constexpr std::uint32_t kModsFrame = 0x4f43b0da;
constexpr int kRow = 32;                                     // one button row: Reset Tutorials to Credits in the shipped layout

std::vector<std::string> Lines(const std::string& text) {
    std::vector<std::string> lines;
    std::istringstream in(text);
    std::string line;
    while (std::getline(in, line)) lines.push_back(line);
    return lines;
}

std::string Join(const std::vector<std::string>& lines) {
    std::string out;
    for (const std::string& l : lines) out += l + "\n";
    return out;
}

// Sets `key=value` in a script line (replacing the old value, or adding it before the closing '>').
std::string SetKey(std::string line, const std::string& key, const std::string& value) {
    const std::string tag = " " + key + "=";
    const auto at = line.find(tag);
    if (at == std::string::npos) {
        const auto close = line.rfind('>');
        return line.substr(0, close) + tag + value + line.substr(close);
    }
    auto end = at + tag.size();
    if (end < line.size() && line[end] == '"') end = line.find('"', end + 1) + 1;
    else if (end < line.size() && (line[end] == '(' || line[end] == '{')) end = line.find(line[end] == '(' ? ')' : '}', end) + 1;
    else end = line.find_first_of(" >", end);
    return line.substr(0, at) + tag + value + line.substr(end);
}

std::string DropKey(std::string line, const std::string& key) {
    const std::string tag = " " + key + "=";
    const auto at = line.find(tag);
    if (at == std::string::npos) return line;
    auto end = at + tag.size();
    end = line[end] == '{' ? line.find('}', end) + 1 : line.find_first_of(" >", end);
    return line.substr(0, at) + line.substr(end);
}

std::string Area(int l, int t, int r, int b) {
    return "(" + std::to_string(l) + "," + std::to_string(t) + "," + std::to_string(r) + "," + std::to_string(b) + ")";
}

std::string Hex(std::uint32_t v) {
    char text[16];
    std::snprintf(text, sizeof text, "0x%08x", v);
    return text;
}

// Our captions in the shipped interface fonts: their style tables scale the advance by 0.99, which the font code answers by
// drawing the space a pixel narrower than the face's own (Windows 0x008991a0), so a word break is barely wider than the
// gap between letters. Two spaces per break give our labels a readable gap in the same font.
std::string Spaced(const std::string& text) {
    std::string out;
    for (char c : text) {
        out += c;
        if (c == ' ') out += ' ';
    }
    return out;
}

int FindLine(const std::vector<std::string>& lines, const std::string& needle) {
    for (std::size_t i = 0; i < lines.size(); ++i)
        if (lines[i].find(needle) != std::string::npos) return static_cast<int>(i);
    return -1;
}

// The Play Options dialog with a Mods button above Credits: the Credits button's own line with a new id and caption, the
// page and its frame one button row taller (the 32 pixels between Reset Tutorials and Credits), Credits and the
// Accept / Cancel bar one row lower.
bool PatchOptionsScript(std::string& text) {
    std::vector<std::string> lines = Lines(text);
    const int frame = FindLine(lines, "id=0x2a57db84"), page = FindLine(lines, "area=(15,36,387,244)"),
              credits = FindLine(lines, "id=0x0a57da65"), bar = FindLine(lines, "area=(9,248,398,278)");
    if (frame < 0 || page < 0 || credits < 0 || bar < 0 || FindLine(lines, Hex(kModsButton)) >= 0) return false;
    lines[frame] = SetKey(lines[frame], "area", Area(176, 51 - kRow / 2, 579, 337 + kRow / 2));
    lines[page] = SetKey(lines[page], "area", Area(15, 36, 387, 244 + kRow));
    lines[bar] = SetKey(lines[bar], "area", Area(9, 248 + kRow, 398, 278 + kRow));
    std::string mods = lines[credits];
    mods = SetKey(mods, "id", Hex(kModsButton));
    mods = SetKey(mods, "caption", "\"Mods\"");
    mods = DropKey(mods, "captionres");
    lines[credits] = SetKey(lines[credits], "area", Area(-1, 174 + kRow, 269, 204 + kRow));
    lines.insert(lines.begin() + credits, mods);
    text = Join(lines);
    return true;
}

// The Mods window: the Play Options dialog's script with its own ids, the title "Mods", one row per mod in the setting rows'
// places (the label line and the check box line of the first setting, moved down a row each), the On heading, a note where
// Reset Tutorials and Credits were, and the Accept / Cancel bar. The Reset Tutorials warning page is left out.
bool BuildModsScript(const std::string& options, std::string& out) {
    std::vector<std::string> in = Lines(options);
    const int title = FindLine(in, "caption=\"Play Options\""), label = FindLine(in, "caption=\"Auto Go To Disaster\""),
              box = FindLine(in, "id=0x4a7f19f2"), on = FindLine(in, "caption=\"On\""), ok = FindLine(in, "id=0xea57da59"),
              cancel = FindLine(in, "id=0x6a57da48"), warning = FindLine(in, "id=0x2a57dc83");
    if (title < 0 || label < 0 || box < 0 || on < 0 || ok < 0 || cancel < 0 || warning < 0) return false;
    std::vector<std::string> lines;
    int depth = 0;
    bool skipping = false;
    int skipDepth = 0;
    for (int i = 0; i < static_cast<int>(in.size()); ++i) {
        std::string l = in[i];
        const bool opens = l.find("<CHILDREN>") != std::string::npos, closes = l.find("</CHILDREN>") != std::string::npos;
        if (i == warning) { skipping = true; skipDepth = depth; continue; }   // the warning page and its children
        if (skipping) {
            if (opens) { ++depth; continue; }
            if (closes) {
                --depth;
                if (depth == skipDepth) skipping = false;   // the warning page's own children end here
                continue;
            }
            if (depth > skipDepth) continue;               // inside the warning page
            skipping = false;                              // a sibling right after it (it had no children)
        }
        if (opens) ++depth;
        if (closes) --depth;
        if (l.find("<LEGACY") == std::string::npos) { lines.push_back(l); continue; }
        if (i == title) l = DropKey(SetKey(l, "caption", "\"Mods\""), "captionres");
        // the frame, page and button bar of the Play Options dialog as PatchOptionsScript lays them out, so the Mods window
        // covers it exactly
        if (l.find("id=0x2a57db84") != std::string::npos) l = SetKey(SetKey(l, "id", Hex(kModsFrame)), "area", Area(176, 51 - kRow / 2, 579, 337 + kRow / 2));
        if (l.find("area=(15,36,387,244)") != std::string::npos) l = SetKey(l, "area", Area(15, 36, 387, 244 + kRow));
        if (l.find("area=(9,248,398,278)") != std::string::npos) l = SetKey(l, "area", Area(9, 248 + kRow, 398, 278 + kRow));
        if (l.find("id=0x2a57db82") != std::string::npos) l = SetKey(l, "id", Hex(kModsRoot));
        if (i == ok) l = SetKey(l, "id", Hex(kModsOk));
        if (i == cancel) l = SetKey(l, "id", Hex(kModsCancel));
        // the setting rows, Reset Tutorials, Credits and the separator give way to the mod rows and the note
        const bool settingRow = l.find("clsid=GZWinText") != std::string::npos && l.find("caption=\"On\"") == std::string::npos &&
                                l.find("caption=\"Play Options\"") == std::string::npos && l.find("caption=\"Mods\"") == std::string::npos;
        const bool settingBox = l.find("style=radiocheck") != std::string::npos;
        const bool pageButton = l.find("id=0x0a57da65") != std::string::npos || l.find("id=0xea5e99d9") != std::string::npos;
        if (settingRow || settingBox || pageButton) {
            if (i == label) {   // the mod rows go where the first setting row was
                int row = 0;
                for (const BuiltinMod& mod : Mods()) {
                    const int top = 25 + 20 * row;
                    std::string text = DropKey(SetKey(in[label], "caption", "\"" + Spaced(mod.name) + "\""), "captionres");
                    lines.push_back(SetKey(text, "area", Area(0, top, 273, top + 20)));
                    std::string check = SetKey(in[box], "area", Area(279, top + 3, 295, top + 19));
                    check = SetKey(check, "id", Hex(kModsCheckBoxBase + static_cast<std::uint32_t>(row)));
                    check = SetKey(SetKey(check, "tips", "yes"), "tiptext", std::string("\"") + mod.tip + "\"");
                    lines.push_back(check);
                    ++row;
                }
                std::string note = DropKey(SetKey(in[label], "caption", "\"" + Spaced("Changes take effect the next time the game starts.") + "\""), "captionres");
                note = SetKey(SetKey(note, "area", Area(0, 212, 360, 236)), "wrapped", "yes");   // under the rows (up to nine)
                lines.push_back(note);
            }
            continue;
        }
        if (l.find("id=0xea7e0475") != std::string::npos && l.find("area=(7,137,366,138)") != std::string::npos) continue;   // separator
        lines.push_back(l);
    }
    out = Join(lines);
    return true;
}

bool ScriptSource(std::uint32_t type, std::uint32_t group, std::uint32_t instance, bool found, std::string& text) {
    if (type != 0) return false;
    if (instance == kOptionsScript && found) return PatchOptionsScript(text);
    if (instance == kModsScript && !found) {
        std::vector<std::uint8_t> bytes;
        if (!LoadResourceBytes(0, group, kOptionsScript, bytes) && !LoadResourceBytes(0, sc4::kUIScriptGroup, kOptionsScript, bytes)) return false;
        return BuildModsScript(std::string(bytes.begin(), bytes.end()), text);
    }
    return false;
}

// ---- the Mods window ------------------------------------------------------------------------------------------------
class ModsWinProc final : public gz::cIGZWinProc {
public:
    bool QueryInterface(std::uint32_t iid, void** out) override {
        if (iid != 1 && iid != gz::kGZIID_cIGZWinProc) return false;
        *out = this;
        AddRef();
        return true;
    }
    std::uint32_t AddRef() override { return ++refs_; }
    std::uint32_t Release() override {
        if (--refs_ == 0) { delete this; return 0; }
        return refs_;
    }
    bool DoWinProcMessage(cIGZWin* window, cGZMessage& message) override {
        if (!dialog_ || dialog_->AsIGZWin() != window || message.type != kGZMsgCommand || message.param1 != 0x287259f6) return false;
        const auto id = static_cast<std::uint32_t>(message.param2);
        if (id == kModsOk) {
            std::set<std::string> on;
            for (std::size_t row = 0; row < Mods().size(); ++row)
                if (gz::cIGZWinBtn* box = CheckBox(row); box && box->IsOn()) on.insert(Mods()[row].key);
            SaveChoices(on);
            done_ = true;
        } else if (id == kModsCancel) {
            done_ = true;
        }
        if (done_) Close();
        return true;
    }

    void Run() {
        cIGZWinMgr* manager = static_cast<cIGZWinMgr*>(ActiveWinMgr());
        if (!manager) return;
        const cGZPersistResourceKey key{0, sc4::kUIScriptGroup, kModsScript};
        if (!sc4::SC4CreateWindowFromScript(key, nullptr, kModsRoot, gz::kGZIID_cIGZWinGen, reinterpret_cast<void**>(&dialog_)) || !dialog_) {
            std::fprintf(stderr, "mods: the Mods window could not be built\n");
            return;
        }
        cIGZWin* window = dialog_->AsIGZWin();
        cIGZWin* parent = window->GetParentWin();
        window->SetW(parent ? parent->GetW() : 0x280);
        window->SetH(parent ? parent->GetH() : 0x1e0);
        const std::set<std::string> on = LoadChoices();
        for (std::size_t row = 0; row < Mods().size(); ++row)
            if (gz::cIGZWinBtn* box = CheckBox(row)) { if (on.count(Mods()[row].key)) box->ToggleOn(); else box->ToggleOff(); }
        for (std::uint32_t id : {kModsOk, kModsCancel})
            if (cIGZWin* button = window->GetChildWindowFromIDRecursive(id)) button->SetNotificationTarget(window);
        dialog_->SetWinProc(this);
        cIGZWin* focus = manager->GZGetFocus();
        manager->GZSetFocus(window);
        manager->RunPopup(window);
        if (manager->IsWindowValid(focus)) manager->GZSetFocus(focus);
        Close();
    }

private:
    gz::cIGZWinBtn* CheckBox(std::size_t row) {
        gz::cIGZWinBtn* button = nullptr;
        cIGZWin* window = dialog_ ? dialog_->AsIGZWin() : nullptr;
        if (!window || !window->GetChildAsRecursive(kModsCheckBoxBase + static_cast<std::uint32_t>(row), gz::kGZIID_cIGZWinBtn,
                                                    reinterpret_cast<void**>(&button)) || !button)
            return nullptr;
        button->Release();   // borrowed: the window keeps it
        return button;
    }
    void Close() {
        if (!dialog_) return;
        cIGZWin* window = dialog_->AsIGZWin();
        if (cIGZWinMgr* manager = window->GetWindowManager()) {
            manager->EndDialog(0xf, window, 1);
            manager->DestroyWindow(window);
        }
        gz::cIGZWinGen* dialog = dialog_;
        dialog_ = nullptr;
        dialog->Release();
    }

    std::uint32_t refs_ = 0;
    gz::cIGZWinGen* dialog_ = nullptr;
    bool done_ = false;
};

}  // namespace

void InstallBuiltinMods() {
    g_scriptSourceHook = &ScriptSource;
    g_builtinModsHook = &RegisterChosenMods;
}

void RunModsDialog() {
    auto* proc = new ModsWinProc();
    proc->AddRef();
    proc->Run();
    proc->Release();
}

}  // namespace native
