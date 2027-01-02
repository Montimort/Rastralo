#pragma once

#include "app/Help.h"
#include "app/SoundSettings.h"
#include "audio/AudioPlayer.h"
#include "core/Editor.h"
#include "musicxml/Backup.h"

#include <wx/aui/framemanager.h>
#include <wx/cmndata.h>
#include <wx/frame.h>
// Where there is no native info bar, wxInfoBar is a macro for wxInfoBarGeneric, so the class
// cannot be declared on its own.
#include <wx/infobar.h>
#include <wx/timer.h>

#include <initializer_list>
#include <optional>
#include <set>
#include <vector>

class PianoPanel;
class Ribbon;
class SheetView;
class VoiceBar;

/// @brief The main window.
///
/// Owns the editor and connects it with the ribbon, the sheet, the piano and the sound.
/// It also handles files, printing and keyboard shortcuts.
class MainFrame : public wxFrame
{
public:
    /// @brief Creates the window with an empty score.
    MainFrame();

    MainFrame(const MainFrame&) = delete;            ///< Not copyable.
    MainFrame(MainFrame&&) = delete;                 ///< Not movable.
    MainFrame& operator=(const MainFrame&) = delete; ///< Not copyable.
    MainFrame& operator=(MainFrame&&) = delete;      ///< Not movable.

    /// @brief Releases the docked panes.
    ~MainFrame() override;

    /// @brief Opens a file and reports problems to the user.
    /// @param path   Path of a MusicXML file.
    /// @param isDemo Whether it belongs to the program. The score then starts without a file name,
    ///               so that saving leaves the file as it is.
    void openFile(const wxString& path, bool isDemo = false);

    /// @brief Offers the copies of scores that were not saved when the program ended.
    /// @return True if one of them is there now.
    bool offerBackups();

private:
    /// @brief Offers copies until the user wants one.
    /// @param paths Paths of the copies.
    /// @return True if one of them is there now.
    bool offerBackups(const std::vector<wxString>& paths);

    /// @brief Opens a copy as a score with unsaved changes, and reports problems to the user.
    /// @param path Path of the copy.
    /// @return False if it cannot be read.
    bool restoreBackup(const wxString& path);

    /// @brief Writes a copy of the score if it has changes that no copy has yet.
    void writeBackup();

    /// @brief Removes the copy of the score, if there is one.
    void removeBackup();

    /// @brief Creates the ribbon and connects its commands.
    void createRibbon();

    /// @brief Creates the list of voices below the ribbon.
    void createVoiceBar();

    /// @brief Creates the message for suggestLargerPaper(), hidden at first.
    void createHint();

    /// @brief Sets up the shortcuts with Ctrl or Alt. Other keys are handled in onCharHook().
    void createShortcuts();

    /// @brief Shows or hides the piano.
    void togglePiano();

    /// @brief Makes the piano higher if its labels or its scrollbar need it. The user can still change that.
    void fitPiano();

    /// @brief Applies and remembers sound settings.
    /// @param settings The new settings.
    void changeSound(const SoundSettings& settings);

    /// @brief Applies the volumes of the voices, also to what is sounding already.
    /// @param entries One entry for each voice.
    void applyVolumes(const std::vector<VoiceEntry>& entries);

    /// @brief Plays the current note or chord, if any.
    void playCurrent();

    /// @brief Plays the score.
    /// @param tick Where to start, in ticks from the start of the score.
    void playFrom(int tick);

    /// @brief Stops playing the score.
    void stopPlaying();

    /// @brief Goes to the next or previous event and plays it if wanted.
    /// @param delta Positive to go on, negative to go back.
    void moveCursor(int delta);

    /// @brief Moves the selected or current notes and plays the result if wanted.
    /// @param semitones Distance; negative to move down.
    void transpose(int semitones);

    /// @brief Copies the selection.
    void copy();

    /// @brief Pastes what was copied, and tells if there were not enough voices.
    void paste();

    /// @brief Selects everything, without scrolling to the end.
    void selectAll();

    /// @brief Starts an empty score, after asking about unsaved changes.
    void newScore();

    /// @brief Lets the user choose the paper size.
    void pageSetup();

    /// @brief Lets the user edit the text above the music.
    void editHeading();

    /// @brief Lets the user move the whole score to another key.
    void transposeScore();

    /// @brief Lets the user edit the text of the selected sign, note or rest.
    void editText();

    /// @brief Lets the user edit the lyrics of the selected voice.
    /// @param verse The verse to start with, from 0.
    void editLyrics(int verse);

    /// @brief Lets the user edit the voices and their instruments, and choose the shown ones.
    /// @param voice Index of the voice to start with.
    void editVoices(int voice);

    /// @brief Lets the user set the volumes of all voices.
    void editVolumes();

    /// @brief Goes to the next voice that is shown, if there is one.
    /// @param delta 1 for the one below, -1 for the one above.
    void goToNeighbour(int delta);

    /// @brief Names what is on the sheet, for a file or a print job.
    /// @return The name of the score, with those of the voices if some are hidden.
    wxString nameOfSheet() const;

    /// @brief Lets the user choose a file to open.
    void openWithDialog();

    /// @brief Lets the user open one of the scores that come with the program.
    void openDemo();

    /// @brief Saves the score, asking for a name if it has none yet.
    /// @return False if the user cancelled or saving failed.
    bool save();

    /// @brief Saves the score under a name chosen by the user.
    /// @return False if the user cancelled or saving failed.
    bool saveAs();

    /// @brief Saves the score to a file and reports problems to the user.
    /// @param path Path of the file.
    /// @return False if saving failed.
    bool saveTo(const wxString& path);

    /// @brief Asks what to do with unsaved changes, if there are any.
    /// @return False if the user cancelled or saving failed, so the score has to stay.
    bool confirmDiscard();

    /// @brief Lets the user choose a file and exports the score to it as PDF.
    ///
    /// Only available where the program is built with PDF support.
    void exportPdf();

    /// @brief Shows the print dialog and prints the score.
    void print();

    /// @brief Completes a file name entered without extension.
    /// @param path       Path as entered.
    /// @param extensions Accepted extensions; the first one is appended if none is there.
    /// @return The complete path, or an empty string if that file exists and the user wants
    ///         to keep it.
    wxString withExtension(const wxString& path, std::initializer_list<const char*> extensions);

    /// @brief Asks about unsaved changes and remembers the zoom before closing.
    /// @param event The close event, vetoed if the user cancels.
    void onClose(wxCloseEvent& event);

    /// @brief Updates the title, sheet, ribbon and status bar after a change in the editor.
    void editorChanged();

    /// @brief Suggests larger paper if the staves are too small to read, or stops doing so.
    void suggestLargerPaper();

    /// @brief Shows the voice and the position of the cursor in the status bar.
    void showPosition();

    /// @brief Shows the current page and the zoom in the status bar.
    void showPageAndZoom();

    /// @brief Enters notes by their letters and octaves, and handles the standard keys such as
    ///        arrows.
    ///
    /// Letters and digits without Ctrl are reserved for notes; all other commands belong to
    /// createShortcuts().
    /// @param event The key event, skipped if it is not a shortcut.
    void onCharHook(wxKeyEvent& event);

    /// @brief Tells whether a key only comes again because it is held down.
    ///
    /// wxKeyEvent::IsAutoRepeat() does not work on Linux.
    /// @param event The key event. The key counts as held until it is released.
    /// @return True if it was already pressed before.
    bool isRepeated(const wxKeyEvent& event);

    std::set<int> m_heldKeys;                    ///< Codes of the note keys that are held down.
    Editor m_editor;                             ///< The score and everything about editing it.
    AudioPlayer m_audio;                         ///< Plays single notes and the score.
    SoundSettings m_sound;                       ///< When and how to play.
    std::vector<PlayedSection> m_playedSections; ///< The parts of the score being played.
    wxTimer m_playbackTimer;                     ///< Follows the playback on the sheet.
    Backup m_backup;                             ///< A copy of the score, unless it is saved.
    std::optional<int> m_backupRevision;         ///< Which state it has; none without a copy.
    wxTimer m_backupTimer;                       ///< Tells when to write the next one.
    wxString m_path;                             ///< File of the score, empty until saved.
    wxPrintDialogData m_printSettings; ///< Keeps the printer until the program ends.
    Help m_help;                       ///< The user help.
    Ribbon* m_ribbon = nullptr;        ///< Commands and tools at the top.
    VoiceBar* m_voiceBar = nullptr;    ///< Shows the voice being worked on.
    wxInfoBar* m_hint = nullptr;       ///< Suggests larger paper.
    bool m_isHintNeeded = false;       ///< Whether the staves were too small at the last change.
    wxAuiManager m_aui;                ///< Arranges everything below the ribbon.
    SheetView* m_sheet = nullptr;      ///< Shows the score.
    PianoPanel* m_piano = nullptr;     ///< The keyboard for entering notes.
};
