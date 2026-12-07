// cRZMutex (0x100044412..0x1000444b4), cRZThreadSignal (0x1001fbc4e..0x1001fbe1a) and FileChangeNotification: the
// framework's POSIX threading primitives and the application's plug-in folder watcher. The mutex and the signal
// are plain objects whose vtable starts with Release (they are not COM objects); both hand their native handle
// out as a raw byte copy.
#pragma once
#include <pthread.h>

#include <atomic>
#include <cstdint>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <thread>

#include "gz/cIGZString.h"
#include "rz/cRZString.h"

// cRZThread (only the static the application uses)
class cRZThread {
public:
    // @ 0x100038c5e: microseconds, passed on as milliseconds (MacTools::Sleep(us / 1000))
    static void SleepCurrentThread(std::uint32_t microseconds);
};

class cRZMutex {
public:
    explicit cRZMutex(const cIGZString& name);
    virtual ~cRZMutex();
    cRZMutex(const cRZMutex&) = delete;
    cRZMutex& operator=(const cRZMutex&) = delete;

    bool Release();                         // destroys the mutex; always reports false
    bool Lock();
    bool Unlock();
    bool TryLock();
    bool IsValid() const { return valid_; }
    bool GetMutexHandle(void* destination) const;   // copies the pthread_mutex_t

private:
    pthread_mutex_t mutex_{};               // 0x40 bytes
    bool valid_ = false;                    // +0x40 (pthread_mutex_init succeeded)
    std::string name_;
};

class cRZThreadSignal {
public:
    explicit cRZThreadSignal(int manualReset);
    virtual ~cRZThreadSignal();
    cRZThreadSignal(const cRZThreadSignal&) = delete;
    cRZThreadSignal& operator=(const cRZThreadSignal&) = delete;

    bool Release();
    bool Signal();
    bool Broadcast();
    bool Unsignal() { return true; }
    // 0 error, 1 signalled, 2 timed out (0xffffffff waits forever).
    int TimedWait(std::uint32_t milliseconds);
    bool IsValid() const { return true; }
    bool ManualReset() const { return manualReset_ != 0; }
    bool GetEventHandle(void* destination) const;   // copies the pthread_cond_t

private:
    pthread_cond_t cond_{};                 // 0x30 bytes
    int manualReset_ = 0;                   // +0x30
    pthread_mutex_t guard_{};               // the internal critical section (+0x40..)
};

// The directory change wait under both file change watchers: the GOG Windows build's FindFirstChangeNotificationA /
// FindNextChangeNotification / WaitForMultipleObjects({change, stop event}) / FindCloseChangeNotification, on Linux
// with inotify (one watch per directory, added for new subdirectories when the subtree is watched). The change flags
// are the Windows FILE_NOTIFY_CHANGE_* bits the watchers pass (after their 0x20 -> 0x100 remap): 1 file names, 2
// directory names, 4 attributes, 8 size, 0x10 last write, 0x100 security. A new regular file counts once its writer
// closes it (IN_CLOSE_WRITE), so a library copied into a watched folder is whole when the watcher reports it; a
// renamed, moved or deleted entry counts at once. Elsewhere Open() fails, as FindFirstChangeNotificationA does for a
// missing directory, and the watcher thread ends without reporting.
class DirectoryChangeWait {
public:
    DirectoryChangeWait() = default;
    ~DirectoryChangeWait() { Close(); }
    DirectoryChangeWait(const DirectoryChangeWait&) = delete;
    DirectoryChangeWait& operator=(const DirectoryChangeWait&) = delete;

    bool Open(const char* directory, bool subtree, std::uint32_t changeFlags);   // FindFirstChangeNotificationA
    bool CreateStopEvent();                                 // CreateEventA(manual reset, not signalled)
    void SignalStop();                                      // SetEvent (thread safe)
    // WaitForMultipleObjects({change, stop}, any, INFINITE) + FindNextChangeNotification: 0 = a change (every change
    // queued until now is consumed with it), 1 = the stop event, -1 = a failed wait.
    int Wait();
    bool IsOpen() const { return changeFd_ >= 0; }
    bool HasStopEvent() const { return stopFd_ >= 0; }
    void Close();                                           // FindCloseChangeNotification
    void CloseStopEvent();                                  // CloseHandle(stop event)

private:
    bool Matches(std::uint32_t mask, const char* name, int watch) const;
    void AddTree(const std::string& directory);            // a new subdirectory and everything under it
    void AddChildren(const std::string& directory);
    int changeFd_ = -1;                                     // the change handle (inotify)
    int stopFd_ = -1;                                       // the stop event (eventfd, never read: manual reset)
    bool subtree_ = false;
    std::uint32_t flags_ = 0;
    std::map<int, std::string> watches_;                    // watch descriptor -> its directory
    std::set<std::string> pending_;                         // new regular files whose writer has not closed them
};

class cIGZMessageTarget;

// The application's plug-in folder watcher (GOG Windows 0x005c0bf0..0x005c1140, thread 0x005c0f90, destructor
// 0x005c0f40). The object is the watched directory string (cRZString at +0), then the change flags (+0x14), the option
// flags (+0x18: 1 = watch the subtree, 2 = report once; the constructor 0x005c0eb0 starts at 1), the notification
// target (+0x1c, referenced) and the state block (+0x28: started byte, stop byte +0xc, lock +0x10, change handle +0x18,
// stop event +0x1c). Each change sends message 0x87163754 (param = the watcher) to the target, on the watcher thread,
// under the watcher's lock (0x005c0e30). The setters refuse while the thread runs. The GOG Windows build has no setter
// for the second target the notify also serves (+0x20, a message server posted to), so it is always empty here.
class FileChangeNotification {
public:
    FileChangeNotification() = default;
    ~FileChangeNotification();                              // @ 0x005c0f40: Shutdown
    FileChangeNotification(const FileChangeNotification&) = delete;
    FileChangeNotification& operator=(const FileChangeNotification&) = delete;

    bool Init() { return true; }                            // @ 0x00648f00
    bool Shutdown();                                        // @ 0x005c0dc0: Stop when started, close the handles, drop the target
    bool Start();                                           // @ 0x005c1140: needs change flags and a directory
    bool IsStarted() const { return started_; }             // @ 0x005c0d10
    bool Stop();                                            // @ 0x005c0d20: signal, then wait up to 3 s for the thread
    bool GetWatchedDirectory(cIGZString& out) const;
    bool SetWatchedDirectory(const cIGZString& directory); // @ 0x005c0bf0
    bool SetChangeTypeFlags(std::uint32_t flags);           // @ 0x005c0c90
    bool SetOptionFlags(std::uint32_t flags);               // @ 0x005c0cd0
    void SetNotificationTarget(cIGZMessageTarget* target);  // @ 0x005c0c40
    bool Notify();                                          // @ 0x005c0e30: true when a target took the message
    cRZString& Directory() { return directory_; }           // the object is itself the watched-directory string

private:
    static void ThreadProc(FileChangeNotification* self);   // @ 0x005c0f90
    void JoinOrLeave();

    cRZString directory_;
    std::uint32_t changeFlags_ = 0;                         // +0x14
    std::uint32_t optionFlags_ = 1;                         // +0x18
    cIGZMessageTarget* target_ = nullptr;                   // +0x1c
    std::atomic<bool> started_{false};                      // state +0
    std::atomic<bool> stopping_{false};                     // state +0xc
    mutable std::recursive_mutex lock_;                     // state +0x10
    DirectoryChangeWait wait_;                              // state +0x18 / +0x1c
    std::thread thread_;
};
