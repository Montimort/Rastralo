/// @file
/// @brief Tests for reading and writing MusicXML.

#include "core/Lyrics.h"
#include "core/Editor.h"
#include "musicxml/MusicXml.h"

#include <gtest/gtest.h>

#include <wx/dir.h>
#include <wx/filename.h>
#include <wx/init.h>
#include <wx/stdpaths.h>
#include <wx/wfstream.h>
#include <wx/zipstrm.h>

#include <algorithm>
#include <iterator>
#include <optional>
#include <stdexcept>

/// @brief Initializes wxWidgets, which is needed to read and write files.
class WxEnvironment : public testing::Environment
{
public:
    /// @brief Starts wxWidgets before the first test.
    void SetUp() override { ASSERT_TRUE(m_initializer.emplace().IsOk()); }
    /// @brief Ends wxWidgets after the last test.
    void TearDown() override { m_initializer.reset(); }

private:
    std::optional<wxInitializer> m_initializer; ///< Keeps wxWidgets running.
};
/// @brief Registers the environment. GoogleTest owns it.
static testing::Environment* const wxEnvironment =
    testing::AddGlobalTestEnvironment(new WxEnvironment);

/// @brief A file name that is free to use and removed afterwards.
struct TempFile
{
    /// @brief Path of the file. Without a name of its own, it exists but is empty at first.
    wxString path = wxFileName::CreateTempFileName("rastralo-test");

    /// @brief Creates the file.
    TempFile() = default;

    /// @brief Uses a name of its own, in the folder for temporary files.
    /// @param name Name of the file, which does not exist yet.
    explicit TempFile(const wxString& name)
        : path(wxFileName(wxStandardPaths::Get().GetTempDir(), name).GetFullPath())
    {
    }

    TempFile(const TempFile&) = delete;            ///< Not copyable, as the file is removed once.
    TempFile(TempFile&&) = delete;                 ///< Not movable.
    TempFile& operator=(const TempFile&) = delete; ///< Not copyable.
    TempFile& operator=(TempFile&&) = delete;      ///< Not movable.

    /// @brief Removes the file.
    ~TempFile() { wxRemoveFile(path); }

    /// @brief Writes the file.
    /// @param text The content.
    void write(const std::string& text) const
    {
        wxFFileOutputStream(path).Write(text.data(), text.size());
    }
};

/// @brief Compares the music of two scores.
/// @param a The first score.
/// @param b The second score.
/// @return True if all voices are equal.
static bool sameVoices(const Score& a, const Score& b)
{
    if (!(a.time == b.time) || a.upbeat != b.upbeat || !(a.key == b.key)
        || a.timeChanges != b.timeChanges || a.keyChanges != b.keyChanges
        || !(a.paper == b.paper) || !(a.heading == b.heading)
        || a.isConcertPitch != b.isConcertPitch
        || a.marks != b.marks || a.markTexts != b.markTexts || a.tempos != b.tempos
               || a.voices.size() != b.voices.size())
        return false;
    for (std::size_t v = 0; v < a.voices.size(); ++v)
    {
        const auto& x = a.voices[v];
        const auto& y = b.voices[v];
        if (x.clef != y.clef || x.clefChanges != y.clefChanges
            || !(x.entry == y.entry) || x.events.size() != y.events.size())
            return false;
        for (std::size_t i = 0; i < x.events.size(); ++i)
            if (!(x.events[i].value == y.events[i].value)
                || x.events[i].dynamic != y.events[i].dynamic
                || x.events[i].hairpin != y.events[i].hairpin
                || !(x.events[i].pitches == y.events[i].pitches)
                || !(x.events[i].ties == y.events[i].ties)
                || x.events[i].hasFermata != y.events[i].hasFermata
                || x.events[i].text != y.events[i].text
                || x.events[i].articulations != y.events[i].articulations)
                return false;
        if (!(slursOf(x.events) == slursOf(y.events)))
            return false;
    }
    return true;
}

/// @brief Reads a document through a temporary file.
/// @param text The document.
/// @return The result of musicxml::load().
static musicxml::ImportResult loadText(const std::string& text)
{
    TempFile file;
    file.write(text);
    return musicxml::load(file.path);
}

/// @brief Completes a MusicXML document.
/// @param parts The "part" elements.
/// @return The document.
static std::string document(const std::string& parts)
{
    return "<?xml version=\"1.0\"?><score-partwise version=\"3.1\"><part-list/>" + parts
           + "</score-partwise>";
}

/// @brief Creates a "note" element.
/// @param pitch    Letter and octave such as "C4"; empty for a rest.
/// @param duration Length in the units of the document.
/// @param more     Further content as XML.
/// @return The element.
static std::string note(const std::string& pitch, int duration, const std::string& more = "")
{
    const std::string content =
        pitch.empty() ? "<rest/>"
                      : "<pitch><step>" + pitch.substr(0, 1) + "</step><octave>"
                            + pitch.substr(1) + "</octave></pitch>";
    return "<note>" + content + "<duration>" + std::to_string(duration) + "</duration>" + more
           + "</note>";
}

/// @brief Counts how often a text occurs.
/// @param text The text to search.
/// @param part What to look for.
/// @return Number of places.
static int count(const std::string& text, const std::string& part)
{
    int result = 0;
    for (std::size_t at = text.find(part); at != std::string::npos; at = text.find(part, at + 1))
        ++result;
    return result;
}

TEST(MusicXmlTest, RoundTrip)
{
    for (TimeSignature time : {TimeSignature{4, 4}, {3, 4}, {2, 4}, {6, 8}})
    {
        Editor editor;
        editor.setTimeSignature(time);
        int key = 40;
        for (int denominator : {1, 16, 2, 8, 4, 1, 16})
            for (bool dotted : {true, false})
            {
                editor.setInput({{denominator, dotted}, false, key % 2 == 0});
                editor.pressKey(key++);
            }
        editor.setInput({{2, true}, true, true});
        editor.pressKey(70);
        editor.pressKey(73);
        editor.addVoice();
        editor.addVoice(); // the second one stays empty
        editor.setInput({{4, false}, false, false});
        editor.insertRest();
        editor.pressKey(61);
        editor.insertRest();
        editor.setClef(Clef::Treble);

        TempFile file;
        EXPECT_TRUE(musicxml::save(editor.score(), file.path));
        const auto result = musicxml::load(file.path);
        EXPECT_TRUE(result.writtenByRastralo);
        EXPECT_TRUE(result.warnings.empty());
        EXPECT_TRUE(sameVoices(editor.score(), result.score));
        EXPECT_EQ(musicxml::toXml(result.score), musicxml::toXml(editor.score()));
    }

    // Paper sizes survive to a tenth of a millimetre.
    for (PaperSize paper : {PaperSize{2159, 2794}, {4200, 2970}, {1000, 20000}, {1234, 5678}})
    {
        Score score;
        score.paper = paper;
        EXPECT_EQ(loadText(musicxml::toXml(score)).score.paper, paper);
    }
    EXPECT_EQ(loadText("<score-partwise><defaults><scaling><millimeters>7</millimeters><tenths>0"
                   "</tenths></scaling><page-layout><page-height>9</page-height><page-width>9"
                   "</page-width></page-layout></defaults><part><measure/></part>"
                   "</score-partwise>").score.paper, PaperSize{});

    const auto empty = loadText(musicxml::toXml(Score{}));
    EXPECT_TRUE(sameVoices(empty.score, Score{}));
}

TEST(MusicXmlTest, Markings)
{
    Editor editor;
    for (const Dynamic dynamic : kDynamics)
    {
        editor.pressKey(60);
        editor.toggleDynamic(dynamic);
    }
    editor.addVoice();
    for (const Mark mark : kMarks)
        editor.toggleMark(mark);
    editor.insertRest({1, false});
    editor.setInput({{1, true}, false, false}); // the note crosses a barline
    editor.pressKey(48);
    editor.toggleDynamic(Dynamic::FF);
    editor.toggleMark(Mark::DalSegnoAlCoda);
    editor.insertRest({2, false}); // completes the third bar
    editor.startAtMeasure(1, 3); // the free bar at the end
    editor.toggleMark(Mark::Coda);
    EXPECT_EQ(editor.score().marks.size(), 3u);

    const auto result = loadText(musicxml::toXml(editor.score()));
    EXPECT_TRUE(result.warnings.empty());
    EXPECT_TRUE(sameVoices(result.score, editor.score()));

    // A pickup bar, no voice given, a marking between notes, other spellings.
    const auto foreign = loadText(document(
        "<part id='P1'><measure number='0'>" + note("C4", 1) + "</measure><measure number='1'>"
        "<direction><direction-type><dynamics><ffff/></dynamics></direction-type></direction>"
        "<direction><direction-type><coda/></direction-type></direction>" + note("D4", 4)
        + "<direction><direction-type><words>D. S. al Coda</words></direction-type></direction>"
          "</measure></part>"));
    EXPECT_EQ(foreign.score.voices[0].events.back().dynamic, Dynamic::FFF);
    EXPECT_EQ(foreign.score.marks,
              (std::map<int, std::set<Mark>>{{1, {Mark::Coda, Mark::DalSegnoAlCoda}}}));
    EXPECT_EQ(foreign.warnings.size(), 1u);
}

TEST(MusicXmlTest, Repeats)
{
    Editor editor;
    editor.setUpbeat(48);
    editor.setInput({{4, false}, false, false});
    editor.pressKey(60);
    editor.setInput({{1, false}, false, false});
    for (int i = 0; i < 3; ++i)
        editor.pressKey(60 + i);
    editor.addVoice();
    editor.startAtMeasure(0, 1);
    editor.toggleMark(Mark::RepeatStart);
    editor.toggleMark(Mark::Segno);
    editor.toggleMark(Mark::RepeatEnd);
    editor.startAtMeasure(0, 4); // the free bar at the end
    editor.toggleMark(Mark::RepeatStart);
    editor.toggleMark(Mark::RepeatEnd);
    ASSERT_EQ(editor.score().marks.size(), 2u);
    const std::string xml = musicxml::toXml(editor.score());
    EXPECT_EQ(count(xml, "<repeat direction=\"forward\"/>"), 4); // in each part
    EXPECT_EQ(count(xml, "<repeat direction=\"backward\"/>"), 4);
    const auto result = loadText(xml);
    EXPECT_TRUE(result.warnings.empty());
    EXPECT_TRUE(sameVoices(result.score, editor.score()));
    EXPECT_EQ(musicxml::toXml(result.score), xml);

    // From another program
    const auto load = [](const std::string& end) {
        return loadText(document("<part id='P1'><measure>" + note("C4", 4)
                                 + "</measure><measure><barline location='left'>"
                                   "<repeat direction='forward'/></barline>"
                                 + note("D4", 4) + "</measure><measure>" + note("E4", 4)
                                 + "<barline location='right'>" + end
                                 + "</barline></measure></part>"));
    };
    const std::map<int, std::set<Mark>> expected{{1, {Mark::RepeatStart}}, {2, {Mark::RepeatEnd}}};
    const auto plain = load("<repeat direction='backward'/>");
    EXPECT_EQ(plain.score.marks, expected);
    EXPECT_TRUE(plain.warnings.empty());
    for (const char* unsupported : {"<repeat direction='backward' times='3'/>",
                                    "<ending number='1' type='stop'/>"
                                    "<repeat direction='backward'/>"})
    {
        const auto simplified = load(unsupported);
        EXPECT_EQ(simplified.score.marks, expected);
        EXPECT_EQ(simplified.warnings.size(), 1u);
    }
    EXPECT_TRUE(load("<bar-style>light-heavy</bar-style>").warnings.empty());
}

TEST(MusicXmlTest, Endings)
{
    Editor editor;
    editor.setInput({{1, false}, false, false});
    for (int i = 0; i < 6; ++i)
        editor.pressKey(60 + i);
    editor.addVoice();
    Score score = editor.score();
    score.marks = {{0, {Mark::RepeatStart}},
                   {1, {Mark::FirstEnding}},
                   {2, {Mark::FirstEnding, Mark::RepeatEnd}},
                   {3, {Mark::SecondEnding}},
                   {5, {Mark::RepeatStart, Mark::FirstEnding, Mark::RepeatEnd}}};
    const std::string xml = musicxml::toXml(score);
    EXPECT_EQ(count(xml, "<ending number=\"1\" type=\"start\"/>"), 4); // in each part
    EXPECT_EQ(count(xml, "<ending number=\"2\" type=\"discontinue\"/>"), 2);
    const auto result = loadText(xml);
    EXPECT_TRUE(result.warnings.empty());
    EXPECT_TRUE(sameVoices(result.score, score));
    EXPECT_EQ(musicxml::toXml(result.score), xml);

    // Others are left out, and so are those without an end.
    for (const char* number : {"3", "1, 2"})
    {
        std::string part = "<part id='P1'><measure><barline location='left'><ending number='";
        part += number;
        part += "' type='start'/></barline>";
        part += note("C4", 4);
        part += "<barline location='right'><ending number='";
        part += number;
        part += "' type='stop'/></barline></measure></part>";
        const auto other = loadText(document(part));
        EXPECT_TRUE(other.score.marks.empty());
        EXPECT_EQ(other.warnings.size(), 1u);
    }
    const auto open = loadText(document(
        "<part id='P1'><measure><barline location='left'><ending number='1' type='start'/>"
        "</barline>" + note("C4", 4) + "</measure></part>"));
    EXPECT_TRUE(open.score.marks.empty());
    EXPECT_EQ(open.warnings.size(), 1u);
}

TEST(MusicXmlTest, Hairpins)
{
    Editor editor;
    editor.addVoice();
    for (int voice : {0, 1})
    {
        editor.setVoice(voice);
        editor.setInput({{4, true}, false, false}); // several cross barlines
        for (int i = 0; i < 9; ++i)
            editor.pressKey(50 + i);
        editor.selectEvent(voice, 1);
        editor.extendSelection(voice, 4);
        editor.toggleHairpin(Hairpin::Crescendo);
        editor.selectEvent(voice, 5); // directly after the other one
        editor.extendSelection(voice, 8);    // up to the end
        editor.toggleHairpin(Hairpin::Diminuendo);
        editor.toggleDynamic(Dynamic::FF);
    }
    const auto result = loadText(musicxml::toXml(editor.score()));
    EXPECT_TRUE(result.warnings.empty());
    EXPECT_TRUE(sameVoices(result.score, editor.score()));

    // Ends at the start of the last note, over a barline, without a voice.
    const auto foreign = loadText(document(
        "<part id='P1'><measure number='1'>" + note("C4", 2)
        + "<direction><direction-type><wedge type='crescendo'/></direction-type></direction>"
        + note("C4", 2) + "</measure><measure number='2'>" + note("C4", 2)
        + "<direction><direction-type><wedge type='stop'/></direction-type></direction>"
        + note("C4", 2) + "</measure></part>"));
    EXPECT_TRUE(foreign.warnings.empty());
    const auto& events = foreign.score.voices[0].events;
    EXPECT_EQ(events.size(), 4u);
    EXPECT_EQ(events[0].hairpin, Hairpin::None);
    EXPECT_EQ(events[1].hairpin, Hairpin::Crescendo);
    EXPECT_EQ(events[2].hairpin, Hairpin::Crescendo);
    EXPECT_EQ(events[3].hairpin, Hairpin::None);
}

TEST(MusicXmlTest, Ties)
{
    // Events that cross barlines, next to ties set by the user
    Editor editor;
    editor.setInput({{4, true}, false, false});
    for (const int key : {60, 60, 61, 61, 60, 60, 62})
        editor.pressKey(key);
    editor.selectAll();
    editor.toggleTie();
    editor.selectEvent(0, 6);
    editor.setInput({{4, true}, true, false}); // a chord with one common note
    editor.pressKey(65);
    editor.setInput({{4, true}, false, false});
    editor.setCursor(7);
    editor.pressKey(65);
    editor.selectEvent(0, 6);
    editor.toggleTie();
    ASSERT_EQ(editor.events()[6].ties.size(), 1u);
    const std::string xml = musicxml::toXml(editor.score());
    const auto result = loadText(xml);
    EXPECT_TRUE(result.warnings.empty());
    EXPECT_TRUE(sameVoices(result.score, editor.score()));

    const std::string start = "<tie type='start'/>", stop = "<tie type='stop'/>";
    const auto load = [](const std::string& notes) {
        const auto file = loadText(document("<part id='P1'><measure>" + notes
                                            + "</measure></part>"));
        EXPECT_TRUE(file.warnings.empty());
        return file.score.voices[0].events;
    };
    // Within a bar, both notes stay.
    auto events = load(note("C4", 1, start) + note("C4", 1, stop) + note("C4", 2));
    ASSERT_EQ(events.size(), 3u);
    EXPECT_EQ(events[0].ties.size(), 1u);
    EXPECT_TRUE(events[1].ties.empty());
    // Over a barline, it is the same as a single half note.
    events = load(note("D4", 3) + note("C4", 1, start) + "</measure><measure>"
                  + note("C4", 1, stop) + note("D4", 3));
    ASSERT_EQ(events.size(), 3u);
    EXPECT_EQ(events[1].value, (NoteValue{2, false}));
    // A tie without its other end
    events = load(note("C4", 2, start) + note("C4", 2));
    EXPECT_TRUE(events[0].ties.empty());
    events = load(note("C4", 2, start) + note("D4", 2, stop));
    EXPECT_TRUE(events[0].ties.empty());
}

TEST(MusicXmlTest, Slurs)
{
    Editor editor;
    editor.addVoice();
    for (const int voice : {0, 1})
    {
        editor.setVoice(voice);
        editor.setInput({{4, true}, false, false}); // several cross barlines
        for (int i = 0; i < 9; ++i)
            editor.pressKey(50 + i);
        editor.selectEvent(voice, 1);
        editor.extendSelection(voice, 4);
        editor.toggleSlur();
        editor.selectEvent(voice, 4); // starts where the other one ends
        editor.extendSelection(voice, 8);
        editor.toggleSlur();
    }
    ASSERT_EQ(slursOf(editor.events()), (std::vector<Slur>{{1, 4}, {4, 8}}));
    const auto result = loadText(musicxml::toXml(editor.score()));
    EXPECT_TRUE(result.warnings.empty());
    EXPECT_TRUE(sameVoices(result.score, editor.score()));

    const auto slur = [](const std::string& type, int number) {
        return "<notations><slur type='" + type + "' number='" + std::to_string(number)
               + "'/></notations>";
    };
    const auto load = [](const std::string& notes) {
        return loadText(document("<part id='P1'><measure>" + notes + "</measure></part>"));
    };
    // Slurs within others are not supported; the outer one stays.
    const auto nested = load(note("C4", 1, slur("start", 1)) + note("D4", 1, slur("start", 2))
                             + note("E4", 1, slur("stop", 2)) + note("F4", 1, slur("stop", 1)));
    EXPECT_EQ(slursOf(nested.score.voices[0].events), (std::vector<Slur>{{0, 3}}));
    EXPECT_EQ(nested.warnings.size(), 1u);
    // Without an end, or without a start
    const auto open = load(note("C4", 1, slur("start", 1)) + note("D4", 3));
    EXPECT_TRUE(slursOf(open.score.voices[0].events).empty());
    EXPECT_EQ(open.warnings.size(), 1u);
    EXPECT_TRUE(slursOf(load(note("C4", 1) + note("D4", 3, slur("stop", 1)))
                            .score.voices[0].events).empty());
}

TEST(MusicXmlTest, FermatasAndTexts)
{
    Editor editor;
    editor.addVoice();
    for (const int voice : {0, 1})
    {
        editor.setVoice(voice);
        editor.setInput({{4, true}, false, false}); // several cross barlines
        for (int i = 0; i < 9; ++i)
            editor.pressKey(50 + i);
        // Special characters, and a text that sounds like a jump
        const char* texts[] = {"<dolce> & \"ruhig\"", "D.S. al Coda", "gr\u00fcn"};
        std::size_t event = voice == 0 ? 0 : 1;
        for (const char* text : texts)
        {
            editor.selectEvent(voice, event);
            editor.setText(text);
            editor.toggleFermata();
            event += 2;
        }
        editor.selectEvent(voice, 7);
        editor.deleteCurrent(); // on a rest
        editor.setText("tacet");
        editor.toggleFermata();
    }
    editor.selectEvent(0, 3);
    for (const Mark mark : kMarks)
    {
        editor.toggleMark(mark);
        editor.selectMark({editor.currentMeasure(), mark});
        editor.setText("text " + std::to_string(static_cast<int>(mark)));
    }
    ASSERT_EQ(editor.score().markTexts.size(), std::size(kMarks));
    const std::string xml = musicxml::toXml(editor.score());
    const auto result = loadText(xml);
    EXPECT_TRUE(result.warnings.empty());
    EXPECT_TRUE(sameVoices(result.score, editor.score()));
    EXPECT_EQ(musicxml::toXml(result.score), xml);

    // From another program
    const auto words = [](const std::string& text) {
        return "<direction><direction-type><words>" + text
               + "</words></direction-type></direction>";
    };
    const auto foreign = loadText(document(
        "<part id='P1'><measure>" + words("Allegro") + words("con brio") + note("C4", 2)
        + note("D4", 2, "<notations><fermata type='upright'/></notations>")
        + words("To Coda") + "</measure></part>"));
    EXPECT_TRUE(foreign.warnings.empty());
    const auto& events = foreign.score.voices[0].events;
    ASSERT_EQ(events.size(), 2u);
    EXPECT_EQ(events[0].text, "Allegro con brio");
    EXPECT_FALSE(events[0].hasFermata);
    EXPECT_TRUE(events[1].hasFermata);
    EXPECT_EQ(foreign.score.marks, (std::map<int, std::set<Mark>>{{0, {Mark::ToCoda}}}));
    // Behind the last note, there is nothing that it could belong to.
    const auto behind = loadText(document("<part id='P1'><measure>" + note("C4", 4)
                                          + words("Fine") + "</measure></part>"));
    EXPECT_EQ(behind.warnings.size(), 1u);
}

TEST(MusicXmlTest, ForeignFile)
{
    // Pickup quarter, two voices on a staff, a second part, divisions of 2.
    const std::string attributes =
        "<attributes><divisions>2</divisions><key><fifths>1</fifths></key><time><beats>4</beats>"
        "<beat-type>4</beat-type></time><clef><sign>G</sign><line>2</line></clef></attributes>";
    const auto result = loadText(document(
        "<part id='P1'><measure number='0'>" + attributes + note("G4", 2, "<voice>1</voice>")
        + "</measure><measure number='1'>" + note("C5", 8, "<voice>1</voice>")
        + "<backup><duration>4</duration></backup>" + note("E4", 4, "<voice>2</voice>")
        + "</measure></part><part id='P2'><measure number='0'>"
          "<attributes><divisions>1</divisions><clef><sign>F</sign><line>4</line></clef>"
          "</attributes>" + note("", 1) + "</measure><measure number='1'>" + note("C3", 4)
        + "</measure></part>"));

    EXPECT_FALSE(result.writtenByRastralo);
    const auto& voices = result.score.voices;
    ASSERT_EQ(voices.size(), 3u);
    EXPECT_EQ(result.score.upbeat, 48);
    // pickup, whole note
    ASSERT_EQ(voices[0].events.size(), 2u);
    EXPECT_EQ(voices[0].events[0].pitches[0].midi(), 67);
    EXPECT_EQ(voices[0].events[0].value, (NoteValue{4, false}));
    EXPECT_EQ(voices[0].events[1].value, (NoteValue{1, false}));
    // quarter rest, half rest, half note
    ASSERT_EQ(voices[1].events.size(), 3u);
    EXPECT_EQ(voices[1].events[0].value, (NoteValue{4, false}));
    EXPECT_EQ(voices[1].events[1].value, (NoteValue{2, false}));
    EXPECT_EQ(voices[1].events[2].value, (NoteValue{2, false}));
    EXPECT_EQ(voices[2].clef, Clef::Bass);
    EXPECT_EQ(buildMeasures(result.score).size(), 3u);
    EXPECT_EQ(result.score.key, KeySignature{1});
    EXPECT_TRUE(result.warnings.empty());
    EXPECT_TRUE(voices[1].entry.sharesStaff);
    EXPECT_FALSE(voices[2].entry.sharesStaff);
}

TEST(MusicXmlTest, KeySignature)
{
    Editor editor;
    for (const int fifths : {-7, -1, 3, 7})
    {
        editor.setKey({fifths});
        editor.pressKey(66);
        editor.pressKey(65);
        const auto result = loadText(musicxml::toXml(editor.score()));
        EXPECT_TRUE(result.warnings.empty());
        EXPECT_EQ(result.score.key, KeySignature{fifths});
        EXPECT_TRUE(sameVoices(result.score, editor.score()));
    }

    const auto load = [](const std::string& first, const std::string& second) {
        const auto bar = [](const std::string& key) {
            return "<measure><attributes><divisions>1</divisions><key>" + key
                   + "</key></attributes>" + note("F4", 4) + "</measure>";
        };
        return loadText(document("<part id='P1'>" + bar(first) + bar(second) + "</part>"));
    };
    const std::string d = "<fifths>2</fifths><mode>major</mode>";
    EXPECT_TRUE(load(d, d).warnings.empty());
    const auto changed = load(d, "<cancel>2</cancel><fifths>-1</fifths>");
    EXPECT_EQ(changed.score.key, KeySignature{2});
    EXPECT_EQ(changed.score.keyChanges, (std::map<int, KeySignature>{{1, {-1}}}));
    EXPECT_TRUE(changed.warnings.empty());
    EXPECT_EQ(changed.score.voices[0].events[1].pitches[0].midi(), 65); // still no F sharp
    const auto unusual = load("<fifths>9</fifths>", "<key-step>F</key-step>");
    EXPECT_EQ(unusual.score.key, KeySignature{});
    EXPECT_EQ(unusual.warnings.size(), 1u);
}

TEST(MusicXmlTest, Tempo)
{
    // At the start, where only one voice has a note, within a note, in an empty bar.
    Editor editor;
    for (int i = 0; i < 3; ++i)
        editor.pressKey(60 + i);
    editor.addVoice();
    editor.setInput({{1, false}, false, false});
    editor.pressKey(40);
    Score score = editor.score();
    score.tempos = {{0, 72}, {96, 72}, {120, 90}, {192, 60}};
    const auto result = loadText(musicxml::toXml(score));
    EXPECT_TRUE(result.warnings.empty());
    EXPECT_TRUE(sameVoices(result.score, score));

    using Tempos = std::map<int, int>;
    const auto temposOf = [](const std::string& content, std::size_t warnings) {
        const auto file = loadText(
            document("<part id='P1'><measure number='1'>" + content + "</measure></part>"));
        EXPECT_EQ(file.warnings.size(), warnings);
        return file.score.tempos;
    };
    const auto metronome = [](const std::string& content, const std::string& sound = "") {
        return "<direction><direction-type><metronome>" + content
               + "</metronome></direction-type>" + sound + "</direction>";
    };
    const std::string c = note("C4", 1);
    EXPECT_TRUE(temposOf(c, 0).empty());
    EXPECT_EQ(temposOf("<sound tempo='66.4'/>" + c, 0), (Tempos{{0, 66}}));
    EXPECT_EQ(temposOf(metronome("<beat-unit>half</beat-unit><per-minute>60</per-minute>") + c, 0),
              (Tempos{{0, 120}}));
    EXPECT_EQ(temposOf(metronome("<beat-unit>quarter</beat-unit><beat-unit-dot/>"
                              "<per-minute>80</per-minute>", "<sound tempo='120'/>") + c, 0),
              (Tempos{{0, 120}}));
    EXPECT_EQ(temposOf(metronome("<beat-unit>quarter</beat-unit><per-minute>c. 90</per-minute>",
                              "<sound tempo='90'/>") + c, 1), (Tempos{{0, 90}}));
    EXPECT_EQ(temposOf("<sound tempo='9999'/>" + c, 0), (Tempos{{0, kMaxTempo}}));
    // Repeating the tempo without writing it is no mark.
    EXPECT_EQ(temposOf("<sound tempo='100'/>" + c + "<sound tempo='100'/>" + c
                        + "<sound tempo='50'/>" + c, 0), (Tempos{{0, 100}, {96, 50}}));
}

TEST(MusicXmlTest, Upbeat)
{
    Editor editor;
    editor.setUpbeat(72);
    editor.setInput({{8, false}, false, false});
    for (int i = 0; i < 9; ++i) // up to the middle of the second whole bar
    {
        editor.pressKey(60 + i);
        editor.toggleHairpin(Hairpin::Crescendo);
    }
    editor.setInput({{1, false}, false, false}); // crosses a barline
    editor.pressKey(72);
    editor.toggleMark(Mark::ToCoda);
    editor.addVoice(); // stays empty
    editor.addVoice();
    editor.pressKey(48); // crosses the end of the upbeat
    editor.toggleMark(Mark::Segno);
    Score score = editor.score();
    score.tempos = {{0, 80}, {24, 70}, {72, 90}, {120, 100}};

    const std::string xml = musicxml::toXml(score);
    EXPECT_EQ(count(xml, "<measure number=\"0\" implicit=\"yes\">"), 3); // in each part
    EXPECT_EQ(count(xml, "implicit"), 3);
    EXPECT_EQ(count(xml, "<measure number=\"1\">"), 3);
    const auto result = loadText(xml);
    EXPECT_TRUE(result.warnings.empty());
    EXPECT_EQ(result.score.upbeat, 72);
    EXPECT_TRUE(sameVoices(result.score, score));
    EXPECT_EQ(musicxml::toXml(result.score), xml);

    // Even without any notes, or with an unusual length.
    for (const int ticks : {6, 48, 60, 186})
    {
        Score empty;
        empty.upbeat = ticks;
        EXPECT_EQ(loadText(musicxml::toXml(empty)).score.upbeat, ticks);
    }

    // Not every short measure is an upbeat.
    const auto upbeatOf = [](const std::string& measures) {
        return loadText(document("<part id='P1'>" + measures + "</part>")).score.upbeat;
    };
    const std::string first = "<measure number='1'>" + note("C4", 1) + "</measure>";
    const std::string whole = "<measure number='1'>" + note("C4", 4) + "</measure>";
    EXPECT_EQ(upbeatOf(first), 0);
    EXPECT_EQ(upbeatOf(first + whole), 48);
    EXPECT_EQ(upbeatOf("<measure number='0' implicit='yes'>" + note("C4", 1) + "</measure>"), 48);
    EXPECT_EQ(upbeatOf(whole + first), 0);
    EXPECT_EQ(upbeatOf("<measure number='0' implicit='yes'>" + note("C4", 4) + "</measure>"), 0);
}

TEST(MusicXmlTest, UnsupportedContent)
{
    const std::string triplet = note("C4", 2) + note("D4", 2) + note("E4", 2);
    const auto rounded = loadText(document(
        "<part id='P1'><measure number='1'><attributes><divisions>3</divisions></attributes>"
        + triplet + triplet + note("F4", 6) + "</measure></part>"));
    int ticks = 0;
    for (const Event& event : rounded.score.voices[0].events)
        ticks += event.value.ticks();
    EXPECT_EQ(ticks, 288); // three beats of two quarters: the length survives rounding
    EXPECT_EQ(rounded.warnings.size(), 1u);
    EXPECT_EQ(rounded.score.voices[0].events.size(), 7u);

    // 5 quarters tied together cannot be one value, so they stay tied.
    const auto tied = loadText(document(
        "<part id='P1'><measure number='1'><attributes><divisions>1</divisions></attributes>"
        + note("C4", 4, "<tie type='start'/>") + "</measure><measure number='2'>"
        + note("C4", 1, "<tie type='stop'/>") + "</measure></part>"));
    EXPECT_EQ(tied.score.voices[0].events.size(), 2u);
    EXPECT_EQ(tied.score.voices[0].events[0].ties.size(), 1u);
    EXPECT_TRUE(tied.warnings.empty());

    std::string parts;
    for (int i = 0; i < kMaxVoices + 2; ++i)
        parts += "<part id='P'><measure number='1'>" + note("C4", 1) + "</measure></part>";
    const auto many = loadText(document(parts));
    EXPECT_EQ(many.score.voices.size(), kMaxVoices);
    EXPECT_EQ(many.warnings.size(), 1u);
}

TEST(MusicXmlTest, ManyVoices)
{
    Editor editor;
    editor.setInput({{4, false}, false, false});
    for (int voice = 0; voice < kMaxVoices; ++voice)
    {
        if (voice > 0)
            editor.addVoice();
        editor.setClef(voice % 3 == 0 ? Clef::Treble : Clef::Bass);
        for (int i = 0; i < voice % 7; ++i) // some stay empty
            editor.pressKey(40 + (voice + i) % 40);
    }
    editor.setTempo(90);
    editor.toggleMark(Mark::Segno);

    const std::string xml = musicxml::toXml(editor.score());
    EXPECT_EQ(count(xml, "<score-part "), kMaxVoices);
    EXPECT_EQ(count(xml, "<part id="), kMaxVoices);
    EXPECT_EQ(count(xml, "<metronome>"), 1); // only once, although it applies to all
    EXPECT_EQ(count(xml, "<segno/>"), 1);

    const auto result = loadText(xml);
    EXPECT_TRUE(result.writtenByRastralo);
    EXPECT_TRUE(result.warnings.empty());
    EXPECT_TRUE(sameVoices(result.score, editor.score()));
    EXPECT_EQ(result.score.tempos, editor.score().tempos);
    EXPECT_EQ(musicxml::toXml(result.score), xml);
}

TEST(MusicXmlTest, VoiceNames)
{
    Score score;
    score.voices.resize(6);
    score.voices[0].entry.name = "Fl\xc3\xb6te & <Piccolo>";
    score.voices[1].entry.name = "Voice 2"; // like the one for voices without a name
    score.voices[4].entry.name = "Piano";
    const auto result = loadText(musicxml::toXml(score));
    EXPECT_TRUE(result.warnings.empty());
    EXPECT_TRUE(sameVoices(result.score, score));

    /// @brief Reads a file with two parts, the first of which has two staves.
    const auto namesIn = [](const std::string& program, const std::string& first,
                            const std::string& second) {
        const auto file = loadText(
            "<score-partwise><identification><encoding><software>" + program
            + "</software></encoding></identification><part-list>"
              "<score-part id='A'>" + first + "</score-part>"
              "<score-part id='B'>" + second + "</score-part></part-list>"
              "<part id='B'><measure><attributes><staves>2</staves></attributes>"
            + note("C4", 4, "<staff>1</staff>") + "<backup><duration>4</duration></backup>"
            + note("C3", 4, "<staff>2</staff>") + "</measure></part>"
              "<part id='A'><measure>" + note("C4", 4) + "</measure></part>"
              "<part id='unknown'><measure/></part></score-partwise>");
        std::vector<std::string> names;
        for (const Voice& voice : file.score.voices)
            names.push_back(voice.entry.name);
        return names;
    };
    using Names = std::vector<std::string>;
    // The parts may come in another order than in the list.
    EXPECT_EQ(namesIn("Other", "<part-name> Violin\n I </part-name>",
                      "<part-name>Piano</part-name><part-abbreviation>Pno.</part-abbreviation>"),
              (Names{"Piano", "", "Violin  I", ""}));
    EXPECT_EQ(namesIn("Other", "<part-name print-object='no'>Hidden</part-name>",
                      "<part-name>P</part-name>"),
              (Names{"P", "", "", ""}));
    // Files from before voices had names, when the program was called Partitura
    EXPECT_EQ(namesIn("Partitura", "<part-name>Voice 1</part-name>",
                      "<part-name>Piano</part-name>"), Names(4));
}

TEST(MusicXmlTest, HiddenVoices)
{
    Score score;
    score.voices.resize(3);
    score.voices[1].entry = {"Viola", false};
    score.voices[1].events = {{{Pitch{28, 0}}, {4, false}}};
    score.joinsRests = false;
    const std::string xml = musicxml::toXml(score);
    const auto result = loadText(xml);
    EXPECT_TRUE(result.warnings.empty());
    EXPECT_TRUE(sameVoices(result.score, score));
    EXPECT_FALSE(result.score.joinsRests);
    EXPECT_TRUE(loadText(musicxml::toXml(Score{})).score.joinsRests);

    // Other programs may hide a staff for some lines only.
    std::string foreign = xml;
    const std::string program = "<software>Rastralo";
    foreign.replace(foreign.find(program), program.size(), "<software>Other");
    EXPECT_TRUE(loadText(foreign).score.voices[1].entry.isShown);
}

TEST(MusicXmlTest, FilesFromBeforeTheRenaming)
{
    Score score;
    score.voices.resize(2);
    score.voices[1].entry = {"Viola", false};
    score.joinsRests = false;
    std::string xml = musicxml::toXml(score, "/music/song.musicxml");
    const auto useOldName = [&xml](const std::string& name, const std::string& oldName) {
        const std::size_t at = xml.find(name);
        ASSERT_NE(at, std::string::npos) << name;
        xml.replace(at, name.size(), oldName);
    };
    useOldName("<software>Rastralo", "<software>Partitura");
    useOldName("rastralo-join-rests", "partitura-join-rests");
    useOldName("rastralo-original", "partitura-original");
    const auto result = loadText(xml);
    EXPECT_TRUE(result.writtenByRastralo);
    EXPECT_EQ(result.original, "/music/song.musicxml");
    EXPECT_FALSE(result.score.joinsRests);
    EXPECT_TRUE(sameVoices(result.score, score));
}

TEST(MusicXmlTest, VoiceVolumes)
{
    Score score;
    score.voices.resize(3);
    score.voices[1].entry.volume = 0;
    score.voices[2].entry = {"Viola", false, 35};
    const auto result = loadText(musicxml::toXml(score));
    EXPECT_TRUE(result.warnings.empty());
    EXPECT_TRUE(sameVoices(result.score, score));

    // Other programs write fractions, and possibly several instruments.
    const auto volumeIn = [](const std::string& instruments) {
        return loadText("<score-partwise><part-list><score-part id='A'><part-name>P</part-name>"
                        + instruments + "</score-part></part-list><part id='A'><measure>"
                        + note("C4", 4) + "</measure></part></score-partwise>")
            .score.voices[0].entry.volume;
    };
    const auto instrument = [](const std::string& content) {
        return "<midi-instrument id='I'>" + content + "</midi-instrument>";
    };
    EXPECT_EQ(volumeIn(""), 100);
    EXPECT_EQ(volumeIn(instrument("<midi-channel>1</midi-channel>")), 100);
    EXPECT_EQ(volumeIn(instrument("<volume>78.7402</volume>")
                       + instrument("<volume>20</volume>")), 79);
    EXPECT_EQ(volumeIn(instrument("<volume>1e9</volume>")), 100);
    EXPECT_EQ(volumeIn(instrument("<volume>-3</volume>")), 0);
    EXPECT_EQ(volumeIn(instrument("<volume>loud</volume>")), 100);
}

TEST(MusicXmlTest, VoicesAsStavesOfOnePart)
{
    // This is how the program saved its voices before each one became a part. It was called
    // Partitura then.
    const auto inVoice = [](int voice) {
        const std::string number = std::to_string(voice * 4 + 1);
        return "<voice>" + number + "</voice><staff>" + std::to_string(voice + 1) + "</staff>";
    };
    const auto result = loadText(
        "<score-partwise version='4.0'><identification><encoding><software>Partitura</software>"
        "</encoding></identification><part-list><score-part id='P1'><part-name>Piano</part-name>"
        "</score-part></part-list><part id='P1'><measure number='1'><attributes>"
        "<divisions>16</divisions><time><beats>4</beats><beat-type>4</beat-type></time>"
        "<staves>3</staves><clef number='1'><sign>G</sign><line>2</line></clef>"
        "<clef number='2'><sign>F</sign><line>4</line></clef>"
        "<clef number='3'><sign>G</sign><line>2</line></clef></attributes>"
        "<direction><direction-type><metronome><beat-unit>quarter</beat-unit><per-minute>90"
        "</per-minute></metronome></direction-type><voice>1</voice><staff>1</staff>"
        "<sound tempo='90'/></direction>"
        + note("C4", 64, inVoice(0)) + "<backup><duration>64</duration></backup>"
        + "<direction><direction-type><dynamics><p/></dynamics></direction-type>" + inVoice(1)
        + "</direction>" + note("D3", 32, inVoice(1))
        + "<forward><duration>32</duration>" + inVoice(1) + "</forward>"
        + "<backup><duration>64</duration></backup><forward><duration>64</duration>" + inVoice(2)
        + "</forward></measure></part></score-partwise>");
    EXPECT_TRUE(result.writtenByRastralo);
    EXPECT_TRUE(result.warnings.empty());
    const Score& score = result.score;
    ASSERT_EQ(score.voices.size(), 3u);
    EXPECT_EQ(score.voices[0].clef, Clef::Treble);
    EXPECT_EQ(score.voices[1].clef, Clef::Bass);
    EXPECT_EQ(score.voices[2].clef, Clef::Treble);
    ASSERT_EQ(score.voices[0].events.size(), 1u);
    ASSERT_EQ(score.voices[1].events.size(), 1u);
    EXPECT_EQ(score.voices[1].events[0].dynamic, Dynamic::P);
    EXPECT_TRUE(score.voices[2].events.empty());
    EXPECT_EQ(score.tempoAt(0), 90);
}

TEST(MusicXmlTest, Compressed)
{
    Editor editor;
    editor.pressKey(64);
    const std::string xml = musicxml::toXml(editor.score());
    const std::string container = "<container><rootfiles><rootfile full-path='z.xml'/>"
                                  "</rootfiles></container>";
    TempFile file;
    {
        wxFFileOutputStream out(file.path);
        wxZipOutputStream zip(out);
        zip.PutNextEntry("a.xml");
        zip.Write("<other/>", 8);
        zip.PutNextEntry("META-INF/container.xml");
        zip.Write(container.data(), container.size());
        zip.PutNextEntry("z.xml");
        zip.Write(xml.data(), xml.size());
    }
    EXPECT_TRUE(sameVoices(musicxml::load(file.path).score, editor.score()));
}

TEST(MusicXmlTest, PathBeyondAscii)
{
    Editor editor;
    editor.pressKey(67);

    // "Ubung fur Ganse" with umlauts, as a file opened by double-clicking it or named on the
    // command line can be called anything.
    const TempFile file(wxString::FromUTF8("rastralo-test \xc3\x9c"
                                           "bung f\xc3\xbcr G\xc3\xa4nse.musicxml"));
    ASSERT_TRUE(musicxml::save(editor.score(), file.path));
    const musicxml::ImportResult result = musicxml::load(file.path);
    EXPECT_TRUE(result.writtenByRastralo);
    EXPECT_TRUE(result.warnings.empty());
    EXPECT_TRUE(sameVoices(result.score, editor.score()));
}

TEST(MusicXmlTest, Demos)
{
    wxArrayString paths;
    wxDir::GetAllFiles(DEMOS_FOLDER, &paths, "*.musicxml", wxDIR_FILES);
    EXPECT_FALSE(paths.empty());
    for (const wxString& path : paths)
    {
        SCOPED_TRACE(path.utf8_string());
        const musicxml::ImportResult result = musicxml::load(path);
        EXPECT_TRUE(result.writtenByRastralo);
        EXPECT_TRUE(result.warnings.empty());
        EXPECT_FALSE(result.score.heading.title.empty());
        EXPECT_GT(result.score.duration(), 0);
    }
}

/// @brief Creates a small score that uses most of what a voice and the signatures can have.
/// @return Two bars for a violin, and for two voices that share a staff and are hidden.
static Score smallScore()
{
    Score score;
    score.key = {-2};
    score.keyChanges = {{1, {2}}};
    score.time = {2, 4};
    score.voices.resize(3);
    score.voices[0].events = {{{{31, 1}}, {2}}, {{{28, 1}, {33, 0}}, {2}}};
    score.voices[0].entry = {"Violin"};
    score.voices[1].events = {{{{22, 0}}, {2}}, {{}, {2}}};
    score.voices[1].clef = Clef::Bass;
    score.voices[1].entry = {"Cello", false, 50};
    score.voices[2].events = {{{{20, -1}}, {2}}};
    score.voices[2].entry = {"Bass", false, 40, true};
    tidyStaves(score.voices);
    return score;
}

TEST(MusicXmlTest, WithoutInstrumentsNothingChanges)
{
    // Exactly what version 0.2.0 wrote.
    EXPECT_EQ(musicxml::toXml(smallScore()), R"xml(<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE score-partwise PUBLIC "-//Recordare//DTD MusicXML 4.0 Partwise//EN" "http://www.musicxml.org/dtds/partwise.dtd">
<score-partwise version="4.0">
  <identification><encoding><software>Rastralo</software></encoding><miscellaneous><miscellaneous-field name="rastralo-second-voice">P2 no 40 Bass</miscellaneous-field></miscellaneous></identification>
  <defaults>
    <scaling><millimeters>7.0556</millimeters><tenths>40</tenths></scaling>
    <page-layout><page-height>1683.7795</page-height><page-width>1190.5512</page-width></page-layout>
  </defaults>
  <part-list>
    <score-part id="P1"><part-name print-object="yes">Violin</part-name></score-part>
    <score-part id="P2"><part-name print-object="yes">Cello</part-name><score-instrument id="P2-I1"><instrument-name>Piano</instrument-name></score-instrument><midi-instrument id="P2-I1"><volume>50</volume></midi-instrument></score-part>
  </part-list>
  <part id="P1">
    <measure number="1">
      <attributes>
        <divisions>48</divisions>
        <key><fifths>-2</fifths></key>
        <time><beats>2</beats><beat-type>4</beat-type></time>
        <clef><sign>G</sign><line>2</line></clef>
      </attributes>
      <note>
        <pitch><step>F</step><alter>1</alter><octave>4</octave></pitch>
        <duration>96</duration>
        <voice>1</voice>
        <type>half</type>
        <accidental>sharp</accidental>
      </note>
    </measure>
    <measure number="2">
      <attributes>
        <key><fifths>2</fifths></key>
      </attributes>
      <note>
        <pitch><step>C</step><alter>1</alter><octave>4</octave></pitch>
        <duration>96</duration>
        <voice>1</voice>
        <type>half</type>
      </note>
      <note>
        <chord/>
        <pitch><step>A</step><octave>4</octave></pitch>
        <duration>96</duration>
        <voice>1</voice>
        <type>half</type>
      </note>
    </measure>
  </part>
  <part id="P2">
    <measure number="1">
      <attributes>
        <divisions>48</divisions>
        <key><fifths>-2</fifths></key>
        <time><beats>2</beats><beat-type>4</beat-type></time>
        <clef><sign>F</sign><line>4</line></clef>
        <staff-details print-object="no"/>
      </attributes>
      <note>
        <pitch><step>D</step><octave>3</octave></pitch>
        <duration>96</duration>
        <voice>1</voice>
        <type>half</type>
      </note>
      <backup><duration>96</duration></backup>
      <note>
        <pitch><step>B</step><alter>-1</alter><octave>2</octave></pitch>
        <duration>96</duration>
        <voice>2</voice>
        <type>half</type>
      </note>
    </measure>
    <measure number="2">
      <attributes>
        <key><fifths>2</fifths></key>
      </attributes>
      <note>
        <rest/>
        <duration>96</duration>
        <voice>1</voice>
        <type>half</type>
      </note>
      <backup><duration>96</duration></backup>
      <forward><duration>96</duration></forward>
    </measure>
  </part>
</score-partwise>
)xml");
}

TEST(MusicXmlTest, BadFiles)
{
    const std::string badNote = document("<part id='P1'><measure number='1'>" + note("X4", 1)
                                         + "</measure></part>");
    const std::string hugeNote = document("<part id='P1'><measure number='1'>"
                                          + note("C4", 999999999) + "</measure></part>");
    for (const std::string& text :
         {std::string(), std::string("hello"), std::string("<html/>"), std::string("PK\3\4junk"),
          std::string("<score-timewise/>"), document(""), badNote, hugeNote})
    {
        bool thrown = false;
        try
        {
            loadText(text);
        }
        catch (const std::runtime_error&)
        {
            thrown = true;
        }
        EXPECT_TRUE(thrown);
    }
}

TEST(MusicXmlTest, Heading)
{
    Score score;
    score.heading = {"F\xc3\xbcr Elise & <more>", "\"Bagatelle\"", "L. v. Beethoven",
                     "Poco moto\nzweite Zeile \xe2\x99\xa9"};
    const auto result = loadText(musicxml::toXml(score));
    EXPECT_TRUE(sameVoices(result.score, score));

    Score onlyText;
    onlyText.heading.text = "Slowly";
    EXPECT_TRUE(sameVoices(loadText(musicxml::toXml(onlyText)).score, onlyText));

    // Without credits, the general information is used.
    const auto foreign = loadText(
        "<score-partwise><work><work-title>Song</work-title></work><identification>"
        "<creator type='composer'>A</creator><creator type='lyricist'>B</creator>"
        "</identification><part><measure/></part></score-partwise>");
    EXPECT_EQ(foreign.score.heading, (Heading{"Song", "", "A", "B"}));
}

TEST(MusicXmlTest, Triplets)
{
    Score score;
    const auto t = [](int key, int denominator, int unit, bool dotted = false) {
        const std::vector<Pitch> pitches =
            key == 0 ? std::vector<Pitch>{} : std::vector<Pitch>{Pitch::fromMidi(key, false)};
        return Event{pitches, {denominator, dotted, unit}};
    };
    score.voices[0].events = {
        t(60, 8, 8),  t(62, 8, 8),       t(64, 8, 8),  t(0, 8, 8),   t(65, 4, 8), // all in bar 1
        t(65, 8, 8, true), t(67, 16, 8), t(69, 8, 8),  t(71, 16, 16), t(0, 16, 16), t(72, 16, 16),
        t(60, 8, 0),  t(60, 2, 2),       t(62, 2, 2),  t(64, 2, 2),  t(60, 4, 0)};
    score.voices[0].events[4].text = "text";
    score.voices[0].events[13].hasFermata = true;
    score.voices[0].events[1].ties = {}; // the same pitch in both, but not across the triplets
    score.voices[0].events[4].ties = score.voices[0].events[5].pitches;
    addSlur(score.voices[0].events, {0, 2});
    for (const int upbeat : {0, 24, 48, 90})
    {
        SCOPED_TRACE(testing::Message() << "upbeat " << upbeat);
        score.upbeat = upbeat;
        const std::string xml = musicxml::toXml(score);
        EXPECT_EQ(count(xml, "<tuplet type=\"start\"/>"), 5u);
        EXPECT_EQ(count(xml, "<tuplet type=\"stop\"/>"), 5u);
        const auto result = loadText(xml);
        EXPECT_TRUE(result.warnings.empty());
        EXPECT_TRUE(upbeat > 0 || sameVoices(score, result.score));
        // Rests that a barline divides stay divided, notes do not.
        std::vector<Event> notes, loaded;
        const auto isNote = [](const Event& e) { return !e.isRest(); };
        const auto& before = score.voices[0].events;
        const auto& after = result.score.voices[0].events;
        std::copy_if(before.begin(), before.end(), std::back_inserter(notes), isNote);
        std::copy_if(after.begin(), after.end(), std::back_inserter(loaded), isNote);
        ASSERT_EQ(notes.size(), loaded.size());
        for (std::size_t i = 0; i < notes.size(); ++i)
        {
            EXPECT_EQ(notes[i].value, loaded[i].value) << i;
            EXPECT_EQ(notes[i].pitches, loaded[i].pitches) << i;
        }
    }

    // As other programs write them: without the unit, in rounded durations, or as sextuplets
    const auto change = [](int actual, int normal, const std::string& type) {
        return "<type>" + type + "</type><time-modification><actual-notes>"
               + std::to_string(actual) + "</actual-notes><normal-notes>" + std::to_string(normal)
               + "</normal-notes></time-modification>";
    };
    const auto valuesOf = [](const std::string& notes, int divisions, std::size_t warnings) {
        const auto result = loadText(document(
            "<part id='P1'><measure number='1'><attributes><divisions>"
            + std::to_string(divisions) + "</divisions></attributes>" + notes
            + "</measure></part>"));
        EXPECT_EQ(result.warnings.size(), warnings);
        std::vector<NoteValue> values;
        for (const Event& event : result.score.voices[0].events)
            values.push_back(event.value);
        return values;
    };
    using Values = std::vector<NoteValue>;
    const NoteValue eighth{8, false, 8}, sixteenth{16, false, 16};
    const std::string quarter3 = change(3, 2, "quarter"), eighth3 = change(3, 2, "eighth");
    EXPECT_EQ(valuesOf(note("C4", 4, quarter3) + note("D4", 2, eighth3) + note("E4", 6), 6, 0),
              (Values{{4, false, 8}, eighth, {4}}));
    EXPECT_EQ(valuesOf(note("C4", 85, eighth3) + note("D4", 85, eighth3)
                           + note("E4", 86, eighth3) + note("E4", 256), 256, 0),
              (Values{eighth, eighth, eighth, {4}}));
    const std::string six = change(6, 4, "16th");
    EXPECT_EQ(valuesOf(note("C4", 1, six) + note("D4", 1, six) + note("E4", 1, six)
                           + note("F4", 1, six) + note("G4", 1, six) + note("A4", 1, six), 6, 0),
              Values(6, sixteenth));
    // An incomplete one is rounded like other rhythms.
    EXPECT_EQ(valuesOf(note("C4", 2, eighth3) + note("D4", 4), 6, 1).size(), 2u);
}

TEST(MusicXmlTest, SharedStaff)
{
    const auto note = [](int step, int denominator) {
        return Event{{Pitch{step, 0}}, {denominator, false}};
    };
    Score score;
    score.voices.resize(4);
    score.voices[0].entry.name = "Soprano";
    score.voices[1].entry = {"Alto & <more>", false, 40, true};
    score.voices[3].entry.sharesStaff = true; // stays empty
    score.voices[0].events = {note(35, 2), note(36, 2), note(35, 1)};
    score.voices[1].events = {note(30, 4), note(31, 4), note(29, 4), note(28, 4), note(30, 2)};
    score.voices[2].events = {note(33, 1)};
    // Markings of both at the same time
    for (int v = 0; v < 2; ++v)
    {
        std::vector<Event>& events = score.voices[v].events;
        events[0].dynamic = v == 0 ? Dynamic::F : Dynamic::P;
        events[0].text = v == 0 ? "high" : "low";
        events[0].hairpin = events[1].hairpin =
            v == 0 ? Hairpin::Crescendo : Hairpin::Diminuendo;
        addSlur(events, {0, 2});
    }
    TempFile file;
    ASSERT_TRUE(musicxml::save(score, file.path));
    auto result = musicxml::load(file.path);
    EXPECT_TRUE(result.warnings.empty());
    EXPECT_TRUE(sameVoices(score, result.score));

    // A voice that only rests is kept, too.
    score.voices[3].events = {Event{{}, {1, false}}};
    ASSERT_TRUE(musicxml::save(score, file.path));
    EXPECT_TRUE(sameVoices(score, musicxml::load(file.path).score));
}

TEST(MusicXmlTest, ManyVoicesOnAStaff)
{
    std::string notes;
    for (const char* voice : {"1", "2", "3"})
        notes += note("C4", 4, std::string("<voice>") + voice + "</voice>")
                 + "<backup><duration>4</duration></backup>";
    const auto result = loadText(document("<part id='P1'><measure>" + notes + "</measure></part>"));
    ASSERT_EQ(result.score.voices.size(), 3u);
    EXPECT_TRUE(result.score.voices[1].entry.sharesStaff);
    EXPECT_FALSE(result.score.voices[2].entry.sharesStaff);
    EXPECT_EQ(result.warnings.size(), 1u);
}

TEST(MusicXmlTest, Articulations)
{
    Score score;
    for (const Articulation articulation : kArticulations)
    {
        Event event{{Pitch{30, 0}, Pitch{32, 0}}, {4, false}};
        event.articulations = {articulation};
        score.voices[0].events.push_back(event);
    }
    score.voices[0].events[0].articulations.insert(Articulation::Marcato);
    score.voices[0].events[4].value = {1, false}; // crosses the barline
    TempFile file;
    ASSERT_TRUE(musicxml::save(score, file.path));
    const auto result = musicxml::load(file.path);
    EXPECT_TRUE(result.warnings.empty());
    EXPECT_TRUE(sameVoices(score, result.score));

    // From other programs
    const auto read = [](const std::string& signs) {
        return loadText(document("<part id='P1'><measure>"
                                 + note("C4", 4, "<notations><articulations>" + signs
                                                     + "</articulations></notations>")
                                 + "</measure></part>"));
    };
    using Signs = std::set<Articulation>;
    const auto signsOf = [](const musicxml::ImportResult& opened) {
        return opened.score.voices[0].events[0].articulations;
    };
    EXPECT_EQ(signsOf(read("<detached-legato/>")),
              (Signs{Articulation::Staccato, Articulation::Tenuto}));
    EXPECT_EQ(signsOf(read("<strong-accent type='up'/><accent/>")), Signs{Articulation::Marcato});
    EXPECT_TRUE(read("<staccato/>").warnings.empty());
    EXPECT_EQ(read("<staccato/><breath-mark/>").warnings.size(), 1u);
}

TEST(MusicXmlTest, ChangesWithinThePiece)
{
    for (const int upbeat : {0, 48})
    {
        SCOPED_TRACE(testing::Message() << "upbeat " << upbeat);
        Score score;
        score.upbeat = upbeat;
        score.timeChanges = {{1, {3, 4}}, {3, {6, 8}}, {5, {2, 4}}};
        score.keyChanges = {{2, {3}}, {3, {-2}}, {6, {0}}};
        score.voices.resize(3);
        score.voices[1].entry.sharesStaff = true;
        for (Voice& voice : score.voices)
            voice.events.assign(20, {{Pitch{30, 0}}, {4, false}});
        // At the start of a bar, within it, and two at once
        const int second = score.measureStart(1);
        score.voices[0].clefChanges = {{second, Clef::Bass}, {second + 72, Clef::Treble}};
        score.voices[1].clefChanges = score.voices[0].clefChanges;
        score.voices[2].clefChanges = {{48, Clef::Bass}};
        const auto result = loadText(musicxml::toXml(score));
        EXPECT_TRUE(result.warnings.empty());
        EXPECT_TRUE(sameVoices(result.score, score));
    }

    // Changes in the empty bar at the end, as if someone is just going on there
    Score score;
    score.voices[0].events.assign(4, {{Pitch{30, 0}}, {4, false}});
    score.keyChanges = {{1, {4}}};
    EXPECT_TRUE(sameVoices(loadText(musicxml::toXml(score)).score, score));
    score.keyChanges.clear();
    score.voices[0].clefChanges = {{192, Clef::Bass}};
    EXPECT_TRUE(sameVoices(loadText(musicxml::toXml(score)).score, score));
}

TEST(MusicXmlTest, ChangesInForeignFiles)
{
    const auto attributes = [](const std::string& content) {
        return "<attributes><divisions>1</divisions>" + content + "</attributes>";
    };
    const auto time = [](const std::string& beats) {
        return "<time><beats>" + beats + "</beats><beat-type>4</beat-type></time>";
    };
    const auto key = [](const std::string& fifths) {
        return "<key><fifths>" + fifths + "</fifths></key>";
    };
    const auto bar = [](const std::string& content) { return "<measure>" + content + "</measure>"; };
    const auto load = [](const std::string& first, const std::string& second = "") {
        return loadText(document("<part id='P1'>" + first + "</part>"
                                 + (second.empty() ? "" : "<part id='P2'>" + second + "</part>")));
    };
    using Times = std::map<int, TimeSignature>;
    using Keys = std::map<int, KeySignature>;
    const std::string bass = "<clef><sign>F</sign><line>4</line></clef>";

    // The key and the clef of the next bar at the end of this one, and repeated signatures
    const auto early = load(bar(attributes(time("4") + key("1")) + note("C4", 4)
                                + attributes(key("2") + bass))
                            + bar(attributes(time("3") + key("2")) + note("C4", 3))
                            + bar(attributes(time("3")) + note("C4", 3)));
    EXPECT_TRUE(early.warnings.empty());
    EXPECT_EQ(early.score.timeChanges, (Times{{1, {3, 4}}}));
    EXPECT_EQ(early.score.keyChanges, (Keys{{1, {2}}}));
    EXPECT_EQ(early.score.voices[0].clefChanges, (std::map<int, Clef>{{192, Clef::Bass}}));

    // A key signature that only comes later does not apply before
    const auto later = load(bar(attributes("") + note("C4", 4))
                            + bar(attributes(key("3")) + note("C4", 4)));
    EXPECT_EQ(later.score.key, KeySignature{});
    EXPECT_EQ(later.score.keyChanges, (Keys{{1, {3}}}));

    // An instrument in B flat has another key; the first part counts.
    const auto parts = load(bar(attributes(key("0")) + note("C4", 4)),
                            bar(attributes(key("2")) + note("D4", 4)));
    EXPECT_EQ(parts.score.key, KeySignature{});
    EXPECT_TRUE(parts.score.keyChanges.empty());
    EXPECT_EQ(parts.warnings.size(), 1u);

    // The second bar lacks a beat, so that the next one does not start where it should.
    const auto irregular = load(bar(attributes(time("4")) + note("C4", 4)) + bar(note("C4", 3))
                                + bar(attributes(time("3")) + note("D4", 3))
                                + bar(note("E4", 3)));
    EXPECT_EQ(irregular.warnings.size(), 1u);
    EXPECT_EQ(irregular.score.timeChanges, (Times{{2, {3, 4}}}));
    EXPECT_EQ(irregular.score.duration(), 13 * 48); // nothing is lost
}

TEST(MusicXmlTest, Instruments)
{
    Score score = smallScore();
    score.voices.resize(4); // the last one stays empty
    for (const InstrumentInfo& info : allInstruments())
    {
        SCOPED_TRACE(info.name);
        for (const std::size_t v : {1u, 3u})
            score.voices[v].entry.instrument = info.kind;
        tidyStaves(score.voices);
        for (const bool isConcertPitch : {false, true})
        {
            Score saved = score;
            setConcertPitch(saved, isConcertPitch);
            const auto result = loadText(musicxml::toXml(saved));
            EXPECT_TRUE(result.warnings.empty());
            EXPECT_TRUE(sameVoices(result.score, saved));
        }
    }

    score.voices[1].entry.instrument = InstrumentKind::TenorSaxophone;
    score.voices[3].entry.instrument = InstrumentKind::AsWritten;
    const std::string xml = musicxml::toXml(score);
    EXPECT_EQ(count(xml, "<transpose><diatonic>-1</diatonic><chromatic>-2</chromatic>"
                         "<octave-change>-1</octave-change></transpose>"), 1);
    EXPECT_EQ(count(xml, "<instrument-name>Tenor saxophone</instrument-name>"
                         "<instrument-sound>wind.reed.saxophone.tenor</instrument-sound>"), 1);
    // Other programs get the written notes in any case.
    Score concert = score;
    setConcertPitch(concert, true);
    EXPECT_EQ(count(musicxml::toXml(concert), "<fifths>0</fifths>"),
              count(xml, "<fifths>0</fifths>"));
}

TEST(MusicXmlTest, NotesBelowAllOctaves)
{
    Score score;
    score.voices[0].events = {{{{-2, 0}}, {1}}, {{{75, 0}}, {1}}};
    const auto result = loadText(musicxml::toXml(score)); // can be opened
    EXPECT_EQ(result.score.voices[0].events[0].pitches[0], (Pitch{5, 0}));
    EXPECT_EQ(result.score.voices[0].events[1].pitches[0], (Pitch{68, 0}));
}

TEST(MusicXmlTest, InstrumentsInAllKeys)
{
    // F sharp and G flat major look the same for some instruments.
    for (int fifths = -7; fifths <= 7; ++fifths)
        for (const auto& kinds :
             {std::pair(InstrumentKind::TrumpetBFlat, InstrumentKind::AsWritten),
              std::pair(InstrumentKind::TrumpetBFlat, InstrumentKind::HornF),
              std::pair(InstrumentKind::AltoSaxophone, InstrumentKind::ClarinetA)})
        {
            SCOPED_TRACE(testing::Message() << fifths << " fifths, " << infoOf(kinds.first).name
                                            << " and " << infoOf(kinds.second).name);
            Score score;
            score.key = {fifths};
            score.voices.resize(2);
            score.voices[0].entry.instrument = kinds.first;
            score.voices[1].entry.instrument = kinds.second;
            for (Voice& voice : score.voices)
                voice.events = {{{{35, 0}}, {1}}};
            const auto result = loadText(musicxml::toXml(score));
            EXPECT_TRUE(result.warnings.empty());
            EXPECT_EQ(result.score.key.semitonesUpTo(score.key), 0);
            for (std::size_t v = 0; v < 2; ++v)
            {
                EXPECT_EQ(result.score.voiceKeyAt(v, 0), score.voiceKeyAt(v, 0));
                EXPECT_EQ(result.score.voices[v].events, score.voices[v].events);
            }
        }
}

TEST(MusicXmlTest, InstrumentsInForeignFiles)
{
    const auto attributes = [](int fifths, int chromatic, int octaves = 0) {
        return "<attributes><key><fifths>" + std::to_string(fifths)
               + "</fifths></key><transpose><chromatic>" + std::to_string(chromatic)
               + "</chromatic><octave-change>" + std::to_string(octaves)
               + "</octave-change></transpose></attributes>";
    };
    const auto load = [](const std::string& bars, const std::string& sound = "") {
        return loadText(
            "<score-partwise><part-list><score-part id='P1'><part-name>Solo</part-name><score-instrument id='I'>"
            "<instrument-name>x</instrument-name><instrument-sound>" + sound
            + "</instrument-sound></score-instrument></score-part></part-list><part id='P1'>" + bars
            + "</part><part id='P2'><measure><attributes><key><fifths>-2</fifths></key>"
              "</attributes>" + note("B4", 4) + "</measure></part></score-partwise>");
    };
    const auto kindOf = [](const musicxml::ImportResult& result) {
        return result.score.voices[0].entry.instrument;
    };
    const auto soundsOf = [](const musicxml::ImportResult& result) {
        std::vector<int> sounds;
        for (const Event& event : result.score.voices[0].events)
            if (!event.isRest())
                sounds.push_back(result.score.soundOf(0, event.pitches[0]));
        return sounds;
    };

    const std::string trumpet = "<measure>" + attributes(0, -2) + note("C5", 4) + "</measure>";
    auto result = load(trumpet, "brass.trumpet");
    EXPECT_TRUE(result.warnings.empty());
    EXPECT_EQ(kindOf(result), InstrumentKind::TrumpetBFlat);
    EXPECT_EQ(result.score.key, KeySignature{-2});
    EXPECT_EQ(soundsOf(result), std::vector<int>{70});
    EXPECT_EQ(kindOf(load(trumpet)), InstrumentKind::OtherBFlat);
    EXPECT_EQ(kindOf(load(trumpet, "wind.reed.clarinet")), InstrumentKind::ClarinetBFlat);

    const std::string octave = "<measure>" + attributes(-2, 0, -1) + note("C5", 4) + "</measure>";
    EXPECT_EQ(kindOf(load(octave, "pluck.guitar.acoustic")), InstrumentKind::Guitar);
    EXPECT_EQ(kindOf(load(octave)), InstrumentKind::OtherOctaveBelow);

    // A horn without a key signature: the one of the other part counts.
    result = load("<measure>" + attributes(0, -7) + note("C5", 4) + "</measure>");
    EXPECT_EQ(result.score.key, KeySignature{-2});
    EXPECT_EQ(result.warnings.size(), 1u);
    EXPECT_EQ(soundsOf(result), std::vector<int>{65});

    // No instrument sounds a major third lower.
    result = load("<measure>" + attributes(2, -4) + note("C5", 4) + "</measure>");
    EXPECT_EQ(kindOf(result), InstrumentKind::AsWritten);
    EXPECT_EQ(result.warnings.size(), 1u);
    EXPECT_EQ(soundsOf(result), std::vector<int>{68});

    // Another instrument later on
    result = load(trumpet + "<measure>" + attributes(-1, -3) + note("C5", 4) + "</measure>",
                  "wind.reed.clarinet");
    EXPECT_EQ(kindOf(result), InstrumentKind::ClarinetBFlat);
    EXPECT_EQ(soundsOf(result), (std::vector<int>{70, 69}));
}

TEST(MusicXmlTest, Fingerings)
{
    Score score;
    score.voices.resize(3);
    for (Voice& voice : score.voices)
    {
        voice.events = {{{{28, 0}}, {1}}, {{{29, 0}}, {1}}};
        voice.entry.instrument = InstrumentKind::TrumpetBFlat;
    }
    score.voices[1].entry.sharesStaff = true;
    for (int shown = 0; shown < 8; ++shown)
    {
        SCOPED_TRACE(shown);
        for (std::size_t v = 0; v < 3; ++v)
            score.voices[v].entry.showsFingerings = (shown >> v & 1) != 0;
        const std::string xml = musicxml::toXml(score);
        EXPECT_EQ(xml.find("<technical><fingering>1 3</fingering></technical>")
                      != std::string::npos,
                  shown != 0);
        const auto result = loadText(xml);
        EXPECT_TRUE(result.warnings.empty());
        ASSERT_EQ(result.score.voices.size(), 3u);
        for (std::size_t v = 0; v < 3; ++v)
            EXPECT_EQ(result.score.voices[v].entry, score.voices[v].entry);
    }
}

/// @brief Writes some notes with lyrics as MusicXML.
/// @param lyrics The "lyric" elements of each note.
/// @return The file.
static std::string songXml(const std::vector<std::string>& lyrics)
{
    std::string notes;
    for (const std::string& lyric : lyrics)
        notes += "<note><pitch><step>C</step><octave>5</octave></pitch><duration>1</duration>"
                 "<voice>1</voice>" + lyric + "</note>";
    return "<score-partwise><part-list><score-part id='P1'><part-name/></score-part></part-list>"
           "<part id='P1'><measure number='1'><attributes><divisions>1</divisions></attributes>"
           + notes + "</measure></part></score-partwise>";
}

TEST(MusicXmlTest, Lyrics)
{
    Score score;
    score.voices.resize(2);
    score.voices[1].entry.sharesStaff = true;
    for (Voice& voice : score.voices)
        for (int i = 0; i < 9; ++i)
            voice.events.push_back({{{28 + i, 0}}, {i == 3 ? 1 : 4}}); // one goes over the barline
    for (const char* text :
         {"A-ma-zing grace, how sweet the sound", "Ah__ oh * ah_ yes", "a-__men a & <b> \xc3\xbc~x",
          "*4 a-b-c", "a b * * * c-d-_-e", "* a * * b"})
    {
        SCOPED_TRACE(text);
        setLyrics(score.voices[0].events, 0, parseLyrics(text));
        setLyrics(score.voices[1].events, 0, parseLyrics("la la la"));
        setLyrics(score.voices[1].events, 8, parseLyrics(text));
        const auto result = loadText(musicxml::toXml(score));
        EXPECT_TRUE(result.warnings.empty());
        ASSERT_EQ(result.score.voices.size(), 2u);
        for (std::size_t v = 0; v < 2; ++v)
            EXPECT_EQ(result.score.voices[v].events, score.voices[v].events);
    }
}

TEST(MusicXmlTest, LyricsOfOtherPrograms)
{
    const auto verse = [](const musicxml::ImportResult& result, int number) {
        return formatLyrics(lyricsOf(result.score.voices[0].events, number)).text;
    };
    // Only the start of a line is marked, and nothing where a word goes on.
    auto result = loadText(songXml(
        {"<lyric><syllabic>single</syllabic><text>Ah</text><extend/></lyric>", "",
         "<lyric><syllabic>begin</syllabic><text>a</text></lyric>", "", "",
         "<lyric><syllabic>end</syllabic><text>men</text></lyric>", "",
         "<lyric><syllabic>begin</syllabic><text>cut</text></lyric>", ""}));
    EXPECT_TRUE(result.warnings.empty());
    EXPECT_EQ(verse(result, 0), "Ah_ a-__men * cut-");

    // Names of verses, two words on a note, and no "syllabic"
    result = loadText(songXml(
        {"<lyric number='part1verse2'><text>two</text></lyric>"
         "<lyric number='part1verse1'><text>o</text><elision> </elision><text>ne</text></lyric>"
         "<lyric number='chorus'><text>three</text></lyric>"}));
    EXPECT_EQ(verse(result, 0), "o~ne");
    EXPECT_EQ(verse(result, 1), "two");
    EXPECT_EQ(verse(result, 2), "three");

    std::string many;
    for (int i = 1; i <= 10; ++i)
        many += "<lyric number='" + std::to_string(i) + "'><text>x</text></lyric>";
    result = loadText(songXml({many}));
    EXPECT_EQ(result.warnings.size(), 1u);
    EXPECT_EQ(result.score.voices[0].events[0].lyrics.size(), 9u);
}
