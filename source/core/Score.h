#pragma once

#include <cstddef>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

/// @file
/// @brief The data model: a score with its voices, notes and markings.
///
/// Durations are counted in ticks. A quarter note is 48 ticks, which can be divided by three
/// for triplets.

/// @brief Number of ticks of a whole note.
constexpr int kTicksPerWhole = 192;

/// @brief The largest number of voices in a score.
constexpr int kMaxVoices = 64;

/// @brief The pitch of a note, including how it is written.
struct Pitch
{
    int step = 28; ///< Diatonic position: octave * 7 + letter (C = 0), so C4 = 28.
    int alter = 0; ///< -1 flat, 0 natural, +1 sharp.

    /// @brief Finds the letter.
    /// @return From 0 for C to 6 for B.
    int letter() const { return (step % 7 + 7) % 7; }

    /// @brief Finds the octave.
    /// @return 4 from middle C on. Notes of low instruments can sound in negative ones.
    int octave() const { return (step - letter()) / 7; }

    /// @brief Finds the key of the piano.
    /// @return MIDI number, 60 for C4.
    int midi() const;

    /// @brief Finds how to write a key of the piano.
    /// @param midi        MIDI number of the key.
    /// @param preferFlats Whether to write black keys as flats instead of sharps.
    /// @return The pitch.
    static Pitch fromMidi(int midi, bool preferFlats);

    /// @brief Names the pitch.
    /// @return Letter, accidental and octave in UTF-8, such as "E5" or "F♯4".
    std::string name() const;

    /// @brief Compares how two pitches are written.
    /// @param o The other pitch.
    /// @return True if equal; C sharp and D flat are not.
    bool operator==(const Pitch& o) const { return step == o.step && alter == o.alter; }

    /// @brief Defines the order of the pitches in a chord.
    /// @param o The other pitch.
    /// @return True if this one is written lower, or equally high with a lower alteration.
    bool operator<(const Pitch& o) const
    {
        return step != o.step ? step < o.step : alter < o.alter;
    }
};

/// @brief The sharps or flats that apply to some bars, such as the two sharps of D major.
struct KeySignature
{
    static constexpr int kMax = 7; ///< The largest number of sharps or flats.

    int fifths = 0; ///< Number of sharps, or of flats if negative; at most #kMax.

    /// @brief Finds how a note without an accidental is altered.
    /// @param step Its diatonic position, see Pitch::step.
    /// @return -1 flat, 0 natural, +1 sharp.
    int alterOf(int step) const;

    /// @brief Finds how to write a key of the piano.
    ///
    /// Notes of the key signature are written without an accidental.
    /// @param midi        MIDI number of the key.
    /// @param preferFlats Whether to write other black keys as flats instead of sharps.
    /// @return The pitch.
    Pitch spell(int midi, bool preferFlats) const;

    /// @brief Finds the distance to another key.
    /// @param o The other key signature.
    /// @return Semitones to move notes up, from 0 to 11. To move them down, it is 12 less.
    int semitonesUpTo(const KeySignature& o) const;

    /// @brief Finds the key signature after moving the music.
    ///
    /// Too many sharps are written as flats, which sound the same, and the other way round.
    /// @param distance Number of sharps to add, or of flats if negative.
    /// @return The key signature with at most #kMax sharps or flats.
    KeySignature movedBy(int distance) const;

    /// @brief Compares two key signatures.
    /// @param o The other key signature.
    /// @return True if equal.
    bool operator==(const KeySignature& o) const { return fifths == o.fifths; }
};

/// @brief Moves a pitch to another key, where it keeps its role.
///
/// F sharp in D major becomes B flat in G flat major. A pitch that would need a double sharp or
/// flat is written in a simpler way.
/// @param pitch     The pitch.
/// @param semitones How far to move it; negative to go down. The keys have to be as far apart,
///                  not counting octaves.
/// @param from      The key signature it is written in.
/// @param to        The key signature to write it in.
/// @return The pitch afterwards.
Pitch movedPitch(const Pitch& pitch, int semitones, KeySignature from, KeySignature to);

/// @brief The written length of a note or rest.
struct NoteValue
{
    int denominator = 4; ///< 1 = whole, 2 = half, 4 = quarter, ... 32.
    bool dotted = false; ///< Makes it half as long again.
    /// @brief Denominator of the three equal parts of its triplet, or 0 if it is in none. It then
    ///        takes two thirds of its usual time; see Triplet.
    int triplet = 0;

    /// @brief Calculates the length.
    /// @return Length in ticks.
    int ticks() const;

    /// @brief Compares two values.
    /// @param o The other value.
    /// @return True if equal.
    bool operator==(const NoteValue& o) const
    {
        return denominator == o.denominator && dotted == o.dotted && triplet == o.triplet;
    }
};

/// @brief Finds the longest value that fits into a time span.
/// @param ticks   Length of the span; at least 3, or 1 within a triplet.
/// @param triplet The triplet that the value belongs to, as in NoteValue::triplet.
/// @return The longest value of at most this many ticks.
NoteValue largestValueWithin(int ticks, int triplet = 0);

constexpr int kLongestTriplet = 2;   ///< Triplets have half notes at most as their three parts.
constexpr int kShortestTriplet = 32; ///< Triplets have 32nds at least as their three parts.

/// @brief Calculates the length of a whole triplet.
/// @param unit Denominator of its three equal parts, which take the time of two.
/// @return Length in ticks.
constexpr int tripletTicks(int unit)
{
    return 2 * kTicksPerWhole / unit;
}

/// @brief Loudness, written below the staff.
enum class Dynamic
{
    None, ///< No marking.
    PPP,  ///< Extremely soft (pianississimo).
    PP,   ///< Very soft (pianissimo).
    P,    ///< Soft (piano).
    MP,   ///< Moderately soft (mezzo-piano).
    MF,   ///< Moderately loud (mezzo-forte).
    F,    ///< Loud (forte).
    FF,   ///< Very loud (fortissimo).
    FFF,  ///< Extremely loud (fortississimo).
    FP,   ///< Loud, then immediately soft (fortepiano).
    SFZ   ///< A sudden accent (sforzando).
};

/// @brief All loudness markings, without Dynamic::None.
constexpr Dynamic kDynamics[] = {Dynamic::PPP, Dynamic::PP, Dynamic::P,   Dynamic::MP,
                                 Dynamic::MF,  Dynamic::F,  Dynamic::FF,  Dynamic::FFF,
                                 Dynamic::FP,  Dynamic::SFZ};

/// @brief Tells how a loudness marking is written.
/// @param dynamic The marking.
/// @return Its text, e.g. "mf".
const char* dynamicName(Dynamic dynamic);

/// @brief Getting louder or softer. Consecutive events with the same value share a hairpin.
enum class Hairpin
{
    None,      ///< No change.
    Crescendo, ///< Getting louder.
    Diminuendo ///< Getting softer.
};

/// @brief Signs of a bar for playing it again or going on elsewhere.
///
/// Segno, coda and the start of a repeat stand at its start, the others at its end. Repeats are
/// drawn as barlines, the others above the bar. Endings have a sign in each of their bars, which
/// share a bracket.
enum class Mark
{
    Segno,          ///< Where "D.S." jumps back to.
    Coda,           ///< Where the ending starts.
    ToCoda,         ///< Jumps to the coda, once "D.S." or "D.C." has been followed.
    DalSegnoAlCoda, ///< "D.S. al Coda": jumps back to the segno.
    DaCapoAlCoda,   ///< "D.C. al Coda": jumps back to the beginning.
    RepeatStart,    ///< Where the end of a repeat jumps back to.
    RepeatEnd,      ///< Plays the bars from the start of the repeat a second time.
    FirstEnding,    ///< The bar is only played the first time; see endingsOf().
    SecondEnding    ///< The bar is played the second time, instead of the first ending.
};

/// @brief The signs above the bars that can have text.
constexpr Mark kMarks[] = {Mark::Segno, Mark::Coda, Mark::ToCoda, Mark::DalSegnoAlCoda,
                           Mark::DaCapoAlCoda};

/// @brief The signs that are barlines.
constexpr Mark kRepeats[] = {Mark::RepeatStart, Mark::RepeatEnd};

/// @brief Tells repeats from the signs above the bars.
/// @param mark The sign.
/// @return True if it is a barline.
constexpr bool isRepeat(Mark mark)
{
    return mark == Mark::RepeatStart || mark == Mark::RepeatEnd;
}

/// @brief The signs for bars that depend on how often a repeat was played.
constexpr Mark kEndings[] = {Mark::FirstEnding, Mark::SecondEnding};

/// @brief Tells endings from other signs.
/// @param mark The sign.
/// @return True if it belongs to a whole bar, below a bracket.
constexpr bool isEnding(Mark mark)
{
    return mark == Mark::FirstEnding || mark == Mark::SecondEnding;
}

/// @brief Tells where in its bar a sign stands.
/// @param mark The sign.
/// @return True for the start of the bar, false for its end.
constexpr bool isAtStart(Mark mark)
{
    return mark == Mark::Segno || mark == Mark::Coda || mark == Mark::RepeatStart
           || isEnding(mark);
}

/// @brief Tells how a sign is written.
/// @param mark The sign.
/// @return Its text; empty for the ones drawn as a symbol.
const char* markText(Mark mark);

/// @brief A sign and its bar.
struct MarkPlace
{
    int measure = 0;         ///< Index of the measure.
    Mark mark = Mark::Segno; ///< The sign.

    /// @brief Compares two places.
    /// @param o The other place.
    /// @return True if both are the same.
    bool operator==(const MarkPlace& o) const { return measure == o.measure && mark == o.mark; }

    /// @brief Defines an order, by measure first.
    /// @param o The other place.
    /// @return True if this one comes first.
    bool operator<(const MarkPlace& o) const
    {
        return measure != o.measure ? measure < o.measure : mark < o.mark;
    }
};

/// @brief A sign at a note for how to play it, in the order from the note outwards.
enum class Articulation
{
    Staccato,      ///< A dot: short.
    Staccatissimo, ///< A wedge: very short.
    Tenuto,        ///< A line: held for its full length, with a slight stress.
    Accent,        ///< An open wedge like ">": louder than the others.
    Marcato        ///< Like "^": much louder than the others.
};

/// @brief All articulations.
constexpr Articulation kArticulations[] = {Articulation::Staccato, Articulation::Staccatissimo,
                                           Articulation::Tenuto, Articulation::Accent,
                                           Articulation::Marcato};

/// @brief Tells whether two articulations contradict each other.
/// @param a The first one.
/// @param b The second one.
/// @return True if a note can only have one of them.
bool excludeEachOther(Articulation a, Articulation b);

constexpr int kMaxVerses = 9; ///< So many verses of lyrics are possible.

/// @brief What a note has of the lyrics in one verse.
struct Syllable
{
    std::string text{};     ///< The syllable in UTF-8; empty if there is none.
    bool joinsNext = false; ///< Whether the word goes on with the next syllable.
    bool isHeld = false;    ///< Whether the syllable before is held; it has no text of its own then.

    /// @brief Tells whether there is nothing at all.
    /// @return True if the note is not sung in this verse.
    bool isEmpty() const { return text.empty() && !isHeld; }

    /// @brief Compares two syllables.
    /// @param o The other one.
    /// @return True if both are equal.
    bool operator==(const Syllable& o) const
    {
        return text == o.text && joinsNext == o.joinsNext && isHeld == o.isHeld;
    }
};

/// @brief A note, a chord or a rest.
struct Event
{
    std::vector<Pitch> pitches;      ///< Sorted low to high; several for a chord, none for a rest.
    NoteValue value;                 ///< The length.
    Dynamic dynamic = Dynamic::None; ///< Loudness from here on.
    Hairpin hairpin = Hairpin::None; ///< Change of the loudness while this event lasts.
    std::vector<Pitch> ties{};       ///< Pitches held on into the next event; see tidyJoins().
    bool isSlurred = false;          ///< Whether a slur leads on to the next event.
    bool startsSlur = false; ///< Whether that is a new slur, even if one ends here; see slursOf().

    bool hasFermata = false; ///< Whether it is held longer, and all voices wait.
    std::string text{};      ///< Written above it, in UTF-8; may be empty.
    std::set<Articulation> articulations{}; ///< How to play it; none for a rest.
    std::map<int, Syllable> lyrics{}; ///< By verse, from 0; only for those with isSung().

    /// @brief Tells rests from notes.
    /// @return True for a rest.
    bool isRest() const { return pitches.empty(); }

    /// @brief Compares two events.
    /// @param o The other event.
    /// @return True if pitches, length and markings are equal.
    bool operator==(const Event& o) const
    {
        return pitches == o.pitches && value == o.value && dynamic == o.dynamic
               && hairpin == o.hairpin && ties == o.ties && isSlurred == o.isSlurred
               && startsSlur == o.startsSlur && hasFermata == o.hasFermata && text == o.text
               && articulations == o.articulations && lyrics == o.lyrics;
    }
};

/// @brief Events that share the time of a triplet, which is always complete.
///
/// It consists of three equal parts in the time of two. Events may last for several of these
/// parts, or divide them.
struct Triplet
{
    std::size_t first = 0; ///< Index of the first event.
    std::size_t last = 0;  ///< Index of the last event.
    int unit = 0;          ///< Denominator of the three parts; 0 for no triplet.
};

/// @brief Finds the triplets of a voice.
/// @param events The events of the voice.
/// @return The triplets in their order.
std::vector<Triplet> tripletsOf(const std::vector<Event>& events);

/// @brief Finds the triplet that an event belongs to.
/// @param events The events of the voice.
/// @param event  Index of the event, which may be behind the last one.
/// @return The triplet, if there is one.
std::optional<Triplet> tripletAt(const std::vector<Event>& events, std::size_t event);

/// @brief Fills a part of a triplet with rests.
/// @param start Where to start, in ticks from the start of the triplet.
/// @param end   Where to end, in ticks from the start of the triplet.
/// @param unit  Denominator of the three parts of the triplet.
/// @return The rests in order.
std::vector<Event> tripletRests(int start, int end, int unit);

/// @brief A slur over some events of a voice.
struct Slur
{
    std::size_t first = 0; ///< Index of the first note.
    std::size_t last = 0;  ///< Index of the last note.

    /// @brief Compares two slurs.
    /// @param o The other slur.
    /// @return True if both have the same ends.
    bool operator==(const Slur& o) const { return first == o.first && last == o.last; }
};

/// @brief Finds the slurs of a voice. One may start where another one ends.
/// @param events The events of the voice.
/// @return The slurs in their order. Rests at their ends are left out.
std::vector<Slur> slursOf(const std::vector<Event>& events);

/// @brief Adds a slur, instead of those that it overlaps.
/// @param events The events of the voice.
/// @param slur   The slur, over at least two events.
void addSlur(std::vector<Event>& events, const Slur& slur);

/// @brief Removes the slurs that lead from one event to another within a range.
/// @param events The events of the voice.
/// @param range  The range. Slurs that only touch its ends stay.
void removeSlurs(std::vector<Event>& events, const Slur& range);

/// @brief Finds the pitches that an event has in common with the next one.
/// @param events The events of the voice.
/// @param event  Index of the event.
/// @return The pitches that can be tied; empty for the last event.
std::vector<Pitch> commonPitches(const std::vector<Event>& events, std::size_t event);

/// @brief Tells whether a pitch is held on from the previous event.
/// @param events The events of the voice.
/// @param event  Index of the event.
/// @param pitch  One of its pitches.
/// @return True if there is a tie.
bool isTiedFromPrevious(const std::vector<Event>& events, std::size_t event, const Pitch& pitch);

/// @brief Tells whether an event can have a syllable.
/// @param events The events of its voice.
/// @param event  Index of the event.
/// @return False for a rest, and if all notes are tied to those before.
bool isSung(const std::vector<Event>& events, std::size_t event);

/// @brief Removes the ties whose notes do not follow each other any more or have different
///        pitches, slurs that lead beyond the end, articulations of rests, and lyrics without isSung().
/// @param events The events of a voice.
void tidyJoins(std::vector<Event>& events);

/// @brief Writes the notes of a voice in another way or moves them.
///
/// Notes that are tied stay the same pitch: the first one decides.
/// @param events The events of the voice.
/// @param change Gets a pitch and the start of its event in ticks, and returns the new pitch, or
///               nothing for a note that is left alone, even if this separates it from a tie.
void changePitches(std::vector<Event>& events,
                   const std::function<std::optional<Pitch>(const Pitch&, int)>& change);

/// @brief A time signature such as 3/4.
struct TimeSignature
{
    int beats = 4;    ///< The upper number.
    int beatUnit = 4; ///< The lower number.

    /// @brief Calculates the length of a full measure.
    /// @return Length in ticks.
    int ticks() const { return beats * kTicksPerWhole / beatUnit; }

    /// @brief Compares two time signatures as written.
    /// @param o The other time signature.
    /// @return True if equal; 3/4 and 6/8 are not.
    bool operator==(const TimeSignature& o) const
    {
        return beats == o.beats && beatUnit == o.beatUnit;
    }
};

constexpr int kMinTempo = 20;      ///< The slowest tempo, in quarter notes per minute.
constexpr int kMaxTempo = 300;     ///< The fastest tempo, in quarter notes per minute.
constexpr int kDefaultTempo = 100; ///< The tempo until the first tempo mark.

/// @brief Decides which pitches the lines of a staff stand for.
enum class Clef
{
    Treble, ///< G clef, for high notes.
    Bass    ///< F clef, for low notes.
};

constexpr int kFullVolume = 100; ///< The volume of a voice unless it was turned down, in percent.

/// @brief The instruments whose notes are written at another pitch than they sound.
///
/// See Instrument for voices that belong together.
enum class InstrumentKind
{
    AsWritten, ///< Any instrument that sounds as it is written, such as a piano.
    TrumpetBFlat,
    CornetBFlat,
    FlugelhornBFlat,
    HornF,
    ClarinetBFlat,
    ClarinetA,
    SopranoSaxophone,
    AltoSaxophone,
    TenorSaxophone,
    BaritoneSaxophone,
    Piccolo,
    Guitar,
    DoubleBass,
    OtherOctaveAbove, ///< Any other one that sounds an octave higher.
    OtherD,          ///< Any other one that sounds a tone higher.
    OtherEFlatAbove, ///< Any other one that sounds a minor third higher.
    OtherBFlat,      ///< Any other one that sounds a tone lower.
    OtherA,          ///< Any other one that sounds a minor third lower.
    OtherG,          ///< Any other one that sounds a fourth lower.
    OtherF,          ///< Any other one that sounds a fifth lower.
    OtherEFlat,      ///< Any other one that sounds a major sixth lower.
    OtherOctaveBelow, ///< Any other one that sounds an octave lower.
    OtherBFlatBelow  ///< Any other one that sounds a tone and an octave lower.
};

/// @brief What is known about an instrument.
struct InstrumentInfo
{
    InstrumentKind kind = InstrumentKind::AsWritten; ///< Which one it is.
    const char* name = "";  ///< Its name for the user, in UTF-8.
    int semitones = 0;      ///< From the written to the sounding note; negative if that is lower.
    const char* sound = ""; ///< Its standard sound in MusicXML; empty if there is none.

    /// @brief Finds the key signature that its player reads.
    /// @param concert The key signature of the music as it sounds.
    /// @return The written one.
    KeySignature writtenKey(KeySignature concert) const;

    /// @brief Finds the key signature that sounds, the reverse of writtenKey().
    /// @param written The key signature that the player reads.
    /// @return The one in concert pitch.
    KeySignature concertKey(KeySignature written) const;
};

/// @brief Lists all instruments.
/// @return One entry for each InstrumentKind, in the same order.
const std::vector<InstrumentInfo>& allInstruments();

/// @brief Looks up an instrument.
/// @param kind Which one.
/// @return What is known about it.
const InstrumentInfo& infoOf(InstrumentKind kind);

/// @brief Finds how to write a pitch for another instrument, so that it sounds the same.
/// @param pitch   The pitch.
/// @param from    The instrument that it is written for.
/// @param to      The instrument to write it for.
/// @param concert The key signature at this place, in concert pitch.
/// @return The pitch for the other instrument.
Pitch writtenFor(const Pitch& pitch, const InstrumentInfo& from, const InstrumentInfo& to,
                 KeySignature concert);

/// @brief Tells whether fingerings can be shown for an instrument.
/// @param kind Which one.
/// @return True for those with the valves of a trumpet in B flat.
bool hasFingerings(InstrumentKind kind);

/// @brief Finds the usual fingering of a note.
/// @param kind    The instrument.
/// @param written MIDI number of the note as its player reads it.
/// @return The valves to press, such as "1 2", or "0" for none; empty if it is not known.
std::string fingeringOf(InstrumentKind kind, int written);

/// @brief What the list of voices shows about each of them.
struct VoiceEntry
{
    std::string name;    ///< Written before the staff, in UTF-8; may be empty.
    bool isShown = true; ///< Whether the voice is on the sheet, or hidden.
    int volume = kFullVolume; ///< How loud it is played, from 0 to #kFullVolume.
    bool sharesStaff = false; ///< Whether it is on the staff of the voice above; see tidyStaves().
    /// @brief What plays it. Voices on the same staff have the same one.
    InstrumentKind instrument = InstrumentKind::AsWritten;
    bool showsFingerings = false; ///< Whether to write them above the notes; see fingeringAt().

    /// @brief Compares two entries.
    /// @param o The other entry.
    /// @return True if both are equal.
    bool operator==(const VoiceEntry& o) const
    {
        return name == o.name && isShown == o.isShown && volume == o.volume
               && sharesStaff == o.sharesStaff && instrument == o.instrument
               && showsFingerings == o.showsFingerings;
    }
};

/// @brief An independent rhythmic line, on a staff of its own or together with another one.
struct Voice
{
    Clef clef = Clef::Treble;  ///< The clef at the start, the same for all voices on the staff.
    std::vector<Event> events; ///< Notes and rests, one after the other.
    VoiceEntry entry{};        ///< Its name, its volume and whether it is shown.
    std::map<int, Clef> clefChanges{}; ///< Later clefs, by the time in ticks they start at.

    /// @brief Finds the clef at a time.
    /// @param tick Time in ticks from the start of the score.
    /// @return The clef that a note starting there is written in.
    Clef clefAt(int tick) const;
};

/// @brief Finds the staves of the voices.
/// @param entries The entries of all voices.
/// @return The index of the staff for each voice, counted from the top.
std::vector<int> stavesOf(const std::vector<VoiceEntry>& entries);

/// @brief Ends the sharing of a staff where it is not possible.
///
/// A staff has room for two voices, and nothing is above the first one. Voices that share a staff
/// get the instrument of the upper one.
/// @param entries The entries of all voices.
void tidyStaves(std::vector<VoiceEntry>& entries);

/// @brief The same for whole voices. Those that share a staff also get the clefs of the upper one.
/// @param voices All voices.
void tidyStaves(std::vector<Voice>& voices);

/// @brief Collects what is known about the voices besides their notes.
/// @param voices All voices.
/// @return One entry for each voice.
std::vector<VoiceEntry> entriesOf(const std::vector<Voice>& voices);

/// @brief Moves or removes voices. Two of them only share a staff afterwards if they did before.
/// @param entries The entries of all voices.
/// @param order   For each voice afterwards, its index so far.
/// @return The entries in their new order.
std::vector<VoiceEntry> rearranged(const std::vector<VoiceEntry>& entries,
                                   const std::vector<int>& order);

/// @brief The size of the paper in tenths of a millimetre, A4 by default.
struct PaperSize
{
    static constexpr int kMin = 1000;  ///< The smallest width or height.
    static constexpr int kMax = 20000; ///< The largest width or height.

    int width = 2100;  ///< Larger than the height for landscape.
    int height = 2970; ///< Larger than the width for portrait.

    /// @brief Checks the size.
    /// @return True if both sides are within the limits.
    constexpr bool isValid() const
    {
        return width >= kMin && width <= kMax && height >= kMin && height <= kMax;
    }

    /// @brief Compares two sizes.
    /// @param o The other size.
    /// @return True if equal, including the orientation.
    constexpr bool operator==(const PaperSize& o) const
    {
        return width == o.width && height == o.height;
    }
};

/// @brief Text above the music, in UTF-8. Any field may be empty.
struct Heading
{
    std::string title;    ///< In large letters at the top.
    std::string subtitle; ///< Below the title.
    std::string composer; ///< On the right.
    std::string text;     ///< On the left, may have several lines.

    /// @brief Tells whether there is anything to show.
    /// @return True if all fields are empty.
    bool isEmpty() const
    {
        return title.empty() && subtitle.empty() && composer.empty() && text.empty();
    }

    /// @brief Compares two headings.
    /// @param o The other heading.
    /// @return True if all fields are equal.
    bool operator==(const Heading& o) const
    {
        return title == o.title && subtitle == o.subtitle && composer == o.composer
               && text == o.text;
    }
};

/// @brief A piece of music with everything that is saved.
struct Score
{
    Heading heading;                     ///< Text above the music.
    PaperSize paper;                     ///< The paper to print on.
    TimeSignature time;                  ///< The one at the start.
    KeySignature key;                    ///< The one at the start, as it sounds; see voiceKeyAt().
    std::map<int, TimeSignature> timeChanges; ///< Later ones, by index of their first measure.
    std::map<int, KeySignature> keyChanges;   ///< Later ones, by index of their first measure.
    int upbeat = 0; ///< Ticks of an incomplete first bar, less than a whole one; 0 for none.
    std::vector<Voice> voices{Voice{}};  ///< Top to bottom, 1 to #kMaxVoices.
    std::map<int, std::set<Mark>> marks; ///< Signs of the bars, by index of the measure.
    std::map<MarkPlace, std::string> markTexts; ///< Text above some of these signs, in UTF-8.
    std::map<int, int> tempos; ///< Quarter notes per minute, by the time in ticks they start at.

    /// @brief Whether the sheet for some of the voices joins several bars of rest into one.
    bool joinsRests = true;

    /// @brief Whether all notes are stored and shown as they sound, instead of as the players
    ///        read them.
    bool isConcertPitch = false;

    /// @brief Finds the length of the score.
    /// @return Ticks up to the end of the longest voice, including hidden ones.
    int duration() const;

    /// @brief Tells what an upbeat lacks. The beats of the first bar only count from there.
    /// @return Ticks between the start of a whole bar and that of the upbeat; 0 without one.
    int missingTicks() const { return upbeat > 0 ? time.ticks() - upbeat : 0; }

    /// @brief Finds the time signature of a measure.
    /// @param measure Index of the measure.
    /// @return The last one that starts there or earlier.
    TimeSignature timeAt(int measure) const;

    /// @brief Finds the key signature of a measure, in concert pitch.
    /// @param measure Index of the measure.
    /// @return The last one that starts there or earlier.
    KeySignature keyAt(int measure) const;

    /// @brief Finds the instrument that the notes of a voice are written for.
    /// @param voice Index of the voice.
    /// @return Its own one, or InstrumentKind::AsWritten in concert pitch.
    const InstrumentInfo& transpositionOf(std::size_t voice) const;

    /// @brief Finds the key of the piano that sounds like a note.
    /// @param voice Index of the voice.
    /// @param pitch The note as it is stored.
    /// @return MIDI number.
    int soundOf(std::size_t voice, const Pitch& pitch) const
    {
        return pitch.midi() + transpositionOf(voice).semitones;
    }

    /// @brief Finds the key signature that the staff of a voice shows in a measure.
    /// @param voice   Index of the voice.
    /// @param measure Index of the measure.
    /// @return The one for its instrument, unless the score is shown in concert pitch.
    KeySignature voiceKeyAt(std::size_t voice, int measure) const;

    /// @brief Tells whether another time or key signature starts at a measure.
    /// @param measure Index of the measure.
    /// @return True if there is one. The signatures at the start of the score do not count.
    bool hasSignatureChange(int measure) const;

    /// @brief Tells whether a clef changes in a span of time.
    /// @param start Start in ticks from the start of the score.
    /// @param end   End in ticks, which is not included.
    /// @return True if there is a change in any voice.
    bool hasClefChange(int start, int end) const;

    /// @brief Finds the start of a measure.
    /// @param measure Index of the measure.
    /// @return Time in ticks from the start of the score.
    int measureStart(int measure) const;

    /// @brief Finds the length of a measure.
    /// @param measure Index of the measure.
    /// @return Its ticks, fewer than usual for an upbeat.
    int measureLength(int measure) const;

    /// @brief Finds the measure at a time.
    /// @param tick Time in ticks from the start of the score.
    /// @return Index of the measure.
    int measureAt(int tick) const;

    /// @brief Finds the number of a measure as musicians count.
    /// @param measure Index of the measure.
    /// @return 1 for the first whole bar, 0 for an upbeat.
    int barNumber(int measure) const { return upbeat > 0 ? measure : measure + 1; }

    /// @brief Finds the tempo at a time.
    /// @param tick Time in ticks from the start of the score.
    /// @return Quarter notes per minute.
    int tempoAt(int tick) const;

    /// @brief Tells whether there are tempo marks in a range of measures.
    /// @param firstMeasure Index of the first measure.
    /// @param endMeasure   Index behind the last measure.
    /// @return True if there is at least one.
    bool hasTempoMark(std::size_t firstMeasure, std::size_t endMeasure) const;
};

/// @brief Removes changes of the time signature, key signature or clef that change nothing.
/// @param score The score.
void tidyChanges(Score& score);

/// @brief Writes the notes of a voice for another instrument. They keep their sound.
/// @param score  The score, for its bars and key signatures.
/// @param events The events of the voice.
/// @param from   The instrument that they are written for.
/// @param to     The instrument to write them for.
void rewriteNotes(const Score& score, std::vector<Event>& events, const InstrumentInfo& from,
                  const InstrumentInfo& to);

/// @brief Switches between concert pitch and what the players read. All notes keep their sound.
/// @param score The score.
/// @param isSet The new value of Score::isConcertPitch.
void setConcertPitch(Score& score, bool isSet);

/// @brief Several bars that share the bracket of an ending.
struct Ending
{
    int first = 0;                 ///< Index of the first measure.
    int last = 0;                  ///< Index of the last measure.
    Mark mark = Mark::FirstEnding; ///< Which ending it is.

    /// @brief Compares two endings.
    /// @param o The other ending.
    /// @return True if both are the same.
    bool operator==(const Ending& o) const
    {
        return first == o.first && last == o.last && mark == o.mark;
    }
};

/// @brief Finds the endings of repeats. A repeat that ends or starts divides them.
/// @param score The score.
/// @return The endings, ordered by their first measure.
std::vector<Ending> endingsOf(const Score& score);

/// @brief Finds the voices that are shown.
/// @param score The score.
/// @return Their indices; those of all voices if none is shown.
std::vector<int> shownVoices(const Score& score);

/// @brief Voices next to each other that one instrument plays, such as the staves of a piano.
struct Instrument
{
    std::size_t first = 0; ///< Index of the first voice.
    std::size_t last = 0;  ///< Index of the last voice.

    /// @brief Compares two instruments.
    /// @param o The other instrument.
    /// @return True if both have the same voices.
    bool operator==(const Instrument& o) const { return first == o.first && last == o.last; }
};

/// @brief Finds out which voices belong to the same instrument.
///
/// A voice without a name belongs to the one with a name above it. If no voice has a name, two
/// staves are taken for a piano, and more for different instruments. Voices that share a staff
/// always belong together.
/// @param voices All voices of the score, including hidden ones.
/// @return The instruments from top to bottom.
std::vector<Instrument> instrumentsOf(const std::vector<Voice>& voices);

/// @brief Names the voices that are shown, for the sheet of a part of them.
/// @param score The score.
/// @return Their names in UTF-8, shortened if there are many; empty if no voice is hidden.
std::string sheetName(const Score& score);

/// @brief Reduces a score to the voices that are shown.
///
/// If some are hidden, the subtitle gets another line with the names of the others.
/// @param score The score.
/// @return The rest of the score. It has all voices if none is shown.
Score sheetOf(const Score& score);

/// @brief Finds how an event is written, as it is divided at barlines.
/// @param score The score, for its bars.
/// @param start Start of the event in ticks from the start of the score.
/// @param value Its length.
/// @return The lengths of the symbols, which are tied if it is a note.
std::vector<NoteValue> writtenValues(const Score& score, int start, NoteValue value);

/// @brief Tells how a symbol gets along with the other voice on its staff.
enum class Side
{
    Alone, ///< It is written as if there were no other voice.
    Upper, ///< Its stem goes up, and rests are higher than usual.
    Lower  ///< Its stem goes down, and rests are lower than usual.
};

/// @brief One written symbol. An event crossing a barline becomes several tied parts.
struct Part
{
    int voice = 0;             ///< Index of the voice.
    std::size_t event = 0;     ///< Index of the event within the voice.
    int tick = 0;              ///< Start in ticks within the measure.
    NoteValue value;           ///< The length as written.
    bool continuation = false; ///< Not the first part of its event.
    bool isLast = false;       ///< The last part of its event.
    bool tiedToNext = false;   ///< Joined to the next part of its event by a tie.
    Triplet triplet{};         ///< The triplet it belongs to, if NoteValue::triplet is set.
    std::vector<std::optional<int>> accidentals; ///< Alteration to print, if any, by pitch.
    Side side = Side::Alone; ///< Whether it makes room for the other voice on its staff.

    /// @brief Whether it is a rest that is not printed, as the other voice on the staff already
    ///        shows enough. If its side is not Side::Alone, there is a free place to hint at it.
    bool isHidden = false;
};

/// @brief One measure with the symbols of all voices.
struct Measure
{
    std::vector<Part> parts; ///< Ordered by tick, then by voice.
    std::vector<int> ticks;  ///< Ticks filled so far, for each voice of the score.
    int missing = 0;         ///< For an upbeat, the ticks that a whole bar has before it.
    TimeSignature time{};    ///< Its time signature.
};

/// @brief Finds the notes to be joined by beams.
/// @param score   The score.
/// @param measure One of its measures.
/// @return Groups of at least two indices into Measure::parts, ordered by voice.
std::vector<std::vector<std::size_t>> beamGroups(const Score& score, const Measure& measure);

/// @brief Distributes all voices over measures.
///
/// Where two voices share a staff, a bar is divided between them if both have notes in it. The
/// rests of a voice that is silent for the whole bar are hidden, unless it has a name of its own:
/// then someone else sings or plays it, and has to know. Rests in common are written once.
/// @param score The score.
/// @return The measures. The last one has free space in every voice.
std::vector<Measure> buildMeasures(const Score& score);

/// @brief Finds the fingering to write above a note.
/// @param score The score.
/// @param voice Index of the voice.
/// @param event Index of the event.
/// @return See fingeringOf(). Empty if the voice shows none, and for rests, chords and notes that
///         are tied to the one before.
std::string fingeringAt(const Score& score, std::size_t voice, std::size_t event);
