#include "gz/Lua5CommandGenerator.h"

#include "lua/Lua5.h"
#include "lua/Lua5Thread.h"
#include "rz/cRZVariant.h"

// Windows 0x008b6480. The original reserves 500 records and the free list in the constructor; Init (0x008b66a0,
// 0x0050a2a0, 0x008eba60) empties all three again, so a fresh generator starts with none either way.
cGZLua5CommandGenerator::cGZLua5CommandGenerator() = default;

// Windows 0x008b61c0
cGZLua5CommandGenerator::~cGZLua5CommandGenerator() {
    if (server_) server_->Release();
    if (output_) output_->Release();
    if (input_) input_->Release();
    if (lua_) lua_->Release();
}

std::uint32_t cGZLua5CommandGenerator::Release() {
    if (refCount_ > 1) return --refCount_;
    delete this;
    return 0;
}

// Windows 0x008b59c0: 0x0b90251f gives the generator view, 0x2bd144df the Lua view, 1 (cRZUnknown 0x009457c6) the object.
bool cGZLua5CommandGenerator::QueryInterface(std::uint32_t iid, void** out) {
    if (!out) return false;
    *out = nullptr;
    if (iid == 0x0b90251f || iid == 1) *out = static_cast<cIGZCommandGenerator*>(this);
    else if (iid == kGZIID_cGZLua5CommandGenerator) *out = static_cast<ILuaCommandGeneratorApi*>(&api_);
    if (!*out) return false;
    AddRef();
    return true;
}

// Windows 0x008b6750 (this = the 0x2bd144df view). A table name, a Lua and a server are required; the generator
// registers with the server (which reports every command already registered), then the global of that name must be a
// table: nil makes a new one, anything else unregisters the generator again and fails.
bool cGZLua5CommandGenerator::InitLua(cIGZCommandServer* server, lua5::cGZLua5* lua, const cRZString& tableName) {
    if (tableName.Strlen() == 0 || !lua || !server) return false;
    if (!server->RegisterCommandGenerator(this)) return false;
    lua5::cGZLua5Thread* thread = lua->AsThread();
    const char* name = tableName.ToChar();
    thread->PushString(name);
    thread->RawGet(lua5::kGlobalsIndex);
    const int type = thread->Type(-1);
    thread->Pop(1);
    if (type != lua5::kLuaTypeTable) {
        if (type != lua5::kLuaTypeNil) {
            server->UnregisterCommandGenerator(this);
            return false;
        }
        thread->PushString(name);
        thread->PushNewTable();
        thread->RawSet(lua5::kGlobalsIndex);
    }
    lua->AddRef();
    if (lua_) lua_->Release();
    lua_ = lua;
    server->AddRef();
    if (server_) server_->Release();
    server_ = server;
    tableName_ = tableName;
    auto* input = new cGZCommandParameterSet();
    input->AddRef();
    if (input_) input_->Release();
    input_ = input;
    auto* output = new cGZCommandParameterSet();
    output->AddRef();
    if (output_) output_->Release();
    output_ = output;
    records_.clear();
    freeIndices_.clear();
    byId_.clear();
    return true;
}

// Windows 0x008b68d0: unregisters from the server (the answer, true without a server), drops the server, the Lua and the
// parameter sets, and empties the records, the free list and the map. The Lua table keeps its functions.
bool cGZLua5CommandGenerator::Shutdown() {
    bool result = true;
    if (server_) {
        result = server_->UnregisterCommandGenerator(this);
        cIGZCommandServer* server = server_;
        server_ = nullptr;
        server->Release();
    }
    if (lua_) { lua5::cGZLua5* lua = lua_; lua_ = nullptr; lua->Release(); }
    if (input_) { cGZCommandParameterSet* set = input_; input_ = nullptr; set->Release(); }
    if (output_) { cGZCommandParameterSet* set = output_; output_ = nullptr; set->Release(); }
    records_.clear();
    freeIndices_.clear();
    byId_.clear();
    return result;
}

cGZLua5CommandGenerator::Record* cGZLua5CommandGenerator::FindRecord(std::uint32_t id, int* index) {
    auto found = byId_.find(id);
    if (found == byId_.end()) return nullptr;
    const int at = found->second;
    if (at < 0 || at >= static_cast<int>(records_.size()) || records_[at].id != id) return nullptr;
    if (index) *index = at;
    return &records_[at];
}

// Windows 0x008b6a00. A command already known answers whether its stored name equals this one (case-sensitive). A new one
// takes the first free record (20 more are added when none is free, their indices appended to the free list), and when
// the global table exists its entry `name` becomes the closure over (index, generator, Lua); the answer is true only then.
// The original reads the Lua unguarded: it is registered before the Lua is stored (InitLua), which works because no
// command exists yet when the script server starts; here a missing Lua answers false.
bool cGZLua5CommandGenerator::CommandRegistered(std::uint32_t id, const cIGZString& name, const cIGZString& help) {
    if (freeIndices_.empty()) {
        const int first = static_cast<int>(records_.size());
        const int last = first + 20;
        records_.resize(static_cast<std::size_t>(last));
        for (int i = first; i < last; ++i) freeIndices_.push_back(i);
    }
    auto known = byId_.find(id);
    if (known != byId_.end()) {
        const int at = known->second;
        if (at >= 0 && at < static_cast<int>(records_.size()) && records_[at].id == id)
            return records_[at].name.IsEqualToStringRef(name, true);
    }
    const int index = freeIndices_.front();
    freeIndices_.pop_front();
    byId_[id] = index;
    Record& record = records_[static_cast<std::size_t>(index)];
    record.id = id;
    record.name = cRZString(name.ToChar());
    record.help = cRZString(help.ToChar());
    if (!lua_) return false;
    lua5::cGZLua5Thread* thread = lua_->AsThread();
    const int top = thread->GetTop();
    bool result = false;
    thread->PushString(tableName_.ToChar());
    thread->RawGet(lua5::kGlobalsIndex);
    if (thread->Type(-1) == lua5::kLuaTypeTable) {
        thread->PushString(record.name.ToChar());
        thread->PushNumber(static_cast<double>(index));
        thread->PushLightUserData(this);
        thread->PushLightUserData(lua_);
        thread->PushCClosure(&cGZLua5CommandGenerator::CallCommand, 3);
        thread->RawSet(-3);
        result = true;
    }
    thread->SetTop(top);
    return result;
}

// Windows 0x008b5a40: a known command's record goes back to the front of the free list, the map forgets it and the
// table entry of its stored name is set to nil. The record keeps its strings.
bool cGZLua5CommandGenerator::CommandUnregistered(std::uint32_t id, const cIGZString&, const cIGZString&) {
    int index = -1;
    Record* record = FindRecord(id, &index);
    if (!record) return false;
    freeIndices_.push_front(index);
    byId_.erase(id);
    if (!lua_) return true;
    lua5::cGZLua5Thread* thread = lua_->AsThread();
    thread->PushString(tableName_.ToChar());
    thread->RawGet(lua5::kGlobalsIndex);
    if (thread->Type(-1) == lua5::kLuaTypeTable) {
        thread->PushString(record->name.ToChar());
        thread->PushNil();
        thread->RawSet(-3);
    }
    thread->Pop(1);
    return true;
}

// Windows 0x008b5b70. Upvalues: 1 the record index, 2 the generator, 3 the Lua it was made in (a closure carried into
// another Lua, or a generator that lost its server, answers 2 = unknown command). The arguments become input parameters
// 0..n-1; the command's status is the first result, then every output parameter but the status one: booleans, numbers
// (types 2..0xe, read as Float64) or the value as a string.
int cGZLua5CommandGenerator::CallCommand(lua5::lua_State* state) {
    lua5::cGZLua5Thread* thread = lua5::LuaApi().get_thread_slot(state);
    if (!thread) return 0;
    auto* self = static_cast<cGZLua5CommandGenerator*>(thread->ToUserData(thread->GetUpValueIndex(2)));
    void* lua = thread->ToUserData(thread->GetUpValueIndex(3));
    Record* record = nullptr;
    if (self && self->server_ && lua == self->lua_) {
        const int index = static_cast<int>(thread->ToNumber(thread->GetUpValueIndex(1)));
        if (index >= 0 && index < static_cast<int>(self->records_.size())) record = &self->records_[static_cast<std::size_t>(index)];
    }
    if (!record) {
        thread->PushNumber(2.0);
        return 1;
    }
    cGZCommandParameterSet* input = self->input_;
    cGZCommandParameterSet* output = self->output_;
    input->SetParameterCount(0);
    output->SetParameterCount(0);
    const int count = thread->GetTop();
    for (int i = 1; i <= count; ++i) {
        cRZVariant value;
        switch (thread->Type(i)) {
        case lua5::kLuaTypeBoolean: value.SetValBool(thread->ToBoolean(i)); break;
        case lua5::kLuaTypeNumber: value.SetValFloat64(thread->ToNumber(i)); break;
        case lua5::kLuaTypeString: value.SetValString(cRZString(thread->ToString(i))); break;
        default: value.SetValFloat64(0.0); break;
        }
        input->SetParameter(static_cast<std::uint32_t>(i - 1), value);
    }
    const std::uint32_t status = self->server_->ExecuteCommand(record->id, input, output);
    thread->PushNumber(static_cast<double>(static_cast<std::int32_t>(status)));
    int results = 1;
    cRZString text;
    for (std::uint32_t id = output->GetFirstParameterID(); id != kGZNoParameterID; id = output->GetNextParameterID(id)) {
        if (id == kGZStatusParameterID) continue;
        cIGZVariant* value = output->GetParameter(id);
        if (!value) {
            thread->PushNil();
        } else {
            const std::uint16_t type = value->GetType();
            if (type == cIGZVariant::kTypeBool) {
                thread->PushBoolean(value->GetValBool());
            } else if (type > cIGZVariant::kTypeBool && type <= cIGZVariant::kTypeRZChar) {
                thread->PushNumber(value->GetValFloat64());
            } else {
                value->GetValString(text);
                thread->PushString(text.ToChar());
            }
        }
        ++results;
    }
    return results;
}

ILuaCommandGeneratorApi* CreateLua5CommandGenerator() {
    auto* generator = new cGZLua5CommandGenerator();
    generator->AddRef();
    return generator->AsLuaApi();
}
