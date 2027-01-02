#include "app/TransposeDialog.h"

#include "app/KeyNames.h"

#include <wx/choice.h>
#include <wx/radiobut.h>
#include <wx/sizer.h>
#include <wx/stattext.h>

namespace
{
/// @brief Describes one of the two directions.
/// @param direction "Up" or "Down".
/// @param semitones The distance.
/// @return The text, such as "Up by 2 semitones".
wxString directionLabel(const wxString& direction, int semitones)
{
    return direction
           + wxString::Format(semitones == 1 ? " by %d semitone" : " by %d semitones", semitones);
}
} // namespace

TransposeDialog::TransposeDialog(wxWindow* parent, KeySignature key)
    : wxDialog(parent, wxID_ANY, "Transpose Score"), m_from(key)
{
    const wxArrayString names = keyNames();
    const int present = key.fifths + KeySignature::kMax;
    m_keys = new wxChoice(this, wxID_ANY, wxDefaultPosition, wxDefaultSize, names);
    m_keys->SetSelection(present);
    m_keys->Bind(wxEVT_CHOICE, [this](wxCommandEvent&) { keyChosen(); });

    auto* grid = new wxFlexGridSizer(2, FromDIP(8), FromDIP(12));
    const auto addRow = [&](const wxString& label, wxWindow* content) {
        grid->Add(new wxStaticText(this, wxID_ANY, label), 0, wxALIGN_CENTRE_VERTICAL);
        grid->Add(content, 0, wxALIGN_CENTRE_VERTICAL);
    };
    addRow("From:", new wxStaticText(this, wxID_ANY, names[static_cast<std::size_t>(present)]));
    addRow("To:", m_keys);

    // The longest texts first, for the size
    m_up = new wxRadioButton(this, wxID_ANY, directionLabel("Up", 10), wxDefaultPosition,
                             wxDefaultSize, wxRB_GROUP);
    m_down = new wxRadioButton(this, wxID_ANY, directionLabel("Down", 10));

    auto* column = new wxBoxSizer(wxVERTICAL);
    column->Add(new wxStaticText(this, wxID_ANY, "Moves all notes of all voices to another key.\n"
                                 "The keys are those at the start of the score, for the selected "
                                 "voice."),
                0, wxLEFT | wxRIGHT | wxTOP, FromDIP(14));
    column->Add(grid, 0, wxALL, FromDIP(14));
    column->Add(m_up, 0, wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(14));
    column->Add(m_down, 0, wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(14));
    column->Add(CreateButtonSizer(wxOK | wxCANCEL), 0, wxEXPAND | wxALL, FromDIP(10));
    SetSizerAndFit(column);
    keyChosen();
    m_keys->SetFocus();
}

KeySignature TransposeDialog::key() const
{
    return {m_keys->GetSelection() - KeySignature::kMax};
}

bool TransposeDialog::isUp() const
{
    return m_up->GetValue();
}

void TransposeDialog::keyChosen()
{
    // Keys such as C sharp and D flat sound the same; then no note moves in any direction.
    const int up = m_from.semitonesUpTo(key());
    const int down = up == 0 ? 0 : 12 - up;
    m_up->SetLabel(directionLabel("Up", up));
    m_down->SetLabel(directionLabel("Down", down));
    (up <= down ? m_up : m_down)->SetValue(true);
    m_up->Enable(up != 0);
    m_down->Enable(up != 0);
    if (wxWindow* ok = FindWindow(wxID_OK))
        ok->Enable(!(key() == m_from));
}
