#include "musicxml/MusicXml.h"

#include <wx/file.h>
#include <wx/log.h>
#include <wx/mstream.h>
#include <wx/wfstream.h>
#include <wx/xml/xml.h>
#include <wx/zipstrm.h>

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <map>
#include <memory>
#include <set>
#include <sstream>
#include <stdexcept>
#include <tuple>

namespace musicxml
{
namespace
{
constexpr const char* kSoftware = "Rastralo"; ///< Marks files written by this program.
constexpr const char* kOldSoftware = "Partitura"; ///< The same, from before it was renamed.

/// @brief Name of the field for Score::joinsRests.
constexpr const char* kJoinsRestsField = "rastralo-join-rests";
constexpr const char* kOldJoinsRestsField = "partitura-join-rests"; ///< Its name in old files.
/// @brief Name of the field for ImportResult::original.
constexpr const char* kOriginalField = "rastralo-original";
constexpr const char* kOldOriginalField = "partitura-original"; ///< Its name in old files.
/// @brief Name of the fields for voices on the staff of another one, which has the part's name.
///
/// They contain the id of the part, "yes" or "no" for being shown, the volume and the name.
constexpr const char* kSecondVoiceField = "rastralo-second-voice";
/// @brief Name of the fields for voices with VoiceEntry::showsFingerings.
///
/// They contain the id of the part and the number of the voice within it. The fingerings are also
/// written at the notes, for other programs.
constexpr const char* kFingeringsField = "rastralo-fingerings";
/// @brief Name of the field for Score::isConcertPitch. The notes are always written as the players
///        read them.
constexpr const char* kConcertPitchField = "rastralo-concert-pitch";
constexpr const char* kTextCredit = "text";    ///< Type of the text on the left.
constexpr const char* kLetters = "CDEFGAB";    ///< Names of the notes, by letter of Pitch::step.
constexpr int kDivisions = kTicksPerWhole / 4; ///< Units of a duration per quarter note: ticks.

/// @brief Height of a staff in tenths of a staff space.
///
/// MusicXML measures in this unit; the staff height gives the scale.
constexpr double kStaffTenths = 40;

/// @brief Height of a staff as printed: 4 spaces of 5 points.
constexpr double kStaffMillimetres = 20 / 72.0 * 25.4;

constexpr double kEpsilon = 0.01;              ///< Times closer than this many ticks are equal.
constexpr double kMaxMeasureTicks = 300000;    ///< Guards against nonsense durations.

/// @brief Names of the note values in MusicXML, by denominator.
const std::pair<int, const char*> kTypes[] = {{1, "whole"},    {2, "half"},  {4, "quarter"},
                                              {8, "eighth"},   {16, "16th"}, {32, "32nd"},
                                              {64, "64th"},    {128, "128th"}};

// ---------------------------------------------------------------- writing

/// @brief Finds the name of a note value.
/// @param denominator Note value, for example 4 for a quarter note.
/// @return Its name in MusicXML.
const char* typeName(int denominator)
{
    for (const auto& [value, name] : kTypes)
        if (value == denominator)
            return name;
    return "quarter";
}

/// @brief Finds the name of an accidental.
/// @param alter Positive for a sharp, negative for a flat, 0 for a natural.
/// @return Its name in MusicXML.
const char* accidentalName(int alter)
{
    return alter > 0 ? "sharp" : alter < 0 ? "flat" : "natural";
}

/// @brief Prepares text for being used in XML.
/// @param text Any text in UTF-8.
/// @return The text with &, < and > replaced, and without the control characters that XML
///         does not allow.
std::string escaped(const std::string& text)
{
    std::string result;
    for (const char c : text)
    {
        if (c == '&')
            result += "&amp;";
        else if (c == '<')
            result += "&lt;";
        else if (c == '>')
            result += "&gt;";
        else if (static_cast<unsigned char>(c) >= 0x20 || c == '\n' || c == '\t')
            result += c; // XML does not allow other control characters
    }
    return result;
}

/// @brief Writes a marking.
/// @param out       Receives the XML.
/// @param type      The marking as XML.
/// @param placement "above" or "below" the staff.
/// @param sound     Its meaning for programs that play the file, as XML; may be empty.
/// @param voice     Number of the voice it belongs to; 0 for all.
void writeDirection(std::ostream& out, const std::string& type, const char* placement,
                    const std::string& sound, int voice = 0)
{
    out << "      <direction placement=\"" << placement << "\"><direction-type>" << type
        << "</direction-type>";
    if (voice > 0)
        out << "<voice>" << voice << "</voice>";
    out << sound << "</direction>\n";
}

/// @brief Writes the repeats and their endings at one side of a measure, if there are any.
///
/// Other programs expect them in every part.
/// @param out     Receives the XML.
/// @param score   The score.
/// @param endings Its endings.
/// @param measure Index of the measure.
/// @param isStart Whether to write those at the start of the measure, or those at its end.
void writeBarline(std::ostream& out, const Score& score, const std::vector<Ending>& endings,
                  int measure, bool isStart)
{
    std::string content;
    const auto marks = score.marks.find(measure);
    const bool isRepeated =
        marks != score.marks.end()
        && marks->second.count(isStart ? Mark::RepeatStart : Mark::RepeatEnd) > 0;
    if (isRepeated)
        content += isStart ? "<bar-style>heavy-light</bar-style>"
                           : "<bar-style>light-heavy</bar-style>";
    for (const Ending& ending : endings)
    {
        if ((isStart ? ending.first : ending.last) != measure)
            continue;
        const bool isFirst = ending.mark == Mark::FirstEnding;
        // The bracket of the second ending stays open.
        content += std::string("<ending number=\"") + (isFirst ? "1" : "2") + "\" type=\""
                   + (isStart ? "start" : isFirst ? "stop" : "discontinue") + "\"/>";
    }
    if (isRepeated)
        content += isStart ? "<repeat direction=\"forward\"/>" : "<repeat direction=\"backward\"/>";
    if (!content.empty())
        out << "      <barline location=\"" << (isStart ? "left" : "right") << "\">" << content
            << "</barline>\n";
}

/// @brief Writes the signs for jumps in a measure, without repeats and endings.
/// @param out     Receives the XML.
/// @param score   The score.
/// @param measure Index of the measure.
/// @param atStart Whether to write those at the start of the measure, or those at its end.
void writeMarks(std::ostream& out, const Score& score, int measure, bool atStart)
{
    const auto marks = score.marks.find(measure);
    if (marks == score.marks.end())
        return;
    for (const Mark mark : marks->second)
    {
        // A text of the user follows the sign.
        const auto found = score.markTexts.find({measure, mark});
        const std::string text =
            found == score.markTexts.end()
                ? std::string()
                : "</direction-type><direction-type><words>" + escaped(found->second) + "</words>";
        const std::string words =
            std::string("<words>") + markText(mark) + "</words>" + text;
        if (mark == Mark::Segno && atStart)
            writeDirection(out, "<segno/>" + text, "above", "<sound segno=\"segno\"/>");
        else if (mark == Mark::Coda && atStart)
            writeDirection(out, "<coda/>" + text, "above", "<sound coda=\"coda\"/>");
        else if (mark == Mark::ToCoda && !atStart)
            writeDirection(out, words, "above", "<sound tocoda=\"coda\"/>");
        else if (mark == Mark::DalSegnoAlCoda && !atStart)
            writeDirection(out, words, "above", "<sound dalsegno=\"segno\"/>");
        else if (mark == Mark::DaCapoAlCoda && !atStart)
            writeDirection(out, words, "above", "<sound dacapo=\"yes\"/>");
    }
}

/// @brief Writes the tempo marks of a measure. The position in the file stays at its start.
/// @param out     Receives the XML.
/// @param score   The score.
/// @param measure Index of the measure.
void writeTempos(std::ostream& out, const Score& score, int measure)
{
    const int start = score.measureStart(measure);
    const int end = score.measureStart(measure + 1);
    for (auto mark = score.tempos.lower_bound(start);
         mark != score.tempos.end() && mark->first < end; ++mark)
    {
        // Go there and back, as not every voice has a note at this time.
        const auto move = [&](const char* name) {
            if (mark->first > start)
                out << "      <" << name << "><duration>" << mark->first - start << "</duration></"
                    << name << ">\n";
        };
        const std::string tempo = std::to_string(mark->second);
        move("forward");
        writeDirection(out,
                       "<metronome><beat-unit>quarter</beat-unit><per-minute>" + tempo
                           + "</per-minute></metronome>",
                       "above", "<sound tempo=\"" + tempo + "\"/>");
        move("backup");
    }
}

/// @brief Writes the start or end of a hairpin.
/// @param out   Receives the XML.
/// @param type  "crescendo", "diminuendo" or "stop".
/// @param voice Number of the voice within its part.
void writeWedge(std::ostream& out, const char* type, int voice)
{
    writeDirection(out,
                   std::string("<wedge type=\"") + type + "\" number=\"" + std::to_string(voice)
                       + "\"/>",
                   "below", "", voice);
}

/// @brief The names of the articulations in the file.
constexpr std::pair<Articulation, const char*> kArticulationNames[] = {
    {Articulation::Staccato, "staccato"},
    {Articulation::Staccatissimo, "staccatissimo"},
    {Articulation::Tenuto, "tenuto"},
    {Articulation::Accent, "accent"},
    {Articulation::Marcato, "strong-accent"}};

/// @brief Writes the syllables of a note.
/// @param events The events of its voice.
/// @param event  Index of the note.
/// @return The XML.
std::string lyricsXml(const std::vector<Event>& events, std::size_t event)
{
    std::string result;
    for (const auto& entry : events[event].lyrics)
    {
        const int verse = entry.first;
        const Syllable& syllable = entry.second;
        bool isInWord = false; // whether a syllable of the same word is before this one
        for (std::size_t i = event; i-- > 0;)
            if (const auto found = events[i].lyrics.find(verse);
                found != events[i].lyrics.end() && !found->second.isHeld)
            {
                isInWord = found->second.joinsNext;
                break;
            }
        if (syllable.isHeld && isInWord)
            continue; // the hyphen shows this

        std::size_t next = event + 1;
        while (next < events.size() && !events[next].isRest() && !isSung(events, next))
            ++next; // tied
        bool goesOn = false;
        if (next < events.size())
            if (const auto found = events[next].lyrics.find(verse);
                found != events[next].lyrics.end())
                goesOn = found->second.isHeld;

        result += "        <lyric number=\"" + std::to_string(verse + 1) + "\">";
        if (syllable.isHeld)
        {
            result += std::string("<extend type=\"") + (goesOn ? "continue" : "stop") + "\"/>";
        }
        else
        {
            const char* const syllabic = isInWord ? (syllable.joinsNext ? "middle" : "end")
                                                  : (syllable.joinsNext ? "begin" : "single");
            result += std::string("<syllabic>") + syllabic + "</syllabic><text>"
                      + escaped(syllable.text) + "</text>";
            if (goesOn && !syllable.joinsNext)
                result += "<extend type=\"start\"/>";
        }
        result += "</lyric>\n";
    }
    return result;
}

/// @brief Writes a note, chord or rest, with its loudness marking.
/// @param out    Receives the XML.
/// @param part   The symbol to write.
/// @param events The events of its voice.
/// @param slurs  The slurs of its voice.
/// @param voice  Number of the voice within its part.
/// @param fingering The fingering of the note; empty for none.
void writePart(std::ostream& out, const Part& part, const std::vector<Event>& events,
               const std::vector<Slur>& slurs, int voice, const std::string& fingering)
{
    const Event& event = events[part.event];
    // Slurs that meet at a note have different numbers, and so do those of different voices.
    std::string noteMarks; // for the first note of a chord
    for (std::size_t s = 0; s < slurs.size(); ++s)
    {
        const std::string number = "\" number=\"" + std::to_string(2 * (voice - 1) + static_cast<int>(s % 2) + 1) + "\"/>";
        if (slurs[s].last == part.event && !part.tiedToNext)
            noteMarks += "<slur type=\"stop" + number;
        if (slurs[s].first == part.event && !part.continuation)
            noteMarks += "<slur type=\"start" + number;
    }
    if (event.dynamic != Dynamic::None && !part.continuation)
        writeDirection(out,
                       std::string("<dynamics><") + dynamicName(event.dynamic) + "/></dynamics>",
                       "below", "", voice);
    if (!event.text.empty() && !part.continuation)
        writeDirection(out, "<words>" + escaped(event.text) + "</words>", "above", "", voice);
    if (event.hasFermata && part.isLast)
        noteMarks += "<fermata/>";
    const bool isTriplet = part.triplet.unit != 0;
    if (isTriplet && part.event == part.triplet.first && !part.continuation)
        noteMarks += "<tuplet type=\"start\"/>";
    if (isTriplet && part.event == part.triplet.last && part.isLast)
        noteMarks += "<tuplet type=\"stop\"/>";
    if (!event.articulations.empty() && !event.isRest() && !part.continuation)
    {
        noteMarks += "<articulations>";
        for (const auto& [articulation, name] : kArticulationNames)
            if (event.articulations.count(articulation) > 0)
                noteMarks += std::string("<") + name + "/>";
        noteMarks += "</articulations>";
    }
    if (!fingering.empty() && !part.continuation)
        noteMarks += "<technical><fingering>" + fingering + "</fingering></technical>";
    const std::size_t notes = std::max<std::size_t>(1, event.pitches.size());
    for (std::size_t i = 0; i < notes; ++i)
    {
        const bool tieStop =
            !event.isRest()
            && (part.continuation || isTiedFromPrevious(events, part.event, event.pitches[i]));
        const bool tieStart =
            part.tiedToNext
            || (!event.isRest() && isTiedFromPrevious(events, part.event + 1, event.pitches[i]));
        out << (part.isHidden ? "      <note print-object=\"no\">\n" : "      <note>\n");
        if (event.isRest())
        {
            out << "        <rest/>\n";
        }
        else
        {
            const Pitch& pitch = event.pitches[i];
            if (i > 0)
                out << "        <chord/>\n";
            out << "        <pitch><step>" << kLetters[pitch.letter()] << "</step>";
            if (pitch.alter != 0)
                out << "<alter>" << pitch.alter << "</alter>";
            // The format has no others, and a file that cannot be opened would be worse.
            out << "<octave>" << std::clamp(pitch.octave(), 0, 9) << "</octave></pitch>\n";
        }
        out << "        <duration>" << part.value.ticks() << "</duration>\n";
        if (tieStop)
            out << "        <tie type=\"stop\"/>\n";
        if (tieStart)
            out << "        <tie type=\"start\"/>\n";
        out << "        <voice>" << voice << "</voice>\n"
            << "        <type>" << typeName(part.value.denominator) << "</type>\n";
        if (part.value.dotted)
            out << "        <dot/>\n";
        if (!event.isRest() && part.accidentals[i])
            out << "        <accidental>" << accidentalName(*part.accidentals[i])
                << "</accidental>\n";
        if (isTriplet)
            out << "        <time-modification><actual-notes>3</actual-notes>"
                << "<normal-notes>2</normal-notes><normal-type>" << typeName(part.triplet.unit)
                << "</normal-type></time-modification>\n";
        const std::string marks = i == 0 ? noteMarks : std::string();
        if (tieStop || tieStart || !marks.empty())
        {
            out << "        <notations>";
            if (tieStop)
                out << "<tied type=\"stop\"/>";
            if (tieStart)
                out << "<tied type=\"start\"/>";
            out << marks << "</notations>\n";
        }
        if (i == 0 && !part.continuation)
            out << lyricsXml(events, part.event);
        out << "      </note>\n";
    }
}

/// @brief Converts a length to the unit of MusicXML.
/// @param millimetres Length in millimetres.
/// @return Length in tenths of a staff space.
double toTenths(double millimetres)
{
    return millimetres * kStaffTenths / kStaffMillimetres;
}

/// @brief Writes the text above the music.
///
/// The positions are for other programs; we place the heading ourselves.
/// @param out   Receives the XML.
/// @param score The score.
void writeCredits(std::ostream& out, const Score& score)
{
    const double margin = 15;
    const double width = score.paper.width / 10.0;
    const double top = score.paper.height / 10.0 - margin;
    const auto write = [&](const char* type, const std::string& text, double x, double y, int size,
                           const char* justify) {
        if (!text.empty())
            out << "  <credit page=\"1\"><credit-type>" << type << "</credit-type><credit-words"
                << " default-x=\"" << toTenths(x) << "\" default-y=\"" << toTenths(y)
                << "\" font-size=\"" << size << "\" justify=\"" << justify
                << "\" valign=\"top\">" << escaped(text) << "</credit-words></credit>\n";
    };
    write("title", score.heading.title, width / 2, top, 18, "center");
    write("subtitle", score.heading.subtitle, width / 2, top - 9, 11, "center");
    write("composer", score.heading.composer, width - margin, top - 15, 10, "right");
    write(kTextCredit, score.heading.text, margin, top - 15, 10, "left");
}

/// @brief Writes the scale and the paper size.
/// @param out   Receives the XML.
/// @param paper The paper size.
void writeDefaults(std::ostream& out, PaperSize paper)
{
    const auto tenths = [](int size) { return toTenths(size / 10.0); };
    out << std::fixed << std::setprecision(4) << "  <defaults>\n"
        << "    <scaling><millimeters>" << kStaffMillimetres << "</millimeters><tenths>"
        << static_cast<int>(kStaffTenths) << "</tenths></scaling>\n"
        << "    <page-layout><page-height>" << tenths(paper.height) << "</page-height><page-width>"
        << tenths(paper.width) << "</page-width></page-layout>\n"
        << "  </defaults>\n";
}

/// @brief Formats a key signature.
/// @param key The key signature.
/// @return The XML.
std::string keyXml(KeySignature key)
{
    return "        <key><fifths>" + std::to_string(key.fifths) + "</fifths></key>\n";
}

/// @brief Formats a time signature.
/// @param time The time signature.
/// @return The XML.
std::string timeXml(TimeSignature time)
{
    return "        <time><beats>" + std::to_string(time.beats) + "</beats><beat-type>"
           + std::to_string(time.beatUnit) + "</beat-type></time>\n";
}

/// @brief Formats a clef.
/// @param clef The clef.
/// @return The XML.
std::string clefXml(Clef clef)
{
    return std::string("        <clef><sign>")
           + (clef == Clef::Treble ? "G</sign><line>2" : "F</sign><line>4") + "</line></clef>\n";
}

/// @brief Formats the distance between the written and the sounding notes.
/// @param semitones The distance; negative if it sounds lower.
/// @return The XML.
std::string transposeXml(int semitones)
{
    // An octave has 7 steps and 12 semitones.
    const int chromatic = semitones % 12;
    const int diatonic = static_cast<int>(std::lround(chromatic * 7 / 12.0));
    std::string octaves;
    if (semitones / 12 != 0)
        octaves = "<octave-change>" + std::to_string(semitones / 12) + "</octave-change>";
    return "        <transpose><diatonic>" + std::to_string(diatonic) + "</diatonic><chromatic>"
           + std::to_string(chromatic) + "</chromatic>" + octaves + "</transpose>\n";
}

/// @brief Writes the key signature, the time signature and the clef of a voice, and how its
///        instrument sounds.
/// @param out  Receives the XML.
/// @param score The score.
/// @param index Index of the voice.
void writeAttributes(std::ostream& out, const Score& score, int index)
{
    const Voice& voice = score.voices[static_cast<std::size_t>(index)];
    const int semitones = infoOf(voice.entry.instrument).semitones;
    out << "      <attributes>\n"
        << "        <divisions>" << kDivisions << "</divisions>\n"
        << keyXml(score.voiceKeyAt(static_cast<std::size_t>(index), 0)) << timeXml(score.time)
        << clefXml(voice.clef)
        << (voice.entry.isShown ? "" : "        <staff-details print-object=\"no\"/>\n")
        << (semitones != 0 ? transposeXml(semitones) : "")
        << "      </attributes>\n";
}

/// @brief Writes the signatures and clefs that change in a measure. The position in the file stays
///        at its start.
/// @param out     Receives the XML.
/// @param score   The score.
/// @param index   Index of the voice.
/// @param measure Index of the measure, which is not the first one.
void writeChanges(std::ostream& out, const Score& score, int index, int measure)
{
    const Voice& voice = score.voices[static_cast<std::size_t>(index)];
    const int start = score.measureStart(measure);
    std::string first;
    if (score.keyChanges.count(measure) > 0)
        first += keyXml(score.voiceKeyAt(static_cast<std::size_t>(index), measure));
    if (const auto time = score.timeChanges.find(measure); time != score.timeChanges.end())
        first += timeXml(time->second);
    if (const auto clef = voice.clefChanges.find(start); clef != voice.clefChanges.end())
        first += clefXml(clef->second);
    if (!first.empty())
        out << "      <attributes>\n" << first << "      </attributes>\n";
}

/// @brief Writes the clefs that change within a measure. The position in the file stays at its
///        start.
/// @param out     Receives the XML.
/// @param score   The score.
/// @param voice   The voice.
/// @param measure Index of the measure.
void writeClefsWithin(std::ostream& out, const Score& score, const Voice& voice, int measure)
{
    const int start = score.measureStart(measure);
    const int end = score.measureStart(measure + 1);
    for (auto clef = voice.clefChanges.upper_bound(start);
         clef != voice.clefChanges.end() && clef->first < end; ++clef)
    {
        const std::string duration =
            "<duration>" + std::to_string(clef->first - start) + "</duration>";
        out << "      <forward>" << duration << "</forward>\n"
            << "      <attributes>\n" << clefXml(clef->second) << "      </attributes>\n"
            << "      <backup>" << duration << "</backup>\n";
    }
}

/// @brief Writes the list of parts with the names, instruments and volumes of the voices.
/// @param out   Receives the XML.
/// @param score The score.
void writePartList(std::ostream& out, const Score& score)
{
    out << "  <part-list>\n";
    for (std::size_t v = 0; v < score.voices.size(); ++v)
    {
        if (score.voices[v].entry.sharesStaff)
            continue; // see kSecondVoiceField
        // Other programs need something to list a voice without a name.
        const std::string& name = score.voices[v].entry.name;
        out << "    <score-part id=\"P" << v + 1 << "\"><part-name print-object=\""
            << (name.empty() ? "no" : "yes") << "\">"
            << (name.empty() ? "Voice " + std::to_string(v + 1) : escaped(name))
            << "</part-name>";
        const InstrumentInfo& instrument = infoOf(score.voices[v].entry.instrument);
        const bool isTransposing = instrument.kind != InstrumentKind::AsWritten;
        const int volume = score.voices[v].entry.volume;
        const std::string id = "P" + std::to_string(v + 1) + "-I1";
        // The volume belongs to an instrument, which has to be listed first.
        if (isTransposing || volume != kFullVolume)
        {
            const std::string sound = instrument.sound;
            out << "<score-instrument id=\"" << id << "\"><instrument-name>"
                << (isTransposing ? instrument.name : "Piano") << "</instrument-name>"
                << (sound.empty() ? "" : "<instrument-sound>" + sound + "</instrument-sound>")
                << "</score-instrument>";
        }
        if (volume != kFullVolume)
            out << "<midi-instrument id=\"" << id << "\"><volume>" << volume
                << "</volume></midi-instrument>";
        out << "</score-part>\n";
    }
    out << "  </part-list>\n";
}

/// @brief Writes the notes of a voice in one measure, with their markings.
/// @param out      Receives the XML.
/// @param score    The score.
/// @param measure  The measure.
/// @param index    Its index.
/// @param voice    Index of the voice.
/// @param number   Number of the voice within its part.
/// @param slurs    The slurs of the voice.
/// @param eventEnd Time where the previous event of the voice ended, which is moved on.
void writeBar(std::ostream& out, const Score& score, const Measure& measure, int index, int voice,
              int number, const std::vector<Slur>& slurs, int& eventEnd)
{
    const std::vector<Event>& events = score.voices[voice].events;
    for (const Part& part : measure.parts)
    {
        if (part.voice != voice)
            continue;
        const std::size_t i = part.event;
        const Hairpin hairpin = events[i].hairpin;
        if (!part.continuation)
            eventEnd += events[i].value.ticks();
        if (hairpin != Hairpin::None && !part.continuation
            && (i == 0 || events[i - 1].hairpin != hairpin))
            writeWedge(out, hairpin == Hairpin::Crescendo ? "crescendo" : "diminuendo", number);
        writePart(out, part, events, slurs, number,
                  fingeringAt(score, static_cast<std::size_t>(voice), i));
        if (hairpin != Hairpin::None
            && score.measureStart(index) + part.tick + part.value.ticks() == eventEnd
            && (i + 1 == events.size() || events[i + 1].hairpin != hairpin))
            writeWedge(out, "stop", number);
    }
    // Skip, rather than rest, where nothing has been entered yet.
    if (const int missing = score.measureLength(index) - measure.ticks[voice]; missing > 0)
        out << "      <forward><duration>" << missing << "</duration></forward>\n";
}

/// @brief Writes a staff with one or two voices as a part of its own.
///
/// The first part also contains the tempo marks and the signs for jumps, which apply to all.
/// @param out      Receives the XML.
/// @param score    The score.
/// @param measures Its measures.
/// @param voice    Index of the first voice on the staff.
void writeStaff(std::ostream& out, const Score& score, const std::vector<Measure>& measures,
                int voice)
{
    const auto next = static_cast<std::size_t>(voice) + 1;
    const int count = next < score.voices.size() && score.voices[next].entry.sharesStaff ? 2 : 1;
    std::vector<std::vector<Slur>> slurs;
    slurs.reserve(static_cast<std::size_t>(count));
    for (int v = 0; v < count; ++v)
        slurs.push_back(slursOf(score.voices[voice + v].events));
    std::vector<int> eventEnds(slurs.size()); // of the events being written
    const std::vector<Ending> endings = endingsOf(score);
    out << "  <part id=\"P" << voice + 1 << "\">\n";
    for (std::size_t m = 0; m < measures.size(); ++m)
    {
        const int index = static_cast<int>(m);
        const int number = score.barNumber(index);
        out << "    <measure number=\"" << number << (number == 0 ? "\" implicit=\"yes" : "")
            << "\">\n";
        writeBarline(out, score, endings, index, true);
        if (m == 0)
            writeAttributes(out, score, voice);
        else
            writeChanges(out, score, voice, index);
        writeClefsWithin(out, score, score.voices[voice], index);
        if (voice == 0)
        {
            writeTempos(out, score, index);
            writeMarks(out, score, index, true);
        }
        for (int v = 0; v < count; ++v)
        {
            if (v > 0)
                out << "      <backup><duration>" << score.measureLength(index)
                    << "</duration></backup>\n";
            writeBar(out, score, measures[m], index, voice + v, v + 1,
                     slurs[static_cast<std::size_t>(v)], eventEnds[static_cast<std::size_t>(v)]);
        }
        if (voice == 0)
            writeMarks(out, score, index, false);
        writeBarline(out, score, endings, index, false);
        out << "    </measure>\n";
    }
    out << "  </part>\n";
}

// ---------------------------------------------------------------- reading

/// @brief Finds an element directly within another one.
/// @param node The outer element.
/// @param name Name of the wanted element.
/// @return The first one of this name, or null.
const wxXmlNode* child(const wxXmlNode* node, const char* name)
{
    for (const wxXmlNode* c = node->GetChildren(); c; c = c->GetNext())
        if (c->GetType() == wxXML_ELEMENT_NODE && c->GetName() == name)
            return c;
    return nullptr;
}

/// @brief Removes white space at both ends.
/// @param text The text.
/// @return The text without it.
wxString trimmed(const wxString& text)
{
    return wxString(text).Trim(true).Trim(false);
}

/// @brief Reads the text of an element within another one.
/// @param node The outer element.
/// @param name Name of the wanted element.
/// @return Its text without surrounding white space; empty if there is no such element.
wxString childText(const wxXmlNode* node, const char* name)
{
    const wxXmlNode* c = child(node, name);
    return c ? trimmed(c->GetNodeContent()) : wxString();
}

/// @brief Reads a whole number.
/// @param text     The text.
/// @param fallback Result if the text is not a number, or an unreasonably large one.
/// @return The number.
int toInt(const wxString& text, int fallback)
{
    long value = 0;
    return text.ToCLong(&value) && value > -1000000 && value < 1000000
               ? static_cast<int>(value)
               : fallback;
}

/// @brief Reads a decimal number.
/// @param text     The text.
/// @param fallback Result if the text is not a finite number.
/// @return The number.
double toDouble(const wxString& text, double fallback)
{
    double value = 0;
    return text.ToCDouble(&value) && std::isfinite(value) ? value : fallback;
}

/// @brief A note, chord or rest as found in the file.
struct Item
{
    std::size_t measure = 0;         ///< Index of the measure in the file.
    double start = 0;                ///< In ticks within the measure.
    double end = 0;                  ///< In ticks within the measure.
    std::vector<Pitch> pitches;      ///< Sorted low to high; none for a rest.
    std::vector<Pitch> tieStarts;    ///< Pitches tied to the next note.
    std::vector<Pitch> tieStops;     ///< Pitches tied to the previous note.
    Dynamic dynamic = Dynamic::None; ///< Loudness marking, set by attachDynamics().
    Hairpin hairpin = Hairpin::None; ///< Hairpin, set by attachHairpins().
    bool hasFermata = false;         ///< Whether there is a fermata.
    std::set<Articulation> articulations; ///< How to play it.
    std::string text;                ///< Text in UTF-8, set by attachTexts().
    std::map<int, Syllable> lyrics;  ///< The syllables by verse.
    std::set<int> heldVerses;        ///< Verses where a line follows the syllable.
    int triplet = 0;                 ///< As in NoteValue; may be wrong or incomplete.
};

/// @brief A loudness marking, which files keep apart from the notes.
struct FoundDynamic
{
    int part = 0;                    ///< Index of the part.
    int staff = 1;                   ///< Number of the staff within the part.
    std::string voice;               ///< Voice as named in the file; may be empty.
    std::size_t measure = 0;         ///< Index of the measure in the file.
    double position = 0;             ///< In ticks within the measure.
    Dynamic dynamic = Dynamic::None; ///< The marking.
};

/// @brief A text found in the file, which belongs to a note or rest.
struct FoundText
{
    int part = 0;            ///< Index of the part.
    int staff = 1;           ///< Number of the staff within the part.
    std::string voice;       ///< Voice as named in the file; may be empty.
    std::size_t measure = 0; ///< Index of the measure in the file.
    double position = 0;     ///< In ticks within the measure.
    std::string text;        ///< The text in UTF-8.
};

/// @brief A sign for jumps found in the file.
struct FoundMark
{
    std::size_t measure = 0; ///< Index of the measure in the file.
    Mark mark = Mark::Segno; ///< The sign.
    std::string text;        ///< Text in UTF-8 that belongs to it.
};

/// @brief A tempo found in the file.
struct FoundTempo
{
    std::size_t measure = 0; ///< Index of the measure in the file.
    double position = 0;     ///< In ticks within the measure.
    int tempo = 0;           ///< Quarter notes per minute.
    bool isWritten = false;  ///< Shown in the score, rather than only meant for playing.
};

/// @brief A clef found in the file.
struct FoundClef
{
    std::size_t measure = 0;  ///< Index of the measure in the file.
    double position = 0;      ///< In ticks within the measure.
    Clef clef = Clef::Treble; ///< The clef.
};

/// @brief A hairpin found in the file.
struct FoundHairpin
{
    int part = 0;                 ///< Index of the part.
    int staff = 1;                ///< Number of the staff within the part.
    std::string voice;            ///< Voice as named in the file; may be empty.
    Hairpin type = Hairpin::None; ///< Crescendo or diminuendo.
    std::size_t firstMeasure = 0; ///< Index of the measure where it starts.
    double start = 0;             ///< In ticks within the first measure.
    std::size_t lastMeasure = 0;  ///< Index of the measure where it ends.
    double end = 0;               ///< In ticks within the last measure.
    bool closed = false;          ///< Whether its end has been found.
};

/// @brief Identifies a voice in the file: index of the part, number of the staff, voice name.
using LineKey = std::tuple<int, int, std::string>;

/// @brief Tells whether a pitch is in a list.
/// @param pitches The list.
/// @param pitch   The pitch.
/// @return True if it is.
bool contains(const std::vector<Pitch>& pitches, const Pitch& pitch)
{
    return std::find(pitches.begin(), pitches.end(), pitch) != pitches.end();
}

/// @brief A voice as found in the file.
struct Line
{
    int order = 0;           ///< Order of appearance in the file.
    std::vector<Item> items; ///< Its notes and rests as they appear in the file.

    /// @brief Tells whether there is anything to hear.
    /// @return False if there are only rests.
    bool hasNotes() const
    {
        return std::any_of(items.begin(), items.end(),
                           [](const Item& item) { return !item.pitches.empty(); });
    }
};

/// @brief Which events a note of the file became.
struct Place
{
    bool isUsed = false;   ///< False if the note was left out.
    std::size_t first = 0; ///< Index of the first event.
    std::size_t last = 0;  ///< Index of the last event.
};

/// @brief A slur found in the file, by indices into Line::items.
struct FoundSlur
{
    LineKey line;          ///< The voice.
    std::size_t first = 0; ///< The note where it starts.
    std::size_t last = 0;  ///< The note where it ends.
};

/// @brief A key signature as a part is written.
struct PartKey
{
    KeySignature key;  ///< What the player reads.
    int semitones = 0; ///< From the written to the sounding notes.
};

/// @brief How the instrument of a part sounds.
struct Transposition
{
    int current = 0;       ///< From the written to the sounding notes, at the place being read.
    bool isChosen = false; ///< Whether the instrument has been chosen, at the first note.
    InstrumentKind kind = InstrumentKind::AsWritten; ///< The instrument of the whole part.
};

/// @brief Converts a MusicXML document to a score.
///
/// The file is read into lists first, as parts, voices and markings may come in any order.
/// Then everything is put on a common time line. Use an object only once.
class Importer
{
public:
    /// @brief Prepares the conversion.
    /// @param result Receives the score and the warnings. It has to outlive this object.
    explicit Importer(ImportResult& result) : m_result(result) {}

    /// @brief Reads the whole document.
    /// @param root The root element, "score-partwise".
    /// @throws std::runtime_error with a message for the user if this is not possible.
    void run(const wxXmlNode* root)
    {
        readPaper(root);
        readHeading(root);
        readPartList(root);
        readSettings(root);
        int part = 0;
        for (const wxXmlNode* node = root->GetChildren(); node; node = node->GetNext())
            if (node->GetName() == "part")
            {
                m_partIds.push_back(node->GetAttribute("id"));
                readPart(node, part++);
            }
        if (part == 0)
            throw std::runtime_error("The file does not contain any music.");

        chooseKeys();
        m_result.score.time = foundTime(0);
        m_result.score.key = foundKey(0);
        if (!m_openSlurs.empty())
            warnMarkings();
        placeMeasures();
        placeChanges(m_times, m_result.score.time, m_result.score.timeChanges);
        placeChanges(m_keys, m_result.score.key, m_result.score.keyChanges);
        attachDynamics();
        attachTexts();
        attachHairpins();
        placeMarks();
        placeTempos();
        buildVoices(part);
        tidyChanges(m_result.score);
        if (m_isConcertPitch)
            setConcertPitch(m_result.score, true);
    }

private:
    /// @brief Tells the user about something that was left out or changed.
    /// @param text A sentence. The same one is shown only once.
    void warn(const char* text) { m_result.warnings.insert(text); }

    /// @brief Reads the text above the music.
    /// @param root The root element.
    void readHeading(const wxXmlNode* root)
    {
        // What is printed on the page comes first, then the general information.
        std::map<wxString, wxString> texts;
        const auto add = [&](const wxString& type, const wxString& text) {
            if (!text.empty())
                texts.try_emplace(type, text);
        };
        for (const wxXmlNode* node = root->GetChildren(); node; node = node->GetNext())
        {
            if (node->GetName() != "credit" || node->GetAttribute("page", "1") != "1")
                continue;
            wxString words;
            for (const wxXmlNode* c = node->GetChildren(); c; c = c->GetNext())
                if (c->GetName() == "credit-words")
                    words += c->GetNodeContent();
            add(childText(node, "credit-type"), trimmed(words));
        }
        if (const wxXmlNode* work = child(root, "work"))
            add("title", childText(work, "work-title"));
        add("title", childText(root, "movement-title"));
        if (const wxXmlNode* identification = child(root, "identification"))
            for (const wxXmlNode* c = identification->GetChildren(); c; c = c->GetNext())
                if (c->GetName() == "creator")
                    add(c->GetAttribute("type"), trimmed(c->GetNodeContent()));
        add(kTextCredit, texts["lyricist"]);

        const auto singleLine = [&](const char* type) { return onOneLine(texts[type]); };
        wxString text = texts[kTextCredit];
        text.Replace("\r", "");
        m_result.score.heading = {singleLine("title"), singleLine("subtitle"),
                                  singleLine("composer"), text.utf8_string()};
    }

    /// @brief Joins the lines of a text.
    /// @param text The text.
    /// @return The text in UTF-8, without line breaks.
    static std::string onOneLine(wxString text)
    {
        text.Replace("\r", "");
        text.Replace("\n", " ");
        return text.utf8_string();
    }

    /// @brief Reads what only Rastralo knows about the whole score.
    /// @param root The root element.
    void readSettings(const wxXmlNode* root)
    {
        const wxXmlNode* identification = child(root, "identification");
        const wxXmlNode* fields = identification ? child(identification, "miscellaneous") : nullptr;
        for (const wxXmlNode* node = fields ? fields->GetChildren() : nullptr; node;
             node = node->GetNext())
        {
            const wxString name = node->GetAttribute("name");
            if (name == kConcertPitchField && m_result.writtenByRastralo)
                m_isConcertPitch = trimmed(node->GetNodeContent()) == "yes";
            else if (name == kJoinsRestsField || name == kOldJoinsRestsField)
                m_result.score.joinsRests = trimmed(node->GetNodeContent()) != "no";
            else if (name == kFingeringsField && m_result.writtenByRastralo)
                m_withFingerings.insert(trimmed(node->GetNodeContent()));
            else if (name == kSecondVoiceField && m_result.writtenByRastralo)
            {
                wxString left = trimmed(node->GetNodeContent());
                const auto nextWord = [&left] {
                    wxString others;
                    wxString word = left.BeforeFirst(' ', &others);
                    left = others;
                    return word;
                };
                const wxString id = nextWord();
                VoiceEntry entry;
                entry.isShown = nextWord() != "no";
                entry.volume = std::clamp(toInt(nextWord(), kFullVolume), 0, kFullVolume);
                entry.name = onOneLine(left);
                entry.sharesStaff = true;
                m_secondVoices[id] = entry;
            }
            else if (name == kOriginalField || name == kOldOriginalField)
                m_result.original = node->GetNodeContent();
        }
    }

    /// @brief Reads the volumes and sounds of the parts, and their names as far as they are to be
    ///        printed.
    /// @param root The root element.
    void readPartList(const wxXmlNode* root)
    {
        const wxXmlNode* list = child(root, "part-list");
        for (const wxXmlNode* node = list ? list->GetChildren() : nullptr; node;
             node = node->GetNext())
        {
            if (node->GetName() != "score-part")
                continue;
            // Before voices had names, Rastralo wrote ones like "Voice 1" without this
            // attribute.
            const wxString otherwise = m_result.writtenByRastralo ? "no" : "yes";
            const wxXmlNode* name = child(node, "part-name");
            if (name && name->GetAttribute("print-object", otherwise) != "no")
                m_names[node->GetAttribute("id")] = onOneLine(trimmed(name->GetNodeContent()));
            // Of several instruments, the first one counts.
            if (const wxXmlNode* instrument = child(node, "score-instrument"))
                m_sounds[node->GetAttribute("id")] =
                    childText(instrument, "instrument-sound").utf8_string();
            if (const wxXmlNode* instrument = child(node, "midi-instrument"))
            {
                const double volume = toDouble(childText(instrument, "volume"), kFullVolume);
                m_volumes[node->GetAttribute("id")] =
                    static_cast<int>(std::lround(std::clamp<double>(volume, 0, kFullVolume)));
            }
        }
    }

    /// @brief Reads the paper size, if there is a valid one.
    /// @param root The root element.
    void readPaper(const wxXmlNode* root)
    {
        const wxXmlNode* defaults = child(root, "defaults");
        const wxXmlNode* scaling = defaults ? child(defaults, "scaling") : nullptr;
        const wxXmlNode* page = defaults ? child(defaults, "page-layout") : nullptr;
        if (!scaling || !page)
            return;
        const double tenths = toDouble(childText(scaling, "tenths"), 0);
        const double millimetres = toDouble(childText(scaling, "millimeters"), 0);
        if (tenths <= 0 || millimetres <= 0)
            return;
        const auto size = [&](const char* name) {
            const double value = toDouble(childText(page, name), 0) * 10 * millimetres / tenths;
            return static_cast<int>(std::lround(std::clamp(value, 0.0, 1e6)));
        };
        const PaperSize paper{size("page-width"), size("page-height")};
        if (paper.isValid())
            m_result.score.paper = paper;
    }

    /// @brief Reads all measures of a part.
    /// @param partNode The element of the part.
    /// @param part     Index of the part.
    void readPart(const wxXmlNode* partNode, int part)
    {
        double divisions = 1;
        std::size_t measure = 0;
        for (const wxXmlNode* node = partNode->GetChildren(); node; node = node->GetNext())
        {
            if (node->GetName() != "measure")
                continue;
            if (measure == 0 && node->GetAttribute("implicit") == "yes")
                m_startsImplicit = true;
            const double length = readMeasure(node, part, measure, divisions);
            if (measure >= m_lengths.size())
                m_lengths.resize(measure + 1, 0.0);
            m_lengths[measure] = std::max(m_lengths[measure], length);
            ++measure;
        }
        if (m_openEnding)
            warnEndings();
        m_openEnding.reset();
    }

    /// @brief Reads the notes and markings of a measure.
    /// @param measureNode The element of the measure.
    /// @param part        Index of the part.
    /// @param measure     Index of the measure.
    /// @param divisions   Units of a duration per quarter note. It is changed if the measure
    ///                    says so, and applies to the following ones, too.
    /// @return Length of the measure in ticks.
    double readMeasure(const wxXmlNode* measureNode, int part, std::size_t measure,
                       double& divisions)
    {
        double position = 0;
        double chordStart = 0;
        double length = 0;
        for (const wxXmlNode* node = measureNode->GetChildren(); node; node = node->GetNext())
        {
            const wxString& name = node->GetName();
            if (name == "attributes")
            {
                const double value = toDouble(childText(node, "divisions"), divisions);
                if (value > 0)
                    divisions = value;
                readAttributes(node, part, measure, position);
            }
            else if (name == "note")
            {
                if (child(node, "grace"))
                {
                    warn("Grace notes were left out.");
                    continue;
                }
                const double duration = readDuration(node, divisions);
                const bool chord = child(node, "chord") != nullptr;
                if (!chord)
                {
                    chordStart = position;
                    position += duration;
                }
                if (child(node, "cue"))
                    warn("Cue notes were left out.");
                else
                    readNote(node, part, measure, chordStart, duration, chord);
            }
            else if (name == "backup")
            {
                position = std::max(0.0, position - readDuration(node, divisions));
            }
            else if (name == "forward")
            {
                position += readDuration(node, divisions);
            }
            else if (name == "direction")
            {
                const double offset =
                    toDouble(childText(node, "offset"), 0) * kDivisions / divisions;
                readDirection(node, part, measure, position + offset);
            }
            else if (name == "sound")
            {
                foundTempo(toDouble(node->GetAttribute("tempo"), 0), measure, position, false);
            }
            else if (name == "barline")
            {
                readBarline(node, measure);
            }
            else if (name == "harmony" || name == "figured-bass")
            {
                warnMarkings();
            }
            if (position > kMaxMeasureTicks)
                throw std::runtime_error("The file contains invalid note durations.");
            length = std::max(length, position);
        }
        return length;
    }

    /// @brief Tells the user that markings were left out.
    void warnMarkings()
    {
        warn("Some markings were left out.");
    }

    /// @brief Tells the user that endings were left out.
    void warnEndings()
    {
        warn("Only first and second endings of repeats are supported. Others were left out.");
    }

    /// @brief Reads the start or the end of an ending. Its bars are known at the end.
    /// @param node    The "ending" element.
    /// @param measure Index of the measure.
    void readEnding(const wxXmlNode* node, std::size_t measure)
    {
        const wxString number = trimmed(node->GetAttribute("number"));
        if (number != "1" && number != "2")
        {
            warnEndings();
            return;
        }
        const Mark mark = number == "1" ? Mark::FirstEnding : Mark::SecondEnding;
        if (node->GetAttribute("type") == "start")
        {
            if (m_openEnding)
                warnEndings();
            m_openEnding = {measure, mark, {}};
            return;
        }
        if (!m_openEnding || m_openEnding->mark != mark)
        {
            warnEndings();
            return;
        }
        for (std::size_t m = m_openEnding->measure; m <= measure; ++m)
            m_marks.push_back({m, mark, {}});
        m_openEnding.reset();
    }

    /// @brief Reads the repeats and endings at a barline.
    /// @param node    The "barline" element.
    /// @param measure Index of the measure.
    void readBarline(const wxXmlNode* node, std::size_t measure)
    {
        if (const wxXmlNode* ending = child(node, "ending"))
            readEnding(ending, measure);
        const wxXmlNode* repeat = child(node, "repeat");
        if (!repeat)
            return;
        const wxString direction = repeat->GetAttribute("direction");
        if (direction == "forward")
            m_marks.push_back({measure, Mark::RepeatStart, {}});
        else if (direction == "backward")
            m_marks.push_back({measure, Mark::RepeatEnd, {}});
        if (toInt(repeat->GetAttribute("times"), 2) > 2)
            warn("Bars that are to be played more than twice are only repeated once.");
    }

    /// @brief Reads a marking such as a loudness, hairpin, tempo or jump.
    /// @param node     The "direction" element.
    /// @param part     Index of the part.
    /// @param measure  Index of the measure.
    /// @param position In ticks within the measure.
    void readDirection(const wxXmlNode* node, int part, std::size_t measure, double position)
    {
        const wxXmlNode* sound = child(node, "sound");
        double tempo = sound ? toDouble(sound->GetAttribute("tempo"), 0) : 0;
        bool isWritten = false; // or only meant for playing
        // Text that we write ourselves may sound like a jump; those have a meaning for playing.
        const bool mayJump = !m_result.writtenByRastralo || sound;
        const std::size_t marksBefore = m_marks.size();
        std::string text;
        for (const wxXmlNode* type = node->GetChildren(); type; type = type->GetNext())
        {
            if (type->GetName() != "direction-type")
                continue;
            for (const wxXmlNode* c = type->GetChildren(); c; c = c->GetNext())
            {
                if (c->GetType() != wxXML_ELEMENT_NODE)
                    continue;
                const wxString& name = c->GetName();
                if (name == "dynamics")
                {
                    FoundDynamic found;
                    found.part = part;
                    found.staff = useStaff(part, toInt(childText(node, "staff"), 1));
                    found.voice = childText(node, "voice").utf8_string();
                    found.measure = measure;
                    found.position = position;
                    found.dynamic = readDynamic(c);
                    if (found.dynamic != Dynamic::None)
                        m_dynamics.push_back(found);
                }
                else if (name == "wedge")
                {
                    readWedge(c, node, part, measure, position);
                }
                else if (name == "segno")
                {
                    m_marks.push_back({measure, Mark::Segno, {}});
                }
                else if (name == "coda")
                {
                    const bool jump = sound && sound->HasAttribute("tocoda");
                    m_marks.push_back({measure, jump ? Mark::ToCoda : Mark::Coda, {}});
                }
                else if (name == "metronome" && readMetronome(c) > 0)
                {
                    tempo = readMetronome(c);
                    isWritten = true;
                }
                else if (name == "words")
                {
                    const wxString words = c->GetNodeContent();
                    if (mayJump && m_marks.size() == marksBefore && readJump(words, measure))
                        continue;
                    if (const std::string line = onOneLine(trimmed(words)); !line.empty())
                        text += (text.empty() ? "" : " ") + line;
                }
                else
                {
                    warnMarkings();
                }
            }
        }
        foundTempo(tempo, measure, position, isWritten);
        if (text.empty())
            return;
        if (m_marks.size() > marksBefore)
            m_marks.back().text = text;
        else
            m_texts.push_back({part, useStaff(part, toInt(childText(node, "staff"), 1)),
                               childText(node, "voice").utf8_string(), measure, position, text});
    }

    /// @brief Reads a tempo mark.
    /// @param node The "metronome" element.
    /// @return Quarter notes per minute, or 0 if it does not say.
    static double readMetronome(const wxXmlNode* node)
    {
        const wxString unit = childText(node, "beat-unit");
        double quarters = 0;
        for (const auto& [name, length] : {std::pair("whole", 4.0), {"half", 2.0},
                                           {"quarter", 1.0}, {"eighth", 0.5}, {"16th", 0.25}})
            if (unit == name)
                quarters = length;
        if (child(node, "beat-unit-dot"))
            quarters *= 1.5;
        return quarters * toDouble(childText(node, "per-minute"), 0);
    }

    /// @brief Remembers a tempo, limited to the allowed range.
    /// @param quartersPerMinute The tempo; ignored if it is 0 or less.
    /// @param measure           Index of the measure.
    /// @param position          In ticks within the measure.
    /// @param isWritten         Whether it is shown, rather than only meant for playing.
    void foundTempo(double quartersPerMinute, std::size_t measure, double position, bool isWritten)
    {
        if (quartersPerMinute > 0)
            m_tempos.push_back({measure, position,
                                static_cast<int>(std::lround(std::clamp(
                                    quartersPerMinute, double(kMinTempo), double(kMaxTempo)))),
                                isWritten});
    }

    /// @brief Adds the tempos to the score, without the repeated ones.
    void placeTempos()
    {
        std::map<int, FoundTempo> byTime;
        for (const FoundTempo& found : m_tempos)
        {
            // Parts often repeat the marks of the first one.
            const int time =
                static_cast<int>(std::lround(m_starts[found.measure] + found.position));
            const auto [entry, isNew] = byTime.try_emplace(time, found);
            if (!isNew && found.isWritten && !entry->second.isWritten)
                entry->second = found;
        }
        Score& score = m_result.score;
        for (const auto& [time, found] : byTime)
            // Many programs repeat the tempo without showing it.
            if (found.isWritten || score.tempos.empty()
                || score.tempos.rbegin()->second != found.tempo)
                score.tempos.emplace(time, found.tempo);
    }

    /// @brief Reads the start or end of a hairpin.
    /// @param wedge     The "wedge" element.
    /// @param direction The "direction" element around it.
    /// @param part      Index of the part.
    /// @param measure   Index of the measure.
    /// @param position  In ticks within the measure.
    void readWedge(const wxXmlNode* wedge, const wxXmlNode* direction, int part,
                   std::size_t measure, double position)
    {
        const wxString type = wedge->GetAttribute("type");
        const std::pair<int, int> key{part, toInt(wedge->GetAttribute("number"), 1)};
        if (type == "crescendo" || type == "diminuendo")
        {
            FoundHairpin found;
            found.part = part;
            found.staff = useStaff(part, toInt(childText(direction, "staff"), 1));
            found.voice = childText(direction, "voice").utf8_string();
            found.type = type == "crescendo" ? Hairpin::Crescendo : Hairpin::Diminuendo;
            found.firstMeasure = measure;
            found.start = position;
            m_openHairpins[key] = m_hairpins.size();
            m_hairpins.push_back(found);
        }
        else if (type == "stop")
        {
            const auto open = m_openHairpins.find(key);
            if (open == m_openHairpins.end())
                return;
            FoundHairpin& found = m_hairpins[open->second];
            found.lastMeasure = measure;
            found.end = position;
            found.closed = true;
            m_openHairpins.erase(open);
        }
    }

    /// @brief Gives each hairpin to the notes and rests it covers.
    void attachHairpins()
    {
        for (const FoundHairpin& found : m_hairpins)
        {
            // The given voice, or else the first one of the staff with notes
            Line* target = nullptr;
            const auto exact = m_lines.find({found.part, found.staff, found.voice});
            if (exact != m_lines.end())
                target = &exact->second;
            for (auto& [key, line] : m_lines)
                if (exact == m_lines.end() && std::get<0>(key) == found.part
                    && std::get<1>(key) == found.staff && line.hasNotes()
                    && (!target || line.order < target->order))
                    target = &line;

            bool used = false;
            if (target && found.closed)
            {
                const double start = m_starts[found.firstMeasure] + found.start;
                const double end = m_starts[found.lastMeasure] + found.end;
                for (Item& item : target->items)
                {
                    const double time = m_starts[item.measure] + item.start;
                    if (time > start - kEpsilon && time < end - kEpsilon)
                    {
                        item.hairpin = found.type;
                        used = true;
                    }
                }
            }
            if (!used)
                warnMarkings();
        }
    }

    /// @brief Recognizes the usual ways of writing the jumps.
    /// @param words   The text in the score.
    /// @param measure Index of the measure.
    /// @return False if the text means something else.
    bool readJump(const wxString& words, std::size_t measure)
    {
        wxString text = words.Lower();
        for (const char* ignored : {" ", ".", "\n", "\t"})
            text.Replace(ignored, "");
        if (text == "tocoda" || text == "alcoda")
            m_marks.push_back({measure, Mark::ToCoda, {}});
        else if (text == "dsalcoda" || text == "dalsegnoalcoda")
            m_marks.push_back({measure, Mark::DalSegnoAlCoda, {}});
        else if (text == "dcalcoda" || text == "dacapoalcoda")
            m_marks.push_back({measure, Mark::DaCapoAlCoda, {}});
        else
            return text.empty();
        return true;
    }

    /// @brief Reads a loudness marking.
    /// @param node The "dynamics" element.
    /// @return The marking or a similar one; Dynamic::None if there is none.
    Dynamic readDynamic(const wxXmlNode* node)
    {
        const wxXmlNode* c = node->GetChildren();
        while (c && c->GetType() != wxXML_ELEMENT_NODE)
            c = c->GetNext();
        const wxString name = c ? c->GetName() : wxString();
        for (const Dynamic dynamic : kDynamics)
            if (name == dynamicName(dynamic))
                return dynamic;

        const auto similar = [&] {
            if (name.StartsWith("pppp"))
                return Dynamic::PPP;
            if (name.StartsWith("ffff"))
                return Dynamic::FFF;
            for (const char* accent : {"sf", "sff", "sffz", "fz", "rf", "rfz", "sfp", "sfpp"})
                if (name == accent)
                    return Dynamic::SFZ;
            return Dynamic::None;
        }();
        if (similar == Dynamic::None)
            warnMarkings();
        else
            warn("Some loudness markings were replaced by similar ones.");
        return similar;
    }

    /// @brief Finds the note that a marking belongs to.
    /// @tparam Found FoundDynamic or FoundText.
    /// @param found The marking.
    /// @return The note at its position, or else the next one of the measure in the same staff;
    ///         null if there is none.
    template <class Found>
    Item* itemAt(const Found& found)
    {
        Item* best = nullptr;
        bool bestIsSameVoice = false;
        for (auto& [key, line] : m_lines)
        {
            if (std::get<0>(key) != found.part || std::get<1>(key) != found.staff)
                continue;
            const bool sameVoice = std::get<2>(key) == found.voice;
            for (Item& item : line.items)
            {
                if (item.measure != found.measure || item.start < found.position - kEpsilon)
                    continue;
                const double gain = best ? best->start - item.start : 0;
                if (!best || gain > kEpsilon || (gain > -kEpsilon && sameVoice && !bestIsSameVoice))
                {
                    best = &item;
                    bestIsSameVoice = sameVoice;
                }
            }
        }
        return best;
    }

    /// @brief Gives each loudness marking to a note.
    void attachDynamics()
    {
        for (const FoundDynamic& found : m_dynamics)
            if (Item* item = itemAt(found))
                item->dynamic = found.dynamic;
            else
                warnMarkings();
    }

    /// @brief Gives each text to a note or rest.
    void attachTexts()
    {
        for (const FoundText& found : m_texts)
            if (Item* item = itemAt(found))
                item->text += (item->text.empty() ? "" : " ") + found.text;
            else
                warnMarkings();
    }

    /// @brief Adds the signs for jumps to the score.
    ///
    /// Our bars may be numbered differently from the measures of the file.
    void placeMarks()
    {
        Score& score = m_result.score;
        for (const auto& [measure, mark, text] : m_marks)
        {
            const double time = isAtStart(mark) ? m_starts[measure] + kEpsilon
                                                : m_starts[measure] + m_lengths[measure]
                                                      - kEpsilon;
            const int place = score.measureAt(static_cast<int>(time));
            score.marks[place].insert(mark);
            if (!text.empty())
                score.markTexts[{place, mark}] = text;
        }
    }

    /// @brief Reads the length of a note or of a move in time.
    /// @param node      The element containing the duration.
    /// @param divisions Units of a duration per quarter note.
    /// @return Length in ticks, not negative.
    double readDuration(const wxXmlNode* node, double divisions)
    {
        const double value = toDouble(childText(node, "duration"), 0);
        return std::max(0.0, value) * kDivisions / divisions;
    }

    /// @brief Reads the staves, clefs, key and time signature.
    /// @param node     The "attributes" element.
    /// @param part     Index of the part.
    /// @param measure  Index of the measure.
    /// @param position In ticks within the measure.
    void readAttributes(const wxXmlNode* node, int part, std::size_t measure, double position)
    {
        // Signatures belong to whole bars. Some programs write those of the next one at the end.
        const std::size_t first = position > kEpsilon ? measure + 1 : measure;
        // The key that follows is the one of this instrument.
        if (const wxXmlNode* transpose = child(node, "transpose"))
            m_transpositions[part].current =
                toInt(childText(transpose, "chromatic"), 0)
                + 12 * std::clamp(toInt(childText(transpose, "octave-change"), 0), -5, 5);
        for (const wxXmlNode* c = node->GetChildren(); c; c = c->GetNext())
        {
            const wxString& name = c->GetName();
            if (name == "staves")
            {
                useStaff(part, toInt(trimmed(c->GetNodeContent()), 1));
            }
            else if (name == "key")
            {
                readKey(c, part, first);
            }
            else if (name == "time")
            {
                readTime(c, part, first);
            }
            else if (name == "staff-details")
            {
                // Other programs also hide staves for a few lines only.
                if (m_result.writtenByRastralo && c->GetAttribute("print-object") == "no")
                    m_hiddenParts.insert(part);
            }
            else if (name == "clef")
            {
                const int staff = useStaff(part, toInt(c->GetAttribute("number"), 1));
                const wxString sign = childText(c, "sign");
                if (sign != "G" && sign != "F")
                    warn("Clefs other than treble and bass were replaced by treble.");
                const Clef clef = sign == "F" ? Clef::Bass : Clef::Treble;
                m_clefs[{part, staff}].push_back({measure, position, clef});
            }
        }
    }

    /// @brief Finds the key signature of a measure, as far as the file was read.
    /// @param measure Index of the measure in the file.
    /// @return The key signature, without sharps or flats if there is none yet.
    KeySignature foundKey(std::size_t measure) const
    {
        const auto next = m_keys.upper_bound(measure);
        return next == m_keys.begin() ? KeySignature{} : std::prev(next)->second;
    }

    /// @brief Finds the time signature of a measure, as far as the file was read.
    /// @param measure Index of the measure in the file.
    /// @return The time signature. Before the first one, it is that one.
    TimeSignature foundTime(std::size_t measure) const
    {
        if (m_times.empty())
            return {};
        const auto next = m_times.upper_bound(measure);
        return next == m_times.begin() ? next->second : std::prev(next)->second;
    }

    /// @brief Adds the changes of a signature to the score.
    ///
    /// Our bars may be divided differently from the measures of the file, if some of these do not
    /// have the length that the time signature says. Then, a change has to wait for the next bar.
    /// @tparam T The signature.
    /// @param found   The signatures, by measure of the file.
    /// @param current The one at the start of the score.
    /// @param changes Receives the later ones.
    template <class T>
    void placeChanges(const std::map<std::size_t, T>& found, T current, std::map<int, T>& changes)
    {
        constexpr int kTolerance = 1; // some programs write rounded durations
        const Score& score = m_result.score;
        for (const auto& [measure, value] : found)
        {
            if (measure >= m_starts.size() || value == current)
                continue;
            current = value;
            const int start = static_cast<int>(std::lround(m_starts[measure]));
            int place = score.measureAt(start + kTolerance);
            if (start > score.measureStart(place) + kTolerance)
            {
                warn("Some changes of the key or time signature were moved to the next bar.");
                ++place;
            }
            if (!changes.empty())
                place = std::max(place, changes.rbegin()->first);
            changes[place] = value;
        }
    }

    /// @brief Reads a key signature. chooseKeys() decides which ones apply.
    ///
    /// Accidentals follow from the pitches, so the music stays right with any key signature.
    /// @param node  The "key" element.
    /// @param part  Index of the part.
    /// @param first Index of the first measure it applies to.
    void readKey(const wxXmlNode* node, int part, std::size_t first)
    {
        constexpr int kInvalid = KeySignature::kMax + 1;
        const KeySignature key{toInt(childText(node, "fifths"), kInvalid)};
        if (std::abs(key.fifths) > KeySignature::kMax)
        {
            warn("An unsupported key signature was replaced by accidentals.");
            return;
        }
        const auto [found, isNew] =
            m_partKeys[part].try_emplace(first, PartKey{key, m_transpositions[part].current});
        if (!isNew && !(found->second.key == key))
            warnKeys();
    }

    /// @brief Tells the user that the parts do not fit together.
    void warnKeys()
    {
        warn("Different key signatures at the same time were replaced by the first one and "
             "accidentals.");
    }

    /// @brief Finds the key signature that a part is written in, as far as the file was read.
    /// @param part    Index of the part.
    /// @param measure Index of the measure in the file.
    /// @return The key signature, without sharps or flats if there is none yet.
    KeySignature partKeyAt(int part, std::size_t measure) const
    {
        const auto keys = m_partKeys.find(part);
        if (keys == m_partKeys.end())
            return {};
        const auto next = keys->second.upper_bound(measure);
        return next == keys->second.begin() ? KeySignature{} : std::prev(next)->second.key;
    }

    /// @brief Chooses the key signatures of the score, as they sound.
    ///
    /// They are those of the first part that has any. Parts that sound as written come first:
    /// some for horn or trumpet have no key signature, whatever the others have.
    void chooseKeys()
    {
        const auto isConcert = [](const auto& entry) {
            return std::all_of(entry.second.begin(), entry.second.end(), [](const auto& found) {
                return found.second.semitones % 12 == 0;
            });
        };
        auto chosen = std::find_if(m_partKeys.begin(), m_partKeys.end(), isConcert);
        if (chosen == m_partKeys.end())
            chosen = m_partKeys.begin();
        if (chosen == m_partKeys.end())
            return;
        for (const auto& [measure, found] : chosen->second)
            m_keys[measure] = soundingKeyOf(found, measure);
        for (const auto& [part, keys] : m_partKeys)
            for (const auto& [measure, found] : keys)
                if (!(writtenKeyOf(foundKey(measure), found.semitones) == found.key))
                    warnKeys();
    }

    /// @brief Finds how a key signature sounds.
    ///
    /// F sharp and G flat major sound the same, and some instruments read both in the same way.
    /// The right one is that which fits to the most parts.
    /// @param found   The key signature of a part.
    /// @param measure Index of the measure in the file.
    /// @return The key signature in concert pitch.
    KeySignature soundingKeyOf(const PartKey& found, std::size_t measure) const
    {
        const KeySignature first =
            InstrumentInfo{InstrumentKind::AsWritten, "", found.semitones, ""}.concertKey(
                found.key);
        KeySignature best = first;
        std::ptrdiff_t most = -1;
        for (const int fifths : {first.fifths, first.fifths + 12, first.fifths - 12})
        {
            const KeySignature key{fifths};
            if (std::abs(fifths) > KeySignature::kMax
                || !(writtenKeyOf(key, found.semitones) == found.key))
                continue;
            const auto fitting =
                std::count_if(m_partKeys.begin(), m_partKeys.end(), [&](const auto& entry) {
                    const auto other = entry.second.find(measure);
                    return other != entry.second.end()
                           && writtenKeyOf(key, other->second.semitones) == other->second.key;
                });
            if (fitting > most)
            {
                best = key;
                most = fitting;
            }
        }
        return best;
    }

    /// @brief Finds how a sounding key signature is written.
    /// @param concert   The key signature in concert pitch.
    /// @param semitones From the written to the sounding notes.
    /// @return The written one.
    static KeySignature writtenKeyOf(KeySignature concert, int semitones)
    {
        return InstrumentInfo{InstrumentKind::AsWritten, "", semitones, ""}.writtenKey(concert);
    }

    /// @brief Chooses the instrument of a part, unless that was done already.
    /// @param part Index of the part.
    /// @return How it sounds.
    const Transposition& chooseInstrument(int part)
    {
        Transposition& found = m_transpositions[part];
        if (!found.isChosen)
            found.kind = instrumentFor(found.current,
                                       m_sounds[m_partIds[static_cast<std::size_t>(part)]]);
        found.isChosen = true;
        return found;
    }

    /// @brief Writes a pitch for the instrument that the whole part gets.
    ///
    /// The first note decides which one that is. Notes are only changed if there
    /// is none for the distance, or if the distance changes later.
    /// @param pitch   The pitch in the file.
    /// @param part    Index of the part.
    /// @param measure Index of the measure.
    /// @return The pitch to use.
    Pitch forInstrument(const Pitch& pitch, int part, std::size_t measure)
    {
        const Transposition& found = chooseInstrument(part);
        const int semitones = found.current - infoOf(found.kind).semitones;
        if (semitones == 0)
            return pitch;
        warn("Some notes were written at another pitch, as an instrument is not supported or "
             "changes within the piece. They sound the same.");
        const KeySignature key = partKeyAt(part, measure);
        const KeySignature concert =
            InstrumentInfo{found.kind, "", found.current, ""}.concertKey(key);
        return movedPitch(pitch, semitones, key, infoOf(found.kind).writtenKey(concert));
    }

    /// @brief Finds an instrument.
    /// @param semitones From the written to the sounding notes.
    /// @param sound     Its standard sound; may be empty or less exact than ours.
    /// @return The one that fits best, or InstrumentKind::AsWritten if there is none.
    static InstrumentKind instrumentFor(int semitones, const std::string& sound)
    {
        if (semitones == 0)
            return InstrumentKind::AsWritten;
        // Whether one sound is the other one or a kind of it, as "brass.trumpet.bflat".
        const auto isKindOf = [](const std::string& special, const std::string& general) {
            return !general.empty() && (special + ".").rfind(general + ".", 0) == 0;
        };
        InstrumentKind best = InstrumentKind::AsWritten;
        for (const InstrumentInfo& info : allInstruments())
        {
            if (info.semitones != semitones)
                continue;
            const std::string own = info.sound;
            if (isKindOf(own, sound) || isKindOf(sound, own))
                return info.kind;
            // Otherwise one without a name of its own, if there is any.
            if (best == InstrumentKind::AsWritten || own.empty())
                best = info.kind;
        }
        return best;
    }

    /// @brief Reads a time signature. Those of the first part that has any apply to all parts.
    /// @param node  The "time" element.
    /// @param part  Index of the part.
    /// @param first Index of the first measure it applies to.
    void readTime(const wxXmlNode* node, int part, std::size_t first)
    {
        const TimeSignature time{toInt(childText(node, "beats"), 0),
                                 toInt(childText(node, "beat-type"), 0)};
        const bool supported = time.beats >= 1 && time.beats <= 32
                               && (time.beatUnit == 1 || time.beatUnit == 2 || time.beatUnit == 4
                                   || time.beatUnit == 8 || time.beatUnit == 16);
        if (!supported)
        {
            warn("An unsupported time signature was ignored.");
            return;
        }
        if (m_timePart.value_or(part) == part)
            m_times.try_emplace(first, time);
        m_timePart = m_timePart.value_or(part);
        if (!(foundTime(first) == time))
            warn("Different time signatures at the same time were replaced by the first one.");
    }

    /// @brief Registers a staff of a part.
    /// @param part  Index of the part.
    /// @param staff Number of the staff as found in the file.
    /// @return A valid number for it.
    int useStaff(int part, int staff)
    {
        staff = std::clamp(staff, 1, 32);
        int& count = m_staves[part];
        count = std::max(count, staff);
        return staff;
    }

    /// @brief Reads a note or rest.
    /// @param node     The "note" element.
    /// @param part     Index of the part.
    /// @param measure  Index of the measure.
    /// @param start    In ticks within the measure.
    /// @param duration In ticks.
    /// @param chord    Whether it belongs to the same chord as the previous note.
    void readNote(const wxXmlNode* node, int part, std::size_t measure, double start,
                  double duration, bool chord)
    {
        const int staff = useStaff(part, toInt(childText(node, "staff"), 1));
        const LineKey key{part, staff, childText(node, "voice").utf8_string()};
        const auto [entry, isNew] = m_lines.try_emplace(key);
        Line& line = entry->second;
        if (isNew)
            line.order = static_cast<int>(m_lines.size());

        const bool sameChord = chord && !line.items.empty()
                               && line.items.back().measure == measure
                               && std::abs(line.items.back().start - start) < kEpsilon;
        if (!sameChord)
        {
            Item item;
            item.measure = measure;
            item.start = start;
            item.end = start + duration;
            item.triplet = readTriplet(node);
            line.items.push_back(item);
        }
        Item& item = line.items.back();

        std::optional<Pitch> pitch;
        if (const wxXmlNode* pitchNode = child(node, "pitch"))
            pitch = addPitch(item, pitchNode, part);
        else if (child(node, "unpitched"))
            warn("Percussion notes were replaced by rests.");

        for (const wxXmlNode* c = node->GetChildren(); c; c = c->GetNext())
        {
            if (c->GetName() == "tie")
            {
                const bool isStart = c->GetAttribute("type") == "start";
                if (pitch)
                    (isStart ? item.tieStarts : item.tieStops).push_back(*pitch);
            }
            else if (c->GetName() == "lyric")
            {
                readLyric(c, part, item);
            }
            else if (c->GetName() == "notations")
            {
                item.hasFermata = item.hasFermata || child(c, "fermata");
                for (const wxXmlNode* n = c->GetChildren(); n; n = n->GetNext())
                    if (n->GetName() != "fermata" && n->GetType() == wxXML_ELEMENT_NODE && n->GetName() != "tied"
                        && n->GetName() != "tuplet" && n->GetName() != "slur"
                        && n->GetName() != "articulations"
                        && !(n->GetName() == "technical" && m_result.writtenByRastralo))
                        warnMarkings();
                for (const wxXmlNode* n = c->GetChildren(); n; n = n->GetNext())
                    if (n->GetName() == "articulations")
                        readArticulations(n, item);
                readSlurs(c, part, key, line.items.size() - 1);
            }
        }
    }

    /// @brief Finds out which verse a syllable belongs to.
    /// @param number The number in the file, which some programs replace by a name.
    /// @param part   Index of the part.
    /// @return The verse from 0; nothing if there are too many.
    std::optional<int> verseOf(wxString number, int part)
    {
        if (number.empty())
            number = "1";
        std::map<wxString, int>& verses = m_verses[part];
        if (const auto known = verses.find(number); known != verses.end())
            return known->second;
        // The number may be at the end, as in "part1verse2".
        std::size_t digits = number.length();
        while (digits > 0 && wxIsdigit(number[digits - 1]))
            --digits;
        const auto isFree = [&](int verse) {
            return verse >= 0 && verse < kMaxVerses
                   && std::none_of(verses.begin(), verses.end(),
                                   [&](const auto& entry) { return entry.second == verse; });
        };
        int verse = toInt(number.Mid(digits), 0) - 1;
        if (!isFree(verse))
            for (verse = 0; verse < kMaxVerses && !isFree(verse);)
                ++verse;
        if (verse == kMaxVerses)
            return std::nullopt;
        verses[number] = verse;
        return verse;
    }

    /// @brief Reads a syllable.
    /// @param node The "lyric" element.
    /// @param part Index of the part.
    /// @param item The note, which receives it unless it has one in this verse.
    void readLyric(const wxXmlNode* node, int part, Item& item)
    {
        Syllable syllable;
        bool isHeld = false;
        for (const wxXmlNode* c = node->GetChildren(); c; c = c->GetNext())
        {
            if (c->GetName() == "text")
                syllable.text += onOneLine(c->GetNodeContent());
            else if (c->GetName() == "elision") // joins two words on a note
                syllable.text += " ";
            else if (c->GetName() == "syllabic")
                syllable.joinsNext = trimmed(c->GetNodeContent()) == "begin"
                                     || trimmed(c->GetNodeContent()) == "middle";
            else if (c->GetName() == "extend")
                isHeld = true;
            else if (c->GetName() == "humming" || c->GetName() == "laughing")
                warnMarkings();
        }
        syllable.text = trimmed(wxString::FromUTF8(syllable.text)).utf8_string();
        syllable.isHeld = isHeld && syllable.text.empty();
        if (syllable.isEmpty())
            return;
        const auto verse = verseOf(node->GetAttribute("number"), part);
        if (!verse)
        {
            warn("Only nine verses of lyrics were loaded.");
            return;
        }
        if (item.lyrics.try_emplace(*verse, syllable).second && isHeld && !syllable.isHeld)
            item.heldVerses.insert(*verse);
    }

    /// @brief Marks the notes that a syllable is held for, which most files leave out.
    /// @param events The events of a voice with their lyrics.
    /// @param held   Verses with a line behind the syllable, by index of the event.
    static void holdSyllables(std::vector<Event>& events,
                              const std::map<std::size_t, std::set<int>>& held)
    {
        for (std::size_t i = 0; i < events.size(); ++i)
        {
            const std::map<int, Syllable> lyrics = events[i].lyrics;
            for (const auto& [verse, syllable] : lyrics)
            {
                const auto lines = held.find(i);
                const bool hasLine = lines != held.end() && lines->second.count(verse) > 0;
                if (syllable.isHeld || (!hasLine && !syllable.joinsNext))
                    continue;
                std::vector<std::size_t> notes;
                std::size_t next = i + 1;
                for (; next < events.size() && events[next].lyrics.count(verse) == 0
                       && !events[next].isRest(); ++next)
                    if (isSung(events, next))
                        notes.push_back(next);
                // A word needs to go on. Otherwise, the rest of it is missing.
                if (hasLine || (next < events.size() && !events[next].isRest()))
                    for (const std::size_t note : notes)
                        events[note].lyrics[verse] = {"", false, true};
            }
        }
    }

    /// @brief Reads the articulations of a note.
    /// @param node The "articulations" element.
    /// @param item Receives them. Of those that contradict each other, the first one stays.
    void readArticulations(const wxXmlNode* node, Item& item)
    {
        const auto add = [&](Articulation articulation) {
            if (std::none_of(item.articulations.begin(), item.articulations.end(),
                             [&](Articulation a) { return excludeEachOther(a, articulation); }))
                item.articulations.insert(articulation);
        };
        for (const wxXmlNode* c = node->GetChildren(); c; c = c->GetNext())
        {
            if (c->GetType() != wxXML_ELEMENT_NODE)
                continue;
            const auto* const known = std::find_if(
                std::begin(kArticulationNames), std::end(kArticulationNames),
                [&](const auto& entry) { return c->GetName() == entry.second; });
            if (known != std::end(kArticulationNames))
            {
                add(known->first);
            }
            else if (c->GetName() == "detached-legato") // a line with a dot
            {
                add(Articulation::Tenuto);
                add(Articulation::Staccato);
            }
            else if (c->GetName() == "spiccato") // looks the same
            {
                add(Articulation::Staccatissimo);
            }
            else
            {
                warnMarkings();
            }
        }
    }

    /// @brief Reads whether a note belongs to a triplet.
    /// @param node The "note" element.
    /// @return Denominator of the three equal parts of the triplet, or 0 if there is none.
    static int readTriplet(const wxXmlNode* node)
    {
        const wxXmlNode* change = child(node, "time-modification");
        if (!change)
            return 0;
        // A sextuplet has six notes in the time of four, which is the same as two triplets.
        const int actual = toInt(childText(change, "actual-notes"), 0);
        const int normal = toInt(childText(change, "normal-notes"), 0);
        if (actual <= 0 || actual > 192 || 2 * actual != 3 * normal)
            return 0;
        wxString type = childText(change, "normal-type");
        if (type.empty())
            type = childText(node, "type");
        for (const auto& [denominator, name] : kTypes)
            if (type == name)
                return std::clamp(denominator, kLongestTriplet, kShortestTriplet);
        return 8; // the most usual one; findTriplet() tries others, too
    }

    /// @brief Reads the slurs that start or end at a note.
    /// @param notations The "notations" element.
    /// @param part      Index of the part.
    /// @param key       The voice of the note.
    /// @param item      Index of the note in Line::items.
    void readSlurs(const wxXmlNode* notations, int part, const LineKey& key, std::size_t item)
    {
        // One may end where the next one with the same number starts.
        for (const char* type : {"stop", "start"})
            for (const wxXmlNode* c = notations->GetChildren(); c; c = c->GetNext())
            {
                if (c->GetName() != "slur" || c->GetAttribute("type") != type)
                    continue;
                const std::pair<int, int> number{part, toInt(c->GetAttribute("number"), 1)};
                if (c->GetAttribute("type") == "start")
                {
                    if (!m_openSlurs.insert_or_assign(number, FoundSlur{key, item, item}).second)
                        warnMarkings(); // the previous one had no end
                    continue;
                }
                const auto open = m_openSlurs.find(number);
                if (open == m_openSlurs.end())
                    continue; // from a grace note
                open->second.last = item;
                if (open->second.line == key)
                    m_slurs.push_back(open->second);
                else
                    warnMarkings();
                m_openSlurs.erase(open);
            }
    }

    /// @brief Adds the slurs of a voice to its events. Of those that overlap, one stays.
    /// @param events The events.
    /// @param line   The voice.
    /// @param places First and last event for each note of the file.
    void attachSlurs(std::vector<Event>& events, const Line& line,
                     const std::vector<Place>& places)
    {
        std::vector<Slur> found;
        for (const FoundSlur& slur : m_slurs)
        {
            if (&m_lines.at(slur.line) != &line)
                continue;
            // Notes that were left out have no place.
            const Place& first = places[std::min(slur.first, slur.last)];
            const Place& last = places[std::max(slur.first, slur.last)];
            if (first.isUsed && last.isUsed && first.first < last.last)
                found.push_back({first.first, last.last});
        }
        // The longest one of those that start together
        std::sort(found.begin(), found.end(), [](const Slur& a, const Slur& b) {
            return std::pair(a.first, b.last) < std::pair(b.first, a.last);
        });
        found.erase(std::unique(found.begin(), found.end()), found.end());
        std::size_t end = 0;
        for (const Slur& slur : found)
        {
            if (slur.first < end)
            {
                warn("Slurs that overlap others were left out.");
                continue;
            }
            addSlur(events, slur);
            end = slur.last;
        }
    }

    /// @brief Adds a pitch to a note or chord.
    /// @param item The note or chord.
    /// @param node The "pitch" element.
    /// @param part Index of the part.
    /// @return The pitch as it was added.
    /// @throws std::runtime_error if the pitch is invalid.
    Pitch addPitch(Item& item, const wxXmlNode* node, int part)
    {
        const wxString letter = childText(node, "step");
        const std::string letters = kLetters;
        const std::size_t index =
            letter.length() == 1 ? letters.find(static_cast<char>(letter[0].GetValue()))
                                 : std::string::npos;
        const int octave = toInt(childText(node, "octave"), -1);
        if (index == std::string::npos || octave < 0 || octave > 9)
            throw std::runtime_error("The file contains an invalid pitch.");

        const double exactAlter = toDouble(childText(node, "alter"), 0);
        const int alter = static_cast<int>(std::lround(std::clamp(exactAlter, -3.0, 3.0)));
        if (std::abs(exactAlter - alter) > kEpsilon)
            warn("Quarter tones were rounded.");

        Pitch pitch{octave * 7 + static_cast<int>(index), alter};
        if (std::abs(alter) > 1)
        {
            warn("Double sharps and flats were written as simpler notes.");
            pitch = partKeyAt(part, item.measure).spell(pitch.midi(), alter < 0);
        }
        pitch = forInstrument(pitch, part, item.measure);
        if (std::find(item.pitches.begin(), item.pitches.end(), pitch) == item.pitches.end())
            item.pitches.push_back(pitch);
        std::sort(item.pitches.begin(), item.pitches.end(), [](const Pitch& a, const Pitch& b) {
            return std::pair(a.step, a.alter) < std::pair(b.step, b.alter);
        });
        return pitch;
    }

    /// @brief Finds out where each measure starts on the common time line.
    ///
    /// A first measure that is shorter than the others becomes the upbeat.
    void placeMeasures()
    {
        double start = 0;
        for (std::size_t m = 0; m < m_lengths.size(); ++m)
        {
            const double capacity = foundTime(m).ticks();
            if (m_lengths[m] < kEpsilon)
                m_lengths[m] = capacity;
            m_starts.push_back(start);
            start += m_lengths[m];
            // A single short measure usually is just not finished.
            if (m == 0 && (m_lengths.size() > 1 || m_startsImplicit)
                && m_lengths[0] < capacity - kEpsilon)
            {
                const int upbeat =
                    std::max(kTicksPerWhole / 32, quantize(m_lengths[0], m_lengths[0]));
                start = upbeat;
                if (upbeat < m_result.score.time.ticks())
                    m_result.score.upbeat = upbeat;
            }
        }
    }

    /// @brief Creates the voices of the score.
    /// @param parts Number of parts in the file.
    void buildVoices(int parts)
    {
        std::vector<Voice> voices;
        for (int part = 0; part < parts; ++part)
        {
            const std::size_t firstVoice = voices.size();
            const wxString& id = m_partIds[static_cast<std::size_t>(part)];
            const auto second = m_secondVoices.find(id);
            for (int staff = 1; staff <= std::max(1, m_staves[part]); ++staff)
            {
                std::vector<const Line*> lines;
                for (const auto& [key, line] : m_lines)
                    if (std::get<0>(key) == part && std::get<1>(key) == staff)
                        lines.push_back(&line);
                std::sort(lines.begin(), lines.end(),
                          [](const Line* a, const Line* b) { return a->order < b->order; });

                // Voices that only rest matter if the staff would be missing otherwise.
                std::vector<const Line*> kept;
                std::copy_if(lines.begin(), lines.end(), std::back_inserter(kept),
                             [](const Line* line) { return line->hasNotes(); });
                if (kept.empty() && !lines.empty())
                    kept.push_back(lines.front());
                if (second != m_secondVoices.end() && staff == 1)
                {
                    // Both are there, even without any notes.
                    kept.clear();
                    for (const char* number : {"1", "2"})
                    {
                        const auto line = m_lines.find({part, staff, number});
                        kept.push_back(line != m_lines.end() ? &line->second : nullptr);
                    }
                }

                Voice voice;
                if (const auto clefs = m_clefs.find({part, staff}); clefs != m_clefs.end())
                {
                    for (const FoundClef& found : clefs->second)
                    {
                        const int time = static_cast<int>(
                            std::lround(m_starts[found.measure] + found.position));
                        (time > 0 ? voice.clefChanges[time] : voice.clef) = found.clef;
                    }
                }
                if (kept.empty())
                    voices.push_back(voice);
                if (kept.size() > 2)
                    warn("More than two voices on a staff were put on several staves.");
                for (std::size_t i = 0; i < kept.size(); ++i)
                {
                    voice.events = kept[i] ? buildEvents(*kept[i]) : std::vector<Event>();
                    voice.entry.sharesStaff = i % 2 == 1;
                    voices.push_back(voice);
                }
            }
            // The other staves of a part, as of a piano, need no name.
            voices[firstVoice].entry.name = m_names[id];
            const InstrumentKind instrument = chooseInstrument(part).kind;
            const auto volume = m_volumes.find(id);
            for (std::size_t v = firstVoice; v < voices.size(); ++v)
            {
                voices[v].entry.isShown = m_hiddenParts.count(part) == 0;
                voices[v].entry.instrument = instrument;
                if (volume != m_volumes.end())
                    voices[v].entry.volume = volume->second;
            }
            if (second != m_secondVoices.end())
            {
                voices[firstVoice + 1].entry = second->second;
                voices[firstVoice + 1].entry.instrument = instrument;
                voices[firstVoice + 1].entry.showsFingerings = m_withFingerings.count(id + " 2") > 0;
            }
            voices[firstVoice].entry.showsFingerings = m_withFingerings.count(id + " 1") > 0;
        }

        if (voices.size() > kMaxVoices)
        {
            warn("The file has more than 64 voices; only the first 64 were loaded.");
            voices.resize(kMaxVoices);
        }
        m_result.score.voices = std::move(voices);
    }

    /// @brief Moves a time that we cannot write, e.g. within quintuplets, to the nearest one we
    ///        can. Triplets are not for this function.
    ///
    /// Longer notes use sixteenths, so that the results are regular note values.
    /// @param ticks    The exact time in ticks.
    /// @param duration Length of the note in ticks.
    /// @return The time in whole ticks.
    int quantize(double ticks, double duration)
    {
        constexpr int kGrid = 3; // a 64th, for the dots of 32nds
        const int nearest = static_cast<int>(std::lround(ticks / kGrid)) * kGrid;
        if (std::abs(ticks - nearest) <= kEpsilon)
            return nearest;
        warn("Rhythms that are not supported, such as quintuplets, were rounded.");
        const int grid = kTicksPerWhole / (duration > kTicksPerWhole / 13.0 ? 16 : 32);
        return static_cast<int>(std::lround(ticks / grid)) * grid;
    }

    /// @brief Appends a time span as one or more values, divided at barlines.
    /// @param events  Receives the notes or rests.
    /// @param pitches Pitches of the notes; none for rests.
    /// @param start   In ticks from the start of the score.
    /// @param end     In ticks from the start of the score.
    /// @param triplet The triplet they belong to, as in NoteValue::triplet.
    void appendSpan(std::vector<Event>& events, const std::vector<Pitch>& pitches, int start,
                    int end, int triplet = 0)
    {
        const Score& score = m_result.score;
        while (start < end)
        {
            const int barEnd = score.measureStart(score.measureAt(start) + 1);
            const NoteValue value = largestValueWithin(std::min(end, barEnd) - start, triplet);
            events.push_back({pitches, value});
            start += value.ticks();
        }
    }

    /// @brief A note on the common time line, in ticks from the start of the score.
    struct Span
    {
        const Item* item = nullptr; ///< The note.
        double exactStart = 0;      ///< Start as in the file.
        double exactEnd = 0;        ///< End as in the file.
        int start = 0;              ///< Start as we can write it.
        int end = 0;                ///< End as we can write it.
        int triplet = 0;            ///< Its triplet as in NoteValue, once that was found.
        std::size_t group = 0;      ///< Index of the first note of the triplet.
    };

    /// @brief Finds a complete triplet, and sets the times of its notes.
    /// @param spans The notes of a voice, by their start.
    /// @param first Index of its first note.
    /// @return Index behind its last note, or that of the first note if there is no triplet.
    static std::size_t findTriplet(std::vector<Span>& spans, std::size_t first)
    {
        constexpr double kTolerance = 0.3; // some programs write rounded durations
        constexpr int kGrid = 3;           // a 64th
        const double exactStart = spans[first].exactStart;
        const int start = static_cast<int>(std::lround(exactStart / kGrid)) * kGrid;
        const bool overlaps = first > 0 && spans[first - 1].exactEnd > exactStart + kTolerance;
        if (spans[first].item->triplet == 0 || std::abs(exactStart - start) > kTolerance
            || overlaps)
            return first;

        // The file may not tell the right unit, so try the others as well.
        std::vector<int> units{spans[first].item->triplet};
        for (int unit = kShortestTriplet; unit >= kLongestTriplet; unit /= 2)
            units.push_back(unit);
        for (const int unit : units)
        {
            const double length = tripletTicks(unit);
            const auto isRegular = [&](double time) {
                const double offset = time - exactStart;
                return offset < length + kTolerance
                       && std::abs(offset - std::round(offset)) <= kTolerance;
            };
            std::size_t end = first;
            double time = exactStart;
            while (end < spans.size() && spans[end].item->triplet != 0
                   && std::abs(spans[end].exactStart - time) <= kEpsilon
                   && isRegular(spans[end].exactEnd) && time < exactStart + length - kTolerance)
                time = spans[end++].exactEnd;
            const bool isFree =
                end == spans.size() || spans[end].exactStart > time - kTolerance;
            if (end < first + 2 || std::abs(time - exactStart - length) > kTolerance || !isFree)
                continue;
            for (std::size_t i = first; i < end; ++i)
            {
                Span& span = spans[i];
                span.start = start + static_cast<int>(std::lround(span.exactStart - exactStart));
                span.end = start + static_cast<int>(std::lround(span.exactEnd - exactStart));
                span.triplet = unit;
                span.group = first;
            }
            return end;
        }
        return first;
    }

    /// @brief Turns a voice of the file into events that follow each other without gaps.
    /// @param line The voice.
    /// @return The events.
    std::vector<Event> buildEvents(const Line& line)
    {
        std::vector<Span> spans;
        for (const Item& item : line.items)
        {
            const double offset = m_starts[item.measure];
            spans.push_back({&item, offset + item.start, offset + item.end});
        }
        std::stable_sort(spans.begin(), spans.end(), [](const Span& a, const Span& b) {
            return a.exactStart < b.exactStart;
        });
        for (std::size_t i = 0; i < spans.size();)
            i = std::max(i + 1, findTriplet(spans, i));
        for (std::size_t i = spans.size(); i-- > 0;)
        {
            Span& span = spans[i];
            if (span.triplet != 0)
                continue;
            const double duration = span.exactEnd - span.exactStart;
            span.start = quantize(span.exactStart, duration);
            // Adjacent notes stay adjacent.
            const bool adjacent = i + 1 < spans.size()
                                  && std::abs(spans[i + 1].exactStart - span.exactEnd) < kEpsilon;
            span.end = adjacent ? spans[i + 1].start : quantize(span.exactEnd, duration);
            if (i + 1 < spans.size() && spans[i + 1].triplet != 0)
                span.end = std::min(span.end, spans[i + 1].start); // which has to stay complete
        }

        std::vector<Event> events;
        std::vector<Place> places(line.items.size());
        std::map<std::size_t, std::set<int>> held; // syllables with a line, by event
        int cursor = 0;
        for (std::size_t i = 0; i < spans.size(); ++i)
        {
            const Span& first = spans[i];
            const int start = std::max(first.start, cursor);
            if (first.end <= start)
            {
                warn("Very short or overlapping notes were left out.");
                continue;
            }
            const std::size_t firstRest = events.size();
            appendSpan(events, {}, cursor, start); // gap
            if (firstRest > 0 && events[firstRest - 1].hairpin == first.item->hairpin)
                for (std::size_t e = firstRest; e < events.size(); ++e)
                    events[e].hairpin = first.item->hairpin;

            const std::vector<Pitch>& pitches = first.item->pitches;
            if (firstRest == events.size() && !events.empty())
            {
                // A tie needs both ends.
                std::vector<Pitch>& ties = events.back().ties;
                ties.erase(std::remove_if(ties.begin(), ties.end(),
                                          [&](const Pitch& p) {
                                              return !contains(first.item->tieStops, p);
                                          }),
                           ties.end());
            }

            // Join tied notes that a single one, crossing a barline, would look like.
            const auto continues = [&](const Span& a, const Span& b) {
                return a.end == b.start && b.end > b.start && b.item->pitches == pitches
                       && a.triplet == b.triplet && a.group == b.group
                       && std::all_of(pitches.begin(), pitches.end(),
                                      [&](const Pitch& p) {
                                          return contains(a.item->tieStarts, p)
                                                 && contains(b.item->tieStops, p);
                                      })
                       && b.item->dynamic == Dynamic::None && b.item->text.empty()
                       && b.item->articulations.empty() && b.item->lyrics.empty()
                       && !a.item->hasFermata
                       && b.item->hairpin == first.item->hairpin;
            };
            std::size_t last = i;
            std::vector<int> lengths{first.end - start};
            for (std::size_t s = i + 1; !pitches.empty() && s < spans.size()
                                        && continues(spans[s - 1], spans[s]); ++s)
            {
                lengths.push_back(spans[s].end - spans[s].start);
                const int total = spans[s].end - start;
                const NoteValue joined = largestValueWithin(total, first.triplet);
                if (joined.ticks() < total)
                    continue; // may fit with the next one
                const std::vector<NoteValue> written =
                    writtenValues(m_result.score, start, joined);
                if (std::equal(written.begin(), written.end(), lengths.begin(), lengths.end(),
                               [](const NoteValue& v, int ticks) { return v.ticks() == ticks; }))
                    last = s;
            }

            const int total = spans[last].end - start;
            const NoteValue value = largestValueWithin(total, first.triplet);
            const std::size_t firstEvent = events.size();
            if (value.ticks() == total)
            {
                events.push_back({pitches, value});
            }
            else
            {
                if (!pitches.empty())
                    warn("Some notes of unusual length were split into several notes.");
                appendSpan(events, pitches, start, first.end, first.triplet);
            }
            events[firstEvent].dynamic = first.item->dynamic;
            events[firstEvent].text = first.item->text;
            events[firstEvent].articulations = first.item->articulations;
            events[firstEvent].lyrics = first.item->lyrics;
            held[firstEvent] = first.item->heldVerses;
            events.back().hasFermata = spans[last].item->hasFermata;
            for (std::size_t e = firstEvent; e < events.size(); ++e)
            {
                events[e].hairpin = first.item->hairpin;
                events[e].ties = e + 1 < events.size() ? pitches : spans[last].item->tieStarts;
            }
            for (std::size_t s = i; s <= last; ++s)
                places[static_cast<std::size_t>(spans[s].item - line.items.data())] = {
                    true, firstEvent, events.size() - 1};
            cursor = spans[last].end;
            i = last;
        }
        attachSlurs(events, line, places);
        tidyJoins(events);
        holdSyllables(events, held);
        return events;
    }

    ImportResult& m_result;                      ///< Receives the score and the warnings.
    std::map<std::size_t, TimeSignature> m_times; ///< Time signatures, by measure of the file.
    std::map<std::size_t, KeySignature> m_keys;  ///< Sounding key signatures, by measure of the file.
    std::map<int, std::map<std::size_t, PartKey>> m_partKeys; ///< As written, by part and measure.
    std::map<int, Transposition> m_transpositions; ///< How the parts sound.
    std::map<wxString, std::string> m_sounds;    ///< Standard sounds of the parts, by id.
    bool m_isConcertPitch = false; ///< Whether to show the score in concert pitch.
    std::optional<int> m_timePart;               ///< The part that they are from.
    std::vector<FoundTempo> m_tempos;            ///< All tempos in the file.
    std::map<wxString, std::string> m_names;     ///< Names of the parts, by id.
    std::map<wxString, int> m_volumes;           ///< Volumes of the parts in percent, by id.
    std::map<int, std::map<wxString, int>> m_verses; ///< By part, and by number in the file.
    std::set<wxString> m_withFingerings; ///< Voices that show them, as in #kFingeringsField.
    std::map<wxString, VoiceEntry> m_secondVoices; ///< Of voices on a shared staff, by part id.
    std::vector<wxString> m_partIds;             ///< Ids of the parts, in their order.
    std::set<int> m_hiddenParts;                 ///< Parts that are not on the sheet.
    std::map<int, int> m_staves;                 ///< Number of staves, by part.
    std::map<std::pair<int, int>, std::vector<FoundClef>> m_clefs; ///< By part and staff.
    std::map<LineKey, Line> m_lines;             ///< All voices in the file.
    std::vector<FoundDynamic> m_dynamics;        ///< All loudness markings in the file.
    std::vector<FoundHairpin> m_hairpins;        ///< All hairpins in the file.
    std::vector<FoundSlur> m_slurs;              ///< All slurs in the file.
    std::map<std::pair<int, int>, FoundSlur> m_openSlurs; ///< Those without an end yet.
    /// @brief Index into #m_hairpins of those not closed yet, by part and number.
    std::map<std::pair<int, int>, std::size_t> m_openHairpins;
    std::optional<FoundMark> m_openEnding; ///< The ending without an end yet, at its first bar.
    std::vector<FoundMark> m_marks; ///< All signs for jumps in the file.
    std::vector<FoundText> m_texts; ///< All texts that belong to notes or rests.
    bool m_startsImplicit = false; ///< Whether the first measure is marked as incomplete.
    std::vector<double> m_lengths; ///< Ticks by measure of the file, the longest of all parts.
    std::vector<double> m_starts;  ///< Start in ticks on the common time line, by measure.
};

/// @brief Finds the score inside a compressed file and unpacks it.
/// @param file The compressed file.
/// @return The MusicXML document.
/// @throws std::runtime_error with a message for the user if there is none.
std::string unpack(wxInputStream& file)
{
    constexpr std::size_t kMaxSize = 256u << 20;
    std::map<wxString, std::string> documents;
    wxZipInputStream zip(file);
    while (std::unique_ptr<wxZipEntry> entry{zip.GetNextEntry()})
    {
        const wxString name = entry->GetName(wxPATH_UNIX);
        if (entry->IsDir() || !(name.EndsWith(".xml") || name.EndsWith(".musicxml")))
            continue;
        std::string& data = documents[name];
        char buffer[65536];
        while (zip.Read(buffer, sizeof buffer).LastRead() > 0)
        {
            data.append(buffer, zip.LastRead());
            if (data.size() > kMaxSize)
                throw std::runtime_error("The file is too large.");
        }
    }

    const auto container = documents.find("META-INF/container.xml");
    if (container != documents.end())
    {
        wxMemoryInputStream stream(container->second.data(), container->second.size());
        wxXmlDocument document;
        if (document.Load(stream) && document.GetRoot())
            if (const wxXmlNode* files = child(document.GetRoot(), "rootfiles"))
                if (const wxXmlNode* rootFile = child(files, "rootfile"))
                {
                    const auto found = documents.find(rootFile->GetAttribute("full-path"));
                    if (found != documents.end())
                        return found->second;
                }
    }
    for (const auto& [name, data] : documents)
        if (!name.StartsWith("META-INF/"))
            return data;
    throw std::runtime_error("The compressed file does not contain a score.");
}

/// @brief Tells whether this program wrote a file.
/// @param root The root element.
/// @return True if the file says so.
bool isWrittenByRastralo(const wxXmlNode* root)
{
    const wxXmlNode* identification = child(root, "identification");
    const wxXmlNode* encoding = identification ? child(identification, "encoding") : nullptr;
    const wxString software = encoding ? childText(encoding, "software") : wxString();
    return software == kSoftware || software == kOldSoftware;
}

/// @brief Writes a score as a document.
/// @param score                 The score, which is not in concert pitch.
/// @param isShownInConcertPitch Whether to show it in concert pitch when it is opened.
/// @param original              See toXml().
/// @return The document.
std::string writtenXml(const Score& score, bool isShownInConcertPitch, const wxString& original)
{
    std::vector<Measure> measures = buildMeasures(score);
    // The free space at the end is only there for editing.
    const int last = static_cast<int>(measures.size()) - 1;
    if (measures.size() > 1 && measures.back().parts.empty()
        && score.marks.count(static_cast<int>(measures.size()) - 1) == 0
        && !score.hasTempoMark(measures.size() - 1, measures.size())
        && !score.hasSignatureChange(last)
        && !score.hasClefChange(score.measureStart(last), score.measureStart(last + 1)))
        measures.pop_back();

    std::ostringstream out;
    out.imbue(std::locale::classic());
    out << "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
           "<!DOCTYPE score-partwise PUBLIC \"-//Recordare//DTD MusicXML 4.0 Partwise//EN\" "
           "\"http://www.musicxml.org/dtds/partwise.dtd\">\n"
           "<score-partwise version=\"4.0\">\n";
    if (!score.heading.title.empty())
        out << "  <work><work-title>" << escaped(score.heading.title) << "</work-title></work>\n";
    out << "  <identification>";
    if (!score.heading.composer.empty())
        out << "<creator type=\"composer\">" << escaped(score.heading.composer) << "</creator>";
    out << "<encoding><software>"
        << kSoftware
        << "</software></encoding>";
    std::string fields;
    const auto addField = [&](const char* name, const std::string& value) {
        fields += std::string("<miscellaneous-field name=\"") + name + "\">" + escaped(value)
                  + "</miscellaneous-field>";
    };
    if (isShownInConcertPitch)
        addField(kConcertPitchField, "yes");
    if (!score.joinsRests)
        addField(kJoinsRestsField, "no");
    for (std::size_t v = 0; v < score.voices.size(); ++v)
        if (const VoiceEntry& entry = score.voices[v].entry; entry.showsFingerings)
            addField(kFingeringsField, "P" + std::to_string(entry.sharesStaff ? v : v + 1)
                                           + (entry.sharesStaff ? " 2" : " 1"));
    for (std::size_t v = 1; v < score.voices.size(); ++v)
        if (const VoiceEntry& entry = score.voices[v].entry; entry.sharesStaff)
            addField(kSecondVoiceField, "P" + std::to_string(v) + (entry.isShown ? " yes " : " no ")
                                            + std::to_string(entry.volume) + " " + entry.name);
    if (!original.empty())
        addField(kOriginalField, original.utf8_string());
    if (!fields.empty())
        out << "<miscellaneous>" << fields << "</miscellaneous>";
    out << "</identification>\n";
    writeDefaults(out, score.paper);
    writeCredits(out, score);
    writePartList(out, score);
    for (std::size_t v = 0; v < score.voices.size(); ++v)
        if (!score.voices[v].entry.sharesStaff)
            writeStaff(out, score, measures, static_cast<int>(v));
    out << "</score-partwise>\n";
    return out.str();
}
} // namespace

std::string toXml(const Score& score, const wxString& original)
{
    if (score.isConcertPitch)
    {
        Score written = score;
        setConcertPitch(written, false);
        return writtenXml(written, true, original);
    }
    return writtenXml(score, false, original);
}

bool save(const Score& score, const wxString& path, const wxString& original)
{
    const std::string xml = toXml(score, original);
    wxTempFile file;
    return file.Open(path) && file.Write(xml.data(), xml.size()) && file.Commit();
}

ImportResult load(const wxString& path)
{
    const wxLogNull quiet; // errors are reported through the exception
    wxFileInputStream file(path);
    if (!file.IsOk())
        throw std::runtime_error("The file could not be opened.");

    char magic[2] = {};
    file.Read(magic, sizeof magic);
    file.SeekI(0);

    wxXmlDocument document;
    bool parsed = false;
    if (magic[0] == 'P' && magic[1] == 'K')
    {
        const std::string xml = unpack(file);
        wxMemoryInputStream stream(xml.data(), xml.size());
        parsed = document.Load(stream);
    }
    else
    {
        parsed = document.Load(file);
    }
    const wxXmlNode* root = parsed ? document.GetRoot() : nullptr;
    if (!root)
        throw std::runtime_error("The file is damaged or not a MusicXML file.");
    if (root->GetName() == "score-timewise")
        throw std::runtime_error("Time-wise MusicXML files are not supported.");
    if (root->GetName() != "score-partwise")
        throw std::runtime_error("This is not a MusicXML score.");

    ImportResult result;
    result.writtenByRastralo = isWrittenByRastralo(root);
    Importer(result).run(root);
    return result;
}
} // namespace musicxml
