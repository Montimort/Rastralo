#pragma once

#include "app/Zoom.h"
#include "core/Editor.h"
#include "layout/PageLayout.h"

#include <wx/graphics.h>
#include <wx/scrolwin.h>

#include <cstddef>
#include <functional>
#include <optional>

/// @brief Displays the score on pages like the printed ones, with a staff for each voice
/// that is not hidden.
///
/// Clicking a staff selects its voice and moves the cursor behind the clicked note or rest,
/// or to the start of a bar that is still empty. Shift+click and Ctrl+click select everything
/// up to the clicked note, also in other voices, and dragging selects what is in a frame.
/// Ctrl and the mouse wheel change the zoom.
class SheetView : public wxScrolled<wxWindow>
{
public:
    /// @brief Creates the view.
    /// @param parent Window that contains the view.
    /// @param editor The editor whose score is shown. It has to outlive the view.
    SheetView(wxWindow* parent, Editor& editor);

    /// @brief Arranges the score again. Call after the score or the cursor changed.
    /// @param scrollToCursor Whether to scroll if the cursor is not visible.
    void updateLayout(bool scrollToCursor);

    /// @brief Highlights what is being played, and scrolls along unless the user has scrolled away.
    /// @param time Time in ticks from the start of the score; nothing to end it.
    void showPlayback(std::optional<int> time);

    /// @brief Tells the zoom as chosen by the user.
    /// @return The zoom.
    const Zoom& zoom() const { return m_zoom; }

    /// @brief Changes the zoom.
    /// @param zoom The new zoom.
    void setZoom(const Zoom& zoom);

    /// @brief Goes to a larger or smaller step, as far as there is one.
    /// @param steps Number of steps; negative to make the pages smaller.
    void zoomBy(int steps);

    /// @brief Tells the current size of the pages, whatever the mode of the zoom.
    /// @return Percentage of the size on paper.
    int percent() const;

    /// @brief Tells how high the staves appear on paper.
    /// @return Height in millimetres; see PageLayout::kReadableStaff.
    double staffHeight() const { return m_pages.staffHeight(); }

    /// @brief Counts the pages.
    /// @return Number of pages, at least one.
    std::size_t pageCount() const { return m_pages.pageCount(); }

    /// @brief Finds the page with the cursor.
    /// @return Index of the page.
    std::size_t currentPage() const;

    /// @brief Called when the zoom changed, or the size of the pages with that of the window.
    std::function<void()> onZoomChanged;

    /// @brief Called when the text above the music is double-clicked.
    std::function<void()> onHeadingActivated;

    /// @brief Called when the space for the name of a voice is double-clicked.
    std::function<void(int voice)> onNameActivated;

    /// @brief Called when a text, or something that can have one, is double-clicked. It is
    ///        selected then.
    std::function<void()> onTextActivated;

    /// @brief Called when the user double-clicks a syllable, with its verse from 0.
    std::function<void(int)> onLyricsActivated;

    /// @brief Called when a note or rest was selected with the mouse.
    std::function<void()> onEventClicked;

private:
    /// @brief The place of the cursor in the music.
    struct Caret
    {
        std::size_t system = 0; ///< Index of the line of music.
        double x = 0;           ///< Horizontal position.
        double staffBottom = 0; ///< The lowest staff line.
    };

    /// @brief A place on one of the pages.
    struct Place
    {
        std::size_t page = 0;    ///< Index of the page.
        wxPoint2DDouble inMusic; ///< Position in the coordinates of the ScoreLayout.
    };

    /// @brief One of the staves.
    struct Staff
    {
        const ScoreLayout::System* system = nullptr; ///< The line of music.
        int index = 0;                               ///< Its index within the system.
        int voice = 0;                               ///< Index of the voice in the score.
    };

    /// @brief A mouse button being held. Coordinates are as if the window were not scrolled.
    struct Press
    {
        wxPoint start;              ///< Where it went down.
        bool extend = false;        ///< Whether Shift or Ctrl was held.
        std::optional<wxRect> frame; ///< The frame, once the mouse has moved far enough.
    };

    /// @brief Finds the closest staff. If two voices share it, the one with a symbol there counts,
    ///        or else the active one.
    /// @param place A place on a page.
    /// @return A staff of the same page. Every page has at least one.
    Staff nearestStaff(const Place& place) const;

    /// @brief Finds a fermata, a sign or a text.
    /// @param place A place on a page.
    /// @return What it belongs to, with the voice in the score; or nothing.
    std::optional<ScoreLayout::Element> elementAt(const Place& place) const;

    /// @brief Selects what a fermata, sign or text belongs to.
    /// @param element The element.
    void select(const ScoreLayout::Element& element);

    /// @brief Finds the place of the cursor.
    /// @return Where to draw it.
    Caret caret() const;

    /// @brief Scrolls if the cursor is not visible.
    void showCaret();

    /// @brief Finds the area that is highlighted during a playback.
    /// @param moment The notes being played.
    /// @return The area across all staves of the system, in the coordinates of the ScoreLayout.
    wxRect2DDouble playedArea(const ScoreLayout::Moment& moment) const;

    /// @brief Finds the area that is highlighted during a playback.
    /// @param moment The notes being played.
    /// @return The area in pixels, as if the window were not scrolled.
    wxRect playedRect(const ScoreLayout::Moment& moment) const;

    /// @brief Scrolls to what is being played.
    /// @param moment      The notes being played.
    /// @param isNewSystem Whether to scroll vertically, too.
    void showPlayed(const ScoreLayout::Moment& moment, bool isNewSystem);

    /// @brief Calculates the size for the current zoom, window and paper.
    /// @return Pixels on the screen for a point of the paper.
    double wantedPixelsPerPoint() const;

    /// @brief Tells the scrollbars how much space the pages need.
    void updateVirtualSize();

    /// @brief Adopts the size from wantedPixelsPerPoint().
    /// @param anchor Position in the window where the content should stay in place.
    void applyZoom(const wxPoint& anchor);

    /// @brief Chooses what should stay in place when zooming without the mouse.
    /// @return Position of the cursor in the window if visible, or else the middle.
    wxPoint zoomAnchor() const;

    /// @brief Goes to a larger or smaller step, as far as there is one.
    /// @param steps  Number of steps; negative to make the pages smaller.
    /// @param anchor Position in the window where the content should stay in place.
    void zoomBy(int steps, const wxPoint& anchor);

    /// @brief Tells how large the music appears.
    /// @return Pixels on the screen for a unit of the ScoreLayout.
    double pixelsPerUnit() const;

    /// @brief Tells the size of a page on the screen.
    /// @return Size in pixels.
    wxSize pageSize() const;

    /// @brief Finds the place of a page on the screen.
    /// @param page Index of the page.
    /// @return Its area in pixels, as if the window were not scrolled.
    wxRect pageRect(std::size_t page) const;

    /// @brief Finds what is at a position in the window.
    /// @param position Position in pixels.
    /// @return The place on a page, or nothing if the position is beside the paper.
    std::optional<Place> placeAt(const wxPoint& position) const;

    /// @brief Draws a page with its paper, and the cursor if it is there.
    /// @param gc   Where to draw, in pixels as if the window were not scrolled.
    /// @param page Index of the page.
    void drawPage(wxGraphicsContext& gc, std::size_t page) const;

    /// @brief Draws the visible pages.
    /// @param event The paint event.
    void onPaint(wxPaintEvent& event);

    /// @brief Fits the pages to the new size of the window, if the zoom asks for it.
    /// @param event The size event, which is passed on.
    void onSize(wxSizeEvent& event);

    /// @brief Zooms around the mouse pointer if Ctrl is held.
    /// @param event The mouse event, which is passed on for scrolling otherwise.
    void onMouseWheel(wxMouseEvent& event);

    /// @brief Starts a click or a frame. Which one is decided when the mouse moves.
    /// @param event The mouse event.
    void onLeftDown(wxMouseEvent& event);

    /// @brief Draws the frame while the button is held.
    /// @param event The mouse event.
    void onMotion(wxMouseEvent& event);

    /// @brief Finishes a click or a frame.
    /// @param event The mouse event.
    void onLeftUp(wxMouseEvent& event);

    /// @brief Selects what is at a position, or moves the cursor there.
    /// @param position Position in the window in pixels.
    /// @param shift    Whether to select everything up to there.
    void click(const wxPoint& position, bool shift);

    /// @brief Selects what is in a frame, and what lies between in the same voices.
    /// @param frame The frame in pixels, as if the window were not scrolled.
    void selectFrame(const wxRect& frame);

    /// @brief Opens the heading or the names for editing; elsewhere it counts as another click.
    /// @param event The mouse event.
    void onDoubleClick(wxMouseEvent& event);

    /// @brief Tells whether a place belongs to the text above the music.
    /// @param place The place.
    /// @return True if it is above the music on the first page.
    bool isOnHeading(const Place& place) const;

    Editor& m_editor;            ///< The editor whose score is shown.
    PageLayout m_pages;          ///< The score as arranged on pages.
    Zoom m_zoom;                 ///< The zoom as chosen by the user.
    double m_pixelsPerPoint = 1; ///< Pixels on the screen for a point of the paper.
    std::optional<int> m_playedTime; ///< What is being played, in ticks of the score.
    std::optional<ScoreLayout::Moment> m_played; ///< The place of these notes.
    std::optional<Press> m_press; ///< The mouse button, while it is held.
    int m_wheelRotation = 0;     ///< Rotation of the wheel that is not enough for a step yet.
};
