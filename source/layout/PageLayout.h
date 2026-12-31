#pragma once

#include "layout/ScoreLayout.h"

#include <wx/geometry.h>

#include <cstddef>
#include <optional>
#include <vector>

/// @brief Distributes a score over pages of its paper size.
///
/// Used for the screen as well as for paper. The size of a page is in points, 1/72 inch.
/// Everything else is in units of the ScoreLayout; its coordinates run through all pages,
/// whereas those of a page start at the top left of the paper.
class PageLayout
{
public:
    /// @brief Margin of the paper on all sides, in points: 15 mm.
    static constexpr double kMargin = 42.5;

    /// @brief Height below which a staff is hard to read, in millimetres.
    static constexpr double kReadableStaff = 3;

    /// @brief Arranges the voices of a score that are shown on pages.
    /// @param score   The score, which also decides on the paper size.
    /// @param purpose Whether the pages are for editing or for printing.
    explicit PageLayout(const Score& score, ScoreLayout::Purpose purpose = ScoreLayout::Purpose::Print);

    /// @brief Gives access to the lines of music, regardless of the pages.
    /// @return The layout of the music.
    const ScoreLayout& music() const { return m_music; }

    /// @brief Tells the width of the paper.
    /// @return Width in points.
    double width() const { return m_width; }

    /// @brief Tells the height of the paper.
    /// @return Height in points.
    double height() const { return m_height; }

    /// @brief Tells how large the music appears on paper.
    /// @return Points per layout unit.
    double scale() const { return m_scale; }

    /// @brief Tells how high a staff appears on paper.
    /// @return Distance from its bottom line to its top line in millimetres.
    double staffHeight() const { return 4 * ScoreLayout::kSpace * m_scale / 72 * 25.4; }

    /// @brief Counts the pages.
    /// @return Number of pages, at least one.
    std::size_t pageCount() const { return m_firstSystems.size(); }

    /// @brief Finds the first line of music on a page.
    /// @param page Index of the page.
    /// @return Index of the system.
    std::size_t firstSystem(std::size_t page) const { return m_firstSystems[page]; }

    /// @brief Finds the end of a page.
    /// @param page Index of the page.
    /// @return Index behind the last system on the page.
    std::size_t endSystem(std::size_t page) const;

    /// @brief Finds the page of a line of music.
    /// @param system Index of the system.
    /// @return Index of the page.
    std::size_t pageOf(std::size_t system) const;

    /// @brief Converts a place in the music to one on a page.
    /// @param page    Index of the page.
    /// @param inMusic Place in the coordinates of music().
    /// @return Place from the top left of the paper, in layout units.
    wxPoint2DDouble toPage(std::size_t page, const wxPoint2DDouble& inMusic) const;

    /// @brief Converts a place on a page to one in the music.
    /// @param page   Index of the page.
    /// @param onPage Place from the top left of the paper, in layout units.
    /// @return Place in the coordinates of music().
    wxPoint2DDouble toMusic(std::size_t page, const wxPoint2DDouble& onPage) const;

    /// @brief Draws the music and the page number, but not the paper itself.
    /// @param gc         Where to draw, in layout units from the top left of the paper.
    /// @param page       Index of the page.
    /// @param highlights Events to be drawn in another colour.
    void drawPage(wxGraphicsContext& gc, std::size_t page,
                  const std::vector<ScoreLayout::Highlight>& highlights = {}) const;

private:
    /// @brief Fits the score to the page.
    ///
    /// The staves only become smaller than usual if a single system would be too high
    /// otherwise.
    /// @param score   The score.
    /// @param purpose Whether the pages are for editing or for printing.
    void arrange(const Score& score, ScoreLayout::Purpose purpose);

    /// @brief Distributes the systems over the pages.
    void paginate();

    /// @brief Finds the shift between the two kinds of coordinates.
    /// @param page Index of the page.
    /// @return What to add to a place in the music to get the one on the page.
    wxPoint2DDouble offset(std::size_t page) const;

    /// @brief Draws the page number in the middle of the bottom margin.
    /// @param gc     Where to draw, in layout units from the top left of the paper.
    /// @param number The number to be shown.
    void drawPageNumber(wxGraphicsContext& gc, std::size_t number) const;

    ScoreLayout m_music;                     ///< The lines of music.
    double m_width = 0;                      ///< Width of the paper in points.
    double m_height = 0;                     ///< Height of the paper in points.
    double m_scale = 1;                      ///< Points per layout unit.
    std::vector<std::size_t> m_firstSystems; ///< Index of the first system, by page.
};
