#include "gz/LogOutputBackEnd.h"

#include <cstdio>
#include <cstring>
#include <ctime>

#include "gz/GZCOMDirector.h"
#include "gz/cIGZFrameWork.h"
#include "rz/cRZCmdLine.h"

namespace nGZLog {

namespace {
constexpr const char* kSeparator = ": ";                 // 0x00a92700 (through the pointer 0x00b169d0)
constexpr const char* kTimeStampTemplate = "00:00:00 ";  // 0x00ad219c (through the pointer 0x00b169cc)
constexpr std::size_t kTimeStampLength = 9;
constexpr std::size_t kOutputBuffer = 0xf80;             // one SetRZCharStr when the whole line fits
int g_unnamedBackEnds = 0;                               // 0x00b63314

// 0x009352c0: two decimal digits.
void PutTwoDigits(char* out, unsigned value) {
    out[0] = static_cast<char>('0' + value / 10);
    out[1] = static_cast<char>('0' + value % 10);
}

// LevelDescriptionFromLogLevel 0x00933ba6: the level's name, "all" / "none" as they are, any other level as ">= <name>".
void LevelDescription(const cIService* service, int level, cRZString& out) {
    const char* text = service ? service->StringFromLogLevel(level) : "";
    if (level == 0 || level == 0x7fffffff) {
        out.AssignFromCString(text);
    } else {
        out.AssignFromCString(">= ");
        out.AppendChars(text, static_cast<std::uint32_t>(std::strlen(text)));
    }
}
}  // namespace

cDefaultOutputBackEnd::cDefaultOutputBackEnd() {
    if (cIGZFrameWork* framework = RZGetFramework()) stream_ = framework->StdOut();
    char name[32];
    std::snprintf(name, sizeof name, "BackEnd%d", g_unnamedBackEnds++);
    name_.AssignFromCString(name);
}

cDefaultOutputBackEnd::cDefaultOutputBackEnd(const char* name, cIGZOStream* stream, bool timeStamps) : timeStamps_(timeStamps) {
    name_.AssignFromCString(name);
    stream_ = stream;
    if (timeStamps_) std::memcpy(prefix_, kTimeStampTemplate, kTimeStampLength + 1);
}

cDefaultOutputBackEnd::~cDefaultOutputBackEnd() = default;

bool cDefaultOutputBackEnd::QueryInterface(std::uint32_t iid, void** out) {
    if (iid != kGZIID_cIGZUnknown && iid != kGZIID_cIOutputBackEnd) return false;
    *out = this;
    AddRef();
    return true;
}

// A count of 0 or 1 deletes, as compiled.
std::uint32_t cDefaultOutputBackEnd::Release() {
    if (refCount_ > 1) return --refCount_;
    delete this;
    return 0;
}

bool cDefaultOutputBackEnd::ShouldOutputLevel(const char* group, int level) const { return level < GetOutputLevel(group); }

// A null group clears every group's level and sets the default.
bool cDefaultOutputBackEnd::SetOutputLevel(const char* group, int level) {
    if (!group) {
        groupLevels_.clear();
        defaultLevel_ = level;
        return true;
    }
    groupLevels_[cRZString(group)] = level;
    return true;
}

int cDefaultOutputBackEnd::GetOutputLevel(const char* group) const {
    if (group) {
        auto found = groupLevels_.find(cRZString(group));
        if (found != groupLevels_.end()) return found->second;
    }
    return defaultLevel_;
}

void cDefaultOutputBackEnd::DumpOutputLevels(cIGZOStream& stream) const {
    cIService* service = nullptr;
    if (cIGZFrameWork* framework = RZGetFramework())
        framework->GetSystemService(kServiceID_cService, kGZIID_cIService, reinterpret_cast<void**>(&service));
    stream.SetRZCharStr("Backend ");
    stream.SetGZStr(name_);
    stream.SetRZCharStr(":\n");
    stream.SetRZCharStr("-------------\n");
    cRZString line;
    LevelDescription(service, defaultLevel_, line);
    stream.SetRZCharStr("All unspecified groups showing ");
    stream.SetGZStr(line);
    stream.SetRZCharStr("\n");
    for (const auto& entry : groupLevels_) {
        LevelDescription(service, entry.second, line);
        stream.SetRZCharStr("Group '");
        stream.SetGZStr(entry.first);
        stream.SetRZCharStr("' showing ");
        stream.SetGZStr(line);
        stream.SetRZCharStr("\n");
    }
    stream.SetRZCharStr("-------------\n");
    if (service) service->Release();
}

// "[hh:mm:ss ]<group>: <message>" as one write when it fits the 0xf80-byte buffer, else in four writes; the stream is
// flushed on every flush-interval-th message (the first included).
void cDefaultOutputBackEnd::Output(const char* group, int, const char* message) {
    cIGZOStream* stream = stream_.get();
    if (!stream) return;
    std::size_t prefixLength = 0;
    if (timeStamps_) {
        const std::time_t now = std::time(nullptr);
        std::tm local{};
        localtime_r(&now, &local);
        PutTwoDigits(prefix_ + 0, static_cast<unsigned>(local.tm_hour));
        PutTwoDigits(prefix_ + 3, static_cast<unsigned>(local.tm_min));
        PutTwoDigits(prefix_ + 6, static_cast<unsigned>(local.tm_sec));
        prefixLength = kTimeStampLength;
    }
    const std::size_t groupLength = std::strlen(group);
    const std::size_t messageLength = std::strlen(message);
    const std::size_t separatorLength = std::strlen(kSeparator);
    const std::size_t total = separatorLength + messageLength + groupLength + prefixLength;
    if (total < kOutputBuffer) {
        char line[kOutputBuffer];
        char* at = line;
        std::memcpy(at, prefix_, prefixLength);
        at += prefixLength;
        std::memcpy(at, group, groupLength);
        at += groupLength;
        std::memcpy(at, kSeparator, separatorLength);
        std::memcpy(at + separatorLength, message, messageLength);
        line[total] = '\0';
        stream->SetRZCharStr(line);
    } else {
        stream->SetRZCharStr(prefix_);
        stream->SetRZCharStr(group);
        stream->SetRZCharStr(kSeparator);
        stream->SetRZCharStr(message);
    }
    if (outputCount_++ % flushInterval_ == 0) stream->Flush();
}

bool cDefaultOutputBackEnd::SetName(const char* name) {
    name_.AssignFromCString(name);
    return true;
}

namespace {
class FrameworkLogServiceHost final : public ILogServiceHost {
public:
    bool GetCommandLineSwitch(const char* name, std::string& value) override {
        cIGZFrameWork* framework = RZGetFramework();
        cIGZCmdLine* commandLine = framework ? framework->CommandLine() : nullptr;
        cRZString text;
        if (!commandLine || !commandLine->IsSwitchPresent(cRZString(name), text, true)) return false;
        value = text.ToChar();
        return true;
    }
    bool AddToTick(cIGZSystemService* service) override {
        cIGZFrameWork* framework = RZGetFramework();
        return framework && framework->AddToTick(service);
    }
    bool RemoveFromTick(cIGZSystemService* service) override {
        cIGZFrameWork* framework = RZGetFramework();
        return framework && framework->RemoveFromTick(service);
    }
    ILogOutputBackEndHost* CreateDefaultOutputBackEnd() override { return new cDefaultOutputBackEnd(); }
    ILogOutputBackEndHost* CreateOutputStreamBackEnd(const char* name, cIGZOStream* stream, bool timeStamps) override {
        return new cDefaultOutputBackEnd(name, stream, timeStamps);
    }
};
FrameworkLogServiceHost g_frameworkHost;
}  // namespace

void InstallFrameworkLogServiceHost() { SetLogServiceHost(&g_frameworkHost); }

}  // namespace nGZLog
