#include "core/Lyrics.h"

#include <algorithm>
#include <optional>
#include <sstream>

namespace
{
constexpr std::size_t kMostLeftOut = 10000; ///< Limit for the number in "*5".
constexpr std::size_t kShortened = 3;       ///< From so many notes on, "*3" is written.

/// @brief Reads a word that stands for notes without a syllable.
/// @param word The word.
/// @return The number of notes; nothing for other words.
std::optional<std::size_t> leftOut(const std::string& word)
{
    if (word == "*")
        return 1;
    if (word.size() < 2 || word.size() > 6 || word.front() != '*'
        || !std::all_of(word.begin() + 1, word.end(), [](char c) { return c >= '0' && c <= '9'; }))
        return std::nullopt;
    return std::min<std::size_t>(std::stoul(word.substr(1)), kMostLeftOut);
}

/// @brief Replaces characters that have a meaning in the typed text.
/// @param text The text of a syllable.
/// @return A text that looks the same or similar.
std::string typed(const std::string& text)
{
    std::string result;
    for (const char c : text)
    {
        if (c == '-')
            result += "\xe2\x80\x91"; // a hyphen that does not separate
        else
            result += c == ' ' || c == '_' ? '~' : c;
    }
    return result;
}
} // namespace

std::vector<std::size_t> sungNotes(const std::vector<Event>& events)
{
    std::vector<std::size_t> result;
    for (std::size_t i = 0; i < events.size(); ++i)
        if (isSung(events, i))
            result.push_back(i);
    return result;
}

std::vector<Syllable> parseLyrics(const std::string& text)
{
    std::vector<Syllable> result;
    std::optional<std::size_t> last; // the last syllable with a text
    std::string current;
    const auto finish = [&] {
        if (current.find_first_not_of(' ') != std::string::npos)
        {
            last = result.size();
            result.push_back({current});
        }
        current.clear();
    };
    std::istringstream words(text);
    for (std::string word; words >> word;)
    {
        if (const auto count = leftOut(word))
        {
            result.resize(result.size() + *count);
            continue;
        }
        for (const char c : word)
        {
            if (c == '-')
            {
                finish();
                if (last)
                    result[*last].joinsNext = true;
            }
            else if (c == '_')
            {
                finish();
                result.push_back({"", false, true});
            }
            else
            {
                current += c == '~' ? ' ' : c;
            }
        }
        finish();
    }
    return result;
}

LyricsText formatLyrics(const std::vector<Syllable>& syllables)
{
    std::size_t count = syllables.size();
    while (count > 0 && syllables[count - 1].isEmpty())
        --count;

    LyricsText result;
    std::string& text = result.text;
    bool isInWord = false; // whether the next syllable belongs to the word before
    for (std::size_t i = 0; i < count;)
    {
        const Syllable& syllable = syllables[i];
        if (syllable.isEmpty())
        {
            std::size_t end = i;
            while (syllables[end].isEmpty())
                ++end;
            if (!text.empty() && text.back() != ' ')
                text += ' ';
            const bool isShortened = end - i >= kShortened;
            const std::string number = std::to_string(end - i);
            const std::size_t start = text.size();
            for (; i < end; ++i)
            {
                result.starts.push_back(isShortened ? start : text.size());
                if (!isShortened)
                    text += i + 1 < end ? "* " : "*";
            }
            if (isShortened)
                text += "*" + number;
            text += ' ';
            continue;
        }
        if (syllable.isHeld)
        {
            result.starts.push_back(text.size());
            text += '_';
        }
        else
        {
            if (!isInWord && !text.empty() && text.back() != ' ')
                text += ' ';
            result.starts.push_back(text.size());
            text += typed(syllable.text);
            if (syllable.joinsNext)
                text += '-';
            isInWord = syllable.joinsNext;
        }
        ++i;
    }
    return result;
}

std::vector<Syllable> lyricsOf(const std::vector<Event>& events, int verse)
{
    std::vector<Syllable> result;
    for (const std::size_t i : sungNotes(events))
    {
        const auto found = events[i].lyrics.find(verse);
        result.push_back(found == events[i].lyrics.end() ? Syllable{} : found->second);
    }
    return result;
}

void setLyrics(std::vector<Event>& events, int verse, const std::vector<Syllable>& syllables)
{
    const std::vector<std::size_t> notes = sungNotes(events);
    for (std::size_t n = 0; n < notes.size(); ++n)
    {
        std::map<int, Syllable>& lyrics = events[notes[n]].lyrics;
        if (n < syllables.size() && !syllables[n].isEmpty())
            lyrics[verse] = syllables[n];
        else
            lyrics.erase(verse);
    }
}
