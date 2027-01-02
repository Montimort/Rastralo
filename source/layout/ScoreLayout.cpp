#include "layout/ScoreLayout.h"

#include "layout/Glyphs.h"

#include <wx/arrstr.h>
#include <wx/brush.h>
#include <wx/font.h>
#include <wx/pen.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <map>
#include <numeric>
#include <set>
#include <tuple>
#include <utility>

namespace
{
constexpr double kSpace = ScoreLayout::kSpace;     ///< Distance between staff lines.
constexpr double kClefWidth = 4.2 * kSpace;        ///< Space for the clef.
constexpr double kTimeWidth = 2.6 * kSpace;        ///< Space for the time signature.
constexpr double kBarPadding = 1.2 * kSpace;       ///< Space between a barline and the first note.
constexpr double kAccidentalWidth = 1.15 * kSpace; ///< Space for each accidental.
constexpr double kClefChangeWidth = 2.9 * kSpace;  ///< Space for a clef within a line.
constexpr double kSignatureGap = 0.7 * kSpace;     ///< Space before signatures within a line.
constexpr double kStemLength = 3.5 * kSpace;       ///< Usual length of a stem.

const wxColour kInk(20, 20, 20);     ///< Colour of the music.
const wxColour kHint(160, 160, 160); ///< Colour of hints that are not printed.

constexpr double kTitleSize = 3.6 * kSpace;    ///< Font size of the title.
constexpr double kSubtitleSize = 2.2 * kSpace; ///< Font size of the subtitle.
constexpr double kTextSize = 1.9 * kSpace;     ///< Font size of the composer and other text.
constexpr double kNameSize = 1.9 * kSpace;     ///< Font size of the names of voices.
constexpr double kLineSpacing = 1.35;          ///< Height of a line for a font size of 1.

/// @brief Calculates the height of a text in the heading.
/// @param text The text, may have several lines.
/// @param size Font size.
/// @return The height; 0 if there is no text.
double textHeight(const std::string& text, double size)
{
    if (text.empty())
        return 0;
    return static_cast<double>(1 + std::count(text.begin(), text.end(), '\n')) * size
           * kLineSpacing;
}

/// @brief Calculates the space needed for a heading.
/// @param heading The heading.
/// @return The height; 0 if it is empty.
double headingHeight(const Heading& heading)
{
    return textHeight(heading.title, kTitleSize) + textHeight(heading.subtitle, kSubtitleSize)
           + std::max(textHeight(heading.composer, kTextSize), textHeight(heading.text, kTextSize));
}

/// @brief Draws the lines of a text from y downwards.
/// @param gc        Where to draw.
/// @param text      The text, may have several lines.
/// @param x         Where the lines are aligned.
/// @param y         Top of the first line.
/// @param size      Font size.
/// @param alignment 0 starts at x, 0.5 centres on it, 1 ends there.
/// @param maxWidth  Lines wider than this are drawn smaller.
/// @param style     The font, without its size.
/// @param colour    The colour.
void drawText(wxGraphicsContext& gc, const wxString& text, double x, double y, double size,
              double alignment, double maxWidth, const wxFontInfo& style, const wxColour& colour)
{
    for (const wxString& line : wxSplit(text, '\n', '\0'))
    {
        const auto setSize = [&](double pixels) {
            wxFont font(style);
            font.SetPixelSize(wxSize(0, std::max(1, static_cast<int>(pixels))));
            gc.SetFont(font, colour);
        };
        double width = 0, height = 0;
        setSize(size);
        gc.GetTextExtent(line, &width, &height);
        if (width > maxWidth)
        {
            setSize(size * maxWidth / width);
            gc.GetTextExtent(line, &width, &height);
        }
        gc.DrawText(line, x - alignment * width, y + (size * kLineSpacing - height) / 2);
        y += size * kLineSpacing;
    }
}

/// @brief Estimates the width of a text above the music or a name.
///
/// This does not depend on the installed fonts, so that a score has the same line breaks
/// everywhere. Names that need more are drawn smaller.
/// @param text The text in UTF-8.
/// @param size Font size.
/// @return The width.
double textWidth(const std::string& text, double size)
{
    double width = 0;
    for (const wxUniChar c : wxString::FromUTF8(text))
        width += c.GetValue() < 0x1100 ? 0.6 : 1.05; // East Asian characters are wider
    return width * size;
}

constexpr double kFingeringSize = 1.6 * kSpace; ///< Font size of fingerings.
constexpr double kFingeringRow = 1.8 * kSpace;  ///< Height of a line of fingerings.
constexpr double kFingeringGap = 1.1 * kSpace;  ///< Least space between two fingerings.
constexpr double kValveWidth = 0.58 * kFingeringSize; ///< From one number of a fingering to the next.

/// @brief Calculates the space for a fingering.
/// @param text The fingering, see fingeringOf().
/// @return The width. The numbers are close together, so that they look like one sign.
double fingeringWidth(const std::string& text)
{
    return static_cast<double>(text.size() - std::count(text.begin(), text.end(), ' '))
           * kValveWidth;
}

constexpr double kLyricsSize = 1.7 * kSpace; ///< Font size of lyrics.
constexpr double kLyricsRow = 2.3 * kSpace;  ///< Height of a row of lyrics.
constexpr double kWordGap = 0.7 * kSpace;    ///< Least space between two words.
constexpr double kHyphenGap = 1.3 * kSpace;  ///< Least space between syllables of a word.
constexpr double kHyphenWidth = 0.6 * kSpace; ///< Length of a hyphen.
constexpr double kHeadCentre = 0.9 * kSpace; ///< From the left of the heads to their centre.

/// @brief Estimates the width of a syllable, more closely than textWidth().
///
/// Too much space between notes is easier to see than above them.
/// @param text The text in UTF-8.
/// @return The width, for a wide font.
double syllableWidth(const std::string& text)
{
    const wxString narrow = "iljtfrI.,;:!?'()| ";
    const wxString wide = "mwMWQOGD";
    double width = 0;
    for (const wxUniChar c : wxString::FromUTF8(text))
    {
        if (c.GetValue() >= 0x1100 && (c.GetValue() < 0x2000 || c.GetValue() > 0x206f))
            width += 1.05; // East Asian characters
        else if (c == 0x2019 || narrow.Find(c) != wxNOT_FOUND)
            width += 0.42;
        else if (wide.Find(c) != wxNOT_FOUND)
            width += 0.95;
        else
            width += wxIsupper(c) ? 0.75 : 0.62;
    }
    return width * kLyricsSize;
}

/// @brief Finds the pitch on the lowest staff line.
/// @param clef The clef of the staff.
/// @return Diatonic position, see Pitch::step.
int bottomLineStep(Clef clef)
{
    return clef == Clef::Treble ? 30 /* E4 */ : 18 /* G2 */;
}

/// @brief Calculates the space for the accidentals of a symbol.
/// @param part The symbol.
/// @return Width left of the note heads.
double accidentalSpace(const Part& part)
{
    const auto shown = std::count_if(part.accidentals.begin(), part.accidentals.end(),
                                     [](const auto& a) { return a.has_value(); });
    return static_cast<double>(shown) * kAccidentalWidth;
}

/// @brief How a note of the lower voice makes room for one of the upper voice at the same time.
struct Clash
{
    double shift = 0;         ///< How far the lower one moves to the right.
    bool sharesHead = false;  ///< Whether both have a head in common instead.
};

/// @brief Compares notes of two voices on the same staff that start together.
/// @param upper      Pitches of the upper voice, from low to high.
/// @param upperValue Their length.
/// @param lower      Pitches of the lower voice, from low to high.
/// @param lowerValue Their length.
/// @return What has to be done.
Clash clashOf(const std::vector<Pitch>& upper, const NoteValue& upperValue,
              const std::vector<Pitch>& lower, const NoteValue& lowerValue)
{
    const int distance = upper.front().step - lower.back().step;
    if (distance >= 2)
        return {};
    // Whole and half notes have heads of their own.
    const auto head = [](const NoteValue& value) { return std::min(value.denominator, 4); };
    if (upper.front() == lower.back() && head(upperValue) == head(lowerValue)
        && upperValue.dotted == lowerValue.dotted)
        return {0, true};
    const double wider =
        upperValue.denominator == 1 || lowerValue.denominator == 1 ? 0.45 * kSpace : 0;
    // Where the voices cross, the stems need some space between them.
    return {(distance < 0 ? 1.5 : 1.25) * kSpace + wider, false};
}

/// @brief All parts of a measure starting at the same tick.
struct Column
{
    std::map<std::size_t, Clash> clashes; ///< By index of the lower voice's part.
    std::size_t begin = 0;  ///< Index of the first part.
    std::size_t end = 0;    ///< Index behind the last part.
    std::size_t clefs = 0;  ///< The most clefs on a staff that change before it.
    double syllables = 0;   ///< Space for long syllables, before the accidentals.
    double accidentals = 0; ///< Space left of the heads, behind the clefs.
    double notes = 0;       ///< Space from the heads to the next column.
};

/// @brief The changes of a clef in a span of time.
using ClefChanges = std::vector<std::pair<int, Clef>>;

/// @brief Finds changes of a clef.
/// @param voice The voice.
/// @param start Start in ticks from the start of the score.
/// @param end   End in ticks, which is not included.
/// @return The changes with their times.
ClefChanges clefsWithin(const Voice& voice, int start, int end)
{
    return {voice.clefChanges.lower_bound(start),
            voice.clefChanges.lower_bound(std::max(start, end))};
}

/// @brief Finds the most changes of a clef that any staff has in a span of time.
/// @param score The score.
/// @param start Start in ticks from the start of the score.
/// @param end   End in ticks, which is not included.
/// @return Their number.
std::size_t mostClefs(const Score& score, int start, int end)
{
    std::size_t most = 0;
    for (const Voice& voice : score.voices)
        most = std::max(most, clefsWithin(voice, start, end).size());
    return most;
}

/// @brief Finds the time from which on clefs are written before the barline.
/// @param score   The score.
/// @param measure The measure before this barline.
/// @param number  Its index.
/// @return Just after the start of its last symbol, or of an empty measure; in ticks from the
///         start of the score.
int lastClefsFrom(const Score& score, const Measure& measure, std::size_t number)
{
    return score.measureStart(static_cast<int>(number)) + 1
           + (measure.parts.empty() ? 0 : measure.parts.back().tick);
}

/// @brief Calculates the space for the clefs before a barline.
/// @param score   The score.
/// @param measure The measure before it.
/// @param number  Its index.
/// @return The natural width.
double lastClefsWidth(const Score& score, const Measure& measure, std::size_t number)
{
    const int end = score.measureStart(static_cast<int>(number) + 1) + 1;
    return static_cast<double>(mostClefs(score, lastClefsFrom(score, measure, number), end))
           * kClefChangeWidth;
}

/// @brief Moves columns apart so that syllables do not touch each other or the barlines.
/// @param score   The score.
/// @param measure The measure.
/// @param columns Its columns, which are changed.
void spreadForLyrics(const Score& score, const Measure& measure, std::vector<Column>& columns)
{
    std::map<std::pair<int, int>, double> ends; // of the last syllable, by voice and verse
    double left = 0;     // of the column
    double farthest = 0; // right end of all syllables
    for (std::size_t c = 0; c < columns.size(); ++c)
    {
        Column& column = columns[c];
        left += static_cast<double>(column.clefs) * kClefChangeWidth;
        std::vector<std::pair<std::pair<int, int>, std::pair<double, double>>> found;
        double missing = 0;
        for (std::size_t i = column.begin; i < column.end; ++i)
        {
            const Part& part = measure.parts[i];
            if (part.continuation)
                continue;
            const Event& event =
                score.voices[static_cast<std::size_t>(part.voice)].events[part.event];
            const auto clash = column.clashes.find(i);
            const double x = left + column.accidentals + kHeadCentre
                             + (clash != column.clashes.end() ? clash->second.shift : 0);
            for (const auto& [verse, syllable] : event.lyrics)
            {
                if (syllable.text.empty())
                    continue;
                const double half = syllableWidth(syllable.text) / 2;
                const std::pair<int, int> place{part.voice, verse};
                const auto before = ends.find(place);
                const double free = before != ends.end() ? before->second
                                                         : kWordGap / 2 - kBarPadding;
                missing = std::max(missing, free - (x - half));
                found.push_back({place, {x + half, syllable.joinsNext ? kHyphenGap : kWordGap}});
            }
        }
        (c > 0 ? columns[c - 1].notes : column.syllables) += missing;
        left += missing;
        for (const auto& [place, end] : found)
        {
            ends[place] = end.first + missing + end.second;
            farthest = std::max(farthest, end.first + missing);
        }
        left += column.accidentals + column.notes;
    }
    if (!ends.empty())
        columns.back().notes += std::max(0.0, farthest + kWordGap / 2 - left);
}

/// @brief Groups the parts of a measure into columns and finds their natural widths.
/// @param score   The score.
/// @param measure The measure.
/// @param number  Its index.
/// @return The columns from left to right.
std::vector<Column> buildColumns(const Score& score, const Measure& measure, std::size_t number)
{
    const int start = score.measureStart(static_cast<int>(number));
    const auto pitchesOf = [&](const Part& part) -> const std::vector<Pitch>& {
        return score.voices[static_cast<std::size_t>(part.voice)].events[part.event].pitches;
    };
    const std::vector<Part>& parts = measure.parts;
    const int measureEnd = *std::max_element(measure.ticks.begin(), measure.ticks.end());
    std::vector<Column> columns;
    for (std::size_t begin = 0; begin < parts.size();)
    {
        Column column;
        column.begin = begin;
        column.end = begin;
        // A clef at the start of the bar is before the barline.
        const int previous = begin > 0 ? parts[begin - 1].tick : 0;
        column.clefs = mostClefs(score, start + previous + 1, start + parts[begin].tick + 1);
        bool dotted = false;
        double shift = 0;
        double fingering = 0; // the widest one
        for (; column.end < parts.size() && parts[column.end].tick == parts[begin].tick;
             ++column.end)
        {
            const Part& part = parts[column.end];
            double accidentals = accidentalSpace(part);
            dotted = dotted || part.value.dotted;
            if (!part.continuation)
                fingering = std::max(
                    fingering, fingeringWidth(fingeringAt(
                                   score, static_cast<std::size_t>(part.voice), part.event)));
            // The upper voice comes first.
            const Part* upper = column.end > begin ? &parts[column.end - 1] : nullptr;
            if (part.side == Side::Lower && upper && upper->side == Side::Upper
                && upper->voice == part.voice - 1 && !pitchesOf(part).empty()
                && !pitchesOf(*upper).empty())
            {
                const Clash clash =
                    clashOf(pitchesOf(*upper), upper->value, pitchesOf(part), part.value);
                column.clashes[column.end] = clash;
                shift = std::max(shift, clash.shift);
                if (accidentals > 0)
                    accidentals += accidentalSpace(*upper);
            }
            column.accidentals = std::max(column.accidentals, accidentals);
        }

        const int next = column.end < parts.size() ? parts[column.end].tick : measureEnd;
        const int duration = next - parts[begin].tick;
        double spaces = 2.5;
        if (duration >= kTicksPerWhole)
            spaces = 6.5;
        else if (duration >= kTicksPerWhole / 2)
            spaces = 5.0;
        else if (duration >= kTicksPerWhole / 4)
            spaces = 3.8;
        else if (duration >= kTicksPerWhole / 8)
            spaces = 3.0;
        spaces += dotted ? 0.7 : 0.0;
        column.notes = spaces * kSpace + shift;
        // The next one may be the widest.
        if (fingering > 0)
            column.notes = std::max(
                column.notes, (fingering + fingeringWidth("1 2 3")) / 2 + kFingeringGap + shift);

        begin = column.end;
        columns.push_back(column);
    }
    spreadForLyrics(score, measure, columns);
    return columns;
}

constexpr double kBeamThickness = 0.5 * kSpace; ///< Thickness of a beam.
constexpr double kBeamDistance = 0.78 * kSpace; ///< From one beam to the next one at a stem.
constexpr double kDynamicSize = 2.1 * kSpace;   ///< Font size of loudness markings.
constexpr double kMarkSize = 1.9 * kSpace;      ///< Font size of jumps such as "D.C. al Coda".
constexpr double kTempoSize = 1.6 * kSpace;     ///< Font size of tempo marks.
constexpr double kJoinedWidth = 14 * kSpace;    ///< Natural width of joined bars of rest.
constexpr double kSignWidth = 2.8 * kSpace;     ///< Space for a segno or coda.
constexpr double kRepeatWidth = 1.2 * kSpace;   ///< Additional space for a repeat in a bar.
constexpr double kEndingSize = 1.6 * kSpace;    ///< Font size of the numbers of endings.
constexpr double kEndingHeight = 2 * kSpace;    ///< Height of the brackets of endings.
constexpr double kElementTextSize = 1.7 * kSpace; ///< Font size of texts above notes and signs.
constexpr double kTextRow = 2.2 * kSpace;       ///< Height of a line of such texts.
constexpr double kBarNumberSize = 1.5 * kSpace; ///< Font size of the bar numbers.
constexpr double kTripletSize = 1.5 * kSpace;   ///< Font size of the numbers of triplets.
constexpr double kTripletHalf = 0.75 * kSpace;  ///< Half the height of these numbers.
constexpr double kArticulationGap = 0.4 * kSpace; ///< Space between a note and its signs.
constexpr double kFermataWidth = 2.6 * kSpace;  ///< Width of a fermata.
constexpr double kFermataHeight = 1.4 * kSpace; ///< Height of a fermata.

/// @brief Calculates the natural width of the notes in a measure.
/// @param score   The score.
/// @param measure The measure.
/// @param number  Its index.
/// @return The width; an empty measure has some, too.
double notesWidth(const Score& score, const Measure& measure, std::size_t number)
{
    double width = kBarPadding;
    for (const Column& column : buildColumns(score, measure, number))
        width += static_cast<double>(column.clefs) * kClefChangeWidth + column.syllables
                 + column.accidentals + column.notes;
    return std::max(width, 6 * kSpace);
}

/// @brief Moves note heads of a chord apart that would overlap.
///
/// Heads a second apart cannot share a column; every other one moves across the stem.
/// @param pitches     Pitches of the chord, from low to high.
/// @param stemUp      Direction of the stem.
/// @param denominator Note value; whole notes have wider heads.
/// @return How far to move each head to the right, or to the left if negative.
std::vector<double> headOffsets(const std::vector<Pitch>& pitches, bool stemUp,
                                int denominator)
{
    const std::size_t count = pitches.size();
    const double shift = (denominator == 1 ? 1.6 : 1.15) * kSpace;
    std::vector<double> offsets(count, 0.0);
    bool previousShifted = false;
    for (std::size_t n = 1; n < count; ++n)
    {
        const std::size_t i = stemUp ? n : count - 1 - n;
        const std::size_t previous = stemUp ? i - 1 : i + 1;
        previousShifted =
            !previousShifted && std::abs(pitches[i].step - pitches[previous].step) <= 1;
        if (previousShifted)
            offsets[i] = stemUp ? shift : -shift;
    }
    return offsets;
}
} // namespace

double ScoreLayout::repeatWidth(std::size_t number, Mark mark) const
{
    const auto marks = m_score.marks.find(static_cast<int>(number));
    return marks != m_score.marks.end() && marks->second.count(mark) > 0 ? kRepeatWidth : 0;
}

double ScoreLayout::naturalWidth(const Measure& measure, std::size_t number) const
{
    double marksWidth = 0;
    const auto marks = m_score.marks.find(static_cast<int>(number));
    if (marks != m_score.marks.end())
        for (const Mark mark : marks->second)
            if (!isRepeat(mark) && !isEnding(mark))
                marksWidth += kSignWidth
                              + static_cast<double>(std::strlen(markText(mark))) * 0.6 * kMarkSize;
    return std::max(notesWidth(m_score, measure, number), marksWidth)
           + repeatWidth(number, Mark::RepeatStart) + repeatWidth(number, Mark::RepeatEnd)
           + lastClefsWidth(m_score, measure, number);
}

bool ScoreLayout::hasBrace(const Instrument& instrument) const
{
    return m_staves[instrument.last] > m_staves[instrument.first];
}

double ScoreLayout::nameGap() const
{
    // Brace and bracket are in between.
    const bool hasBraces = std::any_of(m_instruments.begin(), m_instruments.end(),
                                       [this](const Instrument& i) { return hasBrace(i); });
    const bool hasBracket = m_instruments.size() > 1;
    return (hasBraces && hasBracket ? 3.5 : hasBraces ? 2.6 : hasBracket ? 1.6 : 1) * kSpace;
}

double ScoreLayout::namesWidth() const
{
    double widest = 0;
    for (const Voice& voice : m_score.voices)
        widest = std::max(widest, textWidth(voice.entry.name, kNameSize));
    // Even a very long name leaves most of the line for the music.
    return widest > 0 ? std::min(widest + nameGap(), 0.3 * (m_width - 2 * kMargin)) : 0;
}

void ScoreLayout::drawNames(wxGraphicsContext& gc, const System& system) const
{
    const double right = system.left - nameGap();
    for (std::size_t v = 0; v < system.staffBottoms.size(); ++v)
        if (const std::string& name = m_score.voices[v].entry.name; !name.empty())
        {
            // Two names at the same staff stand below each other.
            const auto hasName = [&](std::size_t other) {
                return other < m_score.voices.size()
                       && isSameStaff(static_cast<int>(v), static_cast<int>(other))
                       && !m_score.voices[other].entry.name.empty();
            };
            const double height = kNameSize * kLineSpacing;
            const double shift = v > 0 && hasName(v - 1) ? height / 2
                                 : hasName(v + 1)        ? -height / 2
                                                         : 0;
            drawText(gc, wxString::FromUTF8(name), right,
                     system.staffBottoms[v] - 2 * kSpace - height / 2 + shift, kNameSize, 1,
                     right - kMargin, wxFontInfo().Family(wxFONTFAMILY_ROMAN), kInk);
        }
}

const Event& ScoreLayout::eventOf(const Part& part) const
{
    return m_score.voices[part.voice].events[part.event];
}

double ScoreLayout::yOf(const System& system, int voice, int step, int time) const
{
    return system.staffBottoms[voice]
           - (step - bottomLineStep(m_score.voices[voice].clefAt(time))) * kSpace / 2;
}

int ScoreLayout::bottomStepAt(const PlacedPart& placed) const
{
    return bottomLineStep(m_score.voices[placed.part.voice].clefAt(placed.time));
}

ScoreLayout::PlacedSignature ScoreLayout::signatureOf(std::size_t measure) const
{
    PlacedSignature result;
    result.measure = static_cast<int>(measure);
    if (!m_score.hasSignatureChange(result.measure))
        return result;
    result.right = kSignatureGap;
    if (m_score.keyChanges.count(result.measure) > 0)
    {
        result.changesKey = true;
        // The notes of all staves start behind the widest one.
        double widest = 0;
        for (std::size_t v = 0; v < m_score.voices.size(); ++v)
            widest = std::max(widest,
                              glyphs::keySignatureWidth(keyChangeOf(v, result.measure).key));
        result.right += widest * kSpace;
    }
    if (const auto time = m_score.timeChanges.find(result.measure);
        time != m_score.timeChanges.end())
    {
        result.time = time->second;
        result.right += kTimeWidth;
    }
    return result;
}

ScoreLayout::KeyChange ScoreLayout::keyChangeOf(std::size_t voice, int measure) const
{
    const KeySignature key = m_score.voiceKeyAt(voice, measure);
    // Without sharps or flats, there would be nothing to see.
    if (key.fifths == 0)
        return {m_score.voiceKeyAt(voice, measure - 1), true};
    return {key, false};
}

double ScoreLayout::keyWidthAt(int measure) const
{
    double widest = 0;
    for (std::size_t v = 0; v < m_score.voices.size(); ++v)
        widest = std::max(widest, glyphs::keySignatureWidth(m_score.voiceKeyAt(v, measure)));
    return widest * kSpace;
}

void ScoreLayout::placeLastClefs(System& system, const Measure& measure, std::size_t number,
                                 double right) const
{
    const int end = m_score.measureStart(static_cast<int>(number) + 1) + 1;
    for (std::size_t v = 0; v < m_score.voices.size(); ++v)
    {
        if (!startsStaff(v))
            continue;
        const ClefChanges clefs =
            clefsWithin(m_score.voices[v], lastClefsFrom(m_score, measure, number), end);
        double x = right - (static_cast<double>(clefs.size()) - 0.5) * kClefChangeWidth;
        for (const auto& [time, clef] : clefs)
        {
            system.clefs.push_back({static_cast<int>(v), clef, time, x});
            x += kClefChangeWidth;
        }
    }
}

void ScoreLayout::placeMeasure(System& system, const Measure& measure, std::size_t number,
                               double x, double scale) const
{
    const std::vector<Column> columns = buildColumns(m_score, measure, number);
    const int start = m_score.measureStart(static_cast<int>(number));
    const std::size_t firstPart = system.parts.size();

    std::vector<double> lefts;
    for (const Column& column : columns)
    {
        const double clefsWidth = static_cast<double>(column.clefs) * kClefChangeWidth * scale;
        if (column.clefs > 0)
        {
            const int previous = column.begin > 0 ? measure.parts[column.begin - 1].tick : 0;
            const int tick = measure.parts[column.begin].tick;
            for (std::size_t v = 0; v < m_score.voices.size(); ++v)
            {
                if (!startsStaff(v))
                    continue;
                const ClefChanges clefs =
                    clefsWithin(m_score.voices[v], start + previous + 1, start + tick + 1);
                const double width = kClefChangeWidth * scale;
                double right = x + clefsWidth - width * static_cast<double>(clefs.size());
                for (const auto& [time, clef] : clefs)
                {
                    right += width;
                    // Close to the note that it belongs to
                    system.clefs.push_back(
                        {static_cast<int>(v), clef, time, right - kClefChangeWidth / 2});
                }
            }
        }
        x += clefsWidth + column.syllables * scale;
        lefts.push_back(x);
        for (std::size_t i = column.begin; i < column.end; ++i)
        {
            PlacedPart placed;
            placed.part = measure.parts[i];
            placed.left = x;
            placed.x = x + column.accidentals * scale + kHeadCentre;
            placed.time = start + placed.part.tick;
            const std::vector<Pitch>& pitches = eventOf(placed.part).pitches;
            if (!pitches.empty())
                placed.stemUp = pitches.front().step + pitches.back().step
                                < 2 * (bottomStepAt(placed) + 4);
            if (placed.part.side != Side::Alone)
                placed.stemUp = placed.part.side == Side::Upper;
            if (const auto clash = column.clashes.find(i); clash != column.clashes.end())
            {
                PlacedPart& upper = system.parts.back();
                placed.x += clash->second.shift;
                placed.sharesHead = clash->second.sharesHead;
                if (placed.sharesHead && upper.part.accidentals.front())
                    placed.part.accidentals.back().reset();
                // Accidentals are in the same order as the heads.
                placed.accidentalShift = clash->second.shift;
                upper.accidentalShift = accidentalSpace(placed.part);
                upper.dotShift = clash->second.shift;
            }
            system.parts.push_back(std::move(placed));
        }
        x += (column.accidentals + column.notes) * scale;
    }

    for (std::size_t i = firstPart; i < system.parts.size(); ++i)
    {
        PlacedPart& placed = system.parts[i];
        const int endTick = placed.part.tick + placed.part.value.ticks();
        placed.end = x;
        for (std::size_t c = columns.size(); c-- > 0;)
            if (measure.parts[columns[c].begin].tick >= endTick)
                placed.end = lefts[c];
    }

    for (std::vector<std::size_t> group : beamGroups(m_score, measure))
    {
        for (std::size_t& index : group)
            index += firstPart;
        placeBeams(system, group);
    }

    for (std::size_t i = firstPart; i < system.parts.size(); ++i)
        placeArticulations(system.parts[i]);
    shiftRests(system, firstPart);

    std::map<std::pair<int, std::size_t>, std::vector<std::size_t>> triplets;
    for (std::size_t i = firstPart; i < system.parts.size(); ++i)
        if (const Part& part = system.parts[i].part; part.triplet.unit != 0)
            triplets[{part.voice, part.triplet.first}].push_back(i);
    for (const auto& [place, parts] : triplets)
        placeTriplet(system, parts);
}

double ScoreLayout::PlacedArticulation::outerY() const
{
    return y + (isAbove ? -1 : 1) * glyphs::articulationHalfHeight(articulation, kSpace);
}

void ScoreLayout::placeArticulations(PlacedPart& placed) const
{
    const Event& event = eventOf(placed.part);
    if (event.isRest() || placed.part.continuation)
        return;
    const int bottomStep = bottomStepAt(placed);
    for (const Articulation articulation : event.articulations)
    {
        // At the head, or away from the other voice; marcato is always above if possible.
        PlacedArticulation sign;
        sign.articulation = articulation;
        sign.isAbove = placed.part.side != Side::Alone ? placed.part.side == Side::Upper
                                                       : articulation == Articulation::Marcato
                                                             || !placed.stemUp;
        const double side = sign.isAbove ? -1.0 : 1.0;

        // Beyond the note and the previous sign on this side
        const int step = sign.isAbove ? event.pitches.back().step : event.pitches.front().step;
        double edge = -(step - bottomStep) * kSpace / 2 + side * 0.5 * kSpace;
        if (placed.stemUp == sign.isAbove && placed.part.value.denominator > 1)
            edge = stemTip(placed);
        for (const PlacedArticulation& other : placed.articulations)
            if (other.isAbove == sign.isAbove)
                edge = other.outerY();
        const double half = glyphs::articulationHalfHeight(articulation, kSpace);
        sign.y = edge + side * (kArticulationGap + half);

        if (articulation == Articulation::Accent || articulation == Articulation::Marcato)
        {
            // Never within the staff
            const double outside = half + kArticulationGap;
            sign.y = sign.isAbove ? std::min(sign.y, -4 * kSpace - outside)
                                  : std::max(sign.y, outside);
        }
        else if (const double height = -sign.y / (kSpace / 2); height > -0.5 && height < 8.5)
        {
            // Within the staff in a space, which has an odd height, rather than on a line
            const double space = sign.isAbove ? 2 * std::ceil((height - 1.6) / 2) + 1
                                              : 2 * std::floor((height - 0.4) / 2) + 1;
            sign.y = -space * kSpace / 2;
        }
        placed.articulations.push_back(sign);
    }
}

void ScoreLayout::shiftRests(System& system, std::size_t firstPart) const
{
    for (std::size_t i = firstPart; i < system.parts.size(); ++i)
    {
        PlacedPart& placed = system.parts[i];
        const Part& part = placed.part;
        if (part.side == Side::Alone || !eventOf(part).isRest())
            continue;
        const bool isUpper = part.side == Side::Upper;
        const int direction = isUpper ? 1 : -1;
        // A whole rest hangs from its line, above the centre; a half rest sits on the centre.
        const bool isBlock = part.value.denominator <= 2;
        int shift = isUpper && part.value.denominator == 1 ? 2 : 4;
        const int extent = isBlock && isUpper ? 0 : 3;
        for (std::size_t j = firstPart; j < system.parts.size(); ++j)
        {
            const Part& other = system.parts[j].part;
            const std::vector<Pitch>& pitches = eventOf(other).pitches;
            const bool isTogether = other.tick < part.tick + part.value.ticks()
                                    && part.tick < other.tick + other.value.ticks();
            if (other.voice == part.voice || !isSameStaff(other.voice, part.voice)
                || pitches.empty() || !isTogether)
                continue;
            const int closest = isUpper ? pitches.back().step : pitches.front().step;
            int distance = direction * (closest - bottomStepAt(system.parts[j]) - 4);
            for (const PlacedArticulation& sign : system.parts[j].articulations)
                if (sign.isAbove == isUpper)
                    distance = std::max(distance,
                                        static_cast<int>(std::ceil(
                                            direction * (-sign.outerY() / (kSpace / 2) - 4))));
            shift = std::max(shift, distance + extent + 1);
        }
        shift += shift % 2; // the lines have to match
        placed.restShift = direction * std::min(shift, 16);
    }
}

void ScoreLayout::placeTriplet(System& system, const std::vector<std::size_t>& parts) const
{
    const PlacedPart& first = system.parts[parts.front()];
    const PlacedPart& last = system.parts[parts.back()];
    PlacedTriplet triplet;
    triplet.voice = first.part.voice;

    // At the stems of most notes, where a beam is, too
    int up = 0;
    int down = 0;
    for (const std::size_t i : parts)
        if (!eventOf(system.parts[i].part).isRest())
            ++(system.parts[i].stemUp ? up : down);
    triplet.isAbove = up >= down;
    for (const std::size_t i : parts)
        if (const Side side = system.parts[i].part.side; side != Side::Alone)
            triplet.isAbove = side == Side::Upper;
    const double side = triplet.isAbove ? -1.0 : 1.0;
    const auto outer = [&](double a, double b) {
        return triplet.isAbove ? std::min(a, b) : std::max(a, b);
    };

    triplet.left = first.x - 0.8 * kSpace;
    triplet.right = last.x + 0.8 * kSpace;
    triplet.hasBracket = true;
    if (first.beamedTip && last.beamedTip && parts.size() > 1)
    {
        const double from = glyphs::stemX(first.x, kSpace, first.stemUp);
        const double to = glyphs::stemX(last.x, kSpace, last.stemUp);
        for (const Beam& beam : system.beams)
            if (beam.voice == triplet.voice && beam.stemUp == triplet.isAbove
                && beam.left < from + 0.01 && beam.right > to - 0.01)
                triplet.hasBracket = false;
    }
    if (triplet.hasBracket)
    {
        double edge = triplet.isAbove ? -4 * kSpace : 0;
        for (const std::size_t i : parts)
            for (const wxPoint2DDouble& point : outline(system.parts[i], triplet.isAbove))
                edge = outer(edge, point.m_y);
        triplet.y = edge + side * (kTripletHalf + 0.4 * kSpace);
    }
    else
    {
        triplet.y = (*first.beamedTip + *last.beamedTip) / 2
                    + side * (kTripletHalf + 0.3 * kSpace);
        for (const std::size_t i : parts)
            for (const PlacedArticulation& sign : system.parts[i].articulations)
                if (sign.isAbove == triplet.isAbove)
                    triplet.y =
                        outer(triplet.y, sign.outerY() + side * (kTripletHalf + 0.2 * kSpace));
    }
    system.triplets.push_back(triplet);
}

void ScoreLayout::drawTriplets(wxGraphicsContext& gc, const System& system) const
{
    const wxFontInfo style = wxFontInfo().Family(wxFONTFAMILY_ROMAN).Bold().Italic();
    for (const PlacedTriplet& triplet : system.triplets)
    {
        const double y = system.staffBottoms[triplet.voice] + triplet.y;
        const double middle = (triplet.left + triplet.right) / 2;
        drawText(gc, "3", middle, y - kTripletSize * kLineSpacing / 2, kTripletSize, 0.5, m_width,
                 style, kInk);
        if (!triplet.hasBracket)
            continue;
        gc.SetPen(wxPen(kInk, 1));
        const double hook = y + (triplet.isAbove ? 0.6 : -0.6) * kSpace;
        const double gap = 0.7 * kSpace; // for the number
        gc.StrokeLine(triplet.left, hook, triplet.left, y);
        gc.StrokeLine(triplet.right, hook, triplet.right, y);
        if (triplet.right - triplet.left > 2 * gap)
        {
            gc.StrokeLine(triplet.left, y, middle - gap, y);
            gc.StrokeLine(middle + gap, y, triplet.right, y);
        }
    }
}

void ScoreLayout::placeBeams(System& system, const std::vector<std::size_t>& group) const
{
    const int voice = system.parts[group.front()].part.voice;
    const auto part = [&](std::size_t i) -> PlacedPart& { return system.parts[group[i]]; };
    const auto pitches = [&](std::size_t i) -> const std::vector<Pitch>& {
        return eventOf(part(i).part).pitches;
    };

    // Heights above the lowest staff line, as the clef may change below the beam
    const auto lowest = [&](std::size_t i) {
        return pitches(i).front().step - bottomStepAt(part(i));
    };
    const auto highest = [&](std::size_t i) {
        return pitches(i).back().step - bottomStepAt(part(i));
    };

    // One direction for all, decided by the outermost notes
    int low = lowest(0);
    int high = highest(0);
    int shortest = 8;
    for (std::size_t i = 0; i < group.size(); ++i)
    {
        low = std::min(low, lowest(i));
        high = std::max(high, highest(i));
        shortest = std::max(shortest, part(i).part.value.denominator);
    }
    const Side place = part(0).part.side;
    const bool up =
        place == Side::Alone ? low + high < 2 * 4 : place == Side::Upper;
    const double side = up ? -1.0 : 1.0; // from the heads towards the beam
    const auto x = [&](std::size_t i) { return glyphs::stemX(part(i).x, kSpace, up); };
    const auto outerY = [&](std::size_t i) {
        return -(up ? highest(i) : lowest(i)) * kSpace / 2;
    };

    // The beam follows the outer notes, but never steeply.
    const std::size_t last = group.size() - 1;
    const double rise = std::clamp((outerY(last) - outerY(0)) / 2, -kSpace, kSpace);
    const double slope = rise / (x(last) - x(0));
    const auto offset = [&](std::size_t i) { return slope * (x(i) - x(0)); };
    const double length = (shortest >= 32 ? 3.7 : 3.1) * kSpace;

    // Move it out until every stem is long enough and reaches the middle line.
    double start = outerY(0) + side * length;
    for (std::size_t i = 0; i < group.size(); ++i)
        for (const double tip : {outerY(i) + side * length, -2 * kSpace})
            start = up ? std::min(start, tip - offset(i)) : std::max(start, tip - offset(i));
    const auto tipAt = [&](double at) { return start + slope * (at - x(0)); };

    for (std::size_t i = 0; i < group.size(); ++i)
    {
        part(i).stemUp = up;
        part(i).beamedTip = tipAt(x(i));
    }

    for (int denominator = 8, level = 0; denominator <= shortest; denominator *= 2, ++level)
    {
        const double inset = -side * level * kBeamDistance;
        const auto add = [&](double left, double right) {
            system.beams.push_back(
                {voice, left, tipAt(left) + inset, right, tipAt(right) + inset, up});
        };
        for (std::size_t i = 0; i < group.size(); ++i)
        {
            if (part(i).part.value.denominator < denominator)
                continue;
            std::size_t end = i;
            while (end < last && part(end + 1).part.value.denominator >= denominator)
                ++end;
            if (end > i)
                add(x(i), x(end));
            else if (i == 0)
                add(x(i), x(i) + 1.1 * kSpace); // a single shorter note gets a stub
            else
                add(x(i) - 1.1 * kSpace, x(i));
            i = end;
        }
    }
}

std::vector<ScoreLayout::StaffNeeds> ScoreLayout::staffNeeds(const System& system) const
{
    std::vector<StaffNeeds> result(m_score.voices.size());
    for (const PlacedPart& placed : system.parts)
    {
        StaffNeeds& needs = result[placed.part.voice];
        const Event& event = eventOf(placed.part);
        needs.hasDynamics = needs.hasDynamics || event.dynamic != Dynamic::None
                            || event.hairpin != Hairpin::None;
        if (placed.beamedTip)
        {
            needs.above = std::max(needs.above, -*placed.beamedTip - 5.5 * kSpace);
            needs.below = std::max(needs.below, *placed.beamedTip - 1.5 * kSpace);
        }
        if (event.isRest())
        {
            const double y = -(4 + placed.restShift) * kSpace / 2;
            needs.above = std::max(needs.above, -y - 4 * kSpace);
            needs.below = std::max(needs.below, y);
            continue;
        }
        if (placed.part.side != Side::Alone && placed.part.value.denominator > 1)
        {
            // Stems may lead away from the staff.
            needs.above = std::max(needs.above, -stemTip(placed) - 5.5 * kSpace);
            needs.below = std::max(needs.below, stemTip(placed) - 1.5 * kSpace);
        }
        const int bottomStep = bottomStepAt(placed);
        for (const PlacedArticulation& sign : placed.articulations)
        {
            needs.above = std::max(needs.above, -sign.outerY() - 5.5 * kSpace);
            needs.below = std::max(needs.below, sign.outerY() - 1.5 * kSpace);
        }
        const int topStep = bottomStep + 8;
        needs.above = std::max(needs.above, (event.pitches.back().step - topStep) * kSpace / 2);
        needs.below =
            std::max(needs.below, (bottomStep - event.pitches.front().step) * kSpace / 2);
    }
    for (const PlacedTriplet& triplet : system.triplets)
    {
        StaffNeeds& needs = result[triplet.voice];
        if (triplet.isAbove)
            needs.above = std::max(needs.above, -triplet.y + kTripletHalf - 6 * kSpace);
        else
            needs.below = std::max(needs.below, triplet.y + kTripletHalf - 1.5 * kSpace);
    }
    for (const PlacedSlur& slur : system.slurs)
    {
        StaffNeeds& needs = result[slur.voice];
        const double middle = slur.yAt((slur.left + slur.right) / 2);
        for (const double y : {slur.leftY, slur.rightY, middle})
        {
            needs.above = std::max(needs.above, -y - 5.5 * kSpace);
            needs.below = std::max(needs.below, y - 1.5 * kSpace);
        }
    }
    const auto needsTop = [&](int voice, double top) {
        result[voice].above = std::max(result[voice].above, -top - 6 * kSpace);
    };
    for (const PlacedFingering& fingering : system.fingerings)
        needsTop(fingering.voice, fingering.y - kFingeringRow / 2);
    for (const PlacedFermata& fermata : system.fermatas)
        needsTop(fermata.voice, fermata.y - kFermataHeight);
    for (const PlacedText& text : system.texts)
        if (text.voice >= 0)
            needsTop(text.voice, text.y - kTextRow / 2);
    return result;
}

ScoreLayout::ScoreLayout(const Score& score, double width, Purpose purpose)
    : m_score(sheetOf(score)), m_voices(shownVoices(score)),
      m_hasHiddenVoices(m_voices.size() < score.voices.size()), m_purpose(purpose), m_width(width)
{
    // Without the hidden voices, a staff could seem to belong to another name.
    for (const Instrument& instrument : instrumentsOf(score.voices))
    {
        std::optional<Instrument> shown;
        for (std::size_t v = 0; v < m_voices.size(); ++v)
            if (const auto voice = static_cast<std::size_t>(m_voices[v]);
                voice >= instrument.first && voice <= instrument.last)
                shown = Instrument{shown ? shown->first : v, v};
        if (shown)
            m_instruments.push_back(*shown);
    }

    m_staves = stavesOf(entriesOf(m_score.voices));
    for (std::size_t v = 0; v < m_score.voices.size(); ++v)
    {
        // Those of two voices on a staff are on different sides of it.
        const auto hasDynamics = [&](std::size_t voice) {
            const std::vector<Event>& events = m_score.voices[voice].events;
            return std::any_of(events.begin(), events.end(), [](const Event& event) {
                return event.dynamic != Dynamic::None || event.hairpin != Hairpin::None;
            });
        };
        m_hasDynamicsAbove.push_back(v + 1 < m_score.voices.size() && !startsStaff(v + 1)
                                     && hasDynamics(v) && hasDynamics(v + 1));
        const auto hasLyrics = [&](std::size_t voice) {
            const std::vector<Event>& events = m_score.voices[voice].events;
            return std::any_of(events.begin(), events.end(),
                               [](const Event& event) { return !event.lyrics.empty(); });
        };
        m_hasLyricsAbove.push_back(v + 1 < m_score.voices.size() && !startsStaff(v + 1)
                                   && hasLyrics(v) && hasLyrics(v + 1));
        m_sides.emplace_back(m_score.voices[v].events.size(), Side::Alone);
    }

    std::vector<Measure> measures = buildMeasures(m_score);
    for (const Measure& measure : measures)
        for (const Part& part : measure.parts)
            if (part.side != Side::Alone)
                m_sides[static_cast<std::size_t>(part.voice)][part.event] = part.side;
    // Every sheet is as long as the score, even if only hidden voices play at the end.
    const int duration = score.duration();
    while (static_cast<int>(measures.size()) <= m_score.measureAt(duration))
        measures.push_back({{}, std::vector<int>(m_score.voices.size())});
    const auto hasChange = [&](std::size_t m) {
        const int measure = static_cast<int>(m);
        return m_score.hasSignatureChange(measure)
               || m_score.hasClefChange(m_score.measureStart(measure),
                                        m_score.measureStart(measure + 1));
    };
    // The empty bar at the end is only for entering notes, unless something belongs to it.
    std::size_t printed = measures.size();
    if (measures.size() > 1
        && duration <= m_score.measureStart(static_cast<int>(measures.size()) - 1)
        && m_score.marks.count(static_cast<int>(measures.size()) - 1) == 0
        && !m_score.hasTempoMark(measures.size() - 1, measures.size())
        && !hasChange(measures.size() - 1))
        --printed;
    if (purpose == Purpose::Print)
        measures.resize(printed);
    const std::vector<std::size_t> joined = joinRests(measures, printed);
    const auto widthOf = [&](std::size_t m) {
        return joined[m] > 1 ? kJoinedWidth + lastClefsWidth(m_score, measures[m + joined[m] - 1],
                                                             m + joined[m] - 1)
                             : naturalWidth(measures[m], m);
    };
    // Signatures at the start of a system stand before its first measure.
    const auto signatureWidth = [&](std::size_t m) {
        return m < measures.size() ? signatureOf(m).right : 0.0;
    };
    const double staffLeft = kMargin + namesWidth();
    const double right = width - kMargin;

    m_headingBottom = kMargin;
    if (!m_score.heading.isEmpty())
        m_headingBottom += headingHeight(m_score.heading) + kSpace;
    double y = m_headingBottom;
    std::vector<std::vector<Slur>> slurs;
    for (const Voice& voice : m_score.voices)
        slurs.push_back(slursOf(voice.events));

    for (std::size_t begin = 0; begin < measures.size();)
    {
        const int firstBar = static_cast<int>(begin);
        const double left =
            staffLeft + kClefWidth + keyWidthAt(firstBar)
            + (begin == 0 || m_score.timeChanges.count(firstBar) > 0 ? kTimeWidth : 0);

        // Take as many measures as fit, but at least one.
        const std::size_t limit = begin < printed ? printed : measures.size();
        std::size_t end = begin;
        double used = 0;
        std::vector<std::pair<std::size_t, double>> breaks; // earlier ones, with their widths
        while (end < limit)
        {
            const double measureWidth = widthOf(end) + (end > begin ? signatureWidth(end) : 0);
            if (end > begin && left + used + measureWidth > right)
                break;
            if (end > begin)
                breaks.emplace_back(end, used);
            used += measureWidth;
            end += joined[end];
        }
        // Signatures of the next system are announced at the end of this one.
        while (!breaks.empty() && left + used + signatureWidth(end) > right)
        {
            std::tie(end, used) = breaks.back();
            breaks.pop_back();
        }
        const double announced = signatureWidth(end);

        // Stretch to the right margin, except for the last system. A single
        // measure that is too wide gets squeezed instead.
        const double available = right - left - announced;
        const double scale = end < limit || used > available ? available / used : 1.0;

        // The empty bar takes what is left of the last system, or else one of its own.
        if (end == printed && end < measures.size()
            && used + naturalWidth(measures[end], end) <= available)
            ++end;

        System system;
        system.top = begin == 0 ? kMargin : y;
        system.firstMeasure = begin;
        if (begin > 0)
            system.barNumber = m_score.barNumber(static_cast<int>(begin));
        system.left = staffLeft;
        system.contentLeft = left;
        double x = left;
        for (std::size_t m = begin; m < end; m += joined[m])
        {
            const double signature = m > begin ? signatureWidth(m) * scale : 0;
            const double measureEnd = x + signature + widthOf(m) * scale;
            // A repeat is a part of the barline, before the signatures.
            const double repeat = repeatWidth(m, Mark::RepeatStart) * scale;
            if (signature > 0)
            {
                system.signatures.push_back(signatureOf(m));
                system.signatures.back().left += x + repeat;
                system.signatures.back().right += x + repeat;
            }
            const std::size_t last = m + joined[m] - 1;
            const double lastClefs = lastClefsWidth(m_score, measures[last], last) * scale;
            const double clefsRight = measureEnd - repeatWidth(last, Mark::RepeatEnd) * scale;
            placeLastClefs(system, measures[last], last, clefsRight);
            if (joined[m] > 1)
            {
                placeJoinedRest(system, measures, m, joined[m], x + signature,
                                measureEnd - lastClefs, measureEnd);
                x = measureEnd;
                continue;
            }
            // Notes spread out if signs above the bar make it wider.
            const double notesLeft = x + repeat + signature;
            const double notesRight = clefsRight - lastClefs;
            const double noteScale =
                (notesRight - notesLeft) / notesWidth(m_score, measures[m], m);
            placeMeasure(system, measures[m], m, notesLeft + kBarPadding * noteScale, noteScale);
            x = measureEnd;
            system.barlines.push_back(x);
        }
        system.right = x;
        system.staffRight = x + announced;
        if (announced > 0)
        {
            system.signatures.push_back(signatureOf(end));
            system.signatures.back().left += x;
            system.signatures.back().right += x;
        }
        placeSlurs(system, slurs);
        placeLyrics(system);
        placeFingerings(system);
        placeAnnotations(system);
        const double signTexts = placeSigns(system);
        placeEndings(system);

        // Stack the staves, leaving room for ledger lines.
        if (m_score.hasTempoMark(begin, end))
        {
            system.tempoY = y + 2 * kSpace;
            y += 2.6 * kSpace;
        }
        if (!system.signs.empty())
        {
            system.markY = y + signTexts + 2 * kSpace;
            y = system.markY + kSpace;
        }
        if (!system.endings.empty())
        {
            system.endingY = y + kSpace;
            y = system.endingY + kEndingHeight - kSpace; // there is space above the staff
        }
        const std::vector<StaffNeeds> allNeeds = staffNeeds(system);
        for (std::size_t v = 0; v < allNeeds.size();)
        {
            const std::size_t first = v;
            double above = 0;
            double below = 0;
            bool hasDynamicsAbove = false;
            bool hasDynamicsBelow = false;
            int lyricsAbove = 0; // rows
            int lyricsBelow = 0;
            do // all voices on the staff
            {
                above = std::max(above, allNeeds[v].above);
                below = std::max(below, allNeeds[v].below);
                (m_hasDynamicsAbove[v] ? hasDynamicsAbove : hasDynamicsBelow) |=
                    allNeeds[v].hasDynamics;
                (m_hasLyricsAbove[v] ? lyricsAbove : lyricsBelow) += system.lyricsRows[v];
                ++v;
            } while (v < allNeeds.size() && !startsStaff(v));

            y += 3 * kSpace + above + (hasDynamicsAbove ? 2.4 * kSpace : 0)
                 + lyricsAbove * kLyricsRow;
            const double staffTop = y;
            const double staffBottom = staffTop + 4 * kSpace;
            y = staffBottom + below + 2.5 * kSpace;
            // Beyond stems, ledger lines and ties
            const double dynamicsAbove = staffTop - above - 3.2 * kSpace;
            const double dynamicsBelow =
                staffBottom + std::max(1.7 * kSpace, below + 1.5 * kSpace) + 1.1 * kSpace;
            for (std::size_t voice = first; voice < v; ++voice)
            {
                system.staffBottoms.push_back(staffBottom);
                system.dynamicYs.push_back(m_hasDynamicsAbove[voice] ? dynamicsAbove
                                                                     : dynamicsBelow);
            }
            const double lyricsBottom =
                dynamicsAbove + (hasDynamicsAbove ? -1.2 * kSpace : 1.1 * kSpace);
            const double lyricsTop = dynamicsBelow + (hasDynamicsBelow ? 1.1 : -0.9) * kSpace;
            for (std::size_t voice = first; voice < v; ++voice)
                system.lyricsTops.push_back(
                    m_hasLyricsAbove[voice] ? lyricsBottom - lyricsAbove * kLyricsRow : lyricsTop);
            if (hasDynamicsBelow)
                y = std::max(y, dynamicsBelow + 1.2 * kSpace);
            if (lyricsBelow > 0)
                y = std::max(y, lyricsTop + lyricsBelow * kLyricsRow + 0.6 * kSpace);
        }
        y += 2 * kSpace;
        system.bottom = y;
        m_systems.push_back(std::move(system));
        begin = end;
    }
    m_height = y + kMargin;
}

int ScoreLayout::staffOf(int voice) const
{
    const auto found = std::find(m_voices.begin(), m_voices.end(), voice);
    return found == m_voices.end() ? 0 : static_cast<int>(found - m_voices.begin());
}

std::optional<ScoreLayout::Moment> ScoreLayout::momentAt(int time) const
{
    std::optional<Moment> moment;
    int start = 0;
    bool isNote = false;
    for (std::size_t s = 0; s < m_systems.size(); ++s)
        for (const PlacedPart& placed : m_systems[s].parts)
        {
            if (placed.time > time || (moment && placed.time < start))
                continue;
            // Rests may stand elsewhere, such as in the middle of the bar.
            const bool isBetter = !isNote && !eventOf(placed.part).isRest();
            if (moment && placed.time == start && !isBetter)
                continue;
            moment = Moment{s, placed.x};
            start = placed.time;
            isNote = !eventOf(placed.part).isRest();
        }
    return moment;
}

int ScoreLayout::voiceAt(const System& system, int voice, const wxPoint2DDouble& place,
                         int preferred) const
{
    // Each symbol is taken for a rectangle that includes its stem.
    std::map<int, double> distances;
    for (const PlacedPart& placed : system.parts)
    {
        const Part& part = placed.part;
        if (!isSameStaff(part.voice, voice) || placed.isJoined
            || (part.isHidden && part.side == Side::Alone))
            continue;
        const std::vector<Pitch>& pitches = eventOf(part).pitches;
        const double bottom = system.staffBottoms[part.voice];
        double from = 0;
        double to = 0;
        if (pitches.empty())
        {
            const double y = bottom - (4 + placed.restShift) * kSpace / 2;
            from = y - 1.5 * kSpace;
            to = y + 1.5 * kSpace;
        }
        else
        {
            const double tip = bottom + stemTip(placed);
            const double low = yOf(system, part.voice, pitches.front().step, placed.time);
            const double high = yOf(system, part.voice, pitches.back().step, placed.time);
            const bool hasStem = part.value.denominator > 1;
            from = (hasStem && placed.stemUp ? tip : high) - 0.5 * kSpace;
            to = (hasStem && !placed.stemUp ? tip : low) + 0.5 * kSpace;
        }
        const double dx = std::max(0.0, std::abs(place.m_x - placed.x) - 0.65 * kSpace);
        const double dy = std::max({0.0, from - place.m_y, place.m_y - to});
        const double distance = std::hypot(dx, dy);
        const auto entry = distances.try_emplace(part.voice, distance).first;
        entry->second = std::min(entry->second, distance);
    }
    const bool isPreferredHere = isSameStaff(preferred, voice);
    int best = isPreferredHere ? preferred : voice;
    double limit = isPreferredHere ? 1.2 * kSpace : m_width;
    if (const auto found = distances.find(best); found != distances.end())
        limit = std::min(limit, found->second);
    for (const auto& [other, distance] : distances)
        if (distance < limit)
        {
            best = other;
            limit = distance;
        }
    return best;
}

double ScoreLayout::leftOf(const System& system, std::size_t bar) const
{
    for (const JoinedRest& rest : system.joinedRests)
        if (bar >= rest.firstBar && bar < rest.firstBar + rest.bars)
            return rest.left
                   + (rest.right - rest.left) * static_cast<double>(bar - rest.firstBar)
                         / static_cast<double>(rest.bars);
    return bar == 0 ? system.contentLeft : system.barlines[bar - 1];
}

std::size_t ScoreLayout::barAt(const System& system, double x) const
{
    std::size_t bar = 0;
    while (bar + 1 < system.barlines.size() && x > leftOf(system, bar + 1))
        ++bar;
    return bar;
}

std::vector<std::size_t> ScoreLayout::joinRests(const std::vector<Measure>& measures,
                                                std::size_t printed) const
{
    std::vector<std::size_t> joined(measures.size(), 1);
    if (!m_hasHiddenVoices || !m_score.joinsRests)
        return joined;

    const auto isEmpty = [&](std::size_t m) {
        const bool hasOnlyRests =
            std::all_of(measures[m].parts.begin(), measures[m].parts.end(), [&](const Part& part) {
                const Event& event = eventOf(part);
                return event.isRest() && !event.hasFermata && event.text.empty()
                       && event.dynamic == Dynamic::None
                       && event.hairpin == Hairpin::None;
            });
        return hasOnlyRests && measures[m].missing == 0
               && m_score.marks.count(static_cast<int>(m)) == 0;
    };
    for (std::size_t first = 0; first < printed;)
    {
        std::size_t end = first + 1;
        // A new tempo is written above the first of the joined bars.
        const int start = m_score.measureStart(static_cast<int>(first));
        const auto tempo = m_score.tempos.upper_bound(start);
        const bool changesInside = tempo != m_score.tempos.end()
                                   && tempo->first < m_score.measureStart(static_cast<int>(end));
        // So is a new signature, but a clef in front of the barline before them.
        const auto clefChanges = [&](int from, std::size_t measure) {
            return m_score.hasClefChange(from,
                                         m_score.measureStart(static_cast<int>(measure) + 1));
        };
        if (isEmpty(first) && !changesInside && !clefChanges(start + 1, first))
            while (end < printed && isEmpty(end) && !m_score.hasTempoMark(end, end + 1)
                   && !m_score.hasSignatureChange(static_cast<int>(end))
                   && !clefChanges(m_score.measureStart(static_cast<int>(end)), end))
                ++end;
        joined[first] = end - first;
        first = end;
    }
    return joined;
}

void ScoreLayout::placeJoinedRest(System& system, const std::vector<Measure>& measures,
                                  std::size_t first, std::size_t bars, double left,
                                  double right, double barline) const
{
    const int start = m_score.measureStart(static_cast<int>(first));
    const int end = m_score.measureStart(static_cast<int>(first + bars));
    const auto placeOf = [&](int time) {
        return left + (right - left) * (time - start) / (end - start);
    };
    system.joinedRests.push_back({system.barlines.size(), bars, left, right});
    for (std::size_t m = first; m < first + bars; ++m)
    {
        for (const Part& part : measures[m].parts)
        {
            PlacedPart placed;
            placed.part = part;
            placed.time = m_score.measureStart(static_cast<int>(m)) + part.tick;
            placed.left = placeOf(placed.time);
            placed.end = placeOf(placed.time + part.value.ticks());
            placed.x = placed.left + std::min(kBarPadding, (placed.end - placed.left) / 2);
            placed.isJoined = true;
            system.parts.push_back(std::move(placed));
        }
        system.barlines.push_back(barline);
    }
}

wxColour ScoreLayout::colourOf(const Part& part, const std::vector<Highlight>& highlights)
{
    const auto found = std::find_if(highlights.begin(), highlights.end(),
                                    [&](const Highlight& h) { return h.contains(part); });
    return found == highlights.end() ? kInk : found->colour;
}

std::vector<std::size_t> ScoreLayout::partsWithin(const System& system,
                                                  const wxRect2DDouble& frame) const
{
    const auto isInside = [&](double y) { return y >= frame.GetTop() && y <= frame.GetBottom(); };
    std::vector<std::size_t> found;
    for (std::size_t i = 0; i < system.parts.size(); ++i)
    {
        const PlacedPart& placed = system.parts[i];
        if (placed.x < frame.GetLeft() || placed.x > frame.GetRight())
            continue;
        const int voice = placed.part.voice;
        const double staffBottom = system.staffBottoms[voice];
        const std::vector<Pitch>& pitches = eventOf(placed.part).pitches;
        if ((frame.GetTop() <= staffBottom && frame.GetBottom() >= staffBottom - 4 * kSpace)
            || std::any_of(pitches.begin(), pitches.end(), [&](const Pitch& pitch) {
                   return isInside(yOf(system, voice, pitch.step, placed.time));
               }))
            found.push_back(i);
    }
    return found;
}

void ScoreLayout::drawJoinedRests(wxGraphicsContext& gc, const System& system,
                                  const std::vector<Highlight>& highlights) const
{
    for (const JoinedRest& rest : system.joinedRests)
        for (std::size_t v = 0; v < system.staffBottoms.size(); ++v)
        {
            if (!startsStaff(v))
                continue;
            wxColour colour = kInk;
            for (const PlacedPart& placed : system.parts)
                if (placed.isJoined && isSameStaff(placed.part.voice, static_cast<int>(v))
                    && placed.x > rest.left && placed.x < rest.right && colour == kInk)
                    colour = colourOf(placed.part, highlights);
            glyphs::joinedRest(gc, rest.left + kBarPadding, rest.right - kBarPadding,
                               system.staffBottoms[v], kSpace, rest.bars, colour);
        }
}

void ScoreLayout::drawSystem(wxGraphicsContext& gc, std::size_t index,
                             const std::vector<Highlight>& highlights) const
{
    const System& system = m_systems[index];
    const double top = system.staffBottoms.front() - 4 * kSpace;
    const double bottom = system.staffBottoms.back();

    if (index == 0)
        drawHeading(gc);
    drawNames(gc, system);

    // The final barline has a second, thick line behind the usual one, unless it is a repeat.
    const std::size_t lastMeasure = system.firstMeasure + system.barlines.size() - 1;
    const bool isEnd = m_purpose == Purpose::Print && index + 1 == m_systems.size()
                       && repeatWidth(lastMeasure, Mark::RepeatEnd) == 0;
    const double thickLeft = system.right + 0.4 * kSpace;
    const double right = isEnd ? thickLeft : system.staffRight;

    gc.SetPen(wxPen(wxColour(90, 90, 90), 1));
    for (std::size_t v = 0; v < system.staffBottoms.size(); ++v)
        for (int line = 0; line < 5 && startsStaff(v); ++line)
            gc.StrokeLine(system.left, system.staffBottoms[v] - line * kSpace, right,
                          system.staffBottoms[v] - line * kSpace);

    gc.SetPen(wxPen(kInk, 1));
    gc.StrokeLine(system.left, top, system.left, bottom);
    for (std::size_t i = 0; i < system.barlines.size(); ++i)
        if (i == 0 || system.barlines[i] > system.barlines[i - 1])
            gc.StrokeLine(system.barlines[i], top, system.barlines[i], bottom);
    if (isEnd)
    {
        gc.SetPen(*wxTRANSPARENT_PEN);
        gc.SetBrush(wxBrush(kInk));
        gc.DrawRectangle(thickLeft, top, 0.4 * kSpace, bottom - top);
    }

    glyphs::setColour(gc, kInk, kSpace);
    const bool hasBracket = m_instruments.size() > 1;
    if (hasBracket)
        glyphs::bracket(gc, system.left - 0.4 * kSpace, top, bottom, kSpace);
    for (const Instrument& instrument : m_instruments)
        if (hasBrace(instrument))
            glyphs::brace(gc, system.left - (hasBracket ? 1.3 : 0.4) * kSpace,
                          system.staffBottoms[instrument.first] - 4 * kSpace,
                          system.staffBottoms[instrument.last], kSpace);
    if (system.barNumber) // above the clef, where there are no notes
        drawText(gc, wxString::Format("%d", *system.barNumber), system.left,
                 top - 1.6 * kSpace - kBarNumberSize * kLineSpacing, kBarNumberSize, 0, m_width,
                 wxFontInfo().Family(wxFONTFAMILY_ROMAN), kInk);
    drawSignatures(gc, system);

    for (std::size_t i = 0; i < system.parts.size(); ++i)
    {
        const Part& part = system.parts[i].part;
        if (system.parts[i].isJoined)
            continue;
        wxColour colour = colourOf(part, highlights);
        if (part.isHidden && colour == kInk)
        {
            if (m_purpose == Purpose::Print || part.side == Side::Alone)
                continue;
            colour = kHint;
        }
        drawPart(gc, system, i, colour);
    }

    glyphs::setColour(gc, kInk, kSpace);
    for (const PlacedSlur& slur : system.slurs)
    {
        // Two curves that meet at the ends
        const double staffBottom = system.staffBottoms[slur.voice];
        const double width = slur.right - slur.left;
        const double rise = slur.rightY - slur.leftY;
        const double outer = slur.arch + std::copysign(0.3 * kSpace, slur.arch);
        const auto x = [&](double share) { return slur.left + share * width; };
        const auto y = [&](double share, double arch) {
            return staffBottom + slur.leftY + share * rise + arch;
        };
        wxGraphicsPath path = gc.CreatePath();
        path.MoveToPoint(x(0), y(0, 0));
        path.AddCurveToPoint(x(0.25), y(0.25, slur.arch), x(0.75), y(0.75, slur.arch), x(1),
                             y(1, 0));
        path.AddCurveToPoint(x(0.75), y(0.75, outer), x(0.25), y(0.25, outer), x(0), y(0, 0));
        path.CloseSubpath();
        gc.FillPath(path);
    }
    for (const Beam& beam : system.beams)
    {
        const double staffBottom = system.staffBottoms[beam.voice];
        const double depth = beam.stemUp ? kBeamThickness : -kBeamThickness;
        wxGraphicsPath path = gc.CreatePath();
        path.MoveToPoint(beam.left, staffBottom + beam.leftY);
        path.AddLineToPoint(beam.right, staffBottom + beam.rightY);
        path.AddLineToPoint(beam.right, staffBottom + beam.rightY + depth);
        path.AddLineToPoint(beam.left, staffBottom + beam.leftY + depth);
        path.CloseSubpath();
        gc.FillPath(path);
    }
    drawTriplets(gc, system);
    drawJoinedRests(gc, system, highlights);
    drawHairpins(gc, system);
    drawDynamics(gc, system);
    drawAnnotations(gc, system, highlights);
    drawLyrics(gc, system, highlights);
    drawTempos(gc, system);
}

void ScoreLayout::drawSignatures(wxGraphicsContext& gc, const System& system) const
{
    const int first = static_cast<int>(system.firstMeasure);
    const int start = m_score.measureStart(first);
    const double keyWidth = keyWidthAt(first);
    glyphs::setColour(gc, kInk, kSpace);
    for (std::size_t v = 0; v < system.staffBottoms.size(); ++v)
    {
        if (!startsStaff(v))
            continue;
        const Voice& voice = m_score.voices[v];
        const double bottom = system.staffBottoms[v];
        glyphs::clef(gc, system.left + 2 * kSpace, bottom, kSpace, voice.clefAt(start));
        glyphs::keySignature(gc, system.left + kClefWidth, bottom, kSpace, voice.clefAt(start),
                             m_score.voiceKeyAt(v, first));
        if (first == 0 || m_score.timeChanges.count(first) > 0)
            glyphs::timeSignature(gc,
                                  system.left + kClefWidth + keyWidth + kTimeWidth / 2 - 2,
                                  bottom, kSpace, m_score.timeAt(first), kInk);

        for (const PlacedSignature& changed : system.signatures)
        {
            const Clef clef = voice.clefAt(m_score.measureStart(changed.measure));
            glyphs::setColour(gc, kInk, kSpace);
            if (changed.changesKey)
            {
                const KeyChange change = keyChangeOf(v, changed.measure);
                glyphs::keySignature(gc, changed.left + kSignatureGap, bottom, kSpace, clef,
                                     change.key, change.isCancelled);
            }
            if (changed.time)
                glyphs::timeSignature(gc, changed.right - kTimeWidth / 2, bottom, kSpace,
                                      *changed.time, kInk);
        }
    }
    glyphs::setColour(gc, kInk, kSpace);
    for (const PlacedClef& changed : system.clefs)
        glyphs::smallClef(gc, changed.x, system.staffBottoms[changed.voice], kSpace,
                          changed.clef);
}

double ScoreLayout::xOf(const System& system, int time) const
{
    const int measure = m_score.measureAt(time);
    const std::size_t index = static_cast<std::size_t>(measure) - system.firstMeasure;
    // Between the closest notes, or the barlines
    int before = m_score.measureStart(measure);
    int after = m_score.measureStart(measure + 1);
    double left = (index == 0 ? system.contentLeft : system.barlines[index - 1]) + kBarPadding;
    for (const PlacedSignature& changed : system.signatures)
        if (changed.measure == measure)
            left = changed.right + kBarPadding;
    double right = system.barlines[index];
    for (const PlacedPart& placed : system.parts)
    {
        if (placed.time == time)
            return placed.x;
        if (placed.time < time && placed.time >= before)
        {
            before = placed.time;
            left = placed.x;
        }
        else if (placed.time > time && placed.time < after)
        {
            after = placed.time;
            right = placed.x;
        }
    }
    return left + (right - left) * (time - before) / (after - before);
}

void ScoreLayout::drawTempos(wxGraphicsContext& gc, const System& system) const
{
    constexpr double sp = 0.62 * kSpace;
    const int begin = m_score.measureStart(static_cast<int>(system.firstMeasure));
    const int end =
        m_score.measureStart(static_cast<int>(system.firstMeasure + system.barlines.size()));
    double free = 0; // right end of the previous mark
    for (auto mark = m_score.tempos.lower_bound(begin);
         mark != m_score.tempos.end() && mark->first < end; ++mark)
    {
        // The first one stands above the clef and time signature.
        const double x =
            std::max(free, mark->first == 0 ? system.left + sp : xOf(system, mark->first));
        const double headY = system.tempoY + 1.3 * sp;
        const wxString text = wxString::Format("= %d", mark->second);
        glyphs::setColour(gc, kInk, sp);
        glyphs::noteHead(gc, x, headY, sp, 4);
        glyphs::stem(gc, x, headY, headY - 3.2 * sp, sp, true, 4);
        drawText(gc, text, x + 1.6 * sp, system.tempoY - kTempoSize * kLineSpacing / 2, kTempoSize,
                 0, m_width, wxFontInfo().Family(wxFONTFAMILY_ROMAN).Bold(), kInk);
        double width = 0, height = 0;
        gc.GetTextExtent(text, &width, &height);
        free = x + 1.6 * sp + width + 1.5 * kSpace;
    }
}

void ScoreLayout::drawHeading(wxGraphicsContext& gc) const
{
    const Heading& heading = m_score.heading;
    const double width = m_width - 2 * kMargin;
    const double right = m_width - kMargin;
    const double centre = m_width / 2;
    const wxFontInfo plain = wxFontInfo().Family(wxFONTFAMILY_ROMAN);

    if (heading.isEmpty())
    {
        if (m_purpose == Purpose::Editing)
            drawText(gc, "Double-click here to add a title", centre,
                     kMargin - kTextSize * kLineSpacing, kTextSize, 0.5, width,
                     wxFontInfo(plain).Italic(), kHint); // in the margin, to take no space
        return;
    }

    double y = kMargin;
    drawText(gc, wxString::FromUTF8(heading.title), centre, y, kTitleSize, 0.5, width,
             wxFontInfo(plain).Bold(), kInk);
    y += textHeight(heading.title, kTitleSize);
    drawText(gc, wxString::FromUTF8(heading.subtitle), centre, y, kSubtitleSize, 0.5, width, plain,
             kInk);
    // Side by side, both ending just above the music
    const double bottom = m_headingBottom - kSpace;
    drawText(gc, wxString::FromUTF8(heading.text), kMargin,
             bottom - textHeight(heading.text, kTextSize), kTextSize, 0, 0.48 * width, plain, kInk);
    drawText(gc, wxString::FromUTF8(heading.composer), right,
             bottom - textHeight(heading.composer, kTextSize), kTextSize, 1, 0.48 * width, plain,
             kInk);
}

void ScoreLayout::drawHairpins(wxGraphicsContext& gc, const System& system) const
{
    const double opening = 0.65 * kSpace;
    const double gap = 0.5 * kSpace;
    glyphs::setColour(gc, kInk, kSpace);
    gc.SetFont(wxFont(wxFontInfo(wxSize(0, static_cast<int>(kDynamicSize)))
                          .Family(wxFONTFAMILY_ROMAN)
                          .Bold()
                          .Italic()),
               kInk);
    // Space from the centre of a loudness marking to the hairpin
    const auto clearance = [&](Dynamic dynamic) {
        if (dynamic == Dynamic::None)
            return 0.0;
        double width = 0, height = 0;
        gc.GetTextExtent(dynamicName(dynamic), &width, &height);
        return width / 2 + gap;
    };

    for (std::size_t v = 0; v < m_score.voices.size(); ++v)
    {
        const std::vector<Event>& events = m_score.voices[v].events;
        int time = 0;
        for (std::size_t first = 0; first < events.size();)
        {
            const Hairpin type = events[first].hairpin;
            const int startTime = time;
            time += events[first].value.ticks();
            std::size_t end = first + 1; // behind the last event
            if (type == Hairpin::None)
            {
                first = end;
                continue;
            }
            // A loudness marking ends the hairpin; if more follows, a new one starts.
            while (end < events.size() && events[end].hairpin == type
                   && events[end].dynamic == Dynamic::None)
                time += events[end++].value.ticks();
            const int endTime = time;
            const bool reachesMarking =
                end < events.size() && events[end].dynamic != Dynamic::None;

            // The part within this system
            const PlacedPart* from = nullptr;
            const PlacedPart* to = nullptr;
            const PlacedPart* next = nullptr;
            for (const PlacedPart& placed : system.parts)
            {
                if (placed.part.voice != static_cast<int>(v))
                    continue;
                if (placed.part.event >= first && placed.part.event < end)
                {
                    from = from ? from : &placed;
                    to = &placed;
                }
                else if (placed.part.event == end && !placed.part.continuation)
                {
                    next = &placed;
                }
            }
            if (from)
            {
                const bool starts = from->time == startTime;
                const int toTime = to->time + to->part.value.ticks();
                const double left =
                    starts ? from->x + (events[first].dynamic == Dynamic::None
                                            ? -0.6 * kSpace
                                            : clearance(events[first].dynamic))
                           : from->left;
                const double right = toTime < endTime ? system.right - gap
                                     : reachesMarking && next
                                         ? next->x - clearance(events[end].dynamic)
                                         : to->end - gap;
                const auto openingAt = [&](int at) {
                    const double share =
                        static_cast<double>(at - startTime) / (endTime - startTime);
                    return opening * (type == Hairpin::Crescendo ? share : 1 - share);
                };
                if (right - left > gap)
                    glyphs::hairpin(gc, left, right, system.dynamicYs[v], openingAt(from->time),
                                    openingAt(toTime), kSpace);
            }

            // The rest of the marked note after its loudness needs no hairpin.
            const bool endsWithMarking = reachesMarking && events[end].hairpin == type
                                         && (end + 1 == events.size()
                                             || events[end + 1].hairpin != type);
            if (endsWithMarking)
                time += events[end++].value.ticks();
            first = end;
        }
    }
}

void ScoreLayout::drawDynamics(wxGraphicsContext& gc, const System& system) const
{
    const wxFontInfo style = wxFontInfo().Family(wxFONTFAMILY_ROMAN).Bold().Italic();

    for (const PlacedPart& placed : system.parts)
    {
        const Dynamic dynamic = eventOf(placed.part).dynamic;
        if (dynamic != Dynamic::None && !placed.part.continuation)
            drawText(gc, dynamicName(dynamic), placed.x,
                     system.dynamicYs[placed.part.voice] - kDynamicSize * kLineSpacing / 2,
                     kDynamicSize, 0.5, m_width, style, kInk);
    }
}

void ScoreLayout::drawPart(wxGraphicsContext& gc, const System& system, std::size_t index,
                           const wxColour& colour) const
{
    const PlacedPart& placed = system.parts[index];
    const Part& part = placed.part;
    const Event& event = eventOf(part);
    const int denominator = part.value.denominator;
    const int bottomStep = bottomStepAt(placed);
    const int middleStep = bottomStep + 4;
    const double x = placed.x;

    glyphs::setColour(gc, colour, kSpace);
    const auto stepY = [&](int step) { return yOf(system, part.voice, step, placed.time); };

    if (event.isRest())
    {
        const int centre = middleStep + placed.restShift;
        glyphs::rest(gc, x, stepY(centre), kSpace, denominator);
        if (part.value.dotted)
            glyphs::dot(gc, x + 1.2 * kSpace, stepY(centre + 1), kSpace);
        // Whole and half rests can only be told apart by a line.
        const int line = denominator == 1 ? centre + 2 : centre;
        if (denominator <= 2 && std::abs(line - middleStep) > 4)
            gc.StrokeLine(x - 1.1 * kSpace, stepY(line), x + 1.1 * kSpace, stepY(line));
        return;
    }

    const std::vector<Pitch>& pitches = event.pitches;
    const int low = pitches.front().step;
    const int high = pitches.back().step;
    const bool stemUp = placed.stemUp;

    const std::size_t count = pitches.size();
    std::vector<double> headX = headOffsets(pitches, stemUp, denominator);
    for (double& head : headX)
        head += x;
    const double leftmost = *std::min_element(headX.begin(), headX.end());
    const double rightmost = *std::max_element(headX.begin(), headX.end());

    const auto ledger = [&](int step) {
        gc.StrokeLine(leftmost - 1.05 * kSpace, stepY(step), rightmost + 1.05 * kSpace,
                      stepY(step));
    };
    for (int step = bottomStep - 2; step >= low; step -= 2)
        ledger(step);
    for (int step = bottomStep + 10; step <= high; step += 2)
        ledger(step);

    double accidentalX = leftmost - 1.35 * kSpace - placed.accidentalShift;
    int lastDotStep = -1;
    for (std::size_t i = 0; i < count; ++i)
    {
        const int step = pitches[i].step;
        const double y = stepY(step);
        glyphs::noteHead(gc, headX[i], y, kSpace, denominator);

        if (part.accidentals[i])
        {
            glyphs::accidental(gc, accidentalX, y, kSpace, *part.accidentals[i]);
            accidentalX -= kAccidentalWidth;
        }
        const bool isShared = placed.sharesHead && i + 1 == count; // has the dot of the other one
        if (part.value.dotted && !isShared)
        {
            // Dots belong in a space, never on a line.
            const int space = part.side == Side::Lower ? -1 : 1;
            const int dotStep = (step - bottomStep) % 2 == 0 ? step + space : step;
            if (dotStep != lastDotStep)
                glyphs::dot(gc, rightmost + 1.2 * kSpace + placed.dotShift, stepY(dotStep),
                            kSpace);
            lastDotStep = dotStep;
        }
    }

    if (denominator > 1)
        glyphs::stem(gc, x, stepY(stemUp ? low : high),
                     system.staffBottoms[part.voice] + stemTip(placed), kSpace, stemUp,
                     placed.beamedTip ? 4 /* no flags */ : denominator);
    for (const PlacedArticulation& sign : placed.articulations)
        glyphs::articulation(gc, sign.articulation, x, system.staffBottoms[part.voice] + sign.y,
                             kSpace, sign.isAbove);
    drawTies(gc, system, index, headX);
}

double ScoreLayout::stemTip(const PlacedPart& placed) const
{
    if (placed.beamedTip)
        return *placed.beamedTip;
    const std::vector<Pitch>& pitches = eventOf(placed.part).pitches;
    const int bottomStep = bottomStepAt(placed);
    const int farStep = placed.stemUp ? pitches.back().step : pitches.front().step;
    const double farY = -(farStep - bottomStep) * kSpace / 2;
    const double length =
        kStemLength + (placed.part.value.denominator >= 32 ? 0.8 * kSpace : 0);
    // Stems of notes far outside the staff reach at least the middle line.
    const double middleY = -2 * kSpace;
    return placed.stemUp ? std::min(farY - length, middleY) : std::max(farY + length, middleY);
}

void ScoreLayout::drawTies(wxGraphicsContext& gc, const System& system, std::size_t index,
                           const std::vector<double>& headX) const
{
    const PlacedPart& placed = system.parts[index];
    const Part& part = placed.part;
    const std::vector<Event>& events = m_score.voices[part.voice].events;
    const Event& event = events[part.event];

    const bool isAbove = isTieAbove(placed);
    // Clear of the stem, if that is on the same side
    const double inset = (isAbove == placed.stemUp ? 0.8 : 0.4) * kSpace;

    // To the next part, or to/from the system edge when it wraps.
    const auto tie = [&](double from, double to, double y) {
        const double side = isAbove ? -1.0 : 1.0;
        const double start = y + side * 0.7 * kSpace;
        wxGraphicsPath path = gc.CreatePath();
        path.MoveToPoint(from, start);
        path.AddQuadCurveToPoint((from + to) / 2, start + side * 1.4 * kSpace, to, start);
        path.AddQuadCurveToPoint((from + to) / 2, start + side * 1.0 * kSpace, from, start);
        gc.FillPath(path);
    };
    const auto sameVoice = [&](const PlacedPart& other) {
        return other.part.voice == part.voice;
    };
    const auto here = system.parts.begin() + static_cast<std::ptrdiff_t>(index);
    const auto next = std::find_if(here + 1, system.parts.end(), sameVoice);
    const bool isFirstOfSystem = std::none_of(system.parts.begin(), here, sameVoice);
    for (std::size_t i = 0; i < event.pitches.size(); ++i)
    {
        const Pitch& pitch = event.pitches[i];
        const double y = yOf(system, part.voice, pitch.step, placed.time);
        if (part.tiedToNext || isTiedFromPrevious(events, part.event + 1, pitch))
            tie(headX[i] + inset,
                next != system.parts.end() ? next->x - inset : system.right, y);
        if (isFirstOfSystem
            && (part.continuation || isTiedFromPrevious(events, part.event, pitch)))
            tie(placed.left - 0.6 * kSpace, headX[i] - inset, y);
    }
}

std::vector<wxPoint2DDouble> ScoreLayout::outline(const PlacedPart& placed, bool above) const
{
    const Part& part = placed.part;
    const Event& event = eventOf(part);
    const double side = above ? -1.0 : 1.0;
    if (event.isRest())
        return {{placed.x, -(4 + placed.restShift) * kSpace / 2 + side * 1.5 * kSpace}};

    const int bottomStep = bottomStepAt(placed);
    const int step = above ? event.pitches.back().step : event.pitches.front().step;
    const double headY = -(step - bottomStep) * kSpace / 2;
    const double edge = headY + side * 0.5 * kSpace;
    std::vector<wxPoint2DDouble> points{{placed.x - 0.65 * kSpace, edge},
                                        {placed.x + 0.65 * kSpace, edge}};
    if (accidentalSpace(part) > 0)
        points.emplace_back(placed.x - 1.35 * kSpace, headY + side * 1.35 * kSpace);
    if (placed.stemUp == above && part.value.denominator > 1)
        points.emplace_back(glyphs::stemX(placed.x, kSpace, above), stemTip(placed));
    if (isTieAbove(placed) == above && (part.tiedToNext || !event.ties.empty()))
        for (const double x : {placed.x + kSpace, placed.end - kSpace})
            points.emplace_back(x, headY + side * 1.5 * kSpace);
    for (const PlacedArticulation& sign : placed.articulations)
        if (sign.isAbove == above)
            for (const double x : {placed.x - 0.5 * kSpace, placed.x + 0.5 * kSpace})
                points.emplace_back(x, sign.outerY());
    return points;
}

double ScoreLayout::PlacedSlur::yAt(double x) const
{
    // The curve has its control points at a quarter and three quarters of the width.
    const double wanted = std::clamp((x - left) / (right - left), 0.0, 1.0);
    double low = 0, high = 1;
    for (int i = 0; i < 30; ++i)
    {
        const double t = (low + high) / 2;
        const double share = 0.75 * t * (1 - t) * (1 + 2 * t) + t * t * t;
        (share < wanted ? low : high) = t;
    }
    return leftY + wanted * (rightY - leftY) + arch * 3 * low * (1 - low);
}

void ScoreLayout::placeSlurs(System& system, const std::vector<std::vector<Slur>>& slurs) const
{
    std::vector<std::vector<const PlacedPart*>> byVoice(slurs.size());
    for (const PlacedPart& placed : system.parts)
        if (!placed.isJoined)
            byVoice[static_cast<std::size_t>(placed.part.voice)].push_back(&placed);

    for (std::size_t v = 0; v < slurs.size(); ++v)
        for (const Slur& slur : slurs[v])
        {
            std::vector<const PlacedPart*> covered;
            for (const PlacedPart* placed : byVoice[v])
                if (placed->part.event >= slur.first && placed->part.event <= slur.last)
                    covered.push_back(placed);
            if (covered.empty())
                continue;
            const PlacedPart& first = *covered.front();
            const PlacedPart& last = *covered.back();
            const bool starts = first.part.event == slur.first && !first.part.continuation;
            const bool ends = last.part.event == slur.last && !last.part.tiedToNext;
            if (starts && ends && covered.size() < 2)
                continue; // only a precaution

            // On the side of the heads, but above if the stems differ. The pitches decide, not
            // the stems in this system, so that it does not change sides on the way.
            const std::vector<Event>& events = m_score.voices[v].events;
            bool above = false;
            int time = std::accumulate(
                events.begin(), events.begin() + static_cast<std::ptrdiff_t>(slur.first), 0,
                [](int ticks, const Event& event) { return ticks + event.value.ticks(); });
            for (std::size_t i = slur.first; i <= slur.last; ++i)
            {
                const Event& event = events[i];
                const int middle = bottomLineStep(m_score.voices[v].clefAt(time)) + 4;
                above = above
                        || (!event.isRest()
                            && event.pitches.front().step + event.pitches.back().step
                                   >= 2 * middle);
                time += event.value.ticks();
            }
            for (std::size_t event = slur.first; event <= slur.last; ++event)
                if (m_sides[v][event] != Side::Alone)
                    above = m_sides[v][event] == Side::Upper;
            const double side = above ? -1.0 : 1.0;
            const double gap = 0.45 * kSpace;
            std::vector<wxPoint2DDouble> points;
            for (const PlacedPart* placed : covered)
                for (const wxPoint2DDouble& point : outline(*placed, above))
                    points.push_back(point);
            for (const PlacedTriplet& triplet : system.triplets)
                if (triplet.voice == static_cast<int>(v) && triplet.isAbove == above)
                {
                    const double edge = triplet.y + side * kTripletHalf;
                    points.emplace_back((triplet.left + triplet.right) / 2, edge);
                    if (triplet.hasBracket)
                        for (const double x : {triplet.left, triplet.right})
                            points.emplace_back(x, triplet.y);
                }
            const auto endAt = [&](const PlacedPart& placed) {
                const bool atStem = placed.stemUp == above && placed.part.value.denominator > 1
                                    && !eventOf(placed.part).isRest();
                double y = -2 * kSpace; // outermost point of the note itself
                for (const wxPoint2DDouble& point : outline(placed, above))
                    y = above ? std::min(y, point.m_y) : std::max(y, point.m_y);
                return wxPoint2DDouble(
                    atStem ? glyphs::stemX(placed.x, kSpace, above) : placed.x, y + side * gap);
            };

            const wxPoint2DDouble from = endAt(first);
            const wxPoint2DDouble to = endAt(last);
            PlacedSlur placed;
            placed.voice = static_cast<int>(v);
            placed.left = starts ? from.m_x : system.contentLeft;
            placed.leftY = from.m_y;
            placed.right = ends ? to.m_x : system.right;
            placed.rightY = to.m_y;

            // Higher where a note would be in the way, and further out if that is not enough
            const double width = placed.right - placed.left;
            const double highest = std::clamp(0.4 * width, 1.2 * kSpace, 5 * kSpace);
            placed.arch = side * std::clamp(0.2 * width, kSpace, 2.5 * kSpace);
            const auto missingAt = [&](const wxPoint2DDouble& point) {
                return side * (point.m_y - placed.yAt(point.m_x)) + gap;
            };
            const auto isWithin = [&](const wxPoint2DDouble& point) {
                return point.m_x > placed.left && point.m_x < placed.right;
            };
            for (const wxPoint2DDouble& point : points)
                while (isWithin(point) && missingAt(point) > 0
                       && std::abs(placed.arch) < highest)
                    placed.arch += side * 0.25 * kSpace;
            double missing = 0;
            for (const wxPoint2DDouble& point : points)
                if (isWithin(point))
                    missing = std::max(missing, missingAt(point));
            placed.leftY += side * missing;
            placed.rightY += side * missing;
            system.slurs.push_back(placed);
        }
}

double ScoreLayout::freeAbove(const System& system, int voice, double left, double right) const
{
    double top = -4 * kSpace;
    const auto overlaps = [&](double from, double to) { return from < right && to > left; };
    for (const PlacedPart& placed : system.parts)
        if (isSameStaff(placed.part.voice, voice) && !placed.isJoined
            && !placed.part.isHidden
            && overlaps(placed.x - 1.6 * kSpace, placed.x + 1.6 * kSpace))
            for (const wxPoint2DDouble& point : outline(placed, true))
                top = std::min(top, point.m_y);
    for (const Beam& beam : system.beams)
        if (isSameStaff(beam.voice, voice) && beam.stemUp && overlaps(beam.left, beam.right))
            top = std::min({top, beam.leftY, beam.rightY});
    for (const PlacedTriplet& triplet : system.triplets)
        if (isSameStaff(triplet.voice, voice) && triplet.isAbove
            && overlaps(triplet.left, triplet.right))
            top = std::min(top, triplet.y - kTripletHalf);
    for (const PlacedSlur& slur : system.slurs)
        if (isSameStaff(slur.voice, voice) && overlaps(slur.left, slur.right))
            for (int i = 0; i <= 8; ++i)
            {
                const double x = std::clamp(left + (right - left) * i / 8, slur.left, slur.right);
                top = std::min(top, slur.yAt(x) - 0.3 * kSpace);
            }
    for (const PlacedFingering& fingering : system.fingerings)
    {
        const double half = fingeringWidth(fingering.text) / 2;
        if (isSameStaff(fingering.voice, voice) && overlaps(fingering.x - half, fingering.x + half))
            top = std::min(top, fingering.y - kFingeringRow / 2);
    }
    for (const PlacedFermata& fermata : system.fermatas)
        if (isSameStaff(fermata.voice, voice)
            && overlaps(fermata.x - kFermataWidth / 2, fermata.x + kFermataWidth / 2))
            top = std::min(top, fermata.y - kFermataHeight);
    for (const PlacedText& text : system.texts)
        if (text.voice >= 0 && isSameStaff(text.voice, voice)
            && overlaps(text.left, text.left + text.width))
            top = std::min(top, text.y - kTextRow / 2);
    return top;
}

void ScoreLayout::placeFingerings(System& system) const
{
    // Of two voices on a staff, the line of the upper one is above that of the lower one.
    std::optional<double> below; // the line of the voice below on the same staff
    for (std::size_t v = m_score.voices.size(); v-- > 0;)
    {
        const int voice = static_cast<int>(v);
        std::vector<PlacedFingering> line;
        double y = below ? *below - kFingeringRow : 0;
        for (const PlacedPart& placed : system.parts)
        {
            if (placed.part.voice != voice || placed.part.continuation)
                continue;
            const std::string text = fingeringAt(m_score, v, placed.part.event);
            if (text.empty())
                continue;
            const double half = fingeringWidth(text) / 2;
            y = std::min(y, freeAbove(system, voice, placed.x - half, placed.x + half)
                                - 0.3 * kSpace - kFingeringRow / 2);
            line.push_back({text, voice, placed.part.event, placed.x, 0});
        }
        for (PlacedFingering& fingering : line)
            fingering.y = y;
        system.fingerings.insert(system.fingerings.end(), line.begin(), line.end());
        below.reset();
        if (!startsStaff(v) && !line.empty())
            below = y;
    }
}

void ScoreLayout::placeAnnotations(System& system) const
{
    for (const PlacedPart& placed : system.parts)
        if (placed.part.isLast && eventOf(placed.part).hasFermata)
        {
            // Both voices on a staff wait at the same one.
            const bool isThere = std::any_of(
                system.fermatas.begin(), system.fermatas.end(), [&](const PlacedFermata& other) {
                    return isSameStaff(other.voice, placed.part.voice)
                           && std::abs(other.x - placed.x) < 2 * kSpace;
                });
            if (isThere)
                continue;
            const double half = kFermataWidth / 2;
            const double top =
                freeAbove(system, placed.part.voice, placed.x - half, placed.x + half);
            system.fermatas.push_back(
                {placed.part.voice, placed.part.event, placed.x, top - 0.5 * kSpace});
        }
    const double available = system.right - system.contentLeft;
    const auto placeText = [&](const PlacedPart& placed) {
        if (const Event& event = eventOf(placed.part);
            !placed.part.continuation && !event.text.empty())
        {
            PlacedText text;
            text.text = event.text;
            text.width = std::min(textWidth(event.text, kElementTextSize), available);
            text.left = std::min(placed.x - 0.7 * kSpace, system.right - text.width);
            text.voice = placed.part.voice;
            text.event = placed.part.event;
            text.y = freeAbove(system, text.voice, text.left, text.left + text.width)
                     - 0.2 * kSpace - kTextRow / 2;
            system.texts.push_back(std::move(text));
        }
    };
    // Of two voices on a staff, the text of the upper one is above that of the lower one.
    for (const bool isFirst : {false, true})
        for (const PlacedPart& placed : system.parts)
            if (startsStaff(static_cast<std::size_t>(placed.part.voice)) == isFirst)
                placeText(placed);
}

double ScoreLayout::placeSigns(System& system) const
{
    for (std::size_t i = 0; i < system.barlines.size(); ++i)
    {
        const int measure = static_cast<int>(system.firstMeasure + i);
        const auto marks = m_score.marks.find(measure);
        if (marks == m_score.marks.end())
            continue;
        const double barLeft = i == 0 ? system.contentLeft : system.barlines[i - 1];
        double left = barLeft + 0.1 * kSpace;
        double right = system.barlines[i];
        for (const Mark mark : marks->second)
        {
            if (isEnding(mark))
                continue; // see placeEndings()
            // Where a repeat ends and another one starts, they share the thick line.
            if (mark == Mark::RepeatStart)
            {
                system.repeats.push_back({{measure, mark}, barLeft, barLeft + 1.4 * kSpace});
                continue;
            }
            if (mark == Mark::RepeatEnd)
            {
                const double line = system.barlines[i];
                system.repeats.push_back({{measure, mark}, line - 1.4 * kSpace, line});
                continue;
            }
            if (mark == Mark::Segno || mark == Mark::Coda)
            {
                system.signs.push_back({{measure, mark}, left, left + 2.4 * kSpace});
                left += kSignWidth;
                continue;
            }
            const double sign = mark == Mark::ToCoda ? 2.1 * kSpace : 0;
            const double start = right - sign - textWidth(markText(mark), kMarkSize);
            system.signs.push_back({{measure, mark}, start, right});
            right = start - kSpace;
        }
    }

    double height = 0;
    for (const PlacedSign& sign : system.signs)
    {
        const auto found = m_score.markTexts.find(sign.place);
        if (found == m_score.markTexts.end())
            continue;
        PlacedText text;
        text.text = found->second;
        text.width = std::min(textWidth(text.text, kElementTextSize),
                              system.right - system.contentLeft);
        // Along with the sign, at the start or the end of the bar
        text.left = std::clamp(isAtStart(sign.place.mark) ? sign.left : sign.right - text.width,
                               system.contentLeft, system.right - text.width);
        text.mark = sign.place;
        text.y = -1.6 * kSpace - kTextRow / 2;
        for (const PlacedText& other : system.texts)
            if (other.voice < 0 && other.left < text.left + text.width
                && other.left + other.width > text.left)
                text.y = std::min(text.y, other.y - kTextRow);
        height = std::max(height, -text.y - 1.6 * kSpace + kTextRow / 2);
        system.texts.push_back(std::move(text));
    }
    return height;
}

void ScoreLayout::placeEndings(System& system) const
{
    const int begin = static_cast<int>(system.firstMeasure);
    const int end = begin + static_cast<int>(system.barlines.size());
    for (const Ending& ending : endingsOf(m_score))
    {
        if (ending.last < begin || ending.first >= end)
            continue;
        const double gap = 0.3 * kSpace; // to the next bracket
        PlacedEnding placed;
        placed.place = {ending.first, ending.mark};
        placed.starts = ending.first >= begin;
        placed.closes = ending.last < end && ending.mark == Mark::FirstEnding;
        placed.left =
            placed.starts
                ? leftOf(system, static_cast<std::size_t>(ending.first - begin)) + gap
                : system.contentLeft;
        placed.right =
            system.barlines[static_cast<std::size_t>(std::min(ending.last, end - 1) - begin)]
            - gap;
        system.endings.push_back(placed);
    }
}

double ScoreLayout::lyricsY(const System& system, int voice, int row)
{
    return system.lyricsTops[static_cast<std::size_t>(voice)] + (row + 0.5) * kLyricsRow;
}

void ScoreLayout::placeLyrics(System& system) const
{
    const auto syllableOf = [&](int voice, std::size_t event, int verse) -> const Syllable* {
        const std::map<int, Syllable>& lyrics =
            m_score.voices[static_cast<std::size_t>(voice)].events[event].lyrics;
        const auto found = lyrics.find(verse);
        return found == lyrics.end() ? nullptr : &found->second;
    };
    for (std::size_t v = 0; v < m_score.voices.size(); ++v)
    {
        const int voice = static_cast<int>(v);
        const std::vector<Event>& events = m_score.voices[v].events;
        std::vector<const PlacedPart*> parts;
        std::set<int> verses; // in this system
        for (const PlacedPart& placed : system.parts)
            if (placed.part.voice == voice)
            {
                parts.push_back(&placed);
                for (const auto& [verse, syllable] : events[placed.part.event].lyrics)
                    verses.insert(verse);
            }
        system.lyricsRows.push_back(static_cast<int>(verses.size()));

        const auto hasOther = [&](int verse) {
            return std::any_of(events.begin(), events.end(), [&](const Event& event) {
                return std::any_of(event.lyrics.begin(), event.lyrics.end(),
                                   [&](const auto& entry) { return entry.first != verse; });
            });
        };
        // The closest syllable with a text, in the lines before or behind this one
        const auto isInWord = [&](int verse, std::size_t behind) {
            for (std::size_t i = behind; i-- > 0;)
                if (const Syllable* s = syllableOf(voice, i, verse); s && !s->isHeld)
                    return std::optional<bool>(s->joinsNext);
            return std::optional<bool>();
        };
        const auto next = [&](int verse, std::size_t from) -> const Syllable* {
            for (std::size_t i = from; i < events.size(); ++i)
                if (const Syllable* s = syllableOf(voice, i, verse))
                    return s;
            return nullptr;
        };

        int row = 0;
        for (const int verse : verses)
        {
            const std::optional<bool> before = isInWord(verse, parts.front()->part.event);
            bool joins = before.value_or(false);
            double end = system.contentLeft; // of the last syllable
            std::optional<double> heldTo;    // right end of the last note that it is held for
            const auto finish = [&](double left) {
                if (joins && (heldTo || end > system.contentLeft))
                    system.lyricsLines.push_back({voice, row, end, left, true});
                else if (!joins && heldTo && *heldTo > end + 0.3 * kSpace)
                    system.lyricsLines.push_back({voice, row, end + 0.2 * kSpace, *heldTo, false});
            };
            bool isFirst = !before;
            for (const PlacedPart* placed : parts)
            {
                const Syllable* syllable = syllableOf(voice, placed->part.event, verse);
                if (!syllable)
                    continue;
                if (syllable->isHeld)
                {
                    heldTo = placed->x + 0.7 * kSpace;
                    continue;
                }
                if (placed->part.continuation)
                    continue;
                const double width = syllableWidth(syllable->text);
                finish(placed->x - width / 2);
                system.syllables.push_back({syllable->text, voice, placed->part.event, verse, row,
                                            placed->x, width, isFirst && hasOther(verse)});
                isFirst = false;
                joins = syllable->joinsNext;
                end = placed->x + width / 2;
                heldTo.reset();
            }
            const Syllable* following = next(verse, parts.back()->part.event + 1);
            if (joins && following)
                finish(system.right);
            else if (!joins)
            {
                if (heldTo && following && following->isHeld)
                    heldTo = system.right;
                finish(system.right);
            }
            ++row;
        }
    }
}

void ScoreLayout::drawLyrics(wxGraphicsContext& gc, const System& system,
                             const std::vector<Highlight>& highlights) const
{
    const wxFontInfo style = wxFontInfo().Family(wxFONTFAMILY_ROMAN);
    for (const PlacedSyllable& syllable : system.syllables)
    {
        Part part;
        part.voice = syllable.voice;
        part.event = syllable.event;
        const double top = lyricsY(system, syllable.voice, syllable.row)
                           - kLyricsSize * kLineSpacing / 2;
        drawText(gc, wxString::FromUTF8(syllable.text), syllable.x, top, kLyricsSize, 0.5,
                 syllable.width + kWordGap / 2, style, colourOf(part, highlights));
        if (syllable.isNumbered)
            drawText(gc, wxString::Format("%d.", syllable.verse + 1),
                     syllable.x - syllable.width / 2 - 0.3 * kSpace, top, kLyricsSize, 1,
                     3 * kSpace, style, kInk);
    }
    gc.SetPen(wxPen(kInk, 1));
    for (const PlacedLyricsLine& line : system.lyricsLines)
    {
        const double y = lyricsY(system, line.voice, line.row);
        const double width = line.right - line.left;
        if (!line.isHyphen)
        {
            gc.StrokeLine(line.left, y + 0.45 * kSpace, line.right, y + 0.45 * kSpace);
            continue;
        }
        const int count = std::max(1, static_cast<int>(width / (12 * kSpace)));
        for (int i = 1; i <= count; ++i)
        {
            const double x = line.left + width * i / (count + 1);
            gc.StrokeLine(x - kHyphenWidth / 2, y + 0.1 * kSpace, x + kHyphenWidth / 2,
                          y + 0.1 * kSpace);
        }
    }
}

std::optional<ScoreLayout::Element> ScoreLayout::elementAt(const System& system,
                                                           const wxPoint2DDouble& place) const
{
    const auto isWithin = [&](double left, double right, double top, double bottom) {
        return place.m_x >= left && place.m_x <= right && place.m_y >= top && place.m_y <= bottom;
    };
    for (const PlacedText& text : system.texts)
    {
        const double y = (text.voice < 0 ? system.markY : system.staffBottoms[text.voice]) + text.y;
        if (isWithin(text.left, text.left + text.width, y - kTextRow / 2, y + kTextRow / 2))
            return Element{text.voice, text.event, text.mark};
    }
    for (const PlacedSyllable& syllable : system.syllables)
    {
        const double y = lyricsY(system, syllable.voice, syllable.row);
        if (isWithin(syllable.x - syllable.width / 2, syllable.x + syllable.width / 2,
                     y - kLyricsRow / 2, y + kLyricsRow / 2))
            return Element{syllable.voice, syllable.event, {}, syllable.verse};
    }
    for (const PlacedSign& sign : system.signs)
        if (isWithin(sign.left, sign.right, system.markY - 1.6 * kSpace,
                     system.markY + 1.6 * kSpace))
            return Element{-1, 0, sign.place};
    for (const PlacedEnding& ending : system.endings)
        if (isWithin(ending.left, ending.right, system.endingY - 0.4 * kSpace,
                     system.endingY + kEndingHeight))
            return Element{-1, 0, ending.place};
    for (const PlacedSign& repeat : system.repeats)
        for (const double staffBottom : system.staffBottoms)
            if (isWithin(repeat.left, repeat.right, staffBottom - 4 * kSpace, staffBottom))
                return Element{-1, 0, repeat.place};
    for (const PlacedFermata& fermata : system.fermatas)
    {
        const double y = system.staffBottoms[fermata.voice] + fermata.y;
        if (isWithin(fermata.x - kFermataWidth / 2, fermata.x + kFermataWidth / 2,
                     y - kFermataHeight, y + 0.3 * kSpace))
            return Element{fermata.voice, fermata.event, {}};
    }
    return std::nullopt;
}

void ScoreLayout::drawAnnotations(wxGraphicsContext& gc, const System& system,
                                  const std::vector<Highlight>& highlights) const
{
    const auto colourOfEvent = [&](int voice, std::size_t event) {
        Part part;
        part.voice = voice;
        part.event = event;
        return colourOf(part, highlights);
    };
    const auto colourOfMark = [&](const MarkPlace& place) {
        for (const Highlight& highlight : highlights)
            if (highlight.mark == place)
                return highlight.colour;
        return kInk;
    };

    for (const PlacedSign& repeat : system.repeats)
    {
        const bool isStart = repeat.place.mark == Mark::RepeatStart;
        const double x = isStart ? repeat.left : repeat.right;
        glyphs::setColour(gc, colourOfMark(repeat.place), kSpace);
        glyphs::repeatLines(gc, x, system.staffBottoms.front() - 4 * kSpace,
                            system.staffBottoms.back(), kSpace, isStart);
        for (const double staffBottom : system.staffBottoms)
            glyphs::repeatDots(gc, x, staffBottom, kSpace, isStart);
    }

    const wxFontInfo style = wxFontInfo().Family(wxFONTFAMILY_ROMAN).Bold().Italic();
    for (const PlacedSign& sign : system.signs)
    {
        const wxColour colour = colourOfMark(sign.place);
        glyphs::setColour(gc, colour, kSpace);
        const Mark mark = sign.place.mark;
        if (mark == Mark::Segno)
            glyphs::segno(gc, sign.left + 1.2 * kSpace, system.markY, kSpace);
        else if (mark == Mark::Coda)
            glyphs::coda(gc, sign.left + 1.2 * kSpace, system.markY, kSpace);
        else
        {
            double right = sign.right;
            if (mark == Mark::ToCoda)
            {
                glyphs::coda(gc, right - 0.9 * kSpace, system.markY, 0.7 * kSpace);
                right -= 2.1 * kSpace;
            }
            drawText(gc, markText(mark), right, system.markY - kMarkSize * kLineSpacing / 2,
                     kMarkSize, 1, right - sign.left, style, colour);
        }
    }
    for (const PlacedEnding& ending : system.endings)
    {
        const wxColour colour = colourOfMark(ending.place);
        const double bottom = system.endingY + kEndingHeight;
        glyphs::setColour(gc, colour, kSpace);
        gc.StrokeLine(ending.left, system.endingY, ending.right, system.endingY);
        if (ending.closes)
            gc.StrokeLine(ending.right, system.endingY, ending.right, bottom);
        if (!ending.starts)
            continue;
        gc.StrokeLine(ending.left, system.endingY, ending.left, bottom);
        drawText(gc, markText(ending.place.mark), ending.left + 0.6 * kSpace,
                 system.endingY + 0.1 * kSpace, kEndingSize, 0, ending.right - ending.left,
                 wxFontInfo().Family(wxFONTFAMILY_ROMAN).Bold(), colour);
    }

    for (const PlacedFingering& fingering : system.fingerings)
    {
        const double top = system.staffBottoms[fingering.voice] + fingering.y
                           - kFingeringSize * kLineSpacing / 2;
        double x = fingering.x - fingeringWidth(fingering.text) / 2 + kValveWidth / 2;
        for (const char valve : fingering.text)
        {
            if (valve == ' ')
                continue;
            drawText(gc, wxString(valve), x, top, kFingeringSize, 0.5, kValveWidth,
                     wxFontInfo().Family(wxFONTFAMILY_ROMAN),
                     colourOfEvent(fingering.voice, fingering.event));
            x += kValveWidth;
        }
    }
    for (const PlacedFermata& fermata : system.fermatas)
    {
        glyphs::setColour(gc, colourOfEvent(fermata.voice, fermata.event), kSpace);
        glyphs::fermata(gc, fermata.x, system.staffBottoms[fermata.voice] + fermata.y, kSpace);
    }
    for (const PlacedText& text : system.texts)
    {
        const bool isOfSign = text.voice < 0;
        const double y = (isOfSign ? system.markY : system.staffBottoms[text.voice]) + text.y;
        drawText(gc, wxString::FromUTF8(text.text), text.left,
                 y - kElementTextSize * kLineSpacing / 2, kElementTextSize, 0, text.width,
                 wxFontInfo().Family(wxFONTFAMILY_ROMAN).Italic(),
                 isOfSign ? colourOfMark(text.mark) : colourOfEvent(text.voice, text.event));
    }
}
