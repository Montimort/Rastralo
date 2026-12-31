#include "app/PageSetupDialog.h"

#include <wx/choice.h>
#include <wx/radiobut.h>
#include <wx/sizer.h>
#include <wx/spinctrl.h>
#include <wx/stattext.h>

#include <cmath>
#include <iterator>

namespace
{
/// @brief A common paper size and its name.
struct NamedSize
{
    const char* name = ""; ///< As shown to the user.
    PaperSize paper;       ///< The size for portrait.
};

/// @brief The sizes to choose from.
constexpr NamedSize kSizes[] = {
    {"A3", {2970, 4200}},     {"A4", {2100, 2970}},     {"A5", {1480, 2100}},
    {"B4", {2500, 3530}},     {"B5", {1760, 2500}},     {"Letter", {2159, 2794}},
    {"Legal", {2159, 3556}},  {"Tabloid", {2794, 4318}}};

/// @brief Index of the last entry of the list, for all other sizes.
constexpr int kCustom = static_cast<int>(std::size(kSizes));

/// @brief Turns paper on its side.
/// @param paper The size.
/// @return The size with width and height exchanged.
PaperSize rotated(PaperSize paper)
{
    return {paper.height, paper.width};
}
} // namespace

PageSetupDialog::PageSetupDialog(wxWindow* parent, PaperSize paper)
    : wxDialog(parent, wxID_ANY, "Page Setup")
{
    m_size = new wxChoice(this, wxID_ANY);
    for (const NamedSize& size : kSizes)
        m_size->Append(wxString::Format("%s (%g x %g mm)", size.name, size.paper.width / 10.0,
                                        size.paper.height / 10.0));
    m_size->Append("Custom");

    m_portrait = new wxRadioButton(this, wxID_ANY, "Portrait", wxDefaultPosition, wxDefaultSize,
                                   wxRB_GROUP);
    m_landscape = new wxRadioButton(this, wxID_ANY, "Landscape");

    const auto spin = [this] {
        auto* control = new wxSpinCtrlDouble(this, wxID_ANY);
        control->SetDigits(1);
        control->SetIncrement(1);
        control->SetRange(PaperSize::kMin / 10.0, PaperSize::kMax / 10.0);
        return control;
    };
    m_width = spin();
    m_height = spin();

    auto* grid = new wxFlexGridSizer(2, FromDIP(8), FromDIP(12));
    const auto addRow = [&](const wxString& label, wxSizer* controls) {
        grid->Add(new wxStaticText(this, wxID_ANY, label), 0, wxALIGN_CENTRE_VERTICAL);
        grid->Add(controls, 0, wxEXPAND);
    };
    auto* sizeRow = new wxBoxSizer(wxHORIZONTAL);
    sizeRow->Add(m_size, 1);
    addRow("Paper size:", sizeRow);
    auto* orientationRow = new wxBoxSizer(wxHORIZONTAL);
    orientationRow->Add(m_portrait, 0, wxRIGHT, FromDIP(12));
    orientationRow->Add(m_landscape);
    addRow("Orientation:", orientationRow);
    for (const auto& [label, control] : {std::pair("Width:", m_width), {"Height:", m_height}})
    {
        auto* row = new wxBoxSizer(wxHORIZONTAL);
        row->Add(control, 1);
        row->Add(new wxStaticText(this, wxID_ANY, "mm"), 0, wxALIGN_CENTRE_VERTICAL | wxLEFT,
                 FromDIP(6));
        addRow(label, row);
    }

    auto* column = new wxBoxSizer(wxVERTICAL);
    column->Add(grid, 0, wxEXPAND | wxALL, FromDIP(14));
    column->Add(CreateButtonSizer(wxOK | wxCANCEL), 0, wxEXPAND | wxALL, FromDIP(10));
    SetSizerAndFit(column);

    setPaper(paper);

    m_size->Bind(wxEVT_CHOICE, [this](wxCommandEvent&) { onSizeChosen(); });
    m_portrait->Bind(wxEVT_RADIOBUTTON, [this](wxCommandEvent&) {
        if (m_paper.width > m_paper.height)
            setPaper(rotated(m_paper));
    });
    m_landscape->Bind(wxEVT_RADIOBUTTON, [this](wxCommandEvent&) {
        if (m_paper.width < m_paper.height)
            setPaper(rotated(m_paper));
    });
    for (wxSpinCtrlDouble* control : {m_width, m_height})
        control->Bind(wxEVT_SPINCTRLDOUBLE, [this](wxSpinDoubleEvent&) { onDimensionsEntered(); });
    // A number still being typed counts, too.
    Bind(wxEVT_BUTTON, [this](wxCommandEvent& event) {
        onDimensionsEntered();
        event.Skip();
    }, wxID_OK);
}

void PageSetupDialog::setPaper(PaperSize paper)
{
    m_paper = paper;
    int selection = kCustom;
    for (int i = 0; i < kCustom; ++i)
        if (kSizes[i].paper == paper || kSizes[i].paper == rotated(paper))
            selection = i;
    m_size->SetSelection(selection);

    const bool landscape = paper.width > paper.height;
    m_portrait->SetValue(!landscape);
    m_landscape->SetValue(landscape);
    m_width->SetValue(paper.width / 10.0);
    m_height->SetValue(paper.height / 10.0);
}

void PageSetupDialog::onSizeChosen()
{
    const int selection = m_size->GetSelection();
    if (selection == kCustom)
    {
        m_width->SetFocus(); // to enter the dimensions
        return;
    }
    const PaperSize paper = kSizes[selection].paper;
    setPaper(m_landscape->GetValue() ? rotated(paper) : paper);
}

void PageSetupDialog::onDimensionsEntered()
{
    setPaper({static_cast<int>(std::lround(m_width->GetValue() * 10)),
              static_cast<int>(std::lround(m_height->GetValue() * 10))});
}
