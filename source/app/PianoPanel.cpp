#include "app/PianoPanel.h"

#include "app/PianoSettings.h"
#include "core/Score.h"
#include "layout/Glyphs.h"

#include <wx/dc.h>
#include <wx/dcbuffer.h>
#include <wx/font.h>
#include <wx/graphics.h>
#include <wx/settings.h>
#include <wx/string.h>

#include <algorithm>
#include <cmath>
#include <memory>

namespace
{
constexpr int kLowestKey = 21;          ///< MIDI number of the first of 88 keys, A0.
constexpr int kHighestKey = 108;        ///< MIDI number of the last of 88 keys, C8.
constexpr int kFirstKey = 36;           ///< MIDI number of the first key without scrolling, C2.
constexpr int kLastKey = 84;            ///< MIDI number of the last key without scrolling, C6.
constexpr int kLowestNote = 14;         ///< Pitch::step of C2, the lowest one written as it is.
constexpr int kHighestNote = 42;        ///< Pitch::step of C6, the highest one written as it is.
constexpr int kMiddleC = 28;            ///< Pitch::step of C4, the lowest one in treble clef.
constexpr int kBlackHeight = 60;        ///< Height of the black keys, in percent of the white.
constexpr int kNameMargin = 4;          ///< Space below the names, in pixels.
const wxColour kPressed(120, 175, 245); ///< Colour of the key being pressed.

/// @brief Tells black keys from white ones.
/// @param midi MIDI number of the key.
/// @return True for a black key.
bool isBlack(int midi)
{
    switch (midi % 12)
    {
    case 1: case 3: case 6: case 8: case 10: return true;
    default: return false;
    }
}

/// @brief Counts the white keys between the lowest of all keys and the given one.
/// @param midi MIDI number of the key.
/// @return Number of white keys, without the given one.
int whiteIndex(int midi)
{
    int index = 0;
    for (int key = kLowestKey; key < midi; ++key)
        index += isBlack(key) ? 0 : 1;
    return index;
}

/// @brief Counts the white keys that are visible at the same time.
/// @return Their number, the same with and without scrolling.
int visibleWhites()
{
    return whiteIndex(kLastKey) - whiteIndex(kFirstKey) + 1;
}
} // namespace

PianoPanel::PianoPanel(wxWindow* parent)
    : wxPanel(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize,
              wxTAB_TRAVERSAL | wxNO_BORDER | wxHSCROLL),
      m_firstWhite(whiteIndex(kFirstKey))
{
    SetBackgroundStyle(wxBG_STYLE_PAINT);
    SetMinSize(FromDIP(wxSize(400, 80)));
    SetScrollbar(wxHORIZONTAL, 0, 0, 0); // hidden unless there are all keys
    Bind(wxEVT_PAINT, &PianoPanel::onPaint, this);
    Bind(wxEVT_LEFT_DOWN, &PianoPanel::onLeftDown, this);
    Bind(wxEVT_LEFT_DCLICK, &PianoPanel::onLeftDown, this); // fast repeated notes
    Bind(wxEVT_LEFT_UP, [this](wxMouseEvent&) { release(); });
    Bind(wxEVT_LEAVE_WINDOW, [this](wxMouseEvent&) { release(); });
    for (const auto& type :
         {wxEVT_SCROLLWIN_TOP, wxEVT_SCROLLWIN_BOTTOM, wxEVT_SCROLLWIN_LINEUP,
          wxEVT_SCROLLWIN_LINEDOWN, wxEVT_SCROLLWIN_PAGEUP, wxEVT_SCROLLWIN_PAGEDOWN,
          wxEVT_SCROLLWIN_THUMBTRACK, wxEVT_SCROLLWIN_THUMBRELEASE})
        Bind(type, &PianoPanel::onScroll, this);
    Bind(wxEVT_MOUSEWHEEL, &PianoPanel::onWheel, this);
    Bind(wxEVT_SIZE, [this](wxSizeEvent& event) {
        Refresh();
        event.Skip();
    });
}

int PianoPanel::firstKey() const
{
    return m_settings.allKeys ? kLowestKey : kFirstKey;
}

int PianoPanel::lastKey() const
{
    return m_settings.allKeys ? kHighestKey : kLastKey;
}

void PianoPanel::scrollTo(int white)
{
    const int last = whiteIndex(lastKey()) + 1 - visibleWhites();
    white = std::clamp(white, whiteIndex(firstKey()), last);
    if (white == m_firstWhite)
        return;
    m_firstWhite = white;
    SetScrollPos(wxHORIZONTAL, white);
    Refresh();
}

void PianoPanel::onScroll(wxScrollWinEvent& event)
{
    if (event.GetOrientation() != wxHORIZONTAL)
    {
        event.Skip();
        return;
    }
    constexpr int octave = 7;
    const wxEventType type = event.GetEventType();
    if (type == wxEVT_SCROLLWIN_TOP)
        scrollTo(0);
    else if (type == wxEVT_SCROLLWIN_BOTTOM)
        scrollTo(whiteIndex(kHighestKey));
    else if (type == wxEVT_SCROLLWIN_LINEUP)
        scrollTo(m_firstWhite - 1);
    else if (type == wxEVT_SCROLLWIN_LINEDOWN)
        scrollTo(m_firstWhite + 1);
    else if (type == wxEVT_SCROLLWIN_PAGEUP)
        scrollTo(m_firstWhite - octave);
    else if (type == wxEVT_SCROLLWIN_PAGEDOWN)
        scrollTo(m_firstWhite + octave);
    else
        scrollTo(event.GetPosition());
}

void PianoPanel::onWheel(wxMouseEvent& event)
{
    if (!m_settings.allKeys || event.GetWheelDelta() == 0)
    {
        event.Skip();
        return;
    }
    // Turning the wheel up goes to the left, as in other windows with only this scrollbar.
    const bool sideways = event.GetWheelAxis() == wxMOUSE_WHEEL_HORIZONTAL;
    constexpr int keysPerNotch = 3;
    m_wheelRotation += (sideways ? 1 : -1) * keysPerNotch * event.GetWheelRotation();
    const int keys = m_wheelRotation / event.GetWheelDelta();
    m_wheelRotation -= keys * event.GetWheelDelta();
    scrollTo(m_firstWhite + keys);
}

wxRect PianoPanel::keyRect(int midi) const
{
    const wxSize size = GetClientSize();
    const int whiteKeys = visibleWhites();
    const int index = whiteIndex(midi) - m_firstWhite;
    const int left = index * size.x / whiteKeys;
    if (!isBlack(midi))
        return {left, 0, (index + 1) * size.x / whiteKeys - left, size.y};

    const int width = size.x * 6 / (whiteKeys * 10);
    return {left - width / 2, 0, width, size.y * kBlackHeight / 100};
}

int PianoPanel::keyAt(const wxPoint& point) const
{
    for (bool black : {true, false}) // black keys lie on top
        for (int key = firstKey(); key <= lastKey(); ++key)
            if (isBlack(key) == black && keyRect(key).Contains(point))
                return key;
    return -1;
}

void PianoPanel::setSettings(const PianoSettings& settings)
{
    const bool changesKeys = settings.allKeys != m_settings.allKeys;
    m_settings = settings;
    if (changesKeys)
    {
        // Both keyboards start with the same keys in view.
        m_firstWhite = whiteIndex(kFirstKey);
        if (m_settings.allKeys)
            SetScrollbar(wxHORIZONTAL, m_firstWhite, visibleWhites(), whiteIndex(kHighestKey) + 1);
        else
            SetScrollbar(wxHORIZONTAL, 0, 0, 0); // hides it
    }
    Refresh();
}

int PianoPanel::readableHeight() const
{
    const int keys = m_settings.notes ? FromDIP(180) : GetMinSize().y;
    // The height is negative where it is not known.
    const int bar = std::max(0, wxSystemSettings::GetMetric(wxSYS_HSCROLL_Y, this));
    return m_settings.allKeys ? keys + bar : keys;
}

void PianoPanel::setSpelling(KeySignature key, bool preferFlats)
{
    if (key == m_key && preferFlats == m_preferFlats)
        return;
    m_key = key;
    m_preferFlats = preferFlats;
    Refresh();
}

void PianoPanel::release()
{
    if (m_pressed < 0)
        return;
    m_pressed = -1;
    Refresh();
}

void PianoPanel::onLeftDown(wxMouseEvent& event)
{
    m_pressed = keyAt(event.GetPosition());
    Refresh();
    if (m_pressed >= 0 && onKey)
        onKey(m_pressed);
    event.Skip();
}

void PianoPanel::onPaint(wxPaintEvent&)
{
    wxAutoBufferedPaintDC dc(this);
    dc.SetBackground(*wxWHITE_BRUSH);
    dc.Clear();
    dc.SetPen(wxPen(wxColour(60, 60, 60)));

    for (bool black : {false, true})
        for (int key = firstKey(); key <= lastKey(); ++key)
        {
            if (isBlack(key) != black)
                continue;
            wxRect rect = keyRect(key);
            if (!black)
                ++rect.width; // neighbours share an edge
            dc.SetBrush(wxBrush(key == m_pressed ? kPressed
                                : black          ? wxColour(25, 25, 25)
                                                 : *wxWHITE));
            dc.DrawRectangle(rect);
        }

    // The Cs always have their names, for finding one's way.
    for (int key = firstKey(); key <= lastKey(); ++key)
        if (m_settings.names || key % 12 == 0)
            drawName(dc, key);

    if (!m_settings.notes)
        return;
    dc.SetFont(GetFont().Smaller());
    const int nameHeight = dc.GetCharHeight() + kNameMargin;
    const std::unique_ptr<wxGraphicsContext> gc(wxGraphicsContext::Create(dc));
    for (int key = firstKey(); key <= lastKey(); ++key)
        drawNote(*gc, key, isBlack(key) && !m_settings.names ? 0 : nameHeight);
}

wxColour PianoPanel::inkFor(int midi) const
{
    return isBlack(midi) && midi != m_pressed ? *wxWHITE : wxColour(40, 40, 40);
}

void PianoPanel::drawName(wxDC& dc, int midi) const
{
    const wxRect rect = keyRect(midi);
    const wxString name = wxString::FromUTF8(m_key.spell(midi, m_preferFlats).name());
    wxFont font = GetFont().Smaller();
    dc.SetFont(font);
    wxSize extent = dc.GetTextExtent(name);
    const int available = rect.width - 2;
    if (extent.x > available)
    {
        font.SetFractionalPointSize(font.GetFractionalPointSize() * available / extent.x);
        dc.SetFont(font);
        extent = dc.GetTextExtent(name);
    }
    dc.SetTextForeground(inkFor(midi));
    dc.DrawText(name, rect.x + (rect.width - extent.x) / 2,
                rect.GetBottom() - extent.y - kNameMargin);
}

void PianoPanel::drawNote(wxGraphicsContext& gc, int midi, int nameHeight) const
{
    // All in staff spaces. Clef and note need this much above and below the lowest line; it is
    // the same for all keys, so that their staves are level.
    constexpr double numeral = 2.2; // height of the "8" or "15" at a clef
    const double above = m_settings.allKeys ? 7.6 : 6.7;
    constexpr double below = 2.7;
    constexpr double clefX = 1.8;

    const bool black = isBlack(midi);
    const double noteX = black ? 5.6 : 4.5;
    const double staffWidth = noteX + 1.2;

    const wxRect rect = keyRect(midi);
    // White keys only have room below the black ones.
    const int top = black ? 0 : rect.height * kBlackHeight / 100;
    const double height = rect.height - top - nameHeight;
    const double sp = std::min((rect.width - 2) / staffWidth, height / (above + below));
    if (sp < FromDIP(2))
        return; // too small to read

    const double left = rect.x + (rect.width - staffWidth * sp) / 2;
    const double bottom = top + (height - (above + below) * sp) / 2 + above * sp;
    const double noteLeft = left + noteX * sp;
    const Pitch pitch = m_key.spell(midi, m_preferFlats);
    const Clef clef = pitch.step >= kMiddleC ? Clef::Treble : Clef::Bass;
    const int lowestLine = clef == Clef::Treble ? kMiddleC + 2 : kMiddleC - 10; // E4 or G2
    // Very high and low notes are written one or two octaves nearer, with a sign at the clef.
    int step = pitch.step;
    int octaves = 0;
    for (; step > kHighestNote; step -= 7)
        ++octaves;
    for (; step < kLowestNote; step += 7)
        ++octaves;
    const auto yOf = [&](int position) { return bottom - (position - lowestLine) * sp / 2; };

    const wxColour ink = inkFor(midi);
    gc.SetPen(gc.CreatePen(wxGraphicsPenInfo(ink).Width(std::max(1.0, 0.1 * sp))));
    for (int line = 0; line < 5; ++line)
        gc.StrokeLine(left, bottom - line * sp, left + staffWidth * sp, bottom - line * sp);
    const auto ledgerLine = [&](int line) {
        gc.StrokeLine(noteLeft - 1.05 * sp, yOf(line), noteLeft + 1.05 * sp, yOf(line));
    };
    for (int line = lowestLine - 2; line >= step; line -= 2)
        ledgerLine(line);
    for (int line = lowestLine + 10; line <= step; line += 2)
        ledgerLine(line);

    glyphs::setColour(gc, ink, sp);
    glyphs::clef(gc, left + clefX * sp, bottom, sp, clef);
    if (pitch.alter != 0)
        glyphs::accidental(gc, noteLeft - 1.35 * sp, yOf(step), sp, pitch.alter);
    glyphs::noteHead(gc, noteLeft, yOf(step), sp, 4);
    if (octaves == 0)
        return;

    const wxString text = octaves == 1 ? "8" : "15";
    const int pixels = static_cast<int>(std::lround(numeral * sp));
    gc.SetFont(wxFont(wxFontInfo(wxSize(0, pixels)).Family(wxFONTFAMILY_ROMAN).Bold()), ink);
    double width = 0;
    double textHeight = 0;
    gc.GetTextExtent(text, &width, &textHeight);
    const double middle = clef == Clef::Treble ? bottom - (5.4 + numeral / 2) * sp
                                               : bottom + (0.3 + numeral / 2) * sp;
    gc.DrawText(text, left + clefX * sp - width / 2, middle - textHeight / 2);
}
