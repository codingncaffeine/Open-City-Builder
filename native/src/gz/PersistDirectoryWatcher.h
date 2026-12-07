// cGZPersistDirectoryWatcher (GOG Windows table 0x00ada628, constructor 0x00985148, 0x30 bytes): the resource
// manager director's directory watcher (class 0xe953da68, interface cIGZPersistDirectoryWatcher 0xe953da64). It
// watches one directory on its own thread and, for each change, posts message 0x6ae76406 (data 1 = the user value,
// string = the directory) through message server 2: to the notification target when one is set, else to every
// listener. nSCRes::cFileParser makes one per folder of a file added with flag 2 (0x00681da0) and is the target.
// Layout: +4 the reference count, +8 the directory (cRZString), +0x1c the change flags, +0x20 the option flags (1 =
// watch the subtree, 2 = report once), +0x24 the target (referenced), +0x28 the user value, +0x2c the state block
// (started byte, change handle +4, stop event +8, stop byte +0x14, lock +0x18).
#pragma once
#include <atomic>
#include <cstdint>
#include <mutex>
#include <thread>

#include "gz/cIGZUnknown.h"
#include "rz/Threading.h"
#include "rz/cRZString.h"

class cIGZMessageTarget2;

constexpr std::uint32_t kGZCLSID_cGZPersistDirectoryWatcher = 0xe953da68;
constexpr std::uint32_t kGZIID_cIGZPersistDirectoryWatcher = 0xe953da64;
constexpr std::uint32_t kGZMessageDirectoryChanged = 0x6ae76406;

class cIGZPersistDirectoryWatcher : public cIGZUnknown {
public:
    virtual std::uint32_t GetOptionFlags() const = 0;                                  // [3]
    virtual bool Init() = 0;                                                           // [4]
    virtual bool Shutdown() = 0;                                                       // [5]
    virtual bool Start() = 0;                                                          // [6]
    virtual bool Stop() = 0;                                                           // [7]
    virtual void SetNotificationTarget(cIGZMessageTarget2* target) = 0;                // [8]
    virtual void SetUserData(std::uint32_t value) = 0;                                 // [9]
    virtual void SetWatch(const cIGZString& directory, std::uint32_t changeFlags, std::uint32_t optionFlags) = 0;   // [10]
    virtual bool IsStarted() const = 0;                                                // [11]
    virtual bool GetWatchedDirectory(cIGZString& out) const = 0;                       // [12]
    virtual std::uint32_t GetChangeTypeFlags() const = 0;                              // [13]
};

class cGZPersistDirectoryWatcher final : public cIGZPersistDirectoryWatcher {
public:
    cGZPersistDirectoryWatcher();                                                      // @ 0x00985148
    ~cGZPersistDirectoryWatcher();                                                     // @ 0x0098518d
    cGZPersistDirectoryWatcher(const cGZPersistDirectoryWatcher&) = delete;
    cGZPersistDirectoryWatcher& operator=(const cGZPersistDirectoryWatcher&) = delete;

    bool QueryInterface(std::uint32_t iid, void** out) override;                       // @ 0x00984fd8
    std::uint32_t AddRef() override { return ++refCount_; }                            // @ 0x00968b60
    std::uint32_t Release() override;                                                  // @ 0x00985001

    std::uint32_t GetOptionFlags() const override { return optionFlags_; }             // @ 0x009d8564
    bool Init() override { return true; }                                              // @ 0x00949ade
    bool Shutdown() override;                                                          // @ 0x0098510a
    bool Start() override;                                                             // @ 0x0098540f
    bool Stop() override;                                                              // @ 0x0098507b
    void SetNotificationTarget(cIGZMessageTarget2* target) override;                   // @ 0x00985140
    void SetUserData(std::uint32_t value) override { userData_ = value; }              // @ 0x00985027
    void SetWatch(const cIGZString& directory, std::uint32_t changeFlags, std::uint32_t optionFlags) override;   // @ 0x00985031
    bool IsStarted() const override { return started_; }                               // @ 0x00985075
    bool GetWatchedDirectory(cIGZString& out) const override;                          // @ 0x00985013
    std::uint32_t GetChangeTypeFlags() const override { return changeFlags_; }         // @ 0x009d8539

    bool Notify();                                                                     // @ 0x009851f9

private:
    static void ThreadProc(cGZPersistDirectoryWatcher* self);                         // @ 0x009852af

    std::uint32_t refCount_ = 0;                            // +4
    cRZString directory_;                                   // +8
    std::uint32_t changeFlags_ = 0;                         // +0x1c
    std::uint32_t optionFlags_ = 0;                         // +0x20
    cIGZMessageTarget2* target_ = nullptr;                  // +0x24
    std::uint32_t userData_ = 0;                            // +0x28
    std::atomic<bool> started_{false};                      // state +0
    std::atomic<bool> stopping_{false};                     // state +0x14
    mutable std::recursive_mutex lock_;                     // state +0x18
    DirectoryChangeWait wait_;                              // state +4 / +8
    std::thread thread_;
};
