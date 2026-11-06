/*
 * RadioButton - Custom-drawn Platinum radio button
 *
 * Drawn by the SDK like Checkbox, not by the Control Manager, so it looks
 * the same on every Mac and in the native preview.
 */

#pragma once

#include "View.h"

#include <string>
#include <functional>

namespace ClassicUI {

using RadioCallback = std::function<void(bool)>;

class RadioButtonView : public View {
public:
  RadioButtonView(const std::string& label, bool initialValue,
                  RadioCallback onChange);

  void draw(const Rect& parentBounds) override;
  bool handleClick(Point localPt) override;

  const char* viewTypeName() const override { return "RadioButton"; }

  bool isSelected() const { return mSelected; }
  void setSelected(bool selected);

  void setOnChange(RadioCallback onChange) { mOnChange = std::move(onChange); }

private:
  void deselectSiblings();

  std::string mLabel;
  bool mSelected;
  RadioCallback mOnChange;

  static constexpr int kRadioHeight = 18;
  static constexpr int kCircleSize = 12;
  static constexpr int kCircleTextGap = 4;
};

// Factory functions
inline ViewPtr RadioButton(const std::string& label, bool selected,
                           RadioCallback onChange) {
  return std::make_shared<RadioButtonView>(label, selected,
                                           std::move(onChange));
}

inline ViewPtr RadioButton(const std::string& label, RadioCallback onChange) {
  return std::make_shared<RadioButtonView>(label, false, std::move(onChange));
}

} // namespace ClassicUI
