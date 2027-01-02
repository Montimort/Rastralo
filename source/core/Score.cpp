#include "core/Score.h"

#include <algorithm>
#include <cstdlib>
#include <iterator>
#include <map>
#include <string>
#include <utility>

namespace
{
/// @brief Semitones above C, for the letters C to B.
constexpr int kLetterSemitones[7] = {0, 2, 4, 5, 7, 9, 11};

/// @brief Finds what applies at a place.
/// @tparam T A signature or clef.
/// @param first   What applies at the start of the score.
/// @param changes What applies later, by the place it starts at.
/// @param place   The place.
/// @return The last one that starts there or earlier.
template <class T>
T valueAt(const T& first, const std::map<int, T>& changes, int place)
{
    const auto next = changes.upper_bound(place);
    return next == changes.begin() ? first : std::prev(next)->second;
}

/// @brief Removes changes that change nothing.
/// @tparam T A signature or clef.
/// @param current What applies at the start of the score.
/// @param changes What applies later, by the place it starts at.
template <class T>
void removeRepeated(T current, std::map<int, T>& changes)
{
    for (auto change = changes.begin(); change != changes.end();)
    {
        if (change->first <= 0 || change->second == current)
        {
            change = changes.erase(change);
            continue;
        }
        current = change->second;
        ++change;
    }
}
} // namespace

const char* dynamicName(Dynamic dynamic)
{
    switch (dynamic)
    {
    case Dynamic::None: return "";
    case Dynamic::PPP: return "ppp";
    case Dynamic::PP: return "pp";
    case Dynamic::P: return "p";
    case Dynamic::MP: return "mp";
    case Dynamic::MF: return "mf";
    case Dynamic::F: return "f";
    case Dynamic::FF: return "ff";
    case Dynamic::FFF: return "fff";
    case Dynamic::FP: return "fp";
    case Dynamic::SFZ: return "sfz";
    }
    return "";
}

const char* markText(Mark mark)
{
    switch (mark)
    {
    case Mark::Segno:
    case Mark::Coda:
    case Mark::RepeatStart:
    case Mark::RepeatEnd: return "";
    case Mark::FirstEnding: return "1.";
    case Mark::SecondEnding: return "2.";
    case Mark::ToCoda: return "To Coda";
    case Mark::DalSegnoAlCoda: return "D.S. al Coda";
    case Mark::DaCapoAlCoda: return "D.C. al Coda";
    }
    return "";
}

int Pitch::midi() const
{
    return (octave() + 1) * 12 + kLetterSemitones[letter()] + alter;
}

Pitch Pitch::fromMidi(int midi, bool preferFlats)
{
    const int semitone = (midi % 12 + 12) % 12;
    const int base = (midi - semitone) / 12 - 1; // the octave
    for (int i = 0; i < 7; ++i)
        if (kLetterSemitones[i] == semitone)
            return {base * 7 + i, 0};

    // A black key: spell it from the white key on either side.
    Pitch pitch = fromMidi(preferFlats ? midi + 1 : midi - 1, preferFlats);
    pitch.alter = preferFlats ? -1 : 1;
    return pitch;
}

int KeySignature::alterOf(int step) const
{
    // Where the letters C to B come in F C G D A E B, the order in which sharps are added.
    constexpr int kOrder[] = {1, 3, 5, 0, 2, 4, 6};
    const int order = kOrder[Pitch{step, 0}.letter()];
    if (fifths > order)
        return 1;
    return -fifths > 6 - order ? -1 : 0; // flats come the other way round
}

Pitch KeySignature::spell(int midi, bool preferFlats) const
{
    const Pitch plain = Pitch::fromMidi(midi, preferFlats);
    for (int step = plain.step - 1; step <= plain.step + 1; ++step)
        if (const Pitch pitch{step, alterOf(step)}; pitch.midi() == midi)
            return pitch;
    return plain;
}

int KeySignature::semitonesUpTo(const KeySignature& o) const
{
    const int semitones = (o.fifths - fifths) * 7 % 12; // a fifth has 7
    return (semitones + 12) % 12;
}

KeySignature KeySignature::movedBy(int distance) const
{
    int moved = fifths + distance;
    while (moved > kMax)
        moved -= 12;
    while (moved < -kMax)
        moved += 12;
    return {moved};
}

Pitch movedPitch(const Pitch& pitch, int semitones, KeySignature from, KeySignature to)
{
    // A fifth has four steps, and seven steps are an octave. Of the distances in steps that this
    // allows, the right one is the closest to the distance in semitones.
    int steps = (to.fifths - from.fifths) * 4 % 7;
    while (12 * steps - 7 * semitones > 42)
        steps -= 7;
    while (12 * steps - 7 * semitones < -42)
        steps += 7;
    const int midi = pitch.midi() + semitones;
    Pitch moved{pitch.step + steps, 0};
    moved.alter = midi - moved.midi();
    return std::abs(moved.alter) <= 1 ? moved : to.spell(midi, moved.alter < 0);
}

std::string Pitch::name() const
{
    std::string text(1, "CDEFGAB"[letter()]);
    if (alter != 0)
        text += alter > 0 ? "\xe2\x99\xaf" : "\xe2\x99\xad"; // sharp or flat sign
    return text + std::to_string(octave());
}

int NoteValue::ticks() const
{
    // Multiplied first, as a 128th is no whole number of ticks outside of triplets.
    return kTicksPerWhole * (dotted ? 3 : 2) * (triplet != 0 ? 2 : 3) / (6 * denominator);
}

NoteValue largestValueWithin(int ticks, int triplet)
{
    for (int denominator = 1; denominator <= 32; denominator *= 2)
        for (bool dotted : {true, false})
        {
            const NoteValue value{denominator, dotted, triplet};
            if (value.ticks() <= ticks)
                return value;
        }
    return {triplet != 0 && ticks < 2 ? 128 : 64, false, triplet};
}

std::vector<Triplet> tripletsOf(const std::vector<Event>& events)
{
    std::vector<Triplet> triplets;
    for (std::size_t i = 0; i < events.size(); ++i)
    {
        const int unit = events[i].value.triplet;
        if (unit == 0)
            continue;
        Triplet triplet{i, i, unit};
        int ticks = events[i].value.ticks();
        while (ticks < tripletTicks(unit) && i + 1 < events.size()
               && events[i + 1].value.triplet == unit)
            ticks += events[++i].value.ticks();
        triplet.last = i;
        triplets.push_back(triplet);
    }
    return triplets;
}

std::optional<Triplet> tripletAt(const std::vector<Event>& events, std::size_t event)
{
    if (event >= events.size() || events[event].value.triplet == 0)
        return std::nullopt;
    for (const Triplet& triplet : tripletsOf(events))
        if (event <= triplet.last)
            return triplet;
    return std::nullopt;
}

std::vector<Event> tripletRests(int start, int end, int unit)
{
    std::vector<Event> rests;
    if (unit <= 0)
        return rests; // only a precaution
    while (start < end)
    {
        // The longest value up to one of the three parts that starts on a multiple of itself.
        NoteValue value{unit, false, unit};
        while (value.denominator < 128
               && (value.ticks() > end - start || start % value.ticks() != 0))
            value.denominator *= 2;
        rests.push_back({{}, value});
        start += value.ticks();
    }
    return rests;
}

int Score::duration() const
{
    int longest = 0;
    for (const Voice& voice : voices)
    {
        int length = 0;
        for (const Event& event : voice.events)
            length += event.value.ticks();
        longest = std::max(longest, length);
    }
    return longest;
}

const std::vector<InstrumentInfo>& allInstruments()
{
    using Kind = InstrumentKind;
    static const std::vector<InstrumentInfo> instruments{
        {Kind::AsWritten, "Sounds as written", 0, ""},
        {Kind::TrumpetBFlat, "Trumpet in B♭", -2, "brass.trumpet.bflat"},
        {Kind::CornetBFlat, "Cornet in B♭", -2, "brass.cornet"},
        {Kind::FlugelhornBFlat, "Flugelhorn in B♭", -2, "brass.flugelhorn"},
        {Kind::HornF, "Horn in F", -7, "brass.french-horn"},
        {Kind::ClarinetBFlat, "Clarinet in B♭", -2, "wind.reed.clarinet.bflat"},
        {Kind::ClarinetA, "Clarinet in A", -3, "wind.reed.clarinet.a"},
        {Kind::SopranoSaxophone, "Soprano saxophone", -2, "wind.reed.saxophone.soprano"},
        {Kind::AltoSaxophone, "Alto saxophone", -9, "wind.reed.saxophone.alto"},
        {Kind::TenorSaxophone, "Tenor saxophone", -14, "wind.reed.saxophone.tenor"},
        {Kind::BaritoneSaxophone, "Baritone saxophone", -21, "wind.reed.saxophone.baritone"},
        {Kind::Piccolo, "Piccolo", 12, "wind.flutes.flute.piccolo"},
        {Kind::Guitar, "Guitar", -12, "pluck.guitar"},
        {Kind::DoubleBass, "Double bass", -12, "strings.contrabass"},
        {Kind::OtherOctaveAbove, "Other, sounds an octave higher", 12, ""},
        {Kind::OtherD, "Other in D, sounds higher", 2, ""},
        {Kind::OtherEFlatAbove, "Other in E♭, sounds higher", 3, ""},
        {Kind::OtherBFlat, "Other in B♭", -2, ""},
        {Kind::OtherA, "Other in A", -3, ""},
        {Kind::OtherG, "Other in G", -5, ""},
        {Kind::OtherF, "Other in F", -7, ""},
        {Kind::OtherEFlat, "Other in E♭", -9, ""},
        {Kind::OtherOctaveBelow, "Other, sounds an octave lower", -12, ""},
        {Kind::OtherBFlatBelow, "Other in B♭, an octave lower", -14, ""}};
    return instruments;
}

const InstrumentInfo& infoOf(InstrumentKind kind)
{
    return allInstruments()[static_cast<std::size_t>(kind)];
}

bool hasFingerings(InstrumentKind kind)
{
    return kind == InstrumentKind::TrumpetBFlat || kind == InstrumentKind::CornetBFlat
           || kind == InstrumentKind::FlugelhornBFlat;
}

std::string fingeringOf(InstrumentKind kind, int written)
{
    constexpr int kLowest = 54; // F sharp 3
    static const std::vector<const char*> fingerings{
        "1 2 3", "1 3", "2 3", "1 2", "1", "2",                                  // to B3
        "0", "1 2 3", "1 3", "2 3", "1 2", "1", "2", "0", "2 3", "1 2", "1", "2", // to B4
        "0", "1 2", "1", "2", "0", "1", "2", "0", "2 3", "1 2", "1", "2",         // to B5
        "0"};
    const int index = written - kLowest;
    if (!hasFingerings(kind) || index < 0 || index >= static_cast<int>(fingerings.size()))
        return {};
    return fingerings[static_cast<std::size_t>(index)];
}

KeySignature InstrumentInfo::writtenKey(KeySignature concert) const
{
    // Seven fifths up are a semitone, apart from octaves. Of the distances that lead to the same
    // notes, the shortest one has the fewest sharps or flats.
    int distance = -semitones * 7 % 12;
    if (distance > 6)
        distance -= 12;
    else if (distance < -6)
        distance += 12;
    return concert.movedBy(distance);
}

KeySignature InstrumentInfo::concertKey(KeySignature written) const
{
    return InstrumentInfo{kind, name, -semitones, sound}.writtenKey(written);
}

void changePitches(std::vector<Event>& events,
                   const std::function<std::optional<Pitch>(const Pitch&, int)>& change)
{
    std::vector<std::pair<Pitch, Pitch>> held; // tied to the event, before and after the change
    int time = 0;
    for (Event& event : events)
    {
        std::vector<std::pair<Pitch, Pitch>> next;
        std::vector<Pitch> ties;
        for (Pitch& pitch : event.pitches)
        {
            const bool isTied =
                std::find(event.ties.begin(), event.ties.end(), pitch) != event.ties.end();
            if (std::optional<Pitch> changed = change(pitch, time))
            {
                for (const auto& [before, after] : held)
                    if (before == pitch)
                        changed = after;
                if (isTied)
                    next.emplace_back(pitch, *changed);
                pitch = *changed;
            }
            if (isTied)
                ties.push_back(pitch);
        }
        std::sort(event.pitches.begin(), event.pitches.end());
        std::sort(ties.begin(), ties.end());
        event.ties = std::move(ties);
        held = std::move(next);
        time += event.value.ticks();
    }
}

Pitch writtenFor(const Pitch& pitch, const InstrumentInfo& from, const InstrumentInfo& to,
                 KeySignature concert)
{
    if (from.semitones == to.semitones)
        return pitch;
    return movedPitch(pitch, from.semitones - to.semitones, from.writtenKey(concert),
                      to.writtenKey(concert));
}

void rewriteNotes(const Score& score, std::vector<Event>& events, const InstrumentInfo& from,
                  const InstrumentInfo& to)
{
    if (from.semitones != to.semitones)
        changePitches(events, [&](const Pitch& pitch, int time) {
            return writtenFor(pitch, from, to, score.keyAt(score.measureAt(time)));
        });
}

void setConcertPitch(Score& score, bool isSet)
{
    std::vector<const InstrumentInfo*> before;
    for (std::size_t v = 0; v < score.voices.size(); ++v)
        before.push_back(&score.transpositionOf(v));
    score.isConcertPitch = isSet;
    for (std::size_t v = 0; v < score.voices.size(); ++v)
        rewriteNotes(score, score.voices[v].events, *before[v], score.transpositionOf(v));
}

Clef Voice::clefAt(int tick) const
{
    return valueAt(clef, clefChanges, tick);
}

TimeSignature Score::timeAt(int measure) const
{
    return valueAt(time, timeChanges, measure);
}

KeySignature Score::keyAt(int measure) const
{
    return valueAt(key, keyChanges, measure);
}

KeySignature Score::voiceKeyAt(std::size_t voice, int measure) const
{
    return transpositionOf(voice).writtenKey(keyAt(measure));
}

const InstrumentInfo& Score::transpositionOf(std::size_t voice) const
{
    return infoOf(isConcertPitch ? InstrumentKind::AsWritten : voices[voice].entry.instrument);
}

bool Score::hasSignatureChange(int measure) const
{
    return timeChanges.count(measure) > 0 || keyChanges.count(measure) > 0;
}

bool Score::hasClefChange(int start, int end) const
{
    return std::any_of(voices.begin(), voices.end(), [&](const Voice& voice) {
        const auto change = voice.clefChanges.lower_bound(start);
        return change != voice.clefChanges.end() && change->first < end;
    });
}

int Score::measureStart(int measure) const
{
    if (measure <= 0)
        return 0;
    int start = -missingTicks();
    int from = 0; // the first measure with the current time signature
    int length = time.ticks();
    for (const auto& [first, changed] : timeChanges)
    {
        if (first >= measure)
            break;
        start += (first - from) * length;
        from = first;
        length = changed.ticks();
    }
    return start + (measure - from) * length;
}

int Score::measureLength(int measure) const
{
    return timeAt(measure).ticks() - (measure == 0 ? missingTicks() : 0);
}

int Score::measureAt(int tick) const
{
    int left = tick + missingTicks(); // from the first measure with the current time signature
    int from = 0;
    int length = time.ticks();
    for (const auto& [first, changed] : timeChanges)
    {
        const int span = (first - from) * length;
        if (left < span)
            break;
        left -= span;
        from = first;
        length = changed.ticks();
    }
    return from + left / length;
}

void tidyChanges(Score& score)
{
    removeRepeated(score.time, score.timeChanges);
    removeRepeated(score.key, score.keyChanges);
    for (Voice& voice : score.voices)
        removeRepeated(voice.clef, voice.clefChanges);
}

int Score::tempoAt(int tick) const
{
    const auto next = tempos.upper_bound(tick);
    return next == tempos.begin() ? kDefaultTempo : std::prev(next)->second;
}

bool Score::hasTempoMark(std::size_t firstMeasure, std::size_t endMeasure) const
{
    const auto mark = tempos.lower_bound(measureStart(static_cast<int>(firstMeasure)));
    return mark != tempos.end() && mark->first < measureStart(static_cast<int>(endMeasure));
}

std::vector<Ending> endingsOf(const Score& score)
{
    std::vector<Ending> endings;
    for (const auto& [measure, marks] : score.marks)
        for (const Mark mark : kEndings)
        {
            if (marks.count(mark) == 0)
                continue;
            const bool goesOn = !endings.empty() && endings.back().mark == mark
                                && endings.back().last == measure - 1
                                && marks.count(Mark::RepeatStart) == 0
                                && score.marks.at(measure - 1).count(Mark::RepeatEnd) == 0;
            if (goesOn)
                endings.back().last = measure;
            else
                endings.push_back({measure, measure, mark});
        }
    return endings;
}

std::vector<int> shownVoices(const Score& score)
{
    std::vector<int> all, shown;
    for (const Voice& voice : score.voices)
    {
        const int index = static_cast<int>(all.size());
        all.push_back(index);
        if (voice.entry.isShown)
            shown.push_back(index);
    }
    return shown.empty() ? all : shown;
}

std::vector<int> stavesOf(const std::vector<VoiceEntry>& entries)
{
    std::vector<int> staves;
    staves.reserve(entries.size());
    for (const VoiceEntry& entry : entries)
        staves.push_back(staves.empty() ? 0 : staves.back() + (entry.sharesStaff ? 0 : 1));
    return staves;
}

void tidyStaves(std::vector<VoiceEntry>& entries)
{
    bool isFree = false; // whether the staff above has room
    InstrumentKind above = InstrumentKind::AsWritten;
    for (VoiceEntry& entry : entries)
    {
        entry.sharesStaff = entry.sharesStaff && isFree;
        if (entry.sharesStaff)
            entry.instrument = above;
        isFree = !entry.sharesStaff;
        above = entry.instrument;
    }
}

void tidyStaves(std::vector<Voice>& voices)
{
    std::vector<VoiceEntry> entries = entriesOf(voices);
    tidyStaves(entries);
    for (std::size_t v = 0; v < voices.size(); ++v)
    {
        voices[v].entry = entries[v];
        if (entries[v].sharesStaff)
        {
            voices[v].clef = voices[v - 1].clef;
            voices[v].clefChanges = voices[v - 1].clefChanges;
        }
    }
}

std::vector<VoiceEntry> entriesOf(const std::vector<Voice>& voices)
{
    std::vector<VoiceEntry> entries;
    entries.reserve(voices.size());
    for (const Voice& voice : voices)
        entries.push_back(voice.entry);
    return entries;
}

std::vector<VoiceEntry> rearranged(const std::vector<VoiceEntry>& entries,
                                   const std::vector<int>& order)
{
    const std::vector<int> staves = stavesOf(entries);
    std::vector<VoiceEntry> result;
    int above = -1; // the staff that the previous voice was on
    for (const int from : order)
    {
        const auto index = static_cast<std::size_t>(from);
        result.push_back(entries[index]);
        result.back().sharesStaff = staves[index] == above;
        above = staves[index];
    }
    return result;
}

std::vector<Instrument> instrumentsOf(const std::vector<Voice>& voices)
{
    const bool hasNames = std::any_of(voices.begin(), voices.end(),
                                      [](const Voice& voice) { return !voice.entry.name.empty(); });
    const auto staves = std::count_if(voices.begin(), voices.end(), [](const Voice& voice) {
        return !voice.entry.sharesStaff;
    });
    if (!hasNames && staves == 2)
        return {{0, voices.size() - 1}};
    std::vector<Instrument> instruments;
    bool isBelowName = false;
    for (std::size_t v = 0; v < voices.size(); ++v)
    {
        const bool hasName = !voices[v].entry.name.empty();
        if (v > 0 && (voices[v].entry.sharesStaff || (isBelowName && !hasName)))
            instruments.back().last = v;
        else
            instruments.push_back({v, v});
        isBelowName = isBelowName || hasName;
    }
    return instruments;
}

std::string sheetName(const Score& score)
{
    std::vector<std::string> names;
    for (const int v : shownVoices(score))
    {
        const std::string& name = score.voices[v].entry.name;
        names.push_back(name.empty() ? "Voice " + std::to_string(v + 1) : name);
    }
    if (names.size() == score.voices.size())
        return {};

    constexpr std::size_t most = 4;
    const std::size_t written = names.size() > most ? most - 1 : names.size();
    std::string result;
    for (std::size_t i = 0; i < written; ++i)
        result += (i > 0 ? ", " : "") + names[i];
    if (written < names.size())
        result += " and " + std::to_string(names.size() - written) + " more";
    return result;
}

Score sheetOf(const Score& score)
{
    Score sheet;
    sheet.heading = score.heading;
    sheet.paper = score.paper;
    sheet.time = score.time;
    sheet.key = score.key;
    sheet.timeChanges = score.timeChanges;
    sheet.keyChanges = score.keyChanges;
    sheet.upbeat = score.upbeat;
    sheet.joinsRests = score.joinsRests;
    sheet.isConcertPitch = score.isConcertPitch;
    sheet.marks = score.marks;
    sheet.markTexts = score.markTexts;
    sheet.tempos = score.tempos;
    sheet.voices.clear();
    int above = -1; // the previous voice that is shown
    for (const int v : shownVoices(score))
    {
        sheet.voices.push_back(score.voices[v]);
        // Without the one above, it has the staff for itself.
        VoiceEntry& entry = sheet.voices.back().entry;
        entry.sharesStaff = entry.sharesStaff && above == v - 1;
        above = v;
    }
    if (const std::string name = sheetName(score); !name.empty())
        sheet.heading.subtitle += (sheet.heading.subtitle.empty() ? "" : "\n") + name;
    return sheet;
}

namespace
{
/// @brief Finds the next slur, with the rests at its ends.
/// @param events The events of the voice.
/// @param from   Index of the event to start with.
/// @return The slur, or nothing if there is no further one.
std::optional<Slur> nextSlur(const std::vector<Event>& events, std::size_t from)
{
    while (from + 1 < events.size() && !events[from].isSlurred)
        ++from;
    if (from + 1 >= events.size())
        return std::nullopt;
    std::size_t last = from + 1;
    while (last + 1 < events.size() && events[last].isSlurred && !events[last].startsSlur)
        ++last;
    return Slur{from, last};
}

/// @brief Tells whether a chord contains a pitch.
/// @param pitches The pitches of the chord.
/// @param pitch   The pitch.
/// @return True if it is there, written in the same way.
bool contains(const std::vector<Pitch>& pitches, const Pitch& pitch)
{
    return std::find(pitches.begin(), pitches.end(), pitch) != pitches.end();
}
} // namespace

std::vector<Slur> slursOf(const std::vector<Event>& events)
{
    std::vector<Slur> slurs;
    std::size_t from = 0;
    while (const auto found = nextSlur(events, from))
    {
        from = found->last;
        Slur slur = *found;
        while (slur.first < slur.last && events[slur.first].isRest())
            ++slur.first;
        while (slur.first < slur.last && events[slur.last].isRest())
            --slur.last;
        if (slur.first < slur.last)
            slurs.push_back(slur);
    }
    return slurs;
}

void removeSlurs(std::vector<Event>& events, const Slur& range)
{
    std::size_t from = 0;
    while (const auto slur = nextSlur(events, from))
    {
        from = slur->last;
        if (slur->first >= range.last || slur->last <= range.first)
            continue;
        for (std::size_t i = slur->first; i < slur->last; ++i)
        {
            events[i].isSlurred = false;
            events[i].startsSlur = false;
        }
    }
}

void addSlur(std::vector<Event>& events, const Slur& slur)
{
    if (slur.first >= slur.last || slur.last >= events.size())
        return;
    removeSlurs(events, slur);
    for (std::size_t i = slur.first; i < slur.last; ++i)
        events[i].isSlurred = true;
    events[slur.first].startsSlur = true;
    events[slur.last].startsSlur = events[slur.last].isSlurred; // the next one stays apart
}

std::vector<Pitch> commonPitches(const std::vector<Event>& events, std::size_t event)
{
    std::vector<Pitch> common;
    if (event + 1 < events.size())
        for (const Pitch& pitch : events[event].pitches)
            if (contains(events[event + 1].pitches, pitch))
                common.push_back(pitch);
    return common;
}

bool isTiedFromPrevious(const std::vector<Event>& events, std::size_t event, const Pitch& pitch)
{
    return event > 0 && contains(events[event - 1].ties, pitch);
}

bool isSung(const std::vector<Event>& events, std::size_t event)
{
    const std::vector<Pitch>& pitches = events[event].pitches;
    return std::any_of(pitches.begin(), pitches.end(), [&](const Pitch& pitch) {
        return !isTiedFromPrevious(events, event, pitch);
    });
}

bool excludeEachOther(Articulation a, Articulation b)
{
    const auto are = [&](Articulation first, Articulation second) {
        return (a == first && b == second) || (a == second && b == first);
    };
    return are(Articulation::Staccato, Articulation::Staccatissimo)
           || are(Articulation::Staccatissimo, Articulation::Tenuto)
           || are(Articulation::Accent, Articulation::Marcato);
}

void tidyJoins(std::vector<Event>& events)
{
    for (std::size_t i = 0; i < events.size(); ++i)
    {
        Event& event = events[i];
        if (!event.ties.empty())
        {
            std::vector<Pitch> kept = commonPitches(events, i);
            kept.erase(std::remove_if(kept.begin(), kept.end(),
                                      [&](const Pitch& p) { return !contains(event.ties, p); }),
                       kept.end());
            event.ties = std::move(kept);
        }
        if (event.isRest())
            event.articulations.clear();
        if (!event.lyrics.empty() && !isSung(events, i))
            event.lyrics.clear();
        event.isSlurred = event.isSlurred && i + 1 < events.size();
        event.startsSlur = event.startsSlur && event.isSlurred;
    }
}

std::vector<NoteValue> writtenValues(const Score& score, int start, NoteValue value)
{
    std::vector<NoteValue> values;
    int remaining = value.ticks();
    while (remaining > 0)
    {
        const int available = score.measureStart(score.measureAt(start) + 1) - start;
        values.push_back(values.empty() && remaining <= available
                             ? value
                             : largestValueWithin(std::min(remaining, available),
                                                  value.triplet));
        remaining -= values.back().ticks();
        start += values.back().ticks();
    }
    return values;
}

namespace
{
/// @brief Divides a bar between two voices that share a staff.
/// @param score   The score.
/// @param measure The bar with its symbols in order, which is changed.
/// @param lower   Index of the lower voice. The upper one is before it.
void divideStaff(const Score& score, Measure& measure, int lower)
{
    std::vector<Part*> parts[2]; // of the upper and the lower voice
    for (Part& part : measure.parts)
        if (part.voice == lower || part.voice == lower - 1)
            parts[part.voice == lower ? 1 : 0].push_back(&part);
    if (parts[0].empty() || parts[1].empty())
        return;

    const auto eventOf = [&](const Part* part) -> const Event& {
        return score.voices[static_cast<std::size_t>(part->voice)].events[part->event];
    };
    const auto isSilent = [&](const std::vector<Part*>& voice) {
        return std::all_of(voice.begin(), voice.end(), [&](const Part* part) {
            const Event& event = eventOf(part);
            return event.isRest() && !event.hasFermata && event.text.empty()
                   && event.dynamic == Dynamic::None && event.hairpin == Hairpin::None;
        });
    };
    const auto set = [](const std::vector<Part*>& voice, Side side, bool isHidden) {
        for (Part* part : voice)
        {
            part->side = side;
            part->isHidden = isHidden;
        }
    };
    const bool upperIsSilent = isSilent(parts[0]);
    const bool lowerIsSilent = isSilent(parts[1]);
    if (score.voices[static_cast<std::size_t>(lower)].entry.name.empty()
        && (upperIsSilent || lowerIsSilent))
    {
        // One player does not need the rests of a voice that is not there.
        if (upperIsSilent && lowerIsSilent)
            set(parts[1], Side::Alone, true);
        else if (lowerIsSilent)
            set(parts[1], Side::Lower, true);
        else
            set(parts[0], Side::Upper, true);
        return;
    }

    set(parts[0], Side::Upper, false);
    set(parts[1], Side::Lower, false);
    for (Part* upper : parts[0])
        for (Part* part : parts[1])
            if (upper->tick == part->tick && upper->value == part->value
                && eventOf(upper).isRest() && eventOf(part).isRest())
            {
                upper->side = part->side = Side::Alone;
                part->isHidden = true;
            }
}

/// @brief Adds the accidentals that are needed because of the other voice on the same staff.
///
/// Those of a voice by itself are there already. They are repeated in the other voice.
/// @param score   The score.
/// @param measure The bar with its symbols in order, which is changed.
/// @param key     The key signature of the staff in this bar.
/// @param lower   Index of the lower voice. The upper one is before it.
void addSharedAccidentals(const Score& score, Measure& measure, KeySignature key, int lower)
{
    std::map<int, int> alterations; // on the staff, by step
    for (Part& part : measure.parts)
    {
        if ((part.voice != lower && part.voice != lower - 1) || part.continuation)
            continue;
        const std::vector<Event>& events =
            score.voices[static_cast<std::size_t>(part.voice)].events;
        const std::vector<Pitch>& pitches = events[part.event].pitches;
        for (std::size_t p = 0; p < pitches.size(); ++p)
        {
            const Pitch& pitch = pitches[p];
            if (isTiedFromPrevious(events, part.event, pitch))
                continue;
            int& current =
                alterations.try_emplace(pitch.step, key.alterOf(pitch.step)).first->second;
            if (current != pitch.alter)
                part.accidentals[p] = pitch.alter;
            current = pitch.alter;
        }
    }
}
} // namespace

std::vector<Measure> buildMeasures(const Score& score)
{
    const Measure empty{{}, std::vector<int>(score.voices.size())};
    std::vector<Measure> measures{empty};
    measures.front().missing = score.missingTicks();

    for (std::size_t voice = 0; voice < score.voices.size(); ++voice)
    {
        const std::vector<Event>& events = score.voices[voice].events;
        const std::vector<Triplet> triplets = tripletsOf(events);
        auto triplet = triplets.begin(); // the current or next one
        std::map<int, int> alterations; // in the current measure, by step, if there were any
        KeySignature key = score.voiceKeyAt(voice, 0); // of the current measure
        std::size_t m = 0;
        int time = 0;
        for (std::size_t i = 0; i < events.size(); ++i)
        {
            const Event& event = events[i];
            if (triplet != triplets.end() && triplet->last < i)
                ++triplet;
            int remaining = event.value.ticks();
            bool first = true;
            for (const NoteValue& value : writtenValues(score, time, event.value))
            {
                int& filled = measures[m].ticks[voice];
                const int capacity = score.measureLength(static_cast<int>(m));

                Part part;
                part.voice = static_cast<int>(voice);
                part.event = i;
                part.tick = filled;
                part.value = value;
                part.continuation = !first;
                if (event.value.triplet != 0)
                    part.triplet = *triplet;
                part.accidentals.resize(event.pitches.size());
                remaining -= part.value.ticks();
                part.isLast = remaining == 0;
                part.tiedToNext = remaining > 0 && !event.isRest();

                // Tied notes do not repeat the accidental.
                for (std::size_t p = 0; first && p < event.pitches.size(); ++p)
                {
                    const Pitch& pitch = event.pitches[p];
                    if (isTiedFromPrevious(events, i, pitch))
                        continue;
                    int& current =
                        alterations.try_emplace(pitch.step, key.alterOf(pitch.step))
                            .first->second;
                    if (current != pitch.alter)
                    {
                        part.accidentals[p] = pitch.alter;
                        current = pitch.alter;
                    }
                }
                first = false;

                filled += part.value.ticks();
                const bool full = filled >= capacity;
                measures[m].parts.push_back(std::move(part));
                if (full)
                {
                    alterations.clear();
                    if (++m == measures.size())
                        measures.push_back(empty);
                    key = score.voiceKeyAt(voice, static_cast<int>(m));
                }
            }
            time += event.value.ticks();
        }
    }

    for (std::size_t m = 0; m < measures.size(); ++m)
        measures[m].time = score.timeAt(static_cast<int>(m));
    for (Measure& measure : measures)
        std::stable_sort(measure.parts.begin(), measure.parts.end(),
                         [](const Part& a, const Part& b) { return a.tick < b.tick; });
    for (std::size_t voice = 1; voice < score.voices.size(); ++voice)
        if (score.voices[voice].entry.sharesStaff)
            for (std::size_t m = 0; m < measures.size(); ++m)
            {
                divideStaff(score, measures[m], static_cast<int>(voice));
                addSharedAccidentals(score, measures[m],
                                     score.voiceKeyAt(voice, static_cast<int>(m)),
                                     static_cast<int>(voice));
            }
    return measures;
}

namespace
{
/// @brief Finds the notes of a voice to be joined by beams.
/// @param score   The score.
/// @param measure One of its measures.
/// @param voice   Index of the voice.
/// @param indices Indices of the symbols of this voice in Measure::parts.
/// @return Groups of at least two of the indices.
std::vector<std::vector<std::size_t>> beamGroupsOf(const Score& score, const Measure& measure,
                                                   std::size_t voice,
                                                   const std::vector<std::size_t>& indices)
{
    const TimeSignature time = measure.time;
    const bool compound = time.beatUnit == 8 && time.beats % 3 == 0;
    const int beat = compound ? 3 * kTicksPerWhole / 8 : kTicksPerWhole / 4;

    // The beats of an upbeat count as if the bar were whole.
    const auto tickOf = [&](std::size_t i) { return measure.missing + measure.parts[i].tick; };

    // Notes with flags that follow each other within a beat
    std::vector<std::vector<std::size_t>> groups;
    int previousEnd = -1;
    for (const std::size_t i : indices)
    {
        const Part& part = measure.parts[i];
        const bool flagged =
            part.value.denominator >= 8 && !score.voices[voice].events[part.event].isRest();
        if (!flagged)
        {
            previousEnd = -1;
            continue;
        }
        const int tick = tickOf(i);
        // Each triplet has a beam of its own.
        const auto tripletOf = [&](std::size_t p) {
            const Triplet& triplet = measure.parts[p].triplet;
            return std::pair(triplet.unit, triplet.first);
        };
        const bool joins = tick == previousEnd && tick % beat != 0
                           && tripletOf(i) == tripletOf(groups.back().back())
                           && tick / beat == tickOf(groups.back().back()) / beat;
        if (joins)
            groups.back().push_back(i);
        else
            groups.push_back({i});
        previousEnd = tick + part.value.ticks();
    }

    // Four plain eighths in half a bar of 2/4 or 4/4 are written as one group.
    if (time.beatUnit == 4 && time.beats % 2 == 0)
    {
        const auto isPairAt = [&](const std::vector<std::size_t>& group, int tick) {
            return group.size() == 2 && tickOf(group[0]) == tick
                   && measure.parts[group[0]].value == NoteValue{8, false}
                   && measure.parts[group[1]].value == NoteValue{8, false};
        };
        for (std::size_t g = 0; g + 1 < groups.size(); ++g)
        {
            const int tick = tickOf(groups[g][0]);
            if (tick % (2 * beat) == 0 && isPairAt(groups[g], tick)
                && isPairAt(groups[g + 1], tick + beat))
            {
                groups[g].insert(groups[g].end(), groups[g + 1].begin(), groups[g + 1].end());
                groups.erase(groups.begin() + static_cast<std::ptrdiff_t>(g) + 1);
            }
        }
    }

    groups.erase(std::remove_if(groups.begin(), groups.end(),
                                [](const auto& group) { return group.size() < 2; }),
                 groups.end());
    return groups;
}
} // namespace

std::vector<std::vector<std::size_t>> beamGroups(const Score& score, const Measure& measure)
{
    std::vector<std::vector<std::size_t>> byVoice(score.voices.size());
    for (std::size_t i = 0; i < measure.parts.size(); ++i)
        byVoice[measure.parts[i].voice].push_back(i);

    std::vector<std::vector<std::size_t>> groups;
    for (std::size_t voice = 0; voice < byVoice.size(); ++voice)
        for (std::vector<std::size_t>& group :
             beamGroupsOf(score, measure, voice, byVoice[voice]))
            groups.push_back(std::move(group));
    return groups;
}

std::string fingeringAt(const Score& score, std::size_t voice, std::size_t event)
{
    const VoiceEntry& entry = score.voices[voice].entry;
    const std::vector<Event>& events = score.voices[voice].events;
    const std::vector<Pitch>& pitches = events[event].pitches;
    if (!entry.showsFingerings || pitches.size() != 1
        || isTiedFromPrevious(events, event, pitches.front()))
        return {};
    // In concert pitch, the player still reads another note than the one on the sheet.
    const int written = score.soundOf(voice, pitches.front()) - infoOf(entry.instrument).semitones;
    return fingeringOf(entry.instrument, written);
}
