#pragma once

#include "app/PianoSettings.h"
#include "app/SoundSettings.h"
#include "app/Zoom.h"
#include "core/Editor.h"

#include <wx/artprov.h>
#include <wx/graphics.h>
#include <wx/arrstr.h>
#include <wx/ribbon/bar.h>
#include <wx/ribbon/buttonbar.h>

#include <functional>
#include <vector>

class wxCheckBox;
class wxChoice;
class wxSlider;
class wxStaticText;

/// @brief All commands and editing tools at the top of the window.
///
/// They are on the tabs "File", "Edit", "Notes", "Score", "Markings", "View" and "Sound". The
/// ribbon changes the score directly through the Editor, and leaves the rest to the window.
class Ribbon : public wxRibbonBar
{
public:
    using Action = std::function<void()>;    ///< What a button does.
    using Condition = std::function<bool()>; ///< Decides on the state of a button.

    /// @brief What the window does for the ribbon.
    struct Commands
    {
        Action newScore;          ///< Starts an empty score.
        Action open;              ///< Opens a score.
        Action openDemo;          ///< Lets the user open one of the scores that come along.
        Action save;              ///< Saves the score.
        Action saveAs;            ///< Saves the score under another name.
        Action exportPdf;         ///< Exports the score as PDF; empty if not available.
        Action print;             ///< Prints the score.
        Action pageSetup;         ///< Lets the user choose the paper.
        Action editHeading;       ///< Lets the user edit the text above the music.
        Action transposeScore;    ///< Lets the user move the whole score to another key.
        Action editText;          ///< Lets the user edit the text of what is selected.
        Action editLyrics;        ///< Lets the user change the lyrics of the voice.
        Action editVoices;        ///< Lets the user change the voices and which ones are shown.
        Action editVolumes;       ///< Lets the user set the volumes of all voices.
        Action cut;               ///< Copies the selection and deletes it.
        Action copy;              ///< Copies the selection.
        Action paste;             ///< Pastes what was copied.
        Action selectAll;         ///< Selects all voices from start to end.
        Action togglePiano;       ///< Shows or hides the piano.
        Condition isPianoShown;   ///< Whether the piano is visible.
        std::function<void(const PianoSettings&)> setPianoSettings; ///< Changes the piano.
        std::function<PianoSettings()> pianoSettings; ///< Tells the look of the piano.
        std::function<void(const Zoom&)> setZoom; ///< Changes the zoom.
        std::function<void(int steps)> zoomBy; ///< Zooms in, or out if negative.
        std::function<Zoom()> zoom; ///< Tells the zoom.
        std::function<int()> zoomPercent; ///< The current size, whatever the mode.
        std::function<void(int semitones)> transpose; ///< Moves the selected notes.
        Action playFromStart;     ///< Plays the whole score.
        Action playFromHere;      ///< Plays from the selected note, or the current one.
        Action stopPlaying;       ///< Stops playing.
        Condition isPlaying;      ///< Whether the score is being played.
        std::function<void(const SoundSettings&)> changeSound; ///< Applies sound settings.
        SoundSettings sound;      ///< The initial sound settings.
        bool hasSound = false;    ///< Whether there is anything to play it with.
        Action help;              ///< Shows how to use the program.
        Action about;             ///< Shows the version and the licences.
        Action quit;              ///< Closes the window.
    };

    /// @brief Creates the ribbon with all its tabs.
    /// @param parent   Window that contains the ribbon.
    /// @param editor   The editor to work on. It has to outlive the ribbon.
    /// @param commands What the window does for the ribbon.
    Ribbon(wxWindow* parent, Editor& editor, Commands commands);

    /// @brief Brings all buttons in line with the editor.
    void sync();

private:
    class ButtonBar;

    /// @brief A picture for a button.
    struct Icon
    {
        wxBitmap normal;   ///< For a button that can be used.
        wxBitmap disabled; ///< For a disabled button.
    };

    /// @brief Draws an icon in the given colour.
    using Draw = std::function<void(wxGraphicsContext&, const wxColour&)>;

    /// @brief A button whose state follows the editor.
    struct Button
    {
        wxRibbonButtonBar* bar; ///< The group containing the button.
        int id;                 ///< Its id within the group.
        Condition checked;      ///< Whether it is switched on; empty for plain buttons.
        Condition enabled;      ///< Whether it can be used; empty if always.
    };

    /// @brief Creates an icon by drawing it.
    /// @param draw Draws the icon; called once for each of its pictures.
    /// @return The icon.
    Icon drawIcon(const Draw& draw) const;

    /// @brief Gets an icon provided by the system.
    /// @param id Which icon.
    /// @return The icon.
    Icon stockIcon(const wxArtID& id) const;

    /// @brief Adds a group of buttons to a tab.
    /// @param page  The tab.
    /// @param title Title of the group.
    /// @param icon  Stands for the group if there is not enough space for its buttons.
    /// @return The empty group.
    ButtonBar* addGroup(wxRibbonPage* page, const wxString& title, const Icon& icon);

    /// @brief Adds a button to a group.
    /// @param bar     The group.
    /// @param label   Text below the icon.
    /// @param icon    The icon.
    /// @param tip     Text shown when the mouse is over the button.
    /// @param action  What the button does.
    /// @param checked Makes it a toggle button and tells whether it is switched on.
    /// @param enabled Whether the button can be used; empty if always.
    /// @return Id of the button.
    int addButton(wxRibbonButtonBar* bar, const wxString& label, const Icon& icon,
                  const wxString& tip, Action action, Condition checked = {},
                  Condition enabled = {});

    /// @brief Creates the "File" tab.
    void createFilePage();

    /// @brief Draws the icon that stands for a page.
    /// @return The icon.
    Icon pageIcon() const;

    /// @brief Creates the "View" tab.
    void createViewPage();

    /// @brief Adds the buttons for the piano, its keys and what is written on them.
    /// @param page The tab to add them to.
    void addPianoGroup(wxRibbonPage* page);

    /// @brief Adds the buttons for the zoom.
    /// @param page The tab to add them to.
    void addZoomGroup(wxRibbonPage* page);

    /// @brief Creates the "Notes" tab.
    void createNotesPage();

    /// @brief Creates the "Edit" tab.
    void createEditPage();

    /// @brief Creates the "Score" tab: the voices with their volumes, and the staves with
    /// their clefs, time signature, upbeat and tempo.
    void createScorePage();

    /// @brief Creates the "Markings" tab.
    void createMarkingsPage();

    /// @brief Creates the "Sound" tab.
    void createSoundPage();

    /// @brief Adds the list for choosing the length of an upbeat.
    /// @param page The tab to add it to.
    void addUpbeatGroup(wxRibbonPage* page);

    /// @brief Adds the button that decides where another clef, key or time signature applies.
    /// @param page The page to add it to.
    void addExtentGroup(wxRibbonPage* page);

    /// @brief Adds the buttons for the clefs.
    /// @param page The page to add them to.
    void addClefGroup(wxRibbonPage* page);

    /// @brief Adds the buttons for the time signatures.
    /// @param page The page to add them to.
    void addTimeGroup(wxRibbonPage* page);

    /// @brief Tells where another clef, key or time signature applies.
    /// @return What is chosen with the button.
    Editor::Extent extent() const
    {
        return m_startsHere ? Editor::Extent::FromHere : Editor::Extent::Section;
    }

    /// @brief Adds the list of key signatures.
    /// @param page The page to add it to.
    void addKeyGroup(wxRibbonPage* page);

    /// @brief Shows the upbeat of the score, and offers those shorter than its bars.
    void syncUpbeat();

    /// @brief Adds the controls for tempo marks.
    /// @param page The tab to add them to.
    void addTempoGroup(wxRibbonPage* page);

    /// @brief Adds the control for the volume.
    /// @param page The tab to add it to.
    /// @param icon Stands for the group if there is not enough space.
    void addVolumeGroup(wxRibbonPage* page, const Icon& icon);

    /// @brief Adds the controls for the volumes of the voices.
    /// @param page The tab to add them to.
    void addVoiceVolumeGroups(wxRibbonPage* page);

    /// @brief Changes some of the input settings of the editor.
    /// @param change Receives the current settings and changes them.
    void changeInput(const std::function<void(Editor::Input&)>& change);

    /// @brief Finds the event whose markings the buttons show.
    /// @return The first event of Editor::currentRange(), or null.
    const Event* selectedEvent() const;

    Editor& m_editor;                    ///< The editor to work on.
    const Commands m_commands;           ///< What the window does for the ribbon.
    SoundSettings m_sound;               ///< The sound settings as shown.
    bool m_startsHere = false;           ///< See extent().
    wxChoice* m_key = nullptr;           ///< Chooses the key signature, from seven flats on.
    wxChoice* m_upbeat = nullptr;        ///< Chooses the length of the upbeat.
    std::vector<int> m_upbeatTicks;      ///< The lengths offered there, in ticks.
    wxCheckBox* m_hasTempo = nullptr;    ///< Switches the tempo mark on or off.
    wxSlider* m_tempo = nullptr;         ///< Chooses the tempo.
    wxStaticText* m_tempoText = nullptr; ///< Shows the tempo as a number.
    wxSlider* m_voiceVolume = nullptr;   ///< Chooses the volume of the active voice.
    wxStaticText* m_voiceVolumeText = nullptr; ///< Shows that volume as a number.
    std::vector<Button> m_buttons;       ///< All buttons, for sync().
};
