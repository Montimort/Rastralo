#include "app/Ribbon.h"

#include "app/KeyNames.h"
#include "app/PianoSettings.h"
#include "core/Lyrics.h"
#include "layout/Glyphs.h"

#include <wx/checkbox.h>
#include <wx/choice.h>
#include <wx/image.h>
#include <wx/ribbon/page.h>
#include <wx/ribbon/panel.h>
#include <wx/sizer.h>
#include <wx/slider.h>
#include <wx/stattext.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <numeric>
#include <utility>

namespace
{
constexpr int kIconSize = 32;               ///< Width and height of the icons, in DIPs.
constexpr double kMiddle = kIconSize / 2.0; ///< Centre of the icons.

/// @brief The time signatures to choose from.
constexpr TimeSignature kTimes[] = {{4, 4}, {3, 4}, {2, 4}, {6, 8}};

/// @brief Draws a text in the middle of an icon.
/// @param gc     Where to draw.
/// @param colour The colour.
/// @param text   The text.
/// @param pixels Font size in pixels.
/// @param italic Whether the letters are slanted.
void drawText(wxGraphicsContext& gc, const wxColour& colour, const wxString& text, int pixels,
              bool italic)
{
    wxFontInfo info(wxSize(0, pixels));
    info.Family(wxFONTFAMILY_ROMAN).Bold().Italic(italic);
    gc.SetFont(wxFont(info), colour);
    double width = 0;
    double height = 0;
    gc.GetTextExtent(text, &width, &height);
    gc.DrawText(text, kMiddle - width / 2, kMiddle - height / 2);
}

/// @brief Draws a note in the middle of an icon.
/// @param gc          Where to draw.
/// @param colour      The colour.
/// @param x           Centre of the note head.
/// @param denominator Note value, for example 4 for a quarter note.
void drawNote(wxGraphicsContext& gc, const wxColour& colour, double x, int denominator)
{
    constexpr double sp = 6.5;
    const double y = denominator == 1 ? kMiddle : 26;
    glyphs::setColour(gc, colour, sp);
    glyphs::noteHead(gc, x, y, sp, denominator);
    if (denominator > 1)
        glyphs::stem(gc, x, y, 4, sp, true, denominator);
}

/// @brief Draws a rest in the middle of an icon.
/// @param gc          Where to draw.
/// @param colour      The colour.
/// @param denominator Length, for example 4 for a quarter rest.
void drawRest(wxGraphicsContext& gc, const wxColour& colour, int denominator)
{
    constexpr double sp = 8;
    glyphs::setColour(gc, colour, sp);
    // Whole and half rests only differ in their position on a staff line.
    const double middle = denominator == 1 ? kMiddle + sp : kMiddle;
    if (denominator <= 2)
        gc.StrokeLine(6, kMiddle, 26, kMiddle);
    glyphs::rest(gc, kMiddle, middle, sp, denominator);
}

/// @brief The usual lengths of an upbeat, and their names.
constexpr std::pair<NoteValue, const char*> kUpbeats[] = {
    {{16, false}, "Sixteenth"}, {{8, false}, "Eighth"}, {{8, true}, "Dotted eighth"},
    {{4, false}, "Quarter"},    {{4, true}, "Dotted quarter"}, {{2, false}, "Half"},
    {{2, true}, "Dotted half"}, {{1, false}, "Whole"}};

/// @brief Names the length of an upbeat.
/// @param ticks The length.
/// @return A note value, or else a fraction of a whole note.
wxString upbeatName(int ticks)
{
    if (ticks == 0)
        return "None";
    for (const auto& [value, name] : kUpbeats)
        if (value.ticks() == ticks)
            return name;
    const int divisor = std::gcd(ticks, kTicksPerWhole);
    return wxString::Format("%d/%d", ticks / divisor, kTicksPerWhole / divisor);
}

/// @brief Creates a slider of the usual width.
/// @param parent Window that contains the slider.
/// @param value  Value to start with.
/// @param min    Smallest value.
/// @param max    Largest value.
/// @return The slider, owned by its parent.
wxSlider* newSlider(wxWindow* parent, int value, int min, int max)
{
    return new wxSlider(parent, wxID_ANY, value, min, max, wxDefaultPosition,
                        parent->FromDIP(wxSize(170, -1)));
}

/// @brief Creates a text for showing the value of a slider.
/// @param parent Window that contains the text.
/// @param widest The widest text to be shown. The control has room for it and keeps that size.
/// @return The control, owned by its parent.
wxStaticText* newValueText(wxWindow* parent, const wxString& widest)
{
    auto* text = new wxStaticText(parent, wxID_ANY, widest, wxDefaultPosition, wxDefaultSize,
                                  wxST_NO_AUTORESIZE);
    text->SetMinSize(text->GetBestSize());
    text->SetForegroundColour(*wxBLACK); // the ribbon is always light
    return text;
}
} // namespace

/// @brief A group of buttons that can show another tooltip while a button is disabled.
class Ribbon::ButtonBar : public wxRibbonButtonBar
{
public:
    /// @brief Creates an empty group.
    /// @param parent Window that contains the group.
    explicit ButtonBar(wxWindow* parent) : wxRibbonButtonBar(parent)
    {
        SetShowToolTipsForDisabled(true);
        Bind(wxEVT_MOTION, [this](wxMouseEvent& event) {
            OnMouseMove(event); // sets the normal tooltip
            if (GetHoveredItem()) // never a disabled button
                return;
            for (const auto& [id, tip] : m_disabledTips)
                if (GetItemRect(id).Contains(event.GetPosition()))
                    SetToolTip(tip);
        });
    }

    /// @brief Sets the tooltip for a button while it is disabled.
    /// @param id  Id of the button.
    /// @param tip The text.
    void setDisabledTip(int id, const wxString& tip) { m_disabledTips.emplace_back(id, tip); }

private:
    std::vector<std::pair<int, wxString>> m_disabledTips; ///< Tooltips by id of the button.
};

Ribbon::Ribbon(wxWindow* parent, Editor& editor, Commands commands)
    : wxRibbonBar(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                  wxRIBBON_BAR_FLOW_HORIZONTAL | wxRIBBON_BAR_SHOW_PAGE_LABELS
                      | wxRIBBON_BAR_SHOW_TOGGLE_BUTTON),
      m_editor(editor),
      m_commands(std::move(commands)),
      m_sound(m_commands.sound)
{
    createFilePage();
    createEditPage();
    createNotesPage();
    createScorePage();
    createMarkingsPage();
    createViewPage();
    createSoundPage();
    Realize();
    SetActivePage(2); // the notes
    sync();
}

Ribbon::Icon Ribbon::drawIcon(const Draw& draw) const
{
    // An icon of 32 by 32 pixels would be stretched where the desktop is scaled, so it is
    // drawn for the pixels of the screen; the bitmap carries its scale, and the ribbon reads
    // its size in DIPs from that.
    const double scale = GetDPIScaleFactor();
    const int pixels = static_cast<int>(std::lround(kIconSize * scale));
    const auto count = static_cast<std::size_t>(pixels) * static_cast<std::size_t>(pixels);

    // Windows writes text with coloured edges, which only hold against the background they
    // were meant for. On a see-through icon those colours stay and show as a fringe. So the
    // drawing happens in black on white, where the edges come out right, and how dark a pixel
    // turned then says how much of it the drawing covers.
    wxImage drawn(pixels, pixels);
    drawn.SetRGB(wxRect(0, 0, pixels, pixels), 255, 255, 255);
    {
        // Writes to the image when it is destroyed.
        const std::unique_ptr<wxGraphicsContext> gc(wxGraphicsContext::Create(drawn));
        gc->Scale(scale, scale); // so that the drawing stays in DIPs
        draw(*gc, *wxBLACK);
    }

    const auto render = [&drawn, count, pixels, scale](const wxColour& colour) {
        wxImage image(pixels, pixels);
        image.SetRGB(wxRect(0, 0, pixels, pixels), colour.Red(), colour.Green(), colour.Blue());
        image.InitAlpha();
        const unsigned char* rgb = drawn.GetData();
        unsigned char* alpha = image.GetAlpha();
        for (std::size_t i = 0; i < count; ++i)
        {
            const int light = (rgb[3 * i] + rgb[3 * i + 1] + rgb[3 * i + 2]) / 3;
            alpha[i] = static_cast<unsigned char>(255 - light);
        }
        return wxBitmap(image, -1, scale);
    };
    // The ribbon would only turn icons grey, which does not change black ones.
    return {render(*wxBLACK), render(wxColour(165, 165, 165))};
}

Ribbon::Icon Ribbon::stockIcon(const wxArtID& id) const
{
    // The bundle holds the icon in several sizes, so that this one fits the screen exactly.
    const wxBitmap bitmap =
        wxArtProvider::GetBitmapBundle(id, wxART_OTHER, wxSize(kIconSize, kIconSize))
            .GetBitmapFor(this);
    return {bitmap, bitmap.ConvertToDisabled()};
}

Ribbon::ButtonBar* Ribbon::addGroup(wxRibbonPage* page, const wxString& title, const Icon& icon)
{
    auto* panel = new wxRibbonPanel(page, wxID_ANY, title, icon.normal);
    return new ButtonBar(panel);
}

int Ribbon::addButton(wxRibbonButtonBar* bar, const wxString& label, const Icon& icon,
                      const wxString& tip, Action action, Condition checked, Condition enabled)
{
    const int id = wxWindow::NewControlId();
    bar->AddButton(id, label, icon.normal, wxNullBitmap, icon.disabled, wxNullBitmap,
                   checked ? wxRIBBON_BUTTON_TOGGLE : wxRIBBON_BUTTON_NORMAL, tip);
    // The symbols are hard to read at half the size. A group that does not fit
    // turns into a single button instead.
    bar->SetButtonMinSizeClass(id, wxRIBBON_BUTTONBAR_BUTTON_LARGE);
    bar->Bind(wxEVT_RIBBONBUTTONBAR_CLICKED,
              [this, action = std::move(action)](wxRibbonButtonBarEvent&) {
                  action();
                  // A click flips a toggle button even if the editor did not change.
                  sync();
              },
              id);
    m_buttons.push_back({bar, id, std::move(checked), std::move(enabled)});
    return id;
}

void Ribbon::changeInput(const std::function<void(Editor::Input&)>& change)
{
    Editor::Input input = m_editor.input();
    change(input);
    m_editor.setInput(input);
}

const Event* Ribbon::selectedEvent() const
{
    const auto selection = m_editor.currentRange();
    return selection ? &m_editor.events()[selection->first] : nullptr;
}

void Ribbon::createFilePage()
{
    auto* page = new wxRibbonPage(this, wxID_ANY, "File");
    // Commands may open dialogs, so let the ribbon finish handling the click first.
    const auto later = [this](const Action& command) {
        return [this, command] { CallAfter(command); };
    };

    const Icon newIcon = stockIcon(wxART_NEW);
    auto* score = addGroup(page, "Score", newIcon);
    addButton(score, "New", newIcon, "New score (Ctrl+N)", later(m_commands.newScore));
    addButton(score, "Open", stockIcon(wxART_FILE_OPEN), "Open a score (Ctrl+O)",
              later(m_commands.open));
    addButton(score, "Open demo", drawIcon([](wxGraphicsContext& gc, const wxColour& colour) {
                  drawNote(gc, colour, 13, 8);
              }),
              "Open one of the scores that come with Rastralo", later(m_commands.openDemo));
    addButton(score, "Save", stockIcon(wxART_FILE_SAVE), "Save the score (Ctrl+S)",
              later(m_commands.save));
    addButton(score, "Save as", stockIcon(wxART_FILE_SAVE_AS),
              "Save the score under another name (Ctrl+Shift+S)", later(m_commands.saveAs));
    if (m_commands.exportPdf)
        addButton(score, "Export", drawIcon([](wxGraphicsContext& gc, const wxColour& colour) {
                      drawText(gc, colour, "PDF", 15, false);
                  }),
                  "Export as PDF (Ctrl+E)", later(m_commands.exportPdf));
    addButton(score, "Print", stockIcon(wxART_PRINT), "Print the score (Ctrl+P)",
              later(m_commands.print));

    const Icon paper = pageIcon();
    auto* layout = addGroup(page, "Page", paper);
    addButton(layout, "Page setup", paper, "Choose the paper size", later(m_commands.pageSetup));
    addButton(layout, "Title and text", drawIcon([](wxGraphicsContext& gc, const wxColour& colour) {
                  drawText(gc, colour, "T", 28, false);
              }),
              "Title, composer and other text above the music (Ctrl+T)",
              later(m_commands.editHeading));

    const Icon quit = stockIcon(wxART_QUIT);
    auto* program = addGroup(page, "Program", quit);
    addButton(program, "Help", stockIcon(wxART_HELP), "How to use Rastralo (F1)",
              later(m_commands.help));
    addButton(program, "About", stockIcon(wxART_INFORMATION), "Version and licences",
              later(m_commands.about));
    addButton(program, "Quit", quit, "Quit Rastralo (Ctrl+Q)", later(m_commands.quit));
}

Ribbon::Icon Ribbon::pageIcon() const
{
    return drawIcon([](wxGraphicsContext& gc, const wxColour& colour) {
        glyphs::setColour(gc, colour, 10);
        gc.SetBrush(*wxTRANSPARENT_BRUSH);
        gc.DrawRectangle(7, 3, 18, 26);
        for (const double y : {9.0, 16.0, 23.0})
            gc.StrokeLine(11, y, 21, y);
    });
}

void Ribbon::createViewPage()
{
    auto* page = new wxRibbonPage(this, wxID_ANY, "View");
    addPianoGroup(page);
    addZoomGroup(page);
}

void Ribbon::addPianoGroup(wxRibbonPage* page)
{
    const Icon piano = drawIcon([](wxGraphicsContext& gc, const wxColour& colour) {
        glyphs::setColour(gc, colour, 10);
        for (const double x : {11.0, 21.0})
        {
            gc.DrawRectangle(x - 2.5, 6, 5, 12);
            gc.StrokeLine(x, 18, x, 26);
        }
        gc.SetBrush(*wxTRANSPARENT_BRUSH);
        gc.DrawRectangle(2, 6, 28, 20);
    });
    auto* group = addGroup(page, "Piano", piano);
    addButton(group, "Show piano", piano, "Show the piano",
              [this] { CallAfter(m_commands.togglePiano); }, m_commands.isPianoShown);

    // Draws the outline of a white key.
    const auto drawKey = [](wxGraphicsContext& gc, const wxColour& colour) {
        glyphs::setColour(gc, colour, 10);
        gc.SetBrush(*wxTRANSPARENT_BRUSH);
        gc.DrawRectangle(3, 2, 26, 28);
    };
    const auto addSwitch = [&](const wxString& label, const Icon& icon, const wxString& tip,
                               bool PianoSettings::*setting) {
        addButton(group, label, icon, tip,
                  [this, setting] {
                      PianoSettings settings = m_commands.pianoSettings();
                      settings.*setting = !(settings.*setting);
                      m_commands.setPianoSettings(settings);
                  },
                  [this, setting] { return m_commands.pianoSettings().*setting; },
                  m_commands.isPianoShown);
    };
    addSwitch("88 keys", drawIcon([](wxGraphicsContext& gc, const wxColour& colour) {
                  drawText(gc, colour, "88", 24, false);
              }),
              "Show all 88 keys, from A0 to C8.\n"
              "They keep their size; move with the scrollbar or the mouse wheel",
              &PianoSettings::allKeys);
    addSwitch("Key names", drawIcon([=](wxGraphicsContext& gc, const wxColour& colour) {
                  drawKey(gc, colour);
                  drawText(gc, colour, "E5", 17, false);
              }),
              "Write the name of its note on each piano key", &PianoSettings::names);
    addSwitch("Key notes", drawIcon([=](wxGraphicsContext& gc, const wxColour& colour) {
                  drawKey(gc, colour);
                  constexpr double sp = 4;
                  gc.SetPen(wxPen(colour, 1));
                  for (int line = -2; line <= 2; ++line)
                      gc.StrokeLine(6, kMiddle + line * sp, 26, kMiddle + line * sp);
                  glyphs::setColour(gc, colour, sp);
                  glyphs::noteHead(gc, kMiddle, kMiddle - sp / 2, 1.3 * sp, 4);
              }),
              "Show its note on a staff on each piano key.\n"
              "Needs some space: make the piano higher if the notes do not appear",
              &PianoSettings::notes);
}

void Ribbon::addZoomGroup(wxRibbonPage* page)
{
    const auto magnifier = [this](bool larger) {
        return drawIcon([larger](wxGraphicsContext& gc, const wxColour& colour) {
            gc.SetPen(wxPen(colour, 2));
            gc.SetBrush(*wxTRANSPARENT_BRUSH);
            gc.DrawEllipse(4, 4, 18, 18);
            gc.StrokeLine(9, 13, 17, 13);
            if (larger)
                gc.StrokeLine(13, 9, 13, 17);
            gc.SetPen(wxPen(colour, 4));
            gc.StrokeLine(20.5, 20.5, 27, 27);
        });
    };
    const Icon larger = magnifier(true);
    auto* group = addGroup(page, "Zoom", larger);
    addButton(group, "Larger", larger, "Zoom in (Ctrl+Plus, or Ctrl and the mouse wheel)",
              [this] { m_commands.zoomBy(1); }, {},
              [this] { return m_commands.zoomPercent() < Zoom::kMax; });
    addButton(group, "Smaller", magnifier(false),
              "Zoom out (Ctrl+Minus, or Ctrl and the mouse wheel)",
              [this] { m_commands.zoomBy(-1); }, {},
              [this] { return m_commands.zoomPercent() > Zoom::kMin; });
    addButton(group, "100 %", drawIcon([](wxGraphicsContext& gc, const wxColour& colour) {
                  drawText(gc, colour, "1:1", 17, false);
              }),
              "Show the page at its size on paper (Ctrl+0)",
              [this] { m_commands.setZoom({Zoom::Mode::Percent, 100}); },
              [this] {
                  const Zoom zoom = m_commands.zoom();
                  return zoom.mode == Zoom::Mode::Percent && zoom.percent == 100;
              });
    const Icon width = drawIcon([](wxGraphicsContext& gc, const wxColour& colour) {
        glyphs::setColour(gc, colour, 10);
        gc.SetBrush(*wxTRANSPARENT_BRUSH);
        gc.DrawRectangle(4, 3, 24, 26);
        gc.StrokeLine(8, 16, 24, 16);
        for (const double side : {-1.0, 1.0})
        {
            gc.StrokeLine(16 + side * 8, 16, 16 + side * 4, 12);
            gc.StrokeLine(16 + side * 8, 16, 16 + side * 4, 20);
        }
    });
    const auto addFit = [&](Zoom::Mode mode, const wxString& label, const Icon& icon,
                            const wxString& tip) {
        addButton(group, label, icon, tip, [this, mode] { m_commands.setZoom({mode}); },
                  [this, mode] { return m_commands.zoom().mode == mode; });
    };
    addFit(Zoom::Mode::PageWidth, "Page width", width, "Fit the width of the page to the window");
    addFit(Zoom::Mode::WholePage, "Whole page", pageIcon(), "Fit the whole page into the window");
}

void Ribbon::createNotesPage()
{
    auto* page = new wxRibbonPage(this, wxID_ANY, "Notes");

    const auto noteIcon = [this](int denominator) {
        return drawIcon([=](wxGraphicsContext& gc, const wxColour& colour) {
            drawNote(gc, colour, denominator >= 8 ? 12 : kMiddle, denominator);
        });
    };
    auto* values = addGroup(page, "Note value", noteIcon(4));
    const struct
    {
        int denominator;
        const char* label;
        const char* tip;
    } notes[] = {{1, "Whole", "Whole notes (Ctrl+1)"},
                 {2, "Half", "Half notes (Ctrl+2)"},
                 {4, "Quarter", "Quarter notes (Ctrl+3)"},
                 {8, "Eighth", "Eighth notes (Ctrl+4)"},
                 {16, "16th", "Sixteenth notes (Ctrl+5)"},
                 {32, "32nd", "Thirty-second notes (Ctrl+6)"}};
    for (const auto& note : notes)
        addButton(values, note.label, noteIcon(note.denominator), note.tip,
                  [this, d = note.denominator] {
                      changeInput([d](Editor::Input& input) { input.value.denominator = d; });
                  },
                  [this, d = note.denominator] { return m_editor.input().value.denominator == d; });
    addButton(values, "Dotted", drawIcon([](wxGraphicsContext& gc, const wxColour& colour) {
                  drawNote(gc, colour, 13, 4);
                  glyphs::dot(gc, 23, 26, 6.5);
              }),
              "Dotted notes and rests (Ctrl+.)",
              [this] {
                  changeInput([](Editor::Input& input) { input.value.dotted = !input.value.dotted; });
              },
              [this] { return m_editor.input().value.dotted; });
    addButton(values, "Triplet", drawIcon([](wxGraphicsContext& gc, const wxColour& colour) {
                  constexpr double sp = 5;
                  for (const double x : {5.0, 14.5, 24.0})
                  {
                      glyphs::setColour(gc, colour, sp);
                      glyphs::noteHead(gc, x, 27, sp, 4);
                      glyphs::stem(gc, x, 27, 12, sp, true, 4);
                  }
                  gc.SetPen(*wxTRANSPARENT_PEN);
                  gc.SetBrush(wxBrush(colour));
                  const double left = glyphs::stemX(5, sp, true);
                  gc.DrawRectangle(left - 0.5, 12, glyphs::stemX(24, sp, true) - left + 1, 3);
                  gc.SetFont(wxFont(wxFontInfo(wxSize(0, 11)).Family(wxFONTFAMILY_ROMAN).Bold()),
                             colour);
                  double width = 0, height = 0;
                  gc.GetTextExtent("3", &width, &height);
                  gc.DrawText("3", 18 - width / 2, 11 - height);
              }),
              "Triplets: three notes in the time of two (Ctrl+G)\n"
              "The first note starts a triplet, and the next notes fill it.",
              [this] { changeInput([](Editor::Input& input) { input.toggleTriplet(); }); },
              [this] { return m_editor.input().value.triplet != 0; });
    addButton(values, "Chord", drawIcon([](wxGraphicsContext& gc, const wxColour& colour) {
                  drawNote(gc, colour, kMiddle, 4);
                  glyphs::noteHead(gc, kMiddle, 19.5, 6.5, 4);
                  glyphs::noteHead(gc, kMiddle, 13, 6.5, 4);
              }),
              "Notes are added to or removed from the current one (Ctrl+H)",
              [this] { changeInput([](Editor::Input& input) { input.chord = !input.chord; }); },
              [this] { return m_editor.input().chord; });

    // A note with an arrow next to it.
    const auto moveIcon = [this](bool up) {
        return drawIcon([=](wxGraphicsContext& gc, const wxColour& colour) {
            drawNote(gc, colour, 10, 4);
            const double tip = up ? 7 : 25;
            const double back = up ? 6 : -6;
            glyphs::setColour(gc, colour, 14);
            gc.StrokeLine(24, 32 - tip, 24, tip);
            gc.StrokeLine(24, tip, 19.5, tip + back);
            gc.StrokeLine(24, tip, 28.5, tip + back);
        });
    };
    const Icon changeIcon = drawIcon([](wxGraphicsContext& gc, const wxColour& colour) {
        drawNote(gc, colour, 9, 4);
        // A pencil
        glyphs::setColour(gc, colour, 10);
        wxGraphicsPath pencil = gc.CreatePath();
        pencil.MoveToPoint(16, 26);
        pencil.AddLineToPoint(17.5, 20);
        pencil.AddLineToPoint(26, 9);
        pencil.AddLineToPoint(30, 12);
        pencil.AddLineToPoint(21.5, 23);
        pencil.CloseSubpath();
        gc.FillPath(pencil);
    });
    const auto hasNotes = [this] { return m_editor.canTranspose(); };
    auto* selected = addGroup(page, "Selected note", changeIcon);
    addButton(selected, "Change", changeIcon,
              "Keys and note values change the selected note instead of adding one (Ctrl+M)",
              [this] { changeInput([](Editor::Input& input) { input.change = !input.change; }); },
              [this] { return m_editor.input().change; });
    addButton(selected, "Higher", moveIcon(true),
              "Move the selected or just entered notes up by a semitone (Up)\n"
              "Ctrl+Up moves them by an octave",
              [this] { m_commands.transpose(1); }, {}, hasNotes);
    addButton(selected, "Lower", moveIcon(false),
              "Move the selected or just entered notes down by a semitone (Down)\n"
              "Ctrl+Down moves them by an octave",
              [this] { m_commands.transpose(-1); }, {}, hasNotes);

    const auto restIcon = [this](int denominator) {
        return drawIcon([=](wxGraphicsContext& gc, const wxColour& colour) {
            drawRest(gc, colour, denominator);
        });
    };
    auto* rests = addGroup(page, "Insert rest", restIcon(4));
    const std::pair<int, const char*> restNames[] = {
        {1, "Whole"}, {2, "Half"}, {4, "Quarter"}, {8, "Eighth"}, {16, "16th"}};
    for (const auto& [denominator, name] : restNames)
        addButton(rests, name, restIcon(denominator),
                  wxString(name)
                      + " rest (dotted if \"Dotted\" is on)\nCtrl+R inserts a rest as long as "
                        "the selected note value",
                  [this, d = denominator] {
                      const NoteValue value = m_editor.input().value;
                      m_editor.insertRest({d, value.dotted, value.triplet});
                  });

    const auto accidentalIcon = [this](int alter) {
        return drawIcon([=](wxGraphicsContext& gc, const wxColour& colour) {
            glyphs::setColour(gc, colour, 8);
            glyphs::accidental(gc, kMiddle, kMiddle, 8, alter);
        });
    };
    auto* blackKeys = addGroup(page, "Black keys as", accidentalIcon(1));
    for (const bool flats : {false, true})
        addButton(blackKeys, flats ? "Flats" : "Sharps", accidentalIcon(flats ? -1 : 1),
                  flats ? "Write black keys outside of the key signature as flats"
                        : "Write black keys outside of the key signature as sharps",
                  [this, flats] {
                      changeInput([flats](Editor::Input& input) { input.preferFlats = flats; });
                  },
                  [this, flats] { return m_editor.input().preferFlats == flats; });
}

void Ribbon::createEditPage()
{
    auto* page = new wxRibbonPage(this, wxID_ANY, "Edit");
    const auto hasSelection = [this] { return m_editor.selection().has_value(); };

    const Icon undo = stockIcon(wxART_UNDO);
    auto* edit = addGroup(page, "Edit", undo);
    addButton(edit, "Undo", undo, "Undo (Ctrl+Z)", [this] { m_editor.undo(); }, {},
              [this] { return m_editor.canUndo(); });
    addButton(edit, "Redo", stockIcon(wxART_REDO), "Redo (Ctrl+Y)", [this] { m_editor.redo(); },
              {}, [this] { return m_editor.canRedo(); });
    addButton(edit, "Delete", stockIcon(wxART_DELETE),
              "Turn the current note into a rest, or remove the current rest (Backspace)",
              [this] { m_editor.deleteCurrent(); }, {},
              [this] { return m_editor.cursor() > 0; });

    const Icon copyIcon = stockIcon(wxART_COPY);
    auto* clipboard = addGroup(page, "Clipboard", copyIcon);
    addButton(clipboard, "Cut", stockIcon(wxART_CUT),
              "Copy the selected notes and turn them into rests (Ctrl+X)", m_commands.cut, {},
              hasSelection);
    addButton(clipboard, "Copy", copyIcon, "Copy the selected notes (Ctrl+C)", m_commands.copy,
              {}, hasSelection);
    addButton(clipboard, "Paste", stockIcon(wxART_PASTE),
              "Put the copied notes at the selection or the cursor (Ctrl+V).\n"
              "They replace what is there",
              m_commands.paste, {}, [this] { return m_editor.canPaste(); });

    // Notes within a frame
    const Icon all = drawIcon([](wxGraphicsContext& gc, const wxColour& colour) {
        drawNote(gc, colour, 10, 4);
        drawNote(gc, colour, 21, 4);
        gc.SetPen(wxPen(colour, 1, wxPENSTYLE_SHORT_DASH));
        gc.SetBrush(*wxTRANSPARENT_BRUSH);
        gc.DrawRectangle(1, 1, 29, 30);
    });
    addButton(addGroup(page, "Selection", all), "Select all", all,
              "Select all voices from start to end (Ctrl+A)", m_commands.selectAll);
}

void Ribbon::createScorePage()
{
    auto* page = new wxRibbonPage(this, wxID_ANY, "Score");
    const auto voiceCount = [this] { return static_cast<int>(m_editor.score().voices.size()); };
    const auto shownCount = [this] {
        return static_cast<int>(shownVoices(m_editor.score()).size());
    };
    auto* voices = addGroup(page, "Voices", stockIcon(wxART_PLUS));
    addButton(voices, "Edit voices", drawIcon([](wxGraphicsContext& gc, const wxColour& colour) {
                  drawText(gc, colour, "Vl.", 20, false);
              }),
              "Add, remove, reorder and name the voices, and choose their instruments\n"
              "and which ones are shown",
              [this] { CallAfter(m_commands.editVoices); });
    // Two notes on one staff, with their stems in different directions
    addButton(voices, "Second voice", drawIcon([](wxGraphicsContext& gc, const wxColour& colour) {
                  constexpr double sp = 5;
                  gc.SetPen(wxPen(colour, 1));
                  for (int line = 0; line < 5; ++line)
                      gc.StrokeLine(2, 6 + line * sp, 30, 6 + line * sp);
                  glyphs::setColour(gc, colour, sp);
                  glyphs::noteHead(gc, 16, 13.5, sp, 4);
                  glyphs::stem(gc, 16, 13.5, 1, sp, true, 4);
                  glyphs::noteHead(gc, 16, 21, sp, 4);
                  glyphs::stem(gc, 16, 21, 31, sp, false, 4);
              }),
              "Add a voice on the same staff as the selected one, from this bar on.\n"
              "The stems of the upper voice go up, those of the lower one down",
              [this] { m_editor.addSecondVoice(); }, {},
              [this] { return m_editor.canAddSecondVoice(); });

    // One or several staves, seen from afar
    const auto stavesIcon = [this](int count) {
        return drawIcon([count](wxGraphicsContext& gc, const wxColour& colour) {
            gc.SetPen(wxPen(colour, 1));
            for (int staff = 0; staff < count; ++staff)
                for (int line = 0; line < 4; ++line)
                {
                    const double y = kMiddle + (staff - (count - 1) / 2.0) * 11 + line * 2 - 3;
                    gc.StrokeLine(3, y, 29, y);
                }
        });
    };
    auto* show = addGroup(page, "Show", stavesIcon(3));
    addButton(show, "All", stavesIcon(3), "Show all voices", [this] { m_editor.showAllVoices(); },
              {}, [=] { return shownCount() < voiceCount(); });
    addButton(show, "Only this one", stavesIcon(1),
              "Hide all voices but the selected one, for example to print its sheet",
              [this] { m_editor.showOnlyActiveVoice(); }, {}, [=] { return shownCount() > 1; });
    addButton(show, "Join rests", drawIcon([](wxGraphicsContext& gc, const wxColour& colour) {
                  glyphs::joinedRest(gc, 3, 29, 32, 4.5, 8, colour);
              }),
              "Write several bars of rest as one with their number.\n"
              "Only if some voices are hidden",
              [this] { m_editor.setJoinsRests(!m_editor.score().joinsRests); },
              [this] { return m_editor.score().joinsRests; },
              [=] { return shownCount() < voiceCount(); });

    addExtentGroup(page);
    addClefGroup(page);
    addKeyGroup(page);
    addTimeGroup(page);
    addUpbeatGroup(page);
    addTempoGroup(page);
}

void Ribbon::addExtentGroup(wxRibbonPage* page)
{
    // A barline, and an arrow that leads on from there
    const Icon icon = drawIcon([](wxGraphicsContext& gc, const wxColour& colour) {
        constexpr double lineSpace = 14; // decides how thick the lines are
        constexpr double margin = 5;     // around the whole icon
        constexpr double gap = 4;        // between the barline and the arrow
        constexpr double headSize = 6;   // of the arrow, in both directions
        constexpr double tip = kIconSize - margin;
        glyphs::setColour(gc, colour, lineSpace);
        gc.StrokeLine(margin, margin, margin, kIconSize - margin);
        gc.StrokeLine(margin + gap, kMiddle, tip, kMiddle);
        for (const double side : {-headSize, headSize})
            gc.StrokeLine(tip - headSize, kMiddle + side, tip, kMiddle);
    });
    addButton(addGroup(page, "Clef, key and time", icon), "From here on", icon,
              "Switched on: the clef, key or time that you choose next starts here, and applies up "
              "to the next change.\nA key or time starts with the bar, a clef at the selected "
              "note or the cursor.\n"
              "Switched off: it replaces the present one, wherever that applies",
              [this] { m_startsHere = !m_startsHere; }, [this] { return m_startsHere; });
}

void Ribbon::addClefGroup(wxRibbonPage* page)
{
    const auto clefIcon = [this](Clef clef) {
        return drawIcon([=](wxGraphicsContext& gc, const wxColour& colour) {
            constexpr double sp = 4;
            glyphs::setColour(gc, colour, sp);
            glyphs::clef(gc, kMiddle, kMiddle + 2 * sp, sp, clef);
        });
    };
    auto* clefs = addGroup(page, "Clef", clefIcon(Clef::Treble));
    for (const Clef clef : {Clef::Treble, Clef::Bass})
        addButton(clefs, clef == Clef::Treble ? "Treble" : "Bass", clefIcon(clef),
                  "Clef of the selected voice.\nTo change it within the piece, switch on "
                  "\"From here on\" first",
                  [this, clef] { m_editor.setClef(clef, extent()); },
                  [this, clef] {
                      const Voice& voice = m_editor.score().voices[m_editor.voice()];
                      return voice.clefAt(m_editor.changeTime()) == clef;
                  });
}

void Ribbon::addTimeGroup(wxRibbonPage* page)
{
    const auto timeIcon = [this](TimeSignature time) {
        return drawIcon([=](wxGraphicsContext& gc, const wxColour& colour) {
            constexpr double sp = 6;
            glyphs::timeSignature(gc, kMiddle, kMiddle + 2 * sp, sp, time, colour);
        });
    };
    // Loaded files may use other times; then none of these is checked.
    auto* times = addGroup(page, "Time", timeIcon(kTimes[0]));
    for (const TimeSignature& time : kTimes)
        addButton(times, "", timeIcon(time),
                  "Time signature of all voices.\nTo change it within the piece, switch on "
                  "\"From here on\" first",
                  [this, time] { m_editor.setTimeSignature(time, extent()); },
                  [this, time] {
                      return m_editor.score().timeAt(m_editor.changeMeasure()) == time;
                  });
}

void Ribbon::addVoiceVolumeGroups(wxRibbonPage* page)
{
    // Bars of different heights, one for each voice
    const auto barsIcon = [this](std::initializer_list<double> heights) {
        return drawIcon([bars = std::vector<double>(heights)](wxGraphicsContext& gc,
                                                              const wxColour& colour) {
            glyphs::setColour(gc, colour, 10);
            double x = 5;
            for (const double height : bars)
            {
                gc.DrawRectangle(x, 28 - height, 5, height);
                x += 8;
            }
        });
    };
    const Icon focus = barsIcon({8, 24, 8});
    auto* panel = new wxRibbonPanel(page, wxID_ANY, "Volume of this voice", focus.normal);
    m_voiceVolume = newSlider(panel, kFullVolume, 0, kFullVolume);
    m_voiceVolume->SetToolTip("Volume of the selected voice when the score is played");
    m_voiceVolume->Bind(wxEVT_SLIDER,
                        [this](wxCommandEvent& event) { m_editor.setVolume(event.GetInt()); });
    m_voiceVolumeText = newValueText(panel, "100 %");
    auto* row = new wxBoxSizer(wxHORIZONTAL);
    row->Add(m_voiceVolume, 0, wxALIGN_CENTRE_VERTICAL | wxALL, FromDIP(6));
    row->Add(m_voiceVolumeText, 0, wxALIGN_CENTRE_VERTICAL | wxRIGHT, FromDIP(6));
    panel->SetSizer(row);

    auto* volumes = addGroup(page, "Volumes", focus);
    addButton(volumes, "Edit volumes", barsIcon({12, 24, 18}), "Set the volume of each voice",
              [this] { CallAfter(m_commands.editVolumes); });
    addButton(volumes, "Focus", focus,
              "Play the selected voice at full volume, and all others softer",
              [this] { m_editor.focusActiveVoice(); }, {},
              [this] { return m_editor.score().voices.size() > 1; });
    addButton(volumes, "All full", barsIcon({24, 24, 24}), "Play all voices at full volume",
              [this] { m_editor.resetVolumes(); }, {}, [this] {
                  const std::vector<Voice>& voices = m_editor.score().voices;
                  return std::any_of(voices.begin(), voices.end(), [](const Voice& voice) {
                      return voice.entry.volume != kFullVolume;
                  });
              });
}

void Ribbon::createMarkingsPage()
{
    auto* page = new wxRibbonPage(this, wxID_ANY, "Markings");
    const auto hasSelection = [this] { return selectedEvent() != nullptr; };

    const auto dynamicIcon = [this](Dynamic dynamic) {
        return drawIcon([=](wxGraphicsContext& gc, const wxColour& colour) {
            drawText(gc, colour, dynamicName(dynamic), 20, true);
        });
    };
    auto* loudness = addGroup(page, "Loudness", dynamicIcon(Dynamic::F));
    for (const Dynamic dynamic : kDynamics)
        addButton(loudness, "", dynamicIcon(dynamic),
                  "Loudness from the selected note on; click again to remove it",
                  [this, dynamic] { m_editor.toggleDynamic(dynamic); },
                  [this, dynamic] {
                      const Event* event = selectedEvent();
                      return event && event->dynamic == dynamic;
                  },
                  hasSelection);

    const auto hairpinIcon = [this](Hairpin hairpin) {
        return drawIcon([=](wxGraphicsContext& gc, const wxColour& colour) {
            const bool louder = hairpin == Hairpin::Crescendo;
            glyphs::setColour(gc, colour, 8);
            glyphs::hairpin(gc, 3, 29, kMiddle, louder ? 0 : 6, louder ? 6 : 0, 8);
        });
    };
    auto* hairpins = addGroup(page, "Gradual change", hairpinIcon(Hairpin::Crescendo));
    for (const Hairpin hairpin : {Hairpin::Crescendo, Hairpin::Diminuendo})
    {
        const bool louder = hairpin == Hairpin::Crescendo;
        addButton(hairpins, louder ? "Louder" : "Softer", hairpinIcon(hairpin),
                  wxString(louder ? "Crescendo: the selected notes get louder"
                                  : "Decrescendo: the selected notes get softer")
                      + "\nSelect several notes with a frame, Shift+click or Ctrl+click",
                  [this, hairpin] { m_editor.toggleHairpin(hairpin); },
                  [this, hairpin] {
                      const Event* event = selectedEvent();
                      return event && event->hairpin == hairpin;
                  },
                  hasSelection);
    }

    // Two notes with an arc below
    const auto arcIcon = [this](double secondHead) {
        return drawIcon([=](wxGraphicsContext& gc, const wxColour& colour) {
            glyphs::setColour(gc, colour, 14);
            glyphs::noteHead(gc, 7, 14, 6.5, 4);
            glyphs::noteHead(gc, 25, secondHead, 6.5, 4);
            wxGraphicsPath arc = gc.CreatePath();
            arc.MoveToPoint(7, 21);
            arc.AddCurveToPoint(11, 29, 21, 29, 25, 21);
            gc.StrokePath(arc);
        });
    };
    auto* joins = addGroup(page, "Joined notes", arcIcon(14));
    addButton(joins, "Tie", arcIcon(14),
              "Tie selected notes of the same pitch, which then sound as one (Ctrl+L).\n"
              "A single note is tied to the next one",
              [this] { m_editor.toggleTie(); }, [this] { return m_editor.isTied(); },
              [this] { return m_editor.canTie(); });
    addButton(joins, "Slur", arcIcon(7),
              "Slur from the first to the last selected note (Ctrl+B)",
              [this] { m_editor.toggleSlur(); }, [this] { return m_editor.isSlurred(); },
              [this] { return m_editor.canSlur(); });

    const Icon segno = drawIcon([](wxGraphicsContext& gc, const wxColour& colour) {
        glyphs::setColour(gc, colour, 9);
        glyphs::segno(gc, kMiddle, kMiddle, 9);
    });
    const Icon coda = drawIcon([](wxGraphicsContext& gc, const wxColour& colour) {
        glyphs::setColour(gc, colour, 9);
        glyphs::coda(gc, kMiddle, kMiddle, 9);
    });
    const auto jumpIcon = [this](const wxString& text) {
        return drawIcon([=](wxGraphicsContext& gc, const wxColour& colour) {
            drawText(gc, colour, text, 16, false);
        });
    };
    // The barline of a repeat, with a part of the staff
    const auto repeatIcon = [this](bool isStart) {
        return drawIcon([=](wxGraphicsContext& gc, const wxColour& colour) {
            constexpr double sp = 6;
            constexpr double bottom = kMiddle + 2 * sp;
            const double x = isStart ? 10 : 22;
            glyphs::setColour(gc, colour, sp / 2);
            for (int line = 0; line < 5; ++line)
                gc.StrokeLine(isStart ? x : 2, bottom - line * sp, isStart ? 30 : x,
                              bottom - line * sp);
            glyphs::setColour(gc, colour, sp);
            glyphs::repeatLines(gc, x, bottom - 4 * sp, bottom, sp, isStart);
            glyphs::repeatDots(gc, x, bottom, sp, isStart);
        });
    };
    // The bracket of an ending
    const auto endingIcon = [this](Mark mark) {
        return drawIcon([=](wxGraphicsContext& gc, const wxColour& colour) {
            glyphs::setColour(gc, colour, 12);
            gc.StrokeLine(3, 5, 29, 5);
            gc.StrokeLine(3, 5, 3, 27);
            if (mark == Mark::FirstEnding)
                gc.StrokeLine(29, 5, 29, 27);
            drawText(gc, colour, markText(mark), 16, false);
        });
    };
    const struct
    {
        Mark mark;
        wxString label;
        Icon icon;
        const char* tip;
    } marks[] = {
        {Mark::RepeatStart, "Repeat from", repeatIcon(true),
         "Start of a repeat, at the start of this bar.\n"
         "Without it, the music repeats from the beginning or the previous repeat"},
        {Mark::RepeatEnd, "Repeat to", repeatIcon(false),
         "End of a repeat, at the end of this bar: play it once more from its start"},
        {Mark::FirstEnding, "1st ending", endingIcon(Mark::FirstEnding),
         "First ending: the bars with selected notes are only played the first time.\n"
         "Put the end of the repeat at its last bar"},
        {Mark::SecondEnding, "2nd ending", endingIcon(Mark::SecondEnding),
         "Second ending: the bars with selected notes are played the second time,\n"
         "instead of the first ending"},
        {Mark::Segno, "Segno", segno, "Segno: \"D.S.\" jumps back to the start of this bar"},
        {Mark::Coda, "Coda", coda, "Coda: \"To Coda\" jumps to the start of this bar"},
        {Mark::ToCoda, markText(Mark::ToCoda), jumpIcon("To"),
         "At the end of this bar, go to the coda when repeating"},
        {Mark::DalSegnoAlCoda, markText(Mark::DalSegnoAlCoda), jumpIcon("D.S."),
         "At the end of this bar, repeat from the segno, then go to the coda"},
        {Mark::DaCapoAlCoda, markText(Mark::DaCapoAlCoda), jumpIcon("D.C."),
         "At the end of this bar, repeat from the beginning, then go to the coda"}};
    const Icon fermata = drawIcon([](wxGraphicsContext& gc, const wxColour& colour) {
        glyphs::setColour(gc, colour, 10);
        glyphs::fermata(gc, kMiddle, 23, 10);
    });
    auto* jumps = addGroup(page, "Repeats and jumps", segno);
    for (const auto& entry : marks)
        addButton(jumps, entry.label, entry.icon, entry.tip,
                  [this, mark = entry.mark] { m_editor.toggleMark(mark); },
                  [this, mark = entry.mark] {
                      const auto& all = m_editor.score().marks;
                      const auto here = all.find(m_editor.currentMeasure());
                      return here != all.end() && here->second.count(mark) > 0;
                  });

    auto* above = addGroup(page, "Above the staff", fermata);
    addButton(above, "Fermata", fermata,
              "Hold the selected notes or rests longer; all voices wait (Ctrl+F)",
              [this] { m_editor.toggleFermata(); },
              [this] {
                  const Event* event = selectedEvent();
                  return event && event->hasFermata;
              },
              hasSelection);
    addButton(above, "Text", drawIcon([](wxGraphicsContext& gc, const wxColour& colour) {
                  drawText(gc, colour, "abc", 18, true);
              }),
              "Text above the selected note, rest or sign.\n"
              "To change it later, double-click it on the page",
              [this] { CallAfter(m_commands.editText); }, {},
              [this] { return m_editor.canHaveText(); });
    const auto lyricsIcon = drawIcon([](wxGraphicsContext& gc, const wxColour& colour) {
        constexpr double sp = 7;
        glyphs::setColour(gc, colour, sp);
        glyphs::noteHead(gc, kMiddle, 12, sp, 4);
        drawText(gc, colour, "la", 15, true);
    });
    addButton(addGroup(page, "Song", lyricsIcon), "Lyrics", lyricsIcon,
              "Text to sing below the notes of the selected voice, in several verses (Ctrl+K).\n"
              "To change it later, double-click it on the page",
              [this] { CallAfter(m_commands.editLyrics); }, {},
              [this] { return !sungNotes(m_editor.events()).empty(); });

    // Each sign above a note head
    const auto articulationIcon = [this](Articulation articulation) {
        return drawIcon([=](wxGraphicsContext& gc, const wxColour& colour) {
            constexpr double sp = 10;
            glyphs::setColour(gc, colour, sp);
            glyphs::noteHead(gc, kMiddle, 24, sp, 4);
            glyphs::articulation(gc, articulation, kMiddle, 10, 1.3 * sp, true);
        });
    };
    const struct
    {
        Articulation articulation;
        const char* label;
        const char* tip;
    } articulations[] = {
        {Articulation::Staccato, "Staccato", "Play the selected notes short, about half as long"},
        {Articulation::Staccatissimo, "Very short",
         "Staccatissimo: play the selected notes very short, about a quarter as long"},
        {Articulation::Tenuto, "Tenuto",
         "Hold the selected notes for their full length, with a slight stress.\n"
         "Together with staccato: about three quarters as long"},
        {Articulation::Accent, "Accent", "Play the selected notes louder than the others"},
        {Articulation::Marcato, "Marcato", "Play the selected notes much louder than the others"}};
    auto* articulation = addGroup(page, "Articulation", articulationIcon(Articulation::Accent));
    for (const auto& entry : articulations)
        addButton(articulation, entry.label, articulationIcon(entry.articulation), entry.tip,
                  [this, sign = entry.articulation] { m_editor.toggleArticulation(sign); },
                  [this, sign = entry.articulation] { return m_editor.hasArticulation(sign); },
                  [this] { return m_editor.canHaveArticulations(); });
}

void Ribbon::createSoundPage()
{
    auto* page = new wxRibbonPage(this, wxID_ANY, "Sound");

    // A bar to start at, and the triangle for playing.
    const auto playIcon = [this](bool fromStart) {
        return drawIcon([=](wxGraphicsContext& gc, const wxColour& colour) {
            glyphs::setColour(gc, colour, 10);
            if (fromStart)
                gc.DrawRectangle(5, 6, 3, 20);
            wxGraphicsPath triangle = gc.CreatePath();
            triangle.MoveToPoint(11, 6);
            triangle.AddLineToPoint(27, kMiddle);
            triangle.AddLineToPoint(11, 26);
            triangle.CloseSubpath();
            gc.FillPath(triangle);
        });
    };
    const auto hasSound = [this] { return m_commands.hasSound; };
    const wxString noSound = "No audio device or piano sound found";
    const Icon play = playIcon(false);
    auto* playback = addGroup(page, "Playback", play);
    playback->setDisabledTip(addButton(playback, "Play from start", playIcon(true),
                                       "Play the score from the beginning",
                                       m_commands.playFromStart, {}, hasSound),
                             noSound);
    playback->setDisabledTip(addButton(playback, "Play from here", play,
                                       "Play from the selected note on (Space)",
                                       m_commands.playFromHere, {}, hasSound),
                             noSound);
    addButton(playback, "Stop", drawIcon([](wxGraphicsContext& gc, const wxColour& colour) {
                  glyphs::setColour(gc, colour, 10);
                  gc.DrawRectangle(8, 8, 16, 16);
              }),
              "Stop playing (Space)", m_commands.stopPlaying, {}, m_commands.isPlaying);

    const Icon speaker = drawIcon([](wxGraphicsContext& gc, const wxColour& colour) {
        glyphs::setColour(gc, colour, 14);
        wxGraphicsPath box = gc.CreatePath();
        box.MoveToPoint(4, 12);
        box.AddLineToPoint(9, 12);
        box.AddLineToPoint(16, 5);
        box.AddLineToPoint(16, 27);
        box.AddLineToPoint(9, 20);
        box.AddLineToPoint(4, 20);
        box.CloseSubpath();
        gc.FillPath(box);
        for (const double radius : {5.0, 10.0})
        {
            wxGraphicsPath wave = gc.CreatePath();
            wave.AddArc(17, kMiddle, radius, -0.9, 0.9, true);
            gc.StrokePath(wave);
        }
    });
    addVolumeGroup(page, speaker);
    addVoiceVolumeGroups(page);

    // Switches one of the settings.
    const auto addSwitch = [&](ButtonBar* bar, const wxString& label, const Icon& icon,
                               const wxString& tip, bool SoundSettings::*setting) {
        const int id = addButton(bar, label, icon, tip,
                                 [this, setting] {
                                     m_sound.*setting = !(m_sound.*setting);
                                     m_commands.changeSound(m_sound);
                                 },
                                 [this, setting] { return m_sound.*setting; }, hasSound);
        bar->setDisabledTip(id, noSound);
    };
    auto* input = addGroup(page, "Play single notes", speaker);
    addSwitch(input, "When entered", drawIcon([](wxGraphicsContext& gc, const wxColour& colour) {
                  drawNote(gc, colour, 11, 4);
                  gc.StrokeLine(20, 12, 28, 12); // plus
                  gc.StrokeLine(24, 8, 24, 16);
              }),
              "Play notes and chords when they are entered", &SoundSettings::onEntry);
    addSwitch(input, "When selected", drawIcon([](wxGraphicsContext& gc, const wxColour& colour) {
                  drawNote(gc, colour, kMiddle, 4);
                  gc.SetBrush(*wxTRANSPARENT_BRUSH);
                  gc.DrawRectangle(6, 1, 20, 30);
              }),
              "Play notes and chords when they are selected", &SoundSettings::onSelection);

    const Icon voice = drawIcon([](wxGraphicsContext& gc, const wxColour& colour) {
        drawText(gc, colour, "1+", 22, false);
    });
    auto* options = addGroup(page, "Playback uses", voice);
    addSwitch(options, "All voices", voice,
              "Play hidden voices, too.\nTakes effect with the next playback",
              &SoundSettings::allVoices);
    addSwitch(options, "Loudness", drawIcon([](wxGraphicsContext& gc, const wxColour& colour) {
                  drawText(gc, colour, "mf", 20, true);
              }),
              "Follow the loudness markings.\nTakes effect with the next playback",
              &SoundSettings::loudness);
    addSwitch(options, "Jumps", drawIcon([](wxGraphicsContext& gc, const wxColour& colour) {
                  glyphs::setColour(gc, colour, 9);
                  glyphs::segno(gc, kMiddle, kMiddle, 9);
              }),
              "Follow repeats, \"D.S. al Coda\" and \"D.C. al Coda\".\n"
              "Takes effect with the next playback",
              &SoundSettings::jumps);
}

void Ribbon::addUpbeatGroup(wxRibbonPage* page)
{
    // A short note before a barline
    const Icon icon = drawIcon([](wxGraphicsContext& gc, const wxColour& colour) {
        drawNote(gc, colour, 10, 4);
        glyphs::setColour(gc, colour, 14);
        gc.StrokeLine(25, 4, 25, 28);
    });
    auto* panel = new wxRibbonPanel(page, wxID_ANY, "Upbeat", icon.normal);
    m_upbeat = new wxChoice(panel, wxID_ANY);
    m_upbeat->Append(upbeatName(3 * kTicksPerWhole / 8)); // the widest one, only for the size
    m_upbeat->SetMinSize(m_upbeat->GetBestSize());
    m_upbeat->Clear(); // syncUpbeat() adds the lengths
    m_upbeat->SetToolTip("Length of an incomplete bar at the start of the score, for all voices."
                         "\nThe notes stay, only the barlines move");
    m_upbeat->Bind(wxEVT_CHOICE, [this](wxCommandEvent& event) {
        m_editor.setUpbeat(m_upbeatTicks[static_cast<std::size_t>(event.GetSelection())]);
    });
    auto* row = new wxBoxSizer(wxHORIZONTAL);
    row->Add(m_upbeat, 0, wxALIGN_CENTRE_VERTICAL | wxALL, FromDIP(6));
    panel->SetSizer(row);
}

void Ribbon::addKeyGroup(wxRibbonPage* page)
{
    const Icon icon = drawIcon([](wxGraphicsContext& gc, const wxColour& colour) {
        glyphs::setColour(gc, colour, 7);
        glyphs::keySignature(gc, 6, 30, 7, Clef::Treble, {2});
    });
    auto* panel = new wxRibbonPanel(page, wxID_ANY, "Key signature", icon.normal);
    m_key = new wxChoice(panel, wxID_ANY, wxDefaultPosition, wxDefaultSize, keyNames());
    m_key->SetToolTip("The sharps or flats at the start of every line, for all voices.\n"
                      "Choose the key that the selected voice reads; those of other instruments "
                      "follow.\n"
                      "Notes that you enter afterwards follow them. Those that are there already "
                      "keep their sound.\n"
                      "To change the key within the piece, switch on \"From here on\" first");
    m_key->Bind(wxEVT_CHOICE, [this](wxCommandEvent& event) {
        m_editor.setKey({event.GetSelection() - KeySignature::kMax}, extent());
    });
    auto* row = new wxBoxSizer(wxHORIZONTAL);
    row->Add(m_key, 0, wxALIGN_CENTRE_VERTICAL | wxALL, FromDIP(6));
    panel->SetSizer(row);

    // Two notes, one higher than the other, and an arrow between them
    const Icon transposeIcon = drawIcon([](wxGraphicsContext& gc, const wxColour& colour) {
        glyphs::setColour(gc, colour, 7);
        glyphs::noteHead(gc, 6, 25, 7, 4);
        glyphs::noteHead(gc, 26, 8, 7, 4);
        glyphs::setColour(gc, colour, 14);
        gc.StrokeLine(11, 20, 20, 12);
        gc.StrokeLine(20, 12, 15, 12.5);
        gc.StrokeLine(20, 12, 19, 17);
    });
    auto* whole = addGroup(page, "Whole score", transposeIcon);
    addButton(whole, "Transpose", transposeIcon,
              "Move all notes of all voices to another key, for example for a higher voice",
              [this] { CallAfter(m_commands.transposeScore); });
    addButton(whole, "Concert pitch", drawIcon([](wxGraphicsContext& gc, const wxColour& colour) {
                  drawText(gc, colour, "C", 26, false);
              }),
              "Show all voices as they sound, instead of as their players read them",
              [this] { m_editor.setConcertPitch(!m_editor.score().isConcertPitch); },
              [this] { return m_editor.score().isConcertPitch; });
}

void Ribbon::syncUpbeat()
{
    const Score& score = m_editor.score();
    std::vector<int> lengths{0, score.upbeat}; // files may have an unusual one
    for (const auto& [value, name] : kUpbeats)
        if (value.ticks() < score.time.ticks())
            lengths.push_back(value.ticks());
    std::sort(lengths.begin(), lengths.end());
    lengths.erase(std::unique(lengths.begin(), lengths.end()), lengths.end());
    if (lengths != m_upbeatTicks)
    {
        wxArrayString names;
        for (const int ticks : lengths)
            names.push_back(upbeatName(ticks));
        m_upbeat->Set(names);
        m_upbeatTicks = lengths;
    }
    const auto current = std::find(lengths.begin(), lengths.end(), score.upbeat);
    m_upbeat->SetSelection(static_cast<int>(current - lengths.begin()));
}

void Ribbon::addVolumeGroup(wxRibbonPage* page, const Icon& icon)
{
    auto* panel = new wxRibbonPanel(page, wxID_ANY, "Volume", icon.normal);
    auto* slider = newSlider(panel, m_sound.volume, 0, 100);
    auto* text = newValueText(panel, "100 %");
    text->SetLabel(wxString::Format("%d %%", m_sound.volume));
    slider->SetToolTip("Volume of all sounds");
    slider->Enable(m_commands.hasSound);
    slider->Bind(wxEVT_SLIDER, [this, text](wxCommandEvent& event) {
        m_sound.volume = event.GetInt();
        text->SetLabel(wxString::Format("%d %%", m_sound.volume));
        m_commands.changeSound(m_sound);
    });
    auto* row = new wxBoxSizer(wxHORIZONTAL);
    row->Add(slider, 0, wxALIGN_CENTRE_VERTICAL | wxALL, FromDIP(6));
    row->Add(text, 0, wxALIGN_CENTRE_VERTICAL | wxRIGHT, FromDIP(6));
    panel->SetSizer(row);
}

void Ribbon::addTempoGroup(wxRibbonPage* page)
{
    const Icon note = drawIcon([](wxGraphicsContext& gc, const wxColour& colour) {
        drawNote(gc, colour, kMiddle, 4);
    });
    auto* panel = new wxRibbonPanel(page, wxID_ANY, "Tempo", note.normal);
    m_hasTempo = new wxCheckBox(panel, wxID_ANY, "Tempo mark here");
    m_hasTempo->SetForegroundColour(*wxBLACK); // the ribbon is always light
    m_hasTempo->SetToolTip("Write a tempo above the selected note, or where the cursor waits.\n"
                           "It applies up to the next tempo mark");
    m_hasTempo->Bind(wxEVT_CHECKBOX, [this](wxCommandEvent& event) {
        m_editor.setTempo(event.IsChecked() ? std::optional(m_tempo->GetValue()) : std::nullopt);
    });
    m_tempo = newSlider(panel, kDefaultTempo, kMinTempo, kMaxTempo);
    m_tempo->SetToolTip("Quarter notes per minute from the selected note on");
    m_tempo->Bind(wxEVT_SLIDER,
                  [this](wxCommandEvent& event) { m_editor.setTempo(event.GetInt()); });
    m_tempoText = newValueText(panel, wxString::Format("%d", kMaxTempo));

    auto* column = new wxBoxSizer(wxVERTICAL);
    column->Add(m_hasTempo, 0, wxLEFT | wxTOP, FromDIP(6));
    auto* row = new wxBoxSizer(wxHORIZONTAL);
    row->Add(m_tempo, 0, wxALIGN_CENTRE_VERTICAL | wxLEFT | wxRIGHT, FromDIP(6));
    row->Add(m_tempoText, 0, wxALIGN_CENTRE_VERTICAL | wxRIGHT, FromDIP(6));
    column->Add(row);
    panel->SetSizer(column);
}

void Ribbon::sync()
{
    for (const Button& button : m_buttons)
    {
        if (button.checked)
            button.bar->ToggleButton(button.id, button.checked());
        if (button.enabled)
            button.bar->EnableButton(button.id, button.enabled());
    }

    syncUpbeat();
    m_key->SetSelection(m_editor.shownKeyAt(m_editor.changeMeasure()).fifths
                        + KeySignature::kMax);

    m_hasTempo->SetValue(m_editor.tempoMark().has_value());
    const int shown = m_editor.score().tempoAt(m_editor.selectionTime());
    if (m_tempo->GetValue() != shown)
        m_tempo->SetValue(shown);
    m_tempoText->SetLabel(wxString::Format("%d", shown));

    const int volume = m_editor.score().voices[m_editor.voice()].entry.volume;
    if (m_voiceVolume->GetValue() != volume)
        m_voiceVolume->SetValue(volume);
    m_voiceVolumeText->SetLabel(wxString::Format("%d %%", volume));
}
