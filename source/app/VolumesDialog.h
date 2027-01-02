#pragma once

#include "core/Score.h"

#include <wx/dialog.h>

#include <functional>
#include <vector>

class wxSlider;

/// @brief Lets the user set how loud each voice is played.
///
/// The score stays as it is until the dialog is closed with OK.
class VolumesDialog : public wxDialog
{
public:
    /// @brief Creates the dialog.
    /// @param parent  Window that the dialog belongs to.
    /// @param entries The voices with their volumes, as they are at first.
    /// @param current Index of the voice to start with.
    VolumesDialog(wxWindow* parent, std::vector<VoiceEntry> entries, int current);

    /// @brief Gives the voices with the volumes that the user chose.
    /// @return One entry for each voice; the rest of them is unchanged.
    const std::vector<VoiceEntry>& entries() const { return m_entries; }

    std::function<void()> onChanged; ///< Called whenever a volume changes, so that it can be heard.

private:
    std::vector<VoiceEntry> m_entries; ///< The voices with their volumes.
};
