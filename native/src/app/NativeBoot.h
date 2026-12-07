// Platform glue of the native Metal application (no recovered counterpart on macOS); derived from the early host.
#pragma once
#include <string>
#include <functional>
#include <vector>

class cGZFramework;
namespace gd { class cIGZGDriver; }
class cSC4App;
namespace sc4 { class cSCStringDetokenizer; }
namespace native {
// The game's (logical) resolution and the display's, before RunBoot (the application reads them as its metrics).
void SetGameResolution(int width, int height, int screenWidth, int screenHeight);
// Whether the game window covers the display (--fullscreen): the graphic system's IsFullScreenMode.
void SetFullScreenMode(bool fullScreen);
bool GraphicsIsFullScreenMode();
// Where the game keeps its documents: $SC4_DOCUMENTS, else $XDG_DATA_HOME/open-city-builder, else ~/.local/share/open-city-builder.
std::string DocumentsDirectory();
bool SavedPreferenceSoftwareDriver();   // the saved Graphic Options renderer row is Software
// The game's own command-line arguments (its switches: -GZLog:, -intro:, ...), before RunBoot: the framework's command line,
// which the original builds from the whole process command line. The Linux main's own --options are not among them.
void SetGameArguments(const std::vector<std::string>& arguments);
// Runs PreFrameWorkInit -> Init -> PostFrameWorkInit (-> shutdown unless keepAlive) of the recovered cSC4App against
// the real game data.
// `beforeInit` runs after the framework and the application object exist and before PreFrameWorkInit: the place to register the window
// manager as a system service and to set the start-up hooks (the application window is created inside Init).
bool RunBoot(bool verbose, bool keepAlive = false, gd::cIGZGDriver* driver = nullptr,
             const std::function<void(cGZFramework&, cSC4App&)>& beforeInit = {});
// The application object RunBoot built (null before it ran).
cSC4App* BootApplication();
bool ShutdownApplication();   // the framework's orderly shutdown after the game loop (GOG Windows 0x0087ab07)
// The string detokenizer service (null before the boot).
sc4::cSCStringDetokenizer* NativeDetokenizer();
// The framework RunBoot built (null before it ran); with keepAlive it stays up so GZCOM() and the services work.
cGZFramework* BootFramework();
}
