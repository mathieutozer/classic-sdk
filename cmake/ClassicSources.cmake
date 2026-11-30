# The same UI source list is compiled for both the Classic target and native preview.
set(CLASSIC_UI_NAMES
  ClassicUI RunLoop View Text TextField TextEditor Button Checkbox Divider Rectangle
  Image ListView MenuBar PopupMenu ClassicWindow NavigationSplitView SplitView
  OutlineView ColumnListView ScrollView ResourceView GAColorRamp GADrawUtils
  DisclosureTriangle GroupBox ProgressBar RadioButton ChasingArrows BlockEditor PlatinumScrollBar Icon Canvas DatePickerView TabBar)
set(CLASSIC_UI_SOURCES)
foreach(name IN LISTS CLASSIC_UI_NAMES)
  list(APPEND CLASSIC_UI_SOURCES "${CLASSIC_SDK_ROOT}/Apps/ClassicUI/${name}.cpp")
endforeach()
file(GLOB_RECURSE CLASSIC_YOGA_SOURCES CONFIGURE_DEPENDS "${CLASSIC_SDK_ROOT}/Apps/yoga/yoga/*.cpp")
