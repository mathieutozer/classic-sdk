/*
 * DatePickerView - A calendar date picker, drawn by the SDK
 *
 * An SDK-drawn control (like RadioButton and ProgressBar): it looks the same
 * on every Mac and in the native preview, with no Control Manager or TextEdit
 * involved. Shows one month at a time; arrow buttons change the displayed
 * month, clicking a day selects that date and fires the callback.
 *
 *   auto picker = DatePicker(2026, 11, 28, [](int y, int m, int d) { ... });
 */

#pragma once

#include "View.h"

#include <string>
#include <functional>

namespace ClassicUI {

using DateCallback = std::function<void(int year, int month, int day)>;

class DatePickerView : public View {
public:
    // The initial selection. `onChange` fires with the new date when a day is picked.
    DatePickerView(int year, int month, int day, DateCallback onChange = nullptr);

    void draw(const Rect& parentBounds) override;
    bool handleClick(Point localPt) override;

    const char* viewTypeName() const override { return "DatePicker"; }

    // The selected date (the day the user picked, or the initial one).
    int year() const { return mSelectedYear; }
    int month() const { return mSelectedMonth; }
    int day() const { return mSelectedDay; }

    void setDate(int year, int month, int day);
    void setOnChange(DateCallback onChange) { mOnChange = std::move(onChange); }

private:
    // The displayed (not necessarily selected) month.
    int mDisplayYear;
    int mDisplayMonth;  // 1-12

    int mSelectedYear;
    int mSelectedMonth;
    int mSelectedDay;

    DateCallback mOnChange;

    static constexpr int kCellWidth = 26;
    static constexpr int kCellHeight = 20;
    static constexpr int kHeaderHeight = 24;
    static constexpr int kWeekdayHeight = 16;
    static constexpr int kPaddingX = 8;
    static constexpr int kPaddingY = 6;

    // Layout geometry, computed from the frame.
    Rect gridRect() const { return absoluteFrame(); }

    void changeMonth(int delta);
    bool hitArrow(Point localPt, bool& isPrev) const;
    int dayAt(Point localPt) const;  // -1 if not on a day cell
};

inline std::shared_ptr<DatePickerView> DatePicker(int year, int month, int day, DateCallback onChange = nullptr) {
    return std::make_shared<DatePickerView>(year, month, day, std::move(onChange));
}

} // namespace ClassicUI
