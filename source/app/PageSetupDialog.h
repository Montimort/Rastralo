#pragma once

#include "core/Score.h"

#include <wx/dialog.h>

class wxChoice;
class wxRadioButton;
class wxSpinCtrlDouble;

/// @brief Lets the user pick a common paper size or enter any other one.
class PageSetupDialog : public wxDialog
{
public:
    /// @brief Creates the dialog.
    /// @param parent Window that the dialog belongs to.
    /// @param paper  Paper size to start with.
    PageSetupDialog(wxWindow* parent, PaperSize paper);

    /// @brief Tells what the user chose.
    /// @return The paper size, wider than high for landscape.
    PaperSize paper() const { return m_paper; }

private:
    /// @brief Changes the size and shows it in all controls.
    /// @param paper The new size.
    void setPaper(PaperSize paper);

    /// @brief Adopts the size picked from the list, keeping the orientation.
    ///
    /// For a custom size, the user goes on with entering the width.
    void onSizeChosen();

    /// @brief Adopts the width and height entered by the user.
    void onDimensionsEntered();

    PaperSize m_paper;                    ///< The size chosen so far.
    wxChoice* m_size = nullptr;           ///< List of common sizes, the last entry for others.
    wxRadioButton* m_portrait = nullptr;  ///< Upright paper.
    wxRadioButton* m_landscape = nullptr; ///< Paper on its side.
    wxSpinCtrlDouble* m_width = nullptr;  ///< Width in millimetres.
    wxSpinCtrlDouble* m_height = nullptr; ///< Height in millimetres.
};
