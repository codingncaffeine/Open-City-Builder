#include "gz/PersistDirectoryWatcher.h"

#include <chrono>
#include <system_error>

#include "gz/cIGZMessage2.h"
#include "gz/cGZMessageServer2.h"
#include "rz/COMDirectors.h"
#include "rz/cRZMessage2Standard.h"
#include "rz/cRZSysServPtr.h"

namespace {
// the thread's change flags: bits 0..4 as they are, 0x20 -> 0x100 (0x009852af)
std::uint32_t WindowsChangeFilter(std::uint32_t flags) {
    std::uint32_t filter = flags & 0x1f;
    if (flags & 0x20) filter |= 0x100;
    return filter;
}

// cGZResManCOMDirector's class 0xe953da68 (its constructor 0x009751df adds it last, maker 0x009851c7)
const bool registered = (gz::RegisterDirectorMaker("cGZPersistDirectoryWatcher",
                                                   +[]() -> cIGZUnknown* { return new cGZPersistDirectoryWatcher(); }),
                         true);
}  // namespace

// Windows 0x00985148: flags, target, user value 0 and the state block, all set by the member initializers.
cGZPersistDirectoryWatcher::cGZPersistDirectoryWatcher() {}

cGZPersistDirectoryWatcher::~cGZPersistDirectoryWatcher() {
    Shutdown();
    if (thread_.joinable()) {
        if (thread_.get_id() == std::this_thread::get_id()) thread_.detach();
        else thread_.join();
    }
    wait_.Close();
    wait_.CloseStopEvent();
}

bool cGZPersistDirectoryWatcher::QueryInterface(std::uint32_t iid, void** out) {
    if (!out || (iid != 1 && iid != kGZIID_cIGZPersistDirectoryWatcher)) return false;
    *out = static_cast<cIGZPersistDirectoryWatcher*>(this);
    AddRef();
    return true;
}

std::uint32_t cGZPersistDirectoryWatcher::Release() {
    if (--refCount_ != 0) return refCount_;
    delete this;
    return 0;
}

// The GOG Windows Shutdown stops the thread with its lock held; here the stop comes first, so a thread that is posting
// a change notice can finish it (see FileChangeNotification::Shutdown).
bool cGZPersistDirectoryWatcher::Shutdown() {
    if (started_) Stop();
    SetNotificationTarget(nullptr);
    return true;
}

// The stop event is made here, before the thread runs (the GOG Windows thread makes it on its first pass).
bool cGZPersistDirectoryWatcher::Start() {
    std::lock_guard<std::recursive_mutex> guard(lock_);
    if (started_ || changeFlags_ == 0 || directory_.Strlen() == 0) return false;
    if (thread_.joinable()) thread_.join();
    if (!wait_.HasStopEvent() && !wait_.CreateStopEvent()) return false;
    stopping_ = false;
    started_ = true;
    try {
        thread_ = std::thread(&cGZPersistDirectoryWatcher::ThreadProc, this);
    } catch (const std::system_error&) {
        started_ = false;
        return false;
    }
    return true;
}

bool cGZPersistDirectoryWatcher::Stop() {
    {
        std::lock_guard<std::recursive_mutex> guard(lock_);
        if (!started_) return false;
        stopping_ = true;
    }
    wait_.SignalStop();
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(3000);
    while (started_ && std::chrono::steady_clock::now() < deadline) std::this_thread::sleep_for(std::chrono::milliseconds(100));
    if (!started_ && thread_.joinable() && thread_.get_id() != std::this_thread::get_id()) thread_.join();
    return true;
}

void cGZPersistDirectoryWatcher::SetNotificationTarget(cIGZMessageTarget2* target) {
    std::lock_guard<std::recursive_mutex> guard(lock_);
    if (target == target_) return;
    if (target) target->AddRef();
    if (target_) target_->Release();
    target_ = target;
}

void cGZPersistDirectoryWatcher::SetWatch(const cIGZString& directory, std::uint32_t changeFlags, std::uint32_t optionFlags) {
    std::lock_guard<std::recursive_mutex> guard(lock_);
    if (started_) return;
    directory_.Copy(directory);
    changeFlags_ = changeFlags;
    optionFlags_ = optionFlags;
}

// The GOG Windows slot copies the directory and answers false (its return value's low byte is cleared).
bool cGZPersistDirectoryWatcher::GetWatchedDirectory(cIGZString& out) const {
    std::lock_guard<std::recursive_mutex> guard(lock_);
    out.Copy(directory_);
    return false;
}

bool cGZPersistDirectoryWatcher::Notify() {
    std::lock_guard<std::recursive_mutex> guard(lock_);
    cRZSysServPtr<cIGZMessageServer2, kGZSID_cGZMessageServer2, kGZIID_cIGZMessageServer2> server;
    if (!server.get()) return false;
    auto* message = new cRZMessage2Standard();
    message->AddRef();
    message->SetType(kGZMessageDirectoryChanged);
    message->SetData1(userData_);
    message->SetString(new cRZString(directory_));
    if (target_) server->GeneralMessagePostToTarget(message, target_);
    else server->MessagePost(message, false);
    message->Release();
    return false;
}

void cGZPersistDirectoryWatcher::ThreadProc(cGZPersistDirectoryWatcher* self) {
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
