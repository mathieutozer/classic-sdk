/*
 * ResourceView - Load ClassicUI view trees from CUIv resources
 *
 * Parses the CUIv binary resource format produced by Constructor's
 * classicui2rez tool and builds a ClassicUI view hierarchy with
 * Yoga layout applied.
 *
 * Usage:
 *
 *   // Load a view tree from a CUIv resource
 *   auto content = ClassicUI::LoadViewFromResource(128);
 *   if (content) {
 *       ClassicWindow window("My App", 400, 300, content);
 *       window.run();
 *   }
 *
 * Binary format per node (all big-endian):
 *   [2B type tag]
 *   [2B props length][N bytes props]
 *   [2B layout length][M bytes layout TLV]
 *   [2B child count]
 *   [children recursively...]
 */

#pragma once

#include "View.h"

#include <Resources.h>

namespace ClassicUI {

/// Load a view tree from a 'CUIv' resource.
/// Returns nullptr if the resource is not found or cannot be parsed.
ViewPtr LoadViewFromResource(short resID);

/// Load a view tree from raw CUIv binary data.
/// The data pointer must remain valid for the duration of the call.
ViewPtr LoadViewFromData(const unsigned char* data, long length);

/// Window metadata loaded from a 'CUIw' resource.
struct WindowInfo {
    std::string title;
    int width = 400;
    int height = 300;
    short contentViewResID = 128;
    // documentProc, or movableDBoxProc for a window Code Beige calls a dialog.
    // Pass it to ClassicWindow.
    short procID = 0;
};

/// Load window metadata from a 'CUIw' resource.
/// Returns default values if the resource is not found.
WindowInfo LoadWindowInfoFromResource(short resID);

/// Find the first view under `root`, depth first, whose action ID is
/// `actionId`: the tag a view is given in Code Beige so code can reach it.
/// Returns nullptr if there is none.
View* FindView(const ViewPtr& root, const std::string& actionId);

/// FindView, checked against the view's type name (see viewTypeName()).
template<typename T>
T* FindView(const ViewPtr& root, const std::string& actionId, const char* typeName) {
    return viewAs<T>(FindView(root, actionId), typeName);
}

} // namespace ClassicUI
