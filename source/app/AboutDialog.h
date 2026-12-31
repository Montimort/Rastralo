#pragma once

#include <wx/dialog.h>

/// @brief Shows the version of the program, and the licences of everything it contains.
class AboutDialog : public wxDialog
{
public:
    /// @brief Creates the dialog.
    /// @param parent Window that the dialog belongs to.
    explicit AboutDialog(wxWindow* parent);
};
