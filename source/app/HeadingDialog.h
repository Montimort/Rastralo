#pragma once

#include "core/Score.h"

#include <wx/dialog.h>

class wxTextCtrl;

/// @brief Lets the user edit the text above the music.
class HeadingDialog : public wxDialog
{
public:
    /// @brief Creates the dialog.
    /// @param parent  Window that the dialog belongs to.
    /// @param heading Text to start with.
    HeadingDialog(wxWindow* parent, const Heading& heading);

    /// @brief Collects what the user entered.
    /// @return The text of all fields.
    Heading heading() const;

private:
    wxTextCtrl* m_title = nullptr;    ///< Field for the title.
    wxTextCtrl* m_subtitle = nullptr; ///< Field for the subtitle.
    wxTextCtrl* m_composer = nullptr; ///< Field for the composer.
    wxTextCtrl* m_text = nullptr;     ///< Field for other text, with several lines.
};
