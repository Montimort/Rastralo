#pragma once

#include <wx/arrstr.h>
#include <wx/panel.h>

#include <functional>
#include <vector>

class Editor;
class wxChoice;

/// @brief A strip under the ribbon that tells which voice the notes go into.
///
/// It stands outside the ribbon so that it is there on every tab, instead of being repeated
/// on some of them.
class VoiceBar : public wxPanel
{
public:
    /// @brief Creates the bar.
    /// @param parent Window that holds it.
    /// @param editor The editor whose voice it shows and changes.
    VoiceBar(wxWindow* parent, Editor& editor);

    /// @brief Shows the voices that are not hidden, and which one is active.
    void sync();

    std::function<void()> onVoiceChosen; ///< Called after the user picked a voice.

private:
    Editor& m_editor;               ///< The editor being worked with.
    wxChoice* m_list = nullptr;     ///< The voices that are shown.
    wxArrayString m_names;          ///< Its entries, kept to rebuild them only when needed.
    std::vector<int> m_shownVoices; ///< The voice behind each entry.
};
