#pragma once

#include "core/Score.h"

#include <wx/dialog.h>

class wxChoice;
class wxRadioButton;

/// @brief Lets the user choose the key to move the whole score to.
class TransposeDialog : public wxDialog
{
public:
    /// @brief Creates the dialog.
    /// @param parent Window that the dialog belongs to.
    /// @param key    The present key of the score.
    TransposeDialog(wxWindow* parent, KeySignature key);

    /// @brief Tells which key the user chose.
    /// @return The new key. It differs from the present one if the dialog ended with OK.
    KeySignature key() const;

    /// @brief Tells the direction.
    /// @return True to move the notes up, false for down.
    bool isUp() const;

private:
    /// @brief Shows the distances to the chosen key, and suggests the shorter one.
    void keyChosen();

    KeySignature m_from;             ///< The present key.
    wxChoice* m_keys = nullptr;      ///< The list of new keys.
    wxRadioButton* m_up = nullptr;   ///< Moves the notes up.
    wxRadioButton* m_down = nullptr; ///< Moves the notes down.
};
