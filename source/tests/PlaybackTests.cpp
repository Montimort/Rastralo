/// @file
/// @brief Tests for what is played, and when.

#include "core/Playback.h"

#include <gtest/gtest.h>

/// @brief Creates a note.
/// @param midi        MIDI number of the key.
/// @param denominator Note value, for example 4 for a quarter note.
/// @return The note.
static Event note(int midi, int denominator = 4)
{
    return {{Pitch::fromMidi(midi, false)}, {denominator, false}};
}

/// @brief Plans a playback and returns only its notes.
/// @param score   The score.
/// @param start   Where to start, in ticks.
/// @param options What to consider.
/// @return The notes, sorted by start.
static std::vector<PlannedNote> notesOf(const Score& score, int start,
                                        const PlaybackOptions& options)
{
    return planPlayback(score, start, options).notes;
}

/// @brief Lists the keys of planned notes.
/// @param notes The notes.
/// @return Their MIDI numbers in the same order.
static std::vector<int> pitches(const std::vector<PlannedNote>& notes)
{
    std::vector<int> result;
    result.reserve(notes.size());
    for (const PlannedNote& n : notes)
        result.push_back(n.midi);
    return result;
}

/// @brief Creates a score with one whole note per bar, going up from 60.
/// @param count Number of bars.
/// @return The score.
static Score bars(int count)
{
    Score score;
    for (int i = 0; i < count; ++i)
        score.voices[0].events.push_back(note(60 + i, 1));
    return score;
}

TEST(PlaybackTest, TiesSoundAsOne)
{
    Score score;
    score.voices[0].events = {note(60), note(60), note(60), note(60)};
    std::vector<Event>& events = score.voices[0].events;
    events[1].pitches.push_back(Pitch::fromMidi(64, false));
    events[0].ties = events[1].ties = {Pitch::fromMidi(60, false)};
    const auto all = notesOf(score, 0, {});
    EXPECT_EQ(pitches(all), (std::vector<int>{60, 64, 60}));
    EXPECT_EQ(all[0].duration, 144);
    EXPECT_EQ(all[1].duration, 48); // not tied
    EXPECT_EQ(all[2].start, 144);

    // From the middle of a tie, the rest of it sounds.
    const auto later = notesOf(score, 48, {});
    EXPECT_EQ(pitches(later), (std::vector<int>{60, 64, 60}));
    EXPECT_EQ(later[0].start, 0);
    EXPECT_EQ(later[0].duration, 96);
}

TEST(PlaybackTest, SlursOverlap)
{
    Score score;
    score.voices[0].events = {note(60), note(62), note(62), note(64), note(65)};
    addSlur(score.voices[0].events, {0, 3});
    std::vector<int> durations;
    for (const PlannedNote& planned : notesOf(score, 0, {}))
        durations.push_back(planned.duration);
    // The same key has to go up first, and the last note is not joined to the next one.
    EXPECT_EQ(durations, (std::vector<int>{48 + kLegatoOverlap, 48, 48 + kLegatoOverlap, 48, 48}));
}

TEST(PlaybackTest, Times)
{
    Score score;
    score.voices[0].events = {note(60), {{}, {4, false}}, note(62, 2)};
    score.voices.push_back({Clef::Bass, {note(48, 1)}});
    const auto all = notesOf(score, 0, {});
    EXPECT_EQ(pitches(all), (std::vector<int>{60, 48, 62}));
    EXPECT_EQ(all[2].start, 96);
    EXPECT_EQ(all[2].duration, 96);
    EXPECT_EQ(all[2].voice, 0);
    EXPECT_EQ(all[1].start, 0);
    EXPECT_EQ(all[1].duration, 192);
    EXPECT_EQ(all[1].voice, 1);

    const auto later = notesOf(score, 96, {}); // the bass began earlier
    EXPECT_EQ(pitches(later), std::vector<int>{62});
    EXPECT_EQ(later[0].start, 0);

    score.voices[0].entry.isShown = false;
    EXPECT_EQ(pitches(notesOf(score, 0, {})), std::vector<int>{48});
    PlaybackOptions everything;
    everything.allVoices = true;
    EXPECT_EQ(pitches(notesOf(score, 0, everything)), pitches(all));
    EXPECT_TRUE(notesOf(score, 192, {}).empty());
    EXPECT_TRUE(notesOf(Score{}, 0, {}).empty());
}

TEST(PlaybackTest, Jumps)
{
    Score score = bars(6);
    score.marks[1] = {Mark::Segno};
    score.marks[2] = {Mark::ToCoda};
    score.marks[4] = {Mark::DalSegnoAlCoda};
    score.marks[5] = {Mark::Coda};
    const auto notes = notesOf(score, 0, {});
    EXPECT_EQ(pitches(notes), (std::vector<int>{60, 61, 62, 63, 64, 61, 62, 65}));
    for (std::size_t i = 0; i < notes.size(); ++i)
        EXPECT_EQ(notes[i].start, static_cast<int>(i) * 192);
    EXPECT_EQ(pitches(notesOf(score, 3 * 192, {})), (std::vector<int>{63, 64, 61, 62, 65}));

    PlaybackOptions straight;
    straight.jumps = false;
    EXPECT_EQ(notesOf(score, 0, straight).size(), 6u);

    score.marks[4] = {Mark::DaCapoAlCoda};
    EXPECT_EQ(pitches(notesOf(score, 0, {})),
              (std::vector<int>{60, 61, 62, 63, 64, 60, 61, 62, 65}));

    // Without the signs to jump to, the music just goes on.
    score.marks = {{2, {Mark::DalSegnoAlCoda}}};
    EXPECT_EQ(notesOf(score, 0, {}).size(), 6u);
    score.marks = {{1, {Mark::ToCoda}}, {2, {Mark::DaCapoAlCoda}}};
    EXPECT_EQ(notesOf(score, 0, {}).size(), 9u);
}

TEST(PlaybackTest, Repeats)
{
    using Pitches = std::vector<int>;
    Score score = bars(5);
    score.marks = {{1, {Mark::RepeatStart}}, {2, {Mark::RepeatEnd}}};
    const auto notes = notesOf(score, 0, {});
    EXPECT_EQ(pitches(notes), (Pitches{60, 61, 62, 61, 62, 63, 64}));
    for (std::size_t i = 0; i < notes.size(); ++i)
        EXPECT_EQ(notes[i].start, static_cast<int>(i) * 192);
    EXPECT_EQ(pitches(notesOf(score, 2 * 192, {})), (Pitches{62, 61, 62, 63, 64}));
    EXPECT_EQ(pitches(notesOf(score, 3 * 192, {})), (Pitches{63, 64}));
    PlaybackOptions straight;
    straight.jumps = false;
    EXPECT_EQ(notesOf(score, 0, straight).size(), 5u);

    // A single bar, and the last one
    score.marks = {{4, {Mark::RepeatStart, Mark::RepeatEnd}}};
    EXPECT_EQ(pitches(notesOf(score, 0, {})), (Pitches{60, 61, 62, 63, 64, 64}));
    // Without a start: from the beginning, and then from the previous repeat
    score.marks = {{1, {Mark::RepeatEnd}}, {3, {Mark::RepeatEnd}}};
    EXPECT_EQ(pitches(notesOf(score, 0, {})), (Pitches{60, 61, 60, 61, 62, 63, 62, 63, 64}));
    // Without an end, nothing happens.
    score.marks = {{1, {Mark::RepeatStart}}};
    EXPECT_EQ(notesOf(score, 0, {}).size(), 5u);

    // The repeat comes before the jump, and only counts again after the coda.
    score.marks = {{0, {Mark::RepeatEnd}},
                   {1, {Mark::ToCoda}},
                   {2, {Mark::RepeatStart, Mark::RepeatEnd, Mark::DaCapoAlCoda}},
                   {3, {Mark::Coda}},
                   {4, {Mark::RepeatStart, Mark::RepeatEnd}}};
    EXPECT_EQ(pitches(notesOf(score, 0, {})),
              (Pitches{60, 60, 61, 62, 62, 60, 61, 63, 64, 64}));
}

TEST(PlaybackTest, Endings)
{
    using Pitches = std::vector<int>;
    Score score = bars(6);
    score.marks = {{1, {Mark::RepeatStart}},
                   {2, {Mark::FirstEnding}},
                   {3, {Mark::FirstEnding, Mark::RepeatEnd}},
                   {4, {Mark::SecondEnding}}};
    const auto notes = notesOf(score, 0, {});
    EXPECT_EQ(pitches(notes), (Pitches{60, 61, 62, 63, 61, 64, 65}));
    for (std::size_t i = 0; i < notes.size(); ++i)
        EXPECT_EQ(notes[i].start, static_cast<int>(i) * 192);
    EXPECT_EQ(pitches(notesOf(score, 3 * 192, {})), (Pitches{63, 61, 64, 65})); // from within it
    PlaybackOptions straight;
    straight.jumps = false;
    EXPECT_EQ(notesOf(score, 0, straight).size(), 6u);

    // After the jump, only the second ending
    score.marks[4].insert(Mark::ToCoda);
    score.marks[4].insert(Mark::DaCapoAlCoda);
    score.marks[5] = {Mark::Coda};
    EXPECT_EQ(pitches(notesOf(score, 0, {})), (Pitches{60, 61, 62, 63, 61, 64, 60, 61, 64, 65}));

    // Nothing behind the first ending, and no repeat at its end
    score.marks = {{5, {Mark::FirstEnding, Mark::RepeatEnd}}};
    const Playback playback = planPlayback(score, 0, {});
    EXPECT_EQ(pitches(playback.notes), (Pitches{60, 61, 62, 63, 64, 65, 60, 61, 62, 63, 64}));
    EXPECT_EQ(playback.sections.size(), 2u);
    score.marks = {{2, {Mark::FirstEnding}}, {3, {Mark::SecondEnding}}};
    EXPECT_EQ(notesOf(score, 0, {}).size(), 6u);
}

TEST(PlaybackTest, JumpsWithUpbeat)
{
    // A quarter note, then whole bars.
    Score score = bars(4);
    score.upbeat = 48;
    score.voices[0].events.insert(score.voices[0].events.begin(), note(50));
    score.marks[1] = {Mark::ToCoda};
    score.marks[2] = {Mark::DaCapoAlCoda};
    score.marks[4] = {Mark::Coda};
    const auto notes = notesOf(score, 0, {});
    EXPECT_EQ(pitches(notes), (std::vector<int>{50, 60, 61, 50, 60, 63})); // the upbeat, too
    const std::vector<int> starts{0, 48, 240, 432, 480, 672};
    for (std::size_t i = 0; i < notes.size() && i < starts.size(); ++i)
        EXPECT_EQ(notes[i].start, starts[i]);

    score.marks = {{1, {Mark::Segno, Mark::ToCoda}}, {2, {Mark::DalSegnoAlCoda}},
                   {3, {Mark::Coda}}};
    EXPECT_EQ(pitches(notesOf(score, 0, {})), (std::vector<int>{50, 60, 61, 60, 62, 63}));
    EXPECT_EQ(pitches(notesOf(score, 240, {})), (std::vector<int>{61, 60, 62, 63}));
}

TEST(PlaybackTest, JumpWithinNote)
{
    // The second note crosses the barline, where the music jumps back.
    Score score;
    score.voices[0].events = {{{Pitch{}}, {2, true}}, note(62, 2), note(64, 2)};
    score.marks[0] = {Mark::DaCapoAlCoda};
    const auto notes = notesOf(score, 0, {});
    EXPECT_EQ(notes.size(), 5u);
    EXPECT_EQ(notes[1].start, 144);
    EXPECT_EQ(notes[1].duration, 48);
    EXPECT_EQ(notes[2].start, 192);
    EXPECT_EQ(notes[2].midi, 60);
    EXPECT_EQ(notes[3].duration, 96);
}

TEST(PlaybackTest, Loudness)
{
    Score score = bars(8);
    auto& events = score.voices[0].events;
    events[1].dynamic = Dynamic::P;
    events[2].hairpin = events[3].hairpin = Hairpin::Crescendo;
    events[4].dynamic = Dynamic::F;
    events[5].dynamic = Dynamic::SFZ;
    events[7].dynamic = Dynamic::FP;
    events.push_back(note(70));
    const auto n = notesOf(score, 0, {});
    EXPECT_EQ(n[0].strength, kNormalStrength);
    EXPECT_LT(n[1].strength, n[0].strength);
    EXPECT_EQ(n[2].strength, n[1].strength);
    EXPECT_GT(n[3].strength, n[2].strength);
    EXPECT_LT(n[3].strength, n[4].strength);
    EXPECT_GT(n[5].strength, n[4].strength);
    EXPECT_EQ(n[6].strength, n[4].strength); // the accent was for one note
    EXPECT_EQ(n[7].strength, n[4].strength);
    EXPECT_EQ(n[8].strength, n[1].strength);

    PlaybackOptions flat;
    flat.loudness = false;
    for (const PlannedNote& plain : notesOf(score, 0, flat))
        EXPECT_EQ(plain.strength, kNormalStrength);

    // Without a marking at its end, a hairpin still changes something, within limits.
    Score open = bars(3);
    open.voices[0].events[0].dynamic = Dynamic::FFF;
    open.voices[0].events[0].hairpin = open.voices[0].events[1].hairpin = Hairpin::Crescendo;
    for (const PlannedNote& loud : notesOf(open, 0, {}))
        EXPECT_LE(loud.strength, 1);
    open.voices[0].events[0].hairpin = open.voices[0].events[1].hairpin = Hairpin::Diminuendo;
    const auto softer = notesOf(open, 0, {});
    EXPECT_GT(softer[0].strength, softer[1].strength);
    EXPECT_GT(softer[1].strength, softer[2].strength);
}

TEST(PlaybackTest, Tempos)
{
    const auto tempos = [](const Score& score, int start) {
        std::vector<std::pair<int, int>> result;
        for (const TempoChange& t : planTempos(score, planPlayback(score, start, {}).sections))
            result.emplace_back(t.time, t.tempo);
        return result;
    };
    using Tempos = std::vector<std::pair<int, int>>;
    Score score = bars(4);
    EXPECT_EQ(tempos(score, 0), (Tempos{{0, kDefaultTempo}}));
    score.tempos = {{192, 60}, {480, 120}};
    EXPECT_EQ(tempos(score, 0), (Tempos{{0, kDefaultTempo}, {192, 60}, {480, 120}}));
    EXPECT_EQ(tempos(score, 192), (Tempos{{0, 60}, {288, 120}}));
    EXPECT_EQ(tempos(score, 384), (Tempos{{0, 60}, {96, 120}}));

    // Back to the second bar, then on to the last one.
    score.marks = {{1, {Mark::Segno, Mark::ToCoda}}, {2, {Mark::DalSegnoAlCoda}}, {3,
              {Mark::Coda}}};
    EXPECT_EQ(tempos(score, 0),
              (Tempos{{0, kDefaultTempo}, {192, 60}, {480, 120}, {576, 60}, {768, 120}}));
}

TEST(PlaybackTest, Fermatas)
{
    using Tempos = std::vector<std::pair<int, int>>;
    const auto tempos = [](const Score& score, int start, bool allVoices = false) {
        PlaybackOptions options;
        options.allVoices = allVoices;
        Tempos result;
        for (const TempoChange& t :
             planTempos(score, planPlayback(score, start, options).sections, allVoices))
            result.emplace_back(t.time, t.tempo);
        return result;
    };
    // Twice as long: half the tempo
    Score score = bars(2);
    score.tempos = {{0, 100}};
    score.voices[0].events = {note(60), note(62), note(64, 2), note(65, 1)};
    score.voices[0].events[1].hasFermata = true;
    EXPECT_EQ(tempos(score, 0), (Tempos{{0, 100}, {48, 50}, {96, 100}}));
    EXPECT_EQ(tempos(score, 48), (Tempos{{0, 50}, {48, 100}}));

    // The other voice first plays its notes, and then waits, at least as long as the fermata
    // would last by itself.
    score.voices.emplace_back();
    score.voices[1].events = {note(40), note(41, 8), note(43, 8), note(45, 2)};
    EXPECT_EQ(tempos(score, 0), (Tempos{{0, 100}, {72, 33}, {96, 100}}));
    // The same fermata in both voices counts once.
    score.voices[1].events = {note(40), note(41), note(45, 2)};
    score.voices[1].events[1].hasFermata = true;
    EXPECT_EQ(tempos(score, 0), (Tempos{{0, 100}, {48, 50}, {96, 100}}));

    // Hidden voices only count if they are played.
    score.voices[0].events[1].hasFermata = false;
    score.voices[1].entry.isShown = false;
    EXPECT_EQ(tempos(score, 0), (Tempos{{0, 100}}));
    EXPECT_EQ(tempos(score, 0, true), (Tempos{{0, 100}, {48, 50}, {96, 100}}));
}

TEST(PlaybackTest, PlaceInTheScore)
{
    // The first two bars are played twice.
    Score score = bars(3);
    score.marks[1] = {Mark::RepeatEnd};
    const auto sections = planPlayback(score, 96, {}).sections;
    EXPECT_EQ(scoreTimeAt(sections, 0), 96);
    EXPECT_EQ(scoreTimeAt(sections, 287), 383);
    EXPECT_EQ(scoreTimeAt(sections, 288), 0);
    EXPECT_EQ(scoreTimeAt(sections, 288 + 384), 384);
    EXPECT_EQ(scoreTimeAt(sections, 10000), 575); // the last note fades out
    EXPECT_EQ(scoreTimeAt({}, 0), std::nullopt);
}

TEST(PlaybackTest, Triplets)
{
    // Three eighths in the time of two, next to a voice with quarter notes
    Score score;
    const Event third{{Pitch{}}, {8, false, 8}};
    score.voices[0].events = {third, third, third, note(62)};
    score.voices.push_back({Clef::Bass, {note(40), note(41)}});
    std::vector<int> starts;
    for (const PlannedNote& planned : notesOf(score, 0, {}))
        starts.push_back(planned.start);
    EXPECT_EQ(starts, (std::vector<int>{0, 0, 16, 32, 48, 48}));
    EXPECT_EQ(notesOf(score, 0, {})[2].duration, 16);
}

TEST(PlaybackTest, Articulations)
{
    const auto play = [](const std::set<Articulation>& signs, bool loudness = true) {
        Score score;
        score.voices[0].events = {note(60), note(62)};
        score.voices[0].events[0].articulations = signs;
        addSlur(score.voices[0].events, {0, 1});
        PlaybackOptions options;
        options.loudness = loudness;
        return notesOf(score, 0, options)[0];
    };
    EXPECT_EQ(play({}).duration, 48 + kLegatoOverlap);
    EXPECT_EQ(play({Articulation::Staccato}).duration, 24); // even under a slur
    EXPECT_EQ(play({Articulation::Staccatissimo}).duration, 12);
    EXPECT_EQ(play({Articulation::Staccato, Articulation::Tenuto}).duration, 36);
    EXPECT_EQ(play({Articulation::Accent}).duration, 48 + kLegatoOverlap);

    const float plain = play({}).strength;
    EXPECT_FLOAT_EQ(play({Articulation::Staccato}).strength, plain);
    EXPECT_GT(play({Articulation::Tenuto}).strength, plain);
    EXPECT_GT(play({Articulation::Accent}).strength, play({Articulation::Tenuto}).strength);
    EXPECT_GT(play({Articulation::Marcato}).strength, play({Articulation::Accent}).strength);
    EXPECT_FLOAT_EQ(play({Articulation::Marcato}, false).strength, plain);

    // Tied notes are one, and there is a limit.
    Score score;
    score.voices[0].events = {note(60), note(60), note(60)};
    std::vector<Event>& events = score.voices[0].events;
    events[0].ties = events[0].pitches;
    events[0].dynamic = Dynamic::FFF;
    events[0].articulations = {Articulation::Marcato};
    events[1].articulations = {Articulation::Staccato};
    const auto notes = notesOf(score, 0, {});
    EXPECT_EQ(notes[0].duration, 48);
    EXPECT_LE(notes[0].strength, 1);
    EXPECT_FLOAT_EQ(notes[1].strength, 1); // the marcato was for one note
}

TEST(PlaybackTest, RepeatsWithChangesOfTime)
{
    Score score;
    score.timeChanges = {{1, {3, 4}}, {2, {2, 4}}};
    for (const int midi : {60, 61, 62, 63, 64, 65, 66, 67, 68})
        score.voices[0].events.push_back(note(midi));
    score.marks = {{1, {Mark::RepeatStart, Mark::RepeatEnd}}}; // the bar of three beats
    EXPECT_EQ(pitches(notesOf(score, 0, {})),
              (std::vector<int>{60, 61, 62, 63, 64, 65, 66, 64, 65, 66, 67, 68}));
}

TEST(PlaybackTest, TransposingInstruments)
{
    Score score;
    score.voices.resize(2);
    score.voices[1].entry.instrument = InstrumentKind::TrumpetBFlat;
    for (Voice& voice : score.voices)
        voice.events = {{{{28, 0}}, {1}}};
    const auto pitches = [&score] {
        std::vector<int> result;
        for (const PlannedNote& note : planPlayback(score, 0, {}).notes)
            result.push_back(note.midi);
        return result;
    };
    EXPECT_EQ(pitches(), (std::vector<int>{60, 58}));
    setConcertPitch(score, true); // sounds the same
    EXPECT_EQ(pitches(), (std::vector<int>{60, 58}));
}
