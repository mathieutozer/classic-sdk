/*
 * Beige Link - lets Code Beige use this Mac as a run destination.
 *
 * Leave it running (in the Startup Items folder, say). Code Beige connects on
 * port 6800, copies each new build into the Beige Builds folder beside
 * this app, quits the old one and launches the new one, and reads back its
 * debug log and the screen. See PROTOCOL.md.
 */

#include "ClassicUI.h"
#include "LinkHost.h"
#include "ResourceView.h"
#include "RunLoop.h"

#include <Dialogs.h>
#include <Fonts.h>
#include <Memory.h>
#include <Menus.h>
#include <TextEdit.h>
#include <Windows.h>

#include <string>
#include <vector>

using namespace ClassicUI;

enum { kMBarID = 128, kMenuActionsID = 128, kMainWindowCUIv = 128 };

namespace {

// The last few things that happened, newest last.
std::vector<std::string> gActivity;
bool gActivityChanged = false;

void note(const char* text) {
    gActivity.push_back(text);
    if (gActivity.size() > 40) gActivity.erase(gActivity.begin());
    gActivityChanged = true;
}

} // namespace

int main() {
    MaxApplZone();
    InitGraf(&qd.thePort);
    InitFonts();
    InitWindows();
    InitMenus();
    TEInit();
    InitDialogs(nullptr);
    InitCursor();

    bool quitRequested = false;
    auto menuBar = MenuBarFromResource(kMBarID, kMenuActionsID, {{"quit", [&]() { quitRequested = true; }}});

    ViewPtr content = LoadViewFromResource(kMainWindowCUIv);
    if (!content) content = Text("CUIv resource not found");
    auto* status = FindView<TextView>(content, "status", "Text");
    auto* address = FindView<TextView>(content, "address", "Text");
    auto* activity = FindView<TextEditorView>(content, "activity", "TextEditor");

    WindowInfo info = LoadWindowInfoFromResource(kMainWindowCUIv);
    ClassicWindow window(info.title.empty() ? "Beige Link" : info.title, info.width, info.height, content);

    LinkHost host(note);
    host.start();

    std::string shownStatus, shownAddress;
    while (!quitRequested && !host.shouldQuit()) {
        // Another app may keep the Mac from coming back for a while.
        LinkHost::yielding(true);
        bool running = window.processEvent();
        LinkHost::yielding(false);
        if (!running) break;
        host.idle();
        // Short sleeps while Code Beige is connected, so transfers keep moving.
        RunLoop::shared().setSleepTime(host.busy() ? 1 : 10);

        std::string nowStatus = host.status();
        if (status && nowStatus != shownStatus) {
            status->setTextContent(nowStatus);
            shownStatus = nowStatus;
        }
        std::string nowAddress = host.address();
        if (address && nowAddress != shownAddress) {
            address->setTextContent(nowAddress);
            shownAddress = nowAddress;
        }
        if (activity && gActivityChanged) {
            gActivityChanged = false;
            std::string text;
            for (const std::string& line : gActivity) {
                if (!text.empty()) text += '\r';
                text += line;
            }
            activity->setText(text);
        }
    }
    host.stop();
    setMenuBar(nullptr);
    return 0;
}
