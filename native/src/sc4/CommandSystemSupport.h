// The scripted command layer: the three objects cSC4App::PostFrameWorkInit makes (GOG Windows 0x00453240) that register
// named commands with the command server and answer them. A command reaches its object as a message: the command
// server's dispatcher (cGZMessage2CommandDispatcher) sends a message whose type is the command id, with the input
// parameter set in data 1 and the output set in data 2; the object listens for its command ids on message server 2.
//  * cGZMiscCommandSystemSupport (ctor 0x005c82e0, table 0x00aa1ce4, 0x48 bytes): 35 commands (dates, timers, the frame
//    counter, directories, scripts, cheats, snapshots, registry, messages, memory).
//  * cGZToolCommandSystemSupport (ctor 0x005c5090, 0x18 bytes): the city tools (lots, networks, zones, demolish, view).
//  * cGZWinCommandSystemSupport (ctor 0x005c4db0, 0x48 bytes): the window commands (click, type, find windows).
// The shared base (table 0x00aa1648): QueryInterface 0x005c3e30 answers only cIGZMessageTarget2, AddRef 0x005f47f0,
// Release 0x005c3e50 (the last reference runs FinalRelease 0x005c3e70 = the deleting destructor), then DoMessage, the
// destructor, Init and Shutdown.
// Layout of the misc object: +4 refcount, +8 initialized, +0xc the cRZAutoMsg2Notification list, +0x18 the command
// server, +0x1c message server 2, +0x20 the WaitForMessage2 waiters (map<type, two string sets>), +0x30 a cRZRandom.
#pragma once
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "gz/cIGZMessage2.h"
#include "rz/cRZRandom.h"
#include "rz/cRZString.h"
#include "rz/cRZTimer.h"
#include "sc4/ZoneDeveloper.h"

class cIGZCommandServer;
class cIGZCommandParameterSet;
class cIGZString;
class cIGZWin;
class cIGZWinMgr;

namespace sc4 {

// What the commands need from outside the game's own classes: the operating system and the window's pixels.
struct ProcessMemInfo {
    std::uint32_t pageFaults = 0;      // +0x00 the page faults so far
    std::uint32_t peakRamKb = 0;       // +0x04 the peak working set, KB
    std::uint32_t ramKb = 0;           // +0x08 the working set, KB
    std::uint32_t commitKb = 0;        // +0x0c the committed private memory (the Windows pagefile usage), KB
    std::uint32_t peakCommitKb = 0;    // +0x10 its peak, KB
};

class ICommandSystemSupportHost {
public:
    virtual ~ICommandSystemSupportHost() = default;
    // SC4GetPopupModalDialogsSafe 0x005f9000 begins with GetAsyncKeyState of the left, middle and right mouse buttons.
    virtual bool AnyMouseButtonDown() = 0;
    // GetProcessMemInfo 0x005d4a20 (GetProcessMemoryInfo); false when the system answers nothing (all zero).
    virtual bool GetProcessMemInfo(ProcessMemInfo& out) = 0;
    // 0x005f89f0: the user's desktop folder, with a trailing separator.
    virtual void GetDesktopDirectory(cIGZString& out) = 0;
    // 0x005fab10 / 0x005fa560: a value under a "HKEY_...\key\value" path; false when there is none to read or write.
    virtual bool ReadRegistry(const cIGZString& path, cIGZString& value) = 0;
    virtual bool WriteRegistry(const cIGZString& path, const cIGZString& value) = 0;
    // SC4ViewExternalWebBrowser 0x005fa810: the page in the system's browser; `minimizeApp` minimizes the game first.
    virtual bool ViewExternalWebBrowser(const cIGZString& url, bool minimizeApp) = 0;
    // 0x005f9560: the window's pixels (x, y, width, height) through the driver's color-buffer extension, written to
    // `path` by the image factory (quality 100); false when nothing was written.
    virtual bool TakeSnapshot(const cIGZString& path, std::uint32_t x, std::uint32_t y, std::uint32_t width,
                              std::uint32_t height) = 0;
    // 0x005fa520: the crash reporter installed before the test exception (the port's crash log is always installed).
    virtual void InstallCrashReporter() {}
    // spWinSC4App (the application window): its frame rate (+0x118) and paint count (+0x150); false without one
    virtual bool AppWindowFrames(float& rate, std::uint32_t& count) = 0;
    // RZ::WM() slot 0xa8 IsModal
    virtual bool WindowManagerIsModal() = 0;
    // spCity slot 0x1b0 UIGetLockCount; false without a city
    virtual bool CityUILockCount(std::uint32_t& count) = 0;
    // spCCM slot 0x58 DoDefaultCheatCodeProcessing; false without the cheat manager
    virtual bool DoDefaultCheatCodeProcessing(const cIGZString& text, std::uint32_t& id) = 0;
    // SC4GameDelay (0x005f9140): `delay` milliseconds (timed) or paints
    virtual void GameDelay(int delay, bool timed) = 0;
};
void SetCommandSystemSupportHost(ICommandSystemSupportHost* host);
ICommandSystemSupportHost* CommandSystemSupportHost();

class cGZCommandSystemSupport : public cIGZMessageTarget2 {
public:
    bool QueryInterface(std::uint32_t iid, void** out) override;   // @ 0x005c3e30
    std::uint32_t AddRef() override { return ++refCount_; }        // @ 0x005f47f0
    std::uint32_t Release() override;                              // @ 0x005c3e50
    virtual ~cGZCommandSystemSupport();
    virtual bool Init() = 0;                                       // table slot 6 (+0x18)
    virtual bool Shutdown() = 0;                                   // table slot 7 (+0x1c)

protected:
    // cRZAutoMsg2Notification (+0xc): the message types the constructor lists (0x0091360f), added to and removed from
    // message server 2 all at once (AddAllNotifications 0x00913556, RemoveAllNotifications 0x0091359f).
    void AddNotificationType(std::uint32_t type) { notifications_.push_back(type); }
    void AddAllNotifications();
    void RemoveAllNotifications();

    std::uint32_t refCount_ = 0;   // +4
    bool initialized_ = false;     // +8
    std::vector<std::uint32_t> notifications_;
};

class cGZMiscCommandSystemSupport final : public cGZCommandSystemSupport {
public:
    cGZMiscCommandSystemSupport();             // @ 0x005c82e0
    ~cGZMiscCommandSystemSupport() override;   // @ 0x005c7ec0 (deleting 0x005c84f0)
    bool DoMessage(cIGZMessage2* message) override;   // @ 0x005c8b30
    bool Init() override;                      // @ 0x005c48e0
    bool Shutdown() override;                  // @ 0x005c7f40

private:
    // A WaitForMessage2 entry (0x005c61d0): the script names waiting for the message type and those it has reached.
    struct Waiter {
        std::set<std::string> waiting;   // +0
        std::set<std::string> arrived;   // +0xc
    };
    void WaitForMessage(std::uint32_t command, cIGZCommandParameterSet* input, cIGZCommandParameterSet* output);
    void MessageArrived(std::uint32_t type);

    cIGZCommandServer* commandServer_ = nullptr;   // +0x18
    cIGZMessageServer2* messageServer_ = nullptr;  // +0x1c
    std::map<std::uint32_t, Waiter> waiters_;      // +0x20
    cRZRandom random_{0};                          // +0x30
};

// What the tool commands reach in the open city, each step done by the real class it names.
class IToolCommandSupportHost {
public:
    virtual ~IToolCommandSupportHost() = default;
    virtual bool CityOpen() = 0;                                                     // SL::spCity
    // SL::spLotConfigurationManager slot 0x20 GetLotConfiguration(id) answers one
    virtual bool LotConfigurationExists(std::uint32_t lotConfigurationId) = 0;
    // new cSC4ViewInputControlPlaceLot(0, id, 0, false), Init, PlaceLot(position, facing, playEffects), Shutdown: what
    // PlaceLot answered (false when Init failed)
    virtual bool PlaceLot(std::uint32_t lotConfigurationId, const float position[3], int facing, bool playEffects) = 0;
    virtual bool HasDemolition() = 0;                                                // SL::spDemolition
    // spDemolition slot 0x18 DemolishRegion(true, region, privilege, flags, false, null, &cost, null, null, 0, 0)
    virtual bool DemolishRegion(const SC4CellRegion<int>& region, int privilege, std::uint32_t flags, std::int64_t& cost) = 0;
    virtual bool HasZoneManager() = 0;                                               // SL::spZoneManager
    // spZoneManager slot 0x2c PlaceZone(region, type, true, false, checkTerrain, true, false, &cost, &reason, null)
    virtual bool PlaceZone(SC4CellRegion<int>& region, int zoneType, bool checkTerrain, std::int64_t& cost) = 0;
    // SL::NetworkManager() slot 0x14 the tool of `networkType`, its Init, then PlaceNetworkOccupants(x0, z0, x1, z1, 0,
    // null, true, -1) and Shutdown; false without a tool or when Init failed
    virtual bool PlaceNetworkOccupants(std::uint32_t networkType, int x0, int z0, int x1, int z1) = 0;
    // the same tool's GetUITool (slot 0x18); when there is one, `drag` runs with the UI tool live, then the UI tool's
    // slot 0xc; Shutdown after
    virtual void WithNetworkUITool(std::uint32_t networkType, void (*drag)(void* context), void* context) = 0;
    // SL::spRenderer slot 0x40 the camera control: its view target (+0x44) / SetViewTargetPosition
    virtual bool GetViewTarget(float out[3]) = 0;
    virtual bool SetViewTarget(const float position[3]) = 0;
    virtual bool HasTerrain() = 0;                                                   // SL::spTerrain
    virtual float TerrainAltitude(float x, float z) = 0;                             // spTerrain slot 0x34
    virtual bool HasViewUtilities() = 0;                                             // SL::spViewUtilities
    virtual void ProjectPointToViewport(float point[3]) = 0;                         // ProjectPointToViewportCoordinates2D
};
void SetToolCommandSupportHost(IToolCommandSupportHost* host);
IToolCommandSupportHost* ToolCommandSupportHost();

class cGZToolCommandSystemSupport final : public cGZCommandSystemSupport {
public:
    cGZToolCommandSystemSupport();                    // @ 0x005c5090
    ~cGZToolCommandSystemSupport() override = default;
    bool DoMessage(cIGZMessage2* message) override;   // @ 0x005c5380
    bool Init() override;                             // @ 0x005c45a0
    bool Shutdown() override;                         // @ 0x005c4680
    // 0x005c4740: drags the mouse from cell (x0, z0) to cell (x1, z1) of the city view through the window commands
    // (GZWinEnableUserInput, GZWinMoveCursorToPosition, GZWinGenerateInputEvent).
    void ImplementGUIDragOperation(int x0, int z0, int x1, int z1);
};

// What the window commands need beyond the window manager (RZ::WM()): the game window's cursor and input, and the UI
// script loader.
class IWinCommandSupportHost {
public:
    virtual ~IWinCommandSupportHost() = default;
    // the input service (0xa3460deb) slots 0x40 / 0x44: the cursor in the game window's coordinates
    virtual void GetCursorPosition(int& x, int& y) = 0;
    // 0x005c4480 with real input: the system cursor to (x, y) of the game window (ClientToScreen + SetCursorPos)
    virtual void SetCursorPosition(int x, int y) = 0;
    // the input service slot 0x78 (mask 1 keyboard, 2 mouse; true while a script drives the input), the graphic
    // system slot 0x54 and ShowCursor(!driven): the game draws its own cursor while the system one is hidden
    virtual void SetScriptedInput(std::uint32_t mask, bool driven) = 0;
    // SC4CreateWindowFromScript (0x005f9390): the UI script (type 0, group 0x96a006b0, instance) under `parent`
    virtual cIGZWin* CreateWindowFromScript(std::uint32_t instance, cIGZWin* parent, std::uint32_t id) = 0;
    // the window manager's slot 0x3c (SendMessageToTarget) and slot 0xa4 (DoModalWin)
    virtual void SendMessageToWindow(cIGZWin* window, std::uint32_t type, std::int64_t p1, std::int64_t p2) = 0;
    virtual std::int64_t DoModalWin(cIGZWin* window) = 0;
    // SC4GameDelay (0x005f9140)
    virtual void GameDelay(int delay, bool timed) = 0;
};
void SetWinCommandSupportHost(IWinCommandSupportHost* host);
IWinCommandSupportHost* WinCommandSupportHost();

class cGZWinCommandSystemSupport final : public cGZCommandSystemSupport {
public:
    cGZWinCommandSystemSupport();               // @ 0x005c4db0
    ~cGZWinCommandSystemSupport() override;     // @ 0x005c4ea0 (deleting)
    bool DoMessage(cIGZMessage2* message) override;   // @ 0x005c7180
    bool Init() override;                       // @ 0x005c3fe0
    bool Shutdown() override;                   // @ 0x005c4240

private:
    cIGZWin* FindWindow(cIGZCommandParameterSet* in);                                   // 0x005c4ec0
    void MoveCursor(int x, int y, float speed, bool wait, cIGZCommandParameterSet* out);  // 0x005c4f20
    void SetCursor(int x, int y);                                                       // 0x005c4480
    void EnableUserInput(bool driven, bool keyboard, bool mouse);                      // 0x005c4390
    void GenerateInputEvent(int type, int action, int code, int second, std::uint32_t modifiers);   // 0x005c62b0

    cIGZWinMgr* windowManager_ = nullptr;   // +0x18
    cIGZWin* mainWindow_ = nullptr;         // +0x1c
    // +0x24: the input queue the synthetic key, button, character and wheel events go to. Nothing in the shipped game
    // sets it, so those events dereference null there; the port drops them instead.
    cRZTimer cursorTimer_{cRZTimer::kMilliseconds};   // +0x28
    int scriptedInput_ = 0;                 // +0x40: nesting of GZWinEnableUserInput true
};

// SC4CellRegion<long>::AddRect (0x005c5140): grows the region to the union with `rect`, keeps its cells, and sets the
// rectangle's cells to `value`.
void AddRectToCellRegion(SC4CellRegion<int>& region, const SC4Rect<int>& rect, bool value);

// The parameters of `set` from `first` on, in id order, as strings (0x005c8830).
void CommandParametersToStrings(cIGZCommandParameterSet* set, std::uint32_t first, std::vector<cRZString>& out);
// The strings as one argument line: separated by spaces, an argument that holds a space or a tab quoted unless it is
// quoted already (0x005c4c80).
void JoinCommandArguments(const std::vector<cRZString>& arguments, cIGZString& out);

// SC4GetPopupModalDialogsSafe (0x005f9000): no mouse button is down, the window manager runs no modal window, and a city
// is open whose UI is not locked.
bool SC4GetPopupModalDialogsSafe();
// The test exceptions of the CreateException command (0x005fa340): "access violation" / "av", "illegal instruction" /
// "ii", "division by zero" / "dz", "stack overflow" / "so", "stack trash" / "st"; any other text does nothing.
void SC4CreateTestException(const cIGZString& kind);

}  // namespace sc4
