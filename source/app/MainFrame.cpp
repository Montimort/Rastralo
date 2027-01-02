#include "app/MainFrame.h"

#include "Version.h" // created by CMake
#include "app/AboutDialog.h"
#include "app/AppIcon.h"
#include "app/DataFile.h"
#include "app/HeadingDialog.h"
#include "app/LyricsDialog.h"
#include "app/PageSetupDialog.h"
#include "core/Lyrics.h"
#include "musicxml/MusicXml.h"
#ifdef RASTRALO_HAS_PDF
#include "app/PdfExport.h"
#endif
#include "app/PianoPanel.h"
#include "app/PianoSettings.h"
#include "app/Ribbon.h"
#include "app/ScorePrintout.h"
#include "app/SheetView.h"
#include "app/TransposeDialog.h"
#include "app/VoiceBar.h"
#include "app/VoicesDialog.h"
#include "app/VolumesDialog.h"

#include <algorithm>
#include <filesystem>
#include <functional>
#include <stdexcept>
#include <vector>

#include <wx/accel.h>
#include <wx/choicdlg.h>
#include <wx/config.h>
#include <wx/dir.h>
#include <wx/display.h>
#include <wx/filedlg.h>
#include <wx/filename.h>
#include <wx/log.h>
#include <wx/msgdlg.h>
#include <wx/panel.h>
#include <wx/print.h>
#include <wx/sizer.h>
#include <wx/stdpaths.h>
#include <wx/textdlg.h>

namespace
{
/// @brief Creates a new score. It uses the paper chosen last.
/// @return The score.
Score emptyScore()
{
    Score score;
    const wxConfigBase* config = wxConfigBase::Get();
    const PaperSize paper{static_cast<int>(config->ReadLong("PaperWidth", score.paper.width)),
                          static_cast<int>(config->ReadLong("PaperHeight", score.paper.height))};
    if (paper.isValid())
        score.paper = paper;
    return score;
}

constexpr int kPlaybackInterval = 30; ///< Milliseconds between updates of what is played.
constexpr int kBackupInterval = 2 * 60 * 1000; ///< Milliseconds between copies of the score.
constexpr const char* kBackupGroup = "/Autosave"; ///< Settings with the paths of the copies.

/// @brief Reads where there may be copies of scores.
/// @return The paths from the settings.
std::vector<wxString> knownBackups()
{
    const wxConfigPathChanger inGroup(wxConfigBase::Get(), wxString(kBackupGroup) + "/");
    std::vector<wxString> paths;
    wxString key;
    long index = 0;
    for (bool found = wxConfigBase::Get()->GetFirstEntry(key, index); found;
         found = wxConfigBase::Get()->GetNextEntry(key, index))
        paths.push_back(wxConfigBase::Get()->Read(key, wxString()));
    return paths;
}

/// @brief Remembers or forgets where a copy is.
/// @param path    Path of the copy.
/// @param isThere Whether it is there.
void rememberBackup(const wxString& path, bool isThere)
{
    std::vector<wxString> paths = knownBackups();
    paths.erase(std::remove(paths.begin(), paths.end(), path), paths.end());
    if (isThere)
        paths.push_back(path);
    wxConfigBase* config = wxConfigBase::Get();
    config->DeleteGroup(kBackupGroup);
    int number = 0;
    for (const wxString& each : paths)
        config->Write(wxString::Format("%s/Copy%d", kBackupGroup, ++number), each);
    config->Flush();
}

/// @brief Finds the note that a key stands for.
/// @param key Code of the key.
/// @return Position of its letter within the octave, 0 for C; -1 for other keys. H is the German
///         name of B.
int letterOf(int key)
{
    switch (key)
    {
    case 'C': return 0;
    case 'D': return 1;
    case 'E': return 2;
    case 'F': return 3;
    case 'G': return 4;
    case 'A': return 5;
    case 'B':
    case 'H': return 6;
    default: return -1;
    }
}

/// @brief Finds the digit that a key stands for.
/// @param key Code of the key.
/// @return The digit; -1 for other keys.
int digitOf(int key)
{
    if (key >= '0' && key <= '9')
        return key - '0';
    if (key >= WXK_NUMPAD0 && key <= WXK_NUMPAD9)
        return key - WXK_NUMPAD0;
    return -1;
}
} // namespace

MainFrame::MainFrame()
    : wxFrame(nullptr, wxID_ANY, "Rastralo"),
      m_audio(std::filesystem::u8path(dataPath("piano.sf2").utf8_string())),
      m_sound(SoundSettings::load()),
      m_backup(wxStandardPaths::Get().GetDocumentsDir())
{
    SetIcons(appIcon());
    // Wide enough for all buttons of the ribbon, if the screen is
    wxSize size = FromDIP(wxSize(1600, 870));
    size.DecTo(wxDisplay(this).GetClientArea().GetSize());
    SetSize(size);
    changeSound(m_sound);
    createRibbon();
    createVoiceBar();
    createHint();
    auto* content = new wxPanel(this);
    auto* column = new wxBoxSizer(wxVERTICAL);
    column->Add(m_ribbon, 0, wxEXPAND);
    column->Add(m_voiceBar, 0, wxEXPAND);
    column->Add(m_hint, 0, wxEXPAND);
    column->Add(content, 1, wxEXPAND);
    SetSizer(column);

    m_aui.SetManagedWindow(content);
    m_sheet = new SheetView(content, m_editor);
    m_piano = new PianoPanel(content);
    m_piano->setSettings(PianoSettings::load());
    m_aui.AddPane(m_sheet, wxAuiPaneInfo().Name("sheet").Caption("Sheet").CenterPane()
                               .CaptionVisible(true));
    m_aui.AddPane(m_piano, wxAuiPaneInfo().Name("piano").Caption("Piano").Bottom()
                               .BestSize(FromDIP(wxSize(900, 160)))
                               .MinSize(m_piano->GetMinSize()));
    m_aui.Update();
    fitPiano();

    createShortcuts();
    CreateStatusBar(3);
    const int widths[] = {-1, FromDIP(120), FromDIP(80)};
    SetStatusWidths(3, widths);

    m_editor.load(emptyScore());
    m_sheet->setZoom(Zoom::load());
    m_sheet->onZoomChanged = [this] {
        showPageAndZoom();
        m_ribbon->sync();
    };
    m_sheet->onHeadingActivated = [this] { editHeading(); };
    m_sheet->onTextActivated = [this] { editText(); };
    m_sheet->onLyricsActivated = [this](int verse) { editLyrics(verse); };
    m_sheet->onNameActivated = [this](int voice) { editVoices(voice); };
    m_piano->onKey = [this](int midi) {
        m_editor.pressKey(midi);
        if (m_sound.onEntry)
            playCurrent();
    };
    m_sheet->onEventClicked = [this] {
        if (m_sound.onSelection)
            playCurrent();
    };
    m_playbackTimer.Bind(wxEVT_TIMER, [this](wxTimerEvent&) {
        if (m_audio.synth().isPlayingBack())
            m_sheet->showPlayback(scoreTimeAt(m_playedSections, m_audio.synth().playbackTime()));
        else
            stopPlaying();
    });
    m_backupTimer.Bind(wxEVT_TIMER, [this](wxTimerEvent&) { writeBackup(); });
    m_backupTimer.Start(kBackupInterval);
    m_editor.onChange = [this] { editorChanged(); };
    Bind(wxEVT_CHAR_HOOK, &MainFrame::onCharHook, this);
    m_sheet->Bind(wxEVT_KEY_UP, [this](wxKeyEvent& event) {
        m_heldKeys.erase(event.GetKeyCode());
        event.Skip();
    });
    m_sheet->Bind(wxEVT_KILL_FOCUS, [this](wxFocusEvent& event) {
        m_heldKeys.clear();
        event.Skip();
    });
    // The pane is still visible during this event.
    m_aui.Bind(wxEVT_AUI_PANE_CLOSE, [this](wxAuiManagerEvent& event) {
        event.Skip();
        CallAfter([this] { m_ribbon->sync(); });
    });
    Bind(wxEVT_CLOSE_WINDOW, &MainFrame::onClose, this);

    editorChanged();
    m_sheet->SetFocus();
}

MainFrame::~MainFrame()
{
    m_aui.UnInit();
}

void MainFrame::createRibbon()
{
    Ribbon::Commands commands;
    commands.newScore = [this] { newScore(); };
    commands.open = [this] { openWithDialog(); };
    commands.openDemo = [this] { openDemo(); };
    commands.save = [this] { save(); };
    commands.saveAs = [this] { saveAs(); };
#ifdef RASTRALO_HAS_PDF
    commands.exportPdf = [this] { exportPdf(); };
#endif
    commands.print = [this] { print(); };
    commands.pageSetup = [this] { pageSetup(); };
    commands.editHeading = [this] { editHeading(); };
    commands.transposeScore = [this] { transposeScore(); };
    commands.editText = [this] { editText(); };
    commands.editLyrics = [this] { editLyrics(0); };
    commands.editVoices = [this] { editVoices(m_editor.voice()); };
    commands.editVolumes = [this] { editVolumes(); };
    commands.cut = [this] { m_editor.cut(); };
    commands.copy = [this] { copy(); };
    commands.paste = [this] { paste(); };
    commands.selectAll = [this] { selectAll(); };
    commands.togglePiano = [this] { togglePiano(); };
    commands.isPianoShown = [this] { return m_piano && m_aui.GetPane(m_piano).IsShown(); };
    commands.setPianoSettings = [this](const PianoSettings& settings) {
        const int before = m_piano->readableHeight();
        m_piano->setSettings(settings);
        if (m_piano->readableHeight() > before)
            fitPiano();
        settings.save();
    };
    commands.pianoSettings = [this] { return m_piano ? m_piano->settings() : PianoSettings{}; };
    commands.setZoom = [this](const Zoom& zoom) { m_sheet->setZoom(zoom); };
    commands.zoomBy = [this](int steps) { m_sheet->zoomBy(steps); };
    // The ribbon comes first.
    commands.zoom = [this] { return m_sheet ? m_sheet->zoom() : Zoom{}; };
    commands.zoomPercent = [this] { return m_sheet ? m_sheet->percent() : 100; };
    commands.transpose = [this](int semitones) { transpose(semitones); };
    commands.playFromStart = [this] { playFrom(0); };
    commands.playFromHere = [this] { playFrom(m_editor.currentTime()); };
    commands.stopPlaying = [this] { stopPlaying(); };
    commands.isPlaying = [this] { return m_playbackTimer.IsRunning(); };
    commands.changeSound = [this](const SoundSettings& settings) { changeSound(settings); };
    commands.sound = m_sound;
    commands.hasSound = m_audio.isAvailable();
    commands.help = [this] { m_help.show(this); };
    commands.about = [this] { AboutDialog(this).ShowModal(); };
    commands.quit = [this] { Close(); };
    m_ribbon = new Ribbon(this, m_editor, std::move(commands));
}

void MainFrame::createVoiceBar()
{
    m_voiceBar = new VoiceBar(this, m_editor);
    // Notes are typed on the sheet, so the list hands the keyboard back.
    m_voiceBar->onVoiceChosen = [this] { m_sheet->SetFocus(); };
}

void MainFrame::createHint()
{
    m_hint = new wxInfoBar(this);
    const int setupId = wxWindow::NewControlId();
    m_hint->AddButton(setupId, "Page setup");
    m_hint->AddButton(wxID_CLOSE, "Close");
    m_hint->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
        // The message comes back with the new height if the paper is still too small.
        m_hint->Dismiss();
        m_isHintNeeded = false;
        pageSetup();
    }, setupId);
}

void MainFrame::createShortcuts()
{
    std::vector<wxAcceleratorEntry> entries;
    const auto add = [&](int modifiers, int key, std::function<void()> action) {
        const int id = wxWindow::NewControlId();
        entries.emplace_back(modifiers, key, id);
        Bind(wxEVT_MENU, [action = std::move(action)](wxCommandEvent&) { action(); }, id);
    };
    add(wxACCEL_NORMAL, WXK_F1, [this] { m_help.show(this); });
    add(wxACCEL_CTRL, 'N', [this] { newScore(); });
    add(wxACCEL_CTRL, 'O', [this] { openWithDialog(); });
    add(wxACCEL_CTRL, 'S', [this] { save(); });
    add(wxACCEL_CTRL | wxACCEL_SHIFT, 'S', [this] { saveAs(); });
#ifdef RASTRALO_HAS_PDF
    add(wxACCEL_CTRL, 'E', [this] { exportPdf(); });
#endif
    add(wxACCEL_CTRL, 'P', [this] { print(); });
    add(wxACCEL_CTRL, 'T', [this] { editHeading(); });
    add(wxACCEL_CTRL, 'Q', [this] { Close(); });
    add(wxACCEL_CTRL, 'Z', [this] { m_editor.undo(); });
    add(wxACCEL_CTRL, 'Y', [this] { m_editor.redo(); });
    add(wxACCEL_CTRL, 'X', [this] { m_editor.cut(); });
    add(wxACCEL_CTRL, 'C', [this] { copy(); });
    add(wxACCEL_CTRL, 'V', [this] { paste(); });
    add(wxACCEL_CTRL, 'A', [this] { selectAll(); });
    // Plus needs Shift on some keyboards; there, the key without it is "=".
    for (const int key : {int{'+'}, int{'='}, int{WXK_NUMPAD_ADD}})
        add(wxACCEL_CTRL, key, [this] { m_sheet->zoomBy(1); });
    add(wxACCEL_CTRL | wxACCEL_SHIFT, '+', [this] { m_sheet->zoomBy(1); });
    for (const int key : {int{'-'}, int{WXK_NUMPAD_SUBTRACT}})
        add(wxACCEL_CTRL, key, [this] { m_sheet->zoomBy(-1); });
    for (const int key : {int{'0'}, int{WXK_NUMPAD0}})
        add(wxACCEL_CTRL, key, [this] { m_sheet->setZoom({Zoom::Mode::Percent, 100}); });

    const auto addInput = [&](int key, std::function<void(Editor::Input&)> change) {
        add(wxACCEL_CTRL, key, [this, change = std::move(change)] {
            Editor::Input input = m_editor.input();
            change(input);
            m_editor.setInput(input);
        });
    };
    for (int i = 0; i < 6; ++i) // whole to thirty-second
        addInput('1' + i, [i](Editor::Input& input) { input.value.denominator = 1 << i; });
    addInput('.', [](Editor::Input& input) { input.value.dotted = !input.value.dotted; });
    addInput('G', [](Editor::Input& input) { input.toggleTriplet(); });
    addInput('H', [](Editor::Input& input) { input.chord = !input.chord; });
    addInput('M', [](Editor::Input& input) { input.change = !input.change; });
    add(wxACCEL_CTRL, 'R', [this] { m_editor.insertRest(); });
    add(wxACCEL_CTRL, 'L', [this] { m_editor.toggleTie(); });
    add(wxACCEL_CTRL, 'K', [this] { editLyrics(0); });
    add(wxACCEL_CTRL, 'B', [this] { m_editor.toggleSlur(); });
    add(wxACCEL_CTRL, 'F', [this] { m_editor.toggleFermata(); });

    for (int voice = 0; voice < 10; ++voice) // the 0 is next to the 9
        add(wxACCEL_ALT, '0' + (voice + 1) % 10, [this, voice] { m_editor.setVoice(voice); });
    add(wxACCEL_CTRL, WXK_PAGEUP, [this] { goToNeighbour(-1); });
    add(wxACCEL_CTRL, WXK_PAGEDOWN, [this] { goToNeighbour(1); });
    SetAcceleratorTable(wxAcceleratorTable(static_cast<int>(entries.size()), entries.data()));
}

void MainFrame::togglePiano()
{
    // A closed pane is only hidden, so it can be shown again.
    wxAuiPaneInfo& pane = m_aui.GetPane(m_piano);
    pane.Show(!pane.IsShown());
    m_aui.Update();
    fitPiano(); // a pane shown again starts with its original height
    m_ribbon->sync();
}

void MainFrame::fitPiano()
{
    wxAuiPaneInfo& pane = m_aui.GetPane(m_piano);
    const wxSize smallest = m_piano->GetMinSize();
    if (!pane.IsShown() || m_piano->readableHeight() <= smallest.y)
        return;
    // The manager only offers to set a minimum. It keeps the resulting height afterwards.
    pane.MinSize(smallest.x, m_piano->readableHeight());
    m_aui.Update();
    pane.MinSize(smallest);
    m_aui.Update();
}

void MainFrame::showPageAndZoom()
{
    SetStatusText(wxString::Format("Page %zu of %zu", m_sheet->currentPage() + 1,
                                   m_sheet->pageCount()), 1);
    SetStatusText(wxString::Format("%d %%", m_sheet->percent()), 2);
}

void MainFrame::changeSound(const SoundSettings& settings)
{
    m_sound = settings;
    m_sound.save();
    m_audio.synth().setVolume(static_cast<float>(m_sound.volume) / 100);
}

void MainFrame::applyVolumes(const std::vector<VoiceEntry>& entries)
{
    std::vector<float> volumes;
    volumes.reserve(entries.size());
    for (const VoiceEntry& entry : entries)
        volumes.push_back(static_cast<float>(entry.volume) / kFullVolume);
    m_audio.synth().setVoiceVolumes(volumes);
}

void MainFrame::playCurrent()
{
    const Event* event = m_editor.currentEvent();
    if (!event || event->isRest())
        return;
    std::vector<int> notes;
    for (const Pitch& pitch : event->pitches)
        notes.push_back(
            m_editor.score().soundOf(static_cast<std::size_t>(m_editor.voice()), pitch));
    m_audio.synth().play(notes);
}

void MainFrame::playFrom(int tick)
{
    if (!m_audio.isAvailable())
        return;
    PlaybackOptions options;
    options.allVoices = m_sound.allVoices;
    options.loudness = m_sound.loudness;
    options.jumps = m_sound.jumps;
    Playback playback = planPlayback(m_editor.score(), tick, options);
    m_playedSections = std::move(playback.sections);
    m_audio.synth().startPlayback(playback.notes, planTempos(m_editor.score(), m_playedSections,
                                                       m_sound.allVoices));
    m_sheet->showPlayback(std::nullopt); // the next one may start anywhere
    m_playbackTimer.Start(kPlaybackInterval);
    m_ribbon->sync();
}

void MainFrame::stopPlaying()
{
    m_audio.synth().stopPlayback();
    m_playbackTimer.Stop();
    m_sheet->showPlayback(std::nullopt);
    m_ribbon->sync();
}

void MainFrame::transpose(int semitones)
{
    m_editor.transpose(semitones);
    if (m_sound.onEntry)
        playCurrent();
}

void MainFrame::moveCursor(int delta)
{
    const std::size_t before = m_editor.cursor();
    const bool wasSelected = m_editor.selection().has_value();
    m_editor.moveCursor(delta);
    if (m_sound.onSelection && m_editor.selection()
        && (!wasSelected || m_editor.cursor() != before))
        playCurrent();
}

void MainFrame::copy()
{
    m_editor.copy();
    m_ribbon->sync(); // there is something to paste now
}

void MainFrame::paste()
{
    if (const int leftOut = m_editor.paste(); leftOut > 0)
        SetStatusText(wxString::Format("%d of the copied voices left out, as there are not "
                                       "enough voices below", leftOut));
}

void MainFrame::selectAll()
{
    const wxPoint view = m_sheet->GetViewStart();
    m_editor.selectAll();
    m_sheet->Scroll(view);
}

void MainFrame::newScore()
{
    if (!confirmDiscard())
        return;
    stopPlaying();
    m_path.clear();
    m_editor.load(emptyScore());
}

void MainFrame::pageSetup()
{
    PageSetupDialog dialog(this, m_editor.score().paper);
    if (dialog.ShowModal() != wxID_OK)
        return;
    const PaperSize paper = dialog.paper();
    m_editor.setPaper(paper);
    wxConfigBase* config = wxConfigBase::Get();
    config->Write("PaperWidth", static_cast<long>(paper.width));
    config->Write("PaperHeight", static_cast<long>(paper.height));
    config->Flush();
}

void MainFrame::editHeading()
{
    HeadingDialog dialog(this, m_editor.score().heading);
    if (dialog.ShowModal() == wxID_OK)
        m_editor.setHeading(dialog.heading());
}

void MainFrame::transposeScore()
{
    TransposeDialog dialog(this, m_editor.shownKeyAt(0));
    if (dialog.ShowModal() == wxID_OK && !m_editor.transposeTo(dialog.key(), dialog.isUp()))
        wxMessageBox("At least one note would be too high or too low for the piano. Nothing was "
                     "changed. Try the other direction.",
                     "Transpose Score", wxOK | wxICON_INFORMATION, this);
}

void MainFrame::editText()
{
    if (!m_editor.canHaveText())
        return;
    wxTextEntryDialog dialog(this,
                             m_editor.selectedMark() ? "Text above the selected sign:"
                                                     : "Text above the selected note or rest:",
                             "Text", wxString::FromUTF8(m_editor.text()));
    if (dialog.ShowModal() == wxID_OK)
        m_editor.setText(dialog.GetValue().Trim(true).Trim(false).utf8_string());
}

void MainFrame::editLyrics(int verse)
{
    const std::size_t notes = sungNotes(m_editor.events()).size();
    if (notes == 0)
        return;
    LyricsDialog dialog(this, m_editor.lyrics(), notes, verse, m_editor.lyricsPosition(verse));
    if (dialog.ShowModal() == wxID_OK)
        m_editor.setLyrics(dialog.verses());
}

void MainFrame::editVoices(int voice)
{
    VoicesDialog dialog(this, m_editor.score().voices, voice);
    if (dialog.ShowModal() == wxID_OK)
        m_editor.setVoices(dialog.plan());
}

void MainFrame::editVolumes()
{
    VolumesDialog dialog(this, m_editor.voiceEntries(), m_editor.voice());
    dialog.onChanged = [&] { applyVolumes(dialog.entries()); };
    if (dialog.ShowModal() == wxID_OK)
        m_editor.setVoiceEntries(dialog.entries());
    applyVolumes(m_editor.voiceEntries()); // if the user cancelled
}

void MainFrame::openWithDialog()
{
    if (!confirmDiscard())
        return;
    wxFileDialog dialog(this, "Open score", wxPathOnly(m_path), "",
                        "MusicXML (*.musicxml;*.xml;*.mxl)|*.musicxml;*.xml;*.mxl",
                        wxFD_OPEN | wxFD_FILE_MUST_EXIST);
    if (dialog.ShowModal() == wxID_OK)
        openFile(dialog.GetPath());
}

void MainFrame::openDemo()
{
    wxArrayString paths;
    const wxString folder = dataPath("demos");
    if (wxDirExists(folder))
        wxDir::GetAllFiles(folder, &paths, "*.musicxml", wxDIR_FILES);
    paths.Sort();

    wxArrayString names;
    for (const wxString& path : paths)
    {
        names.push_back(wxFileName(path).GetName());
        try
        {
            const Heading heading = musicxml::load(path).score.heading;
            if (!heading.title.empty())
                names.back() = wxString::FromUTF8(heading.title);
            if (!heading.subtitle.empty())
                names.back() += wxString::FromUTF8(" – " + heading.subtitle);
        }
        catch (const std::runtime_error&)
        {
            continue; // opening it tells the reason
        }
    }
    if (paths.empty())
    {
        wxMessageBox("The demos were not found. They should be in this folder:\n" + folder,
                     "Open Demo", wxOK | wxICON_ERROR, this);
        return;
    }

    if (!confirmDiscard())
        return;
    wxSingleChoiceDialog dialog(this, "Choose a score to try out:", "Open Demo", names);
    dialog.SetSize(dialog.GetSize() + FromDIP(wxSize(0, 120))); // the list is rather low otherwise
    dialog.Centre();
    if (dialog.ShowModal() == wxID_OK)
        openFile(paths[static_cast<std::size_t>(dialog.GetSelection())], true);
}

void MainFrame::openFile(const wxString& path, bool isDemo)
{
    if (Backup::isCopy(path))
    {
        restoreBackup(path); // saving should not go to the copy
        return;
    }
    if (!isDemo && offerBackups(m_backup.findFor(path)))
        return;

    musicxml::ImportResult result;
    try
    {
        result = musicxml::load(path);
    }
    catch (const std::runtime_error& error)
    {
        wxMessageBox(wxString::FromUTF8(error.what()), "Cannot open " + wxFileNameFromPath(path),
                     wxOK | wxICON_ERROR, this);
        return;
    }

    // Saving over a file from another program would drop what we cannot represent,
    // so such a score starts out without a file name.
    stopPlaying();
    m_path = result.writtenByRastralo && !isDemo ? path : wxString();
    m_editor.load(std::move(result.score));

    if (!result.warnings.empty())
    {
        wxString text;
        for (const std::string& warning : result.warnings)
            text += wxString::FromUTF8(warning) + "\n";
        wxMessageDialog dialog(this, "Some of this score could not be loaded.", "Rastralo",
                               wxOK | wxICON_INFORMATION);
        dialog.SetExtendedMessage(text + "\nThe original file stays unchanged.");
        dialog.ShowModal();
    }
}

bool MainFrame::offerBackups()
{
    return offerBackups(m_backup.find(knownBackups()));
}

bool MainFrame::offerBackups(const std::vector<wxString>& paths)
{
    for (const wxString& path : paths)
    {
        const wxDateTime time(wxFileModificationTime(path));
        wxMessageDialog dialog(this, "Restore changes that were not saved?", "Rastralo",
                               wxYES_NO | wxCANCEL | wxICON_QUESTION);
        dialog.SetExtendedMessage("Rastralo did not end properly. This copy of the score is from "
                                  + time.Format("%x, %H:%M") + ":\n" + path);
        dialog.SetYesNoCancelLabels("&Restore", "&Delete copy", "&Not now");
        const int answer = dialog.ShowModal();
        if (answer == wxID_YES && restoreBackup(path))
            return true;
        if (answer == wxID_NO)
        {
            wxRemoveFile(path);
            rememberBackup(path, false);
        }
    }
    return false;
}

bool MainFrame::restoreBackup(const wxString& path)
{
    musicxml::ImportResult result;
    try
    {
        result = musicxml::load(path);
    }
    catch (const std::runtime_error& error)
    {
        wxMessageBox(wxString::FromUTF8(error.what()), "Cannot open " + wxFileNameFromPath(path),
                     wxOK | wxICON_ERROR, this);
        return false;
    }
    stopPlaying();
    m_path = Backup::originalOf(path, result.original);
    m_editor.restoreUnsaved(std::move(result.score)); // removes the copy of the previous score
    if (m_backup.adopt(path))
    {
        m_backupRevision = m_editor.revision();
        rememberBackup(path, true);
    }
    else
    {
        writeBackup(); // another window uses that one
    }
    return true;
}

void MainFrame::writeBackup()
{
    if (!m_editor.isModified() || m_backupRevision == m_editor.revision())
        return;
    if (m_backup.write(m_editor.score(), m_path))
    {
        m_backupRevision = m_editor.revision();
        rememberBackup(m_backup.path(), true);
    }
    else
    {
        SetStatusText("The automatic copy of the score could not be written");
    }
}

void MainFrame::removeBackup()
{
    if (!m_backupRevision)
        return;
    rememberBackup(m_backup.path(), false);
    m_backup.remove();
    m_backupRevision.reset();
}

wxString MainFrame::withExtension(const wxString& path,
                                  std::initializer_list<const char*> extensions)
{
    const wxString current = wxFileName(path).GetExt().Lower();
    for (const char* extension : extensions)
        if (current == extension)
            return path;

    wxString extended = path + "." + *extensions.begin();
    // The dialog has only checked the name without the extension.
    if (wxFileExists(extended)
        && wxMessageBox(wxFileNameFromPath(extended) + " already exists. Replace it?",
                        "Rastralo", wxYES_NO | wxNO_DEFAULT | wxICON_WARNING, this)
               != wxYES)
        return wxString();
    return extended;
}

bool MainFrame::save()
{
    return m_path.empty() ? saveAs() : saveTo(m_path);
}

bool MainFrame::saveAs()
{
    wxFileDialog dialog(this, "Save score", wxPathOnly(m_path),
                        m_path.empty() ? wxString("Untitled.musicxml") : wxFileNameFromPath(m_path),
                        "MusicXML (*.musicxml)|*.musicxml", wxFD_SAVE | wxFD_OVERWRITE_PROMPT);
    if (dialog.ShowModal() != wxID_OK)
        return false;

    const wxString path = withExtension(dialog.GetPath(), {"musicxml", "xml"});
    return !path.empty() && saveTo(path);
}

bool MainFrame::saveTo(const wxString& path)
{
    if (!musicxml::save(m_editor.score(), path))
    {
        // Shown in one dialog together with the reason logged by wxWidgets.
        wxLogError("The score could not be saved to %s.", path);
        wxLog::FlushActive();
        return false;
    }
    m_path = path;
    m_editor.markSaved();
    return true;
}

void MainFrame::goToNeighbour(int delta)
{
    if (const auto voice = m_editor.neighbour(delta))
        m_editor.setVoice(*voice);
}

wxString MainFrame::nameOfSheet() const
{
    wxString name = m_path.empty() ? wxString("Untitled") : wxFileName(m_path).GetName();
    if (const std::string voices = sheetName(m_editor.score()); !voices.empty())
        name += " - " + wxString::FromUTF8(voices);
    return name;
}

#ifdef RASTRALO_HAS_PDF
void MainFrame::exportPdf()
{
    wxString name = nameOfSheet();
    for (const wxUniChar c : wxString("\\/:*?\"<>|")) // not allowed on all systems
        name.Replace(wxString(c), "-");
    wxFileDialog dialog(this, "Export as PDF", wxPathOnly(m_path), name + ".pdf",
                        "PDF (*.pdf)|*.pdf", wxFD_SAVE | wxFD_OVERWRITE_PROMPT);
    if (dialog.ShowModal() != wxID_OK)
        return;
    const wxString path = withExtension(dialog.GetPath(), {"pdf"});
    if (path.empty())
        return;

    const wxBusyCursor busy; // printers can take a few seconds
    if (pdf::save(m_editor.score(), path))
    {
        SetStatusText("Exported " + wxFileNameFromPath(path));
    }
    else
    {
        wxLogError("The PDF could not be saved to %s.", path);
        wxLog::FlushActive();
    }
}
#endif

void MainFrame::print()
{
    const wxString name = nameOfSheet();
    ScorePrintout printout(m_editor.score(), name);

    // The paper belongs to the score; copies and pages are for a single time.
    wxPrintData data = m_printSettings.GetPrintData();
    ScorePrintout::choosePaper(data, m_editor.score().paper);
    data.SetNoCopies(1);
    m_printSettings.SetPrintData(data);
    m_printSettings.SetAllPages(true);

    wxPrinter printer(&m_printSettings);
    if (printer.Print(this, &printout, true))
    {
        m_printSettings = printer.GetPrintDialogData();
        SetStatusText("Printed " + name);
    }
    else if (wxPrinter::GetLastError() == wxPRINTER_ERROR)
    {
        wxLogError("The score could not be printed.");
        wxLog::FlushActive();
    }
}

bool MainFrame::confirmDiscard()
{
    if (!m_editor.isModified())
        return true;
    wxMessageDialog dialog(this, "Save the changes to this score?", "Rastralo",
                           wxYES_NO | wxCANCEL | wxICON_QUESTION);
    dialog.SetExtendedMessage("Otherwise they will be lost.");
    dialog.SetYesNoCancelLabels("&Save", "&Don't Save", "&Cancel");
    switch (dialog.ShowModal())
    {
    case wxID_YES: return save();
    case wxID_NO: return true;
    default: return false;
    }
}

void MainFrame::onClose(wxCloseEvent& event)
{
    if (event.CanVeto() && !confirmDiscard())
    {
        event.Veto();
        return;
    }
    m_backupTimer.Stop();
    if (event.CanVeto())
        removeBackup();
    else
        writeBackup(); // there was no chance to ask, for example when the computer shuts down
    m_sheet->zoom().save();
    event.Skip();
}

void MainFrame::editorChanged()
{
    if (!m_editor.isModified())
        removeBackup();
    const wxString name = m_path.empty() ? wxString("Untitled") : wxFileNameFromPath(m_path);
    SetTitle((m_editor.isModified() ? "*" : "") + name + " - Rastralo " + kVersion);
    m_sheet->updateLayout(!m_editor.selectedMark()); // the cursor may be far from the sign
    applyVolumes(m_editor.voiceEntries());
    // Apart from volumes and tempos, changes only affect the next playback.
    if (m_playbackTimer.IsRunning())
        m_audio.synth().setTempos(
            planTempos(m_editor.score(), m_playedSections, m_sound.allVoices));
    m_ribbon->sync();
    m_voiceBar->sync();
    m_piano->setSpelling(m_editor.inputKey(), m_editor.input().preferFlats);
    showPosition();
    showPageAndZoom();
    suggestLargerPaper();
}

void MainFrame::showPosition()
{
    const Score& score = m_editor.score();
    wxString voice = wxString::Format("Voice %d", m_editor.voice() + 1);
    if (const std::string& name = score.voices[m_editor.voice()].entry.name; !name.empty())
        voice += " (" + wxString::FromUTF8(name) + ")";
    if (const auto measure = m_editor.startMeasure())
    {
        SetStatusText(voice + wxString::Format(", starting in bar %d", score.barNumber(*measure)));
        return;
    }
    const int number = score.barNumber(m_editor.currentMeasure());
    const wxString bar = number > 0 ? wxString::Format("bar %d", number) : wxString("upbeat");
    SetStatusText(voice + ", " + bar + wxString::Format(", position %zu of %zu", m_editor.cursor(),
                                                        m_editor.events().size()));
}

void MainFrame::suggestLargerPaper()
{
    // Only when it changes, so that the user can close the message.
    const double height = m_sheet->staffHeight();
    const bool isNeeded = height < PageLayout::kReadableStaff;
    if (isNeeded == m_isHintNeeded)
        return;
    m_isHintNeeded = isNeeded;
    if (isNeeded)
        m_hint->ShowMessage(wxString::Format("The staves are only %.1f mm high, so that all of "
                                             "them fit on a page. Larger paper or hiding "
                                             "voices makes them easier to read.", height),
                            wxICON_INFORMATION);
    else
        m_hint->Dismiss();
}

bool MainFrame::isRepeated(const wxKeyEvent& event)
{
    // Only the sheet tells when a key is released, so elsewhere it would seem held forever.
    if (!m_sheet->HasFocus())
        return event.IsAutoRepeat();
    return !m_heldKeys.insert(event.GetKeyCode()).second;
}

void MainFrame::onCharHook(wxKeyEvent& event)
{
    const int key = event.GetKeyCode();
    if (event.GetModifiers() == wxMOD_SHIFT && (key == WXK_LEFT || key == WXK_RIGHT))
    {
        m_editor.extendSelectionBy(key == WXK_LEFT ? -1 : 1);
        return;
    }

    if ((key == WXK_UP || key == WXK_DOWN) && m_editor.canTranspose()
        && (!event.HasAnyModifiers() || event.GetModifiers() == wxMOD_CONTROL))
    {
        const int interval = event.ControlDown() ? 12 : 1;
        transpose(key == WXK_UP ? interval : -interval);
        return;
    }

    // Leave shortcuts with modifiers alone.
    if (event.HasAnyModifiers())
    {
        event.Skip();
        return;
    }

    const int letter = letterOf(key);
    const int digit = digitOf(key);
    if (letter >= 0 || digit >= 0)
    {
        // The letter may still be held down while the digit is pressed.
        if (isRepeated(event))
            return;
        bool isEntered = true;
        if (letter >= 0)
            m_editor.pressLetter(letter);
        else
            isEntered = m_editor.pressOctave(digit);
        if (isEntered && m_sound.onEntry)
            playCurrent();
        return;
    }

    switch (key)
    {
    case WXK_LEFT: moveCursor(-1); return;
    case WXK_RIGHT: moveCursor(1); return;
    case WXK_ESCAPE: m_editor.setCursor(m_editor.cursor()); return; // selects nothing
    case WXK_SPACE:
        if (m_playbackTimer.IsRunning())
            stopPlaying();
        else
            playFrom(m_editor.currentTime());
        return;
    case WXK_BACK:
    case WXK_DELETE: m_editor.deleteCurrent(); return;
    default: event.Skip(); return;
    }
}
