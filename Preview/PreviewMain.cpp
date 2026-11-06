/*
 * PreviewMain.cpp - An app's own event loop, run in the preview
 *
 * previewRunningMain() starts the app's main on a cooperative thread (the
 * Toolbox stand-in's, which take turns holding the Mac). Its loop's
 * ClassicWindow::processEvent() gives the Mac back to the engine, which
 * draws the app's first window and, over it, any others it opens.
 */

#include "PreviewApp.h"

#include "ClassicWindow.h"

#include <Threads.h>

namespace {

int (*gAppMain)() = nullptr;

pascal void* runAppMain(void*) {
  if (gAppMain) gAppMain();
  return nullptr;
}

struct MainLoopPreviewApp : PreviewApp {
  void tick() override {
    auto& open = ClassicWindow::previewWindows();
    rootView = open.empty() ? nullptr : open.front()->content();
    secondaryWindows.clear();
    for (size_t i = 1; i < open.size(); i++) {
      SecondaryWindow window;
      window.title = open[i]->previewTitle();
      window.width = open[i]->width();
      window.height = open[i]->height();
      window.x = 40 + int(i) * 16;
      window.y = 30 + int(i) * 16;
      window.rootView = open[i]->content();
      secondaryWindows.push_back(window);
    }
  }
};

}  // namespace

PreviewApp* previewRunningMain(int (*appMain)()) {
  gAppMain = appMain;
  ThreadID thread = kNoThreadID;
  NewThread(kCooperativeThread, runAppMain, nullptr, 0, kCreateIfNeeded, nullptr, &thread);
  return new MainLoopPreviewApp();
}
