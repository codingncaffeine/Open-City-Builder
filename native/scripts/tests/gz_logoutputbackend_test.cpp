// nGZLog::cDefaultOutputBackEnd (GOG Windows 0x009352c0..0x00935797): the "<group>: <message>" line, the "hh:mm:ss " time
// stamp, the filter levels, the flush interval, the level dump, and the log service writing to a file through it.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>

#include "gz/LogOutputBackEnd.h"
#include "gz/LogService.h"
#include "rz/cRZOFStream.h"
#include "rz/cRZString.h"

class cIGZFrameWork;
cIGZFrameWork* RZGetFramework() { return nullptr; }   // no framework: no standard output, no log service for the level names

static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); ++failures; } } while (0)

namespace {
std::string Slurp(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    std::ostringstream text;
    text << in.rdbuf();
    return text.str();
}

// Records the text written and the flushes.
class Recorder final : public cIGZOStream {
public:
    std::string text;
    int flushes = 0;
    std::uint32_t refs = 0;
    bool QueryInterface(std::uint32_t, void**) override { return false; }
    std::uint32_t AddRef() override { return ++refs; }
    std::uint32_t Release() override { return refs > 0 ? --refs : 0; }
    void Flush() override { ++flushes; }
    bool SetSint8(std::int8_t) override { return true; }
    bool SetUint8(std::uint8_t) override { return true; }
    bool SetSint16(std::int16_t) override { return true; }
    bool SetUint16(std::uint16_t) override { return true; }
    bool SetSint32(std::int32_t) override { return true; }
    bool SetUint32(std::uint32_t) override { return true; }
    bool SetSint64(std::int64_t) override { return true; }
    bool SetUint64(std::uint64_t) override { return true; }
    bool SetFloat32(float) override { return true; }
    bool SetFloat64(double) override { return true; }
    bool SetRZCharStr(const char* value) override { text += value; writes++; return true; }
    bool SetGZStr(const cIGZString& value) override { text += value.ToChar(); return true; }
    bool SetGZSerializable(const cIGZSerializable&) override { return true; }
    bool SetVoid(const void*, std::uint32_t) override { return true; }
    bool GetError() const override { return false; }
    void SetUserData(cIGZVariant*) override {}
    cIGZVariant* GetUserData() override { return nullptr; }
    int writes = 0;
};

class Host final : public nGZLog::ILogServiceHost {
public:
    bool GetCommandLineSwitch(const char*, std::string&) override { return false; }
    bool AddToTick(cIGZSystemService*) override { return true; }
    bool RemoveFromTick(cIGZSystemService*) override { return true; }
    nGZLog::ILogOutputBackEndHost* CreateDefaultOutputBackEnd() override { return nullptr; }
    nGZLog::ILogOutputBackEndHost* CreateOutputStreamBackEnd(const char* name, cIGZOStream* stream, bool timeStamps) override {
        return new nGZLog::cDefaultOutputBackEnd(name, stream, timeStamps);
    }
};
}  // namespace

int main() {
    // the line, one write when it fits; the first message and every one after flushes (interval 1)
    {
        Recorder out;
        auto* backend = new nGZLog::cDefaultOutputBackEnd("file", &out, false);
        backend->AddRef();
        CHECK(std::strcmp(backend->Name(), "file") == 0);
        CHECK(out.refs == 1);
        backend->Output("Traffic", 3, "jam at 4,5\n");
        CHECK(out.text == "Traffic: jam at 4,5\n");
        CHECK(out.writes == 1);
        CHECK(out.flushes == 1);
        backend->Output("Traffic", 3, "clear\n");
        CHECK(out.flushes == 2);
        // a line of 0xf80 bytes or more goes out in four writes
        out.text.clear();
        out.writes = 0;
        const std::string longMessage(0xf80, 'x');
        backend->Output("G", 1, longMessage.c_str());
        CHECK(out.writes == 4);
        CHECK(out.text == "G: " + longMessage);
        backend->Release();
        CHECK(out.refs == 0);
    }
    // the time stamp: "hh:mm:ss " before the group
    {
        Recorder out;
        auto* backend = new nGZLog::cDefaultOutputBackEnd("stamped", &out, true);
        backend->AddRef();
        backend->Output("Sim", 1, "tick");
        CHECK(out.text.size() == 9 + std::strlen("Sim: tick"));
        CHECK(out.text[2] == ':' && out.text[5] == ':' && out.text[8] == ' ');
        CHECK(out.text.substr(9) == "Sim: tick");
        backend->Release();
    }
    // the levels: a message shows when its level is below the group's filter level; a null group sets the default and
    // forgets every group; group names compare without case
    {
        Recorder out;
        auto* backend = new nGZLog::cDefaultOutputBackEnd("levels", &out, false);
        backend->AddRef();
        CHECK(backend->GetOutputLevel("Any") == 0x7fffffff);
        CHECK(backend->ShouldOutputLevel("Any", 5));
        backend->SetOutputLevel("Traffic", 4);
        CHECK(backend->GetOutputLevel("traffic") == 4);
        CHECK(backend->ShouldOutputLevel("TRAFFIC", 3));
        CHECK(!backend->ShouldOutputLevel("Traffic", 4));
        backend->SetOutputLevel(nullptr, 0);
        CHECK(backend->GetOutputLevel("Traffic") == 0);
        CHECK(!backend->ShouldOutputLevel("Any", 0));
        backend->Release();
    }
    // the default back end's name counts up
    {
        auto* first = new nGZLog::cDefaultOutputBackEnd();
        auto* second = new nGZLog::cDefaultOutputBackEnd();
        first->AddRef();
        second->AddRef();
        int a = -1, b = -1;
        CHECK(std::sscanf(first->Name(), "BackEnd%d", &a) == 1);
        CHECK(std::sscanf(second->Name(), "BackEnd%d", &b) == 1);
        CHECK(b == a + 1);
        first->Output("G", 0, "no stream without a framework");   // no stream: nothing happens
        first->Release();
        second->Release();
    }
    // the dump: the back end's name, then the default and each group (without a log service the level names are empty)
    {
        Recorder out;
        auto* backend = new nGZLog::cDefaultOutputBackEnd("dump", &out, false);
        backend->AddRef();
        backend->SetOutputLevel("Traffic", 0x7fffffff);
        Recorder dump;
        backend->DumpOutputLevels(dump);
        CHECK(dump.text == "Backend dump:\n-------------\nAll unspecified groups showing \nGroup 'Traffic' showing \n-------------\n");
        backend->Release();
    }
    // the log service writes to a file through the back end it makes for AddOutputStream
    {
        static Host host;
        nGZLog::SetLogServiceHost(&host);
        const std::string dir = std::getenv("TMPDIR") ? std::getenv("TMPDIR") : "/tmp";
        const std::string path = dir + "/gz_logoutputbackend.log";
        std::remove(path.c_str());
        {
            auto* service = new nGZLog::cService();
            service->AddRef();
            CHECK(service->Init());   // this thread's messages go straight to the back ends
            auto* stream = new cRZOFStream(path.c_str(), true, false, false, false);
            stream->AddRef();
            nGZLog::ILogOutputBackEndHost* backend = nullptr;
            CHECK(service->AddOutputStream("Traffic", stream, false, &backend));
            CHECK(backend != nullptr);
            if (backend) {
                backend->SetOutputLevel(nullptr, 0);
                backend->SetOutputLevel("Traffic", 0x7fffffff);
                backend->Release();
            }
            service->OutputLevel("Traffic", 2, "shown %d\n", 1);
            service->OutputLevel("Power", 2, "hidden\n");
            service->Shutdown();
            stream->Release();
            service->Release();
        }
        CHECK(Slurp(path) == "Traffic: shown 1\n");
        std::remove(path.c_str());
        nGZLog::SetLogServiceHost(nullptr);
    }
    std::printf("gz_logoutputbackend: %s\n", failures ? "FAILED" : "ok");
    return failures ? 1 : 0;
}
