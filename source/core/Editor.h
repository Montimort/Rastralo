#pragma once

#include "core/Score.h"

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

constexpr int kBackgroundVolume = 30; ///< Volume of the voices not in focus, in percent.

/// @brief Holds the score, the insertion cursor, the undo history and the input settings.
///
/// All changes to the score go through this class. It does not depend on the user
/// interface; views register with #onChange to follow it.
class Editor
{
public:
    /// @brief Settings applied to the next input.
    ///
    /// Use setInput() to change them, so that views get notified.
    struct Input
    {
        NoteValue value;          ///< Length of the next note or rest.
        bool chord = false;       ///< Keys add to or remove from the current note.
        bool preferFlats = false; ///< Write black keys outside of the key signature as flats.
        /// @brief Input changes the selected events, if any, instead of adding one.
        ///
        /// The value then follows the selection.
        bool change = true;

        /// @brief Switches between triplets and normal notes.
        void toggleTriplet() { value.triplet = value.triplet != 0 ? 0 : value.denominator; }
    };

    /// @brief Gives read access to the score.
    /// @return The score being edited.
    const Score& score() const { return m_state.score; }

    /// @brief Tells which voice receives input.
    /// @return Index of the active voice.
    int voice() const { return m_state.voice; }

    /// @brief Gives read access to the notes and rests of the active voice.
    /// @return The events in the order they are played.
    const std::vector<Event>& events() const { return m_state.score.voices[m_state.voice].events; }

    /// @brief Tells the insertion position in the active voice.
    ///
    /// The event before it is the "current" one. It is not selected after being entered,
    /// only when the user goes to it.
    /// @return Number of events before the cursor.
    std::size_t cursor() const { return m_state.cursor; }

    /// @brief Finds the event before the cursor.
    /// @return The current event, or null if there is none.
    const Event* currentEvent() const;

    /// @brief Finds the measure being worked on.
    /// @return Index of the measure of the selected sign or the current event, or where the cursor waits.
    int currentMeasure() const;

    /// @brief Tells the settings for the next input.
    /// @return The current settings.
    const Input& input() const { return m_input; }

    /// @brief Changes the settings for the next input.
    ///
    /// In change mode, a new note value also changes the length of the selected events. Only
    /// whether NoteValue::triplet is 0 matters: the triplet of a new note has parts of its value.
    /// @param input The new settings.
    void setInput(const Input& input);

    /// @brief Adds a staff with a bass clef below the others and makes it active.
    ///
    /// Does nothing if there are already #kMaxVoices.
    void addVoice();

    /// @brief Adds a voice on the staff of the active one, to enter it from the current bar on.
    ///
    /// Does nothing if canAddSecondVoice() is false.
    void addSecondVoice();

    /// @brief Tells whether there is room for another voice on the staff of the active one.
    /// @return False if two voices share it already, or if there are #kMaxVoices.
    bool canAddSecondVoice() const;

    /// @brief Removes the active voice with its notes, unless it is the only one.
    void removeVoice();

    /// @brief Moves the active voice to another place among the staves.
    /// @param delta Number of staves that are shown to move down; negative to move up. Stops
    ///              at both ends.
    void moveVoice(int delta);

    /// @brief Switches the voice, keeping the cursor at the same time where possible.
    /// @param voice Index of the voice; ignored if there is no such voice, or it is hidden.
    void setVoice(int voice);

    /// @brief Finds a voice near the active one, without the hidden ones.
    /// @param delta 1 for the next one below, -1 for the one above.
    /// @return Index of the voice, or nothing at the end.
    std::optional<int> neighbour(int delta) const;

    /// @brief Moves the cursor within the active voice and leaves nothing selected.
    /// @param cursor Number of events before the cursor.
    void setCursor(std::size_t cursor);

    /// @brief Moves the cursor to any voice and leaves nothing selected.
    /// @param voice  Index of the voice, which becomes the active one.
    /// @param cursor Number of events before the cursor.
    void setPosition(int voice, std::size_t cursor);

    /// @brief Makes an event the current one and selects it.
    ///
    /// A rest is selected for being replaced, see isRestSelected().
    /// @param voice Index of the voice, which becomes the active one.
    /// @param event Index of the event within the voice.
    void selectEvent(int voice, std::size_t event);

    /// @brief Tells whether the next input replaces the current event, a rest.
    /// @return True if the cursor stands before the current rest instead of behind it.
    bool isRestSelected() const { return m_state.restSelected; }

    /// @brief Selects all events from the current one to the given one.
    ///
    /// If they are in different voices, this includes those between them. The selection then
    /// has the events that start in the time that both events span together.
    /// @param voice Index of the voice; ignored if it is hidden.
    /// @param event Index of the event within the voice.
    void extendSelection(int voice, std::size_t event);

    /// @brief Selects all events of some voices that start in a span of time.
    ///
    /// An event that started earlier is left out, even if it is still sounding. If there is
    /// nothing to select, the selection does not change.
    /// @param firstVoice Index of the first voice. Hidden voices are left out.
    /// @param lastVoice  Index of the last voice, which is included.
    /// @param start      Start in ticks from the start of the score.
    /// @param end        End in ticks from the start of the score.
    void selectTimes(int firstVoice, int lastVoice, int start, int end);

    /// @brief Selects everything in all voices that are shown.
    void selectAll();

    /// @brief Moves the end of the selection, or starts one next to the cursor.
    /// @param delta Number of events; negative to go back.
    void extendSelectionBy(int delta);

    /// @brief A range of events within the active voice.
    struct Selection
    {
        std::size_t first = 0; ///< Index of the first event.
        std::size_t last = 0;  ///< Index of the last event, which is included.
    };

    /// @brief A range of events in any voice.
    struct VoiceSelection
    {
        int voice = 0;   ///< Index of the voice.
        Selection range; ///< The events.
    };

    /// @brief Tells which events of the active voice are selected.
    ///
    /// If anything is selected, that includes events of the active voice.
    /// @return The selected range, or nothing.
    std::optional<Selection> selection() const;

    /// @brief Tells which events of all voices are selected.
    /// @return The selected ranges from top to bottom, one for each voice that has any.
    std::vector<VoiceSelection> selectedVoices() const;

    /// @brief Finds the start of an event.
    /// @param voice Index of the voice.
    /// @param event Index of the event within the voice.
    /// @return Time in ticks from the start of the score.
    int timeOf(int voice, std::size_t event) const;

    /// @brief Tells which events a marking applies to.
    /// @return The selection, or else the current event if there is one.
    std::optional<Selection> currentRange() const;

    /// @brief Tells where the selection starts, in the voice that is first, or the cursor waits.
    /// @return Time in ticks from the start of the score.
    int selectionTime() const;

    /// @brief Tells where currentRange() starts or the cursor waits.
    /// @return Time in ticks from the start of the score.
    int currentTime() const;

    /// @brief Places the cursor at the start of a measure the voice has not reached yet.
    ///
    /// The next input fills the space before it with rests. If the voice already reaches
    /// the measure, the cursor goes to the end of the voice.
    /// @param voice   Index of the voice, which becomes the active one.
    /// @param measure Index of the measure.
    void startAtMeasure(int voice, int measure);

    /// @brief Tells whether the cursor waits in a measure the voice has not reached yet.
    /// @return Index of that measure, or nothing.
    std::optional<int> startMeasure() const { return m_state.startMeasure; }

    /// @brief Selects the next or previous event.
    ///
    /// The cursor also stops at both ends and between a rest and a note, without anything
    /// being selected.
    /// @param delta Positive to go on, negative to go back; always a single step.
    void moveCursor(int delta);

    /// @brief Handles a key of the piano.
    ///
    /// Inserts a note, or in chord mode adds the pitch to the current note or removes it,
    /// except for the last one. In change mode without chord mode, a selected note gets this
    /// pitch instead.
    /// @param midi MIDI number of the key.
    void pressKey(int midi);

    /// @brief Enters a note by its letter, in the same way as pressKey().
    ///
    /// The note belongs to the key signature, so that it has no accidental. Of all octaves, it
    /// gets the one closest to a selected note, or else to the last note before the cursor. Of a
    /// chord, the highest note counts.
    /// @param letter Position within the octave, from 0 for C to 6 for B.
    void pressLetter(int letter);

    /// @brief Chooses the octave of the note that was just entered with pressLetter().
    ///
    /// This replaces what the letter did, so that both are undone together. It can be called
    /// again to correct the octave. Any other change, or moving the cursor, ends this.
    /// @param octave Number of the octave, 4 for the one from middle C on.
    /// @return False if no letter came before, or the piano does not have this note.
    bool pressOctave(int octave);

    /// @brief Moves the selected notes or else the current one, unless one would leave the range
    ///        of a piano.
    /// @param semitones Distance; negative to move down.
    void transpose(int semitones);

    /// @brief Tells whether there is anything to transpose.
    /// @return True if there is a note in the selection, or else if the current event is one.
    bool canTranspose() const;

    /// @brief Tells whether there are notes in the selection.
    /// @return True if notes are selected, rather than just rests.
    bool hasSelectedNotes() const;

    /// @brief Inserts a rest of the length chosen in input().
    void insertRest();

    /// @brief Inserts a rest, or turns all selected notes into rests if several events are
    ///        selected. Those keep their length.
    ///
    /// Like notes, it takes the place of rests at the cursor. It is shortened if a note
    /// follows too soon, so that this one does not move.
    /// @param value Length of the rest. If it is for a triplet, a new one starts with it.
    void insertRest(NoteValue value);

    /// @brief Deletes the selection, a selected sign or the current event.
    ///
    /// Notes turn into rests, so that later notes keep their time. Rests, and notes that
    /// nothing follows, are removed. Rests in several voices are only removed if what follows
    /// moves equally far in each of them.
    void deleteCurrent();

    /// @brief Copies the selection with its markings, for paste(). Does not change the score.
    void copy();

    /// @brief Copies the selection and deletes it, see deleteCurrent().
    void cut();

    /// @brief Tells whether there is anything to paste.
    /// @return True after something was copied, even from another score.
    bool canPaste() const { return !m_clipboard.empty(); }

    /// @brief Puts what was copied at the start of the selection, or else at the cursor.
    ///
    /// It replaces what is there for the same time, so that everything behind it stays. The
    /// first voice goes into the first selected or the active one, further ones into those
    /// shown below. The cursor then stands behind it, ready to paste again.
    /// @return Number of voices left out, as there are not enough below.
    int paste();

    /// @brief Switches a hairpin on or off for all selected events, or else the current one.
    /// @param hairpin Crescendo or diminuendo.
    void toggleHairpin(Hairpin hairpin);

    /// @brief Switches a loudness marking on or off at the first selected event of each voice,
    ///        or else at the current one.
    /// @param dynamic The marking. It replaces any other one there.
    void toggleDynamic(Dynamic dynamic);

    /// @brief Tells whether there are notes to be tied.
    /// @return True if a selected event has a pitch in common with the next selected one. A
    ///         single event is tied to the next one, or else to the previous one.
    bool canTie() const { return !tiePlaces().empty(); }

    /// @brief Tells whether the notes that can be tied already are.
    /// @return True if all of them are.
    bool isTied() const;

    /// @brief Ties the notes of the same pitch, see canTie(), or removes these ties.
    ///
    /// A tie disappears if its notes do not follow each other any more, or if only one of them
    /// changes its pitch.
    void toggleTie();

    /// @brief Tells whether a slur can be added or removed.
    /// @return True if several notes are selected in a voice, or a single one that has a slur
    ///         or a note behind it.
    bool canSlur() const { return !slurPlaces().empty(); }

    /// @brief Tells whether toggleSlur() removes slurs.
    /// @return True if there are slurs exactly over what is selected, or over a single note.
    bool isSlurred() const;

    /// @brief Adds a slur from the first to the last selected note of each voice, or removes it.
    ///
    /// Slurs that it overlaps are removed. With a single note, it leads to the next one.
    void toggleSlur();

    /// @brief Switches a fermata on or off for all selected events, or else the current one.
    void toggleFermata();

    /// @brief Switches an articulation on or off for all selected notes, or else the current one.
    ///
    /// Those that contradict it are removed.
    /// @param articulation The articulation.
    void toggleArticulation(Articulation articulation);

    /// @brief Tells whether all selected notes, or else the current one, have an articulation.
    /// @param articulation The articulation.
    /// @return False if one does not have it, or if there are only rests.
    bool hasArticulation(Articulation articulation) const;

    /// @brief Tells whether there is a note that can have articulations.
    /// @return False if nothing or only rests are selected.
    bool canHaveArticulations() const;

    /// @brief Selects a sign of a bar, instead of notes and rests.
    /// @param place The sign; ignored if it is not there.
    void selectMark(const MarkPlace& place);

    /// @brief Tells which sign is selected.
    /// @return The sign, or nothing.
    const std::optional<MarkPlace>& selectedMark() const { return m_state.mark; }

    /// @brief Tells whether there is an element that text can belong to.
    /// @return True if a sign other than a repeat or ending is selected, or there is a current event.
    bool canHaveText() const
    {
        if (!selectedMark())
            return currentEvent() != nullptr;
        return !isRepeat(selectedMark()->mark) && !isEnding(selectedMark()->mark);
    }

    /// @brief Gives the text of the selected sign, or else the first selected or current event.
    /// @return The text in UTF-8; empty if there is none.
    std::string text() const;

    /// @brief Changes the text of the same element.
    /// @param text The text in UTF-8, in a single line; empty to remove it.
    void setText(const std::string& text);

    /// @brief Gives the lyrics of the active voice.
    /// @return The text of each verse, as for parseLyrics().
    std::vector<std::string> lyrics() const;

    /// @brief Changes the lyrics of the active voice, in one step.
    /// @param verses The text of each verse, as for parseLyrics().
    void setLyrics(const std::vector<std::string>& verses);

    /// @brief Finds the syllable of the current event in lyrics().
    /// @param verse The verse, from 0.
    /// @return Where it starts in the text, in bytes.
    std::size_t lyricsPosition(int verse) const;

    /// @brief Switches a sign on or off at currentMeasure(). Its text goes away with it.
    ///
    /// An ending applies to all bars with selected notes, or to those of the selected ending. It
    /// replaces the other ending there.
    /// @param mark The sign.
    void toggleMark(Mark mark);

    /// @brief Gives the names and volumes of all voices, and which ones are shown.
    /// @return One entry for each voice.
    std::vector<VoiceEntry> voiceEntries() const;

    /// @brief Changes the names and volumes of all voices and which ones are shown, in one step.
    ///
    /// If the active voice gets hidden, the closest one that is shown becomes active. For a
    /// change of the instrument, see setVoices().
    /// @param entries One entry for each voice; ignored if there are more or fewer, or if
    ///                none is shown.
    void setVoiceEntries(const std::vector<VoiceEntry>& entries);

    /// @brief One voice of a new arrangement of the voices.
    struct VoicePlan
    {
        int from = -1;    ///< Index of the voice so far, or -1 for one that is added.
        VoiceEntry entry; ///< Its name and volume, and whether it is shown.
    };

    /// @brief Adds, removes, reorders and renames the voices, all in one step.
    ///
    /// A voice that no entry comes from is removed with its notes. If a voice gets another
    /// instrument, its notes stay as they are written. If it is the only voice, its key does, too.
    /// An added voice gets a bass
    /// clef and no notes, or the clef of the voice above if it shares its staff. The active voice stays the same one as long as it is still there;
    /// otherwise the closest one that is shown takes its place.
    /// @param plan One entry for each voice, from top to bottom. Ignored if it is empty, longer
    ///             than #kMaxVoices, names a voice that does not exist or names one twice, or
    ///             if none of its entries is shown.
    void setVoices(const std::vector<VoicePlan>& plan);

    /// @brief Shows all voices.
    void showAllVoices();

    /// @brief Hides all voices but the active one.
    void showOnlyActiveVoice();

    /// @brief Changes the volume of the active voice.
    ///
    /// Repeated changes, as from moving a slider, are undone in one step.
    /// @param volume In percent, limited to the allowed range.
    void setVolume(int volume);

    /// @brief Makes the active voice stand out: it gets the full volume, the others
    ///        #kBackgroundVolume.
    void focusActiveVoice();

    /// @brief Gives all voices the full volume.
    void resetVolumes();

    /// @brief Changes whether a sheet with some of the voices joins bars of rest.
    /// @param joinsRests See Score::joinsRests.
    void setJoinsRests(bool joinsRests);

    /// @brief Where another clef, key signature or time signature applies.
    ///
    /// It always ends where the next one starts.
    enum class Extent
    {
        Section, ///< Wherever the present one applies, which is the whole score without changes.
        FromHere ///< From changeTime() on, or from the start of its measure for signatures.
    };

    /// @brief Tells for which place the signatures and clefs are changed.
    /// @return The start of the selection or of the bar of the selected sign, or else the time
    ///         where the next input goes; in ticks from the start of the score.
    int changeTime() const;

    /// @brief Tells for which measure the signatures are changed.
    /// @return Index of the measure at changeTime().
    int changeMeasure() const { return m_state.score.measureAt(changeTime()); }

    /// @brief Finds the key signature that the next note follows.
    /// @return The one on the staff of the active voice, in the measure that the note goes into.
    KeySignature inputKey() const;

    /// @brief Finds the key signature to show to the user, and that setKey() compares with.
    /// @param measure Index of the measure.
    /// @return The one on the staff of the active voice.
    KeySignature shownKeyAt(int measure) const;

    /// @brief Switches between concert pitch and what the players read.
    /// @param isSet The new value of Score::isConcertPitch.
    void setConcertPitch(bool isSet);

    /// @brief Changes the clef of the active voice, and of the other one on its staff.
    ///
    /// Later changes of the notes do not move a clef, just like a tempo mark.
    /// @param clef   The new clef. The pitches stay the same.
    /// @param extent Where it applies.
    void setClef(Clef clef, Extent extent = Extent::Section);

    /// @brief Changes the key signature of all voices.
    ///
    /// All notes keep their sound. Those that belong to the new key are written as such, for
    /// example D sharp as E flat in E flat major. Input::preferFlats follows the key. Notes tied
    /// to an earlier one are written like that one.
    /// @param key    The new key signature, within its limits. Like shownKeyAt(), it is the one
    ///               for the active voice.
    /// @param extent Where it applies.
    void setKey(KeySignature key, Extent extent = Extent::Section);

    /// @brief Moves the whole score to another key, including hidden voices.
    ///
    /// Notes keep their role in the key: F sharp in D major becomes B flat in G flat major.
    /// Those that would need a double sharp or flat are written in a simpler way. Between keys
    /// that sound the same, only the spelling changes. Input::preferFlats follows the key. Later
    /// key signatures move equally far.
    /// @param key  The new key signature at the start, within its limits, as for setKey().
    /// @param isUp Whether to move the notes up instead of down, by less than an octave.
    /// @return False if a note would leave the range of a piano; then nothing changes.
    bool transposeTo(KeySignature key, bool isUp);

    /// @brief Changes the time signature of all voices.
    ///
    /// Later signatures and signs for jumps stay at the bar with the same number. An upbeat that
    /// is no longer shorter than a bar loses as many whole bars as it has, so that the barline
    /// behind it stays.
    /// @param time   The new time signature. Only the barlines move, not the notes.
    /// @param extent Where it applies.
    void setTimeSignature(TimeSignature time, Extent extent = Extent::Section);

    /// @brief Starts the score with an incomplete bar, in all voices.
    ///
    /// Only the barlines move, not the notes. Signs for jumps and changes of the signatures stay
    /// at the bar with the same number, see Score::barNumber().
    /// @param ticks Length of the upbeat, 0 for none; ignored if not shorter than a bar.
    void setUpbeat(int ticks);

    /// @brief Sets or removes the tempo mark at selectionTime().
    ///
    /// Repeated changes, as from moving a slider, are undone in one step.
    /// @param tempo Quarter notes per minute, limited to the allowed range; nothing to
    ///              remove the mark.
    void setTempo(std::optional<int> tempo);

    /// @brief Finds the tempo mark at selectionTime().
    /// @return Quarter notes per minute, or nothing if there is no mark at that time.
    std::optional<int> tempoMark() const;

    /// @brief Changes the paper of the score.
    /// @param paper The new size.
    void setPaper(PaperSize paper);

    /// @brief Changes the text above the music.
    /// @param heading The new text.
    void setHeading(const Heading& heading);

    /// @brief Tells whether undo() has an effect.
    /// @return True if there is a change to take back.
    bool canUndo() const { return !m_undo.empty(); }

    /// @brief Tells whether redo() has an effect.
    /// @return True if there is an undone change to restore.
    bool canRedo() const { return !m_redo.empty(); }

    /// @brief Takes back the last change, including the cursor position.
    void undo();

    /// @brief Restores the last change taken back by undo().
    void redo();

    /// @brief Starts over with another score and clears the undo history.
    /// @param score The new score. It counts as saved.
    void load(Score score);

    /// @brief Replaces the score by one with changes that have not been saved, see isModified().
    /// @param score The new score.
    void restoreUnsaved(Score score);

    /// @brief Identifies the content of the score.
    /// @return A number that is different after every change.
    int revision() const { return m_state.revision; }

    /// @brief Tells whether there is anything to save.
    /// @return True if the score differs from the last loaded or saved one.
    bool isModified() const { return m_state.revision != m_savedRevision; }

    /// @brief Remembers the current score as the saved one, see isModified().
    void markSaved();

    /// @brief Called after every change of the score, the cursor or the input settings.
    std::function<void()> onChange;

private:
    /// @brief Everything that undo() restores.
    struct State
    {
        Score score;              ///< The score itself.
        int voice = 0;            ///< Index of the active voice.
        std::size_t cursor = 0;   ///< Number of events before the cursor.
        bool isSelected = false;  ///< Whether the current event is, or the range up to #anchor.
        bool restSelected = false;         ///< The next input replaces the current rest.
        std::optional<std::size_t> anchor; ///< Other end of a selected range.
        std::vector<VoiceSelection> others; ///< What is selected in other voices, by voice.
        /// @brief Where a selection of several voices started, if that is not #anchor.
        std::optional<std::size_t> corner;
        std::optional<MarkPlace> mark;     ///< The selected sign; no event is selected then.
        std::optional<int> startMeasure;   ///< Measure where the cursor waits, if not reached yet.
        int revision = 0;                  ///< Identifies the content of the score.
    };

    /// @brief An entry of the undo history.
    ///
    /// The events of the voices are kept apart from the rest. Entries share those of the
    /// voices that did not change between them, as a large score would need too much memory
    /// otherwise.
    struct Snapshot
    {
        State state; ///< The state, with empty voices.
        std::vector<std::shared_ptr<const std::vector<Event>>> events; ///< By voice.
    };

    /// @brief A note entered with pressLetter().
    struct TypedLetter
    {
        int letter = 0;          ///< Position within the octave, from 0 for C to 6 for B.
        int alter = 0;           ///< Its alteration, which follows from the key signature.
        bool hasChanged = false; ///< Whether it changed the score, which then can be undone.
    };

    /// @brief Events of a voice that were copied.
    struct Excerpt
    {
        int row = 0;               ///< Number of shown voices above it, from the first one.
        int offset = 0;            ///< Ticks from the start of the selection.
        std::vector<Event> events; ///< The events, one after the other.
        /// @brief What the notes are written for.
        InstrumentKind instrument = InstrumentKind::AsWritten;
    };

    /// @brief Leaves nothing selected, without a notification.
    void deselect();

    /// @brief Does the work of selectTimes(), without a notification.
    /// @param firstVoice Index of the first voice.
    /// @param lastVoice  Index of the last voice.
    /// @param start      Start in ticks.
    /// @param end        End in ticks.
    /// @return False if there is nothing to select.
    bool selectSpan(int firstVoice, int lastVoice, int start, int end);

    /// @brief Tells whether the selection has more than one event.
    /// @return True for several events in one voice or several.
    bool isSeveralSelected() const;

    /// @brief Finds what a change applies to.
    /// @return The selected ranges, or else the current event; empty if there is none.
    std::vector<VoiceSelection> currentVoices() const;

    /// @brief Calls a function for every event of currentVoices(), to change it.
    /// @param change The function.
    void changeEvents(const std::function<void(Event&)>& change);

    /// @brief An event with notes that can be tied to the next one.
    struct TiePlace
    {
        int voice = 0;              ///< Index of the voice.
        std::size_t event = 0;      ///< Index of the event.
        std::vector<Pitch> pitches; ///< The pitches that both have.
    };

    /// @brief Finds what toggleTie() applies to.
    /// @return The places, empty if there are none.
    std::vector<TiePlace> tiePlaces() const;

    /// @brief A slur and its voice.
    struct SlurPlace
    {
        int voice = 0; ///< Index of the voice.
        Slur slur;     ///< The slur, whether it is there already or not.
    };

    /// @brief Finds what toggleSlur() applies to.
    /// @return The slurs, at most one for each voice.
    std::vector<SlurPlace> slurPlaces() const;

    /// @brief Removes events. Slurs that end within them end before them instead.
    /// @param voice Index of the voice.
    /// @param range The events.
    void eraseEvents(int voice, const Selection& range);

    /// @brief Tells whether removing events keeps the voices together.
    /// @param ranges The events.
    /// @return True if all voices that go on behind them lose the same span of time.
    bool canRemove(const std::vector<VoiceSelection>& ranges) const;

    /// @brief Replaces what a voice has in a span of time.
    ///
    /// Notes that reach into it end there; what is left of those reaching beyond it becomes
    /// rests. So does the rest of a triplet that is partly within it.
    /// @param voice    Index of the voice.
    /// @param start    Start of the span in ticks. Rests lead there if the voice ends earlier.
    /// @param inserted The new events, whose length is that of the span.
    void replaceFrom(int voice, int start, const std::vector<Event>& inserted);

    /// @brief Creates an entry for the undo history from the current state.
    /// @return The entry.
    Snapshot takeSnapshot();

    /// @brief Replaces the current state by an earlier or later one, without a notification.
    /// @param snapshot The state.
    void replaceState(Snapshot snapshot);

    /// @brief Goes back or forward to another state.
    /// @param from The part of the history to take the last entry of; it must not be empty.
    /// @param to   Receives the current state.
    void restore(std::vector<Snapshot>& from, std::vector<Snapshot>& to);

    /// @brief Gives write access to the events of the active voice.
    /// @return The events. Call checkpoint() before changing them.
    std::vector<Event>& activeEvents() { return m_state.score.voices[m_state.voice].events; }

    /// @brief Moves or removes voices. Call checkpoint() before.
    /// @param order For each voice afterwards, its index so far.
    void rearrange(const std::vector<int>& order);

    /// @brief Finds a voice that can become active.
    /// @param voice Index of the preferred voice.
    /// @return This one or the closest one that is shown, above if possible.
    int shownVoiceNear(int voice) const;

    /// @brief Tells where the next note goes, or the one that it changes.
    /// @return Time in ticks from the start of the score.
    int inputTime() const;

    /// @brief Moves the signs for jumps and the changes of the signatures to other measures.
    /// @param first Index of the first measure to consider.
    /// @param delta Number of measures to move on; negative to go back, at most to the start.
    void moveMarks(int first, int delta);

    /// @brief Finds the bars that an ending would apply to.
    /// @return The first and the last measure.
    std::pair<int, int> measuresForEnding() const;

    /// @brief Switches an ending on or off, see toggleMark().
    /// @param mark The ending.
    void toggleEnding(Mark mark);

    /// @brief Fills a time span with rests that respect bars and beats.
    /// @param start Start in ticks from the start of the score.
    /// @param end   End in ticks from the start of the score.
    /// @return The rests in order.
    std::vector<Event> restsBetween(int start, int end) const;

    /// @brief Adds the rests needed to reach startMeasure(), if the cursor waits there.
    void fillUpToStartMeasure();

    /// @brief Enters a note; see pressKey().
    /// @param pitch The pitch, as it is to be written.
    void enterPitch(const Pitch& pitch);

    /// @brief Finds the height that the next note is probably close to; see pressLetter().
    /// @return Diatonic position as in Pitch::step. Without a note before the cursor, it is the
    ///         middle line of the staff.
    int referenceStep() const;

    /// @brief Tells whether a voice can have a note.
    /// @param voice Index of the voice.
    /// @param midi  MIDI number of the key that sounds.
    /// @return False if the piano does not have it, or if it would be written too low for a file.
    bool canHave(int voice, int midi) const;

    /// @brief Keeps the key signatures on the staff of the only voice after its instrument has
    ///        changed. Those of the score move instead.
    ///
    /// With several voices, or in concert pitch, this does nothing.
    /// @param before The earlier instrument of the voice.
    void keepStaffKey(InstrumentKind before);

    /// @brief Changes the length of all selected notes, or of a single selected rest.
    /// @param value The new length.
    void changeLength(NoteValue value);

    /// @brief Changes the length of one event.
    ///
    /// Rests behind it make up for the difference. Later notes only move if there are not
    /// enough of them. Within a triplet nothing moves: the event gets as long as it can.
    /// @param voice Index of the voice.
    /// @param index Index of the event within the voice.
    /// @param value The new length.
    /// @return How many events were added behind it, or removed if negative.
    int changeLength(int voice, std::size_t index, NoteValue value);

    /// @brief Changes the length of all notes in a range. Rests between them fill the time.
    /// @param selected The events.
    /// @param value    The new length.
    /// @return Index of the last event of the range, which has the same first one.
    std::size_t changeLengths(const VoiceSelection& selected, NoteValue value);

    /// @brief Replaces some events by others of any length, not by parts of a triplet.
    ///
    /// Rests behind them make up for the difference. Later notes only move if there are not
    /// enough of them.
    /// @param voice   Index of the voice.
    /// @param range   The old events.
    /// @param changed The new events, at least one.
    /// @return How many events were added behind the new ones, or removed if negative.
    int replaceEvents(int voice, const Selection& range, const std::vector<Event>& changed);

    /// @brief Tells whether changeTriplets() would do anything.
    /// @param on Whether to create triplets, or to turn them into normal notes.
    /// @return True if there are events for that in the selection.
    bool canChangeTriplets(bool on) const;

    /// @brief Turns the selected notes into triplets, or their triplets into normal notes.
    /// @param on Whether to create triplets.
    void changeTriplets(bool on);

    /// @brief Turns notes into triplets. They keep their order and get shorter.
    /// @param selected The events. Those in triplets stay as they are.
    /// @return The same events after the change.
    Selection makeTriplets(const VoiceSelection& selected);

    /// @brief Turns triplets into normal notes, which get longer.
    /// @param selected The events. Triplets that are only partly among them change as a whole.
    /// @return The same events after the change.
    Selection dissolveTriplets(const VoiceSelection& selected);

    /// @brief Turns triplets without any notes left into single rests.
    /// @param selected The events whose triplets to consider.
    /// @return The same events after the change.
    Selection joinTripletRests(const VoiceSelection& selected);

    /// @brief Lets the selection in the active voice follow after events have been replaced.
    /// @param range Where the selected events are now.
    void moveSelection(const Selection& range);

    /// @brief Turns all selected notes into rests.
    void clearSelectedNotes();

    /// @brief Tells where the next input goes.
    /// @return Time in ticks from the start of the score.
    int cursorTime() const;

    /// @brief Finds the cursor position for a time.
    /// @param voice Index of the voice.
    /// @param time  Time in ticks from the start of the score.
    /// @return Number of events that end at or before this time.
    std::size_t cursorAt(int voice, int time) const;

    /// @brief Inserts an event at the cursor, using up rests that stand there.
    /// @param event The note or rest. It is shortened if a note follows too soon.
    void insert(Event event);

    /// @brief Adds the current state to the undo history. Call before every change.
    void checkpoint();

    /// @brief Brings the note value in line with the selection and calls #onChange.
    void notify();

    State m_state;                      ///< The current state.
    Input m_input;                      ///< Settings for the next input.
    std::vector<Excerpt> m_clipboard;   ///< What was copied, by voice.
    std::vector<Snapshot> m_undo;       ///< Earlier states, the latest one last.
    std::vector<Snapshot> m_redo;       ///< Undone states, the next one to restore last.
    std::vector<std::shared_ptr<const std::vector<Event>>> m_shared; ///< Of the last snapshot.
    std::optional<TypedLetter> m_typedLetter; ///< The letter, if that was the last input.
    std::optional<int> m_changingTempo; ///< Time of the tempo mark, if that was the last change.
    std::optional<int> m_changingVolume; ///< The voice, if its volume was the last change.
    int m_lastRevision = 0;             ///< The highest revision used so far.
    int m_savedRevision = 0;            ///< Revision of the last loaded or saved score.
};
