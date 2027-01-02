/// @file
/// @brief Tests for the score and for editing it.

#include "core/Editor.h"
#include "core/Lyrics.h"

#include <gtest/gtest.h>

#include <functional>
#include <map>
#include <random>
#include <set>
#include <string>
#include <vector>

TEST(ScoreTest, Pitches)
{
    EXPECT_EQ(Pitch::fromMidi(60, false), (Pitch{28, 0}));
    EXPECT_EQ(Pitch::fromMidi(61, false), (Pitch{28, 1}));
    EXPECT_EQ(Pitch::fromMidi(61, true), (Pitch{29, -1}));
    for (int midi = 36; midi <= 84; ++midi)
        for (bool flats : {false, true})
            EXPECT_EQ(Pitch::fromMidi(midi, flats).midi(), midi);
}

TEST(ScoreTest, PitchNames)
{
    EXPECT_EQ(Pitch::fromMidi(36, false).name(), "C2");
    EXPECT_EQ(Pitch::fromMidi(59, false).name(), "B3");
    EXPECT_EQ(Pitch::fromMidi(76, true).name(), "E5");
    EXPECT_EQ(Pitch::fromMidi(66, false).name(), "F\xe2\x99\xaf" "4");
    EXPECT_EQ(Pitch::fromMidi(66, true).name(), "G\xe2\x99\xad" "4");
}

TEST(ScoreTest, KeySignatureSpelling)
{
    const KeySignature none, dMajor{2}, eFlatMajor{-3}, cSharpMajor{7}, cFlatMajor{-7};
    const auto scale = [](KeySignature key) {
        std::string result;
        for (int letter = 0; letter < 7; ++letter)
            result += "b.#"[key.alterOf(28 + letter) + 1];
        return result; // from C to B
    };
    EXPECT_EQ(scale(none), ".......");
    EXPECT_EQ(scale(dMajor), "#..#...");
    EXPECT_EQ(scale(eFlatMajor), "..b..bb");
    EXPECT_EQ(scale(cSharpMajor), "#######");
    EXPECT_EQ(scale(cFlatMajor), "bbbbbbb");

    EXPECT_EQ(dMajor.spell(66, true), (Pitch{31, 1}));       // F sharp, even if flats are preferred
    EXPECT_EQ(dMajor.spell(63, true), (Pitch{30, -1}));      // E flat is not in D major
    EXPECT_EQ(dMajor.spell(63, false), (Pitch{29, 1}));      // D sharp neither
    EXPECT_EQ(eFlatMajor.spell(63, false), (Pitch{30, -1})); // E flat
    EXPECT_EQ(cSharpMajor.spell(60, false), (Pitch{27, 1})); // B sharp, in the octave below
    EXPECT_EQ(cFlatMajor.spell(59, true), (Pitch{28, -1}));  // C flat, in the octave above
    for (int fifths = -7; fifths <= 7; ++fifths)
        for (int midi = 21; midi <= 108; ++midi)
            EXPECT_EQ(KeySignature{fifths}.spell(midi, fifths % 2 == 0).midi(), midi);
}

TEST(ScoreTest, KeySignatureAccidentals)
{
    Editor editor;
    editor.setKey({2});
    // F sharp, F, F, F sharp in the first bar; F in the second one.
    for (const int key : {66, 65, 65, 66, 65})
        editor.pressKey(key);
    const auto accidentals = [&] {
        std::string result;
        for (const Measure& measure : buildMeasures(editor.score()))
            for (const Part& part : measure.parts)
                result += part.accidentals[0] ? "b.#"[*part.accidentals[0] + 1] : '-';
        return result;
    };
    EXPECT_EQ(accidentals(), "-.-#.");
    editor.setKey({0});
    EXPECT_EQ(accidentals(), "#.-#-");
}

TEST(ScoreTest, SetKey)
{
    Editor editor;
    const auto names = [&] {
        std::string result;
        for (const Event& event : editor.events())
            for (const Pitch& pitch : event.pitches)
                result += (result.empty() ? "" : " ") + pitch.name();
        return result;
    };
    editor.setKey({0}); // no change
    editor.setKey({8}); // does not exist
    EXPECT_FALSE(editor.canUndo());

    for (const int key : {63, 63, 61, 60})
        editor.pressKey(key);
    editor.selectEvent(0, 0);
    editor.toggleTie();
    EXPECT_EQ(names(), "D♯4 D♯4 C♯4 C4");
    editor.setKey({-3}); // C sharp does not belong to it, so it stays
    EXPECT_EQ(names(), "E♭4 E♭4 C♯4 C4");
    EXPECT_TRUE(isTiedFromPrevious(editor.events(), 1, {30, -1}));
    EXPECT_TRUE(editor.input().preferFlats);
    editor.undo();
    EXPECT_EQ(names(), "D♯4 D♯4 C♯4 C4");
    EXPECT_EQ(editor.score().key, KeySignature{});
    editor.redo();
    EXPECT_EQ(editor.score().key, KeySignature{-3});

    // Typed letters are notes of the key, also with an octave. The arrows leave it.
    editor.load(Score{});
    editor.setKey({2});
    EXPECT_FALSE(editor.input().preferFlats);
    editor.pressLetter(3);
    EXPECT_EQ(names(), "F♯4");
    EXPECT_TRUE(editor.pressOctave(5));
    EXPECT_EQ(names(), "F♯5");
    editor.transpose(-1);
    EXPECT_EQ(names(), "F5");
    editor.transpose(1);
    EXPECT_EQ(names(), "F♯5");
}

TEST(ScoreTest, TransposeScore)
{
    Editor editor;
    const auto names = [&] {
        std::string result;
        for (const Voice& voice : editor.score().voices)
            for (const Event& event : voice.events)
                for (const Pitch& pitch : event.pitches)
                    result += (result.empty() ? "" : " ") + pitch.name();
        return result;
    };
    editor.setKey({2});
    for (const int key : {66, 66, 62, 68}) // G sharp is not in D major
        editor.pressKey(key);
    editor.selectEvent(0, 0);
    editor.toggleTie();
    editor.addVoice();
    editor.pressKey(50);
    std::vector<VoiceEntry> entries = editor.voiceEntries();
    entries[0].isShown = false; // moves nevertheless
    editor.setVoiceEntries(entries);
    const std::string original = "F♯4 F♯4 D4 G♯4 D3";
    ASSERT_EQ(names(), original);

    EXPECT_TRUE(editor.transposeTo({-6}, true)); // G flat major
    EXPECT_EQ(names(), "B♭4 B♭4 G♭4 C5 G♭3");
    EXPECT_EQ(editor.score().key, KeySignature{-6});
    EXPECT_TRUE(editor.input().preferFlats);
    EXPECT_TRUE(isTiedFromPrevious(editor.score().voices[0].events, 1, {34, -1}));
    editor.undo(); // all in one step
    EXPECT_EQ(names(), original);
    EXPECT_EQ(editor.score().key, KeySignature{2});
    EXPECT_TRUE(editor.transposeTo({0}, false));
    EXPECT_EQ(names(), "E4 E4 C4 F♯4 C3");
    editor.undo();

    // Would need a double sharp
    EXPECT_TRUE(editor.transposeTo({7}, false));
    EXPECT_EQ(names(), "E♯4 E♯4 C♯4 G4 C♯3");
    editor.undo();

    // Too low, or nothing to do
    editor.pressKey(22);
    EXPECT_FALSE(editor.transposeTo({0}, false));
    EXPECT_EQ(editor.score().key, KeySignature{2});
    editor.undo();
    EXPECT_EQ(names(), original);
    EXPECT_TRUE(editor.transposeTo({2}, true));
    EXPECT_EQ(names(), original);

    // From any key to any other, the notes of the scale stay notes of the scale.
    for (int from = -7; from <= 7; ++from)
        for (int to = -7; to <= 7; ++to)
            for (const bool isUp : {true, false})
            {
                SCOPED_TRACE(testing::Message() << from << " to " << to << (isUp ? " up" : ""));
                Editor scale;
                scale.setKey({from});
                for (int letter = 0; letter < 7; ++letter)
                    scale.pressLetter(letter);
                const std::vector<Event> before = scale.events();
                ASSERT_TRUE(scale.transposeTo({to}, isUp));
                int distance = KeySignature{from}.semitonesUpTo({to});
                if (!isUp && distance > 0)
                    distance -= 12;
                for (std::size_t i = 0; i < before.size(); ++i)
                {
                    const Pitch& pitch = scale.events()[i].pitches[0];
                    EXPECT_EQ(pitch.midi(), before[i].pitches[0].midi() + distance);
                    EXPECT_EQ(pitch.alter, scale.score().key.alterOf(pitch.step));
                }
            }
}

TEST(ScoreTest, BarlineSplitting)
{
    Editor editor;
    editor.setInput({{2, true}, false, false});
    editor.pressKey(61);
    editor.pressKey(61); // crosses the barline: quarter tied to half

    const auto measures = buildMeasures(editor.score());
    EXPECT_EQ(measures.size(), 2u);
    EXPECT_EQ(measures[0].ticks[0], 192);
    EXPECT_EQ(measures[0].parts.size(), 2u);
    EXPECT_EQ(measures[0].parts[1].value, (NoteValue{4, false}));
    EXPECT_TRUE(measures[0].parts[1].tiedToNext);
    EXPECT_EQ(measures[1].parts[0].value, (NoteValue{2, false}));
    EXPECT_FALSE(measures[1].parts[0].tiedToNext);

    EXPECT_EQ(measures[0].parts[0].accidentals[0], 1);
    EXPECT_FALSE(measures[0].parts[1].accidentals[0]);
    EXPECT_FALSE(measures[1].parts[0].accidentals[0]);
}

TEST(ScoreTest, NoTicksLost)
{
    for (TimeSignature time : {TimeSignature{4, 4}, {3, 4}, {2, 4}, {6, 8}})
    {
        Editor editor;
        editor.setTimeSignature(time);
        int expected = 0;
        for (int round = 0; round < 3; ++round)
            for (int denominator : {16, 1, 8, 2, 4})
                for (bool dotted : {true, false})
                {
                    editor.setInput({{denominator, dotted}, false, false});
                    editor.pressKey(60);
                    expected += NoteValue{denominator, dotted}.ticks();
                }

        const auto measures = buildMeasures(editor.score());
        int total = 0;
        for (std::size_t i = 0; i < measures.size(); ++i)
        {
            int sum = 0;
            for (const Part& part : measures[i].parts)
                sum += part.value.ticks();
            EXPECT_EQ(sum, measures[i].ticks[0]);
            EXPECT_TRUE(i + 1 == measures.size() ? sum < time.ticks() : sum == time.ticks());
            total += sum;
        }
        EXPECT_EQ(total, expected);
    }
}

TEST(ScoreTest, NaturalSign)
{
    Editor editor;
    editor.pressKey(61);
    editor.pressKey(60);
    editor.pressKey(60);
    const auto parts = buildMeasures(editor.score())[0].parts;
    EXPECT_EQ(parts[0].accidentals[0], 1);
    EXPECT_EQ(parts[1].accidentals[0], 0);
    EXPECT_FALSE(parts[2].accidentals[0]);
}

TEST(ScoreTest, Editing)
{
    Editor editor;
    editor.pressKey(60);
    editor.setInput({{4, false}, true, false});
    editor.pressKey(67);
    editor.pressKey(64);
    EXPECT_EQ(editor.events().size(), 1u);
    EXPECT_EQ(editor.events()[0].pitches.size(), 3u);
    EXPECT_EQ(editor.events()[0].pitches[1].midi(), 64);
    editor.pressKey(64); // toggles off
    EXPECT_EQ(editor.events()[0].pitches.size(), 2u);
    editor.undo();
    EXPECT_EQ(editor.events()[0].pitches.size(), 3u);
    editor.redo();
    EXPECT_EQ(editor.events()[0].pitches.size(), 2u);

    editor.moveCursor(-1); // selects the chord
    editor.moveCursor(-1);
    editor.insertRest();
    EXPECT_EQ(editor.events().size(), 2u);
    EXPECT_TRUE(editor.events()[0].isRest());
    editor.insertRest({8, true}); // independent of the selected value
    EXPECT_EQ(editor.events()[1].value, (NoteValue{8, true}));
    EXPECT_TRUE(editor.events()[1].isRest());
    EXPECT_EQ(editor.input().value, (NoteValue{4, false}));
    editor.deleteCurrent();
    editor.deleteCurrent();
    EXPECT_EQ(editor.events().size(), 1u);
    EXPECT_EQ(editor.cursor(), 0u);
    editor.deleteCurrent();
    EXPECT_EQ(editor.events().size(), 1u);
}

TEST(ScoreTest, DeleteKeepsTime)
{
    Editor editor;
    editor.setInput({{2, true}, false, false});
    editor.pressKey(60);
    editor.setInput({{4, false}, false, false});
    editor.pressKey(62);

    editor.setCursor(1);
    editor.deleteCurrent();
    EXPECT_EQ(editor.events().size(), 2u);
    EXPECT_TRUE(editor.events()[0].isRest());
    EXPECT_EQ(editor.events()[0].value, (NoteValue{2, true}));
    EXPECT_EQ(editor.cursor(), 1u);
    editor.undo();
    EXPECT_FALSE(editor.events()[0].isRest());
    editor.redo();

    editor.deleteCurrent(); // the rest itself
    EXPECT_EQ(editor.events().size(), 1u);
    EXPECT_EQ(editor.cursor(), 0u);

    editor.setCursor(1);
    editor.deleteCurrent(); // nothing follows the last note
    EXPECT_TRUE(editor.events().empty());
}

TEST(ScoreTest, StartAtMeasure)
{
    Editor editor;
    editor.setTimeSignature({3, 4});
    editor.pressKey(60);
    editor.markSaved();
    editor.setInput({{4, false}, true, false}); // chord mode must not reach back

    editor.startAtMeasure(0, 2);
    EXPECT_EQ(editor.startMeasure(), 2);
    EXPECT_FALSE(editor.isModified()); // only moving the cursor so far
    editor.pressKey(64);
    EXPECT_FALSE(editor.startMeasure());
    const auto measures = buildMeasures(editor.score());
    EXPECT_EQ(measures.size(), 3u);
    EXPECT_EQ(measures[2].parts.size(), 1u);
    EXPECT_EQ(measures[2].parts[0].tick, 0);
    EXPECT_EQ(editor.events().size(), 5u); // note, two quarter rests, bar rest, note
    EXPECT_EQ(editor.events().front().pitches.size(), 1u);
    EXPECT_EQ(editor.events().back().pitches[0].midi(), 64);
    EXPECT_EQ(editor.cursor(), 5u);
    editor.undo(); // the note and its rests together
    EXPECT_EQ(editor.events().size(), 1u);
    EXPECT_EQ(editor.startMeasure(), 2); // ready for another try

    editor.startAtMeasure(0, 2);
    editor.deleteCurrent();
    EXPECT_FALSE(editor.startMeasure());
    EXPECT_EQ(editor.events().size(), 1u);
    editor.startAtMeasure(0, 2);
    editor.moveCursor(-1);
    EXPECT_FALSE(editor.startMeasure());
    EXPECT_EQ(editor.cursor(), 1u);
    editor.startAtMeasure(0, 0); // already reached
    EXPECT_FALSE(editor.startMeasure());
}

/// @brief Adds up the lengths of all events in the active voice.
/// @param editor The editor.
/// @return Length in ticks.
static int totalTicks(const Editor& editor)
{
    int ticks = 0;
    for (const Event& event : editor.events())
        ticks += event.value.ticks();
    return ticks;
}

TEST(ScoreTest, ReplaceRests)
{
    // Whole rest, whole rest, quarter note
    Editor editor;
    editor.setInput({{4, false}, false, false, false}); // keep the value when selecting
    editor.startAtMeasure(0, 2);
    editor.pressKey(72);
    EXPECT_EQ(editor.events().size(), 3u);
    const int total = totalTicks(editor);

    // Consecutive notes use up the rest.
    editor.selectEvent(0, 0);
    EXPECT_TRUE(editor.isRestSelected());
    for (int key : {60, 62, 64})
    {
        editor.pressKey(key);
        EXPECT_EQ(totalTicks(editor), total);
    }
    // three notes, quarter rest, whole rest, note
    EXPECT_EQ(editor.events().size(), 6u);
    EXPECT_EQ(editor.events()[3].value, (NoteValue{4, false}));
    EXPECT_TRUE(editor.events()[3].isRest());

    // A note may span several rests: quarter + quarter of the next bar.
    editor.setInput({{2, false}, false, false, false});
    editor.pressKey(65);
    EXPECT_EQ(totalTicks(editor), total);
    EXPECT_EQ(editor.events()[3].value, (NoteValue{2, false}));
    EXPECT_EQ(editor.events().back().pitches[0].midi(), 72);
    EXPECT_EQ(buildMeasures(editor.score())[2].parts[0].tick, 0);

    // Too long: shortened, because a note follows. 144 ticks are left.
    editor.setInput({{1, false}, false, false, false});
    editor.pressKey(67);
    EXPECT_EQ(editor.events()[4].value, (NoteValue{2, true}));
    EXPECT_EQ(totalTicks(editor), total);
    // No rest left: inserted as usual.
    editor.pressKey(69);
    EXPECT_EQ(totalTicks(editor), total + 192);
    editor.undo();

    // Correcting a note: delete and play again.
    editor.setCursor(2);
    editor.setInput({{4, false}, false, false, false});
    editor.deleteCurrent();
    editor.pressKey(63);
    EXPECT_EQ(editor.events()[1].pitches[0].midi(), 63);
    EXPECT_EQ(totalTicks(editor), total);
    editor.undo();
    EXPECT_TRUE(editor.isRestSelected()); // playing again still replaces the rest
    editor.pressKey(61);
    EXPECT_EQ(editor.events()[1].pitches[0].midi(), 61);
    EXPECT_EQ(totalTicks(editor), total);
}

TEST(ScoreTest, RestsStayWhenEntered)
{
    Editor editor;
    editor.insertRest();
    editor.pressKey(60); // goes behind the rest just entered
    EXPECT_EQ(editor.events().size(), 2u);
    EXPECT_TRUE(editor.events()[0].isRest());

    // Arrow keys: the note, behind the rest, before the rest, and back.
    editor.moveCursor(-1);
    EXPECT_EQ(editor.cursor(), 2u);
    EXPECT_EQ(editor.selection()->first, 1u);
    editor.moveCursor(-1);
    EXPECT_FALSE(editor.selection());
    EXPECT_EQ(editor.cursor(), 1u);
    EXPECT_FALSE(editor.isRestSelected());
    editor.moveCursor(-1);
    EXPECT_EQ(editor.cursor(), 1u);
    EXPECT_TRUE(editor.isRestSelected());
    editor.moveCursor(1);
    EXPECT_EQ(editor.cursor(), 1u);
    EXPECT_FALSE(editor.isRestSelected());
    editor.moveCursor(-1);
    editor.moveCursor(-1);
    EXPECT_EQ(editor.cursor(), 0u);
    EXPECT_FALSE(editor.isRestSelected());

    // A longer note at the end of the voice replaces the rest and keeps its length.
    Editor atEnd;
    atEnd.insertRest();
    atEnd.selectEvent(0, 0);
    atEnd.setInput({{1, false}, false, false});
    atEnd.pressKey(60);
    EXPECT_EQ(atEnd.events().size(), 1u);
    EXPECT_EQ(atEnd.events()[0].value, (NoteValue{1, false}));

    // The remaining rests in 6/8 respect the beat of three eighths.
    Editor compound;
    compound.setTimeSignature({6, 8});
    compound.startAtMeasure(0, 1);
    compound.pressKey(72);
    compound.selectEvent(0, 0);
    compound.setInput({{8, false}, false, false});
    compound.pressKey(60);
    EXPECT_EQ(compound.events()[1].value, (NoteValue{8, false}));
    EXPECT_EQ(compound.events()[2].value, (NoteValue{8, false}));
    EXPECT_EQ(compound.events()[3].value, (NoteValue{4, true}));
}

TEST(ScoreTest, Markings)
{
    Editor editor;
    editor.toggleDynamic(Dynamic::F); // no note yet
    EXPECT_FALSE(editor.isModified());
    for (int i = 0; i < 5; ++i)
        editor.pressKey(60 + i);
    EXPECT_EQ(editor.currentMeasure(), 1);
    editor.setCursor(2);
    EXPECT_EQ(editor.currentMeasure(), 0);

    editor.toggleDynamic(Dynamic::F);
    EXPECT_EQ(editor.currentEvent()->dynamic, Dynamic::F);
    editor.toggleDynamic(Dynamic::PP); // replaces
    EXPECT_EQ(editor.currentEvent()->dynamic, Dynamic::PP);
    editor.deleteCurrent();
    editor.pressKey(70); // correcting the note keeps the loudness
    EXPECT_EQ(editor.events()[1].dynamic, Dynamic::PP);
    editor.toggleDynamic(Dynamic::PP);
    EXPECT_EQ(editor.currentEvent()->dynamic, Dynamic::None);

    editor.toggleMark(Mark::Segno);
    editor.toggleMark(Mark::Coda);
    EXPECT_EQ(editor.score().marks.at(0).size(), 2u);
    editor.toggleMark(Mark::Segno);
    editor.toggleMark(Mark::Coda);
    EXPECT_TRUE(editor.score().marks.empty());
    editor.undo();
    EXPECT_EQ(editor.score().marks.at(0).count(Mark::Coda), 1u);

    // The bar right behind a full one can be selected as well.
    Editor full;
    full.setInput({{1, false}, false, false});
    full.pressKey(60);
    full.startAtMeasure(0, 1);
    EXPECT_EQ(full.currentMeasure(), 1);
    EXPECT_FALSE(full.currentEvent());
    full.pressKey(62);
    EXPECT_EQ(full.events().size(), 2u);
}

TEST(ScoreTest, SelectionAndHairpins)
{
    Editor editor;
    for (int i = 0; i < 6; ++i)
        editor.pressKey(60 + i);
    editor.selectEvent(0, 3);
    editor.extendSelection(0, 1); // backwards
    EXPECT_EQ(editor.selection()->first, 1u);
    EXPECT_EQ(editor.selection()->last, 3u);
    editor.toggleHairpin(Hairpin::Crescendo);
    EXPECT_EQ(editor.events()[0].hairpin, Hairpin::None);
    EXPECT_EQ(editor.events()[1].hairpin, Hairpin::Crescendo);
    EXPECT_EQ(editor.events()[3].hairpin, Hairpin::Crescendo);
    EXPECT_EQ(editor.events()[4].hairpin, Hairpin::None);
    editor.extendSelectionBy(1);
    EXPECT_EQ(editor.selection()->first, 2u);
    editor.selectEvent(0, 5);
    editor.extendSelectionBy(1); // no further event
    EXPECT_EQ(editor.selection()->first, 5u);
    EXPECT_EQ(editor.selection()->last, 5u);

    // Notes entered within the hairpin belong to it, and corrected ones, too.
    editor.setCursor(2);
    editor.pressKey(70);
    EXPECT_EQ(editor.events()[2].hairpin, Hairpin::Crescendo);
    editor.deleteCurrent();
    editor.pressKey(71);
    EXPECT_EQ(editor.events()[2].hairpin, Hairpin::Crescendo);

    // Deleting a range leaves rests first, then removes them.
    editor.selectEvent(0, 1);
    editor.extendSelection(0, 4);
    editor.deleteCurrent();
    EXPECT_EQ(editor.events().size(), 7u);
    EXPECT_TRUE(editor.events()[1].isRest());
    EXPECT_TRUE(editor.events()[4].isRest());
    EXPECT_FALSE(editor.events()[5].isRest());
    editor.deleteCurrent();
    EXPECT_EQ(editor.events().size(), 3u);
    EXPECT_EQ(editor.cursor(), 1u);
    EXPECT_FALSE(editor.selection());
}

/// @brief Creates an event.
/// @param midi        MIDI number of the note, or 0 for a rest.
/// @param denominator Its length.
/// @param dotted      Whether it is half as long again.
/// @return The event.
static Event event(int midi, int denominator, bool dotted = false)
{
    Event result;
    if (midi > 0)
        result.pitches = {Pitch::fromMidi(midi, false)};
    result.value = {denominator, dotted};
    return result;
}

/// @brief Describes the notes of a voice.
/// @param editor The editor.
/// @param voice  Index of the voice.
/// @return Key and length in 64ths of each event, such as "60:16 -:32"; "-" stands for a rest.
static std::string contentOf(const Editor& editor, int voice)
{
    std::string result;
    for (const Event& e : editor.score().voices[static_cast<std::size_t>(voice)].events)
        result += (result.empty() ? "" : " ")
                  + (e.isRest() ? std::string("-") : std::to_string(e.pitches[0].midi())) + ":"
                  + std::to_string(e.value.ticks() * 64 / kTicksPerWhole);
    return result;
}

/// @brief Describes the selection.
/// @param editor The editor.
/// @return Voice, first and last event of each range, such as "0:1-2 1:0-0".
static std::string selectionOf(const Editor& editor)
{
    std::string result;
    for (const auto& [voice, range] : editor.selectedVoices())
        result += (result.empty() ? "" : " ") + std::to_string(voice) + ":"
                  + std::to_string(range.first) + "-" + std::to_string(range.last);
    return result;
}

/// @brief Loads a score with voices that move at different speeds.
///
/// Voice 0 has eight quarters, voice 1 a half, a whole and a half note, voice 2 two whole ones.
/// @param editor Receives the score.
static void loadThreeVoices(Editor& editor)
{
    Score score;
    score.voices.resize(3);
    for (int i = 0; i < 8; ++i)
        score.voices[0].events.push_back(event(70 + i, 4));
    score.voices[1].events = {event(60, 2), event(61, 1), event(62, 2)};
    score.voices[2].events = {event(50, 1), event(51, 1)};
    editor.load(score);
}

TEST(ScoreTest, SelectSeveralVoices)
{
    Editor editor;
    loadThreeVoices(editor);
    // Only what starts within the time counts: the whole note of voice 1 starts at 32.
    editor.selectTimes(0, 2, 144, 288);
    EXPECT_EQ(selectionOf(editor), "0:3-5 2:1-1");
    EXPECT_EQ(editor.currentTime(), 144);
    editor.selectTimes(0, 1, 96, 99);
    EXPECT_EQ(selectionOf(editor), "0:2-2 1:1-1");
    editor.selectTimes(1, 2, 120, 180); // within longer notes of both
    EXPECT_EQ(selectionOf(editor), "0:2-2 1:1-1");
    editor.selectTimes(1, 1, 0, 3); // the same as a click
    EXPECT_EQ(editor.voice(), 1);
    EXPECT_EQ(selectionOf(editor), "1:0-0");

    // From a quarter to a whole note below and back; the voice between them is included.
    editor.selectEvent(0, 5);
    editor.extendSelection(2, 0);
    EXPECT_EQ(selectionOf(editor), "0:0-5 1:0-1 2:0-1");
    EXPECT_EQ(editor.voice(), 0);
    editor.extendSelection(1, 2); // still starts with the same quarter
    EXPECT_EQ(selectionOf(editor), "0:5-7 1:2-2");
    editor.extendSelection(0, 6);
    EXPECT_EQ(selectionOf(editor), "0:5-6");
    // The end of a long note counts, too, and the first one is not at either end then.
    editor.selectEvent(0, 1);
    editor.extendSelection(2, 0);
    EXPECT_EQ(selectionOf(editor), "0:0-3 1:0-1 2:0-0");
    editor.extendSelection(0, 2);
    EXPECT_EQ(selectionOf(editor), "0:1-2");

    // With the keyboard, the active voice decides on the end.
    editor.selectTimes(0, 1, 0, 96);
    EXPECT_EQ(selectionOf(editor), "0:0-1 1:0-0");
    editor.extendSelectionBy(1);
    EXPECT_EQ(selectionOf(editor), "0:0-2 1:0-1");
    editor.extendSelectionBy(-1);
    editor.extendSelectionBy(-1);
    editor.extendSelectionBy(-1); // one is left
    EXPECT_EQ(selectionOf(editor), "0:0-0 1:0-0");
    editor.moveCursor(1);
    EXPECT_EQ(selectionOf(editor), "0:1-1");

    editor.selectAll();
    EXPECT_EQ(selectionOf(editor), "0:0-7 1:0-2 2:0-1");
    EXPECT_FALSE(editor.isModified());
    std::vector<VoiceEntry> entries = editor.voiceEntries();
    entries[1].isShown = false; // cannot stay selected
    editor.setVoiceEntries(entries);
    EXPECT_EQ(selectionOf(editor), "0:0-7 2:0-1");
    editor.selectAll();
    EXPECT_EQ(selectionOf(editor), "0:0-7 2:0-1");
    editor.extendSelection(1, 0); // hidden
    EXPECT_EQ(selectionOf(editor), "0:0-7 2:0-1");
    editor.undo();
    EXPECT_EQ(selectionOf(editor), "0:0-7 1:0-2 2:0-1");
    editor.moveVoice(1);
    EXPECT_EQ(selectionOf(editor), "1:0-7");
    editor.setCursor(1);
    EXPECT_EQ(selectionOf(editor), "");

    Editor empty;
    empty.selectAll();
    EXPECT_FALSE(empty.selection());
}

TEST(ScoreTest, ChangeSeveralVoices)
{
    Editor editor;
    loadThreeVoices(editor);
    const auto all = [&] {
        return contentOf(editor, 0) + " | " + contentOf(editor, 1) + " | " + contentOf(editor, 2);
    };
    const std::string original = all();
    editor.selectTimes(0, 1, 0, 96);

    editor.transpose(1);
    EXPECT_EQ(contentOf(editor, 0), "71:16 72:16 72:16 73:16 74:16 75:16 76:16 77:16");
    EXPECT_EQ(contentOf(editor, 1), "61:32 61:64 62:32");
    editor.undo(); // all in one step
    EXPECT_EQ(all(), original);
    EXPECT_EQ(selectionOf(editor), "0:0-1 1:0-0");
    editor.transpose(60); // too high for one of them
    EXPECT_FALSE(editor.isModified());

    editor.toggleDynamic(Dynamic::F);
    EXPECT_EQ(editor.score().voices[0].events[0].dynamic, Dynamic::F);
    EXPECT_EQ(editor.score().voices[0].events[1].dynamic, Dynamic::None);
    EXPECT_EQ(editor.score().voices[1].events[0].dynamic, Dynamic::F);
    editor.toggleDynamic(Dynamic::F);
    EXPECT_EQ(editor.score().voices[1].events[0].dynamic, Dynamic::None);
    editor.toggleHairpin(Hairpin::Crescendo);
    EXPECT_EQ(editor.score().voices[0].events[1].hairpin, Hairpin::Crescendo);
    EXPECT_EQ(editor.score().voices[0].events[2].hairpin, Hairpin::None);
    EXPECT_EQ(editor.score().voices[1].events[0].hairpin, Hairpin::Crescendo);
    for (int i = 0; i < 3; ++i)
        editor.undo();
    EXPECT_FALSE(editor.isModified());

    // Shorter notes leave rests.
    editor.setInput({{8, false}, false, false, true});
    EXPECT_EQ(contentOf(editor, 0), "70:8 -:8 71:8 -:8 72:16 73:16 74:16 75:16 76:16 77:16");
    EXPECT_EQ(contentOf(editor, 1), "60:8 -:8 -:16 61:64 62:32");
    EXPECT_EQ(selectionOf(editor), "0:0-2 1:0-0");
    editor.undo();
    EXPECT_EQ(all(), original);

    // Notes become rests, first of all.
    editor.insertRest();
    EXPECT_EQ(contentOf(editor, 0), "-:16 -:16 72:16 73:16 74:16 75:16 76:16 77:16");
    EXPECT_EQ(contentOf(editor, 1), "-:32 61:64 62:32");
    editor.deleteCurrent(); // the same time in both voices
    EXPECT_EQ(contentOf(editor, 0), "72:16 73:16 74:16 75:16 76:16 77:16");
    EXPECT_EQ(contentOf(editor, 1), "61:64 62:32");
    EXPECT_FALSE(editor.selection());
    editor.undo();
    editor.undo();
    EXPECT_EQ(all(), original);

    // Removing these rests would move the voices apart.
    editor.selectTimes(0, 1, 48, 144);
    editor.deleteCurrent();
    EXPECT_EQ(contentOf(editor, 1), "60:32 -:64 62:32");
    const std::string rests = all();
    editor.deleteCurrent();
    EXPECT_EQ(all(), rests);
    editor.undo();

    // Nothing follows here, so everything goes away.
    editor.selectAll();
    editor.deleteCurrent();
    editor.deleteCurrent();
    EXPECT_EQ(all(), " |  | ");
}

TEST(ScoreTest, CopyAndPaste)
{
    Editor editor;
    loadThreeVoices(editor);
    EXPECT_FALSE(editor.canPaste());
    editor.copy(); // nothing is selected
    EXPECT_EQ(editor.paste(), 0);
    EXPECT_FALSE(editor.canPaste());

    // Behind the end, twice, with its markings
    editor.selectEvent(0, 0);
    editor.extendSelection(0, 1);
    editor.toggleDynamic(Dynamic::P);
    editor.copy();
    editor.markSaved();
    editor.setCursor(8);
    editor.paste();
    editor.paste();
    EXPECT_EQ(contentOf(editor, 0), "70:16 71:16 72:16 73:16 74:16 75:16 76:16 77:16 "
                                    "70:16 71:16 70:16 71:16");
    EXPECT_EQ(editor.events()[10].dynamic, Dynamic::P);
    EXPECT_EQ(editor.cursor(), 12u);
    editor.undo();
    editor.undo();
    EXPECT_FALSE(editor.isModified());

    // Into another voice: a bar behind its end, or instead of a whole note
    editor.startAtMeasure(2, 3);
    editor.paste();
    EXPECT_EQ(contentOf(editor, 2), "50:64 51:64 -:64 70:16 71:16");
    editor.undo();
    editor.selectEvent(0, 1);
    editor.copy();
    editor.selectEvent(1, 1);
    editor.paste();
    EXPECT_EQ(contentOf(editor, 1), "60:32 71:16 -:16 -:32 62:32");
    EXPECT_EQ(editor.cursor(), 2u);
    editor.undo();

    // Several voices, one of which starts later. It ends in the
    // middle of notes there, or starts there.
    editor.selectTimes(1, 2, 96, 288);
    EXPECT_EQ(selectionOf(editor), "1:1-1 2:1-1");
    editor.copy();
    editor.selectEvent(0, 0);
    EXPECT_EQ(editor.paste(), 0);
    EXPECT_EQ(contentOf(editor, 0), "61:64 74:16 75:16 76:16 77:16");
    EXPECT_EQ(contentOf(editor, 1), "60:32 51:64 62:32");
    EXPECT_EQ(contentOf(editor, 2), "50:64 51:64");
    editor.undo();

    // Not enough voices below
    editor.selectEvent(2, 0);
    EXPECT_EQ(editor.paste(), 1);
    EXPECT_EQ(contentOf(editor, 2), "61:64 51:64");
    editor.undo();

    // What was copied stays for the next score.
    editor.load(Score{});
    EXPECT_EQ(editor.paste(), 1);
    EXPECT_EQ(contentOf(editor, 0), "61:64");
}

TEST(ScoreTest, PasteWithinLongNotes)
{
    // A single eighth note at 40, copied with the quarters of the other voice around it
    Score score;
    score.voices.resize(2);
    score.voices[0].events = {event(70, 4), event(71, 4), event(72, 4), event(73, 4)};
    score.voices[1].events = {event(0, 2), event(0, 8), event(60, 8), event(61, 1), event(62, 4)};
    Editor editor;
    editor.load(score);
    editor.selectTimes(0, 1, 96, 144);
    EXPECT_EQ(selectionOf(editor), "0:2-2 1:1-2");
    editor.selectTimes(0, 1, 108, 147);
    EXPECT_EQ(selectionOf(editor), "0:3-3 1:2-3");
    editor.copy(); // voice 1 starts first, 8 ticks before voice 0
    editor.selectEvent(0, 0);
    editor.paste();
    EXPECT_EQ(contentOf(editor, 0), "70:8 73:16 -:8 72:16 73:16");
    editor.undo();

    // Only 40 ticks of a whole note are left, which is not a single note value.
    editor.selectTimes(0, 1, 96, 144);
    editor.copy();
    score.voices[1].events = {event(50, 1), event(51, 4)};
    editor.load(score);
    editor.selectEvent(0, 2);
    editor.paste();
    EXPECT_EQ(contentOf(editor, 0), "70:16 71:16 72:16 73:16");
    EXPECT_EQ(contentOf(editor, 1), "50:32 -:8 60:8 -:16 51:16");
}

TEST(ScoreTest, Ties)
{
    Editor editor;
    for (const int key : {60, 60, 60, 62})
        editor.pressKey(key);
    const auto ties = [&] {
        std::string result;
        for (const Event& e : editor.events())
            result += std::to_string(e.ties.size());
        return result;
    };
    EXPECT_FALSE(editor.canTie()); // the last note, and a different one before it
    editor.selectEvent(0, 0);
    editor.extendSelection(0, 3);
    EXPECT_TRUE(editor.canTie());
    EXPECT_FALSE(editor.isTied());
    editor.toggleTie();
    EXPECT_EQ(ties(), "1100");
    EXPECT_TRUE(editor.isTied());
    editor.transpose(1); // both ends move
    EXPECT_EQ(ties(), "1100");
    editor.toggleTie();
    EXPECT_EQ(ties(), "0000");
    editor.undo();
    editor.undo();
    EXPECT_EQ(ties(), "1100");

    // One end changes, moves, or goes away.
    const auto check = [&](const std::string& expected, const std::function<void()>& change) {
        editor.selectEvent(0, 1);
        change();
        EXPECT_EQ(ties(), expected);
        editor.undo();
        EXPECT_EQ(ties(), "1100");
    };
    check("0000", [&] { editor.transpose(1); });
    check("0000", [&] { editor.pressKey(65); });
    check("0000", [&] { editor.deleteCurrent(); });
    check("10000", [&] { editor.setInput({{8, false}, false, false, true}); }); // rest behind it
    check("1100", [&] { editor.setInput({{2, false}, false, false, true}); });
    check("10000", [&] { // a note in between
        editor.setCursor(2);
        editor.pressKey(60);
    });
    check("1000", [&] { // the third one is replaced by what was copied
        editor.selectEvent(0, 0);
        editor.copy();
        editor.selectEvent(0, 2);
        editor.paste();
    });

    // A single note: with the next one, or else the previous one
    editor.load(Score{});
    editor.setInput({{4, false}, false, false});
    editor.pressKey(60);
    editor.pressKey(60);
    editor.toggleTie();
    EXPECT_EQ(ties(), "10");

    // Chords: only what they have in common
    editor.load(Score{});
    editor.setInput({{4, false}, true, false});
    for (const int key : {60, 61, 64})
        editor.pressKey(key);
    editor.setInput({{4, false}, false, false});
    editor.pressKey(61);
    editor.selectEvent(0, 0);
    editor.toggleTie();
    EXPECT_EQ(editor.events()[0].ties, (std::vector<Pitch>{Pitch::fromMidi(61, false)}));
    // The accidental is not repeated.
    const auto parts = buildMeasures(editor.score())[0].parts;
    EXPECT_TRUE(parts[0].accidentals[1]);
    EXPECT_FALSE(parts[1].accidentals[0]);
}

TEST(ScoreTest, Slurs)
{
    using Slurs = std::vector<Slur>;
    Editor editor;
    for (int i = 0; i < 8; ++i)
        editor.pressKey(60 + i);
    const auto slurs = [&] { return slursOf(editor.events()); };
    const auto toggle = [&](std::size_t first, std::size_t last) {
        editor.selectEvent(0, first);
        editor.extendSelection(0, last);
        editor.toggleSlur();
    };
    EXPECT_FALSE(editor.canSlur()); // nothing behind the last note
    toggle(1, 3);
    toggle(3, 6);
    EXPECT_EQ(slurs(), (Slurs{{1, 3}, {3, 6}}));
    EXPECT_TRUE(editor.isSlurred());
    toggle(3, 6);
    EXPECT_EQ(slurs(), (Slurs{{1, 3}}));
    editor.undo();
    toggle(2, 4); // instead of both
    EXPECT_EQ(slurs(), (Slurs{{2, 4}}));
    editor.undo();
    editor.selectEvent(0, 5); // any of its notes is enough to remove it
    EXPECT_TRUE(editor.isSlurred());
    editor.toggleSlur();
    EXPECT_EQ(slurs(), (Slurs{{1, 3}}));
    editor.undo();
    editor.selectEvent(0, 0);
    EXPECT_FALSE(editor.isSlurred());
    editor.toggleSlur();
    EXPECT_EQ(slurs(), (Slurs{{0, 1}, {1, 3}, {3, 6}}));
    editor.undo();

    // Entered within a slur
    editor.setCursor(5);
    editor.pressKey(70);
    EXPECT_EQ(slurs(), (Slurs{{1, 3}, {3, 7}}));
    editor.undo();
    // Shorter notes leave rests within it.
    editor.selectEvent(0, 4);
    editor.setInput({{8, false}, false, false, true});
    EXPECT_EQ(slurs(), (Slurs{{1, 3}, {3, 7}}));
    editor.undo();
    // At its end, rests do not count, but the slur comes back with the note.
    editor.selectEvent(0, 6);
    editor.deleteCurrent();
    EXPECT_EQ(slurs(), (Slurs{{1, 3}, {3, 5}}));
    editor.setInput({{4, false}, false, false});
    editor.pressKey(71);
    EXPECT_EQ(slurs(), (Slurs{{1, 3}, {3, 6}}));
    editor.undo();
    editor.deleteCurrent(); // removes the rest for good
    EXPECT_EQ(slurs(), (Slurs{{1, 3}, {3, 5}}));
    editor.undo();
    editor.undo();

    // A copy has the slur, but nothing that leads out of it.
    editor.selectEvent(0, 1);
    editor.extendSelection(0, 4);
    editor.copy();
    editor.setCursor(8);
    editor.paste();
    // Events 1 to 4 went to 8 to 11: one slur, and the first note of the next one.
    EXPECT_EQ(slurs(), (Slurs{{1, 3}, {3, 6}, {8, 10}, {10, 11}}));
    editor.pressKey(60); // behind it
    EXPECT_EQ(slurs().back(), (Slur{10, 11}));

    // In several voices, one for each that has several notes
    loadThreeVoices(editor);
    editor.selectTimes(0, 2, 0, 192);
    editor.toggleSlur();
    EXPECT_EQ(slurs(), (Slurs{{0, 3}}));
    EXPECT_EQ(slursOf(editor.score().voices[1].events), (Slurs{{0, 1}}));
    EXPECT_TRUE(slursOf(editor.score().voices[2].events).empty());
}

TEST(ScoreTest, FermatasAndTexts)
{
    Editor editor;
    for (int i = 0; i < 4; ++i)
        editor.pressKey(60 + i);
    editor.selectEvent(0, 1);
    editor.extendSelection(0, 2);
    editor.toggleFermata();
    EXPECT_FALSE(editor.events()[0].hasFermata);
    EXPECT_TRUE(editor.events()[1].hasFermata);
    EXPECT_TRUE(editor.events()[2].hasFermata);
    editor.selectEvent(0, 2);
    editor.toggleFermata();
    editor.selectEvent(0, 1);
    editor.extendSelection(0, 2);
    editor.toggleFermata(); // only one of them had it, so now both do
    EXPECT_TRUE(editor.events()[2].hasFermata);
    editor.toggleFermata();
    EXPECT_FALSE(editor.events()[1].hasFermata);
    editor.undo();

    // Text belongs to the first selected one.
    editor.setText("dolce");
    EXPECT_EQ(editor.events()[1].text, "dolce");
    EXPECT_EQ(editor.events()[2].text, "");
    EXPECT_EQ(editor.text(), "dolce");
    editor.setText("");
    EXPECT_EQ(editor.text(), "");
    editor.undo();
    EXPECT_EQ(editor.text(), "dolce");

    // A note that turns into a rest keeps both, and so does the note that replaces the rest.
    editor.selectEvent(0, 1);
    editor.deleteCurrent();
    ASSERT_TRUE(editor.events()[1].isRest());
    EXPECT_EQ(editor.events()[1].text, "dolce");
    EXPECT_TRUE(editor.events()[1].hasFermata);
    editor.pressKey(70);
    ASSERT_FALSE(editor.events()[1].isRest());
    EXPECT_EQ(editor.events()[1].text, "dolce");
    EXPECT_TRUE(editor.events()[1].hasFermata);
    // Without the rest, they are gone, too.
    editor.selectEvent(0, 1);
    editor.deleteCurrent();
    editor.deleteCurrent();
    for (const Event& event : editor.events())
        EXPECT_EQ(event.text, "");

    Editor empty;
    EXPECT_FALSE(empty.canHaveText());
    empty.setText("nothing to belong to");
    empty.toggleFermata();
    EXPECT_FALSE(empty.isModified());
}

TEST(ScoreTest, Repeats)
{
    Editor editor;
    editor.setInput({{1, false}, false, false});
    for (int i = 0; i < 3; ++i)
        editor.pressKey(60 + i);
    editor.selectEvent(0, 1);
    editor.toggleMark(Mark::RepeatStart);
    editor.toggleMark(Mark::RepeatEnd);
    using Marks = std::map<int, std::set<Mark>>;
    const Marks both{{1, {Mark::RepeatStart, Mark::RepeatEnd}}};
    EXPECT_EQ(editor.score().marks, both);

    // They are barlines, which have no text.
    EXPECT_TRUE(editor.canHaveText());
    editor.selectMark({1, Mark::RepeatEnd});
    ASSERT_TRUE(editor.selectedMark());
    EXPECT_FALSE(editor.canHaveText());
    editor.setText("text");
    EXPECT_TRUE(editor.score().markTexts.empty());

    editor.deleteCurrent();
    EXPECT_FALSE(editor.selectedMark());
    EXPECT_EQ(editor.score().marks, (Marks{{1, {Mark::RepeatStart}}}));
    editor.undo();
    EXPECT_EQ(editor.score().marks, both);
    editor.setUpbeat(48); // they stay at the bar with the same number
    EXPECT_EQ(editor.score().marks, (Marks{{2, {Mark::RepeatStart, Mark::RepeatEnd}}}));
}

TEST(ScoreTest, Endings)
{
    Editor editor;
    editor.setInput({{1, false}, false, false});
    for (int i = 0; i < 6; ++i)
        editor.pressKey(60 + i);
    using Endings = std::vector<Ending>;
    const auto endings = [&] { return endingsOf(editor.score()); };

    // All bars with selected notes, in one step
    editor.selectEvent(0, 1);
    editor.extendSelection(0, 3);
    editor.toggleMark(Mark::FirstEnding);
    EXPECT_EQ(endings(), (Endings{{1, 3, Mark::FirstEnding}}));
    editor.undo();
    EXPECT_TRUE(endings().empty());
    editor.redo();
    // Bar by bar; the other ending is replaced
    editor.selectEvent(0, 4);
    editor.toggleMark(Mark::SecondEnding);
    editor.selectEvent(0, 3);
    editor.toggleMark(Mark::SecondEnding);
    EXPECT_EQ(endings(), (Endings{{1, 2, Mark::FirstEnding}, {3, 4, Mark::SecondEnding}}));

    // A selected bracket is changed as a whole, and has no text.
    editor.selectMark({3, Mark::SecondEnding});
    ASSERT_TRUE(editor.selectedMark());
    EXPECT_FALSE(editor.canHaveText());
    editor.deleteCurrent();
    EXPECT_FALSE(editor.selectedMark());
    EXPECT_EQ(endings(), (Endings{{1, 2, Mark::FirstEnding}}));
    EXPECT_EQ(editor.score().marks.size(), 2u);

    // The end of a repeat divides them.
    editor.selectEvent(0, 1);
    editor.toggleMark(Mark::RepeatEnd);
    EXPECT_EQ(endings(), (Endings{{1, 1, Mark::FirstEnding}, {2, 2, Mark::FirstEnding}}));
}

TEST(ScoreTest, SelectedSigns)
{
    Editor editor;
    editor.setInput({{1, false}, false, false});
    for (int i = 0; i < 3; ++i)
        editor.pressKey(60 + i);
    editor.selectEvent(0, 1);
    editor.toggleMark(Mark::Segno);
    editor.toggleMark(Mark::ToCoda);
    editor.selectEvent(0, 2);
    const std::vector<Event> events = editor.events();
    const MarkPlace segno{1, Mark::Segno};

    editor.selectMark({0, Mark::Segno}); // not there
    EXPECT_FALSE(editor.selectedMark());
    editor.selectMark(segno);
    ASSERT_TRUE(editor.selectedMark());
    EXPECT_EQ(*editor.selectedMark(), segno);
    EXPECT_FALSE(editor.selection());
    EXPECT_EQ(editor.currentMeasure(), 1);
    // Nothing happens to notes meanwhile.
    editor.transpose(1);
    editor.toggleFermata();
    EXPECT_TRUE(editor.events() == events);

    editor.setText("from here");
    EXPECT_EQ(editor.text(), "from here");
    using Texts = std::map<MarkPlace, std::string>;
    EXPECT_EQ(editor.score().markTexts, (Texts{{segno, "from here"}}));
    EXPECT_TRUE(editor.events() == events);

    // The text goes with its sign: to another bar, away, and back.
    editor.setUpbeat(48);
    EXPECT_EQ(editor.score().markTexts, (Texts{{{2, Mark::Segno}, "from here"}}));
    editor.undo();
    editor.selectMark(segno);
    editor.deleteCurrent();
    EXPECT_FALSE(editor.selectedMark());
    EXPECT_TRUE(editor.score().markTexts.empty());
    EXPECT_EQ(editor.score().marks.at(1), (std::set<Mark>{Mark::ToCoda}));
    EXPECT_TRUE(editor.events() == events);
    editor.undo();
    EXPECT_EQ(editor.score().markTexts, (Texts{{segno, "from here"}}));

    editor.selectMark(segno);
    editor.selectEvent(0, 0);
    EXPECT_FALSE(editor.selectedMark());
    EXPECT_EQ(editor.text(), "");
}

TEST(ScoreTest, Cut)
{
    Editor editor;
    loadThreeVoices(editor);
    editor.cut(); // nothing is selected
    EXPECT_FALSE(editor.isModified());
    editor.selectTimes(0, 1, 0, 96);
    editor.cut();
    EXPECT_EQ(contentOf(editor, 0), "-:16 -:16 72:16 73:16 74:16 75:16 76:16 77:16");
    EXPECT_EQ(contentOf(editor, 1), "-:32 61:64 62:32");
    editor.paste(); // back to the same place
    EXPECT_EQ(contentOf(editor, 0), "70:16 71:16 72:16 73:16 74:16 75:16 76:16 77:16");
    EXPECT_EQ(contentOf(editor, 1), "60:32 61:64 62:32");
    editor.undo();
    editor.undo(); // a single step
    EXPECT_FALSE(editor.isModified());
}

/// @brief Finds the beams of a single measure.
/// @param time   The time signature.
/// @param values Lengths of the notes.
/// @param upbeat Length of the upbeat in ticks.
/// @return Number of notes in each group.
static std::vector<std::size_t> beamSizes(TimeSignature time, const std::vector<NoteValue>& values,
                                          int upbeat = 0)
{
    Score score;
    score.time = time;
    score.upbeat = upbeat;
    for (const NoteValue& value : values)
        score.voices[0].events.push_back({{Pitch{}}, value});
    std::vector<std::size_t> sizes;
    for (const Measure& measure : buildMeasures(score))
        for (const auto& group : beamGroups(score, measure))
            sizes.push_back(group.size());
    return sizes;
}

TEST(ScoreTest, Beams)
{
    using Sizes = std::vector<std::size_t>;
    const NoteValue quarter{4, false}, eighth{8, false}, sixteenth{16, false};
    const std::vector<NoteValue> eighths(8, eighth);
    EXPECT_EQ(beamSizes({4, 4}, eighths), (Sizes{4, 4}));
    EXPECT_EQ(beamSizes({3, 4}, std::vector<NoteValue>(6, eighth)), (Sizes{2, 2, 2}));
    EXPECT_EQ(beamSizes({6, 8}, std::vector<NoteValue>(6, eighth)), (Sizes{3, 3}));
    EXPECT_EQ(beamSizes({4, 4}, std::vector<NoteValue>(8, sixteenth)), (Sizes{4, 4}));
    EXPECT_EQ(beamSizes({4, 4}, {quarter, eighth, eighth, eighth, eighth, quarter}), (Sizes{2, 2}));
    EXPECT_EQ(beamSizes({4, 4}, {{8, true}, sixteenth, eighth, quarter, eighth}), Sizes{2});
    EXPECT_TRUE(beamSizes({4, 4}, {eighth, quarter, eighth}).empty());

    // The beats of an upbeat are those of the end of a bar.
    EXPECT_EQ(beamSizes({4, 4}, std::vector<NoteValue>(7, eighth), 72), (Sizes{2, 4}));
    EXPECT_EQ(beamSizes({4, 4}, std::vector<NoteValue>(8, eighth), 96), (Sizes{4, 4}));
    EXPECT_EQ(beamSizes({6, 8}, std::vector<NoteValue>(7, eighth), 96), (Sizes{3, 3}));

    Score rests;
    rests.voices[0].events = {{{Pitch{}}, sixteenth}, {{}, sixteenth}, {{Pitch{}}, eighth}};
    EXPECT_TRUE(beamGroups(rests, buildMeasures(rests)[0]).empty());
}

TEST(ScoreTest, MeasuresWithUpbeat)
{
    Score score;
    score.time = {3, 4};
    for (const int upbeat : {0, 6, 48, 72, 138})
    {
        SCOPED_TRACE(testing::Message() << "upbeat " << upbeat);
        score.upbeat = upbeat;
        EXPECT_EQ(score.measureStart(0), 0);
        EXPECT_EQ(score.measureStart(1), upbeat > 0 ? upbeat : 144);
        EXPECT_EQ(score.barNumber(3), upbeat > 0 ? 3 : 4);
        for (int m = 0; m < 5; ++m)
        {
            const int start = score.measureStart(m);
            const int end = score.measureStart(m + 1);
            EXPECT_EQ(end - start, score.measureLength(m));
            EXPECT_EQ(score.measureAt(start), m);
            EXPECT_EQ(score.measureAt(end - 1), m);
        }
    }

    // A half note is divided at the end of the upbeat, and fills the first bar with the next.
    score.upbeat = 48;
    score.voices[0].events = {{{Pitch{}}, {2, false}}, {{Pitch{}}, {2, false}}};
    const auto measures = buildMeasures(score);
    ASSERT_EQ(measures.size(), 3u);
    ASSERT_EQ(measures[0].parts.size(), 1u);
    EXPECT_EQ(measures[0].parts[0].value, (NoteValue{4, false}));
    EXPECT_TRUE(measures[0].parts[0].tiedToNext);
    ASSERT_EQ(measures[1].parts.size(), 2u);
    EXPECT_EQ(measures[1].parts[0].tick, 0);
    EXPECT_EQ(measures[1].parts[1].tick, 48);
    EXPECT_TRUE(measures[2].parts.empty());
}

TEST(ScoreTest, SetUpbeat)
{
    using Marks = std::map<int, std::set<Mark>>;
    Editor editor;
    editor.setInput({{4, false}, false, false});
    for (int i = 0; i < 9; ++i)
        editor.pressKey(60 + i);
    editor.selectEvent(0, 4); // starts the second bar
    editor.toggleMark(Mark::Segno);
    editor.setTempo(90);
    editor.markSaved();
    const std::vector<Event> events = editor.events();

    for (const int invalid : {-6, 0, 192, 300})
        editor.setUpbeat(invalid);
    EXPECT_FALSE(editor.isModified());
    EXPECT_EQ(editor.score().upbeat, 0);

    // Notes and tempos stay where they are, signs stay at the second whole bar.
    editor.setUpbeat(48);
    EXPECT_TRUE(editor.events() == events);
    EXPECT_EQ(editor.score().tempos, (std::map<int, int>{{192, 90}}));
    EXPECT_EQ(editor.score().marks, (Marks{{2, {Mark::Segno}}}));
    EXPECT_EQ(editor.currentMeasure(), 1);
    editor.setUpbeat(144);
    EXPECT_EQ(editor.score().marks, (Marks{{2, {Mark::Segno}}}));
    editor.setUpbeat(0);
    EXPECT_EQ(editor.score().marks, (Marks{{1, {Mark::Segno}}}));

    editor.undo();
    EXPECT_EQ(editor.score().upbeat, 144);
    EXPECT_EQ(editor.score().marks, (Marks{{2, {Mark::Segno}}}));
    editor.undo();
    editor.undo();
    EXPECT_FALSE(editor.isModified());
    EXPECT_EQ(editor.score().upbeat, 0);

    // The sign of the upbeat itself has nowhere else to go but the first bar.
    editor.setUpbeat(48);
    editor.selectEvent(0, 0);
    editor.toggleMark(Mark::ToCoda);
    editor.setUpbeat(0);
    EXPECT_EQ(editor.score().marks, (Marks{{0, {Mark::ToCoda}}, {1, {Mark::Segno}}}));
}

TEST(ScoreTest, UpbeatFitsTimeSignature)
{
    // An upbeat of a dotted half note, and a sign at the bar after it.
    const auto after = [](TimeSignature time) {
        Editor editor;
        editor.setUpbeat(144);
        editor.setInput({{4, false}, false, false});
        for (int i = 0; i < 8; ++i)
            editor.pressKey(60);
        editor.selectEvent(0, 3);
        editor.toggleMark(Mark::Segno);
        editor.setTimeSignature(time);
        const Score& score = editor.score();
        EXPECT_EQ(score.measureStart(score.marks.begin()->first), 144); // the barline stays
        const int upbeat = score.upbeat;
        editor.undo();
        EXPECT_EQ(editor.score().upbeat, 144);
        EXPECT_EQ(editor.score().marks.begin()->first, 1);
        return upbeat;
    };
    EXPECT_EQ(after({5, 4}), 144);
    EXPECT_EQ(after({3, 4}), 0); // now a whole bar
    EXPECT_EQ(after({6, 8}), 0);
    EXPECT_EQ(after({2, 4}), 48);
}

TEST(ScoreTest, RestsWithUpbeat)
{
    // Waiting in the second whole bar: rests fill the upbeat, then the first one.
    Editor editor;
    editor.setUpbeat(72);
    editor.setInput({{4, false}, false, false});
    editor.startAtMeasure(0, 2);
    EXPECT_EQ(editor.selectionTime(), 72 + 192);
    editor.pressKey(60);
    const auto& events = editor.events();
    ASSERT_EQ(events.size(), 4u);
    EXPECT_EQ(events[0].value, (NoteValue{8, false})); // up to the beat
    EXPECT_EQ(events[1].value, (NoteValue{4, false}));
    EXPECT_EQ(events[2].value, (NoteValue{1, false}));
    EXPECT_FALSE(events[3].isRest());
    EXPECT_EQ(editor.currentMeasure(), 2);
}

TEST(ScoreTest, Voices)
{
    Editor editor;
    editor.setInput({{2, false}, false, false});
    editor.pressKey(73);
    editor.pressKey(72);
    editor.pressKey(71);
    editor.setVoice(1); // does not exist yet
    EXPECT_EQ(editor.voice(), 0);

    editor.setCursor(1);
    editor.addVoice();
    EXPECT_EQ(editor.voice(), 1);
    EXPECT_EQ(editor.cursor(), 0u);
    EXPECT_EQ(editor.score().voices[0].clef, Clef::Treble);
    EXPECT_EQ(editor.score().voices[1].clef, Clef::Bass);
    editor.setInput({{4, false}, false, false});
    editor.pressKey(60);
    editor.pressKey(73);
    editor.pressKey(72);

    const auto measures = buildMeasures(editor.score());
    EXPECT_EQ(measures.size(), 2u);
    const auto& parts = measures[0].parts;
    EXPECT_EQ(parts.size(), 5u);
    const int voices[] = {0, 1, 1, 0, 1};
    const int ticks[] = {0, 0, 48, 96, 96};
    for (std::size_t i = 0; i < parts.size() && i < 5; ++i)
    {
        EXPECT_EQ(parts[i].voice, voices[i]);
        EXPECT_EQ(parts[i].tick, ticks[i]);
    }
    // Every staff has its own accidentals.
    EXPECT_EQ(parts[0].accidentals[0], 1);
    EXPECT_EQ(parts[2].accidentals[0], 1);
    EXPECT_EQ(parts[3].accidentals[0], 0);
    EXPECT_EQ(parts[4].accidentals[0], 0);

    // Switching voices keeps the time: two quarters equal one half.
    editor.setCursor(2);
    editor.setVoice(0);
    EXPECT_EQ(editor.cursor(), 1u);
    EXPECT_EQ(editor.events().size(), 3u);

    // Undo returns to the voice that was edited.
    editor.undo();
    EXPECT_EQ(editor.voice(), 1);
    EXPECT_EQ(editor.events().size(), 2u);

    editor.removeVoice();
    EXPECT_EQ(editor.score().voices.size(), 1u);
    EXPECT_EQ(editor.voice(), 0);
    EXPECT_EQ(editor.cursor(), 1u);
    editor.removeVoice(); // the last one stays
    EXPECT_EQ(editor.score().voices.size(), 1u);
    editor.undo();
    EXPECT_EQ(editor.score().voices.size(), 2u);
    EXPECT_EQ(editor.events().size(), 2u);

    for (int i = 0; i < kMaxVoices + 1; ++i)
        editor.addVoice();
    EXPECT_EQ(editor.score().voices.size(), kMaxVoices);
    EXPECT_EQ(editor.voice(), kMaxVoices - 1);

    // There is nothing above the first voice and below the last one.
    editor.setVoice(kMaxVoices);
    EXPECT_EQ(editor.voice(), kMaxVoices - 1);
    editor.setVoice(0);
    editor.setVoice(-1);
    EXPECT_EQ(editor.voice(), 0);
}

TEST(ScoreTest, MeasuresCountTicksOfEachVoice)
{
    Score score;
    score.voices.resize(kMaxVoices);
    score.voices[1].events.push_back({{Pitch{}}, {2, false}});
    score.voices.back().events.push_back({{Pitch{}}, {1, true}}); // reaches the second bar
    const auto measures = buildMeasures(score);
    ASSERT_EQ(measures.size(), 2u);
    for (const Measure& measure : measures)
        ASSERT_EQ(measure.ticks.size(), kMaxVoices);
    EXPECT_EQ(measures[0].ticks[0], 0);
    EXPECT_EQ(measures[0].ticks[1], 96);
    EXPECT_EQ(measures[0].ticks.back(), 192);
    EXPECT_EQ(measures[1].ticks[1], 0);
    EXPECT_EQ(measures[1].ticks.back(), 96);
}

/// @brief Lists the first pitch of each voice.
/// @param editor The editor. None of its voices may be empty.
/// @return MIDI numbers from top to bottom.
static std::vector<int> firstPitches(const Editor& editor)
{
    std::vector<int> result;
    for (const Voice& voice : editor.score().voices)
        result.push_back(voice.events.front().pitches.front().midi());
    return result;
}

TEST(ScoreTest, MoveVoice)
{
    using Pitches = std::vector<int>;
    Editor editor;
    editor.setInput({{4, false}, false, false});
    editor.pressKey(60);
    for (const int key : {61, 62, 63})
    {
        editor.addVoice();
        editor.pressKey(key);
    }
    editor.setVoice(0); // the only one with a treble clef
    editor.setCursor(1);
    editor.markSaved();

    editor.moveVoice(-1); // is at the top already
    EXPECT_FALSE(editor.isModified());

    editor.moveVoice(1);
    EXPECT_EQ(firstPitches(editor), (Pitches{61, 60, 62, 63}));
    EXPECT_EQ(editor.voice(), 1); // follows the voice
    EXPECT_EQ(editor.cursor(), 1u);
    EXPECT_EQ(editor.score().voices[1].clef, Clef::Treble);
    EXPECT_TRUE(editor.isModified());

    editor.moveVoice(10); // stops at the bottom
    EXPECT_EQ(firstPitches(editor), (Pitches{61, 62, 63, 60}));
    editor.moveVoice(-2);
    EXPECT_EQ(firstPitches(editor), (Pitches{61, 60, 62, 63}));

    editor.undo();
    EXPECT_EQ(firstPitches(editor), (Pitches{61, 62, 63, 60}));
    EXPECT_EQ(editor.voice(), 3);
    editor.undo();
    editor.undo();
    EXPECT_EQ(firstPitches(editor), (Pitches{60, 61, 62, 63}));
    EXPECT_EQ(editor.voice(), 0);
    EXPECT_FALSE(editor.isModified());
    editor.redo();
    EXPECT_EQ(firstPitches(editor), (Pitches{61, 60, 62, 63}));
}

TEST(ScoreTest, SetVoices)
{
    using Pitches = std::vector<int>;
    using Plan = std::vector<Editor::VoicePlan>;
    Editor editor;
    editor.setInput({{4, false}, false, false});
    editor.pressKey(60);
    for (const int key : {61, 62})
    {
        editor.addVoice();
        editor.pressKey(key);
    }
    editor.setVoice(1);
    editor.setCursor(1);
    editor.markSaved();
    const VoiceEntry plain;

    // A plan that keeps everything where it is does nothing.
    editor.setVoices({{0, plain}, {1, plain}, {2, plain}});
    EXPECT_FALSE(editor.isModified());

    // Neither do plans that make no sense.
    for (const Plan& bad : {Plan{}, Plan{{0, plain}, {0, plain}}, Plan{{3, plain}},
                            Plan{{-2, plain}}, Plan{{0, {"", false}}}})
    {
        editor.setVoices(bad);
        EXPECT_FALSE(editor.isModified());
        EXPECT_EQ(editor.score().voices.size(), 3u);
    }

    // Reorder, rename, add one and remove another, all at once.
    editor.setVoices({{2, {"Cello", true}}, {1, {"Viola", true}}, {-1, {"New", true}}});
    EXPECT_TRUE(editor.isModified());
    // firstPitches() needs notes everywhere, and the added voice has none.
    const auto firstPitch = [&editor](std::size_t voice) {
        return editor.score().voices[voice].events.front().pitches.front().midi();
    };
    EXPECT_EQ(firstPitch(0), 62);
    EXPECT_EQ(firstPitch(1), 61);
    EXPECT_EQ(editor.score().voices.size(), 3u);
    EXPECT_TRUE(editor.score().voices[2].events.empty());
    EXPECT_EQ(editor.score().voices[2].clef, Clef::Bass);
    EXPECT_EQ(editor.score().voices[0].entry.name, "Cello");
    EXPECT_EQ(editor.voice(), 1); // the active voice moved along
    EXPECT_EQ(editor.cursor(), 1u);

    // One step back brings the removed voice and the old order and names.
    editor.undo();
    EXPECT_EQ(firstPitches(editor), (Pitches{60, 61, 62}));
    EXPECT_EQ(editor.voice(), 1);
    EXPECT_TRUE(editor.score().voices[0].entry.name.empty());
    EXPECT_FALSE(editor.isModified());
    editor.redo();
    EXPECT_EQ(firstPitch(0), 62);
    EXPECT_EQ(firstPitch(1), 61);

    // A hidden active voice hands over to the closest one that is shown.
    editor.setVoices({{0, {"Cello", true}}, {1, {"Viola", false}}, {2, {"New", true}}});
    EXPECT_EQ(editor.voice(), 0);
}

TEST(ScoreTest, VoiceNames)
{
    Editor editor;
    editor.addVoice();
    editor.setVoice(0);
    editor.markSaved();
    const VoiceEntry violin{"Violin", true}, cello{"Cello", true};

    editor.setVoiceEntries({violin}); // too few
    editor.setVoiceEntries({{}, {}}); // no change
    EXPECT_FALSE(editor.isModified());

    editor.setVoiceEntries({violin, cello});
    EXPECT_TRUE(editor.isModified());
    editor.moveVoice(1); // takes its name along
    EXPECT_EQ(editor.score().voices[0].entry, cello);
    EXPECT_EQ(editor.score().voices[1].entry, violin);
    editor.addVoice();
    EXPECT_EQ(editor.score().voices[2].entry, VoiceEntry{});
    editor.undo();
    editor.undo();
    EXPECT_EQ(editor.score().voices[0].entry, violin);
    editor.undo(); // both names at once
    EXPECT_EQ(editor.score().voices[0].entry, VoiceEntry{});
    EXPECT_EQ(editor.score().voices[1].entry, VoiceEntry{});
    EXPECT_FALSE(editor.isModified());
}

TEST(ScoreTest, HiddenVoices)
{
    Editor editor;
    for (int i = 0; i < 4; ++i)
        editor.addVoice();
    EXPECT_FALSE(editor.neighbour(1));
    /// @brief Shows some voices only, given as "+" and "-".
    const auto show = [&](const std::string& pattern) {
        std::vector<VoiceEntry> entries = editor.voiceEntries();
        for (std::size_t v = 0; v < entries.size(); ++v)
            entries[v].isShown = pattern[v] == '+';
        editor.setVoiceEntries(entries);
    };

    show("+-+--"); // the active one gets hidden
    EXPECT_EQ(editor.voice(), 2);
    EXPECT_EQ(shownVoices(editor.score()), (std::vector<int>{0, 2}));
    editor.setVoice(1); // hidden
    EXPECT_EQ(editor.voice(), 2);
    EXPECT_EQ(editor.neighbour(-1), 0);
    EXPECT_FALSE(editor.neighbour(1));
    show("-----"); // not possible
    EXPECT_EQ(shownVoices(editor.score()).size(), 2u);

    editor.moveVoice(-1); // past the hidden one
    EXPECT_EQ(editor.voice(), 0);
    editor.undo();
    editor.undo();
    EXPECT_EQ(shownVoices(editor.score()).size(), 5u);

    editor.setVoice(1);
    editor.showOnlyActiveVoice();
    EXPECT_EQ(shownVoices(editor.score()), std::vector<int>{1});
    editor.removeVoice(); // another one has to appear
    EXPECT_EQ(shownVoices(editor.score()), std::vector<int>{editor.voice()});
    editor.showAllVoices();
    EXPECT_EQ(shownVoices(editor.score()).size(), 4u);

    editor.setJoinsRests(false);
    EXPECT_FALSE(editor.score().joinsRests);
    editor.undo();
    EXPECT_TRUE(editor.score().joinsRests);

    Score score;
    score.voices.resize(2);
    score.voices[0].entry.isShown = false;
    editor.load(score);
    EXPECT_EQ(editor.voice(), 1);
    score.voices[1].entry.isShown = false;
    editor.load(score);
    EXPECT_EQ(shownVoices(editor.score()), std::vector<int>{0});
}

TEST(ScoreTest, VoiceVolumes)
{
    using Volumes = std::vector<int>;
    Editor editor;
    editor.addVoice();
    editor.addVoice();
    editor.setVoice(1);
    editor.markSaved();
    const auto volumes = [&] {
        Volumes result;
        for (const VoiceEntry& entry : editor.voiceEntries())
            result.push_back(entry.volume);
        return result;
    };
    editor.setVolume(150); // limited, so there is no change
    editor.resetVolumes();
    EXPECT_FALSE(editor.isModified());

    // Moving a slider is a single step, for each voice.
    for (const int volume : {90, 80, -5, 70})
        editor.setVolume(volume);
    editor.setVoice(2);
    editor.setVolume(50);
    EXPECT_EQ(volumes(), (Volumes{100, 70, 50}));
    EXPECT_TRUE(editor.isModified());
    editor.undo();
    EXPECT_EQ(volumes(), (Volumes{100, 70, 100}));
    editor.undo();
    EXPECT_EQ(volumes(), (Volumes{100, 100, 100}));
    EXPECT_FALSE(editor.isModified());
    editor.redo();
    editor.setVoice(1);
    editor.setVolume(60); // not part of the step before
    editor.markSaved();
    editor.setVolume(40);
    editor.undo();
    EXPECT_EQ(volumes(), (Volumes{100, 60, 100}));
    EXPECT_FALSE(editor.isModified());
    editor.undo();
    EXPECT_EQ(volumes(), (Volumes{100, 70, 100}));

    editor.focusActiveVoice();
    EXPECT_EQ(volumes(), (Volumes{kBackgroundVolume, 100, kBackgroundVolume}));
    editor.moveVoice(1); // takes its volume along
    EXPECT_EQ(volumes(), (Volumes{kBackgroundVolume, kBackgroundVolume, 100}));
    editor.resetVolumes();
    EXPECT_EQ(volumes(), (Volumes{100, 100, 100}));
    editor.undo();
    editor.undo();
    editor.undo(); // the focus in one step
    EXPECT_EQ(volumes(), (Volumes{100, 70, 100}));
}

TEST(ScoreTest, SheetNames)
{
    Score score;
    score.voices.resize(7);
    score.heading.subtitle = "Opus 1";
    EXPECT_EQ(sheetName(score), "");
    EXPECT_EQ(sheetOf(score).heading.subtitle, "Opus 1");
    score.voices[0].entry.isShown = false;
    score.voices[1].entry.name = "Violin I";
    EXPECT_EQ(sheetName(score), "Violin I, Voice 3, Voice 4 and 3 more");
    EXPECT_EQ(sheetOf(score).heading.subtitle, "Opus 1\nViolin I, Voice 3, Voice 4 and 3 more");
    EXPECT_EQ(sheetOf(score).voices.size(), 6u);
}

TEST(ScoreTest, UndoRestoresEveryVoice)
{
    // Changes of all kinds in several voices, each compared with a full copy of the score.
    Editor editor;
    std::vector<Score> scores{editor.score()};
    const auto step = [&](const std::function<void()>& change) {
        editor.markSaved();
        change();
        ASSERT_TRUE(editor.isModified()); // otherwise there is nothing to undo
        scores.push_back(editor.score());
    };
    for (int round = 0; round < 3; ++round)
    {
        step([&] { editor.pressKey(60 + round); });
        step([&] { editor.addVoice(); });
        step([&] { editor.pressKey(50 + round); });
        step([&] { editor.toggleDynamic(Dynamic::P); });
        step([&] { editor.setVoice(0); editor.pressKey(70); });
        step([&] { editor.moveVoice(1); });
        step([&] {
            const Clef clef = editor.score().voices[editor.voice()].clef;
            editor.setClef(clef == Clef::Bass ? Clef::Treble : Clef::Bass);
        });
        step([&] { editor.setTempo(100 + round); });
        step([&] {
            editor.startAtMeasure(0, round + 2);
            editor.setTimeSignature({2 + round % 2, 4}, Editor::Extent::FromHere);
        });
        step([&] { editor.setKey({round + 1}, Editor::Extent::FromHere); });
        step([&] {
            const Clef clef = editor.score().voices[0].clefAt(editor.changeTime());
            editor.setClef(clef == Clef::Bass ? Clef::Treble : Clef::Bass,
                           Editor::Extent::FromHere);
        });
        editor.setCursor(0);
    }
    step([&] { editor.removeVoice(); });

    const auto expectScore = [&](std::size_t index) {
        SCOPED_TRACE(testing::Message() << "step " << index);
        const Score& expected = scores[index];
        const Score& actual = editor.score();
        ASSERT_EQ(actual.voices.size(), expected.voices.size());
        for (std::size_t v = 0; v < expected.voices.size(); ++v)
        {
            EXPECT_EQ(actual.voices[v].clef, expected.voices[v].clef);
            EXPECT_EQ(actual.voices[v].clefChanges, expected.voices[v].clefChanges);
            EXPECT_TRUE(actual.voices[v].events == expected.voices[v].events);
        }
        EXPECT_EQ(actual.tempos, expected.tempos);
        EXPECT_EQ(actual.timeChanges, expected.timeChanges);
        EXPECT_EQ(actual.keyChanges, expected.keyChanges);
    };
    for (int pass = 0; pass < 2; ++pass)
    {
        for (std::size_t i = scores.size() - 1; i-- > 0;)
        {
            editor.undo();
            expectScore(i);
        }
        for (std::size_t i = 1; i < scores.size(); ++i)
        {
            editor.redo();
            expectScore(i);
        }
    }
}

TEST(ScoreTest, Modified)
{
    Editor editor;
    EXPECT_FALSE(editor.isModified());
    editor.pressKey(60);
    EXPECT_TRUE(editor.isModified());
    editor.undo();
    EXPECT_FALSE(editor.isModified());
    editor.redo();
    editor.markSaved();
    EXPECT_FALSE(editor.isModified());

    // Toggling the only note of a chord changes nothing and keeps the history.
    editor.setInput({{4, false}, true, false});
    editor.pressKey(60);
    EXPECT_FALSE(editor.isModified());

    // A different change after undo is not the saved state.
    editor.undo();
    EXPECT_TRUE(editor.isModified());
    editor.setCursor(0);
    editor.pressKey(62);
    EXPECT_TRUE(editor.isModified());

    editor.load(Score{});
    EXPECT_FALSE(editor.isModified());
    EXPECT_FALSE(editor.canUndo());
    EXPECT_TRUE(editor.events().empty());
}

TEST(ScoreTest, Tempo)
{
    Editor editor;
    EXPECT_EQ(editor.score().tempoAt(0), kDefaultTempo);
    editor.setTempo(90); // at the start, before any note
    EXPECT_EQ(editor.score().tempos, (std::map<int, int>{{0, 90}}));
    for (int i = 0; i < 4; ++i)
        editor.pressKey(60 + i);
    editor.selectEvent(0, 2);
    EXPECT_FALSE(editor.tempoMark());
    for (int tempo = 120; tempo <= 125; ++tempo) // a slider
        editor.setTempo(tempo);
    EXPECT_EQ(editor.score().tempos, (std::map<int, int>{{0, 90}, {96, 125}}));
    EXPECT_EQ(editor.score().tempoAt(95), 90);
    EXPECT_EQ(editor.score().tempoAt(144), 125);
    editor.undo();
    EXPECT_EQ(editor.score().tempos, (std::map<int, int>{{0, 90}}));
    EXPECT_EQ(editor.events().size(), 4u);
    editor.redo();
    EXPECT_EQ(editor.tempoMark(), 125);

    // Another place is another step, also in another voice.
    editor.addVoice();
    editor.startAtMeasure(1, 0);
    editor.setTempo(91);
    EXPECT_EQ(editor.score().tempos, (std::map<int, int>{{0, 91}, {96, 125}}));
    editor.setTempo(std::nullopt);
    EXPECT_EQ(editor.score().tempos, (std::map<int, int>{{96, 125}}));
    editor.undo();
    EXPECT_EQ(editor.tempoMark(), 91);
    editor.undo();
    EXPECT_EQ(editor.tempoMark(), 90);

    // Undo leads back to the saved state.
    editor.setTempo(80);
    editor.markSaved();
    editor.setTempo(81);
    EXPECT_TRUE(editor.isModified());
    editor.undo();
    EXPECT_EQ(editor.tempoMark(), 80);
    EXPECT_FALSE(editor.isModified());
    editor.setTempo(100000);
    EXPECT_EQ(editor.tempoMark(), kMaxTempo);
}

/// @brief Lists the lengths of the events in the active voice.
/// @param editor The editor.
/// @return Lengths in ticks; those of rests are negative.
static std::vector<int> lengths(const Editor& editor)
{
    std::vector<int> result;
    for (const Event& event : editor.events())
        result.push_back(event.isRest() ? -event.value.ticks() : event.value.ticks());
    return result;
}

/// @brief Chooses the note value for the next input.
/// @param editor The editor.
/// @param value  The note value.
static void setValue(Editor& editor, NoteValue value)
{
    Editor::Input input = editor.input();
    input.value = value;
    editor.setInput(input);
}

TEST(ScoreTest, Letters)
{
    constexpr int kC = 0, kD = 1, kE = 2, kF = 3, kG = 4, kA = 5, kB = 6;
    Editor editor;
    const auto last = [&] { return editor.currentEvent()->pitches.back().name(); };
    const auto press = [&](int letter) {
        editor.pressLetter(letter);
        return last();
    };
    editor.pressLetter(-1);
    editor.pressLetter(7);
    EXPECT_FALSE(editor.canUndo());

    // The first note is close to the middle of the staff, the others to the one before.
    EXPECT_EQ(press(kG), "G4");
    EXPECT_EQ(press(kC), "C5"); // a fourth up rather than a fifth down
    EXPECT_EQ(press(kG), "G4");
    EXPECT_EQ(press(kD), "D4");
    EXPECT_EQ(press(kB), "B3");
    editor.insertRest(); // does not count
    EXPECT_EQ(press(kC), "C4");
    EXPECT_EQ(editor.events().size(), 7u);

    // A selected note is replaced, and is the one to be close to.
    editor.selectEvent(0, 1);
    editor.transpose(12);
    EXPECT_EQ(press(kA), "A5");
    EXPECT_EQ(editor.events().size(), 7u);

    // Chords grow upwards. The same key as one that is there removes it.
    editor.setCursor(7);
    Editor::Input input = editor.input();
    input.chord = true;
    editor.setInput(input);
    EXPECT_EQ(press(kE), "E4");
    EXPECT_EQ(press(kG), "G4");
    EXPECT_EQ(press(kC), "C5");
    EXPECT_EQ(editor.currentEvent()->pitches.size(), 4u);
    EXPECT_EQ(press(kC), "G4");
    EXPECT_EQ(editor.events().size(), 7u);

    Score bass;
    bass.voices[0].clef = Clef::Bass;
    editor.load(bass);
    EXPECT_EQ(press(kF), "F3");

    // It stays on the piano.
    input.chord = false;
    editor.setInput(input);
    editor.pressKey(21);
    EXPECT_EQ(press(kG), "G1");
    editor.pressKey(108);
    EXPECT_EQ(press(kD), "D7");
}

TEST(ScoreTest, LetterWithOctave)
{
    constexpr int kC = 0, kD = 1, kE = 2, kB = 6;
    Editor editor;
    const auto notes = [&] {
        std::string result;
        for (const Event& event : editor.events())
        {
            result += result.empty() ? "" : " ";
            for (const Pitch& pitch : event.pitches)
                result += pitch.name();
        }
        return result;
    };
    EXPECT_FALSE(editor.pressOctave(4)); // no letter before

    editor.pressLetter(kE);
    EXPECT_TRUE(editor.pressOctave(4));
    editor.pressLetter(kD);
    EXPECT_TRUE(editor.pressOctave(5));
    EXPECT_EQ(notes(), "E4 D5");
    EXPECT_TRUE(editor.pressOctave(6)); // corrects it
    EXPECT_EQ(notes(), "E4 D6");
    editor.undo(); // letter and octave together
    EXPECT_EQ(notes(), "E4");
    EXPECT_FALSE(editor.pressOctave(5)); // the letter is undone
    editor.redo();
    EXPECT_EQ(notes(), "E4 D6");

    // Not on the piano; the note stays as it is.
    editor.pressLetter(kD);
    EXPECT_FALSE(editor.pressOctave(0));
    EXPECT_FALSE(editor.pressOctave(8));
    EXPECT_FALSE(editor.pressOctave(-1));
    EXPECT_EQ(notes(), "E4 D6 D6");
    editor.pressLetter(kB);
    EXPECT_TRUE(editor.pressOctave(0));
    EXPECT_EQ(notes(), "E4 D6 D6 B0");

    // Only right after the letter.
    editor.pressLetter(kC);
    editor.moveCursor(-1);
    EXPECT_FALSE(editor.pressOctave(5));
    EXPECT_EQ(notes(), "E4 D6 D6 B0 C1");

    // A selected note is replaced, even if the letter alone changes nothing.
    editor.selectEvent(0, 0);
    editor.pressLetter(kE);
    EXPECT_TRUE(editor.pressOctave(5));
    EXPECT_EQ(notes(), "E5 D6 D6 B0 C1");
    editor.undo();
    EXPECT_EQ(notes(), "E4 D6 D6 B0 C1");

    // In a chord, the letter alone would remove the note that is there.
    editor.load(Score{});
    Editor::Input input = editor.input();
    input.chord = true;
    editor.setInput(input);
    editor.pressLetter(kC);
    EXPECT_TRUE(editor.pressOctave(4));
    editor.pressLetter(kE);
    EXPECT_EQ(notes(), "C4E4");
    editor.pressLetter(kE);
    EXPECT_EQ(notes(), "C4");
    EXPECT_TRUE(editor.pressOctave(5));
    EXPECT_EQ(notes(), "C4E4E5");
}

TEST(ScoreTest, Transpose)
{
    Editor editor;
    editor.transpose(1); // nothing there
    EXPECT_FALSE(editor.canUndo());
    editor.pressKey(60);
    editor.setInput({{4, false}, true, false});
    editor.pressKey(64);
    editor.setInput({{4, false}, false, false});
    editor.insertRest();
    EXPECT_FALSE(editor.hasSelectedNotes());
    EXPECT_FALSE(editor.canTranspose()); // a rest
    editor.pressKey(61);
    EXPECT_TRUE(editor.canTranspose());
    editor.transpose(1); // just entered, and not selected
    EXPECT_EQ(editor.currentEvent()->pitches[0].midi(), 62);
    EXPECT_FALSE(editor.selection());
    EXPECT_EQ(editor.events()[0].pitches[0].midi(), 60);
    editor.undo();
    EXPECT_EQ(editor.currentEvent()->pitches[0].midi(), 61);

    editor.moveCursor(-1);
    editor.transpose(1);
    EXPECT_EQ(editor.currentEvent()->pitches[0].midi(), 62);
    editor.transpose(-1);
    EXPECT_EQ(editor.currentEvent()->pitches[0], (Pitch{28, 1}));
    editor.setInput({{4, false}, false, true});
    editor.transpose(12); // stays sharp
    EXPECT_EQ(editor.currentEvent()->pitches[0], (Pitch{35, 1}));

    editor.extendSelection(0, 0); // the chord, the rest and the note
    editor.transpose(1);
    EXPECT_EQ(editor.events()[0].pitches[0].midi(), 61);
    EXPECT_EQ(editor.events()[0].pitches[1].midi(), 65);
    EXPECT_EQ(editor.events()[0].pitches[0].alter, -1);
    EXPECT_TRUE(editor.events()[1].isRest());
    EXPECT_EQ(editor.events()[2].pitches[0].midi(), 74);
    editor.undo();
    EXPECT_EQ(editor.events()[0].pitches[0].midi(), 60);
    EXPECT_EQ(editor.events()[2].pitches[0].midi(), 73);

    editor.transpose(36); // too high for one of them, so none moves
    EXPECT_EQ(editor.events()[0].pitches[0].midi(), 60);
}

TEST(ScoreTest, Change)
{
    Editor editor;
    EXPECT_TRUE(editor.input().change); // on by default
    editor.setInput({{4, false}, false, false, false});
    for (int i = 0; i < 4; ++i)
        editor.pressKey(60 + i);
    editor.selectEvent(0, 1);
    editor.toggleDynamic(Dynamic::F);
    editor.setInput({{16, false}, false, false, true});
    EXPECT_EQ(lengths(editor), (std::vector<int>{48, 48, 48, 48})); // just switched on
    EXPECT_EQ(editor.input().value, (NoteValue{4, false}));

    editor.pressKey(72);
    EXPECT_EQ(editor.events().size(), 4u);
    EXPECT_EQ(editor.cursor(), 2u);
    EXPECT_EQ(editor.events()[1].pitches[0].midi(), 72);
    EXPECT_EQ(editor.events()[1].dynamic, Dynamic::F);

    // Shorter: later notes keep their time. Longer: rests are used up first.
    setValue(editor, {8, false});
    EXPECT_EQ(lengths(editor), (std::vector<int>{48, 24, -24, 48, 48}));
    setValue(editor, {8, true});
    EXPECT_EQ(lengths(editor), (std::vector<int>{48, 36, -12, 48, 48}));
    setValue(editor, {4, false});
    EXPECT_EQ(lengths(editor), (std::vector<int>{48, 48, 48, 48}));
    setValue(editor, {2, false}); // no rest left, so the others move
    EXPECT_EQ(lengths(editor), (std::vector<int>{48, 96, 48, 48}));
    editor.undo();
    EXPECT_EQ(lengths(editor), (std::vector<int>{48, 48, 48, 48}));
    EXPECT_EQ(editor.input().value, (NoteValue{4, false}));

    // The value follows the selection. Nothing has to fill the end.
    editor.selectEvent(0, 3);
    setValue(editor, {16, false});
    EXPECT_EQ(lengths(editor), (std::vector<int>{48, 48, 48, 12}));
    editor.selectEvent(0, 0);
    EXPECT_EQ(editor.input().value, (NoteValue{4, false}));

    // Several notes at once, in both directions.
    for (const bool forwards : {true, false})
    {
        SCOPED_TRACE(forwards ? "forwards" : "backwards");
        editor.selectEvent(0, forwards ? 0 : 2);
        editor.extendSelection(0, forwards ? 2 : 0);
        setValue(editor, {8, false});
        EXPECT_EQ(lengths(editor), (std::vector<int>{24, -24, 24, -24, 24, -24, 12}));
        EXPECT_EQ(editor.selection()->first, 0u);
        EXPECT_EQ(editor.selection()->last, 4u);
        setValue(editor, {4, false});
        EXPECT_EQ(lengths(editor), (std::vector<int>{48, 48, 48, 12}));
        EXPECT_EQ(editor.selection()->first, 0u);
        EXPECT_EQ(editor.selection()->last, 2u);
        editor.undo();
        editor.undo();
        EXPECT_EQ(lengths(editor), (std::vector<int>{48, 48, 48, 12}));
    }

    // Chords, and a rest that becomes a note.
    editor.selectEvent(0, 0);
    editor.setInput({{4, false}, true, false, true});
    editor.pressKey(67);
    EXPECT_EQ(editor.events()[0].pitches.size(), 2u);
    editor.setInput({{4, false}, false, false, true});
    editor.pressKey(50);
    EXPECT_EQ(editor.events()[0].pitches.size(), 1u);
    editor.deleteCurrent();
    EXPECT_TRUE(editor.events()[0].isRest());
    EXPECT_TRUE(editor.isRestSelected());
    editor.pressKey(55);
    EXPECT_EQ(lengths(editor), (std::vector<int>{48, 48, 48, 12}));
    EXPECT_EQ(editor.cursor(), 1u);
    EXPECT_FALSE(editor.isRestSelected());

    // Without a selection, notes are added as usual.
    Editor empty;
    empty.setInput({{2, false}, false, false, true});
    empty.pressKey(60);
    EXPECT_EQ(lengths(empty), std::vector<int>{96});
}

TEST(ScoreTest, EntryDoesNotSelect)
{
    for (const bool change : {false, true})
    {
        SCOPED_TRACE(change ? "Change mode on" : "Change mode off");
        Editor editor;
        editor.setInput({{4, false}, false, false, change});
        for (int i = 0; i < 3; ++i)
        {
            editor.pressKey(60 + i);
            EXPECT_FALSE(editor.selection());
        }
        setValue(editor, {8, false}); // for the next note
        editor.pressKey(63);
        EXPECT_EQ(lengths(editor), (std::vector<int>{48, 48, 48, 24}));

        // A loudness still belongs to the note just entered, and playing starts there,
        // but a tempo mark goes where the cursor waits.
        editor.toggleDynamic(Dynamic::F);
        EXPECT_EQ(editor.events()[3].dynamic, Dynamic::F);
        EXPECT_EQ(editor.currentTime(), 144);
        EXPECT_EQ(editor.selectionTime(), 168);

        // To the last note and back.
        editor.moveCursor(1);
        EXPECT_FALSE(editor.selection());
        editor.moveCursor(-1);
        EXPECT_EQ(editor.selection()->first, 3u);
        EXPECT_EQ(editor.cursor(), 4u);
        editor.moveCursor(1);
        EXPECT_FALSE(editor.selection());
        EXPECT_EQ(editor.cursor(), 4u);
        editor.extendSelectionBy(-1);
        editor.extendSelectionBy(-1);
        EXPECT_EQ(editor.selection()->first, 2u);
        EXPECT_EQ(editor.selection()->last, 3u);

        // Taking back a wrong note must not select the one before it.
        editor.setCursor(4);
        editor.deleteCurrent();
        EXPECT_EQ(editor.events().size(), 3u);
        EXPECT_FALSE(editor.selection());
        editor.pressKey(70);
        EXPECT_EQ(editor.events().size(), 4u);
    }

    // Change the first of two notes, then go on behind it.
    Editor editor;
    editor.setInput({{4, false}, false, false, true});
    editor.pressKey(60);
    editor.pressKey(62);
    editor.selectEvent(0, 0);
    editor.pressKey(64);
    EXPECT_EQ(editor.events().size(), 2u);
    EXPECT_TRUE(editor.selection());
    editor.setCursor(editor.cursor());
    editor.pressKey(65);
    editor.pressKey(67);
    EXPECT_EQ(editor.events().size(), 4u);
    EXPECT_EQ(editor.events()[1].pitches[0].midi(), 65);
    EXPECT_EQ(editor.events()[2].pitches[0].midi(), 67);
}

/// @brief Describes the notes and rests of the active voice.
/// @param editor The editor.
/// @return Denominator of each event, with "." if dotted, "t" and the parts of its triplet if
///         there is one, and "r" before rests, such as "8t8 r4 4.".
static std::string rhythmOf(const Editor& editor)
{
    std::string result;
    for (const Event& e : editor.events())
        result += (result.empty() ? "" : " ") + std::string(e.isRest() ? "r" : "")
                  + std::to_string(e.value.denominator) + (e.value.dotted ? "." : "")
                  + (e.value.triplet != 0 ? "t" + std::to_string(e.value.triplet) : "");
    return result;
}

/// @brief Changes the length of the input.
/// @param editor  The editor.
/// @param value   The note value. Its triplet only has to be other than 0.
/// @param change  Whether the selection follows.
static void chooseValue(Editor& editor, NoteValue value, bool change = true)
{
    editor.setInput({value, false, false, change});
}

/// @brief Switches the triplets on or off, like the button.
/// @param editor The editor.
static void toggleTriplet(Editor& editor)
{
    Editor::Input input = editor.input();
    input.toggleTriplet();
    editor.setInput(input);
}

/// @brief Checks that all triplets of a score are complete.
/// @param score The score.
/// @return True if they are.
static bool hasCompleteTriplets(const Score& score)
{
    for (const Voice& voice : score.voices)
        for (const Triplet& triplet : tripletsOf(voice.events))
        {
            int ticks = 0;
            for (std::size_t i = triplet.first; i <= triplet.last; ++i)
                ticks += voice.events[i].value.ticks();
            if (ticks != tripletTicks(triplet.unit))
                return false;
        }
    return true;
}

TEST(ScoreTest, TripletValues)
{
    EXPECT_EQ((NoteValue{8, false, 8}).ticks() * 3, (NoteValue{4, false}).ticks());
    EXPECT_EQ((NoteValue{8, true, 8}).ticks(), (NoteValue{8, false}).ticks());
    for (int unit = kLongestTriplet; unit <= kShortestTriplet; unit *= 2)
        EXPECT_EQ((NoteValue{unit, false, unit}).ticks() * 3, tripletTicks(unit));
    EXPECT_EQ(largestValueWithin(40, 8), (NoteValue{4, false, 8}));
    EXPECT_EQ(largestValueWithin(1, 8).ticks(), 1);
    for (int start = 0; start < 48; ++start)
    {
        int ticks = 0;
        for (const Event& rest : tripletRests(start, 48, 8))
            ticks += rest.value.ticks();
        EXPECT_EQ(ticks, 48 - start);
    }

    // Dotted notes, and several triplets in a row
    const auto t = [](int denominator, bool dotted = false) {
        return Event{{Pitch{}}, {denominator, dotted, 8}};
    };
    const std::vector<Event> events{t(16), t(8, true), t(8), {{}, {4}},
                                    t(8, true), t(16), t(8), t(4), t(8)};
    const std::vector<Triplet> triplets = tripletsOf(events);
    ASSERT_EQ(triplets.size(), 3u);
    EXPECT_EQ(triplets[0].last, 2u);
    EXPECT_EQ(triplets[1].first, 4u);
    EXPECT_EQ(triplets[1].last, 6u);
    EXPECT_EQ(tripletAt(events, 8)->first, 7u);
    EXPECT_FALSE(tripletAt(events, 3));
    EXPECT_FALSE(tripletAt(events, 9));
}

TEST(ScoreTest, EnterTriplets)
{
    Editor editor;
    chooseValue(editor, {8, false, 8});
    editor.pressKey(60);
    EXPECT_EQ(rhythmOf(editor), "8t8 r8t8 r8t8");
    editor.pressKey(62);
    editor.pressKey(64);
    EXPECT_EQ(rhythmOf(editor), "8t8 8t8 8t8");
    editor.pressKey(65); // starts another one
    EXPECT_EQ(rhythmOf(editor), "8t8 8t8 8t8 8t8 r8t8 r8t8");
    // A longer note, although triplets are off, and one that does not fit
    chooseValue(editor, {4, false});
    editor.pressKey(67);
    EXPECT_EQ(rhythmOf(editor), "8t8 8t8 8t8 8t8 4t8");
    editor.pressKey(69);
    EXPECT_EQ(rhythmOf(editor), "8t8 8t8 8t8 8t8 4t8 4");
    editor.undo();
    editor.undo();
    editor.insertRest({8, false});
    editor.pressKey(67);
    EXPECT_EQ(rhythmOf(editor), "8t8 8t8 8t8 8t8 r8t8 8t8");

    // In the middle, there is only room behind the triplet.
    editor.setCursor(1);
    editor.pressKey(72);
    EXPECT_EQ(rhythmOf(editor), "8t8 8t8 8t8 4 8t8 r8t8 8t8");
    EXPECT_EQ(editor.cursor(), 4u);

    // In rests, nothing else moves. A shorter triplet if there is not enough time.
    Editor rests;
    chooseValue(rests, {2, false});
    rests.insertRest();
    rests.pressKey(60);
    rests.selectEvent(0, 0);
    chooseValue(rests, {4, false, 4}, false);
    rests.pressKey(62);
    EXPECT_EQ(rhythmOf(rests), "4t4 r4t4 r4t4 2");
    rests.undo();
    chooseValue(rests, {8, true, 8}, false);
    rests.pressKey(62);
    EXPECT_EQ(rhythmOf(rests), "8.t8 r16t8 r8t8 r4 2");
    rests.undo();
    chooseValue(rests, {2, false, 2}, false);
    rests.pressKey(62);
    EXPECT_EQ(rhythmOf(rests), "4t4 r4t4 r4t4 2");

    // No triplets of whole notes
    Editor whole;
    chooseValue(whole, {1, false, 1});
    whole.pressKey(60);
    EXPECT_EQ(rhythmOf(whole), "1");
}

TEST(ScoreTest, ChangeTriplets)
{
    Editor editor;
    chooseValue(editor, {8, false});
    for (int i = 0; i < 6; ++i)
        editor.pressKey(60 + i);
    chooseValue(editor, {4, false});
    editor.pressKey(72);
    const std::vector<Event> before = editor.events();

    // Several notes keep their order. The rest makes sure that the last note does not move.
    editor.selectEvent(0, 0);
    editor.extendSelection(0, 5);
    toggleTriplet(editor);
    EXPECT_EQ(rhythmOf(editor), "8t8 8t8 8t8 8t8 8t8 8t8 r4 4");
    EXPECT_EQ(editor.selection()->first, 0u);
    EXPECT_EQ(editor.selection()->last, 5u);
    EXPECT_NE(editor.input().value.triplet, 0);
    toggleTriplet(editor);
    EXPECT_EQ(editor.events(), before);
    EXPECT_EQ(editor.selection()->last, 5u);

    // All three get longer, one of them only takes the time of rests.
    toggleTriplet(editor);
    editor.selectEvent(0, 0);
    editor.extendSelection(0, 2);
    chooseValue(editor, {4, false, 8});
    EXPECT_EQ(rhythmOf(editor), "4t4 4t4 4t4 8t8 8t8 8t8 r4 4");
    editor.undo();
    editor.selectEvent(0, 0);
    chooseValue(editor, {16, false, 8});
    EXPECT_EQ(rhythmOf(editor), "16t8 r16t8 8t8 8t8 8t8 8t8 8t8 r4 4");
    chooseValue(editor, {4, false, 8});
    EXPECT_EQ(rhythmOf(editor), "8t8 8t8 8t8 8t8 8t8 8t8 r4 4");

    // Different lengths, and something missing
    Editor mixed;
    for (const NoteValue value : {NoteValue{8, true}, {16, false}, {8, false}, {4, false}})
    {
        chooseValue(mixed, value);
        mixed.pressKey(60);
    }
    mixed.selectAll();
    toggleTriplet(mixed);
    EXPECT_EQ(rhythmOf(mixed), "8.t8 16t8 8t8 4t4 r4t4 r4t4");
    EXPECT_EQ(mixed.selection()->last, 3u);
    mixed.selectEvent(0, 1); // any of its notes will do
    toggleTriplet(mixed);
    EXPECT_EQ(rhythmOf(mixed), "8. 16 8 4t4 r4t4 r4t4");

    // A whole note cannot become one, so nothing happens.
    Editor whole;
    chooseValue(whole, {1, false});
    whole.pressKey(60);
    whole.selectEvent(0, 0);
    whole.markSaved();
    toggleTriplet(whole);
    EXPECT_FALSE(whole.isModified());
    EXPECT_EQ(whole.input().value.triplet, 0);
}

TEST(ScoreTest, DeleteInTriplets)
{
    Editor editor;
    chooseValue(editor, {8, false, 8});
    for (const int key : {60, 62, 64})
        editor.pressKey(key);
    chooseValue(editor, {4, false});
    editor.pressKey(72);

    // Going back from the end, the triplet stays complete until nothing is left of it.
    editor.setCursor(3);
    editor.deleteCurrent();
    EXPECT_EQ(rhythmOf(editor), "8t8 8t8 r8t8 4");
    EXPECT_TRUE(editor.isRestSelected());
    const Editor replaced = [&] {
        Editor copy = editor;
        copy.pressKey(65);
        return copy;
    }();
    EXPECT_EQ(rhythmOf(replaced), "8t8 8t8 8t8 4");
    editor.deleteCurrent(); // passes the rest
    EXPECT_EQ(rhythmOf(editor), "8t8 8t8 r8t8 4");
    editor.deleteCurrent();
    editor.deleteCurrent();
    EXPECT_EQ(rhythmOf(editor), "8t8 r8t8 r8t8 4");
    editor.deleteCurrent();
    EXPECT_EQ(rhythmOf(editor), "r4 4");
    EXPECT_TRUE(editor.isRestSelected());
    editor.deleteCurrent();
    EXPECT_EQ(rhythmOf(editor), "4");

    // Several at once: rests first, which can only be removed as a whole
    for (int i = 0; i < 4; ++i) // passing a rest is no change
        editor.undo();
    EXPECT_EQ(rhythmOf(editor), "8t8 8t8 8t8 4");
    editor.selectEvent(0, 1);
    editor.extendSelection(0, 2);
    editor.deleteCurrent();
    EXPECT_EQ(rhythmOf(editor), "8t8 r8t8 r8t8 4");
    editor.deleteCurrent();
    EXPECT_EQ(rhythmOf(editor), "8t8 r8t8 r8t8 4");
    editor.undo();
    editor.selectEvent(0, 0);
    editor.extendSelection(0, 2);
    editor.deleteCurrent();
    EXPECT_EQ(rhythmOf(editor), "r4 4");
    EXPECT_TRUE(editor.isRestSelected());
}

TEST(ScoreTest, CopyTriplets)
{
    Editor editor;
    chooseValue(editor, {8, false, 8});
    for (const int key : {60, 62, 64})
        editor.pressKey(key);
    chooseValue(editor, {4, false});
    for (const int key : {72, 74, 76})
        editor.pressKey(key);
    const std::vector<Event> before = editor.events();

    // Rests stand for the notes that were not selected.
    editor.selectEvent(0, 1);
    editor.extendSelection(0, 3);
    editor.copy();
    editor.selectEvent(0, 4);
    editor.paste();
    EXPECT_EQ(rhythmOf(editor), "8t8 8t8 8t8 4 r8t8 8t8 8t8 4");
    editor.undo();

    // It is pasted behind a triplet rather than into it, and replaces triplets as a whole.
    editor.selectEvent(0, 3);
    editor.copy();
    editor.setCursor(1);
    editor.paste();
    EXPECT_EQ(editor.events(), before);
    Editor eighth = editor;
    eighth.setCursor(6);
    chooseValue(eighth, {8, false}, false);
    eighth.pressKey(77);
    eighth.selectEvent(0, 6);
    eighth.copy();
    eighth.setCursor(0);
    eighth.paste();
    EXPECT_EQ(rhythmOf(eighth), "8 r8 4 4 4 8");
}

TEST(ScoreTest, TripletsAcrossBarlines)
{
    // The upbeat moves a barline into the triplet: it stays, and its middle note is divided.
    Editor editor;
    chooseValue(editor, {4, false, 4});
    for (const int key : {60, 62, 64})
        editor.pressKey(key);
    editor.setUpbeat(48);
    EXPECT_EQ(rhythmOf(editor), "4t4 4t4 4t4");
    const std::vector<Measure> measures = buildMeasures(editor.score());
    ASSERT_EQ(measures.size(), 2u);
    ASSERT_EQ(measures[0].parts.size(), 2u);
    ASSERT_EQ(measures[1].parts.size(), 2u);
    EXPECT_EQ(measures[0].parts[1].value, (NoteValue{8, false, 4}));
    EXPECT_TRUE(measures[0].parts[1].tiedToNext);
    EXPECT_EQ(measures[1].parts[0].value, (NoteValue{8, false, 4}));
    EXPECT_TRUE(measures[1].parts[0].continuation);
    for (const Measure& measure : measures)
        for (const Part& part : measure.parts)
            EXPECT_EQ(part.triplet.last, 2u);

    // Whatever the barline divides adds up.
    for (int unit = kLongestTriplet; unit <= kShortestTriplet; unit *= 2)
        for (const int denominator : {unit, 2 * unit})
            for (int upbeat = 3; upbeat < 192; upbeat += 3)
            {
                Score score;
                score.upbeat = upbeat;
                const NoteValue value{std::min(denominator, 32), false, unit};
                int sum = 0;
                for (const NoteValue& part : writtenValues(score, upbeat - 1, value))
                    sum += part.ticks();
                EXPECT_EQ(sum, value.ticks()) << unit << " " << upbeat;
            }
}

TEST(ScoreTest, BeamsOfTriplets)
{
    const NoteValue t{8, false, 8}, eighth{8, false}, s{16, false, 16};
    using Sizes = std::vector<std::size_t>;
    // One for each triplet, and none together with other notes
    EXPECT_EQ(beamSizes({4, 4}, {t, t, t, t, t, t, eighth, eighth, eighth, eighth}),
              (Sizes{3, 3, 4}));
    EXPECT_EQ(beamSizes({4, 4}, {s, s, s, s, s, s}), (Sizes{3, 3}));
    EXPECT_EQ(beamSizes({4, 4}, {eighth, s, s, s}), Sizes{3});
    EXPECT_TRUE(beamSizes({4, 4}, {{4, false, 8}, t}).empty());
}

TEST(ScoreTest, TripletsStayComplete)
{
    // Many random changes, as a user might make them
    for (unsigned seed = 0; seed < 60; ++seed)
    {
        SCOPED_TRACE(testing::Message() << "seed " << seed);
        std::mt19937 random(seed);
        const auto below = [&](std::size_t end) {
            return static_cast<std::size_t>(random() % end);
        };
        Editor editor;
        editor.addVoice();
        for (int step = 0; step < 150; ++step)
        {
            const std::vector<Event> first = editor.score().voices[0].events;
            const std::vector<Event> second = editor.score().voices[1].events;
            editor.markSaved();
            const std::size_t action = below(14);
            const std::size_t count = editor.events().size();
            if (action < 4)
                editor.pressKey(60 + static_cast<int>(below(12)));
            else if (action == 4)
                chooseValue(editor, {1 << below(6), below(4) == 0, static_cast<int>(below(2))},
                         below(3) > 0);
            else if (action == 5)
                toggleTriplet(editor);
            else if (action == 6)
                editor.insertRest();
            else if (action == 7)
                editor.deleteCurrent();
            else if (action == 8 && count > 0)
                editor.selectEvent(editor.voice(), below(count));
            else if (action == 9 && count > 0)
                editor.extendSelection(static_cast<int>(below(2)), below(count));
            else if (action == 10)
                editor.setPosition(static_cast<int>(below(2)), below(count + 1));
            else if (action == 11)
                below(3) == 0 ? editor.cut() : editor.copy();
            else if (action == 12)
                editor.paste();
            else if (action == 13)
                below(2) == 0 ? editor.setUpbeat(static_cast<int>(below(32)) * 6)
                              : editor.toggleSlur();

            const Score& score = editor.score();
            ASSERT_TRUE(hasCompleteTriplets(score)) << "step " << step << " action " << action;
            if (const auto range = editor.selection())
            {
                ASSERT_LT(range->last, editor.events().size()) << "action " << action;
            }
            for (const auto& [voice, range] : editor.selectedVoices())
                ASSERT_LT(range.last, score.voices[voice].events.size()) << "action " << action;
            ASSERT_LE(editor.cursor(), editor.events().size());
            // What is written fills the bars exactly.
            const std::vector<Measure> measures = buildMeasures(score);
            for (std::size_t m = 0; m < measures.size(); ++m)
                for (const int ticks : measures[m].ticks)
                    ASSERT_LE(ticks, score.measureLength(static_cast<int>(m)));
            if (editor.isModified())
            {
                editor.undo();
                ASSERT_EQ(editor.score().voices[0].events, first) << "action " << action;
                ASSERT_EQ(editor.score().voices[1].events, second) << "action " << action;
                editor.redo();
            }
        }
    }
}

TEST(ScoreTest, RestoreUnsaved)
{
    Editor source;
    source.pressKey(60);
    Editor editor;
    const int before = editor.revision();
    editor.restoreUnsaved(source.score());
    EXPECT_NE(editor.revision(), before);
    EXPECT_EQ(editor.events(), source.events());
    EXPECT_TRUE(editor.isModified());
    EXPECT_FALSE(editor.canUndo());
    // Undoing later changes does not make it a saved one.
    editor.pressKey(62);
    editor.undo();
    EXPECT_TRUE(editor.isModified());
    editor.markSaved();
    EXPECT_FALSE(editor.isModified());
}

/// @brief Creates a note or chord for the tests of shared staves.
/// @param steps       Diatonic positions, see Pitch::step; none for a rest.
/// @param denominator Note value.
/// @return The event.
static Event sharedNote(const std::vector<int>& steps, int denominator = 4)
{
    Event event;
    for (const int step : steps)
        event.pitches.push_back({step, 0});
    event.value.denominator = denominator;
    return event;
}

/// @brief Creates a score with two voices on one staff.
/// @param upper Events of the upper voice.
/// @param lower Events of the lower voice.
/// @return The score.
static Score sharedStaff(const std::vector<Event>& upper, const std::vector<Event>& lower)
{
    Score score;
    score.voices = {{Clef::Treble, upper}, {Clef::Treble, lower}};
    score.voices[1].entry.sharesStaff = true;
    return score;
}

/// @brief Finds the symbols of a voice in the first bar.
/// @param score The score.
/// @param voice Index of the voice.
/// @return The symbols in order.
static std::vector<Part> firstBarOf(const Score& score, int voice)
{
    std::vector<Part> parts;
    const std::vector<Measure> measures = buildMeasures(score);
    for (const Part& part : measures.front().parts)
        if (part.voice == voice)
            parts.push_back(part);
    return parts;
}

TEST(SharedStaffTest, HasRoomForTwo)
{
    std::vector<VoiceEntry> entries(5);
    for (VoiceEntry& entry : entries)
        entry.sharesStaff = true;
    tidyStaves(entries);
    EXPECT_EQ(stavesOf(entries), (std::vector<int>{0, 0, 1, 1, 2}));
    EXPECT_FALSE(entries[0].sharesStaff);

    // Voices only stay together with the one they were with.
    EXPECT_EQ(stavesOf(rearranged(entries, {1, 0, 2, 3, 4})), (std::vector<int>{0, 0, 1, 1, 2}));
    EXPECT_EQ(stavesOf(rearranged(entries, {0, 2, 1, 3, 4})), (std::vector<int>{0, 1, 2, 3, 4}));
    EXPECT_EQ(stavesOf(rearranged(entries, {1, 2, 3})), (std::vector<int>{0, 1, 1}));
}

TEST(SharedStaffTest, DividesBars)
{
    const Event whole = sharedNote({33}, 1), rest = sharedNote({}, 1);
    const auto sides = [](const Score& score) {
        return std::pair(firstBarOf(score, 0)[0].side, firstBarOf(score, 1)[0].side);
    };
    EXPECT_EQ(sides(sharedStaff({whole}, {whole})), std::pair(Side::Upper, Side::Lower));

    // One player does not need the rests of the other voice.
    Score score = sharedStaff({whole}, {rest});
    EXPECT_EQ(sides(score), std::pair(Side::Alone, Side::Lower));
    EXPECT_TRUE(firstBarOf(score, 1)[0].isHidden);
    score.voices[1].entry.name = "Alto";
    EXPECT_EQ(sides(score), std::pair(Side::Upper, Side::Lower));
    EXPECT_FALSE(firstBarOf(score, 1)[0].isHidden);

    // Nothing in the other voice yet
    EXPECT_EQ(firstBarOf(sharedStaff({whole}, {}), 0)[0].side, Side::Alone);

    // Common rests are written once.
    score = sharedStaff({sharedNote({}), sharedNote({33})}, {sharedNote({}), sharedNote({30})});
    EXPECT_FALSE(firstBarOf(score, 0)[0].isHidden);
    EXPECT_TRUE(firstBarOf(score, 1)[0].isHidden);
    EXPECT_EQ(firstBarOf(score, 0)[0].side, Side::Alone);
    EXPECT_EQ(firstBarOf(score, 0)[1].side, Side::Upper);
}

TEST(SharedStaffTest, AccidentalsCountForBoth)
{
    Event sharp = sharedNote({31});
    sharp.pitches[0].alter = 1;
    const Event natural = sharedNote({31});
    const Score score = sharedStaff({sharp, sharedNote({35}), sharp},
                                    {sharedNote({28}), natural, sharedNote({28})});
    EXPECT_EQ(firstBarOf(score, 0)[0].accidentals[0], 1);
    EXPECT_EQ(firstBarOf(score, 1)[1].accidentals[0], 0); // because of the upper voice
    EXPECT_EQ(firstBarOf(score, 0)[2].accidentals[0], 1); // and back again

    Score apart = score;
    apart.voices[1].entry.sharesStaff = false;
    EXPECT_EQ(firstBarOf(apart, 1)[1].accidentals[0], std::nullopt);
}

TEST(SharedStaffTest, WithoutTheOtherVoice)
{
    Score score = sharedStaff({sharedNote({33})}, {sharedNote({28})});
    score.voices.insert(score.voices.begin(), Voice{});
    score.voices[1].entry.isShown = false;
    const Score sheet = sheetOf(score);
    ASSERT_EQ(sheet.voices.size(), 2u);
    EXPECT_FALSE(sheet.voices[1].entry.sharesStaff); // not on the staff of the first one
    // Two staves without names are a piano, no matter how many voices there are.
    score.voices[1].entry.isShown = true;
    EXPECT_EQ(instrumentsOf(score.voices), (std::vector<Instrument>{{0, 2}}));
}

TEST(SharedStaffTest, Editing)
{
    Editor editor;
    for (int i = 0; i < 5; ++i)
        editor.pressKey(72);
    editor.setClef(Clef::Bass);
    ASSERT_TRUE(editor.canAddSecondVoice());
    editor.addSecondVoice();
    EXPECT_EQ(editor.voice(), 1);
    EXPECT_FALSE(editor.canAddSecondVoice());
    editor.addSecondVoice();
    ASSERT_EQ(editor.score().voices.size(), 2u);
    EXPECT_TRUE(editor.score().voices[1].entry.sharesStaff);
    EXPECT_EQ(editor.score().voices[1].clef, Clef::Bass);

    // It starts in the current bar.
    editor.pressKey(60);
    const std::vector<Event>& events = editor.score().voices[1].events;
    ASSERT_EQ(events.size(), 2u);
    EXPECT_TRUE(events[0].isRest());
    EXPECT_EQ(events[0].value.ticks(), 192);

    editor.setClef(Clef::Treble); // for both
    EXPECT_EQ(editor.score().voices[0].clef, Clef::Treble);
    EXPECT_EQ(editor.score().voices[1].clef, Clef::Treble);

    editor.setVoice(0);
    editor.removeVoice();
    EXPECT_FALSE(editor.score().voices[0].entry.sharesStaff);
    editor.undo();
    EXPECT_TRUE(editor.score().voices[1].entry.sharesStaff);
    editor.moveVoice(1); // changes places on the staff
    EXPECT_TRUE(editor.score().voices[1].entry.sharesStaff);
    EXPECT_EQ(editor.score().voices[1].events.size(), 5u);
}

TEST(ArticulationTest, Toggling)
{
    Editor editor;
    EXPECT_FALSE(editor.canHaveArticulations());
    editor.toggleArticulation(Articulation::Accent); // nothing there
    editor.pressKey(60);
    editor.pressKey(62);
    const auto of = [&](std::size_t event) {
        return editor.score().voices[0].events[event].articulations;
    };
    using Signs = std::set<Articulation>;
    editor.toggleArticulation(Articulation::Staccato);
    editor.toggleArticulation(Articulation::Accent);
    EXPECT_EQ(of(1), (Signs{Articulation::Staccato, Articulation::Accent}));
    EXPECT_TRUE(of(0).empty());

    // For all, if only some have it
    editor.selectAll();
    EXPECT_FALSE(editor.hasArticulation(Articulation::Staccato));
    editor.toggleArticulation(Articulation::Staccato);
    EXPECT_TRUE(editor.hasArticulation(Articulation::Staccato));
    EXPECT_EQ(of(0), Signs{Articulation::Staccato});

    // Some replace each other, others go together.
    editor.toggleArticulation(Articulation::Tenuto);
    EXPECT_EQ(of(0), (Signs{Articulation::Staccato, Articulation::Tenuto}));
    editor.toggleArticulation(Articulation::Staccatissimo);
    EXPECT_EQ(of(0), Signs{Articulation::Staccatissimo});
    editor.toggleArticulation(Articulation::Marcato);
    EXPECT_EQ(of(1), (Signs{Articulation::Staccatissimo, Articulation::Marcato}));
    editor.toggleArticulation(Articulation::Marcato);
    EXPECT_EQ(of(1), Signs{Articulation::Staccatissimo});
    editor.undo();
    EXPECT_EQ(of(1), (Signs{Articulation::Staccatissimo, Articulation::Marcato}));
}

TEST(ArticulationTest, NotForRests)
{
    std::vector<Event> events{{{Pitch{}}, {4, false}}, {{}, {4, false}}};
    for (Event& event : events)
        event.articulations = {Articulation::Tenuto};
    tidyJoins(events);
    EXPECT_EQ(events[0].articulations.size(), 1u);
    EXPECT_TRUE(events[1].articulations.empty());
}

/// @brief Creates an editor with quarter notes, and the cursor behind the last one.
/// @param count Number of notes.
/// @param midi  Their key on the piano.
/// @return The editor.
static Editor quarters(int count, int midi = 60)
{
    Editor editor;
    for (int i = 0; i < count; ++i)
        editor.pressKey(midi);
    return editor;
}

constexpr Editor::Extent kFromHere = Editor::Extent::FromHere; ///< For the tests of changes.
using Times = std::map<int, TimeSignature>;                    ///< Changes by measure.
using Keys = std::map<int, KeySignature>;                      ///< Changes by measure.
using Clefs = std::map<int, Clef>;                             ///< Changes by time.

TEST(ChangesTest, Bars)
{
    Score score;
    score.time = {4, 4};
    score.timeChanges = {{1, {3, 4}}, {3, {6, 8}}, {4, {2, 4}}};
    for (const int upbeat : {0, 48})
    {
        SCOPED_TRACE(testing::Message() << "upbeat " << upbeat);
        score.upbeat = upbeat;
        const int first = upbeat > 0 ? upbeat : 192;
        std::vector<int> starts;
        starts.reserve(7);
        for (int m = 0; m < 7; ++m)
            starts.push_back(score.measureStart(m) - first);
        EXPECT_EQ(starts, (std::vector<int>{-first, 0, 144, 288, 432, 528, 624}));
        for (int m = 0; m < 7; ++m)
        {
            EXPECT_EQ(score.measureLength(m), score.measureStart(m + 1) - score.measureStart(m));
            EXPECT_EQ(score.measureAt(score.measureStart(m)), m);
            EXPECT_EQ(score.measureAt(score.measureStart(m + 1) - 1), m);
        }
        // Notes fill each bar, and a long one is divided at every barline.
        score.voices[0].events.assign(40, {{Pitch{}}, {1, true}});
        const auto measures = buildMeasures(score);
        for (std::size_t m = 0; m + 1 < measures.size(); ++m)
            EXPECT_EQ(measures[m].ticks[0], score.measureLength(static_cast<int>(m)));
    }
}

TEST(ChangesTest, BeamsFollowTheTimeOfTheirBar)
{
    Score score;
    score.time = {3, 4};
    score.timeChanges = {{1, {6, 8}}};
    score.voices[0].events.assign(12, {{Pitch{}}, {8, false}});
    const auto measures = buildMeasures(score);
    EXPECT_EQ(beamGroups(score, measures[0]).size(), 3u);
    EXPECT_EQ(beamGroups(score, measures[1]).size(), 2u);
}

TEST(ChangesTest, TimeSignature)
{
    Editor editor = quarters(8);
    EXPECT_EQ(editor.changeMeasure(), 2); // where the next note goes
    editor.setTimeSignature({3, 4}, kFromHere);
    EXPECT_EQ(editor.score().time, (TimeSignature{4, 4}));
    EXPECT_EQ(editor.score().timeChanges, (Times{{2, {3, 4}}}));
    EXPECT_EQ(editor.events().size(), 8u);

    // Without "from here", only the part where the cursor is changes, up to the next change.
    editor.setTimeSignature({6, 8});
    EXPECT_EQ(editor.score().timeChanges, (Times{{2, {6, 8}}}));
    editor.selectEvent(0, 5);
    editor.setTimeSignature({2, 4});
    EXPECT_EQ(editor.score().time, (TimeSignature{2, 4}));
    EXPECT_EQ(editor.score().timeChanges, (Times{{2, {6, 8}}})); // still the bar with this number

    // The same as before is no change any more.
    editor.startAtMeasure(0, 5);
    editor.setTimeSignature({2, 4});
    EXPECT_TRUE(editor.score().timeChanges.empty());
    editor.undo();
    EXPECT_EQ(editor.score().timeChanges, (Times{{2, {6, 8}}}));
    editor.startAtMeasure(0, 5);
    const int revision = editor.revision();
    editor.setTimeSignature({6, 8}, kFromHere);
    EXPECT_EQ(editor.revision(), revision);

    // The cursor goes on waiting in the bar that changes.
    editor.setTimeSignature({3, 4}, kFromHere);
    EXPECT_EQ(editor.startMeasure(), 5);
    editor.pressKey(60);
    EXPECT_EQ(editor.timeOf(0, editor.events().size() - 1), editor.score().measureStart(5));
}

TEST(ChangesTest, RestsRespectEachBar)
{
    Editor editor;
    editor.startAtMeasure(0, 1);
    editor.setTimeSignature({6, 8}, kFromHere);
    editor.startAtMeasure(0, 2);
    editor.setTimeSignature({2, 4}, kFromHere);
    editor.startAtMeasure(0, 3);
    editor.pressKey(60);
    std::vector<int> ticks;
    for (const Event& e : editor.events())
        ticks.push_back(e.value.ticks());
    EXPECT_EQ(ticks, (std::vector<int>{192, 144, 96, 48})); // one rest for each bar
}

TEST(ChangesTest, UpbeatMovesThem)
{
    Editor editor = quarters(12);
    editor.selectEvent(0, 4);
    editor.setTimeSignature({3, 4}, kFromHere);
    editor.setKey({2}, kFromHere);
    editor.setUpbeat(48);
    EXPECT_EQ(editor.score().timeChanges, (Times{{2, {3, 4}}})); // still the second whole bar
    EXPECT_EQ(editor.score().keyChanges, (Keys{{2, {2}}}));
    editor.setUpbeat(0);
    EXPECT_EQ(editor.score().timeChanges, (Times{{1, {3, 4}}}));

    // What starts right after the upbeat starts the score without one.
    Score score;
    score.upbeat = 48;
    score.timeChanges = {{1, {3, 4}}};
    score.keyChanges = {{1, {-1}}, {4, {2}}};
    editor.load(score);
    editor.setUpbeat(0);
    EXPECT_EQ(editor.score().time, (TimeSignature{3, 4}));
    EXPECT_TRUE(editor.score().timeChanges.empty());
    EXPECT_EQ(editor.score().key, KeySignature{-1});
    EXPECT_EQ(editor.score().keyChanges, (Keys{{3, {2}}}));

    // An upbeat that is too long for the new time becomes whole bars.
    score.upbeat = 144;
    score.timeChanges = {{1, {3, 4}}};
    editor.load(score);
    editor.setTimeSignature({2, 4});
    EXPECT_EQ(editor.score().upbeat, 48);
    EXPECT_EQ(editor.score().timeChanges, (Times{{2, {3, 4}}}));
    EXPECT_EQ(editor.score().measureStart(2), 144);
}

TEST(ChangesTest, KeySignature)
{
    Editor editor = quarters(16, 61); // C sharp
    editor.selectEvent(0, 8);
    editor.setKey({2}, kFromHere);
    editor.selectEvent(0, 5);
    editor.setKey({-4}, kFromHere); // A flat major, for the second bar only
    EXPECT_EQ(editor.score().keyChanges, (Keys{{1, {-4}}, {2, {2}}}));
    const auto accidentals = [&](std::size_t bar) {
        std::string result;
        const std::vector<Measure> measures = buildMeasures(editor.score());
        for (const Part& part : measures[bar].parts)
            result += part.accidentals[0] ? "b.#"[*part.accidentals[0] + 1] : '-';
        return result;
    };
    EXPECT_EQ(editor.events()[3].pitches[0].name(), "C\xe2\x99\xaf" "4");
    EXPECT_EQ(editor.events()[4].pitches[0].name(), "D\xe2\x99\xad" "4");
    EXPECT_EQ(editor.events()[8].pitches[0].name(), "C\xe2\x99\xaf" "4");
    EXPECT_EQ(accidentals(0), "#---");
    EXPECT_EQ(accidentals(1), "----");
    EXPECT_EQ(accidentals(2), "----");

    // New notes follow the key of their bar.
    editor.selectEvent(0, 4);
    editor.pressLetter(1); // replaces it
    EXPECT_EQ(editor.events()[4].pitches[0].alter, -1);
    editor.selectEvent(0, 8);
    editor.pressLetter(5);
    EXPECT_EQ(editor.events()[8].pitches[0].alter, 0);
    editor.pressLetter(2);
    editor.pressOctave(5);
    EXPECT_EQ(editor.events()[8].pitches[0].name(), "E5");
    EXPECT_EQ(editor.inputKey(), KeySignature{2});

    // At the end of a bar, the next note belongs to the next one, but that of a chord does not.
    editor.setCursor(4);
    EXPECT_EQ(editor.inputKey(), KeySignature{-4});
    editor.setInput({{4, false}, true, false});
    EXPECT_EQ(editor.inputKey(), KeySignature{});
}

TEST(ChangesTest, TiesAcrossKeys)
{
    // The third to sixth of eight notes are tied, and the second bar gets another key.
    Editor editor = quarters(12, 61);
    editor.selectEvent(0, 2);
    editor.extendSelection(0, 5);
    editor.toggleTie();
    editor.selectEvent(0, 4);
    editor.setKey({-4}, kFromHere);
    const auto written = [&] {
        std::string result;
        for (const Event& e : editor.events())
            result += std::string(1, "b.#"[e.pitches[0].alter + 1]) + (e.ties.empty() ? "" : "~");
        return result;
    };
    EXPECT_EQ(written(), "###~#~#~#bbbbbb");
    editor.undo();

    // The same where the key ends
    editor.selectEvent(0, 8);
    editor.setKey({2}, kFromHere);
    editor.selectEvent(0, 7);
    editor.extendSelection(0, 9);
    editor.toggleTie();
    editor.selectEvent(0, 6);
    editor.setKey({-4}, kFromHere);
    EXPECT_EQ(written(), "###~#~#~#bb~b~b##");
}

TEST(ChangesTest, TransposeScore)
{
    Editor editor;
    for (const int midi : {60, 64, 67, 72, 62, 66, 69, 74}) // C major, then D major
        editor.pressKey(midi);
    editor.selectEvent(0, 4);
    editor.setKey({2}, kFromHere);
    EXPECT_TRUE(editor.transposeTo({6}, true)); // F sharp major
    EXPECT_EQ(editor.score().key, KeySignature{6});
    EXPECT_EQ(editor.score().keyChanges, (Keys{{1, {-4}}})); // A flat instead of G sharp major
    int i = 0;
    for (const int midi : {66, 70, 73, 78, 68, 72, 75, 80})
        EXPECT_EQ(editor.events()[static_cast<std::size_t>(i++)].pitches[0].midi(), midi);
    for (const Measure& measure : buildMeasures(editor.score()))
        for (const Part& part : measure.parts)
            EXPECT_FALSE(part.accidentals[0]); // all belong to their keys, as before
}

TEST(ChangesTest, TransposeScoreAcrossAllKeys)
{
    Editor editor;
    for (const int midi : {59, 63, 66, 71, 61, 65, 68, 73}) // C flat major, then C sharp major
        editor.pressKey(midi);
    editor.setKey({-7});
    editor.selectEvent(0, 4);
    editor.setKey({7}, kFromHere);
    EXPECT_TRUE(editor.transposeTo({7}, true));
    // 21 sharps are 3 flats.
    EXPECT_EQ(editor.score().keyChanges, (Keys{{1, {-3}}}));
    for (const Measure& measure : buildMeasures(editor.score()))
        for (const Part& part : measure.parts)
            EXPECT_FALSE(part.accidentals[0]);
}

TEST(ChangesTest, Clefs)
{
    Editor editor = quarters(8);
    editor.selectEvent(0, 2);
    editor.setClef(Clef::Bass, kFromHere);
    EXPECT_EQ(editor.score().voices[0].clef, Clef::Treble);
    EXPECT_EQ(editor.score().voices[0].clefChanges, (Clefs{{96, Clef::Bass}}));
    editor.selectEvent(0, 5);
    editor.setClef(Clef::Treble, kFromHere);
    const Voice& voice = editor.score().voices[0];
    EXPECT_EQ(voice.clefChanges, (Clefs{{96, Clef::Bass}, {240, Clef::Treble}}));
    EXPECT_EQ(voice.clefAt(95), Clef::Treble);
    EXPECT_EQ(voice.clefAt(96), Clef::Bass);
    EXPECT_EQ(voice.clefAt(1000), Clef::Treble);

    // Another voice on the staff has the same ones, whichever is changed.
    editor.selectEvent(0, 3);
    editor.addSecondVoice();
    EXPECT_EQ(editor.score().voices[1].clefChanges, editor.score().voices[0].clefChanges);
    editor.startAtMeasure(1, 2);
    editor.setClef(Clef::Bass, kFromHere);
    EXPECT_EQ(editor.score().voices[0].clefChanges.size(), 3u);
    EXPECT_EQ(editor.score().voices[1].clefChanges, editor.score().voices[0].clefChanges);

    // Back to the clef before: this and the next change are not needed any more.
    editor.selectEvent(0, 3);
    editor.setClef(Clef::Treble);
    EXPECT_EQ(editor.score().voices[0].clefChanges, (Clefs{{384, Clef::Bass}}));

    // Without a note before, a letter is close to the middle of the staff in its clef.
    Editor other;
    other.startAtMeasure(0, 1);
    other.setClef(Clef::Bass, kFromHere);
    other.pressLetter(1);
    EXPECT_EQ(other.currentEvent()->pitches[0].name(), "D3");
}

TEST(InstrumentTest, Table)
{
    std::set<std::string> names, sounds;
    int index = 0;
    for (const InstrumentInfo& info : allInstruments())
    {
        SCOPED_TRACE(info.name);
        EXPECT_EQ(static_cast<int>(info.kind), index++); // infoOf() relies on the order
        EXPECT_EQ(infoOf(info.kind).name, info.name);
        EXPECT_TRUE(names.insert(info.name).second);
        if (const std::string sound = info.sound; !sound.empty())
        {
            EXPECT_TRUE(sounds.insert(sound).second);
        }
    }
    EXPECT_EQ(index, static_cast<int>(InstrumentKind::OtherBFlatBelow) + 1);
}

TEST(InstrumentTest, Keys)
{
    const auto written = [](InstrumentKind kind, int concert) {
        return infoOf(kind).writtenKey({concert}).fifths;
    };
    EXPECT_EQ(written(InstrumentKind::AsWritten, -3), -3);
    EXPECT_EQ(written(InstrumentKind::TrumpetBFlat, -2), 0);
    EXPECT_EQ(written(InstrumentKind::TenorSaxophone, -2), 0);
    EXPECT_EQ(written(InstrumentKind::ClarinetA, 3), 0);
    EXPECT_EQ(written(InstrumentKind::HornF, 0), 1);
    EXPECT_EQ(written(InstrumentKind::AltoSaxophone, 0), 3);
    EXPECT_EQ(written(InstrumentKind::BaritoneSaxophone, -3), 0);
    EXPECT_EQ(written(InstrumentKind::Piccolo, 4), 4);
    EXPECT_EQ(written(InstrumentKind::OtherD, 2), 0);
    EXPECT_EQ(written(InstrumentKind::TrumpetBFlat, 6), -4); // instead of 8 sharps

    for (const InstrumentInfo& info : allInstruments())
        for (int fifths = -KeySignature::kMax; fifths <= KeySignature::kMax; ++fifths)
        {
            SCOPED_TRACE(std::string(info.name) + ", " + std::to_string(fifths));
            const KeySignature concert{fifths}, read = info.writtenKey(concert);
            EXPECT_LE(std::abs(read.fifths), KeySignature::kMax);
            // The keynotes are as far apart as the written and the sounding notes.
            EXPECT_EQ(read.semitonesUpTo(concert), ((info.semitones % 12) + 12) % 12);
            // There and back leads to the same notes, maybe written the other way round.
            EXPECT_EQ(info.concertKey(read).semitonesUpTo(concert), 0);
        }
}

TEST(InstrumentTest, EachStaffHasItsKey)
{
    Score score;
    score.key = {-2};              // B flat major
    score.keyChanges = {{1, {3}}}; // A major
    score.voices.resize(3);
    score.voices[1].entry.instrument = InstrumentKind::TrumpetBFlat;
    score.voices[2].entry.sharesStaff = true;
    tidyStaves(score.voices);
    EXPECT_EQ(score.voices[2].entry.instrument, InstrumentKind::TrumpetBFlat);

    const Event eFlat{{{30, -1}}, {1}}, fSharp{{{31, 1}}, {1}};
    for (Voice& voice : score.voices)
        voice.events = {eFlat, fSharp};
    const auto accidentals = [&score](int voice) {
        std::vector<std::optional<int>> result;
        for (const Measure& measure : buildMeasures(score))
            for (const Part& part : measure.parts)
                if (part.voice == voice)
                    result.push_back(part.accidentals[0]);
        return result;
    };
    using Accidentals = std::vector<std::optional<int>>;
    EXPECT_EQ(accidentals(0), (Accidentals{std::nullopt, std::nullopt})); // in both keys
    EXPECT_EQ(score.voiceKeyAt(1, 0), KeySignature{0});
    EXPECT_EQ(score.voiceKeyAt(1, 1), KeySignature{5});
    EXPECT_EQ(accidentals(1), (Accidentals{-1, std::nullopt})); // C major, then B major

    // A sheet for the lower voice alone keeps its instrument.
    score.voices[0].entry.isShown = score.voices[1].entry.isShown = false;
    EXPECT_EQ(sheetOf(score).voiceKeyAt(0, 1), KeySignature{5});

    score.isConcertPitch = true;
    EXPECT_EQ(score.voiceKeyAt(1, 1), KeySignature{3});
    EXPECT_EQ(accidentals(1), (Accidentals{std::nullopt, std::nullopt}));
    EXPECT_EQ(sheetOf(score).voiceKeyAt(0, 1), KeySignature{3});
}

/// @brief Creates an editor for a piano and a trumpet, in B flat major.
/// @return The editor with the trumpet, voice 1, active and without notes.
static Editor withTrumpet()
{
    Editor editor;
    editor.setKey({-2});
    editor.addVoice();
    std::vector<VoiceEntry> entries = editor.voiceEntries();
    entries[1].instrument = InstrumentKind::TrumpetBFlat;
    editor.setVoiceEntries(entries);
    editor.setClef(Clef::Treble);
    Editor::Input input = editor.input();
    input.preferFlats = false;
    editor.setInput(input);
    return editor;
}

/// @brief Collects the notes of a voice without chords.
/// @param editor The editor.
/// @param voice  Index of the voice.
/// @return The names as written, separated by spaces, with "-" for rests.
static std::string namesOf(const Editor& editor, std::size_t voice)
{
    std::string names;
    for (const Event& event : editor.score().voices[voice].events)
        names += (names.empty() ? "" : " ")
                 + (event.isRest() ? std::string("-") : event.pitches[0].name());
    return names;
}

/// @brief Collects what is heard of a voice without chords.
/// @param editor The editor.
/// @param voice  Index of the voice.
/// @return MIDI numbers.
static std::vector<int> soundsOf(const Editor& editor, std::size_t voice)
{
    std::vector<int> sounds;
    for (const Event& event : editor.score().voices[voice].events)
        for (const Pitch& pitch : event.pitches)
            sounds.push_back(editor.score().soundOf(voice, pitch));
    return sounds;
}

TEST(InstrumentTest, EntersWhatIsShown)
{
    Editor editor = withTrumpet();
    EXPECT_EQ(editor.inputKey(), KeySignature{0});
    editor.pressKey(72);
    editor.pressLetter(4); // G
    editor.pressLetter(0);
    EXPECT_TRUE(editor.pressOctave(4));
    EXPECT_EQ(namesOf(editor, 1), "C5 G4 C4");
    EXPECT_EQ(soundsOf(editor, 1), (std::vector<int>{70, 65, 58}));

    editor = withTrumpet();
    editor.setConcertPitch(true);
    EXPECT_EQ(editor.inputKey(), KeySignature{-2});
    editor.pressKey(70);
    editor.pressLetter(3); // F
    editor.pressLetter(6); // B flat
    EXPECT_TRUE(editor.pressOctave(3));
    EXPECT_EQ(soundsOf(editor, 1), (std::vector<int>{70, 65, 58}));
    editor.setConcertPitch(false);
    EXPECT_EQ(namesOf(editor, 1), "C5 G4 C4");
    EXPECT_EQ(soundsOf(editor, 1), (std::vector<int>{70, 65, 58}));

    // The other voice sounds as it is written.
    editor.setPosition(0, 0);
    editor.pressKey(70);
    EXPECT_EQ(soundsOf(editor, 0), std::vector<int>{70});
}

TEST(InstrumentTest, RespectsTheRangeOfThePiano)
{
    Editor editor = withTrumpet();
    editor.pressKey(22); // would sound below the lowest key
    EXPECT_TRUE(editor.events().empty());
    editor.pressKey(23);
    EXPECT_EQ(soundsOf(editor, 1), std::vector<int>{21});
    editor.transpose(-1);
    EXPECT_EQ(soundsOf(editor, 1), std::vector<int>{21});
    EXPECT_FALSE(editor.pressOctave(0));
    EXPECT_FALSE(editor.transposeTo({-5}, false));
}

TEST(InstrumentTest, KeysOfTheSelectedVoice)
{
    Editor editor = withTrumpet();
    EXPECT_EQ(editor.shownKeyAt(0), KeySignature{0});
    editor.setKey({1}); // G major for the trumpet
    EXPECT_EQ(editor.score().key, KeySignature{-1});
    EXPECT_EQ(editor.shownKeyAt(0), KeySignature{1});
    editor.setPosition(0, 0);
    EXPECT_EQ(editor.shownKeyAt(0), KeySignature{-1});

    editor.setConcertPitch(true);
    editor.setPosition(1, 0);
    EXPECT_EQ(editor.shownKeyAt(0), KeySignature{-1});
    editor.setKey({-2});
    EXPECT_EQ(editor.score().key, KeySignature{-2});

    // Choosing what is there already does not write F sharp major as G flat major.
    editor.setKey({6});
    editor.setConcertPitch(false);
    EXPECT_EQ(editor.shownKeyAt(0), KeySignature{-4});
    editor.setKey({-4});
    EXPECT_TRUE(editor.transposeTo({-4}, true));
    EXPECT_EQ(editor.score().key, KeySignature{6});
}

TEST(InstrumentTest, TransposesTheScore)
{
    Editor editor = withTrumpet();
    for (const int midi : {72, 76, 79})
        editor.pressKey(midi);
    editor.setPosition(0, 0);
    for (const int midi : {70, 74, 77})
        editor.pressKey(midi);
    editor.setPosition(1, 0);
    EXPECT_TRUE(editor.transposeTo({2}, true)); // from C to D major as the trumpet reads
    EXPECT_EQ(editor.score().key, KeySignature{0});
    EXPECT_EQ(namesOf(editor, 1), "D5 F\xe2\x99\xaf" "5 A5");
    EXPECT_EQ(namesOf(editor, 0), "C5 E5 G5");
    EXPECT_EQ(soundsOf(editor, 0), soundsOf(editor, 1));
}

/// @brief Chooses the instrument of a voice, as the dialog does.
/// @param editor     The editor.
/// @param voice      Index of the voice.
/// @param instrument The instrument.
static void chooseInstrument(Editor& editor, std::size_t voice, InstrumentKind instrument)
{
    std::vector<Editor::VoicePlan> plan;
    for (const VoiceEntry& entry : editor.voiceEntries())
        plan.push_back({static_cast<int>(plan.size()), entry});
    plan[voice].entry.instrument = instrument;
    editor.setVoices(plan);
}

TEST(InstrumentTest, ChoosingItKeepsTheWrittenNotes)
{
    Editor editor = withTrumpet();
    for (const int midi : {72, 74, 76, 77, 79, 78})
        editor.pressKey(midi);
    const std::vector<Event> events = editor.events();
    const std::vector<int> sounds = soundsOf(editor, 1);
    for (const InstrumentInfo& info : allInstruments())
    {
        SCOPED_TRACE(info.name);
        chooseInstrument(editor, 1, info.kind);
        EXPECT_EQ(editor.score().voices[1].entry.instrument, info.kind);
        EXPECT_EQ(editor.events(), events);
        EXPECT_EQ(soundsOf(editor, 1)[0], 72 + info.semitones);
        EXPECT_EQ(editor.score().key, KeySignature{-2}); // the piano stays in its key
        EXPECT_EQ(editor.shownKeyAt(0), info.writtenKey({-2}));
    }

    // A voice that joins the staff of another instrument keeps its written notes, too.
    std::vector<VoiceEntry> entries = editor.voiceEntries();
    entries[0].instrument = InstrumentKind::AltoSaxophone;
    entries[1].sharesStaff = true;
    editor.setVoices({{0, entries[0]}, {1, entries[1]}});
    EXPECT_EQ(editor.score().voices[1].entry.instrument, InstrumentKind::AltoSaxophone);
    EXPECT_EQ(editor.events(), events);

    // A second voice belongs to the same player.
    editor = withTrumpet();
    editor.addSecondVoice();
    EXPECT_EQ(editor.score().voices[2].entry.instrument, InstrumentKind::TrumpetBFlat);
}

TEST(InstrumentTest, TheOnlyVoiceKeepsItsKey)
{
    Editor editor;
    for (const int midi : {72, 74, 76, 77, 79})
        editor.pressKey(midi);
    editor.setKey({1}, kFromHere);
    const std::vector<Event> events = editor.events();
    const Score before = editor.score();
    chooseInstrument(editor, 0, InstrumentKind::TrumpetBFlat);
    EXPECT_EQ(editor.events(), events);
    EXPECT_EQ(soundsOf(editor, 0), (std::vector<int>{70, 72, 74, 75, 77}));
    EXPECT_EQ(editor.score().key, KeySignature{-2});
    EXPECT_EQ(editor.score().keyChanges, (Keys{{1, {-1}}}));
    EXPECT_EQ(editor.shownKeyAt(0), KeySignature{0});
    EXPECT_EQ(editor.shownKeyAt(1), KeySignature{1});

    chooseInstrument(editor, 0, InstrumentKind::AltoSaxophone); // from one to another
    EXPECT_EQ(editor.shownKeyAt(0), KeySignature{0});
    EXPECT_EQ(editor.score().key, KeySignature{-3});
    chooseInstrument(editor, 0, InstrumentKind::AsWritten);
    EXPECT_EQ(editor.score().key, before.key);
    EXPECT_EQ(editor.score().keyChanges, before.keyChanges);

    editor.undo();
    editor.undo();
    EXPECT_EQ(editor.score().key, KeySignature{-2});
    editor.undo();
    EXPECT_EQ(editor.score().key, before.key);
    EXPECT_EQ(editor.events(), events);
}

TEST(InstrumentTest, FromPianoToTrumpet)
{
    Editor editor;
    for (const int midi : {60, 62, 64, 65})
        editor.pressKey(midi);
    editor.setConcertPitch(true);
    chooseInstrument(editor, 0, InstrumentKind::TrumpetBFlat);
    EXPECT_EQ(namesOf(editor, 0), "C4 D4 E4 F4");
    EXPECT_EQ(editor.score().key, KeySignature{0});
    editor.setConcertPitch(false);
    EXPECT_EQ(namesOf(editor, 0), "D4 E4 F\xe2\x99\xaf" "4 G4");
    EXPECT_EQ(editor.shownKeyAt(0), KeySignature{2});
    EXPECT_EQ(soundsOf(editor, 0), (std::vector<int>{60, 62, 64, 65}));
}

TEST(InstrumentTest, VeryLowNotes)
{
    // Below the piano, and below the octaves with positive numbers
    for (int midi = -30; midi < 21; ++midi)
        for (const bool flats : {false, true})
        {
            EXPECT_EQ(Pitch::fromMidi(midi, flats).midi(), midi);
            EXPECT_EQ(KeySignature{flats ? -4 : 5}.spell(midi, flats).midi(), midi);
        }
    EXPECT_EQ(Pitch::fromMidi(11, false).name(), "B-1");

    Editor editor;
    editor.pressKey(21);
    chooseInstrument(editor, 0, InstrumentKind::BaritoneSaxophone);
    EXPECT_EQ(soundsOf(editor, 0), std::vector<int>{0});
    editor.setConcertPitch(true);
    EXPECT_EQ(soundsOf(editor, 0), std::vector<int>{0});
    editor.setConcertPitch(false);
    EXPECT_EQ(namesOf(editor, 0), "A0");

    // A piccolo sounds high enough, but nobody could write this note.
    editor = Editor();
    chooseInstrument(editor, 0, InstrumentKind::Piccolo);
    editor.setConcertPitch(true);
    editor.pressKey(21);
    EXPECT_TRUE(editor.events().empty());
    editor.pressKey(24);
    EXPECT_EQ(soundsOf(editor, 0), std::vector<int>{24});
}

TEST(InstrumentTest, ConcertPitch)
{
    Editor editor = withTrumpet();
    for (const int midi : {72, 76, 79, 78})
        editor.pressKey(midi);
    const std::string names = namesOf(editor, 1);
    const std::vector<int> sounds = soundsOf(editor, 1);
    editor.setConcertPitch(true);
    EXPECT_EQ(namesOf(editor, 1), "B\xe2\x99\xad" "4 D5 F5 E5");
    EXPECT_EQ(soundsOf(editor, 1), sounds);
    EXPECT_EQ(editor.shownKeyAt(0), KeySignature{-2});
    editor.pressKey(70); // what sounds
    EXPECT_EQ(soundsOf(editor, 1).back(), 70);
    editor.undo();

    // The instrument only matters later.
    std::vector<VoiceEntry> entries = editor.voiceEntries();
    entries[1].instrument = InstrumentKind::HornF;
    editor.setVoiceEntries(entries);
    EXPECT_EQ(soundsOf(editor, 1), sounds);
    editor.undo();

    editor.setConcertPitch(false);
    EXPECT_EQ(namesOf(editor, 1), names);
    editor.undo();
    EXPECT_TRUE(editor.score().isConcertPitch);
    editor.undo();
    EXPECT_FALSE(editor.score().isConcertPitch);
    EXPECT_EQ(namesOf(editor, 1), names);
}

TEST(InstrumentTest, PastingKeepsTheSound)
{
    Editor editor = withTrumpet();
    for (const int midi : {72, 76, 79})
        editor.pressKey(midi);
    const std::vector<int> sounds = soundsOf(editor, 1);
    editor.selectTimes(1, 1, 0, 1000);
    editor.copy();
    editor.setPosition(0, 0);
    editor.paste();
    EXPECT_EQ(soundsOf(editor, 0), sounds);
    EXPECT_EQ(namesOf(editor, 0), "B\xe2\x99\xad" "4 D5 F5");

    // What was copied before switching still sounds the same.
    editor.setConcertPitch(true);
    editor.setPosition(1, 3);
    editor.paste();
    EXPECT_EQ(soundsOf(editor, 1), (std::vector<int>{70, 74, 77, 70, 74, 77}));
}

TEST(InstrumentTest, TiesSurviveRewriting)
{
    Editor editor = withTrumpet();
    Score score = editor.score();
    score.voices[1].events = {{{{35, 0}}, {1}}, {{{35, 0}}, {1}}};
    score.voices[1].events[0].ties = {{35, 0}};
    score.keyChanges = {{1, {4}}};
    setConcertPitch(score, true);
    const std::vector<Event>& events = score.voices[1].events;
    EXPECT_EQ(events[0].ties, events[0].pitches);
    EXPECT_EQ(events[1].pitches, events[0].pitches); // although E major would write A sharp
}

TEST(FingeringTest, UsualOnes)
{
    const auto of = [](int written) { return fingeringOf(InstrumentKind::TrumpetBFlat, written); };
    EXPECT_EQ(of(53), "");
    EXPECT_EQ(of(54), "1 2 3"); // F sharp 3
    EXPECT_EQ(of(55), "1 3");
    std::string scale;
    for (const int midi : {60, 62, 64, 65, 67, 69, 71, 72, 74, 76, 77, 79, 81, 83, 84})
        scale += of(midi) + ",";
    EXPECT_EQ(scale, "0,1 3,1 2,1,0,1 2,2,0,1,0,1,0,1 2,2,0,");
    std::string sharps;
    for (const int midi : {61, 63, 66, 68, 70, 73, 75, 78, 80, 82})
        sharps += of(midi) + ",";
    EXPECT_EQ(sharps, "1 2 3,2 3,2,2 3,1,1 2,2,2,2 3,1,");
    EXPECT_EQ(of(85), "");
    for (const InstrumentInfo& info : allInstruments())
        EXPECT_EQ(fingeringOf(info.kind, 60), hasFingerings(info.kind) ? "0" : "") << info.name;
}

TEST(FingeringTest, WhichNotesHaveOne)
{
    Score score;
    Voice& voice = score.voices[0];
    const Pitch d{29, 0};
    voice.events = {{{d}, {4}}, {{d}, {4}}, {{}, {4}}, {{d, {31, 0}}, {4}}};
    voice.events[0].ties = {d};
    voice.entry.instrument = InstrumentKind::TrumpetBFlat;
    const auto all = [&] {
        std::string result;
        for (std::size_t i = 0; i < voice.events.size(); ++i)
            result += fingeringAt(score, 0, i) + ",";
        return result;
    };
    EXPECT_EQ(all(), ",,,,"); // off at first
    voice.entry.showsFingerings = true;
    EXPECT_EQ(all(), "1 3,,,,"); // no tied note, rest or chord
    setConcertPitch(score, true);
    EXPECT_EQ(all(), "1 3,,,,"); // still what the player reads
    voice.entry.instrument = InstrumentKind::HornF;
    EXPECT_EQ(all(), ",,,,");
}

TEST(LyricsTest, TypedText)
{
    using Syllables = std::vector<Syllable>;
    const Syllable none;
    const Syllable held{"", false, true};
    EXPECT_EQ(parseLyrics("A-ma-zing grace,\n  how"),
              (Syllables{{"A", true}, {"ma", true}, {"zing"}, {"grace,"}, {"how"}}));
    EXPECT_EQ(parseLyrics("Ah__ the~end * a-_men"),
              (Syllables{{"Ah"}, held, held, {"the end"}, none, {"a", true}, held, {"men"}}));
    EXPECT_EQ(parseLyrics("A - men"), (Syllables{{"A", true}, {"men"}})); // pasted like this
    EXPECT_EQ(parseLyrics("*3 st*r *x"), (Syllables{none, none, none, {"st*r"}, {"*x"}}));
    EXPECT_EQ(parseLyrics("- _ ~"), Syllables{held});
    EXPECT_TRUE(parseLyrics(" \n ").empty());
    EXPECT_LE(parseLyrics("*99999 *999999999999").size(), 10001u);

    for (const char* text :
         {"A-ma-zing grace, how", "Ah__ the~end * a-_men", "*5 Schö-ne Grü-ße", "*", "a * * b",
          "* a *3 b", "_ a", "a-_-b", "l'a-mour", "a-", "a- * b", "_ * _"})
    {
        SCOPED_TRACE(text);
        const Syllables syllables = parseLyrics(text);
        const LyricsText typed = formatLyrics(syllables);
        Syllables expected = syllables; // without the end that says nothing
        while (!expected.empty() && expected.back().isEmpty())
            expected.pop_back();
        EXPECT_EQ(parseLyrics(typed.text), expected) << typed.text;
        ASSERT_EQ(typed.starts.size(), expected.size());
        for (std::size_t i = 0; i < expected.size(); ++i)
            if (!expected[i].text.empty() && expected[i].text.find(' ') == std::string::npos)
            {
                EXPECT_EQ(typed.text.compare(typed.starts[i], expected[i].text.size(),
                                             expected[i].text), 0);
            }
    }
    EXPECT_EQ(formatLyrics(parseLyrics("*  * * *  a-ma-zing   Ah _ _ the")).text,
              "*4 a-ma-zing Ah__ the");
    // A hyphen or line from a file must not divide the syllable.
    EXPECT_EQ(parseLyrics(formatLyrics({{"a-b_c"}}).text).size(), 1u);
}

TEST(LyricsTest, BelongToTheirNotes)
{
    Editor editor;
    for (const int midi : {60, 62, 64, 65, 67})
        editor.pressKey(midi);
    editor.setLyrics({"one two three four five", "eins"});
    const std::vector<std::string> all = editor.lyrics();
    ASSERT_EQ(all.size(), static_cast<std::size_t>(kMaxVerses));
    EXPECT_EQ(all[0], "one two three four five");
    EXPECT_EQ(all[1], "eins");
    EXPECT_EQ(all[2], "");

    editor.selectEvent(0, 2);
    EXPECT_EQ(editor.lyricsPosition(0), 8u); // "three"
    EXPECT_EQ(editor.lyricsPosition(1), 4u); // the end
    editor.transpose(2);
    EXPECT_EQ(editor.lyrics(), all);
    editor.deleteCurrent();
    EXPECT_EQ(editor.lyrics()[0].find("three"), std::string::npos);
    EXPECT_NE(editor.lyrics()[0].find("four five"), std::string::npos);
    editor.undo();
    EXPECT_EQ(editor.lyrics(), all);

    editor.selectEvent(0, 0);
    editor.copy();
    editor.setCursor(5);
    editor.paste();
    EXPECT_EQ(editor.lyrics()[0], "one two three four five one");

    // More syllables than notes, and an empty verse
    editor.setLyrics({"a b c d e f g h", ""});
    EXPECT_EQ(editor.lyrics()[0], "a b c d e f");
    EXPECT_EQ(editor.lyrics()[1], "");
    editor.undo();
    EXPECT_EQ(editor.lyrics()[1], "eins *4 eins");
}

TEST(LyricsTest, OnlyForSungNotes)
{
    const Pitch c{28, 0};
    const Pitch e{30, 0};
    std::vector<Event> events{
        {{c}, {4}}, {{c}, {4}}, {{}, {4}}, {{c, e}, {4}}, {{c, e}, {4}}, {{c}, {4}}};
    events[0].ties = {c};
    events[3].ties = {c}; // the other note of the chord starts again
    EXPECT_EQ(sungNotes(events), (std::vector<std::size_t>{0, 3, 4, 5}));
    setLyrics(events, 0, parseLyrics("a b c d"));
    EXPECT_TRUE(events[1].lyrics.empty());
    EXPECT_TRUE(events[2].lyrics.empty());
    EXPECT_EQ(formatLyrics(lyricsOf(events, 0)).text, "a b c d");
    events[3].ties = {c, e}; // now both are held
    events[5].pitches.clear();
    tidyJoins(events);
    EXPECT_EQ(formatLyrics(lyricsOf(events, 0)).text, "a b");
}
