#pragma once

#include "core/Editor.h"
#include "core/Score.h"

#include <wx/dialog.h>

#include <functional>
#include <vector>

class wxCheckBox;
class wxChoice;
class wxFlexGridSizer;
class wxScrolledWindow;
class wxSlider;
class wxTextCtrl;

/// @brief Lets the user add, remove and reorder the voices, name them, choose their instruments
/// and which ones are shown, and set their volumes.
///
/// The dialog puts a plan of its own together and leaves the score alone until it is closed
/// with OK. Everything the user did then takes a single step, which one undo takes back.
class VoicesDialog : public wxDialog
{
public:
    /// @brief Creates the dialog.
    /// @param parent  Window that the dialog belongs to.
    /// @param voices  The voices, as they are at first.
    /// @param current Index of the voice to start with.
    VoicesDialog(wxWindow* parent, const std::vector<Voice>& voices, int current);

    /// @brief Collects the voices that the user put together.
    /// @return One entry for each voice, from top to bottom.
    std::vector<Editor::VoicePlan> plan();

    /// @brief Collects the names, volumes and visibility of the voices, in their order.
    /// @return One entry for each voice.
    std::vector<VoiceEntry> entries();

    std::function<void()> onVolumeChanged; ///< Called while the user moves a slider.

private:
    /// @brief Reads the controls into the plan.
    void collect();

    /// @brief Builds the rows from the plan again, after their number or order changed.
    /// @param focused Index of the row whose name is to be edited; -1 for none.
    void fill(int focused);

    /// @brief Adds a row of controls for one voice.
    /// @param row Index of the row.
    void addRow(std::size_t row);

    /// @brief Allows only those voices to share a staff that have a free place above them. They
    ///        get the instrument of the upper one. Fingerings depend on the instrument.
    void updateStaves();

    /// @brief Puts the rows into another order. Voices that share a staff stay together.
    /// @param order For each row afterwards, its index so far.
    void rearrange(const std::vector<int>& order);

    /// @brief Does something that changes the rows, once the click has been handled.
    /// @param change Changes the plan and returns the row to focus afterwards.
    void later(const std::function<int()>& change);

    std::vector<Editor::VoicePlan> m_plan; ///< The voices as they are to become.
    wxScrolledWindow* m_list = nullptr;    ///< Holds the rows and scrolls them.
    wxFlexGridSizer* m_grid = nullptr;     ///< Arranges the rows within #m_list.
    std::vector<wxCheckBox*> m_boxes;      ///< Whether to show each voice.
    std::vector<wxCheckBox*> m_shares;     ///< Whether each voice is on the staff above.
    std::vector<wxTextCtrl*> m_fields;     ///< The field for the name of each voice.
    std::vector<wxChoice*> m_instruments;  ///< The instrument of each voice, by InstrumentKind.
    std::vector<wxCheckBox*> m_fingerings; ///< Whether each voice shows fingerings.
    std::vector<wxSlider*> m_volumes;      ///< The volume of each voice, in percent.
};
