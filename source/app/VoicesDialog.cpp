#include "app/VoicesDialog.h"

#include <wx/artprov.h>
#include <wx/bmpbuttn.h>
#include <wx/button.h>
#include <wx/checkbox.h>
#include <wx/choice.h>
#include <wx/panel.h>
#include <wx/scrolwin.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>

#include <algorithm>
#include <numeric>

namespace
{
/// Show, name, instrument, fingerings, staff, up, down and remove.
constexpr int kColumns = 8;
constexpr int kLeastRows = 4; ///< The list has space for so many voices, even if there are fewer.
} // namespace

VoicesDialog::VoicesDialog(wxWindow* parent, const std::vector<Voice>& voices, int current)
    : wxDialog(parent, wxID_ANY, "Edit Voices", wxDefaultPosition, wxDefaultSize,
               wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER)
{
    for (std::size_t v = 0; v < voices.size(); ++v)
        m_plan.push_back({static_cast<int>(v), voices[v].entry});

    m_list = new wxScrolledWindow(this, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxVSCROLL);
    m_list->SetScrollRate(0, FromDIP(10));
    m_grid = new wxFlexGridSizer(kColumns, FromDIP(6), FromDIP(10));
    m_grid->AddGrowableCol(1);
    auto* border = new wxBoxSizer(wxVERTICAL);
    border->Add(m_grid, 0, wxEXPAND | wxALL, FromDIP(14));
    m_list->SetSizer(border);

    auto* heading = new wxBoxSizer(wxHORIZONTAL);
    heading->Add(new wxStaticText(this, wxID_ANY,
                                  "Ticked voices are shown, printed and played."),
                 1, wxALIGN_CENTRE_VERTICAL | wxRIGHT, FromDIP(10));
    for (const bool value : {true, false})
    {
        auto* button = new wxButton(this, wxID_ANY, value ? "Show all" : "Show only the first");
        button->SetToolTip(value ? "Tick all voices"
                                 : "Tick only the first voice, as one has to be shown");
        button->Bind(wxEVT_BUTTON, [this, value](wxCommandEvent&) {
            for (wxCheckBox* box : m_boxes)
                box->SetValue(value);
            if (!value && !m_boxes.empty())
                m_boxes.front()->SetValue(true);
        });
        heading->Add(button, 0, wxLEFT, FromDIP(6));
    }

    auto* add = new wxButton(this, wxID_ANY, "Add voice");
    add->SetToolTip("Add a voice on a new staff below the others");
    add->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
        later([this] {
            if (m_plan.size() >= static_cast<std::size_t>(kMaxVoices))
                return -1;
            m_plan.push_back({-1, VoiceEntry{}});
            return static_cast<int>(m_plan.size()) - 1;
        });
    });

    auto* footer = new wxBoxSizer(wxHORIZONTAL);
    footer->Add(add, 0, wxALIGN_CENTRE_VERTICAL);
    footer->AddStretchSpacer();
    footer->Add(CreateButtonSizer(wxOK | wxCANCEL), 0, wxALIGN_CENTRE_VERTICAL);

    auto* column = new wxBoxSizer(wxVERTICAL);
    column->Add(heading, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, FromDIP(14));
    column->Add(m_list, 1, wxEXPAND);
    column->Add(footer, 0, wxEXPAND | wxALL, FromDIP(10));
    SetSizer(column);

    fill(current);

    Fit();

    // At least one voice has to be shown.
    Bind(wxEVT_UPDATE_UI, [this](wxUpdateUIEvent& event) {
        event.Enable(std::any_of(m_boxes.begin(), m_boxes.end(),
                                 [](const wxCheckBox* box) { return box->GetValue(); }));
    }, wxID_OK);
}

void VoicesDialog::addRow(std::size_t row)
{
    const VoiceEntry& entry = m_plan[row].entry;
    const bool isOnly = m_plan.size() <= 1;

    auto* box = new wxCheckBox(m_list, wxID_ANY, wxString::Format("Voice %zu", row + 1));
    box->SetValue(entry.isShown);
    auto* field = new wxTextCtrl(m_list, wxID_ANY, wxString::FromUTF8(entry.name),
                                 wxDefaultPosition, FromDIP(wxSize(200, -1)));
    if (row == 0)
        field->SetHint("For example Violin I");
    wxArrayString names;
    for (const InstrumentInfo& info : allInstruments())
        names.push_back(wxString::FromUTF8(info.name));
    auto* instrument = new wxChoice(m_list, wxID_ANY, wxDefaultPosition, wxDefaultSize, names);
    instrument->SetToolTip("Decides how the written notes sound. They stay as they are on the sheet");
    // Otherwise GTK opens the long list with a large empty space above the first entries.
    instrument->SetColumns(1);
    instrument->SetSelection(static_cast<int>(entry.instrument));
    instrument->Bind(wxEVT_CHOICE, [this](wxCommandEvent&) { updateStaves(); });
    // Windows shows no tooltip for a disabled control, but the one of the panel behind it.
    auto* panel = new wxPanel(m_list);
    auto* fingerings = new wxCheckBox(panel, wxID_ANY, "Fingerings");
    fingerings->SetValue(entry.showsFingerings);
    auto* panelSizer = new wxBoxSizer(wxHORIZONTAL);
    panelSizer->Add(fingerings);
    panel->SetSizer(panelSizer);
    auto* shares = new wxCheckBox(m_list, wxID_ANY, "On staff above");
    shares->SetToolTip("Write this voice on the same staff as the one above it");
    shares->SetValue(entry.sharesStaff);
    shares->Bind(wxEVT_CHECKBOX, [this](wxCommandEvent&) { updateStaves(); });
    // The mouse wheel scrolls the list, instead of changing this on the way.
    instrument->Bind(wxEVT_MOUSEWHEEL,
                     [this](wxMouseEvent& event) { m_list->ProcessWindowEvent(event); });

    const auto smallButton = [this](const wxArtID& art, const wxString& tip, bool enabled) {
        auto* button = new wxBitmapButton(
            m_list, wxID_ANY, wxArtProvider::GetBitmapBundle(art, wxART_BUTTON));
        button->SetToolTip(tip);
        button->Enable(enabled);
        return button;
    };
    auto* up = smallButton(wxART_GO_UP, "Move this voice up", row > 0);
    up->Bind(wxEVT_BUTTON, [this, row](wxCommandEvent&) {
        later([this, row] {
            std::vector<int> order(m_plan.size());
            std::iota(order.begin(), order.end(), 0);
            std::swap(order[row], order[row - 1]);
            rearrange(order);
            return static_cast<int>(row) - 1;
        });
    });
    auto* down = smallButton(wxART_GO_DOWN, "Move this voice down", row + 1 < m_plan.size());
    down->Bind(wxEVT_BUTTON, [this, row](wxCommandEvent&) {
        later([this, row] {
            std::vector<int> order(m_plan.size());
            std::iota(order.begin(), order.end(), 0);
            std::swap(order[row], order[row + 1]);
            rearrange(order);
            return static_cast<int>(row) + 1;
        });
    });
    auto* remove = smallButton(wxART_MINUS, "Remove this voice and its notes", !isOnly);
    remove->Bind(wxEVT_BUTTON, [this, row](wxCommandEvent&) {
        later([this, row] {
            std::vector<int> order(m_plan.size());
            std::iota(order.begin(), order.end(), 0);
            order.erase(order.begin() + static_cast<std::ptrdiff_t>(row));
            rearrange(order);
            return std::min(static_cast<int>(row), static_cast<int>(m_plan.size()) - 1);
        });
    });

    m_grid->Add(box, 0, wxALIGN_CENTRE_VERTICAL);
    m_grid->Add(field, 0, wxEXPAND);
    m_grid->Add(instrument, 0, wxALIGN_CENTRE_VERTICAL);
    m_grid->Add(panel, 0, wxALIGN_CENTRE_VERTICAL);
    m_grid->Add(shares, 0, wxALIGN_CENTRE_VERTICAL);
    for (wxBitmapButton* button : {up, down, remove})
        m_grid->Add(button, 0, wxALIGN_CENTRE_VERTICAL);

    m_boxes.push_back(box);
    m_shares.push_back(shares);
    m_fields.push_back(field);
    m_instruments.push_back(instrument);
    m_fingerings.push_back(fingerings);
}

void VoicesDialog::fill(int focused)
{
    m_grid->Clear(true); // also deletes the controls of the rows
    m_boxes.clear();
    m_shares.clear();
    m_fields.clear();
    m_instruments.clear();
    m_fingerings.clear();
    for (const char* title : {"Show", "Name", "Instrument"})
        m_grid->Add(new wxStaticText(m_list, wxID_ANY, title));
    for (int column = 3; column < kColumns; ++column)
        m_grid->AddSpacer(0); // these controls have labels or tooltips
    for (std::size_t row = 0; row < m_plan.size(); ++row)
        addRow(row);
    updateStaves();
    growList();

    m_list->FitInside();
    m_list->Layout();
    Layout();

    if (focused < 0 || m_fields.empty())
        return;
    wxTextCtrl* field = m_fields[static_cast<std::size_t>(std::min(
        focused, static_cast<int>(m_fields.size()) - 1))];
    field->SetFocus();
    field->SelectAll();
    // Only the finished window can scroll.
    CallAfter([this, field] {
        int unit = 0;
        m_list->GetScrollPixelsPerUnit(nullptr, &unit);
        if (unit <= 0)
            return;
        const int top = m_list->CalcUnscrolledPosition(field->GetPosition()).y;
        m_list->Scroll(0, (top - m_list->GetClientSize().y / 2) / unit);
    });
}

void VoicesDialog::growList()
{
    wxSize wanted = m_list->GetSizer()->GetMinSize(); // also calculates the heights of the rows
    const int missing = std::max(0, kLeastRows - static_cast<int>(m_plan.size()));
    wanted.y += missing * (m_grid->GetRowHeights().Last() + m_grid->GetVGap());
    // Many voices are scrolled.
    m_list->SetMinSize(wxSize(wanted.x + FromDIP(16), std::min(wanted.y, FromDIP(560))));

    wxSize size = GetSize();
    size.IncTo(GetSizer()->ComputeFittingWindowSize(this)); // the user may have made it larger
    SetSize(size);
}

void VoicesDialog::updateStaves()
{
    bool isFree = false; // whether the staff above has room
    for (std::size_t v = 0; v < m_shares.size(); ++v)
    {
        wxCheckBox* box = m_shares[v];
        box->Enable(isFree);
        if (!isFree)
            box->SetValue(false);
        isFree = !box->GetValue();
        m_instruments[v]->Enable(isFree);
        if (!isFree)
            m_instruments[v]->SetSelection(m_instruments[v - 1]->GetSelection());

        wxCheckBox* fingerings = m_fingerings[v];
        const bool canShow =
            hasFingerings(static_cast<InstrumentKind>(m_instruments[v]->GetSelection()));
        fingerings->Enable(canShow);
        if (!canShow)
            fingerings->SetValue(false);
        const wxString tip =
            canShow ? wxString("Write above each note which valves to press")
                    : wxString::FromUTF8("Fingerings can only be shown for a trumpet, cornet or "
                                         "flugelhorn in B♭");
        fingerings->SetToolTip(tip);
        fingerings->GetParent()->SetToolTip(tip);
    }
}

void VoicesDialog::rearrange(const std::vector<int>& order)
{
    std::vector<VoiceEntry> entries;
    entries.reserve(m_plan.size());
    for (const Editor::VoicePlan& voice : m_plan)
        entries.push_back(voice.entry);
    entries = rearranged(entries, order);
    std::vector<Editor::VoicePlan> plan;
    plan.reserve(order.size());
    for (std::size_t row = 0; row < order.size(); ++row)
        plan.push_back({m_plan[static_cast<std::size_t>(order[row])].from, entries[row]});
    m_plan = std::move(plan);
}

void VoicesDialog::later(const std::function<int()>& change)
{
    // The button that was clicked is one of the controls that fill() deletes, so it has to
    // stay alive until the click has been handled.
    CallAfter([this, change] {
        collect();
        const int focused = change();
        if (focused >= 0 || m_plan.size() != m_boxes.size())
            fill(focused);
    });
}

void VoicesDialog::collect()
{
    for (std::size_t v = 0; v < m_plan.size() && v < m_fields.size(); ++v)
    {
        VoiceEntry& entry = m_plan[v].entry;
        entry.name = m_fields[v]->GetValue().Trim(true).Trim(false).utf8_string();
        entry.isShown = m_boxes[v]->GetValue();
        entry.sharesStaff = m_shares[v]->GetValue();
        entry.instrument = static_cast<InstrumentKind>(m_instruments[v]->GetSelection());
        entry.showsFingerings = m_fingerings[v]->GetValue();
    }
}

std::vector<Editor::VoicePlan> VoicesDialog::plan()
{
    collect();
    return m_plan;
}
