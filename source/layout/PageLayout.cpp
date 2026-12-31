#include "layout/PageLayout.h"

#include <wx/font.h>

#include <algorithm>

namespace
{
/// @brief Distance between staff lines in points: about 1.75 mm, usual for sheet music.
constexpr double kStaffSpace = 5.0;

/// @brief Converts a length to points.
/// @param tenthsOfMillimetre Length in the unit of PaperSize.
/// @return Length in points, 1/72 inch.
double toPoints(int tenthsOfMillimetre)
{
    return tenthsOfMillimetre / 254.0 * 72.0;
}
} // namespace

PageLayout::PageLayout(const Score& score, ScoreLayout::Purpose purpose)
    : m_width(toPoints(score.paper.width)),
      m_height(toPoints(score.paper.height)),
      m_scale(kStaffSpace / ScoreLayout::kSpace)
{
    arrange(score, purpose);
    paginate();
}

// Fits the score to the page. The staves only become smaller than usual if a
// single system would be too high otherwise.
void PageLayout::arrange(const Score& score, ScoreLayout::Purpose purpose)
{
    const double usableWidth = m_width - 2 * kMargin;
    const double usableHeight = m_height - 2 * kMargin;
    for (int attempt = 0;; ++attempt)
    {
        // The layout has its own margin, which lies within the one of the page.
        m_music = ScoreLayout(score, usableWidth / m_scale + 2 * ScoreLayout::kMargin, purpose);
        double highest = 0;
        for (const ScoreLayout::System& system : m_music.systems())
            highest = std::max(highest, (system.bottom - system.top) * m_scale);
        if (highest <= usableHeight || attempt == 5)
            return;
        // Slightly less than needed, as the systems change with their width.
        m_scale *= 0.98 * usableHeight / highest;
    }
}

void PageLayout::paginate()
{
    const double usableHeight = (m_height - 2 * kMargin) / m_scale;
    const auto& systems = m_music.systems();
    m_firstSystems = {0};
    for (std::size_t s = 1; s < systems.size(); ++s)
        if (systems[s].bottom - systems[m_firstSystems.back()].top > usableHeight)
            m_firstSystems.push_back(s);
}

std::size_t PageLayout::endSystem(std::size_t page) const
{
    return page + 1 < pageCount() ? m_firstSystems[page + 1] : m_music.systems().size();
}

std::size_t PageLayout::pageOf(std::size_t system) const
{
    const auto next = std::upper_bound(m_firstSystems.begin(), m_firstSystems.end(), system);
    return static_cast<std::size_t>(next - m_firstSystems.begin()) - 1;
}

wxPoint2DDouble PageLayout::offset(std::size_t page) const
{
    return {kMargin / m_scale - ScoreLayout::kMargin,
            kMargin / m_scale - m_music.systems()[firstSystem(page)].top};
}

wxPoint2DDouble PageLayout::toPage(std::size_t page, const wxPoint2DDouble& inMusic) const
{
    return inMusic + offset(page);
}

wxPoint2DDouble PageLayout::toMusic(std::size_t page, const wxPoint2DDouble& onPage) const
{
    return onPage - offset(page);
}

void PageLayout::drawPage(wxGraphicsContext& gc, std::size_t page,
                          const std::vector<ScoreLayout::Highlight>& highlights) const
{
    if (pageCount() > 1)
        drawPageNumber(gc, page + 1);

    const wxPoint2DDouble origin = offset(page);
    gc.PushState();
    gc.Translate(origin.m_x, origin.m_y);
    for (std::size_t s = firstSystem(page); s < endSystem(page); ++s)
        m_music.drawSystem(gc, s, highlights);
    gc.PopState();
}

void PageLayout::drawPageNumber(wxGraphicsContext& gc, std::size_t number) const
{
    const wxSize size(0, static_cast<int>(9 / m_scale));
    gc.SetFont(wxFont(wxFontInfo(size).Family(wxFONTFAMILY_ROMAN)), *wxBLACK);
    const wxString text = wxString::Format("%zu", number);
    double width = 0, height = 0;
    gc.GetTextExtent(text, &width, &height);
    gc.DrawText(text, (m_width / m_scale - width) / 2,
                (m_height - kMargin / 2) / m_scale - height / 2);
}
