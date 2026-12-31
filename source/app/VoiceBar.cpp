#include "app/VoiceBar.h"

#include "core/Editor.h"

#include <wx/choice.h>
#include <wx/sizer.h>
#include <wx/stattext.h>

#include <cstddef>

namespace
{
/// @brief Names a voice for the list of voices.
/// @param voice Index of the voice.
/// @param name  Its name in UTF-8, may be empty.
/// @return Its number and name, shortened if necessary.
wxString voiceName(std::size_t voice, const std::string& name)
{
    if (name.empty())
        return wxString::Format("Voice %zu", voice + 1);
    constexpr std::size_t longest = 18;
    wxString shown = wxString::FromUTF8(name);
    if (shown.length() > longest)
        shown = shown.Left(longest - 1) + wxString::FromUTF8("\xe2\x80\xa6"); // an ellipsis
    return wxString::Format("%zu: ", voice + 1) + shown;
}
} // namespace

VoiceBar::VoiceBar(wxWindow* parent, Editor& editor) : wxPanel(parent), m_editor(editor)
{
    auto* label = new wxStaticText(this, wxID_ANY, "Voice");
    m_list = new wxChoice(this, wxID_ANY);
    m_list->Append(voiceName(kMaxVoices - 1, "Violoncello solo I")); // only for the size
    m_list->SetMinSize(m_list->GetBestSize());
    m_list->Clear(); // sync() adds the voices
    const wxString tip = "The voice to enter notes in\n"
                         "Alt+1 to 9 and Alt+0 go to the first ten voices, Ctrl+Page Up and "
                         "Page Down to the one above or below";
    label->SetToolTip(tip);
    m_list->SetToolTip(tip);
    m_list->Bind(wxEVT_CHOICE, [this](wxCommandEvent& event) {
        m_editor.setVoice(m_shownVoices[static_cast<std::size_t>(event.GetSelection())]);
        // The notes are typed on the sheet, not in the list.
        if (onVoiceChosen)
            onVoiceChosen();
    });

    auto* row = new wxBoxSizer(wxHORIZONTAL);
    row->Add(label, wxSizerFlags().CentreVertical().Border(wxLEFT | wxRIGHT, FromDIP(8)));
    row->Add(m_list, wxSizerFlags().CentreVertical().Border(wxTOP | wxBOTTOM, FromDIP(4)));
    SetSizer(row);
}

void VoiceBar::sync()
{
    wxArrayString names;
    m_shownVoices = shownVoices(m_editor.score());
    int selected = 0;
    for (const int voice : m_shownVoices)
    {
        if (voice == m_editor.voice())
            selected = static_cast<int>(names.size());
        names.push_back(voiceName(static_cast<std::size_t>(voice),
                                  m_editor.score().voices[static_cast<std::size_t>(voice)]
                                      .entry.name));
    }
    if (names != m_names)
    {
        m_names = names;
        m_list->Set(names);
    }
    m_list->SetSelection(selected);
}
