#pragma once

#include "core/Score.h"

#include <optional>
#include <vector>

/// @file
/// @brief Planning which notes sound, when and how loud, if a score is played.

/// @brief What to consider when a score is played.
struct PlaybackOptions
{
    bool allVoices = false; ///< Play hidden voices, too.
    bool loudness = true;   ///< Follow the loudness markings, hairpins and accents.
    bool jumps = true;      ///< Follow repeats, "D.S. al Coda" and "D.C. al Coda".
};

/// @brief A note to be played.
struct PlannedNote
{
    int start = 0;      ///< In ticks from the start of the playback.
    int duration = 0;   ///< In ticks.
    int midi = 0;       ///< MIDI number of the key.
    int voice = 0;      ///< Index of the voice.
    float strength = 0; ///< How hard the key is pressed, from 0 to 1.
};

/// @brief The strength of notes without loudness markings.
constexpr float kNormalStrength = 0.65f;

/// @brief How long notes under a slur last beyond the start of the next one, in ticks.
constexpr int kLegatoOverlap = 6;

/// @brief A stretch of the score that is played without a jump. Times are in ticks.
struct PlayedSection
{
    int start = 0;  ///< Where it starts in the score.
    int end = 0;    ///< Where it ends in the score.
    int offset = 0; ///< When it starts in the playback.
};

/// @brief A tempo and when it begins.
struct TempoChange
{
    int time = 0;              ///< In ticks from the start of the playback.
    int tempo = kDefaultTempo; ///< Quarter notes per minute.
};

/// @brief Everything needed to play a score, except for the tempos.
struct Playback
{
    std::vector<PlannedNote> notes;      ///< The notes, sorted by start.
    std::vector<PlayedSection> sections; ///< Where they come from, in the order played.
};

/// @brief Plans what sounds when a score is played.
///
/// Tied notes become a single one. Those under a slur overlap a little, and those with a staccato
/// are shorter.
/// @param score     The score.
/// @param startTick Where to start, in ticks. Notes that began earlier are left out.
/// @param options   What to consider.
/// @return The notes and the sections of the score that they come from.
Playback planPlayback(const Score& score, int startTick, const PlaybackOptions& options);

/// @brief Finds the place in the score that is being played.
/// @param sections The sections, as returned by planPlayback().
/// @param time     Time in ticks from the start of the playback.
/// @return Time in ticks from the start of the score, at most the last tick that is played; nothing
///         without any sections.
std::optional<int> scoreTimeAt(const std::vector<PlayedSection>& sections, int time);

/// @brief Finds the tempos while sections of a score are played.
///
/// After a jump, the tempo is the one written for that place. It is slower while a fermata is
/// held, so that all voices wait for it.
/// @param score     The score.
/// @param sections  The sections, as returned by planPlayback().
/// @param allVoices See PlaybackOptions::allVoices.
/// @return The tempos, sorted by time.
std::vector<TempoChange> planTempos(const Score& score, const std::vector<PlayedSection>& sections,
                                    bool allVoices = false);
