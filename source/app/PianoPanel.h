#pragma once

#include "app/PianoSettings.h"
#include "core/Score.h"

#include <wx/graphics.h>
#include <wx/panel.h>

#include <functional>

/// @brief A clickable piano keyboard that scales with its window.
///
/// It shows the keys from C2 to C6. With all 88 keys, they keep their size and a scrollbar
/// moves the visible part.
class PianoPanel : public wxPanel
{
public:
    /// @brief Creates the keyboard.
    /// @param parent Window that contains the keyboard.
    explicit PianoPanel(wxWindow* parent);

    /// @brief Changes the keys and what is written on them.
    /// @param settings The new settings.
    void setSettings(const PianoSettings& settings);

    /// @brief Tells the keys and what is written on them.
    /// @return The settings.
    const PianoSettings& settings() const { return m_settings; }

    /// @brief Tells how high the keyboard has to be for its labels to be easy to read,
    /// including the scrollbar.
    /// @return Height in pixels.
    int readableHeight() const;

    /// @brief Chooses how the labels write the notes.
    /// @param key         The key signature. Its notes are written as in the score.
    /// @param preferFlats Whether to write other black keys as flats instead of sharps.
    void setSpelling(KeySignature key, bool preferFlats);

    /// @brief Called with the MIDI number when a key is pressed.
    std::function<void(int midi)> onKey;

private:
    /// @brief Finds the lowest key that can be reached.
    /// @return Its MIDI number.
    int firstKey() const;

    /// @brief Finds the highest key that can be reached.
    /// @return Its MIDI number.
    int lastKey() const;

    /// @brief Moves the visible part of the keyboard.
    /// @param white The white key at the left edge, counted from the lowest one. It is limited
    ///              to what there is.
    void scrollTo(int white);

    /// @brief Follows the scrollbar.
    /// @param event The event of the scrollbar.
    void onScroll(wxScrollWinEvent& event);

    /// @brief Scrolls with the mouse wheel.
    /// @param event The mouse event.
    void onWheel(wxMouseEvent& event);

    /// @brief Finds the place of a key.
    /// @param midi MIDI number of the key.
    /// @return Its area, relative to the window; it may be out of view.
    wxRect keyRect(int midi) const;

    /// @brief Finds the key at a place.
    /// @param point Position within the window.
    /// @return MIDI number of the key, or -1 if there is none.
    int keyAt(const wxPoint& point) const;

    /// @brief Finds the colour for writing on a key.
    /// @param midi MIDI number of the key.
    /// @return A colour that can be read on the key.
    wxColour inkFor(int midi) const;

    /// @brief Writes the name of a note at the lower end of its key.
    /// @param dc   Where to draw.
    /// @param midi MIDI number of the key.
    void drawName(wxDC& dc, int midi) const;

    /// @brief Draws the note of a key on a staff, if there is enough space to read it.
    /// @param gc         Where to draw.
    /// @param midi       MIDI number of the key.
    /// @param nameHeight Height to leave free for the name below, in pixels.
    void drawNote(wxGraphicsContext& gc, int midi, int nameHeight) const;

    /// @brief Shows the pressed key as released.
    void release();

    /// @brief Draws the keyboard.
    /// @param event The paint event.
    void onPaint(wxPaintEvent& event);

    /// @brief Presses the key under the mouse.
    /// @param event The mouse event.
    void onLeftDown(wxMouseEvent& event);

    int m_pressed = -1;         ///< MIDI number of the key being pressed, or -1.
    int m_firstWhite;           ///< White key at the left edge, counted from the lowest one.
    int m_wheelRotation = 0;    ///< Movement of the mouse wheel not used for scrolling yet.
    PianoSettings m_settings;   ///< The keys and what is written on them.
    KeySignature m_key;         ///< The key signature that the labels follow.
    bool m_preferFlats = false; ///< Whether the labels write other black keys as flats.
};
