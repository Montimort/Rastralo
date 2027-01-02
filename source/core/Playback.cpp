#include "core/Playback.h"

#include <algorithm>
#include <iterator>
#include <set>

namespace
{
/// @brief Translates a loudness marking.
/// @param dynamic The marking.
/// @return Strength from 0 to 1 of the note that has the marking.
float strengthOf(Dynamic dynamic)
{
    switch (dynamic)
    {
    case Dynamic::PPP: return 0.2f;
    case Dynamic::PP: return 0.3f;
    case Dynamic::P: return 0.42f;
    case Dynamic::MP: return 0.54f;
    case Dynamic::None:
    case Dynamic::MF: return kNormalStrength;
    case Dynamic::F: return 0.78f;
    case Dynamic::FF: return 0.9f;
    case Dynamic::FFF: return 1;
    case Dynamic::FP: return strengthOf(Dynamic::F);
    case Dynamic::SFZ: return strengthOf(Dynamic::FF);
    }
    return kNormalStrength;
}

/// @brief Finds out how loud the events of a voice are, following markings and hairpins.
/// @param events The events of the voice.
/// @return Strength from 0 to 1, one value per event.
std::vector<float> strengths(const std::vector<Event>& events)
{
    std::vector<float> result(events.size(), kNormalStrength);
    float level = kNormalStrength;
    std::size_t i = 0;
    while (i < events.size())
    {
        const Hairpin hairpin = events[i].hairpin;
        const Dynamic dynamic = events[i].dynamic;
        if (dynamic == Dynamic::FP) // loud, then soft at once
            level = strengthOf(Dynamic::P);
        else if (dynamic != Dynamic::None && dynamic != Dynamic::SFZ) // that is for one note
            level = strengthOf(dynamic);
        result[i] = dynamic == Dynamic::None ? level : strengthOf(dynamic);
        if (hairpin == Hairpin::None)
        {
            ++i;
            continue;
        }

        // Changes evenly up to the next marking, or by about one step without one.
        std::size_t end = i + 1;
        int length = events[i].value.ticks();
        while (end < events.size() && events[end].hairpin == hairpin
               && events[end].dynamic == Dynamic::None)
            length += events[end++].value.ticks();
        const bool louder = hairpin == Hairpin::Crescendo;
        float target = level + (louder ? 0.15f : -0.15f);
        if (end < events.size() && events[end].dynamic != Dynamic::None)
        {
            const float next = strengthOf(events[end].dynamic);
            if (louder ? next > level : next < level)
                target = next;
        }
        target = std::clamp(target, strengthOf(Dynamic::PPP), strengthOf(Dynamic::FFF));
        const float from = level;
        int time = 0;
        for (std::size_t k = i; k < end; ++k)
        {
            if (k > i)
                result[k] = from + (target - from) * static_cast<float>(time) / static_cast<float>(length);
            time += events[k].value.ticks();
        }
        level = target;
        i = end;
    }
    return result;
}

/// @brief Finds out in which order the parts of a score are played.
///
/// Repeats are played once more, but not again after "D.S. al Coda" or "D.C. al Coda", as usual.
/// Then, only the second ending is played.
/// @param score       The score.
/// @param startTick   Where to start, in ticks.
/// @param followJumps Whether to follow repeats, "D.S. al Coda" and "D.C. al Coda".
/// @return The sections in the order played; none if the start is behind the end.
std::vector<PlayedSection> sectionsOf(const Score& score, int startTick, bool followJumps)
{
    const int total = score.duration();
    if (startTick >= total)
        return {};

    const int measures = score.measureAt(total - 1) + 1;
    const auto has = [&](int measure, Mark mark) {
        const auto found = score.marks.find(measure);
        return found != score.marks.end() && found->second.count(mark) > 0;
    };
    // Without a sign for its start, a repeat goes back to the previous one, or the beginning.
    const auto repeatStart = [&](int end) {
        for (int m = end; m > 0; --m)
            if (has(m, Mark::RepeatStart) || has(m - 1, Mark::RepeatEnd))
                return m;
        return 0;
    };
    std::set<int> repeated; // the measures at whose end the music has gone back
    const std::vector<Ending> endings = endingsOf(score);
    // The measure to go on with after this one.
    enum { Before, ToCoda, Done } state = followJumps ? Before : Done;
    const auto next = [&](int measure) {
        if (state == ToCoda && has(measure, Mark::ToCoda))
        {
            for (int m = measure + 1; m < measures; ++m)
                if (has(m, Mark::Coda))
                {
                    state = Done;
                    return m;
                }
        }
        if (followJumps && state != ToCoda && has(measure, Mark::RepeatEnd)
            && repeated.insert(measure).second)
            return repeatStart(measure);
        if (state == Before && has(measure, Mark::DaCapoAlCoda))
        {
            state = ToCoda;
            return 0;
        }
        if (state == Before && has(measure, Mark::DalSegnoAlCoda))
        {
            for (int m = measure; m >= 0; --m)
                if (has(m, Mark::Segno))
                {
                    state = ToCoda;
                    return m;
                }
        }
        return measure + 1;
    };

    // Leaves out the first ending if its repeat is not going to be played again.
    const auto withoutEnding = [&](int measure) {
        for (const Ending& ending : endings)
            if (ending.mark == Mark::FirstEnding && ending.first == measure
                && has(ending.last, Mark::RepeatEnd)
                && (state == ToCoda || repeated.count(ending.last) > 0))
                measure = ending.last + 1;
        return measure;
    };

    std::vector<PlayedSection> result{{startTick, startTick, 0}};
    int measure = score.measureAt(startTick);
    while (measure < measures)
    {
        result.back().end = score.measureStart(measure + 1);
        const int following = withoutEnding(next(measure));
        if (following != measure + 1 && following < measures)
        {
            const PlayedSection& last = result.back();
            const int start = score.measureStart(following);
            result.push_back({start, start, last.offset + last.end - last.start});
        }
        measure = following;
    }
    return result;
}

/// @brief Finds how much of its length a note sounds.
/// @param event The note.
/// @return The share, 1 unless it is played short.
double soundingShare(const Event& event)
{
    const auto has = [&](Articulation a) { return event.articulations.count(a) > 0; };
    if (has(Articulation::Staccatissimo))
        return 0.25;
    if (has(Articulation::Staccato))
        return has(Articulation::Tenuto) ? 0.75 : 0.5;
    return 1;
}

/// @brief Finds how much louder than the others a note is.
/// @param event The note.
/// @return What to add to its strength.
float stressOf(const Event& event)
{
    const auto has = [&](Articulation a) { return event.articulations.count(a) > 0; };
    if (has(Articulation::Marcato))
        return 0.25f;
    if (has(Articulation::Accent))
        return 0.15f;
    return has(Articulation::Tenuto) ? 0.04f : 0.0f;
}

/// @brief Finds how long a note sounds, including those tied to it and the effect of slurs and
///        articulations.
/// @param events The events of the voice.
/// @param event  Index of the event with the note.
/// @param pitch  The note.
/// @param slurs  The slurs of the voice.
/// @return Length in ticks.
int soundingTicks(const std::vector<Event>& events, std::size_t event, const Pitch& pitch,
                  const std::vector<Slur>& slurs)
{
    int ticks = events[event].value.ticks();
    double share = soundingShare(events[event]);
    while (event + 1 < events.size() && isTiedFromPrevious(events, event + 1, pitch))
        ticks += events[++event].value.ticks();
    share = std::min(share, soundingShare(events[event])); // of the last one tied to it
    if (share < 1)
        return std::max(1, static_cast<int>(ticks * share));
    const bool isSlurred = std::any_of(slurs.begin(), slurs.end(), [&](const Slur& slur) {
        return event >= slur.first && event < slur.last;
    });
    if (!isSlurred || events[event + 1].isRest())
        return ticks;
    // A key that is pressed again has to go up first.
    const std::vector<Pitch>& next = events[event + 1].pitches;
    const bool isRepeated = std::any_of(next.begin(), next.end(), [&](const Pitch& other) {
        return other.midi() == pitch.midi();
    });
    return isRepeated ? ticks : ticks + kLegatoOverlap;
}
} // namespace

Playback planPlayback(const Score& score, int startTick, const PlaybackOptions& options)
{
    Playback playback;
    playback.sections = sectionsOf(score, startTick, options.jumps);
    std::vector<PlannedNote>& notes = playback.notes;
    for (int voice = 0; voice < static_cast<int>(score.voices.size()); ++voice)
    {
        if (!options.allVoices && !score.voices[voice].entry.isShown)
            continue;
        const std::vector<Event>& events = score.voices[voice].events;
        const std::vector<float> strength = strengths(events);
        const std::vector<Slur> slurs = slursOf(events);
        for (const PlayedSection& section : playback.sections)
        {
            int time = 0;
            for (std::size_t i = 0; i < events.size(); ++i)
            {
                const bool isFirst = i == 0 || time - events[i - 1].value.ticks() < section.start;
                if (time >= section.start && time < section.end)
                    for (const Pitch& pitch : events[i].pitches)
                    {
                        if (!isFirst && isTiedFromPrevious(events, i, pitch))
                            continue; // sounds already
                        const int end = time + soundingTicks(events, i, pitch, slurs);
                        notes.push_back({section.offset + time - section.start,
                                         std::min(end, section.end) - time,
                                         score.soundOf(static_cast<std::size_t>(voice), pitch), voice,
                                         options.loudness ? std::min(1.0f, strength[i] + stressOf(events[i]))
                                                          : kNormalStrength});
                    }
                time += events[i].value.ticks();
            }
        }
    }
    std::stable_sort(notes.begin(), notes.end(), [](const PlannedNote& a, const PlannedNote& b) {
        return a.start < b.start;
    });
    return playback;
}

std::optional<int> scoreTimeAt(const std::vector<PlayedSection>& sections, int time)
{
    const auto next = std::upper_bound(
        sections.begin(), sections.end(), time,
        [](int t, const PlayedSection& section) { return t < section.offset; });
    if (next == sections.begin())
        return std::nullopt;
    const PlayedSection& section = *std::prev(next);
    // The last notes may still sound after the end.
    return std::max(section.start, std::min(section.start + time - section.offset, section.end - 1));
}

namespace
{
/// @brief The time where all voices wait for a fermata, in ticks of the score.
struct Hold
{
    int start = 0; ///< When all of them have begun their last note.
    int end = 0;   ///< When the fermata ends.
    int extra = 0; ///< How many ticks longer it lasts.
};

/// @brief Finds the fermatas of a score.
/// @param score     The score.
/// @param allVoices Whether hidden voices are played, too.
/// @return Where to wait; these times may overlap.
std::vector<Hold> holdsOf(const Score& score, bool allVoices)
{
    std::vector<Hold> holds;
    std::vector<int> starts; // of all events
    for (const Voice& voice : score.voices)
    {
        if (!allVoices && !voice.entry.isShown)
            continue;
        int time = 0;
        for (const Event& event : voice.events)
        {
            const int end = time + event.value.ticks();
            starts.push_back(time);
            if (event.hasFermata)
                holds.push_back({time, end, 0});
            time = end;
        }
    }
    if (holds.empty())
        return holds;
    std::sort(starts.begin(), starts.end());
    for (Hold& hold : holds)
    {
        const int length = hold.end - hold.start;
        hold.start = *std::prev(std::lower_bound(starts.begin(), starts.end(), hold.end));
        // Twice as long, but not just a moment if another voice has short notes.
        hold.extra = std::max(hold.end - hold.start, std::min(length, kTicksPerWhole / 4));
    }
    return holds;
}
} // namespace

std::vector<TempoChange> planTempos(const Score& score, const std::vector<PlayedSection>& sections,
                                    bool allVoices)
{
    const std::vector<Hold> holds = holdsOf(score, allVoices);
    const auto tempoAt = [&](int time) {
        const int written = score.tempoAt(time);
        int tempo = written;
        for (const Hold& hold : holds)
            if (time >= hold.start && time < hold.end)
            {
                const int length = hold.end - hold.start;
                tempo = std::min(tempo, std::max(1, written * length / (length + hold.extra)));
            }
        return tempo;
    };

    std::vector<TempoChange> result;
    for (const PlayedSection& section : sections)
    {
        std::set<int> times{section.start};
        for (const auto& [time, tempo] : score.tempos)
            times.insert(time);
        for (const Hold& hold : holds)
            times.insert({hold.start, hold.end});
        for (auto time = times.lower_bound(section.start);
             time != times.end() && (*time < section.end || *time == section.start); ++time)
            result.push_back({section.offset + *time - section.start, tempoAt(*time)});
    }
    return result;
}
