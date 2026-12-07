// cGZLua5CommandGenerator — the command generator that exposes every registered framework command to the script server's
// Lua as a function in one global table ("sc4app"): GZCOM class 0x2bd13fb4, interface 0x2bd144df, made by the Lua COM
// director (GOG Windows build 0x00880000; constructor 0x008b6480, 0x58 bytes, tables 0x00ac8be0 / 0x00ac8bc4 / 0x00ac8bb0).
//
// Each registered command gets a record (id, name, help) in a vector whose free slots are kept in a list; a hash map finds a
// record by command id. The table entry is a C closure over three upvalues: the record index, the generator and the Lua it
// was made in. Calling it from Lua fills the input parameter set with the arguments (booleans, numbers as Float64, strings,
// 0.0 for anything else), executes the command through the command server and returns the status followed by every
// output parameter (the status parameter itself skipped).
#pragma once
#include <cstdint>
#include <list>
#include <unordered_map>
#include <vector>

#include "gz/CommandParameterSet.h"
#include "gz/CommandServer.h"
#include "gz/LuaScriptServer.h"
#include "rz/cRZString.h"

constexpr std::uint32_t kGZCLSID_cGZLua5CommandGenerator = 0x2bd13fb4;
constexpr std::uint32_t kGZIID_cGZLua5CommandGenerator = 0x2bd144df;

class cGZLua5CommandGenerator final : public cIGZCommandGenerator {
public:
    cGZLua5CommandGenerator();            // Windows 0x008b6480
    ~cGZLua5CommandGenerator();           // Windows 0x008b61c0

    // cIGZUnknown (Windows 0x008b59c0: ids 0x0b90251f and 0x2bd144df)
    bool QueryInterface(std::uint32_t iid, void** out) override;
    std::uint32_t AddRef() override { return ++refCount_; }
    std::uint32_t Release() override;

    // cIGZCommandGenerator (table 0x00ac8bc4)
    bool Init() override { return true; }                                                         // slot 3, 0x00648ef0
    bool Shutdown() override;                                                                       // slot 4, 0x008b68d0
    bool CommandRegistered(std::uint32_t id, const cIGZString& name, const cIGZString& help) override;     // slot 5, 0x008b6a00
    bool CommandUnregistered(std::uint32_t id, const cIGZString& name, const cIGZString& help) override;   // slot 6, 0x008b5a40

    // The interface 0x2bd144df the script server holds (table 0x00ac8bb0).
    ILuaCommandGeneratorApi* AsLuaApi() { return &api_; }
    // slot 4, 0x008b6750: registers with the command server and makes sure the global table exists.
    bool InitLua(cIGZCommandServer* server, lua5::cGZLua5* lua, const cRZString& tableName);

private:
    struct Record {                   // 0x2c bytes
        std::uint32_t id = 0;         // +0
        cRZString name;               // +4
        cRZString help;               // +0x18
    };
    class LuaApiView final : public ILuaCommandGeneratorApi {
    public:
        explicit LuaApiView(cGZLua5CommandGenerator& owner) : owner_(owner) {}
        std::uint32_t AddRef() override { return owner_.AddRef(); }
        std::uint32_t Release() override { return owner_.Release(); }
        bool Init(cIGZCommandServer* server, lua5::cGZLua5* lua, const cRZString& tableName) override {
            return owner_.InitLua(server, lua, tableName);
        }
        void Shutdown() override { owner_.Shutdown(); }   // slot 3, 0x008b59b0: the generator view, then its Shutdown
    private:
        cGZLua5CommandGenerator& owner_;
    };

    // Windows 0x008b5b70: the Lua C closure behind every sc4app.<command>.
    static int CallCommand(lua5::lua_State* state);
    // The record of a command id, or null (the hash map, then the index checked against the vector and the record's id).
    Record* FindRecord(std::uint32_t id, int* index);

    std::uint32_t refCount_ = 0;
    LuaApiView api_{*this};
    lua5::cGZLua5* lua_ = nullptr;                    // +0x10 (counted)
    std::vector<Record> records_;                     // +0x14
    std::list<int> freeIndices_;                      // +0x20
    std::unordered_map<std::uint32_t, int> byId_;     // +0x24
    cGZCommandParameterSet* input_ = nullptr;         // +0x38 (counted)
    cGZCommandParameterSet* output_ = nullptr;        // +0x3c (counted)
    cIGZCommandServer* server_ = nullptr;             // +0x40 (counted)
    cRZString tableName_;                             // +0x44
};

// GZCOM: a new generator with one reference, as its interface 0x2bd144df.
ILuaCommandGeneratorApi* CreateLua5CommandGenerator();
