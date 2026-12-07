#include "rz/Threading.h"

#include "gz/cGZMessageServer.h"
#include "platform/MacTools.h"

#if defined(__linux__)
#include <poll.h>
#include <sys/eventfd.h>
#include <sys/inotify.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

#include <chrono>
#include <filesystem>
#include <system_error>

#include <cerrno>
#include <cstring>
#include <ctime>

cRZMutex::cRZMutex(const cIGZString& name) : name_(name.ToChar()) {
    valid_ = pthread_mutex_init(&mutex_, nullptr) != -1;
}

cRZMutex::~cRZMutex() = default;

bool cRZMutex::Release() {
    delete this;
    return false;
}

bool cRZMutex::Lock() { return pthread_mutex_lock(&mutex_) == 0; }
bool cRZMutex::TryLock() { return pthread_mutex_trylock(&mutex_) == 0; }
bool cRZMutex::Unlock() { return pthread_mutex_unlock(&mutex_) == 0; }

bool cRZMutex::GetMutexHandle(void* destination) const {
    std::memcpy(destination, &mutex_, sizeof mutex_);
    return true;
}

cRZThreadSignal::cRZThreadSignal(int manualReset) : manualReset_(manualReset) {
    pthread_cond_init(&cond_, nullptr);
    pthread_mutex_init(&guard_, nullptr);
}

cRZThreadSignal::~cRZThreadSignal() {
    pthread_cond_destroy(&cond_);
    pthread_mutex_destroy(&guard_);
}

bool cRZThreadSignal::Release() {
    delete this;
    return false;
}

bool cRZThreadSignal::Signal() { return pthread_cond_signal(&cond_) == 0; }
bool cRZThreadSignal::Broadcast() { return pthread_cond_broadcast(&cond_) == 0; }

// The wait is done against a private, never-locked mutex (as in the original), so on a platform that checks the
// owner the wait reports an error immediately and the result is "timed out".
int cRZThreadSignal::TimedWait(std::uint32_t milliseconds) {
    pthread_mutex_lock(&guard_);
    pthread_mutex_t local;
    pthread_mutex_init(&local, nullptr);
    int result;
    if (milliseconds == 0xffffffffu) {
        result = pthread_cond_wait(&cond_, &local);
    } else {
        timespec deadline{};
        deadline.tv_sec = time(nullptr) + milliseconds / 1000;
        deadline.tv_nsec = static_cast<long>((milliseconds % 1000) * 1000000);
        result = pthread_cond_timedwait(&cond_, &local, &deadline);
        if (result == -1) result = errno == EAGAIN ? 1 : -1;
    }
    pthread_mutex_destroy(&local);
    pthread_mutex_unlock(&guard_);
    return result + 1;
}

bool cRZThreadSignal::GetEventHandle(void* destination) const {
    std::memcpy(destination, &cond_, sizeof cond_);
    return true;
}

// ---- the directory change wait --------------------------------------------------------------------------------

#if defined(__linux__)
namespace {
constexpr std::uint32_t kNameEvents = IN_CREATE | IN_DELETE | IN_MOVED_FROM | IN_MOVED_TO | IN_DELETE_SELF | IN_MOVE_SELF;
constexpr std::uint32_t kWatchMask = kNameEvents | IN_CLOSE_WRITE | IN_MODIFY | IN_ATTRIB | IN_ONLYDIR;
}  // namespace

bool DirectoryChangeWait::Open(const char* directory, bool subtree, std::uint32_t changeFlags) {
    Close();
    changeFd_ = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
    if (changeFd_ < 0) return false;
    subtree_ = subtree;
    flags_ = changeFlags;
    const int watch = inotify_add_watch(changeFd_, directory, kWatchMask);
    if (watch < 0) {
        Close();
        return false;
    }
    watches_[watch] = directory;
    if (subtree_) AddChildren(directory);
    return true;
}

void DirectoryChangeWait::AddTree(const std::string& directory) {
    const int watch = inotify_add_watch(changeFd_, directory.c_str(), kWatchMask);
    if (watch < 0) return;
    watches_[watch] = directory;
    AddChildren(directory);
}

void DirectoryChangeWait::AddChildren(const std::string& directory) {
    std::error_code error;
    for (std::filesystem::recursive_directory_iterator it(directory, error), end; !error && it != end; it.increment(error)) {
        if (it->is_directory(error) && !it->is_symlink(error)) {
            const int child = inotify_add_watch(changeFd_, it->path().c_str(), kWatchMask);
            if (child >= 0) watches_[child] = it->path().string();
        }
    }
}

bool DirectoryChangeWait::CreateStopEvent() {
    if (stopFd_ < 0) stopFd_ = eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK);
    return stopFd_ >= 0;
}

void DirectoryChangeWait::SignalStop() {
    if (stopFd_ < 0) return;
    const std::uint64_t one = 1;
    [[maybe_unused]] const ssize_t written = write(stopFd_, &one, sizeof one);
}

bool DirectoryChangeWait::Matches(std::uint32_t mask, const char* name, int watch) const {
    const bool directory = (mask & IN_ISDIR) != 0 || (mask & (IN_DELETE_SELF | IN_MOVE_SELF)) != 0;
    if (mask & kNameEvents) {
        if (directory) return (flags_ & 2) != 0;
        if (!(flags_ & 1)) return false;
        if (!(mask & IN_CREATE)) return true;
        // a new regular file with one link counts when its writer closes it (Wait keeps it in pending_)
        const auto found = watches_.find(watch);
        struct stat info {};
        if (found == watches_.end() || lstat((found->second + "/" + name).c_str(), &info) != 0) return true;
        return !S_ISREG(info.st_mode) || info.st_nlink > 1;
    }
    if (mask & IN_ATTRIB) return (flags_ & (4 | 0x100)) != 0;
    if (mask & (IN_MODIFY | IN_CLOSE_WRITE)) return (flags_ & (8 | 0x10)) != 0;
    return false;
}

int DirectoryChangeWait::Wait() {
    if (changeFd_ < 0) return -1;
    alignas(inotify_event) char buffer[16 * 1024];
    for (;;) {
        if (watches_.empty()) return -1;                        // the watched directory is gone: FindNext fails
        pollfd fds[2] = {{changeFd_, POLLIN, 0}, {stopFd_, POLLIN, 0}};
        const int ready = poll(fds, stopFd_ >= 0 ? 2 : 1, -1);
        if (ready < 0) {
            if (errno == EINTR) continue;
            return -1;
        }
        if (stopFd_ >= 0 && (fds[1].revents & POLLIN)) return 1;
        if (fds[0].revents & (POLLERR | POLLNVAL)) return -1;
        if (!(fds[0].revents & POLLIN)) continue;
        bool changed = false;
        for (;;) {
            const ssize_t length = read(changeFd_, buffer, sizeof buffer);
            if (length <= 0) break;
            for (ssize_t at = 0; at < length;) {
                const auto* event = reinterpret_cast<const inotify_event*>(buffer + at);
                at += static_cast<ssize_t>(sizeof(inotify_event) + event->len);
                const char* name = event->len ? event->name : "";
                const auto found = watches_.find(event->wd);
                const std::string path = found == watches_.end() ? std::string() : found->second + "/" + name;
                if (event->mask & IN_IGNORED) {
                    watches_.erase(event->wd);
                    continue;
                }
                if (subtree_ && (event->mask & IN_ISDIR) && (event->mask & (IN_CREATE | IN_MOVED_TO)) && !path.empty()) AddTree(path);
                if (!(event->mask & IN_ISDIR) && !path.empty()) {
                    if (event->mask & IN_CREATE) {
                        if (!Matches(event->mask, name, event->wd)) {
                            if (flags_ & 1) pending_.insert(path);
                        } else {
                            changed = true;
                        }
                        continue;
                    }
                    if ((event->mask & IN_CLOSE_WRITE) && pending_.erase(path)) {
                        changed = true;                         // the new file is whole: its name change
                        continue;
                    }
                    if (event->mask & (IN_DELETE | IN_MOVED_FROM)) pending_.erase(path);
                }
                if (Matches(event->mask, name, event->wd)) changed = true;
            }
        }
        if (changed) return 0;
    }
}

void DirectoryChangeWait::Close() {
    if (changeFd_ >= 0) close(changeFd_);
    changeFd_ = -1;
    watches_.clear();
    pending_.clear();
}

void DirectoryChangeWait::CloseStopEvent() {
    if (stopFd_ >= 0) close(stopFd_);
    stopFd_ = -1;
}
#else
bool DirectoryChangeWait::Open(const char*, bool, std::uint32_t) { return false; }
void DirectoryChangeWait::AddTree(const std::string&) {}
void DirectoryChangeWait::AddChildren(const std::string&) {}
bool DirectoryChangeWait::CreateStopEvent() { return false; }
void DirectoryChangeWait::SignalStop() {}
bool DirectoryChangeWait::Matches(std::uint32_t, const char*, int) const { return false; }
int DirectoryChangeWait::Wait() { return -1; }
void DirectoryChangeWait::Close() {}
void DirectoryChangeWait::CloseStopEvent() {}
#endif

// ---- the application's folder watcher ----------------------------------------------------------------------------

namespace {
// the thread's change flags: the watcher's bits 0..4 as they are, 0x20 -> 0x100 (0x005c0f90)
std::uint32_t WindowsChangeFilter(std::uint32_t flags) {
    std::uint32_t filter = flags & 0x1f;
    if (flags & 0x20) filter |= 0x100;
    return filter;
}
}  // namespace

FileChangeNotification::~FileChangeNotification() {
    Shutdown();
    if (thread_.joinable()) {
        if (thread_.get_id() == std::this_thread::get_id()) thread_.detach();
        else thread_.join();
    }
}

bool FileChangeNotification::GetWatchedDirectory(cIGZString& out) const {
    std::lock_guard<std::recursive_mutex> guard(lock_);
    out.Copy(directory_);
    return true;
}

bool FileChangeNotification::SetWatchedDirectory(const cIGZString& directory) {
    std::lock_guard<std::recursive_mutex> guard(lock_);
    if (started_) return false;
    directory_.Copy(directory);
    return true;
}

bool FileChangeNotification::SetChangeTypeFlags(std::uint32_t flags) {
    std::lock_guard<std::recursive_mutex> guard(lock_);
    if (started_) return false;
    changeFlags_ = flags;
    return true;
}

bool FileChangeNotification::SetOptionFlags(std::uint32_t flags) {
    std::lock_guard<std::recursive_mutex> guard(lock_);
    if (started_) return false;
    optionFlags_ = flags;
    return true;
}

void FileChangeNotification::SetNotificationTarget(cIGZMessageTarget* target) {
    std::lock_guard<std::recursive_mutex> guard(lock_);
    if (target == target_) return;
    if (target) target->AddRef();
    if (target_) target_->Release();
    target_ = target;
}

// The stop event is made here, before the thread runs (the GOG Windows thread makes it on its first pass, so a Stop
// in between finds no event to signal).
bool FileChangeNotification::Start() {
    std::lock_guard<std::recursive_mutex> guard(lock_);
    if (started_ || changeFlags_ == 0 || directory_.Strlen() == 0) return false;
    if (thread_.joinable()) thread_.join();                 // the last run's thread has ended (started_ is clear)
    if (!wait_.HasStopEvent() && !wait_.CreateStopEvent()) return false;
    stopping_ = false;
    started_ = true;
    try {
        thread_ = std::thread(&FileChangeNotification::ThreadProc, this);
    } catch (const std::system_error&) {
        started_ = false;
        return false;
    }
    return true;
}

void FileChangeNotification::JoinOrLeave() {
    if (!started_ && thread_.joinable() && thread_.get_id() != std::this_thread::get_id()) thread_.join();
}

bool FileChangeNotification::Stop() {
    {
        std::lock_guard<std::recursive_mutex> guard(lock_);
        if (!started_) return false;
        stopping_ = true;
    }
    wait_.SignalStop();
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(3000);
    while (started_ && std::chrono::steady_clock::now() < deadline) std::this_thread::sleep_for(std::chrono::milliseconds(100));
    JoinOrLeave();
    return true;
}

// The GOG Windows Shutdown stops the thread with its lock held; here the lock is taken after the stop, so a thread that
// is sending a change notice can finish it instead of holding the stop for its full 3 s. A thread still running after
// the stop keeps its handles and closes them itself.
bool FileChangeNotification::Shutdown() {
    if (started_) Stop();
    std::lock_guard<std::recursive_mutex> guard(lock_);
    if (!started_) {
        wait_.Close();
        wait_.CloseStopEvent();
    }
    if (target_) {
        target_->Release();
        target_ = nullptr;
    }
    return true;
}

bool FileChangeNotification::Notify() {
    std::lock_guard<std::recursive_mutex> guard(lock_);
    cGZMessage message;
    message.type = 0x87163754;
    message.param1 = reinterpret_cast<std::uintptr_t>(this);
    if (target_) target_->DoMessage(message);
    return target_ != nullptr;
}

void FileChangeNotification::ThreadProc(FileChangeNotification* self) {
    std::string directory;
    std::uint32_t options, filter;
    {
        std::lock_guard<std::recursive_mutex> guard(self->lock_);
        directory = self->directory_.ToChar();
        options = self->optionFlags_;
        filter = WindowsChangeFilter(self->changeFlags_);
    }
    const bool once = (options & 2) != 0;
    if (filter != 0 && !directory.empty() && self->wait_.Open(directory.c_str(), (options & 1) != 0, filter)) {
        if (!self->stopping_ && self->wait_.Wait() == 0) {
            self->Notify();
            while (!once && !self->stopping_ && self->wait_.Wait() == 0) self->Notify();
        }
        self->wait_.Close();
    }
    self->started_ = false;
}

void cRZThread::SleepCurrentThread(std::uint32_t microseconds) { MacTools::Sleep(microseconds / 1000); }
