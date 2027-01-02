#include "app/LyricsDialog.h"

#include "core/Lyrics.h"

#include <wx/choice.h>
#include <wx/msgdlg.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>

#include <utility>

LyricsDialog::LyricsDialog(wxWindow* parent, std::vector<std::string> verses, std::size_t notes,
                           int verse, std::size_t position)
    : wxDialog(parent, wxID_ANY, "Lyrics", wxDefaultPosition, wxDefaultSize,
               wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER),
      m_verses(std::move(verses)), m_notes(notes)
{
    m_choice = new wxChoice(this, wxID_ANY);
    for (std::size_t v = 0; v < m_verses.size(); ++v)
        m_choice->Append(wxString::Format("Verse %zu", v + 1));
    m_choice->Bind(wxEVT_CHOICE, [this](wxCommandEvent& event) { show(event.GetInt()); });
    m_text = new wxTextCtrl(this, wxID_ANY, "", wxDefaultPosition, FromDIP(wxSize(520, 200)),
                            wxTE_MULTILINE);
    m_text->Bind(wxEVT_TEXT, [this](wxCommandEvent&) { textChanged(); });
    m_count = new wxStaticText(this, wxID_ANY, "");
    auto* rules = new wxStaticText(
        this, wxID_ANY,
        "Each word goes below a note, for example: A-ma-zing grace, how sweet the sound\n\n"
        "-\tnext syllable of the same word\n"
        "_\tthe syllable is held for one more note\n"
        "*\ta note without a syllable (*8 for eight of them)\n"
        "~\ta space between two words on the same note\n\n"
        "Rests and tied notes are left out.");

    auto* top = new wxBoxSizer(wxHORIZONTAL);
    top->Add(m_choice, 0, wxALIGN_CENTRE_VERTICAL | wxRIGHT, FromDIP(14));
    top->Add(m_count, 1, wxALIGN_CENTRE_VERTICAL);
    auto* column = new wxBoxSizer(wxVERTICAL);
    column->Add(top, 0, wxEXPAND | wxALL, FromDIP(14));
    column->Add(m_text, 1, wxEXPAND | wxLEFT | wxRIGHT, FromDIP(14));
    column->Add(rules, 0, wxALL, FromDIP(14));
    column->Add(CreateButtonSizer(wxOK | wxCANCEL), 0, wxEXPAND | wxALL, FromDIP(10));
    SetSizerAndFit(column);

    Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { finish(); }, wxID_OK);
    show(verse);
    const std::string before =
        m_verses[static_cast<std::size_t>(verse)].substr(0, position);
    m_text->SetInsertionPoint(static_cast<long>(wxString::FromUTF8(before).length()));
}

void LyricsDialog::show(int verse)
{
    m_choice->SetSelection(verse);
    m_text->ChangeValue(wxString::FromUTF8(m_verses[static_cast<std::size_t>(verse)]));
    textChanged();
    m_text->SetFocus();
}

void LyricsDialog::textChanged()
{
    std::string& text = m_verses[static_cast<std::size_t>(m_choice->GetSelection())];
    text = m_text->GetValue().utf8_string();
    const std::size_t syllables = parseLyrics(text).size();
    const bool isTooLong = syllables > m_notes;
    m_count->SetLabel(isTooLong ? wxString::Format("%zu too many for the %zu notes of the voice",
                                                   syllables - m_notes, m_notes)
                                : wxString::Format("%zu of %zu notes", syllables, m_notes));
    m_count->SetForegroundColour(isTooLong ? wxColour(200, 30, 30) : wxNullColour);
    m_count->Refresh();
}

void LyricsDialog::finish()
{
    for (std::size_t v = 0; v < m_verses.size(); ++v)
    {
        const std::size_t syllables = parseLyrics(m_verses[v]).size();
        if (syllables <= m_notes)
            continue;
        show(static_cast<int>(v));
        const int answer = wxMessageBox(
            wxString::Format("Verse %zu has %zu syllables, but the voice has only %zu notes for "
                             "them. The rest of the text will be lost.\n\nContinue anyway?",
                             v + 1, syllables, m_notes),
            "Lyrics", wxYES_NO | wxNO_DEFAULT | wxICON_WARNING, this);
        if (answer != wxYES)
            return;
    }
    EndModal(wxID_OK);
}
