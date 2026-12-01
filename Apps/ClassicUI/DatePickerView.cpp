/*
 * DatePickerView - A calendar date picker, drawn by the SDK
 *
 * Like RadioButton and ProgressBar this is an SDK-drawn control: it looks
 * the same on every Mac and in the native preview, with no Control Manager
 * or TextEdit involved. One month at a time; arrow buttons change the
 * displayed month, clicking a day selects that date and fires the callback.
 */

#include "DatePickerView.h"
#include "GAColorRamp.h"

#include <Quickdraw.h>
#include <Fonts.h>

#include <cstring>

namespace ClassicUI {

namespace {

const char* const kMonthNames[] = {
    "January", "February", "March", "April", "May", "June",
    "July", "August", "September", "October", "November", "December"
};
const char* const kWeekdayLetters[] = {"S", "M", "T", "W", "T", "F", "S"};

bool isLeapYear(int year) {
    return (year % 4 == 0 && year % 100 != 0) || (year % 400 == 0);
}

int daysInMonth(int year, int month) {
    static const int kDays[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (month == 2 && isLeapYear(year)) return 29;
    return kDays[month - 1];
}

// Days since 1970-01-01 (Howard Hinnant's algorithm). Correct for the range
// a calendar shows: roughly 1900-2100.
int daysFromCivil(int year, int month, int day) {
    year -= month <= 2;
    const int era = (year >= 0 ? year : year - 399) / 400;
    const unsigned yoe = static_cast<unsigned>(year - era * 400);           // [0, 399]
    const unsigned doy = (153 * (month + (month > 2 ? -3 : 9)) + 2) / 5 + day - 1;
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;             // [0, 146096]
    return era * 146097 + static_cast<int>(doe) - 719468;
}

// Weekday of a date: 0 = Sunday .. 6 = Saturday. Jan 1 1970 was a Thursday (4).
int weekdayOf(int year, int month, int day) {
    return ((daysFromCivil(year, month, day) + 4) % 7 + 7) % 7;
}

// Measure text width with the current font state (restores it afterwards).
int measureWidth(const std::string& text, short size, bool bold = false) {
    short savedFont = qd.thePort->txFont;
    short savedSize = qd.thePort->txSize;
    short savedFace = qd.thePort->txFace;
    TextFont(size >= 12 ? 0 : 1);
    TextSize(size);
    TextFace(bold ? 1 : 0);
    Str255 pstr;
    size_t len = text.length();
    if (len > 255) len = 255;
    pstr[0] = static_cast<unsigned char>(len);
    std::memcpy(&pstr[1], text.c_str(), len);
    int width = StringWidth(pstr);
    TextFont(savedFont);
    TextSize(savedSize);
    TextFace(savedFace);
    return width;
}

void drawCenteredText(const std::string& text, short left, short top, short cellWidth, short size, bool bold = false) {
    int w = measureWidth(text, size, bold);
    TextFont(size >= 12 ? 0 : 1);
    TextSize(size);
    TextFace(bold ? 1 : 0);
    MoveTo(left + (cellWidth - w) / 2, top + size);
    DrawText(text.c_str(), 0, static_cast<short>(text.length()));
}

void drawArrowButton(const Rect& bounds, bool prev, bool pressed) {
    // A small beveled button with a text arrow inside it.
    GA::SetForeColor(GA::kWhite);
    EraseRect(&bounds);
    PenNormal();
    ForeColor(blackColor);
    FrameRect(&bounds);
    if (pressed) {
        // Inset look: darker fill.
        GA::SetForeColor(GA::kGray3);
        EraseRect(&bounds);
        ForeColor(blackColor);
        FrameRect(&bounds);
    }
    const char* arrow = prev ? "<" : ">";
    int w = measureWidth(arrow, 12, true);
    TextFont(0);
    TextSize(12);
    TextFace(1);
    MoveTo(bounds.left + (bounds.right - bounds.left - w) / 2, bounds.top + 16);
    DrawText(arrow, 0, 1);
}

} // namespace

DatePickerView::DatePickerView(int year, int month, int day, DateCallback onChange)
    : mDisplayYear(year)
    , mDisplayMonth(month)
    , mSelectedYear(year)
    , mSelectedMonth(month)
    , mSelectedDay(day)
    , mOnChange(std::move(onChange))
{
    int width = kPaddingX * 2 + 7 * kCellWidth;
    int height = kPaddingY * 2 + kHeaderHeight + kWeekdayHeight + 6 * kCellHeight;
    YGNodeStyleSetWidth(mYogaNode, width);
    YGNodeStyleSetHeight(mYogaNode, height);
}

void DatePickerView::changeMonth(int delta) {
    int m = mDisplayMonth + delta;
    int y = mDisplayYear;
    while (m < 1) { m += 12; --y; }
    while (m > 12) { m -= 12; ++y; }
    mDisplayMonth = m;
    mDisplayYear = y;
    setNeedsRedraw();
}

void DatePickerView::setDate(int year, int month, int day) {
    if (month < 1 || month > 12) return;
    int maxDay = daysInMonth(year, month);
    if (day < 1) day = 1;
    if (day > maxDay) day = maxDay;
    mSelectedYear = year;
    mSelectedMonth = month;
    mSelectedDay = day;
    mDisplayYear = year;
    mDisplayMonth = month;
    setNeedsRedraw();
}

bool DatePickerView::hitArrow(Point localPt, bool& isPrev) const {
    Rect bounds = absoluteFrame();
    short headerTop = bounds.top + kPaddingY;
    short arrowSize = 20;
    // Left (prev) and right (next) buttons in the header row.
    if (localPt.h >= bounds.left + kPaddingX && localPt.h < bounds.left + kPaddingX + arrowSize &&
        localPt.v >= headerTop && localPt.v < headerTop + arrowSize) {
        isPrev = true;
        return true;
    }
    if (localPt.h >= bounds.right - kPaddingX - arrowSize && localPt.h < bounds.right - kPaddingX &&
        localPt.v >= headerTop && localPt.v < headerTop + arrowSize) {
        isPrev = false;
        return true;
    }
    return false;
}

int DatePickerView::dayAt(Point localPt) const {
    Rect bounds = absoluteFrame();
    short gridTop = bounds.top + kPaddingY + kHeaderHeight + kWeekdayHeight;
    if (localPt.v < gridTop || localPt.v >= gridTop + 6 * kCellHeight) return -1;
    int col = (localPt.h - bounds.left - kPaddingX) / kCellWidth;
    int row = (localPt.v - gridTop) / kCellHeight;
    if (col < 0 || col > 6 || row < 0 || row > 5) return -1;

    // Which date is this cell? Leading days come from the previous month.
    int firstWeekday = weekdayOf(mDisplayYear, mDisplayMonth, 1);
    int index = row * 7 + col - firstWeekday;  // 0-based day number in display month (may be negative)
    if (index < 0) {
        // Previous month's days.
        int prevMonth = mDisplayMonth == 1 ? 12 : mDisplayMonth - 1;
        int prevYear = mDisplayMonth == 1 ? mDisplayYear - 1 : mDisplayYear;
        return index + daysInMonth(prevYear, prevMonth) + 1;  // day number in prev month (dimmed)
    }
    if (index >= daysInMonth(mDisplayYear, mDisplayMonth)) {
        // Next month's days.
        return index - daysInMonth(mDisplayYear, mDisplayMonth) + 1;  // day number in next month (dimmed)
    }
    return index + 1;  // day number in display month
}

void DatePickerView::draw(const Rect& parentBounds) {
    Rect bounds = absoluteFrame();

    PenNormal();

    if (layoutChanged()) {
        Rect prevFrame = previousFrame();
        if (prevFrame.right > prevFrame.left && prevFrame.bottom > prevFrame.top) {
            EraseRect(&prevFrame);
        }
        clearLayoutChanged();
    }

    // Background and frame.
    GA::SetForeColor(GA::kWhite);
    EraseRect(&bounds);
    ForeColor(blackColor);
    FrameRect(&bounds);

    short headerTop = bounds.top + kPaddingY;
    short gridTop = headerTop + kHeaderHeight + kWeekdayHeight;

    // Header: arrows and month label.
    Rect prevBtn{headerTop, static_cast<short>(bounds.left + kPaddingX),
                 static_cast<short>(headerTop + 20), static_cast<short>(bounds.left + kPaddingX + 20)};
    Rect nextBtn{headerTop, static_cast<short>(bounds.right - kPaddingX - 20),
                 static_cast<short>(headerTop + 20), static_cast<short>(bounds.right - kPaddingX)};
    drawArrowButton(prevBtn, true, false);
    drawArrowButton(nextBtn, false, false);

    std::string label = std::string(kMonthNames[mDisplayMonth - 1]) + " " + std::to_string(mDisplayYear);
    int lw = measureWidth(label, 12, true);
    TextFont(0);
    TextSize(12);
    TextFace(1);
    ForeColor(blackColor);
    MoveTo(bounds.left + (bounds.right - bounds.left - lw) / 2, headerTop + 16);
    DrawText(label.c_str(), 0, static_cast<short>(label.length()));

    // Weekday letters.
    GA::SetForeColor(GA::kGray6);
    for (int col = 0; col < 7; ++col) {
        short cellLeft = bounds.left + kPaddingX + col * kCellWidth;
        drawCenteredText(std::string(1, kWeekdayLetters[col][0]), cellLeft, headerTop + kHeaderHeight + 2, kCellWidth, 9);
    }

    // Day cells.
    int firstWeekday = weekdayOf(mDisplayYear, mDisplayMonth, 1);
    int daysInCurrent = daysInMonth(mDisplayYear, mDisplayMonth);
    for (int row = 0; row < 6; ++row) {
        for (int col = 0; col < 7; ++col) {
            short cellLeft = bounds.left + kPaddingX + col * kCellWidth;
            short cellTop = gridTop + row * kCellHeight;
            int index = row * 7 + col - firstWeekday;

            bool dimmed = false;
            int dayNum;
            if (index < 0) {
                // Previous month's days.
                int prevMonth = mDisplayMonth == 1 ? 12 : mDisplayMonth - 1;
                int prevYear = mDisplayMonth == 1 ? mDisplayYear - 1 : mDisplayYear;
                dayNum = index + daysInMonth(prevYear, prevMonth) + 1;
                dimmed = true;
            } else if (index >= daysInCurrent) {
                // Next month's days.
                dayNum = index - daysInCurrent + 1;
                dimmed = true;
            } else {
                dayNum = index + 1;
            }

            // Which date does this cell show? Compare against the selection.
            int cellYear, cellMonth;
            if (dimmed && index < 0) {
                cellMonth = mDisplayMonth == 1 ? 12 : mDisplayMonth - 1;
                cellYear = mDisplayMonth == 1 ? mDisplayYear - 1 : mDisplayYear;
            } else if (dimmed) {
                cellMonth = mDisplayMonth == 12 ? 1 : mDisplayMonth + 1;
                cellYear = mDisplayMonth == 12 ? mDisplayYear + 1 : mDisplayYear;
            } else {
                cellYear = mDisplayYear;
                cellMonth = mDisplayMonth;
            }
            bool isSelected = (cellYear == mSelectedYear && cellMonth == mSelectedMonth && dayNum == mSelectedDay);

            Rect cellRect{cellTop, cellLeft, static_cast<short>(cellTop + kCellHeight), static_cast<short>(cellLeft + kCellWidth)};
            if (isSelected) {
                // Selected: black fill, white text. PaintRect uses the foreground.
                GA::SetForeColor(GA::kBlack);
                PaintRect(&cellRect);
                ForeColor(whiteColor);
            } else {
                GA::SetForeColor(GA::kWhite);
                EraseRect(&cellRect);
                if (dimmed) {
                    GA::SetForeColor(GA::kGray6);
                } else {
                    ForeColor(blackColor);
                }
            }

            std::string text = std::to_string(dayNum);
            drawCenteredText(text, cellLeft, cellTop + 4, kCellWidth, 10, isSelected);
        }
    }

    // Today marker: a thin box around today's cell (if visible and not selected).
    int todayYear = 0, todayMonth = 0, todayDay = 0;
    {
        DateTimeRec now;
        GetTime(&now);
        todayYear = now.year;  // DateTimeRec holds the full year (1904-2040)
        todayMonth = now.month;
        todayDay = now.day;
    }
    if (todayYear == mDisplayYear && todayMonth == mDisplayMonth) {
        int firstWeekday2 = weekdayOf(mDisplayYear, mDisplayMonth, 1);
        int index = todayDay - 1 + firstWeekday2;
        if (index >= 0 && index < 42) {
            int row = index / 7, col = index % 7;
            short cellLeft = bounds.left + kPaddingX + col * kCellWidth;
            short cellTop = gridTop + row * kCellHeight;
            bool isSelectedToday = (mDisplayYear == mSelectedYear && mDisplayMonth == mSelectedMonth && mSelectedDay == todayDay);
            if (!isSelectedToday) {
                ForeColor(blackColor);
                Rect box{static_cast<short>(cellTop + 1), static_cast<short>(cellLeft + 2),
                         static_cast<short>(cellTop + kCellHeight - 1), static_cast<short>(cellLeft + kCellWidth - 2)};
                FrameRect(&box);
            }
        }
    }

    ForeColor(blackColor);
    clearNeedsRedraw();
}

bool DatePickerView::handleClick(Point localPt) {
    Rect bounds = absoluteFrame();
    if (!PtInRect(localPt, &bounds)) return false;

    bool isPrev = false;
    if (hitArrow(localPt, isPrev)) {
        changeMonth(isPrev ? -1 : 1);
        return true;
    }

    int dayNum = dayAt(localPt);
    if (dayNum < 0) return false;

    // Which month does this cell belong to?
    int firstWeekday = weekdayOf(mDisplayYear, mDisplayMonth, 1);
    short gridTop = bounds.top + kPaddingY + kHeaderHeight + kWeekdayHeight;
    int row = (localPt.v - gridTop) / kCellHeight;
    int col = (localPt.h - bounds.left - kPaddingX) / kCellWidth;
    int index = row * 7 + col - firstWeekday;

    int year, month;
    if (index < 0) {
        // Previous month's day.
        month = mDisplayMonth == 1 ? 12 : mDisplayMonth - 1;
        year = mDisplayMonth == 1 ? mDisplayYear - 1 : mDisplayYear;
    } else if (index >= daysInMonth(mDisplayYear, mDisplayMonth)) {
        // Next month's day.
        month = mDisplayMonth == 12 ? 1 : mDisplayMonth + 1;
        year = mDisplayMonth == 12 ? mDisplayYear + 1 : mDisplayYear;
    } else {
        year = mDisplayYear;
        month = mDisplayMonth;
    }

    setDate(year, month, dayNum);
    if (mOnChange) mOnChange(year, month, dayNum);
    return true;
}

} // namespace ClassicUI
