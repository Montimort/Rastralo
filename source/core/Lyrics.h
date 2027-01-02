#pragma once

#include "core/Score.h"

#include <cstddef>
#include <string>
#include <vector>

/// @brief Finds the notes that can have a syllable: no rests, and none that only go on sounding.
/// @param events The events of a voice.
/// @return Their indices.
std::vector<std::size_t> sungNotes(const std::vector<Event>& events);

/// @brief Divides a text into syllables.
///
/// Spaces and "-" separate syllables, "~" is a space within one, "_" holds a syllable for another
/// note, "*" leaves a note out, and "*5" leaves out five.
/// @param text The text in UTF-8, may have several lines.
/// @return A syllable for each note; those without a text that are not held stand for none.
std::vector<Syllable> parseLyrics(const std::string& text);

/// @brief A text as the user types it.
struct LyricsText
{
    std::string text;                ///< The text in UTF-8, see parseLyrics().
    std::vector<std::size_t> starts; ///< Where in the text each syllable starts, in bytes.
};

/// @brief Joins syllables to a text, the reverse of parseLyrics().
/// @param syllables One for each note.
/// @return The text. Missing syllables at the end are not in it.
LyricsText formatLyrics(const std::vector<Syllable>& syllables);

/// @brief Collects the syllables of a verse.
/// @param events The events of a voice.
/// @param verse  The verse, from 0.
/// @return One for each of the sungNotes().
std::vector<Syllable> lyricsOf(const std::vector<Event>& events, int verse);

/// @brief Replaces a verse.
/// @param events    The events of a voice.
/// @param verse     The verse, from 0.
/// @param syllables One for each of the sungNotes(). The remaining notes get none, and those that
///                  are left over are ignored.
void setLyrics(std::vector<Event>& events, int verse, const std::vector<Syllable>& syllables);
