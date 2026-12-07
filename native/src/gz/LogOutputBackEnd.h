// nGZLog::cOutputBackEnd / cDefaultOutputBackEnd: the log service's output back ends (GOG Windows table 0x00ad2164,
// functions 0x009352c0..0x00935797). A back end keeps a per-group filter level and writes the messages that pass it
// to a stream as "<group>: <message>", with a "hh:mm:ss " local-time prefix when made with time stamps.
//
// The base keeps the reference count (+0x10), the default filter level (+0x14, 0x7fffffff), the stream (+0x18), the
// name (+0x1c) and the group map (+4, case-insensitive). cDefaultOutputBackEnd adds the time-stamp flag (+0x30), the
// prefix text (+0x31), the flush interval (+0x3c, 1) and the output counter (+0x40).
#pragma once
#include <cstdint>
#include <map>

#include "gz/LogService.h"
#include "rz/cRZAutoRefCount.h"
#include "rz/cRZString.h"

namespace nGZLog {

class cDefaultOutputBackEnd final : public ILogOutputBackEndHost {
public:
    // 0x009352e7: the framework's standard output, named "BackEnd<n>" (n counts every such back end made), no time stamps.
    cDefaultOutputBackEnd();
    // 0x00935361: `stream` under `name`; `timeStamps` puts the local time before each message.
    cDefaultOutputBackEnd(const char* name, cIGZOStream* stream, bool timeStamps);
    ~cDefaultOutputBackEnd();   // 0x009356f1

    bool QueryInterface(std::uint32_t iid, void** out) override;   // 0x0093554c
    std::uint32_t AddRef() override { return ++refCount_; }        // 0x0094d34f
    std::uint32_t Release() override;                               // 0x0093556e

    bool ShouldOutputLevel(const char* group, int level) const override;   // 0x00935535
    bool SetOutputLevel(const char* group, int level) override;            // 0x00935797
    int GetOutputLevel(const char* group) const override;                  // 0x00935585
    void DumpOutputLevels(cIGZOStream& stream) const override;             // 0x009355da
    void Output(const char* group, int level, const char* message) override;   // 0x009353cc
    bool SetName(const char* name) override;                               // 0x00935717
    const char* Name() const override { return name_.ToChar(); }           // 0x009d8564

private:
    std::map<cRZString, int, LogLessRZString> groupLevels_;   // +4
    std::uint32_t refCount_ = 0;                              // +0x10
    int defaultLevel_ = 0x7fffffff;                           // +0x14
    cRZAutoRefCount<cIGZOStream> stream_;                     // +0x18
    cRZString name_;                                          // +0x1c
    bool timeStamps_ = false;                                 // +0x30
    char prefix_[10] = {};                                    // +0x31 "hh:mm:ss " or empty
    int flushInterval_ = 1;                                   // +0x3c
    int outputCount_ = 0;                                     // +0x40
};

// The log service's calls on the framework (its command line, its tick list) and the back ends it makes, as the
// GOG Windows cService makes them itself (0x009342c9 Init, 0x00933c77 AddOutputStream): installed before the service
// is created.
void InstallFrameworkLogServiceHost();

}  // namespace nGZLog
