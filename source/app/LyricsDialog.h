#pragma once

#include <wx/dialog.h>

#include <string>
#include <vector>

class wxChoice;
class wxStaticText;
class wxTextCtrl;

/// @brief Lets the user type the lyrics of a voice, one verse at a time.
class LyricsDialog : public wxDialog
{
public:
    /// @brief Creates the dialog.
    /// @param parent   Window that the dialog belongs to.
    /// @param verses   The text of each verse, as for parseLyrics().
    /// @param notes    Number of notes that can have a syllable.
    /// @param verse    The verse to start with, from 0.
    /// @param position Where to put the cursor in its text, in bytes.
    LyricsDialog(wxWindow* parent, std::vector<std::string> verses, std::size_t notes, int verse,
                 std::size_t position);

    /// @brief Gives the lyrics that the user typed.
    /// @return The text of each verse.
    const std::vector<std::string>& verses() const { return m_verses; }

private:
    /// @brief Shows another verse.
    /// @param verse The verse, from 0.
    void show(int verse);

    /// @brief Takes over the text of the field, and compares it with the number of notes.
    void textChanged();

    /// @brief Warns about syllables that have no note, and closes the dialog unless the user
    ///        wants to change them.
    void finish();

    std::vector<std::string> m_verses; ///< The text of each verse.
    std::size_t m_notes = 0;           ///< Number of notes that can have a syllable.
    wxChoice* m_choice = nullptr;      ///< Chooses the verse.
    wxTextCtrl* m_text = nullptr;      ///< The text of the chosen verse.
    wxStaticText* m_count = nullptr;   ///< Compares the numbers of syllables and notes.
};
