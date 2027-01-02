#include "core/Editor.h"

#include "core/Lyrics.h"

#include <algorithm>
#include <cstdlib>
#include <functional>
#include <iterator>
#include <map>
#include <numeric>
#include <utility>

namespace
{
constexpr int kLowestKey = 21;   ///< MIDI number of the lowest key of a piano.
constexpr int kHighestKey = 108; ///< MIDI number of the highest key of a piano.

/// @brief Tells whether a piano has a key.
/// @param midi MIDI number of the key.
/// @return True if it is between the lowest and the highest one.
constexpr bool isOnPiano(int midi)
{
    return midi >= kLowestKey && midi <= kHighestKey;
}

/// @brief Lets an event take over the text and fermata of rests that it replaces.
/// @param event Receives them, unless it has a text already.
/// @param first The first rest.
/// @param last  Behind the last rest.
void takeAnnotations(Event& event, std::vector<Event>::const_iterator first,
                     std::vector<Event>::const_iterator last)
{
    for (; first != last; ++first)
    {
        event.hasFermata = event.hasFermata || first->hasFermata;
        if (event.text.empty())
            event.text = first->text;
    }
}

/// @brief Tells whether a triplet has no notes.
/// @param events  The events of the voice.
/// @param triplet The triplet.
/// @return True if there are only rests.
bool isSilent(const std::vector<Event>& events, const Triplet& triplet)
{
    for (std::size_t i = triplet.first; i <= triplet.last; ++i)
        if (!events[i].isRest())
            return false;
    return true;
}

/// @brief Turns a triplet into a single rest of the same length.
/// @param events  The events of the voice.
/// @param triplet The triplet, which has only rests.
void joinRests(std::vector<Event>& events, const Triplet& triplet)
{
    const auto first = events.begin() + static_cast<std::ptrdiff_t>(triplet.first);
    const auto last = events.begin() + static_cast<std::ptrdiff_t>(triplet.last);
    takeAnnotations(*first, first + 1, last + 1);
    for (auto rest = first; rest != last + 1; ++rest)
        if (first->dynamic == Dynamic::None)
            first->dynamic = rest->dynamic;
    first->isSlurred = last->isSlurred;
    first->value = {triplet.unit / 2};
    events.erase(first + 1, last + 1);
}

/// @brief Collects rests that can be replaced by something else.
///
/// Of triplets, only whole ones are taken.
/// @param events    The events of the voice.
/// @param from      Index of the first rest.
/// @param wanted    How many ticks are needed.
/// @param available Is increased by the length of the rests.
/// @return Index behind the last rest.
std::size_t collectRests(const std::vector<Event>& events, std::size_t from, int wanted,
                         int& available)
{
    std::size_t end = from;
    while (end < events.size() && events[end].isRest() && available < wanted)
    {
        std::size_t last = end;
        if (const auto triplet = tripletAt(events, end))
        {
            if (!isSilent(events, *triplet))
                break;
            last = triplet->last;
        }
        while (end <= last)
            available += events[end++].value.ticks();
    }
    return end;
}

/// @brief Collects rests at one place within a triplet.
/// @param events    The events of the voice.
/// @param from      Index of the first rest.
/// @param triplet   The triplet, which ends the search.
/// @param wanted    How many ticks are needed.
/// @param available Is increased by the length of the rests.
/// @return Index behind the last rest.
std::size_t collectRests(const std::vector<Event>& events, std::size_t from,
                         const Triplet& triplet, int wanted, int& available)
{
    std::size_t end = from;
    while (end <= triplet.last && events[end].isRest() && available < wanted)
        available += events[end++].value.ticks();
    return end;
}

/// @brief Puts new events in the place of others and of rests behind them.
/// @param events  The events of the voice.
/// @param first   Index of the first old event.
/// @param behind  Index behind the old events, of the first one of the rests.
/// @param end     Index behind these rests.
/// @param changed The new events, at least one.
/// @param rests   The new rests behind them.
/// @return How many events there are more than before behind the new ones.
int splice(std::vector<Event>& events, std::size_t first, std::size_t behind, std::size_t end,
           std::vector<Event> changed, std::vector<Event> rests)
{
    const auto position = [&](std::size_t i) {
        return events.begin() + static_cast<std::ptrdiff_t>(i);
    };
    Event& last = changed.back();
    takeAnnotations(last, position(behind), position(end));
    // A slur that ended within the rests must not go on behind them.
    const bool isSlurred = last.isSlurred;
    const bool goesOn =
        isSlurred
        && std::all_of(position(behind), position(end), [](const Event& e) { return e.isSlurred; });
    for (Event& rest : rests)
    {
        rest.hairpin = last.hairpin;
        rest.isSlurred = isSlurred;
    }
    (rests.empty() ? last : rests.back()).isSlurred = goesOn;
    const int added = static_cast<int>(rests.size()) - static_cast<int>(end - behind);
    changed.insert(changed.end(), rests.begin(), rests.end());
    events.insert(events.erase(position(first), position(end)), changed.begin(), changed.end());
    return added;
}

/// @brief Completes a triplet and adds it to others.
/// @param events Receives the triplet.
/// @param group  Its events with their normal lengths, not more than three parts of a triplet.
/// @param unit   Denominator of these parts.
void addTriplet(std::vector<Event>& events, const std::vector<Event>& group, int unit)
{
    int ticks = 0;
    for (Event event : group)
    {
        event.value.triplet = unit;
        ticks += event.value.ticks();
        events.push_back(std::move(event));
    }
    for (Event& rest : tripletRests(ticks, tripletTicks(unit), unit))
    {
        rest.hairpin = group.back().hairpin;
        rest.isSlurred = group.back().isSlurred;
        events.push_back(std::move(rest));
    }
}

/// @brief Divides events into triplets.
/// @param events The events with their normal lengths, not longer than a dotted half note.
/// @param last   Is set to the index of the last one of them in the result.
/// @return Complete triplets, with additional rests where something is missing.
std::vector<Event> divideIntoTriplets(const std::vector<Event>& events, std::size_t& last)
{
    // How long the three parts are before they are made shorter
    const auto partsOf = [](int unit) { return 3 * kTicksPerWhole / unit; };
    std::vector<Event> result;
    std::vector<Event> group;
    int ticks = 0;
    const auto close = [&](int unit) {
        last = result.size() + group.size() - 1;
        addTriplet(result, group, unit);
        group.clear();
        ticks = 0;
    };
    // Something is missing: the first note decides, unless its triplet would be too short.
    const auto closeIncomplete = [&] {
        int unit = std::min(group.front().value.denominator, kShortestTriplet);
        while (partsOf(unit) < ticks)
            unit /= 2;
        close(unit);
    };
    for (const Event& event : events)
    {
        if (ticks + event.value.ticks() > partsOf(kLongestTriplet))
            closeIncomplete();
        group.push_back(event);
        ticks += event.value.ticks();
        for (int unit = kLongestTriplet; group.size() > 1 && unit <= kShortestTriplet; unit *= 2)
            if (ticks == partsOf(unit))
            {
                close(unit);
                break;
            }
    }
    if (!group.empty())
        closeIncomplete();
    return result;
}

/// @brief Finds where the signature or clef at a place starts.
/// @tparam T A signature or clef.
/// @param changes Those after the first one, by the place they start at.
/// @param place   The place.
/// @return Where it starts; 0 for the first one.
template <class T>
int sectionStart(const std::map<int, T>& changes, int place)
{
    const auto next = changes.upper_bound(place);
    return next == changes.begin() ? 0 : std::prev(next)->first;
}

/// @brief Replaces or adds a signature or clef.
/// @tparam T A signature or clef.
/// @param first   The one at the start of the score.
/// @param changes The later ones, by the place they start at.
/// @param place   Where the new one starts.
/// @param value   The new one.
template <class T>
void setValueAt(T& first, std::map<int, T>& changes, int place, const T& value)
{
    if (place <= 0)
        first = value;
    else
        changes[place] = value;
}

/// @brief Moves the changes of a signature to other measures.
/// @tparam T The signature.
/// @param first   The one at the start of the score. One that is moved there replaces it.
/// @param changes The later ones, by measure.
/// @param delta   Number of measures to move on; negative to go back.
template <class T>
void moveChanges(T& first, std::map<int, T>& changes, int delta)
{
    const std::map<int, T> old = std::move(changes);
    changes.clear();
    for (const auto& [measure, value] : old)
        setValueAt(first, changes, measure + delta, value);
}

/// @brief Tells whether a note can be made part of a triplet.
/// @param event The event.
/// @return False for whole notes, and if it is in a triplet already.
bool fitsIntoTriplet(const Event& event)
{
    return event.value.triplet == 0 && event.value.denominator >= kLongestTriplet;
}
} // namespace

void Editor::setInput(const Input& input)
{
    const NoteValue old = m_input.value;
    const NoteValue value = input.value;
    const bool changesSelection = m_input.change && input.change && selection();
    m_input = input;
    if (changesSelection && (value.triplet != 0) != (old.triplet != 0))
    {
        if (canChangeTriplets(value.triplet != 0))
            changeTriplets(value.triplet != 0);
    }
    else if (changesSelection
             && (value.denominator != old.denominator || value.dotted != old.dotted))
    {
        changeLength(value);
    }
    notify();
}

int Editor::cursorTime() const
{
    if (m_state.startMeasure)
        return m_state.score.measureStart(*m_state.startMeasure);
    int time = 0;
    const std::size_t count = m_state.restSelected ? m_state.cursor - 1 : m_state.cursor;
    for (std::size_t i = 0; i < count; ++i)
        time += events()[i].value.ticks();
    return time;
}

int Editor::selectionTime() const
{
    return selection() ? currentTime() : cursorTime();
}

int Editor::timeOf(int voice, std::size_t event) const
{
    int time = 0;
    for (std::size_t i = 0; i < event; ++i)
        time += m_state.score.voices[voice].events[i].value.ticks();
    return time;
}

int Editor::currentTime() const
{
    const std::vector<VoiceSelection> ranges = currentVoices();
    if (ranges.empty())
        return cursorTime();
    int time = timeOf(ranges.front().voice, ranges.front().range.first);
    for (const VoiceSelection& selected : ranges)
        time = std::min(time, timeOf(selected.voice, selected.range.first));
    return time;
}

std::size_t Editor::cursorAt(int voice, int time) const
{
    std::size_t cursor = 0;
    for (const Event& event : m_state.score.voices[voice].events)
    {
        time -= event.value.ticks();
        if (time < 0)
            break;
        ++cursor;
    }
    return cursor;
}

void Editor::addVoice()
{
    if (m_state.score.voices.size() >= kMaxVoices)
        return;
    checkpoint();
    m_state.score.voices.push_back({Clef::Bass, {}});
    setPosition(static_cast<int>(m_state.score.voices.size()) - 1, 0);
}

bool Editor::canAddSecondVoice() const
{
    const std::vector<Voice>& voices = m_state.score.voices;
    const auto active = static_cast<std::size_t>(m_state.voice);
    return voices.size() < static_cast<std::size_t>(kMaxVoices)
           && !voices[active].entry.sharesStaff
           && (active + 1 == voices.size() || !voices[active + 1].entry.sharesStaff);
}

void Editor::addSecondVoice()
{
    if (!canAddSecondVoice())
        return;
    const int measure = currentMeasure();
    checkpoint();
    Voice added;
    added.clef = m_state.score.voices[m_state.voice].clef;
    added.clefChanges = m_state.score.voices[m_state.voice].clefChanges;
    added.entry.sharesStaff = true;
    added.entry.instrument = m_state.score.voices[m_state.voice].entry.instrument;
    m_state.others.clear(); // the voices below are at other places now
    m_state.corner.reset();
    m_state.score.voices.insert(m_state.score.voices.begin() + m_state.voice + 1,
                                std::move(added));
    startAtMeasure(m_state.voice + 1, measure);
}

void Editor::rearrange(const std::vector<int>& order)
{
    const std::vector<VoiceEntry> entries = rearranged(voiceEntries(), order);
    std::vector<Voice> voices;
    voices.reserve(order.size());
    for (std::size_t v = 0; v < order.size(); ++v)
    {
        voices.push_back(std::move(m_state.score.voices[static_cast<std::size_t>(order[v])]));
        voices.back().entry = entries[v];
    }
    m_state.score.voices = std::move(voices);
}

void Editor::removeVoice()
{
    if (m_state.score.voices.size() <= 1)
        return;
    const int time = cursorTime();
    checkpoint();
    std::vector<int> order(m_state.score.voices.size());
    std::iota(order.begin(), order.end(), 0);
    order.erase(order.begin() + m_state.voice);
    rearrange(order);
    const int voice = shownVoiceNear(std::max(0, m_state.voice - 1));
    m_state.score.voices[voice].entry.isShown = true; // if only hidden ones are left
    setPosition(voice, cursorAt(voice, time));
}

void Editor::moveVoice(int delta)
{
    std::vector<int> shown;
    for (int v = 0; v < static_cast<int>(m_state.score.voices.size()); ++v)
        if (m_state.score.voices[v].entry.isShown)
            shown.push_back(v);
    const auto active = std::find(shown.begin(), shown.end(), m_state.voice);
    const int place = static_cast<int>(active - shown.begin()) + delta;
    const int target = shown[std::clamp(place, 0, static_cast<int>(shown.size()) - 1)];
    if (target == m_state.voice)
        return;
    checkpoint();
    std::vector<int> order(m_state.score.voices.size());
    std::iota(order.begin(), order.end(), 0);
    const auto from = order.begin() + m_state.voice;
    const auto to = order.begin() + target;
    if (from < to)
        std::rotate(from, from + 1, to + 1);
    else
        std::rotate(to, from, from + 1);
    rearrange(order);
    m_state.others.clear(); // the voices between them are different ones now
    m_state.corner.reset();
    m_state.voice = target;
    notify();
}

void Editor::setVoice(int voice)
{
    if (voice >= 0 && voice < static_cast<int>(m_state.score.voices.size())
        && m_state.score.voices[voice].entry.isShown)
        setPosition(voice, cursorAt(voice, cursorTime()));
}

std::optional<int> Editor::neighbour(int delta) const
{
    const int count = static_cast<int>(m_state.score.voices.size());
    for (int voice = m_state.voice + delta; voice >= 0 && voice < count; voice += delta)
        if (m_state.score.voices[voice].entry.isShown)
            return voice;
    return std::nullopt;
}

int Editor::shownVoiceNear(int voice) const
{
    const std::vector<Voice>& voices = m_state.score.voices;
    for (int above = voice; above >= 0; --above)
        if (voices[above].entry.isShown)
            return above;
    for (int below = voice + 1; below < static_cast<int>(voices.size()); ++below)
        if (voices[below].entry.isShown)
            return below;
    return voice;
}

void Editor::setCursor(std::size_t cursor)
{
    setPosition(m_state.voice, cursor);
}

void Editor::deselect()
{
    m_state.isSelected = false;
    m_state.restSelected = false;
    m_state.anchor.reset();
    m_state.corner.reset();
    m_state.others.clear();
    m_state.mark.reset();
}

void Editor::setPosition(int voice, std::size_t cursor)
{
    deselect();
    m_state.voice = voice;
    m_state.cursor = std::min(cursor, events().size());
    m_state.startMeasure.reset();
    notify();
}

void Editor::selectEvent(int voice, std::size_t event)
{
    deselect();
    m_state.voice = voice;
    m_state.cursor = event + 1;
    m_state.isSelected = true;
    m_state.restSelected = events()[event].isRest();
    m_state.startMeasure.reset();
    notify();
}

void Editor::extendSelection(int voice, std::size_t event)
{
    const std::vector<Voice>& voices = m_state.score.voices;
    if (!currentEvent() || voice < 0 || voice >= static_cast<int>(voices.size())
        || !voices[voice].entry.isShown || event >= voices[voice].events.size())
        return;
    const std::size_t corner =
        m_state.corner.value_or(m_state.anchor.value_or(m_state.cursor - 1));
    if (voice == m_state.voice)
    {
        deselect();
        m_state.anchor = corner;
        m_state.cursor = event + 1;
        m_state.isSelected = true;
    }
    else
    {
        const int from = timeOf(m_state.voice, corner);
        const int to = timeOf(voice, event);
        selectSpan(std::min(m_state.voice, voice), std::max(m_state.voice, voice),
                   std::min(from, to),
                   std::max(from + events()[corner].value.ticks(),
                            to + voices[voice].events[event].value.ticks()));
        m_state.corner = corner;
    }
    notify();
}

bool Editor::selectSpan(int firstVoice, int lastVoice, int start, int end)
{
    const std::vector<Voice>& voices = m_state.score.voices;
    std::vector<VoiceSelection> found;
    for (int voice = std::max(0, firstVoice);
         voice <= lastVoice && voice < static_cast<int>(voices.size()); ++voice)
    {
        if (!voices[voice].entry.isShown)
            continue;
        const std::vector<Event>& events = voices[voice].events;
        std::optional<Selection> range;
        int time = 0;
        for (std::size_t i = 0; i < events.size() && time < end; ++i)
        {
            if (time >= start)
                range = Selection{range ? range->first : i, i};
            time += events[i].value.ticks();
        }
        if (range)
            found.push_back({voice, *range});
    }
    if (found.empty())
        return false;

    // The active voice stays if possible.
    auto active = std::find_if(found.begin(), found.end(), [this](const VoiceSelection& s) {
        return s.voice == m_state.voice;
    });
    if (active == found.end())
        active = found.begin();
    const Selection range = active->range;
    deselect();
    m_state.startMeasure.reset();
    m_state.voice = active->voice;
    m_state.cursor = range.last + 1;
    m_state.isSelected = true;
    found.erase(active);
    m_state.others = std::move(found);
    if (m_state.others.empty() && range.first == range.last)
        m_state.restSelected = currentEvent()->isRest(); // the same as a click
    else
        m_state.anchor = range.first;
    return true;
}

void Editor::selectTimes(int firstVoice, int lastVoice, int start, int end)
{
    if (selectSpan(firstVoice, lastVoice, start, end))
        notify();
}

void Editor::selectAll()
{
    selectTimes(0, static_cast<int>(m_state.score.voices.size()) - 1, 0,
                m_state.score.duration());
}

void Editor::extendSelectionBy(int delta)
{
    if (!selection())
    {
        moveCursor(delta); // starts with the event next to the cursor
        return;
    }
    if (m_state.others.empty())
    {
        if (delta > 0 || m_state.cursor > 1)
            extendSelection(m_state.voice,
                            m_state.cursor - 1 + static_cast<std::size_t>(delta));
        return;
    }
    // In several voices, the active one decides on the time where the selection ends.
    const Selection range = *selection();
    if (delta > 0 ? range.last + 1 == events().size() : range.first == range.last)
        return;
    const int end = timeOf(m_state.voice, delta > 0 ? range.last + 2 : range.last);
    const std::vector<VoiceSelection> selected = selectedVoices();
    if (selectSpan(selected.front().voice, selected.back().voice, currentTime(), end))
        notify();
}

std::optional<Editor::Selection> Editor::selection() const
{
    return m_state.isSelected ? currentRange() : std::nullopt;
}

std::vector<Editor::VoiceSelection> Editor::selectedVoices() const
{
    return m_state.isSelected ? currentVoices() : std::vector<VoiceSelection>{};
}

std::vector<Editor::VoiceSelection> Editor::currentVoices() const
{
    const auto range = currentRange();
    if (!range)
        return {};
    std::vector<VoiceSelection> result = m_state.others;
    const auto below = std::find_if(result.begin(), result.end(), [this](const VoiceSelection& s) {
        return s.voice > m_state.voice;
    });
    result.insert(below, {m_state.voice, *range});
    return result;
}

bool Editor::isSeveralSelected() const
{
    const auto range = selection();
    return range && (range->first != range->last || !m_state.others.empty());
}

void Editor::changeEvents(const std::function<void(Event&)>& change)
{
    for (const auto& [voice, range] : currentVoices())
        for (std::size_t i = range.first; i <= range.last; ++i)
            change(m_state.score.voices[voice].events[i]);
}

std::optional<Editor::Selection> Editor::currentRange() const
{
    if (!currentEvent())
        return std::nullopt;
    const std::size_t current = m_state.cursor - 1;
    const std::size_t anchor = m_state.anchor.value_or(current);
    return Selection{std::min(anchor, current), std::max(anchor, current)};
}

void Editor::startAtMeasure(int voice, int measure)
{
    m_state.startMeasure.reset();
    deselect();
    m_state.voice = voice;
    m_state.cursor = events().size();
    if (measure > 0 && m_state.score.measureStart(measure) >= cursorTime())
        m_state.startMeasure = measure;
    notify();
}

std::vector<Event> Editor::restsBetween(int start, int end) const
{
    const Score& score = m_state.score;
    std::vector<Event> rests;
    while (start < end)
    {
        const int measure = score.measureAt(start);
        const TimeSignature time = score.timeAt(measure);
        const int capacity = time.ticks();
        // Rests must not hide the beat: in 6/8 and the like that is three eighths.
        const bool compound = time.beatUnit == 8 && time.beats % 3 == 0;
        const int group = compound ? 3 * kTicksPerWhole / 8 : capacity;
        // The beats of an upbeat count as if the bar were whole.
        const int inBar =
            start - score.measureStart(measure) + (measure == 0 ? score.missingTicks() : 0);

        NoteValue value;
        if (inBar == 0 && end - start >= capacity)
        {
            value = largestValueWithin(capacity);
        }
        else if (inBar % group == 0 && end - start >= group)
        {
            value = largestValueWithin(group);
        }
        else
        {
            // The longest value that starts on a multiple of itself.
            const int position = inBar % group;
            const int available = std::min(end - start, group - position);
            value = {1, false};
            while (value.denominator < 64
                   && (value.ticks() > available || position % value.ticks() != 0))
                value.denominator *= 2;
        }
        rests.push_back({{}, value});
        start += value.ticks();
    }
    return rests;
}

void Editor::fillUpToStartMeasure()
{
    if (!m_state.startMeasure)
        return;
    const int end = cursorTime();
    m_state.startMeasure.reset();
    const std::vector<Event> rests = restsBetween(cursorTime(), end);
    activeEvents().insert(activeEvents().end(), rests.begin(), rests.end());
    m_state.cursor = events().size();
}

void Editor::moveCursor(int delta)
{
    if (m_state.startMeasure)
    {
        if (delta < 0)
            setCursor(m_state.cursor); // back to the end of the voice
        return;
    }

    // The cursor also stops between a rest and a note, and at both ends, without
    // anything being selected.
    const bool isSelected = m_state.isSelected;
    const auto isRest = [this](std::size_t event) { return events()[event].isRest(); };
    if (delta < 0 && m_state.cursor > 0)
    {
        const std::size_t end = isSelected ? m_state.cursor - 1 : m_state.cursor;
        if (isSelected && (end == 0 || (isRest(end - 1) && !isRest(end))))
            setCursor(end);
        else
            selectEvent(m_state.voice, end - 1);
    }
    else if (delta > 0)
    {
        const std::size_t next = m_state.cursor;
        if (next == events().size() || (isSelected && isRest(next - 1) && !isRest(next)))
            setCursor(next);
        else
            selectEvent(m_state.voice, next);
    }
}

void Editor::pressKey(int midi)
{
    if (canHave(m_state.voice, midi + m_state.score.transpositionOf(
                                   static_cast<std::size_t>(m_state.voice)).semitones))
        enterPitch(inputKey().spell(midi, m_input.preferFlats));
}

int Editor::inputTime() const
{
    const bool changesCurrent = m_input.chord || (m_input.change && selection());
    if (changesCurrent && !m_state.startMeasure && m_state.cursor > 0
        && !events()[m_state.cursor - 1].isRest())
        return timeOf(m_state.voice, m_state.cursor - 1);
    return cursorTime();
}

KeySignature Editor::inputKey() const
{
    return shownKeyAt(m_state.score.measureAt(inputTime()));
}

KeySignature Editor::shownKeyAt(int measure) const
{
    return m_state.score.voiceKeyAt(static_cast<std::size_t>(m_state.voice), measure);
}

bool Editor::canHave(int voice, int midi) const
{
    constexpr int kLowestWritten = 12; // C0; MusicXML has no octaves below
    const InstrumentKind kind = m_state.score.voices[voice].entry.instrument;
    return isOnPiano(midi) && midi - infoOf(kind).semitones >= kLowestWritten;
}

void Editor::setConcertPitch(bool isSet)
{
    if (isSet == m_state.score.isConcertPitch)
        return;
    checkpoint();
    ::setConcertPitch(m_state.score, isSet);
    notify();
}

int Editor::referenceStep() const
{
    for (std::size_t i = m_state.cursor; i > 0; --i)
        if (const Event& event = events()[i - 1]; !event.isRest())
            return event.pitches.back().step;
    constexpr int kTrebleMiddle = 34; // B4
    constexpr int kBassMiddle = 22;   // D3
    const Clef clef = m_state.score.voices[m_state.voice].clefAt(inputTime());
    return clef == Clef::Bass ? kBassMiddle : kTrebleMiddle;
}

void Editor::pressLetter(int letter)
{
    if (letter < 0 || letter > 6)
        return;
    // From three steps below the reference to three above it, each letter occurs once.
    const int lowest = referenceStep() - 3;
    Pitch pitch{lowest + (letter - lowest % 7 + 7) % 7, inputKey().alterOf(letter)};
    const int sound = m_state.score.soundOf(static_cast<std::size_t>(m_state.voice), pitch);
    if (!canHave(m_state.voice, sound))
        pitch.step += sound > kHighestKey ? -7 : 7;
    const int revision = m_lastRevision;
    enterPitch(pitch);
    m_typedLetter = TypedLetter{letter, pitch.alter, m_lastRevision != revision};
}

bool Editor::pressOctave(int octave)
{
    if (!m_typedLetter)
        return false;
    const TypedLetter typed = *m_typedLetter;
    const Pitch pitch{octave * 7 + typed.letter, typed.alter};
    if (octave < 0
        || !canHave(m_state.voice,
                    m_state.score.soundOf(static_cast<std::size_t>(m_state.voice), pitch)))
        return false;

    // Start again from before the letter, which may also have removed a note from a chord.
    if (typed.hasChanged)
    {
        replaceState(std::move(m_undo.back()));
        m_undo.pop_back();
    }
    const int revision = m_lastRevision;
    enterPitch(pitch);
    const bool hasChanged = m_lastRevision != revision;
    if (typed.hasChanged && !hasChanged)
        notify(); // the letter is gone
    m_typedLetter = TypedLetter{typed.letter, typed.alter, hasChanged};
    return true;
}

void Editor::enterPitch(const Pitch& pitch)
{
    // Rests are replaced below, which lets the cursor go on.
    if (m_input.change && !m_input.chord && selection() && !currentEvent()->isRest())
    {
        std::vector<Pitch>& pitches = activeEvents()[m_state.cursor - 1].pitches;
        if (pitches == std::vector<Pitch>{pitch})
            return;
        checkpoint();
        pitches = {pitch};
        notify();
        return;
    }

    if (!m_input.chord || m_state.startMeasure || m_state.cursor == 0
        || events()[m_state.cursor - 1].isRest())
    {
        insert({{pitch}, m_input.value});
        return;
    }

    auto& pitches = activeEvents()[m_state.cursor - 1].pitches;
    const auto same = std::find_if(pitches.begin(), pitches.end(),
                                   [&](const Pitch& p) { return p.midi() == pitch.midi(); });
    if (same != pitches.end() && pitches.size() == 1)
        return; // never turn the last remaining note into a rest

    checkpoint();
    if (same == pitches.end())
    {
        pitches.push_back(pitch);
        std::sort(pitches.begin(), pitches.end());
    }
    else
    {
        pitches.erase(same);
    }
    notify();
}

bool Editor::canTranspose() const
{
    if (selection())
        return hasSelectedNotes();
    const Event* event = currentEvent();
    return event && !event->isRest();
}

bool Editor::hasSelectedNotes() const
{
    for (const auto& [voice, range] : selectedVoices())
        for (std::size_t i = range.first; i <= range.last; ++i)
            if (!m_state.score.voices[voice].events[i].isRest())
                return true;
    return false;
}

void Editor::transpose(int semitones)
{
    if (!canTranspose())
        return;
    for (const auto& [voice, range] : currentVoices())
        for (std::size_t i = range.first; i <= range.last; ++i)
            for (const Pitch& pitch : m_state.score.voices[voice].events[i].pitches)
                if (!canHave(voice,
                             m_state.score.soundOf(static_cast<std::size_t>(voice), pitch)
                                 + semitones))
                    return;

    checkpoint();
    const Score& score = m_state.score;
    for (const auto& [voice, range] : currentVoices())
    {
        const auto voiceIndex = static_cast<std::size_t>(voice);
        const int start = timeOf(voice, range.first);
        const int end = timeOf(voice, range.last + 1);
        const auto move = [&](const Pitch& pitch, int time) -> std::optional<Pitch> {
            if (time < start || time >= end)
                return std::nullopt;
            if (semitones % 12 == 0)
                return Pitch{pitch.step + semitones / 12 * 7, pitch.alter}; // keeps its accidental
            return score.voiceKeyAt(voiceIndex, score.measureAt(time))
                .spell(pitch.midi() + semitones, m_input.preferFlats);
        };
        changePitches(m_state.score.voices[voice].events, move);
    }
    notify();
}

void Editor::changeLength(NoteValue value)
{
    if (!isSeveralSelected())
    {
        checkpoint();
        changeLength(m_state.voice, m_state.cursor - 1, value);
        return;
    }
    if (!hasSelectedNotes())
        return;
    checkpoint();
    for (VoiceSelection& other : m_state.others)
        other.range.last = changeLengths(other, value);
    const Selection range = *selection();
    const std::size_t last = changeLengths({m_state.voice, range}, value);
    // The range keeps its first event, whichever end that is.
    if (m_state.anchor == range.last)
        m_state.anchor = last;
    if (m_state.cursor == range.last + 1)
        m_state.cursor = last + 1;
}

std::size_t Editor::changeLengths(const VoiceSelection& selected, NoteValue value)
{
    // From the back, so that the places of the others stay valid.
    const Selection range = selected.range;
    int last = static_cast<int>(range.last);
    for (std::size_t i = range.last + 1; i-- > range.first;)
    {
        const std::vector<Event>& events = m_state.score.voices[selected.voice].events;
        const auto triplet = tripletAt(events, i);
        const auto isPart = [&](const Event& e) {
            return e.value == NoteValue{triplet->unit, false, triplet->unit};
        };
        int added = 0;
        const std::size_t end = i;
        if (triplet && triplet->first >= range.first && triplet->last == i && !value.dotted
            && value.denominator >= kLongestTriplet && value.denominator <= kShortestTriplet
            && std::all_of(events.begin() + static_cast<std::ptrdiff_t>(triplet->first),
                           events.begin() + static_cast<std::ptrdiff_t>(i) + 1, isPart))
        {
            // Three equal parts: the whole triplet gets longer or shorter.
            std::vector<Event> changed(
                events.begin() + static_cast<std::ptrdiff_t>(triplet->first),
                events.begin() + static_cast<std::ptrdiff_t>(i) + 1);
            for (Event& event : changed)
                event.value = {value.denominator, false, value.denominator};
            i = triplet->first;
            added = replaceEvents(selected.voice, {i, end}, changed);
        }
        else if (!events[i].isRest())
        {
            added = changeLength(selected.voice, i, value);
        }
        if (end < range.last)
            last = std::max(static_cast<int>(end), last + added);
    }
    return static_cast<std::size_t>(last);
}

int Editor::changeLength(int voice, std::size_t index, NoteValue value)
{
    std::vector<Event>& events = m_state.score.voices[voice].events;
    Event changed = events[index];
    const auto triplet = tripletAt(events, index);
    if (!triplet)
    {
        changed.value = {value.denominator, value.dotted};
        return replaceEvents(voice, {index, index}, {changed});
    }

    changed.value = {value.denominator, value.dotted, triplet->unit};
    int available = events[index].value.ticks();
    const std::size_t end =
        collectRests(events, index + 1, *triplet, changed.value.ticks(), available);
    if (changed.value.ticks() > available)
        changed.value = largestValueWithin(available, triplet->unit);
    const int start = timeOf(voice, index) - timeOf(voice, triplet->first);
    return splice(events, index, index + 1, end, {changed},
                  tripletRests(start + changed.value.ticks(), start + available, triplet->unit));
}

int Editor::replaceEvents(int voice, const Selection& range, const std::vector<Event>& changed)
{
    std::vector<Event>& events = m_state.score.voices[voice].events;
    const int start = timeOf(voice, range.first);
    const std::size_t behind = range.last + 1;
    int available = timeOf(voice, behind) - start;
    int needed = 0;
    for (const Event& event : changed)
        needed += event.value.ticks();
    const std::size_t end = collectRests(events, behind, needed, available);
    std::vector<Event> rests;
    if (end < events.size() || end > behind)
        rests = restsBetween(start + needed, start + available);
    return splice(events, range.first, behind, end, changed, std::move(rests));
}

bool Editor::canChangeTriplets(bool on) const
{
    for (const auto& [voice, range] : selectedVoices())
        for (std::size_t i = range.first; i <= range.last; ++i)
            if (const Event& event = m_state.score.voices[voice].events[i];
                on ? !event.isRest() && fitsIntoTriplet(event) : event.value.triplet != 0)
                return true;
    return false;
}

void Editor::changeTriplets(bool on)
{
    const Selection range = *selection();
    checkpoint();
    const auto change = [&](const VoiceSelection& selected) {
        return on ? makeTriplets(selected) : dissolveTriplets(selected);
    };
    for (VoiceSelection& other : m_state.others)
        other.range = change(other);
    moveSelection(change({m_state.voice, range}));
}

Editor::Selection Editor::makeTriplets(const VoiceSelection& selected)
{
    const std::vector<Event>& events = m_state.score.voices[selected.voice].events;
    Selection range = selected.range;
    // From the back, so that the places of the others stay valid.
    for (std::size_t end = range.last + 1; end > selected.range.first;)
    {
        const std::size_t last = end - 1;
        if (!fitsIntoTriplet(events[last]))
        {
            --end;
            continue;
        }
        std::size_t first = last;
        while (first > selected.range.first && fitsIntoTriplet(events[first - 1]))
            --first;
        end = first;
        const std::vector<Event> old(events.begin() + static_cast<std::ptrdiff_t>(first),
                                     events.begin() + static_cast<std::ptrdiff_t>(last) + 1);
        if (std::all_of(old.begin(), old.end(), [](const Event& e) { return e.isRest(); }))
            continue;
        std::size_t lastChanged = 0;
        const std::vector<Event> changed = divideIntoTriplets(old, lastChanged);
        const int added = replaceEvents(selected.voice, {first, last}, changed);
        if (last == selected.range.last)
            range.last = first + lastChanged;
        else
            // A negative number wraps around, which the sum does again.
            range.last += changed.size() - old.size() + static_cast<std::size_t>(added);
    }
    return range;
}

Editor::Selection Editor::dissolveTriplets(const VoiceSelection& selected)
{
    const std::vector<Event>& events = m_state.score.voices[selected.voice].events;
    const std::vector<Triplet> triplets = tripletsOf(events);
    Selection range = selected.range;
    // From the back, so that the places of the others stay valid.
    for (std::size_t t = triplets.size(); t-- > 0;)
    {
        const std::size_t last = triplets[t].last;
        if (triplets[t].first > selected.range.last || last < selected.range.first)
            continue;
        // Those that follow each other share the rests behind them.
        while (t > 0 && triplets[t - 1].last + 1 == triplets[t].first
               && triplets[t - 1].last >= selected.range.first)
            --t;
        const std::size_t first = triplets[t].first;
        std::vector<Event> changed(events.begin() + static_cast<std::ptrdiff_t>(first),
                                   events.begin() + static_cast<std::ptrdiff_t>(last) + 1);
        const std::size_t count = changed.size();
        for (Event& event : changed)
            event.value.triplet = 0;
        // Rests at the end make room for the notes.
        while (changed.size() > 1 && changed.back().isRest() && changed.back().text.empty()
               && !changed.back().hasFermata && changed.back().dynamic == Dynamic::None)
        {
            const bool goesOn = changed.back().isSlurred;
            changed.pop_back();
            changed.back().isSlurred = changed.back().isSlurred && goesOn;
        }
        const int added = replaceEvents(selected.voice, {first, last}, changed);
        const std::size_t lastChanged = first + changed.size() - 1;
        if (last >= selected.range.last)
            range.last = std::min(range.last, lastChanged);
        else
            range.last += changed.size() - count + static_cast<std::size_t>(added);
        range.first = std::min(range.first, lastChanged);
    }
    return range;
}

Editor::Selection Editor::joinTripletRests(const VoiceSelection& selected)
{
    std::vector<Event>& events = m_state.score.voices[selected.voice].events;
    const std::vector<Triplet> triplets = tripletsOf(events);
    Selection range = selected.range;
    // From the back, so that the places of the others stay valid.
    for (auto triplet = triplets.rbegin(); triplet != triplets.rend(); ++triplet)
    {
        if (triplet->first > selected.range.last || triplet->last < selected.range.first
            || !isSilent(events, *triplet))
            continue;
        joinRests(events, *triplet);
        range.last = triplet->last >= selected.range.last
                         ? triplet->first
                         : range.last - (triplet->last - triplet->first);
        if (triplet->first < selected.range.first)
            range.first = triplet->first;
    }
    return range;
}

void Editor::moveSelection(const Selection& range)
{
    // The anchor stays at its end of the range.
    const bool isForward = !m_state.anchor || *m_state.anchor < m_state.cursor;
    if (m_state.anchor)
        m_state.anchor = isForward ? range.first : range.last;
    m_state.cursor = (isForward ? range.last : range.first) + 1;
    if (range.first == range.last && m_state.others.empty())
    {
        m_state.anchor.reset(); // the same as a click
        m_state.restSelected = m_state.isSelected && events()[range.first].isRest();
    }
}

void Editor::clearSelectedNotes()
{
    changeEvents([](Event& event) { event.pitches.clear(); });
    const Selection range = *currentRange();
    for (VoiceSelection& other : m_state.others)
        other.range = joinTripletRests(other);
    if (const Selection joined = joinTripletRests({m_state.voice, range});
        joined.first != range.first || joined.last != range.last)
        moveSelection(joined);
}

void Editor::insertRest()
{
    insertRest(m_input.value);
}

void Editor::insertRest(NoteValue value)
{
    if (!isSeveralSelected())
    {
        insert({{}, value});
        return;
    }
    if (!hasSelectedNotes())
        return;
    checkpoint();
    clearSelectedNotes();
    notify();
}

void Editor::deleteCurrent()
{
    if (m_state.mark)
    {
        toggleMark(MarkPlace(*m_state.mark).mark);
        return;
    }
    if (m_state.startMeasure)
    {
        setCursor(m_state.cursor); // nothing there yet, just leave the measure
        return;
    }
    if (m_state.cursor == 0)
        return;
    if (m_state.anchor)
    {
        if (hasSelectedNotes())
        {
            checkpoint();
            clearSelectedNotes();
            notify();
            return;
        }
        std::vector<VoiceSelection> ranges = selectedVoices();
        std::size_t cursor = 0;
        for (auto& [voice, range] : ranges)
        {
            // A triplet cannot lose a part, only be removed as a whole.
            const std::vector<Event>& events = m_state.score.voices[voice].events;
            const auto first = tripletAt(events, range.first);
            const auto last = tripletAt(events, range.last);
            if ((first && !isSilent(events, *first)) || (last && !isSilent(events, *last)))
                return;
            range = {first ? first->first : range.first, last ? last->last : range.last};
            if (voice == m_state.voice)
                cursor = range.first;
        }
        if (!canRemove(ranges))
            return;
        checkpoint();
        for (const auto& [voice, range] : ranges)
            eraseEvents(voice, range);
        setCursor(cursor);
        return;
    }
    const std::size_t current = m_state.cursor - 1;
    const auto triplet = tripletAt(events(), current);
    if (!events()[current].isRest() && (m_state.cursor < events().size() || triplet))
    {
        checkpoint();
        m_state.isSelected = true;
        m_state.restSelected = true; // ready to be replaced
        clearSelectedNotes();
        notify();
        return;
    }
    if (triplet && !isSilent(events(), *triplet))
    {
        setCursor(current); // the triplet needs the rest, so just go on to the note before it
        return;
    }
    checkpoint();
    deselect();
    const Selection removed =
        triplet ? Selection{triplet->first, triplet->last} : Selection{current, current};
    m_state.cursor = removed.first;
    eraseEvents(m_state.voice, removed);
    notify();
}

void Editor::eraseEvents(int voice, const Selection& range)
{
    std::vector<Event>& events = m_state.score.voices[voice].events;
    const auto first = events.begin() + static_cast<std::ptrdiff_t>(range.first);
    const auto last = events.begin() + static_cast<std::ptrdiff_t>(range.last) + 1;
    if (first != events.begin())
    {
        Event& previous = *std::prev(first);
        previous.ties.clear();
        previous.isSlurred = previous.isSlurred && std::all_of(first, last, [](const Event& e) {
                                 return e.isSlurred && !e.startsSlur;
                             });
    }
    events.erase(first, last);
}

bool Editor::canRemove(const std::vector<VoiceSelection>& ranges) const
{
    std::optional<std::pair<int, int>> removed;
    for (const auto& [voice, range] : ranges)
    {
        if (range.last + 1 == m_state.score.voices[voice].events.size())
            continue; // nothing follows
        const std::pair span(timeOf(voice, range.first), timeOf(voice, range.last + 1));
        if (removed && *removed != span)
            return false;
        removed = span;
    }
    return true;
}

void Editor::copy()
{
    const std::vector<VoiceSelection> selected = selectedVoices();
    if (selected.empty())
        return;
    const std::vector<int> shown = shownVoices(m_state.score);
    const auto rowOf = [&](int voice) {
        return static_cast<int>(std::find(shown.begin(), shown.end(), voice) - shown.begin());
    };
    m_clipboard.clear();
    for (const auto& [voice, range] : selected)
    {
        // Triplets stay complete: rests stand for the notes that are not selected.
        const std::vector<Event>& events = m_state.score.voices[voice].events;
        const auto firstTriplet = tripletAt(events, range.first);
        const auto lastTriplet = tripletAt(events, range.last);
        const std::size_t first = firstTriplet ? firstTriplet->first : range.first;
        const std::size_t last = lastTriplet ? lastTriplet->last : range.last;
        std::vector<Event> copied;
        for (std::size_t i = first; i <= last; ++i)
        {
            const bool isSelected = i >= range.first && i <= range.last;
            copied.push_back(isSelected ? events[i] : Event{{}, events[i].value});
            // Nothing leads out of it.
            if (i >= range.last)
            {
                copied.back().ties.clear();
                copied.back().isSlurred = false;
            }
        }
        m_clipboard.push_back({rowOf(voice) - rowOf(selected.front().voice),
                               timeOf(voice, first), std::move(copied),
                               m_state.score.transpositionOf(static_cast<std::size_t>(voice)).kind});
    }
    const auto earliest = std::min_element(
        m_clipboard.begin(), m_clipboard.end(),
        [](const Excerpt& a, const Excerpt& b) { return a.offset < b.offset; });
    const int start = earliest->offset;
    for (Excerpt& excerpt : m_clipboard)
        excerpt.offset -= start;
}

void Editor::cut()
{
    if (!selection())
        return;
    copy();
    deleteCurrent();
}

int Editor::paste()
{
    if (m_clipboard.empty())
        return 0;
    int start = selectionTime();
    const std::vector<VoiceSelection> selected = selectedVoices();
    const int first = selected.empty() ? m_state.voice : selected.front().voice;
    // Like new notes, it goes behind a triplet instead of into the middle of it.
    if (const std::vector<Event>& events = m_state.score.voices[first].events;
        const auto triplet = tripletAt(events, cursorAt(first, start)))
        if (timeOf(first, triplet->first) < start)
            start = timeOf(first, triplet->last + 1);
    const std::vector<int> shown = shownVoices(m_state.score);
    const auto top =
        static_cast<std::size_t>(std::find(shown.begin(), shown.end(), first) - shown.begin());

    checkpoint();
    int leftOut = 0;
    for (const Excerpt& excerpt : m_clipboard)
    {
        const std::size_t row = top + static_cast<std::size_t>(excerpt.row);
        if (row >= shown.size())
        {
            ++leftOut;
            continue;
        }
        const InstrumentInfo& instrument =
            m_state.score.transpositionOf(static_cast<std::size_t>(shown[row]));
        std::vector<Event> events = excerpt.events;
        changePitches(events, [&](const Pitch& pitch, int time) {
            const int measure = m_state.score.measureAt(start + excerpt.offset + time);
            return writtenFor(pitch, infoOf(excerpt.instrument), instrument,
                              m_state.score.keyAt(measure));
        });
        replaceFrom(shown[row], start + excerpt.offset, events);
    }
    int end = start + m_clipboard.front().offset;
    for (const Event& event : m_clipboard.front().events)
        end += event.value.ticks();
    setPosition(first, cursorAt(first, end));
    return leftOut;
}

void Editor::replaceFrom(int voice, int start, const std::vector<Event>& inserted)
{
    int end = start;
    for (const Event& event : inserted)
        end += event.value.ticks();

    std::vector<Event> before;
    std::vector<Event> after;
    const auto addRests = [this](std::vector<Event>& events, int from, int to, Hairpin hairpin) {
        for (Event& rest : restsBetween(from, to))
        {
            rest.hairpin = hairpin;
            events.push_back(std::move(rest));
        }
    };
    std::vector<Event> old = m_state.score.voices[voice].events;
    const std::vector<Triplet> triplets = tripletsOf(old);
    for (auto triplet = triplets.rbegin(); triplet != triplets.rend(); ++triplet)
    {
        const int from = timeOf(voice, triplet->first);
        const int to = from + tripletTicks(triplet->unit);
        if (to <= start || from >= end || (from >= start && to <= end))
            continue;
        std::vector<Event> rests;
        addRests(rests, from, to, old[triplet->first].hairpin);
        const auto at = old.erase(old.begin() + static_cast<std::ptrdiff_t>(triplet->first),
                                  old.begin() + static_cast<std::ptrdiff_t>(triplet->last) + 1);
        old.insert(at, rests.begin(), rests.end());
    }
    int time = 0;
    for (std::size_t i = 0; i < old.size(); ++i)
    {
        const Event& event = old[i];
        const int eventEnd = time + event.value.ticks();
        if (eventEnd <= start)
        {
            before.push_back(event);
        }
        else if (time < start)
        {
            // It ends early. What a single note value cannot express becomes rests.
            Event shortened = event;
            shortened.value = largestValueWithin(start - time);
            before.push_back(shortened);
            addRests(before, time + shortened.value.ticks(), start, event.hairpin);
        }
        if (time >= end)
            after.push_back(event);
        else if (eventEnd > end && (i + 1 < old.size() || event.isRest()))
            addRests(after, end, eventEnd, event.hairpin);
        time = eventEnd;
    }
    if (time < start)
        addRests(before, time, start, Hairpin::None);

    if (!before.empty())
    {
        before.back().ties.clear();
        before.back().isSlurred = false;
    }
    before.insert(before.end(), inserted.begin(), inserted.end());
    before.insert(before.end(), after.begin(), after.end());
    m_state.score.voices[voice].events = std::move(before);
}

const Event* Editor::currentEvent() const
{
    if (m_state.cursor == 0 || m_state.startMeasure || m_state.mark)
        return nullptr;
    return &events()[m_state.cursor - 1];
}

int Editor::currentMeasure() const
{
    if (m_state.mark)
        return m_state.mark->measure;
    if (m_state.startMeasure)
        return *m_state.startMeasure;
    int time = 0;
    for (std::size_t i = 0; i + 1 < m_state.cursor; ++i)
        time += events()[i].value.ticks();
    return m_state.score.measureAt(time);
}

void Editor::toggleDynamic(Dynamic dynamic)
{
    const std::vector<VoiceSelection> ranges = currentVoices();
    if (ranges.empty())
        return;
    checkpoint();
    const auto marking = [this](const VoiceSelection& selected) -> Dynamic& {
        return m_state.score.voices[selected.voice].events[selected.range.first].dynamic;
    };
    const bool isSet = std::all_of(ranges.begin(), ranges.end(), [&](const VoiceSelection& s) {
        return marking(s) == dynamic;
    });
    for (const VoiceSelection& selected : ranges)
        marking(selected) = isSet ? Dynamic::None : dynamic;
    notify();
}

void Editor::toggleHairpin(Hairpin hairpin)
{
    if (!currentEvent())
        return;
    checkpoint();
    bool isSet = true;
    changeEvents([&](const Event& event) { isSet = isSet && event.hairpin == hairpin; });
    changeEvents([&](Event& event) { event.hairpin = isSet ? Hairpin::None : hairpin; });
    notify();
}

std::vector<Editor::TiePlace> Editor::tiePlaces() const
{
    std::vector<TiePlace> places;
    const auto add = [&](int voice, std::size_t event) {
        std::vector<Pitch> pitches = commonPitches(m_state.score.voices[voice].events, event);
        if (!pitches.empty())
            places.push_back({voice, event, std::move(pitches)});
        return !places.empty();
    };
    const std::vector<VoiceSelection> ranges = currentVoices();
    if (!ranges.empty() && !isSeveralSelected())
    {
        const std::size_t current = m_state.cursor - 1;
        if (!add(m_state.voice, current) && current > 0)
            add(m_state.voice, current - 1);
        return places;
    }
    for (const auto& [voice, range] : ranges)
        for (std::size_t i = range.first; i < range.last; ++i)
            add(voice, i);
    return places;
}

bool Editor::isTied() const
{
    const std::vector<TiePlace> places = tiePlaces();
    return !places.empty() && std::all_of(places.begin(), places.end(), [&](const TiePlace& p) {
        return std::all_of(p.pitches.begin(), p.pitches.end(), [&](const Pitch& pitch) {
            return isTiedFromPrevious(m_state.score.voices[p.voice].events, p.event + 1, pitch);
        });
    });
}

void Editor::toggleTie()
{
    const std::vector<TiePlace> places = tiePlaces();
    if (places.empty())
        return;
    const bool isSet = isTied();
    checkpoint();
    for (const TiePlace& place : places)
        m_state.score.voices[place.voice].events[place.event].ties =
            isSet ? std::vector<Pitch>{} : place.pitches;
    notify();
}

std::vector<Editor::SlurPlace> Editor::slurPlaces() const
{
    std::vector<SlurPlace> places;
    const std::vector<VoiceSelection> ranges = currentVoices();
    if (!ranges.empty() && !isSeveralSelected())
    {
        const std::size_t current = m_state.cursor - 1;
        for (const Slur& slur : slursOf(events()))
            if (current >= slur.first && current <= slur.last)
                return {{m_state.voice, slur}};
        if (current + 1 < events().size() && !events()[current].isRest()
            && !events()[current + 1].isRest())
            places.push_back({m_state.voice, {current, current + 1}});
        return places;
    }
    for (const auto& [voice, range] : ranges)
    {
        const std::vector<Event>& events = m_state.score.voices[voice].events;
        Slur slur{range.first, range.last};
        while (slur.first < slur.last && events[slur.first].isRest())
            ++slur.first;
        while (slur.first < slur.last && events[slur.last].isRest())
            --slur.last;
        if (slur.first < slur.last)
            places.push_back({voice, slur});
    }
    return places;
}

bool Editor::isSlurred() const
{
    const std::vector<SlurPlace> places = slurPlaces();
    return !places.empty() && std::all_of(places.begin(), places.end(), [&](const SlurPlace& p) {
        const std::vector<Slur> slurs = slursOf(m_state.score.voices[p.voice].events);
        return std::find(slurs.begin(), slurs.end(), p.slur) != slurs.end();
    });
}

void Editor::toggleSlur()
{
    const std::vector<SlurPlace> places = slurPlaces();
    if (places.empty())
        return;
    const bool isSet = isSlurred();
    checkpoint();
    for (const auto& [voice, slur] : places)
    {
        std::vector<Event>& events = m_state.score.voices[voice].events;
        if (isSet)
            removeSlurs(events, slur);
        else
            addSlur(events, slur);
    }
    notify();
}

void Editor::toggleFermata()
{
    if (!currentEvent())
        return;
    checkpoint();
    bool isSet = true;
    changeEvents([&](const Event& event) { isSet = isSet && event.hasFermata; });
    changeEvents([&](Event& event) { event.hasFermata = !isSet; });
    notify();
}

bool Editor::canHaveArticulations() const
{
    for (const auto& [voice, range] : currentVoices())
        for (std::size_t i = range.first; i <= range.last; ++i)
            if (!m_state.score.voices[voice].events[i].isRest())
                return true;
    return false;
}

bool Editor::hasArticulation(Articulation articulation) const
{
    for (const auto& [voice, range] : currentVoices())
        for (std::size_t i = range.first; i <= range.last; ++i)
            if (const Event& event = m_state.score.voices[voice].events[i];
                !event.isRest() && event.articulations.count(articulation) == 0)
                return false;
    return canHaveArticulations();
}

void Editor::toggleArticulation(Articulation articulation)
{
    if (!canHaveArticulations())
        return;
    const bool isSet = hasArticulation(articulation);
    checkpoint();
    changeEvents([&](Event& event) {
        if (isSet)
        {
            event.articulations.erase(articulation);
            return;
        }
        if (event.isRest())
            return;
        for (const Articulation other : kArticulations)
            if (excludeEachOther(articulation, other))
                event.articulations.erase(other);
        event.articulations.insert(articulation);
    });
    notify();
}

void Editor::selectMark(const MarkPlace& place)
{
    const auto marks = m_state.score.marks.find(place.measure);
    if (marks == m_state.score.marks.end() || marks->second.count(place.mark) == 0)
        return;
    deselect();
    m_state.startMeasure.reset();
    m_state.mark = place;
    notify();
}

std::string Editor::text() const
{
    if (m_state.mark)
    {
        const auto found = m_state.score.markTexts.find(*m_state.mark);
        return found == m_state.score.markTexts.end() ? std::string() : found->second;
    }
    const auto range = currentRange();
    return range ? events()[range->first].text : std::string();
}

void Editor::setText(const std::string& text)
{
    if (!canHaveText() || text == this->text())
        return;
    checkpoint();
    if (!m_state.mark)
        activeEvents()[currentRange()->first].text = text;
    else if (text.empty())
        m_state.score.markTexts.erase(*m_state.mark);
    else
        m_state.score.markTexts[*m_state.mark] = text;
    notify();
}

std::vector<std::string> Editor::lyrics() const
{
    std::vector<std::string> result;
    result.reserve(kMaxVerses);
    for (int verse = 0; verse < kMaxVerses; ++verse)
        result.push_back(formatLyrics(lyricsOf(events(), verse)).text);
    return result;
}

void Editor::setLyrics(const std::vector<std::string>& verses)
{
    const std::vector<std::string> before = lyrics();
    if (verses == before)
        return;
    checkpoint();
    // The others stay exactly as they are, even if the text cannot express all of it.
    for (std::size_t verse = 0; verse < std::min(verses.size(), before.size()); ++verse)
        if (verses[verse] != before[verse])
            ::setLyrics(activeEvents(), static_cast<int>(verse), parseLyrics(verses[verse]));
    notify();
}

std::size_t Editor::lyricsPosition(int verse) const
{
    const auto range = currentRange();
    const LyricsText lyrics = formatLyrics(lyricsOf(events(), verse));
    const std::vector<std::size_t> notes = sungNotes(events());
    const auto note = static_cast<std::size_t>(
        std::lower_bound(notes.begin(), notes.end(), range ? range->first : 0) - notes.begin());
    return note < lyrics.starts.size() ? lyrics.starts[note] : lyrics.text.size();
}

std::pair<int, int> Editor::measuresForEnding() const
{
    if (m_state.mark && isEnding(m_state.mark->mark))
        for (const Ending& ending : endingsOf(m_state.score))
            if (ending.mark == m_state.mark->mark && ending.first <= m_state.mark->measure
                && ending.last >= m_state.mark->measure)
                return {ending.first, ending.last};
    std::pair<int, int> measures{currentMeasure(), currentMeasure()};
    for (const auto& [voice, range] : selectedVoices())
    {
        measures.first =
            std::min(measures.first, m_state.score.measureAt(timeOf(voice, range.first)));
        measures.second =
            std::max(measures.second, m_state.score.measureAt(timeOf(voice, range.last)));
    }
    return measures;
}

void Editor::toggleEnding(Mark mark)
{
    checkpoint();
    const auto [first, last] = measuresForEnding();
    auto& all = m_state.score.marks;
    bool isSet = true;
    for (int m = first; m <= last; ++m)
        isSet = isSet && all[m].count(mark) > 0;
    for (int m = first; m <= last; ++m)
    {
        for (const Mark ending : kEndings)
            all[m].erase(ending);
        if (!isSet)
            all[m].insert(mark);
        if (all[m].empty())
            all.erase(m);
    }
    notify();
}

void Editor::toggleMark(Mark mark)
{
    if (isEnding(mark))
    {
        toggleEnding(mark);
        return;
    }
    checkpoint();
    const int measure = currentMeasure();
    std::set<Mark>& marks = m_state.score.marks[measure];
    if (marks.erase(mark) == 0)
        marks.insert(mark);
    else
        m_state.score.markTexts.erase({measure, mark});
    if (marks.empty())
        m_state.score.marks.erase(measure);
    notify();
}

std::vector<VoiceEntry> Editor::voiceEntries() const
{
    return entriesOf(m_state.score.voices);
}

void Editor::keepStaffKey(InstrumentKind before)
{
    Score& score = m_state.score;
    if (score.isConcertPitch || score.voices.size() != 1)
        return;
    const InstrumentInfo& from = infoOf(before);
    const InstrumentInfo& to = score.transpositionOf(0);
    if (from.semitones == to.semitones)
        return;
    score.key = to.concertKey(from.writtenKey(score.key));
    for (auto& [measure, key] : score.keyChanges)
        key = to.concertKey(from.writtenKey(key));
    tidyChanges(score);
}

void Editor::setVoices(const std::vector<VoicePlan>& plan)
{
    const int count = static_cast<int>(m_state.score.voices.size());
    if (plan.empty() || plan.size() > static_cast<std::size_t>(kMaxVoices)
        || std::none_of(plan.begin(), plan.end(),
                        [](const VoicePlan& voice) { return voice.entry.isShown; }))
        return;
    // Every voice may be kept once at most, and only one that is there.
    std::vector<bool> kept(static_cast<std::size_t>(count), false);
    for (const VoicePlan& voice : plan)
    {
        if (voice.from >= count || voice.from < -1)
            return;
        if (voice.from >= 0)
        {
            const auto index = static_cast<std::size_t>(voice.from);
            if (kept[index])
                return;
            kept[index] = true;
        }
    }
    std::vector<VoiceEntry> entries;
    entries.reserve(plan.size());
    for (const VoicePlan& voice : plan)
        entries.push_back(voice.entry);
    tidyStaves(entries);
    // Nothing to do if the voices only keep their places and their entries.
    const bool isSame =
        entries == voiceEntries()
        && std::all_of(plan.begin(), plan.end(),
                       [i = 0](const VoicePlan& voice) mutable { return voice.from == i++; });
    if (isSame)
        return;

    const int time = cursorTime();
    checkpoint();
    std::vector<Voice> voices;
    voices.reserve(plan.size());
    std::vector<InstrumentKind> instruments; // the earlier ones
    instruments.reserve(plan.size());
    int active = -1;
    for (const VoicePlan& voice : plan)
    {
        if (voice.from == m_state.voice)
            active = static_cast<int>(voices.size());
        const auto from = static_cast<std::size_t>(voice.from);
        voices.push_back(voice.from < 0 ? Voice{Clef::Bass, {}} : m_state.score.voices[from]);
        instruments.push_back(voices.back().entry.instrument);
        voices.back().entry = entries[voices.size() - 1];
    }
    tidyStaves(voices); // for the clefs
    m_state.score.voices = std::move(voices);
    keepStaffKey(instruments.front());
    // The voices at the other places are different ones now.
    m_state.others.clear();
    m_state.corner.reset();
    m_state.voice = std::max(active, 0);
    const int voice = shownVoiceNear(m_state.voice);
    setPosition(voice, cursorAt(voice, time));
}

void Editor::setVoiceEntries(const std::vector<VoiceEntry>& entries)
{
    std::vector<Voice>& voices = m_state.score.voices;
    if (entries.size() != voices.size() || entries == voiceEntries()
        || std::none_of(entries.begin(), entries.end(),
                        [](const VoiceEntry& entry) { return entry.isShown; }))
        return;
    const int time = cursorTime();
    checkpoint();
    const InstrumentKind before = voices.front().entry.instrument;
    for (std::size_t v = 0; v < voices.size(); ++v)
        voices[v].entry = entries[v];
    tidyStaves(voices);
    keepStaffKey(before);
    std::vector<VoiceSelection>& others = m_state.others;
    others.erase(std::remove_if(others.begin(), others.end(),
                                [&](const VoiceSelection& s) {
                                    return !voices[s.voice].entry.isShown;
                                }),
                 others.end());
    if (const int voice = shownVoiceNear(m_state.voice); voice != m_state.voice)
        setPosition(voice, cursorAt(voice, time));
    else
        notify();
}

void Editor::showAllVoices()
{
    std::vector<VoiceEntry> entries = voiceEntries();
    for (VoiceEntry& entry : entries)
        entry.isShown = true;
    setVoiceEntries(entries);
}

void Editor::showOnlyActiveVoice()
{
    std::vector<VoiceEntry> entries = voiceEntries();
    for (VoiceEntry& entry : entries)
        entry.isShown = false;
    entries[static_cast<std::size_t>(m_state.voice)].isShown = true;
    setVoiceEntries(entries);
}

void Editor::setVolume(int volume)
{
    volume = std::clamp(volume, 0, kFullVolume);
    int& current = m_state.score.voices[m_state.voice].entry.volume;
    if (volume == current)
        return;
    if (m_changingVolume == m_state.voice)
        m_state.revision = ++m_lastRevision;
    else
        checkpoint();
    current = volume;
    m_changingVolume = m_state.voice;
    notify();
}

void Editor::focusActiveVoice()
{
    std::vector<VoiceEntry> entries = voiceEntries();
    for (VoiceEntry& entry : entries)
        entry.volume = kBackgroundVolume;
    entries[static_cast<std::size_t>(m_state.voice)].volume = kFullVolume;
    setVoiceEntries(entries);
}

void Editor::resetVolumes()
{
    std::vector<VoiceEntry> entries = voiceEntries();
    for (VoiceEntry& entry : entries)
        entry.volume = kFullVolume;
    setVoiceEntries(entries);
}

void Editor::setJoinsRests(bool joinsRests)
{
    if (joinsRests == m_state.score.joinsRests)
        return;
    checkpoint();
    m_state.score.joinsRests = joinsRests;
    notify();
}

int Editor::changeTime() const
{
    return m_state.mark ? m_state.score.measureStart(m_state.mark->measure) : selectionTime();
}

void Editor::setClef(Clef clef, Extent extent)
{
    const Voice& active = m_state.score.voices[m_state.voice];
    const int here = changeTime();
    const int start = extent == Extent::FromHere ? here : sectionStart(active.clefChanges, here);
    if (clef == active.clefAt(start))
        return;
    checkpoint();
    const std::vector<int> staves = stavesOf(voiceEntries());
    for (std::size_t v = 0; v < staves.size(); ++v)
        if (staves[v] == staves[static_cast<std::size_t>(m_state.voice)])
        {
            Voice& voice = m_state.score.voices[v];
            setValueAt(voice.clef, voice.clefChanges, start, clef);
        }
    tidyChanges(m_state.score);
    notify();
}

void Editor::setKey(KeySignature key, Extent extent)
{
    Score& score = m_state.score;
    const int here = changeMeasure();
    const int first = extent == Extent::FromHere ? here : sectionStart(score.keyChanges, here);
    if (key == shownKeyAt(first) || std::abs(key.fifths) > KeySignature::kMax)
        return;
    key = score.transpositionOf(static_cast<std::size_t>(m_state.voice)).concertKey(key);
    checkpoint();
    const int start = score.measureStart(first);
    const auto next = score.keyChanges.upper_bound(first);
    const std::optional<int> end = next == score.keyChanges.end()
                                       ? std::nullopt
                                       : std::optional(score.measureStart(next->first));
    setValueAt(score.key, score.keyChanges, first, key);
    tidyChanges(score);
    for (std::size_t v = 0; v < score.voices.size(); ++v)
    {
        const KeySignature staffKey = score.transpositionOf(v).writtenKey(key);
        changePitches(score.voices[v].events, [&](const Pitch& pitch, int time) {
            if (time < start || (end && time >= *end))
                return pitch;
            // Other notes keep the accidental that was chosen for them.
            const Pitch written = staffKey.spell(pitch.midi(), pitch.alter < 0);
            return written.alter == staffKey.alterOf(written.step) ? written : pitch;
        });
    }
    if (const int fifths = shownKeyAt(first).fifths; fifths != 0)
        m_input.preferFlats = fifths < 0;
    notify();
}

bool Editor::transposeTo(KeySignature key, bool isUp)
{
    Score& score = m_state.score;
    if (key == shownKeyAt(0) || std::abs(key.fifths) > KeySignature::kMax)
        return true;
    key = score.transpositionOf(static_cast<std::size_t>(m_state.voice)).concertKey(key);

    int semitones = score.key.semitonesUpTo(key);
    if (!isUp && semitones > 0)
        semitones -= 12;
    for (std::size_t v = 0; v < score.voices.size(); ++v)
        for (const Event& event : score.voices[v].events)
            for (const Pitch& pitch : event.pitches)
                if (!canHave(static_cast<int>(v), score.soundOf(v, pitch) + semitones))
                    return false;

    checkpoint();
    Score before; // only its key signatures
    before.key = score.key;
    before.keyChanges = score.keyChanges;
    const int distance = key.fifths - score.key.fifths;
    score.key = key;
    for (auto& [measure, changed] : score.keyChanges)
        changed = changed.movedBy(distance);
    for (std::size_t v = 0; v < score.voices.size(); ++v)
    {
        const InstrumentInfo& instrument = score.transpositionOf(v);
        changePitches(score.voices[v].events, [&](const Pitch& pitch, int time) {
            const int measure = score.measureAt(time);
            return movedPitch(pitch, semitones, instrument.writtenKey(before.keyAt(measure)),
                              score.voiceKeyAt(v, measure));
        });
    }
    tidyChanges(score);
    if (const int fifths = shownKeyAt(0).fifths; fifths != 0)
        m_input.preferFlats = fifths < 0;
    notify();
    return true;
}

void Editor::setTimeSignature(TimeSignature time, Extent extent)
{
    Score& score = m_state.score;
    const int here = changeMeasure();
    const int first = extent == Extent::FromHere ? here : sectionStart(score.timeChanges, here);
    if (time == score.timeAt(first))
        return;
    checkpoint();
    if (m_state.startMeasure && *m_state.startMeasure > first)
        m_state.startMeasure.reset(); // the voice may reach that bar now
    setValueAt(score.time, score.timeChanges, first, time);
    if (const int upbeat = score.upbeat; first == 0 && upbeat >= time.ticks())
    {
        // There are more bars before the first barline.
        score.upbeat = upbeat % time.ticks();
        moveMarks(1, upbeat / time.ticks() - (score.upbeat > 0 ? 0 : 1));
    }
    tidyChanges(score);
    notify();
}

void Editor::setUpbeat(int ticks)
{
    Score& score = m_state.score;
    if (ticks == score.upbeat || ticks < 0 || ticks >= score.time.ticks())
        return;
    checkpoint();
    m_state.startMeasure.reset();
    if (score.upbeat == 0)
        moveMarks(0, 1);
    else if (ticks == 0)
        moveMarks(0, -1);
    score.upbeat = ticks;
    tidyChanges(score);
    notify();
}

void Editor::moveMarks(int first, int delta)
{
    std::map<int, std::set<Mark>> moved;
    for (const auto& [measure, marks] : m_state.score.marks)
        moved[measure < first ? measure : std::max(0, measure + delta)].insert(marks.begin(),
                                                                             marks.end());
    m_state.score.marks = std::move(moved);

    std::map<MarkPlace, std::string> texts;
    for (const auto& [place, text] : m_state.score.markTexts)
        texts.insert({{place.measure < first ? place.measure : std::max(0, place.measure + delta),
                       place.mark},
                      text});
    m_state.score.markTexts = std::move(texts);
    m_state.mark.reset();
    moveChanges(m_state.score.time, m_state.score.timeChanges, delta);
    moveChanges(m_state.score.key, m_state.score.keyChanges, delta);
}

std::optional<int> Editor::tempoMark() const
{
    const auto mark = m_state.score.tempos.find(selectionTime());
    return mark == m_state.score.tempos.end() ? std::nullopt : std::optional(mark->second);
}

void Editor::setTempo(std::optional<int> tempo)
{
    if (tempo)
        tempo = std::clamp(*tempo, kMinTempo, kMaxTempo);
    const std::optional<int> previous = tempoMark();
    if (tempo == previous)
        return;
    const int time = selectionTime();
    if (tempo && previous && m_changingTempo == time)
        m_state.revision = ++m_lastRevision;
    else
        checkpoint();
    if (tempo)
        m_state.score.tempos[time] = *tempo;
    else
        m_state.score.tempos.erase(time);
    m_changingTempo = time;
    notify();
}

void Editor::setPaper(PaperSize paper)
{
    if (paper == m_state.score.paper)
        return;
    checkpoint();
    m_state.score.paper = paper;
    notify();
}

void Editor::setHeading(const Heading& heading)
{
    if (heading == m_state.score.heading)
        return;
    checkpoint();
    m_state.score.heading = heading;
    notify();
}

void Editor::load(Score score)
{
    m_undo.clear();
    m_redo.clear();
    m_state = State{};
    m_state.score = std::move(score);
    tidyStaves(m_state.score.voices);
    tidyChanges(m_state.score);
    m_state.voice = shownVoiceNear(0);
    m_state.score.voices[m_state.voice].entry.isShown = true; // at least one always is
    m_state.revision = ++m_lastRevision;
    markSaved();
}

void Editor::restoreUnsaved(Score score)
{
    load(std::move(score));
    m_savedRevision = 0; // no score has this one
    notify();
}

void Editor::markSaved()
{
    m_savedRevision = m_state.revision;
    m_changingTempo.reset(); // undo should lead back to the saved state
    m_changingVolume.reset();
    notify();
}

void Editor::undo()
{
    if (m_undo.empty())
        return;
    restore(m_undo, m_redo);
}

void Editor::redo()
{
    if (m_redo.empty())
        return;
    restore(m_redo, m_undo);
}

Editor::Snapshot Editor::takeSnapshot()
{
    std::vector<Voice>& voices = m_state.score.voices;
    m_shared.resize(voices.size());
    // Set the events aside, so that the state can be copied without them.
    std::vector<std::vector<Event>> events(voices.size());
    for (std::size_t v = 0; v < voices.size(); ++v)
    {
        events[v].swap(voices[v].events);
        if (!m_shared[v] || *m_shared[v] != events[v])
            m_shared[v] = std::make_shared<const std::vector<Event>>(events[v]);
    }
    Snapshot snapshot{m_state, m_shared};
    for (std::size_t v = 0; v < voices.size(); ++v)
        voices[v].events.swap(events[v]);
    return snapshot;
}

void Editor::restore(std::vector<Snapshot>& from, std::vector<Snapshot>& to)
{
    to.push_back(takeSnapshot());
    replaceState(std::move(from.back()));
    from.pop_back();
    notify();
}

void Editor::replaceState(Snapshot snapshot)
{
    m_changingTempo.reset();
    m_changingVolume.reset();
    m_state = std::move(snapshot.state);
    m_shared = std::move(snapshot.events);
    for (std::size_t v = 0; v < m_shared.size(); ++v)
        m_state.score.voices[v].events = *m_shared[v];
}

void Editor::insert(Event event)
{
    checkpoint();
    fillUpToStartMeasure();

    std::vector<Event>& events = activeEvents();
    std::size_t index = m_state.restSelected ? m_state.cursor - 1 : m_state.cursor;
    auto triplet = tripletAt(events, index);
    if (triplet && index > triplet->first && !events[index].isRest())
    {
        index = triplet->last + 1; // no room in it, so go on behind it
        triplet = tripletAt(events, index);
    }
    if (triplet && index == triplet->first && isSilent(events, *triplet))
    {
        joinRests(events, *triplet); // it may become anything
        triplet.reset();
    }
    else if (triplet && !events[index].isRest())
    {
        triplet.reset(); // before it
    }

    // Take as many rests as needed.
    const int start = timeOf(m_state.voice, index);
    NoteValue& value = event.value;
    int available = 0;
    std::size_t end = 0;      // behind these rests
    std::vector<Event> added; // the event, with the rests that complete its triplet
    std::vector<Event> rests; // what is left of the rests
    if (triplet)
    {
        value.triplet = triplet->unit;
        end = collectRests(events, index, *triplet, value.ticks(), available);
        if (value.ticks() > available)
            value = largestValueWithin(available, value.triplet);
        added.push_back(std::move(event));
        const int offset = start - timeOf(m_state.voice, triplet->first);
        rests = tripletRests(offset + added.front().value.ticks(), offset + available,
                             triplet->unit);
    }
    else
    {
        int unit = value.triplet == 0 || value.denominator < kLongestTriplet
                       ? 0
                       : std::min(value.denominator, kShortestTriplet);
        value.triplet = 0;
        const auto length = [&] { return unit != 0 ? tripletTicks(unit) : value.ticks(); };
        end = collectRests(events, index, length(), available);
        if (end > index && available < length() && end < events.size())
        {
            // A shorter triplet, or else none
            while (unit != 0 && unit < kShortestTriplet && length() > available)
                value.denominator = unit *= 2;
            if (length() > available)
            {
                unit = 0;
                value = largestValueWithin(available);
            }
        }
        const int behind = start + length();
        if (unit != 0)
            addTriplet(added, {std::move(event)}, unit);
        else
            added.push_back(std::move(event));
        rests = restsBetween(behind, start + available);
    }

    Event& first = added.front();
    const auto position = [&](std::size_t i) {
        return events.begin() + static_cast<std::ptrdiff_t>(i);
    };
    bool goesOn = false; // whether a slur does
    if (end > index)
    {
        // A corrected note keeps its loudness.
        if (first.dynamic == Dynamic::None)
            first.dynamic = events[index].dynamic;
        first.hairpin = events[index].hairpin;
        takeAnnotations(first, position(index), position(end));
        first.isSlurred = events[index].isSlurred;
        first.startsSlur = events[index].startsSlur;
        goesOn = first.isSlurred && events[end - 1].isSlurred;
        events.erase(position(index), position(end));
    }
    else if (index > 0 && index < events.size())
    {
        if (events[index - 1].hairpin == events[index].hairpin)
            first.hairpin = events[index].hairpin; // inserted within a hairpin
        first.isSlurred = events[index - 1].isSlurred;
        goesOn = first.isSlurred;
        events[index - 1].ties.clear();
    }
    added.insert(added.end(), rests.begin(), rests.end());
    for (Event& each : added)
    {
        each.hairpin = added.front().hairpin;
        each.isSlurred = added.front().isSlurred;
    }
    added.back().isSlurred = goesOn;
    events.insert(position(index), added.begin(), added.end());

    m_state.cursor = index + 1;
    deselect(); // so that the next input adds another one
    notify();
}

void Editor::checkpoint()
{
    m_undo.push_back(takeSnapshot());
    m_redo.clear();
    m_state.corner.reset(); // events may move
    m_changingTempo.reset();
    m_changingVolume.reset();
    m_state.revision = ++m_lastRevision;
}

void Editor::notify()
{
    m_typedLetter.reset(); // set again by pressLetter() and pressOctave()
    // Whatever has changed, ties need two notes of the same pitch.
    for (Voice& voice : m_state.score.voices)
        tidyJoins(voice.events);
    if (m_state.mark)
    {
        const auto marks = m_state.score.marks.find(m_state.mark->measure);
        if (marks == m_state.score.marks.end() || marks->second.count(m_state.mark->mark) == 0)
            m_state.mark.reset();
    }
    // While entering triplets, a selected rest only shows where the next one goes.
    if (m_input.change && selection()
        && !(m_input.value.triplet != 0 && currentEvent()->isRest()
             && currentEvent()->value.triplet == 0))
        m_input.value = currentEvent()->value;
    if (onChange)
        onChange();
}
