#include "layout/Glyphs.h"

#include <wx/brush.h>
#include <wx/font.h>
#include <wx/pen.h>

#include <algorithm>
#include <cstdlib>

namespace glyphs
{
namespace
{
constexpr double kKeySpacing = 1.0; ///< Between the sharps or flats of a key, in staff spaces.

/// @brief The colour chosen with setColour(), needed for creating pens.
wxColour s_colour = *wxBLACK;

/// @brief Chooses a pen with round ends in the current colour.
/// @param gc    Where to draw.
/// @param width Width of the lines.
void setPen(wxGraphicsContext& gc, double width)
{
    gc.SetPen(gc.CreatePen(
        wxGraphicsPenInfo(s_colour).Width(width).Cap(wxCAP_ROUND).Join(wxJOIN_ROUND)));
}

/// @brief Draws a filled circle.
/// @param gc Where to draw.
/// @param x  Centre of the circle.
/// @param y  Centre of the circle.
/// @param r  Radius.
void circle(wxGraphicsContext& gc, double x, double y, double r)
{
    wxGraphicsPath path = gc.CreatePath();
    path.AddCircle(x, y, r);
    gc.FillPath(path);
}

/// @brief Counts the flags of a note.
/// @param denominator Note value, for example 8 for an eighth note.
/// @return Number of flags; 0 for a quarter note and longer ones.
int flagCount(int denominator)
{
    int count = 0;
    for (; denominator > 4; denominator /= 2)
        ++count;
    return count;
}
} // namespace

void setColour(wxGraphicsContext& gc, const wxColour& colour, double sp)
{
    s_colour = colour;
    gc.SetBrush(wxBrush(colour));
    setPen(gc, sp * 0.13);
}

void noteHead(wxGraphicsContext& gc, double x, double y, double sp, int denominator)
{
    gc.PushState();
    gc.Translate(x, y);
    wxGraphicsPath path = gc.CreatePath();
    if (denominator == 1)
    {
        path.AddEllipse(-0.85 * sp, -0.5 * sp, 1.7 * sp, sp);
        path.AddEllipse(-0.4 * sp, -0.38 * sp, 0.8 * sp, 0.76 * sp);
    }
    else
    {
        gc.Rotate(-0.35);
        path.AddEllipse(-0.65 * sp, -0.46 * sp, 1.3 * sp, 0.92 * sp);
        if (denominator == 2)
            path.AddEllipse(-0.54 * sp, -0.25 * sp, 1.08 * sp, 0.5 * sp);
    }
    gc.FillPath(path, wxODDEVEN_RULE);
    gc.PopState();
}

double stemX(double x, double sp, bool up)
{
    return x + (up ? 1.0 : -1.0) * (kHeadHalfWidth - 0.05) * sp;
}

void stem(wxGraphicsContext& gc, double x, double startY, double tipY, double sp, bool up,
          int denominator)
{
    const double side = up ? 1.0 : -1.0;
    const double stemX = glyphs::stemX(x, sp, up);
    setPen(gc, sp * 0.13);
    gc.StrokeLine(stemX, startY, stemX, tipY);

    for (int i = 0; i < flagCount(denominator); ++i)
    {
        const double y = tipY + side * i * 0.8 * sp;
        const auto py = [&](double v) { return y + side * v * sp; };
        const auto px = [&](double v) { return stemX + v * sp; };
        wxGraphicsPath path = gc.CreatePath();
        path.MoveToPoint(px(0), py(0));
        path.AddCurveToPoint(px(0.1), py(0.9), px(1.3), py(1.2), px(0.8), py(2.6));
        path.AddCurveToPoint(px(1.0), py(1.6), px(0.4), py(1.1), px(0), py(0.8));
        path.CloseSubpath();
        gc.FillPath(path);
    }
}

void dot(wxGraphicsContext& gc, double x, double y, double sp)
{
    circle(gc, x, y, 0.2 * sp);
}

void accidental(wxGraphicsContext& gc, double x, double y, double sp, int alter)
{
    const auto line = [&](double x1, double y1, double x2, double y2, double width) {
        setPen(gc, width * sp);
        gc.StrokeLine(x + x1 * sp, y + y1 * sp, x + x2 * sp, y + y2 * sp);
    };

    if (alter > 0)
    {
        line(-0.18, -1.2, -0.18, 1.3, 0.1);
        line(0.18, -1.3, 0.18, 1.2, 0.1);
        line(-0.42, -0.32, 0.42, -0.58, 0.24);
        line(-0.42, 0.58, 0.42, 0.32, 0.24);
    }
    else if (alter == 0)
    {
        line(-0.25, -1.35, -0.25, 0.55, 0.1);
        line(0.25, -0.55, 0.25, 1.35, 0.1);
        line(-0.25, -0.4, 0.25, -0.55, 0.22);
        line(-0.25, 0.55, 0.25, 0.4, 0.22);
    }
    else
    {
        line(-0.3, -1.7, -0.3, 0.55, 0.11);
        setPen(gc, 0.19 * sp);
        wxGraphicsPath path = gc.CreatePath();
        path.MoveToPoint(x - 0.3 * sp, y - 0.15 * sp);
        path.AddCurveToPoint(x + 0.1 * sp, y - 0.6 * sp, x + 0.45 * sp, y - 0.35 * sp,
                             x + 0.35 * sp, y - 0.05 * sp);
        path.AddCurveToPoint(x + 0.28 * sp, y + 0.2 * sp, x, y + 0.4 * sp, x - 0.3 * sp,
                             y + 0.58 * sp);
        gc.StrokePath(path);
    }
}

void rest(wxGraphicsContext& gc, double x, double y, double sp, int denominator)
{
    if (denominator <= 2)
    {
        // A whole rest hangs from the fourth line, a half rest sits on the third.
        const double top = denominator == 1 ? y - sp : y - 0.5 * sp;
        wxGraphicsPath path = gc.CreatePath();
        path.AddRectangle(x - 0.65 * sp, top, 1.3 * sp, 0.5 * sp);
        gc.FillPath(path);
        return;
    }

    const auto px = [&](double v) { return x + v * sp; };
    const auto py = [&](double v) { return y + v * sp; };

    if (denominator == 4)
    {
        wxGraphicsPath path = gc.CreatePath();
        path.MoveToPoint(px(-0.3), py(-1.5));
        path.AddLineToPoint(px(0.45), py(-0.55));
        path.AddCurveToPoint(px(0.0), py(-0.1), px(0.05), py(0.2), px(0.55), py(0.85));
        path.AddCurveToPoint(px(-0.1), py(0.65), px(-0.3), py(1.0), px(0.15), py(1.5));
        path.AddCurveToPoint(px(-0.75), py(1.1), px(-0.6), py(0.35), px(0.1), py(0.5));
        path.AddLineToPoint(px(-0.45), py(-0.2));
        path.AddCurveToPoint(px(0.05), py(-0.6), px(0.05), py(-0.9), px(-0.3), py(-1.5));
        path.CloseSubpath();
        gc.FillPath(path);
        return;
    }

    const int count = flagCount(denominator);
    const double slant = 0.28; // horizontal shift per staff space
    const double bottom = count == 1 ? 1.0 : 2.0;
    const double top = bottom - 0.75 - count;
    const auto stemX = [&](double v) { return 0.5 - (v - top) * slant; };
    setPen(gc, 0.13 * sp);
    gc.StrokeLine(px(stemX(top)), py(top), px(stemX(bottom)), py(bottom));
    for (int i = 0; i < count; ++i)
    {
        const double v = top + i;
        const double sx = stemX(v);
        circle(gc, px(sx - 0.8), py(v + 0.05), 0.24 * sp);
        wxGraphicsPath path = gc.CreatePath();
        path.MoveToPoint(px(sx - 0.8), py(v + 0.22));
        path.AddQuadCurveToPoint(px(sx - 0.25), py(v + 0.4), px(sx), py(v));
        gc.StrokePath(path);
    }
}

void clef(wxGraphicsContext& gc, double x, double staffBottom, double sp, Clef clef)
{
    if (clef == Clef::Treble)
    {
        const double y = staffBottom - sp; // the G line
        const auto px = [&](double v) { return x + v * sp; };
        const auto py = [&](double v) { return y + v * sp; };
        wxGraphicsPath path = gc.CreatePath();
        const auto curve = [&](double a, double b, double c, double d, double e, double f) {
            path.AddCurveToPoint(px(a), py(b), px(c), py(d), px(e), py(f));
        };
        path.MoveToPoint(px(-0.2), py(0.45));
        curve(-0.85, 0.1, -0.5, -0.75, 0.2, -0.75);
        curve(1.0, -0.75, 1.3, 0.0, 1.05, 0.5);
        curve(0.8, 1.05, 0.2, 1.05, -0.1, 1.0);
        curve(-1.1, 0.9, -1.6, 0.0, -1.3, -0.8);
        curve(-0.95, -1.7, 0.6, -2.3, 0.65, -3.4);
        curve(0.67, -4.0, 0.5, -4.4, 0.35, -4.4);
        curve(-0.05, -4.4, -0.3, -3.5, -0.15, -2.7);
        path.AddLineToPoint(px(0.5), py(1.7));
        curve(0.65, 2.6, -0.45, 2.8, -0.6, 2.2);
        setPen(gc, 0.24 * sp);
        gc.StrokePath(path);
        circle(gc, px(-0.4), py(2.1), 0.32 * sp);
        return;
    }

    const double y = staffBottom - 3 * sp; // the F line
    circle(gc, x - 0.75 * sp, y, 0.33 * sp);
    circle(gc, x + 1.35 * sp, y - 0.5 * sp, 0.2 * sp);
    circle(gc, x + 1.35 * sp, y + 0.5 * sp, 0.2 * sp);
    setPen(gc, 0.24 * sp);
    wxGraphicsPath path = gc.CreatePath();
    path.MoveToPoint(x - 0.95 * sp, y - 0.1 * sp);
    path.AddCurveToPoint(x - 0.9 * sp, y - 1.2 * sp, x + 0.85 * sp, y - 1.3 * sp,
                         x + 0.85 * sp, y + 0.1 * sp);
    path.AddCurveToPoint(x + 0.85 * sp, y + 1.2 * sp, x - 0.1 * sp, y + 2.0 * sp,
                         x - 1.0 * sp, y + 2.4 * sp);
    gc.StrokePath(path);
}

void brace(wxGraphicsContext& gc, double x, double top, double bottom, double sp)
{
    const double width = 1.5 * sp;
    const double left = x - width;
    const double middle = (top + bottom) / 2;
    wxGraphicsPath path = gc.CreatePath();
    for (double end : {top, bottom})
    {
        const double half = end - middle;
        path.MoveToPoint(left, middle);
        path.AddCurveToPoint(left + 1.3 * width, middle + 0.25 * half, left - 0.15 * width,
                             middle + 0.75 * half, x, end);
        path.AddCurveToPoint(left + 0.35 * width, middle + 0.75 * half, left + 1.75 * width,
                             middle + 0.22 * half, left, middle);
        path.CloseSubpath();
    }
    gc.FillPath(path);
}

void bracket(wxGraphicsContext& gc, double x, double top, double bottom, double sp)
{
    const double left = x - 0.5 * sp;
    const double overhang = 0.3 * sp; // beyond the staves
    wxGraphicsPath path = gc.CreatePath();
    path.AddRectangle(left, top - overhang, 0.5 * sp, bottom - top + 2 * overhang);
    for (const double side : {-1.0, 1.0})
    {
        // A tip that gets thinner towards its end
        const double end = (side < 0 ? top : bottom) + side * overhang;
        path.MoveToPoint(left, end);
        path.AddLineToPoint(left, end + side * 0.25 * sp);
        path.AddQuadCurveToPoint(x + 0.7 * sp, end + side * 0.25 * sp, x + 1.4 * sp,
                                 end + side * 0.95 * sp);
        path.AddQuadCurveToPoint(x + 0.9 * sp, end, x, end);
        path.CloseSubpath();
    }
    gc.FillPath(path, wxWINDING_RULE);
}

void hairpin(wxGraphicsContext& gc, double left, double right, double y, double leftOpening,
             double rightOpening, double sp)
{
    setPen(gc, 0.14 * sp);
    for (double side : {-1.0, 1.0})
        gc.StrokeLine(left, y + side * leftOpening, right, y + side * rightOpening);
}

namespace
{
// The sizes of the articulations in staff spaces. Heights are from the centre to the end of a line.
constexpr double kStaccatoRadius = 0.2;   ///< Radius of the dot.
constexpr double kWedgeHalfHeight = 0.45; ///< Half the height of a staccatissimo.
constexpr double kWedgeHalfWidth = 0.24;  ///< Half its width at the thick end.
constexpr double kTenutoLine = 0.18;      ///< Thickness of the line.
constexpr double kTenutoHalfWidth = 0.65; ///< Half its length.
constexpr double kAccentLine = 0.17;      ///< Thickness of the lines.
constexpr double kAccentHalfHeight = 0.4; ///< Half the height of the open end.
constexpr double kAccentHalfWidth = 0.75; ///< Half the length.
constexpr double kMarcatoLine = 0.2;      ///< Thickness of the lines.
constexpr double kMarcatoHalfHeight = 0.5; ///< Half the height.
constexpr double kMarcatoHalfWidth = 0.5; ///< Half the width of the open end.
} // namespace

double articulationHalfHeight(Articulation articulation, double sp)
{
    switch (articulation)
    {
    case Articulation::Staccato: return kStaccatoRadius * sp;
    case Articulation::Staccatissimo: return kWedgeHalfHeight * sp;
    case Articulation::Tenuto: return kTenutoLine / 2 * sp;
    case Articulation::Accent: return (kAccentHalfHeight + kAccentLine / 2) * sp;
    case Articulation::Marcato: return (kMarcatoHalfHeight + kMarcatoLine / 2) * sp;
    }
    return 0;
}

void articulation(wxGraphicsContext& gc, Articulation articulation, double x, double y, double sp,
                  bool isAbove)
{
    const double out = isAbove ? -sp : sp; // away from the note
    switch (articulation)
    {
    case Articulation::Staccato: circle(gc, x, y, kStaccatoRadius * sp); break;
    case Articulation::Staccatissimo:
    {
        wxGraphicsPath path = gc.CreatePath();
        path.MoveToPoint(x - kWedgeHalfWidth * sp, y + kWedgeHalfHeight * out);
        path.AddLineToPoint(x + kWedgeHalfWidth * sp, y + kWedgeHalfHeight * out);
        path.AddLineToPoint(x, y - kWedgeHalfHeight * out);
        path.CloseSubpath();
        gc.FillPath(path);
        break;
    }
    case Articulation::Tenuto:
        setPen(gc, kTenutoLine * sp);
        gc.StrokeLine(x - kTenutoHalfWidth * sp, y, x + kTenutoHalfWidth * sp, y);
        break;
    case Articulation::Accent:
        setPen(gc, kAccentLine * sp);
        for (const double side : {-1.0, 1.0})
            gc.StrokeLine(x - kAccentHalfWidth * sp, y + side * kAccentHalfHeight * sp,
                          x + kAccentHalfWidth * sp, y);
        break;
    case Articulation::Marcato:
        setPen(gc, kMarcatoLine * sp);
        for (const double side : {-1.0, 1.0})
            gc.StrokeLine(x + side * kMarcatoHalfWidth * sp, y - kMarcatoHalfHeight * out, x,
                          y + kMarcatoHalfHeight * out);
        break;
    }
}

void fermata(wxGraphicsContext& gc, double x, double bottom, double sp)
{
    // Thicker in the middle than at the ends
    wxGraphicsPath path = gc.CreatePath();
    path.MoveToPoint(x - 1.25 * sp, bottom);
    path.AddCurveToPoint(x - 1.15 * sp, bottom - 1.8 * sp, x + 1.15 * sp, bottom - 1.8 * sp,
                         x + 1.25 * sp, bottom);
    path.AddCurveToPoint(x + 0.95 * sp, bottom - 1.35 * sp, x - 0.95 * sp, bottom - 1.35 * sp,
                         x - 1.25 * sp, bottom);
    path.CloseSubpath();
    gc.FillPath(path);
    circle(gc, x, bottom - 0.25 * sp, 0.2 * sp);
}

void segno(wxGraphicsContext& gc, double x, double y, double sp)
{
    const auto px = [&](double v) { return x + v * sp; };
    const auto py = [&](double v) { return y + v * sp; };
    setPen(gc, 0.28 * sp);
    wxGraphicsPath path = gc.CreatePath();
    path.MoveToPoint(px(0.65), py(-0.65));
    path.AddCurveToPoint(px(0.75), py(-1.35), px(-0.75), py(-1.4), px(-0.7), py(-0.6));
    path.AddCurveToPoint(px(-0.65), py(-0.05), px(0.65), py(0.05), px(0.7), py(0.6));
    path.AddCurveToPoint(px(0.75), py(1.4), px(-0.75), py(1.35), px(-0.65), py(0.65));
    gc.StrokePath(path);
    setPen(gc, 0.13 * sp);
    gc.StrokeLine(px(-0.8), py(1.25), px(0.8), py(-1.25));
    circle(gc, px(-0.85), py(0.05), 0.17 * sp);
    circle(gc, px(0.85), py(-0.05), 0.17 * sp);
}

void coda(wxGraphicsContext& gc, double x, double y, double sp)
{
    wxGraphicsPath ring = gc.CreatePath();
    ring.AddEllipse(x - 0.85 * sp, y - 1.05 * sp, 1.7 * sp, 2.1 * sp);
    ring.AddEllipse(x - 0.52 * sp, y - 0.92 * sp, 1.04 * sp, 1.84 * sp);
    gc.FillPath(ring, wxODDEVEN_RULE);
    setPen(gc, 0.13 * sp);
    gc.StrokeLine(x, y - 1.45 * sp, x, y + 1.45 * sp);
    gc.StrokeLine(x - 1.25 * sp, y, x + 1.25 * sp, y);
}

void repeatLines(wxGraphicsContext& gc, double x, double top, double bottom, double sp,
                 bool isStart)
{
    wxGraphicsPath thick = gc.CreatePath();
    thick.AddRectangle(x - 0.25 * sp, top, 0.5 * sp, bottom - top);
    gc.FillPath(thick);
    setPen(gc, 0.13 * sp);
    const double thin = x + (isStart ? 0.65 : -0.65) * sp;
    gc.StrokeLine(thin, top, thin, bottom);
}

void repeatDots(wxGraphicsContext& gc, double x, double staffBottom, double sp, bool isStart)
{
    for (const double line : {1.5, 2.5})
        circle(gc, x + (isStart ? 1.15 : -1.15) * sp, staffBottom - line * sp, 0.22 * sp);
}

double keySignatureWidth(KeySignature key)
{
    return key.fifths == 0 ? 0 : std::abs(key.fifths) * kKeySpacing + 0.6;
}

void keySignature(wxGraphicsContext& gc, double left, double staffBottom, double sp, Clef clef,
                  KeySignature key, bool isCancelled)
{
    // Heights above the lowest line with a treble clef, in half staff spaces: F C G D A E B, and
    // the other way round for flats
    constexpr int kSharps[KeySignature::kMax] = {8, 5, 9, 6, 3, 7, 4};
    constexpr int kFlats[KeySignature::kMax] = {4, 7, 3, 6, 2, 5, 1};
    const bool isSharp = key.fifths > 0;
    const int lower = clef == Clef::Bass ? 2 : 0;
    double x = left + kKeySpacing / 2 * sp;
    for (int i = 0; i < std::abs(key.fifths); ++i)
    {
        const int height = (isSharp ? kSharps : kFlats)[i] - lower;
        accidental(gc, x, staffBottom - height * sp / 2, sp, isCancelled ? 0 : isSharp ? 1 : -1);
        x += kKeySpacing * sp;
    }
}

void smallClef(wxGraphicsContext& gc, double x, double staffBottom, double sp, Clef clef)
{
    // The line that the clef stands for stays at its height.
    const double size = 0.8 * sp;
    const int line = clef == Clef::Treble ? 1 : 3;
    glyphs::clef(gc, x, staffBottom - line * (sp - size), size, clef);
}

void timeSignature(wxGraphicsContext& gc, double x, double staffBottom, double sp,
                   TimeSignature time, const wxColour& colour)
{
    const wxFont font(wxFontInfo(wxSize(0, static_cast<int>(2.4 * sp)))
                          .Family(wxFONTFAMILY_ROMAN)
                          .Bold());
    gc.SetFont(font, colour);
    const auto draw = [&](int number, double centreY) {
        const wxString text = wxString::Format("%d", number);
        double w = 0, h = 0;
        gc.GetTextExtent(text, &w, &h);
        gc.DrawText(text, x - w / 2, centreY - h / 2);
    };
    draw(time.beats, staffBottom - 3 * sp);
    draw(time.beatUnit, staffBottom - sp);
}

void joinedRest(wxGraphicsContext& gc, double left, double right, double staffBottom, double sp,
                std::size_t bars, const wxColour& colour)
{
    const double middle = staffBottom - 2 * sp;
    gc.SetPen(*wxTRANSPARENT_PEN);
    gc.SetBrush(wxBrush(colour));
    gc.DrawRectangle(left, middle - 0.35 * sp, right - left, 0.7 * sp);
    for (const double x : {left, right - 0.15 * sp})
        gc.DrawRectangle(x, middle - sp, 0.15 * sp, 2 * sp);

    gc.SetFont(wxFont(wxFontInfo(wxSize(0, static_cast<int>(2.4 * sp)))
                          .Family(wxFONTFAMILY_ROMAN)
                          .Bold()),
               colour);
    const wxString text = wxString::Format("%zu", bars);
    double width = 0, height = 0;
    gc.GetTextExtent(text, &width, &height);
    gc.DrawText(text, (left + right - width) / 2, staffBottom - 5.5 * sp - height / 2);
}
} // namespace glyphs
