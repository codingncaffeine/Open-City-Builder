// Tests cGZLua5CommandGenerator (GOG Windows build 0x008b6480..0x008b6a00) on the real Lua 5.0: Init makes the global
// table and registers with the server; every command the server reports becomes sc4app.<name>; calling it from Lua passes
// the arguments as input parameters 0..n-1 and returns the status followed by the output parameters (the status one
// skipped); an unregistered command's entry is nil again; a global of another type makes Init fail and unregister.
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "gz/Lua5CommandGenerator.h"
#include "lua/Lua5.h"
#include "lua/SCLuaInstance.h"

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); ++g_fail; } } while (0)

namespace {

constexpr std::uint32_t kDouble = 0x1234, kQuiet = 0x5678;

// The server side the generator talks to: two commands, an echo for kDouble.
struct Server final : cIGZCommandServer {
    std::uint32_t refs = 1;
    cIGZCommandGenerator* generator = nullptr;
    int unregistered = 0;
    std::vector<double> lastInput;
    bool QueryInterface(std::uint32_t, void**) override { return false; }
    std::uint32_t AddRef() override { return ++refs; }
    std::uint32_t Release() override { return --refs; }
    bool Init() override { return true; }
    bool Shutdown() override { return true; }
    void CreateCommandParameterSet(cIGZCommandParameterSet** out) override { if (out) *out = nullptr; }
    bool RegisterCommand(std::uint32_t, const char*, const char*) override { return true; }
    bool RegisterCommands(const cGZCommandInfoEntry*, std::uint32_t) override { return true; }
    bool RegisterCommandParameterInfo(std::uint32_t, const char*) override { return true; }
    bool UnregisterCommand(std::uint32_t) override { return true; }
    bool UnregisterCommands(const cGZCommandInfoEntry*, std::uint32_t) override { return true; }
    bool GetCommandInfo(std::uint32_t, cIGZString&, cIGZString*) const override { return false; }
    std::uint32_t GetCommandID(const cIGZString&) const override { return 0; }
    std::uint32_t GetCommandIDFromCommandString(const char*, std::uint32_t) const override { return 0; }
    void EnumerateCommands(std::vector<std::uint32_t>&) const override {}
    bool RegisterCommandGenerator(cIGZCommandGenerator* g) override { generator = g; return true; }
    bool UnregisterCommandGenerator(cIGZCommandGenerator*) override { ++unregistered; generator = nullptr; return true; }
    cIGZCommandDispatcher* GetCommandDispatcher() const override { return nullptr; }
    bool SetCommandDispatcher(cIGZCommandDispatcher*) override { return true; }
    std::uint32_t ExecuteCommand(std::uint32_t id, cIGZCommandParameterSet* in, cIGZCommandParameterSet* out) override {
        lastInput.clear();
        for (std::uint32_t i = 0; i < in->GetParameterCount(); ++i) {
            cIGZVariant* v = in->GetParameter(i);
            lastInput.push_back(v ? v->GetValFloat64() : -1.0);
        }
        if (id != kDouble) return 7;
        out->SetStatusParameterValue(0);
        cIGZVariant* first = in->GetParameter(0);
        out->SetParameter(0, cRZVariant(first ? first->GetValFloat64() * 2.0 : 0.0));
        out->SetParameter(1, cRZVariant(cRZString("ok")));
        cRZVariant flag;
        flag.SetValBool(true);
        out->SetParameter(2, flag);
        return 0;
    }
    std::uint32_t ExecuteCommand(const char*, std::uint32_t, cIGZCommandParameterSet*) override { return 0; }
    std::uint32_t ExecuteCommandFormatted(const char*, cIGZCommandParameterSet*, ...) override { return 0; }
    bool ConvertStringToCommand(const char*, std::uint32_t, std::uint32_t&, cIGZCommandParameterSet*&) override { return false; }
    bool ConvertCommandToString(std::uint32_t, cIGZCommandParameterSet*, cIGZString&) override { return false; }
    bool ConvertCommandOutputToString(cIGZCommandParameterSet*, cIGZString&) override { return false; }
};

std::string Run(cISCLua* host, const char* code) {
    auto* lua = static_cast<lua5::cGZLua5*>(host->AsIGZLua5());
    lua5::cGZLua5Thread* t = lua->AsThread();
    const int top = t->GetTop();
    std::string result = "<error>";
    if (t->DoString(code) == 0) {
        t->GetGlobal("result");
        const char* text = t->ToString(-1);
        result = text ? text : "<nil>";
    }
    t->SetTop(top);
    return result;
}

}  // namespace

int main() {
    cISCLua* host = lua5::CreateSCLua();
    CHECK(host && host->Open(0x7e));
    auto* lua = static_cast<lua5::cGZLua5*>(host->AsIGZLua5());
    Server server;

    // control: before Init there is no table
    CHECK(Run(host, "result = type(sc4app)") == "nil");

    ILuaCommandGeneratorApi* api = CreateLua5CommandGenerator();
    CHECK(api->Init(&server, lua, cRZString("sc4app")));
    CHECK(server.generator != nullptr);
    CHECK(Run(host, "result = type(sc4app)") == "table");

    CHECK(server.generator->CommandRegistered(kDouble, cRZString("Double"), cRZString("doubles")));
    CHECK(server.generator->CommandRegistered(kQuiet, cRZString("Quiet"), cRZString("")));
    // a known id answers whether its stored name matches
    CHECK(server.generator->CommandRegistered(kDouble, cRZString("Double"), cRZString("")));
    CHECK(!server.generator->CommandRegistered(kDouble, cRZString("Other"), cRZString("")));
    CHECK(Run(host, "result = type(sc4app.Double) .. ' ' .. type(sc4app.Quiet)") == "function function");

    // a call: status, then the outputs in id order (0: number, 1: string, 2: boolean); the arguments as input parameters
    CHECK(Run(host, "local s, a, b, c = sc4app.Double(21, 'x', true) result = s .. ' ' .. a .. ' ' .. b .. ' ' .. tostring(c)")
          == "0 42 ok true");
    CHECK(server.lastInput.size() == 3 && server.lastInput[0] == 21.0);
    // a command that writes no outputs answers its status alone
    CHECK(Run(host, "result = tostring(sc4app.Quiet())") == "7");

    // unregistered: the entry is nil, the other stays
    CHECK(server.generator->CommandUnregistered(kQuiet, cRZString("Quiet"), cRZString("")));
    CHECK(!server.generator->CommandUnregistered(kQuiet, cRZString("Quiet"), cRZString("")));
    CHECK(Run(host, "result = type(sc4app.Quiet) .. ' ' .. type(sc4app.Double)") == "nil function");
    // the freed record is reused first
    CHECK(server.generator->CommandRegistered(0x9999, cRZString("Again"), cRZString("")));
    CHECK(Run(host, "result = type(sc4app.Again)") == "function");

    // Shutdown unregisters; a closure kept from before answers 2 (no server)
    api->Shutdown();
    CHECK(server.generator == nullptr && server.unregistered == 1);
    CHECK(Run(host, "result = tostring(sc4app.Double(1))") == "2");
    api->Release();

    // a global of another type: Init fails and unregisters again
    CHECK(Run(host, "sc4other = 5 result = 'x'") == "x");
    ILuaCommandGeneratorApi* second = CreateLua5CommandGenerator();
    CHECK(!second->Init(&server, lua, cRZString("sc4other")));
    CHECK(server.unregistered == 2);
    second->Release();

    host->Release();   // closes the Lua
    if (g_fail == 0) std::printf("gz_lua5commandgenerator: all passed\n");
    return g_fail == 0 ? 0 : 1;
}
