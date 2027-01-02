#include "app/SheetView.h"

#include <wx/dcbuffer.h>
#include <wx/settings.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <memory>
#include <iterator>
#include <optional>
#include <vector>

namespace
{
constexpr double kSpace = ScoreLayout::kSpace; ///< Distance between staff lines.
constexpr int kPageGap = 24;                   ///< Space around the pages in pixels.
constexpr int kShadow = 4;                     ///< Width of the shadow of a page in pixels.

/// @brief The percentages that zoomBy() goes through.
constexpr int kZoomSteps[] = {Zoom::kMin, 67, 75, 90, 100, 110, 125, 150, 175, 200, 250, Zoom::kMax};

/// @brief The smallest percentage for fitting large paper into a small window.
constexpr int kMinFit = 10;

const wxColour kDesk(224, 226, 229);       ///< Colour around the pages.
const wxColour kPlayed(255, 226, 130);     ///< Colour behind the notes being played.
const wxColour kPageBorder(184, 187, 192); ///< Colour of the edge of a page.

/// @brief Colour of the cursor while input changes the selected notes.
const wxColour kChangeCursor(25, 100, 210);
/// @brief Colour of the cursor while input adds notes.
const wxColour kInsertCursor(0, 0, 0);

/// @brief Finds the colour of the selected notes of a voice.
/// @param voice Index of the voice.
/// @return One of four colours, which repeat for further voices.
const wxColour& voiceColour(int voice)
{
    static const wxColour colours[] = {wxColour(25, 100, 210), wxColour(20, 135, 60),
                                       wxColour(205, 95, 0), wxColour(150, 40, 160)};
    return colours[static_cast<std::size_t>(voice) % std::size(colours)];
}
} // namespace

SheetView::SheetView(wxWindow* parent, Editor& editor)
    : wxScrolled<wxWindow>(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                           wxHSCROLL | wxVSCROLL | wxWANTS_CHARS),
      m_editor(editor),
      m_pages(editor.score(), ScoreLayout::Purpose::Editing)
{
    SetBackgroundStyle(wxBG_STYLE_PAINT);
    SetScrollRate(10, 10);
    // Otherwise it could come and go, as the size of the pages depends on the space left.
    ShowScrollbars(wxSHOW_SB_DEFAULT, wxSHOW_SB_ALWAYS);
    Bind(wxEVT_PAINT, &SheetView::onPaint, this);
    Bind(wxEVT_SIZE, &SheetView::onSize, this);
    Bind(wxEVT_MOUSEWHEEL, &SheetView::onMouseWheel, this);
    Bind(wxEVT_LEFT_DOWN, &SheetView::onLeftDown, this);
    Bind(wxEVT_MOTION, &SheetView::onMotion, this);
    Bind(wxEVT_LEFT_UP, &SheetView::onLeftUp, this);
    Bind(wxEVT_MOUSE_CAPTURE_LOST, [this](wxMouseCaptureLostEvent&) {
        m_press.reset();
        Refresh();
    });
    Bind(wxEVT_LEFT_DCLICK, &SheetView::onDoubleClick, this);
    updateLayout(false);
}

void SheetView::updateLayout(bool scrollToCursor)
{
    m_pages = PageLayout(m_editor.score(), ScoreLayout::Purpose::Editing);
    m_played = m_playedTime ? m_pages.music().momentAt(*m_playedTime) : std::nullopt;
    m_pixelsPerPoint = wantedPixelsPerPoint(); // the paper may have changed
    updateVirtualSize();
    if (scrollToCursor)
        showCaret();
    Refresh();
}

void SheetView::showPlayback(std::optional<int> time)
{
    if (time == m_playedTime)
        return;
    const std::optional<ScoreLayout::Moment> before = m_played;
    const bool isStart = !m_playedTime;
    m_playedTime = time;
    m_played = time ? m_pages.music().momentAt(*time) : std::nullopt;
    if (m_played == before)
        return;

    const wxRect view(CalcUnscrolledPosition(wxPoint(0, 0)), GetClientSize());
    const auto refresh = [&](const ScoreLayout::Moment& moment) {
        const wxRect area = playedRect(moment);
        RefreshRect(wxRect(CalcScrolledPosition(area.GetTopLeft()), area.GetSize()).Inflate(2));
    };
    if (before)
        refresh(*before);
    if (!m_played)
        return;
    if (isStart || (before && playedRect(*before).Intersects(view)))
        showPlayed(*m_played, isStart || !before || before->system != m_played->system);
    refresh(*m_played);
}

wxRect2DDouble SheetView::playedArea(const ScoreLayout::Moment& moment) const
{
    const ScoreLayout::System& system = m_pages.music().systems()[moment.system];
    const double top = system.staffBottoms.front() - 5.5 * kSpace;
    double bottom = system.staffBottoms.back() + 1.5 * kSpace;
    for (std::size_t v = 0; v < system.lyricsRows.size(); ++v)
        if (const int rows = system.lyricsRows[v]; rows > 0)
            bottom = std::max(bottom, ScoreLayout::lyricsY(system, static_cast<int>(v), rows - 1)
                                          + 1.2 * kSpace);
    return {moment.x - 1.2 * kSpace, top, 2.4 * kSpace, bottom - top};
}

wxRect SheetView::playedRect(const ScoreLayout::Moment& moment) const
{
    const wxRect2DDouble area = playedArea(moment);
    const std::size_t page = m_pages.pageOf(moment.system);
    const auto toPixels = [&](const wxPoint2DDouble& place) {
        const wxPoint2DDouble onPage = m_pages.toPage(page, place) * pixelsPerUnit();
        return pageRect(page).GetTopLeft() + wxPoint(wxRound(onPage.m_x), wxRound(onPage.m_y));
    };
    return {toPixels(area.GetLeftTop()), toPixels(area.GetRightBottom())};
}

void SheetView::showPlayed(const ScoreLayout::Moment& moment, bool isNewSystem)
{
    const wxRect area = playedRect(moment);
    const wxRect view(CalcUnscrolledPosition(wxPoint(0, 0)), GetClientSize());
    int unitX = 0, unitY = 0;
    GetScrollPixelsPerUnit(&unitX, &unitY);
    // What comes next is to the right and below, so leave more space there.
    int x = -1, y = -1; // stay
    if (area.x < view.x || area.GetRight() > view.GetRight())
        x = std::max(0, area.x - view.width / 5) / unitX;
    if (isNewSystem && (area.y < view.y || area.GetBottom() > view.GetBottom()))
        y = std::max(0, area.y - std::min(view.height / 8, FromDIP(60))) / unitY;
    if (x >= 0 || y >= 0)
        Scroll(x, y);
}

void SheetView::updateVirtualSize()
{
    const wxSize page = pageSize();
    const int count = static_cast<int>(m_pages.pageCount());
    SetVirtualSize(page.x + 2 * kPageGap, count * (page.y + kPageGap) + kPageGap);
}

double SheetView::wantedPixelsPerPoint() const
{
    const double full = FromDIP(96) / 72.0; // at 100 %
    if (m_zoom.mode == Zoom::Mode::Percent)
        return full * m_zoom.percent / 100;
    const wxSize client = GetClientSize();
    double fitting = (client.x - 2 * kPageGap) / m_pages.width();
    if (m_zoom.mode == Zoom::Mode::WholePage)
        fitting = std::min(fitting, (client.y - 2 * kPageGap) / m_pages.height());
    return std::clamp(fitting, full * kMinFit / 100, full * Zoom::kMax / 100);
}

int SheetView::percent() const
{
    return wxRound(m_pixelsPerPoint / (FromDIP(96) / 72.0) * 100);
}

std::size_t SheetView::currentPage() const
{
    return m_pages.pageOf(caret().system);
}

void SheetView::setZoom(const Zoom& zoom)
{
    const wxPoint anchor = zoomAnchor();
    m_zoom = zoom;
    applyZoom(anchor);
}

void SheetView::zoomBy(int steps)
{
    zoomBy(steps, zoomAnchor());
}

void SheetView::zoomBy(int steps, const wxPoint& anchor)
{
    // The current size may lie between two steps, or beyond them.
    const auto begin = std::begin(kZoomSteps), end = std::end(kZoomSteps);
    const std::ptrdiff_t smaller = std::lower_bound(begin, end, percent()) - begin;
    const std::ptrdiff_t upToThis = std::upper_bound(begin, end, percent()) - begin;
    const std::ptrdiff_t last = end - begin - 1;
    if (steps == 0 || (steps > 0 && upToThis > last) || (steps < 0 && smaller == 0))
        return;
    const std::ptrdiff_t index = steps > 0 ? upToThis + steps - 1 : smaller + steps;
    m_zoom.mode = Zoom::Mode::Percent;
    m_zoom.percent = kZoomSteps[std::clamp<std::ptrdiff_t>(index, 0, last)];
    applyZoom(anchor);
}

wxPoint SheetView::zoomAnchor() const
{
    const Caret c = caret();
    const std::size_t page = m_pages.pageOf(c.system);
    const wxPoint2DDouble place =
        m_pages.toPage(page, {c.x, c.staffBottom - 2 * kSpace}) * pixelsPerUnit();
    const wxPoint position = CalcScrolledPosition(
        pageRect(page).GetTopLeft() + wxPoint(wxRound(place.m_x), wxRound(place.m_y)));
    const wxSize client = GetClientSize();
    return wxRect(client).Contains(position) ? position : wxPoint(client.x / 2, client.y / 2);
}

void SheetView::applyZoom(const wxPoint& anchor)
{
    // Relative to a page, as the space between them always stays the same.
    const wxPoint before = CalcUnscrolledPosition(anchor);
    std::size_t page = 0;
    while (page + 1 < m_pages.pageCount() && before.y >= pageRect(page + 1).y)
        ++page;
    const wxPoint2DDouble onPage =
        wxPoint2DDouble(before - pageRect(page).GetTopLeft()) / m_pixelsPerPoint;

    m_pixelsPerPoint = wantedPixelsPerPoint();
    updateVirtualSize();

    const wxPoint2DDouble place = onPage * m_pixelsPerPoint;
    const wxPoint after =
        pageRect(page).GetTopLeft() + wxPoint(wxRound(place.m_x), wxRound(place.m_y)) - anchor;
    int unitX = 0, unitY = 0;
    GetScrollPixelsPerUnit(&unitX, &unitY);
    Scroll(std::max(0, wxRound(double(after.x) / unitX)),
           std::max(0, wxRound(double(after.y) / unitY)));
    Refresh();
    if (onZoomChanged)
        onZoomChanged();
}

void SheetView::showCaret()
{
    const Caret c = caret();
    const std::size_t page = m_pages.pageOf(c.system);
    const wxRect paper = pageRect(page);
    const auto toPixels = [&](double x, double y) {
        const wxPoint2DDouble place = m_pages.toPage(page, {x, y}) * pixelsPerUnit();
        return paper.GetTopLeft() + wxPoint(wxRound(place.m_x), wxRound(place.m_y));
    };
    wxPoint from = toPixels(c.x - 5 * kSpace, c.staffBottom - 8 * kSpace);
    wxPoint to = toPixels(c.x + 5 * kSpace, c.staffBottom + 4 * kSpace);

    const wxSize client = GetClientSize();
    const wxRect view(CalcUnscrolledPosition(wxPoint(0, 0)), client);
    int unitX = 0, unitY = 0;
    GetScrollPixelsPerUnit(&unitX, &unitY);
    from.y = std::max(from.y, to.y - client.y + 2 * unitY); // in a very low window
    int x = -1, y = -1; // stay
    if (from.x < view.x)
        x = std::max(0, from.x) / unitX;
    else if (to.x > view.x + client.x)
        x = (to.x - client.x) / unitX + 1;
    if (from.y < view.y)
    {
        // Show the top of the page as well, if there is enough space.
        const int top = paper.y - kPageGap;
        if (c.system == m_pages.firstSystem(page) && to.y - top <= client.y)
            from.y = top;
        y = std::max(0, from.y) / unitY;
    }
    else if (to.y > view.y + client.y)
    {
        y = (to.y - client.y) / unitY + 1;
    }
    if (x >= 0 || y >= 0)
        Scroll(x, y);
}

double SheetView::pixelsPerUnit() const
{
    return m_pixelsPerPoint * m_pages.scale();
}

wxSize SheetView::pageSize() const
{
    return {wxRound(m_pages.width() * m_pixelsPerPoint),
            wxRound(m_pages.height() * m_pixelsPerPoint)};
}

wxRect SheetView::pageRect(std::size_t page) const
{
    const wxSize size = pageSize();
    return {std::max(kPageGap, (GetClientSize().x - size.x) / 2),
            kPageGap + static_cast<int>(page) * (size.y + kPageGap), size.x, size.y};
}

std::optional<SheetView::Place> SheetView::placeAt(const wxPoint& position) const
{
    const wxPoint p = CalcUnscrolledPosition(position);
    for (std::size_t page = 0; page < m_pages.pageCount(); ++page)
        if (const wxRect paper = pageRect(page); paper.Contains(p))
        {
            const wxPoint onPage = p - paper.GetTopLeft();
            return Place{page, m_pages.toMusic(page, wxPoint2DDouble(onPage) / pixelsPerUnit())};
        }
    return std::nullopt;
}

SheetView::Caret SheetView::caret() const
{
    const auto& systems = m_pages.music().systems();
    const int voice = m_pages.music().staffOf(m_editor.voice());
    if (const auto start = m_editor.startMeasure())
        for (std::size_t s = 0; s < systems.size(); ++s)
        {
            const ScoreLayout::System& system = systems[s];
            const std::size_t index = static_cast<std::size_t>(*start) - system.firstMeasure;
            if (static_cast<std::size_t>(*start) >= system.firstMeasure
                && index < system.barlines.size())
            {
                double left = m_pages.music().leftOf(system, index);
                for (const ScoreLayout::PlacedSign& repeat : system.repeats)
                    if (repeat.place == MarkPlace{*start, Mark::RepeatStart})
                        left = repeat.right; // the caret stands behind it
                for (const ScoreLayout::PlacedSignature& changed : system.signatures)
                    if (changed.measure == *start)
                        left = std::max(left, changed.right);
                return {s, left + 0.8 * kSpace, system.staffBottoms[voice]};
            }
        }

    Caret result{0, systems.front().contentLeft + 0.4 * kSpace,
                 systems.front().staffBottoms[voice]};
    const std::size_t cursor = m_editor.cursor();
    for (std::size_t s = 0; s < systems.size(); ++s)
        for (const ScoreLayout::PlacedPart& placed : systems[s].parts)
            if (placed.part.voice == voice && placed.part.event < cursor)
            {
                // The current rest, if about to be replaced, has the caret before it.
                if (m_editor.isRestSelected() && placed.part.event + 1 == cursor)
                    return {s, placed.left - 0.2 * kSpace, systems[s].staffBottoms[voice]};
                result = {s, placed.end - 0.4 * kSpace, systems[s].staffBottoms[voice]};
            }
    return result;
}

void SheetView::drawPage(wxGraphicsContext& gc, std::size_t page) const
{
    const wxRect paper = pageRect(page);
    gc.SetPen(*wxTRANSPARENT_PEN);
    gc.SetBrush(wxBrush(wxColour(0, 0, 0, 14)));
    for (int i = 1; i <= kShadow; ++i) // fades out
        gc.DrawRectangle(paper.x + 1, paper.y + 2, paper.width + i - 1, paper.height + i - 1);
    gc.SetBrush(wxBrush(kPageBorder));
    gc.DrawRectangle(paper.x - 1, paper.y - 1, paper.width + 2, paper.height + 2);
    gc.SetBrush(*wxWHITE_BRUSH);
    gc.DrawRectangle(paper.x, paper.y, paper.width, paper.height);

    std::vector<ScoreLayout::Highlight> selected;
    for (const auto& [voice, range] : m_editor.selectedVoices())
        selected.push_back({m_pages.music().staffOf(voice), range.first, range.last,
                            voiceColour(voice)});
    if (const auto& mark = m_editor.selectedMark())
        selected.push_back({-1, 0, 0, voiceColour(m_editor.voice()), mark});
    gc.PushState();
    gc.Translate(paper.x, paper.y);
    gc.Scale(pixelsPerUnit(), pixelsPerUnit());
    if (m_played && m_pages.pageOf(m_played->system) == page)
    {
        const wxRect2DDouble area = playedArea(*m_played);
        const wxPoint2DDouble corner = m_pages.toPage(page, area.GetLeftTop());
        gc.SetPen(*wxTRANSPARENT_PEN);
        gc.SetBrush(wxBrush(kPlayed));
        gc.DrawRoundedRectangle(corner.m_x, corner.m_y, area.m_width, area.m_height, 0.4 * kSpace);
    }
    m_pages.drawPage(gc, page, selected);

    if (const Caret c = caret(); m_pages.pageOf(c.system) == page)
    {
        const auto top = m_pages.toPage(page, {c.x, c.staffBottom - 5 * kSpace});
        const auto bottom = m_pages.toPage(page, {c.x, c.staffBottom + kSpace});
        const double width = std::max(2.0, 2 / pixelsPerUnit()); // visible at any zoom
        const wxColour& colour = m_editor.input().change ? kChangeCursor : kInsertCursor;
        gc.SetPen(gc.CreatePen(wxGraphicsPenInfo(colour, width)));
        gc.StrokeLine(top.m_x, top.m_y, bottom.m_x, bottom.m_y);
    }
    gc.PopState();
}

void SheetView::onPaint(wxPaintEvent&)
{
    wxAutoBufferedPaintDC dc(this);
    dc.SetBackground(wxBrush(kDesk));
    dc.Clear();
    DoPrepareDC(dc);
    const std::unique_ptr<wxGraphicsContext> gc(wxGraphicsContext::Create(dc));
    if (!gc)
        return;
    const wxRect view(CalcUnscrolledPosition(wxPoint(0, 0)), GetClientSize());
    for (std::size_t page = 0; page < m_pages.pageCount(); ++page)
        if (pageRect(page).Inflate(kShadow + 2).Intersects(view))
            drawPage(*gc, page);
    if (m_press && m_press->frame)
    {
        const wxRect& frame = *m_press->frame;
        const wxColour colour = wxSystemSettings::GetColour(wxSYS_COLOUR_HIGHLIGHT);
        gc->SetPen(wxPen(colour, 1));
        gc->SetBrush(wxBrush(wxColour(colour.Red(), colour.Green(), colour.Blue(), 40)));
        gc->DrawRectangle(frame.x, frame.y, frame.width, frame.height);
    }
}

void SheetView::onSize(wxSizeEvent& event)
{
    if (wantedPixelsPerPoint() != m_pixelsPerPoint)
        applyZoom({GetClientSize().x / 2, 0});
    Refresh(); // the pages stay centred
    event.Skip();
}

void SheetView::onMouseWheel(wxMouseEvent& event)
{
    if (!event.ControlDown() || event.GetWheelAxis() != wxMOUSE_WHEEL_VERTICAL)
    {
        event.Skip();
        return;
    }
    // Some devices send many small movements.
    m_wheelRotation += event.GetWheelRotation();
    const int steps = m_wheelRotation / event.GetWheelDelta();
    m_wheelRotation -= steps * event.GetWheelDelta();
    zoomBy(steps, event.GetPosition());
}

bool SheetView::isOnHeading(const Place& place) const
{
    return place.page == 0 && place.inMusic.m_y < m_pages.music().headingBottom();
}

void SheetView::onDoubleClick(wxMouseEvent& event)
{
    const auto place = placeAt(event.GetPosition());
    if (place && isOnHeading(*place))
    {
        if (onHeadingActivated)
            onHeadingActivated();
        return;
    }
    if (const auto element = place ? elementAt(*place) : std::nullopt)
    {
        select(*element);
        if (element->verse && onLyricsActivated)
            onLyricsActivated(*element->verse);
        else if (!element->verse && onTextActivated)
            onTextActivated();
        return;
    }
    const Staff staff = place ? nearestStaff(*place) : Staff{};
    if (staff.system && place->inMusic.m_x < staff.system->left)
    {
        if (onNameActivated)
            onNameActivated(staff.voice);
        return;
    }
    onLeftDown(event); // a fast second click
}

std::optional<ScoreLayout::Element> SheetView::elementAt(const Place& place) const
{
    for (std::size_t s = m_pages.firstSystem(place.page); s < m_pages.endSystem(place.page); ++s)
        if (auto element =
                m_pages.music().elementAt(m_pages.music().systems()[s], place.inMusic))
        {
            if (element->voice >= 0)
                element->voice =
                    m_pages.music().voices()[static_cast<std::size_t>(element->voice)];
            return element;
        }
    return std::nullopt;
}

void SheetView::select(const ScoreLayout::Element& element)
{
    if (element.voice >= 0)
        m_editor.selectEvent(element.voice, element.event);
    else
        m_editor.selectMark(element.mark);
}

SheetView::Staff SheetView::nearestStaff(const Place& place) const
{
    Staff nearest;
    double nearestDistance = 0;
    for (std::size_t s = m_pages.firstSystem(place.page); s < m_pages.endSystem(place.page); ++s)
    {
        const ScoreLayout::System& system = m_pages.music().systems()[s];
        for (std::size_t v = 0; v < system.staffBottoms.size(); ++v)
        {
            const double distance =
                std::abs(place.inMusic.m_y - (system.staffBottoms[v] - 2 * kSpace));
            if (!nearest.system || distance < nearestDistance)
            {
                nearest = {&system, static_cast<int>(v), m_pages.music().voices()[v]};
                nearestDistance = distance;
            }
        }
    }
    if (nearest.system)
    {
        // Two voices may share the staff.
        nearest.index = m_pages.music().voiceAt(*nearest.system, nearest.index, place.inMusic,
                                                m_pages.music().staffOf(m_editor.voice()));
        nearest.voice = m_pages.music().voices()[static_cast<std::size_t>(nearest.index)];
    }
    return nearest;
}

void SheetView::onLeftDown(wxMouseEvent& event)
{
    SetFocus();
    m_press = Press{CalcUnscrolledPosition(event.GetPosition()),
                    event.ShiftDown() || event.ControlDown(), std::nullopt};
    if (!HasCapture())
        CaptureMouse(); // also scrolls if the mouse leaves the window
}

void SheetView::onMotion(wxMouseEvent& event)
{
    event.Skip();
    if (!m_press)
        return;
    const wxPoint start = m_press->start;
    const wxPoint position = CalcUnscrolledPosition(event.GetPosition());
    const int moved = std::max(std::abs(position.x - start.x), std::abs(position.y - start.y));
    if (!m_press->frame && moved < FromDIP(5))
        return; // could still be a click
    m_press->frame = wxRect(wxPoint(std::min(start.x, position.x), std::min(start.y, position.y)),
                            wxPoint(std::max(start.x, position.x), std::max(start.y, position.y)));
    Refresh();
}

void SheetView::onLeftUp(wxMouseEvent&)
{
    if (HasCapture())
        ReleaseMouse();
    if (!m_press)
        return;
    const Press press = *m_press;
    m_press.reset();
    if (press.frame)
    {
        Refresh();
        selectFrame(*press.frame);
    }
    else
    {
        click(CalcScrolledPosition(press.start), press.extend);
    }
}

void SheetView::selectFrame(const wxRect& frame)
{
    // The first and last voice and time of what it touches
    std::optional<wxRect> touched;
    for (std::size_t page = 0; page < m_pages.pageCount(); ++page)
    {
        const wxRect paper = pageRect(page);
        if (!paper.Intersects(frame))
            continue;
        const auto toMusic = [&](const wxPoint& p) {
            return m_pages.toMusic(page, wxPoint2DDouble(p - paper.GetTopLeft())
                                             / pixelsPerUnit());
        };
        const wxPoint2DDouble from = toMusic(frame.GetTopLeft());
        const wxPoint2DDouble to = toMusic(frame.GetBottomRight());
        const wxRect2DDouble area(from.m_x, from.m_y, to.m_x - from.m_x, to.m_y - from.m_y);
        for (std::size_t s = m_pages.firstSystem(page); s < m_pages.endSystem(page); ++s)
        {
            const ScoreLayout::System& system = m_pages.music().systems()[s];
            for (const std::size_t i : m_pages.music().partsWithin(system, area))
            {
                const Part& part = system.parts[i].part;
                const int voice = m_pages.music().voices()[static_cast<std::size_t>(part.voice)];
                const wxRect place(m_editor.timeOf(voice, part.event), voice, 1, 1);
                touched = touched ? touched->Union(place) : place;
            }
        }
    }
    if (touched)
        m_editor.selectTimes(touched->GetTop(), touched->GetBottom(), touched->GetLeft(),
                             touched->GetRight() + 1);
    else if (m_editor.selection())
        m_editor.setCursor(m_editor.cursor()); // selects nothing
}

void SheetView::click(const wxPoint& position, bool shift)
{
    const auto place = placeAt(position);
    if (!place || isOnHeading(*place))
        return;
    if (const auto element = elementAt(*place))
    {
        select(*element);
        return;
    }
    const wxPoint2DDouble p = place->inMusic;

    // The closest staff on the page decides on the voice.
    const auto [nearest, staff, voice] = nearestStaff(*place);
    if (!nearest)
        return; // only a precaution

    const bool extend = shift && m_editor.currentEvent();

    // A bar the voice has not reached yet: start there.
    const std::size_t measure =
        nearest->firstMeasure + m_pages.music().barAt(*nearest, p.m_x);
    const int measureStart = m_editor.score().measureStart(static_cast<int>(measure));
    int voiceEnd = 0;
    for (const Event& written : m_editor.score().voices[voice].events)
        voiceEnd += written.value.ticks();
    if (voiceEnd <= measureStart && !extend)
    {
        m_editor.startAtMeasure(voice, static_cast<int>(measure));
        return;
    }

    // Behind the last note starting left of the mouse, or before the first one.
    const ScoreLayout::PlacedPart* first = nullptr;
    const ScoreLayout::PlacedPart* hit = nullptr;
    for (const ScoreLayout::PlacedPart& placed : nearest->parts)
    {
        if (placed.part.voice != staff)
            continue;
        if (!first)
            first = &placed;
        if (placed.left <= p.m_x)
            hit = &placed;
    }
    if (extend)
    {
        if (hit)
            m_editor.extendSelection(voice, hit->part.event);
    }
    else if (hit && hit->part.event + 1 == m_editor.score().voices[voice].events.size()
             && !hit->part.tiedToNext
             && p.m_x > std::min(hit->end - 0.8 * kSpace, hit->x + 2.5 * kSpace))
        m_editor.setPosition(voice, hit->part.event + 1); // at the caret or beyond: go on
    else if (hit)
    {
        m_editor.selectEvent(voice, hit->part.event);
        if (onEventClicked)
            onEventClicked();
    }
    else if (first)
        m_editor.setPosition(voice, first->part.event);
    else
        m_editor.setPosition(voice, m_editor.score().voices[voice].events.size());
}
