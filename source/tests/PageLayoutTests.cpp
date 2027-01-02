/// @file
/// @brief Tests for the distribution of a score over pages.

#include "core/Lyrics.h"
#include "core/Editor.h"
#include "layout/PageLayout.h"

#include <gtest/gtest.h>

#include <cmath>
#include <map>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

/// @brief Creates a score of a given length.
/// @param notes  Number of notes in each voice.
/// @param voices Number of voices.
/// @param paper  The paper.
/// @return The score.
static Score scoreWith(int notes, int voices = 1, PaperSize paper = {})
{
    Editor editor;
    editor.setPaper(paper);
    for (int v = 0; v < voices; ++v)
    {
        if (v > 0)
            editor.addVoice();
        for (int i = 0; i < notes; ++i)
            editor.pressKey(60 + i % 12);
    }
    return editor.score();
}

/// @brief Checks what has to be true of any score that fits on its paper.
/// @param pages The pages.
static void checkPages(const PageLayout& pages)
{
    const auto& systems = pages.music().systems();
    const double margin = PageLayout::kMargin / pages.scale();
    const double right = pages.width() / pages.scale() - margin;
    const double bottom = pages.height() / pages.scale() - margin;

    std::size_t next = 0; // every system is on one page, in order
    for (std::size_t page = 0; page < pages.pageCount(); ++page)
    {
        EXPECT_EQ(pages.firstSystem(page), next);
        EXPECT_GT(pages.endSystem(page), next);
        for (; next < pages.endSystem(page); ++next)
        {
            EXPECT_EQ(pages.pageOf(next), page);
            const ScoreLayout::System& system = systems[next];
            const auto topLeft = pages.toPage(page, {ScoreLayout::kMargin, system.top});
            const auto bottomRight = pages.toPage(page, {system.right, system.bottom});
            EXPECT_NEAR(topLeft.m_x, margin, 1e-6);
            EXPECT_GT(topLeft.m_y, margin - 1e-6);
            EXPECT_LT(bottomRight.m_x, right + 1e-6);
            EXPECT_LT(bottomRight.m_y, bottom + 1e-6);

            const auto back = pages.toMusic(page, bottomRight);
            EXPECT_NEAR(back.m_x, system.right, 1e-6);
            EXPECT_NEAR(back.m_y, system.bottom, 1e-6);
        }
        const auto first = pages.toPage(page, {0, systems[pages.firstSystem(page)].top});
        EXPECT_NEAR(first.m_y, margin, 1e-6);
    }
    EXPECT_EQ(next, systems.size());
}

TEST(PageLayoutTest, SinglePage)
{
    const PageLayout empty{Score{}};
    EXPECT_EQ(empty.pageCount(), 1u);
    EXPECT_NEAR(empty.width(), 595.28, 0.01);
    EXPECT_NEAR(empty.height(), 841.89, 0.01);
    EXPECT_NEAR(empty.scale(), 0.5, 1e-6);
    checkPages(empty);
    checkPages(PageLayout(scoreWith(12)));
}

TEST(PageLayoutTest, SeveralPages)
{
    const PageLayout portrait(scoreWith(800));
    EXPECT_GT(portrait.pageCount(), 2u);
    checkPages(portrait);

    const PageLayout landscape(scoreWith(800, 1, {2970, 2100}));
    EXPECT_GT(landscape.width(), landscape.height());
    EXPECT_LT(landscape.music().systems().size(), portrait.music().systems().size());
    checkPages(landscape);

    checkPages(PageLayout(scoreWith(200, 4)));
}

TEST(PageLayoutTest, TooHigh)
{
    // Four staves do not fit on this one at the usual size.
    const PageLayout pages(scoreWith(100, 4, {2970, 1000}));
    EXPECT_LT(pages.scale(), 0.5);
    EXPECT_EQ(pages.pageCount(), pages.music().systems().size());
    checkPages(pages);
}

/// @brief Checks that editing and printing use the same line and page breaks.
///
/// Editing may only add an empty bar at the end, possibly on a line or page of its own.
/// @param score The score.
static void checkSameBreaks(const Score& score)
{
    const PageLayout print(score, ScoreLayout::Purpose::Print);
    const PageLayout editing(score, ScoreLayout::Purpose::Editing);
    checkPages(editing);
    EXPECT_NEAR(print.scale(), editing.scale(), 1e-6);
    const auto& printed = print.music().systems();
    const auto& edited = editing.music().systems();
    EXPECT_TRUE(edited.size() == printed.size() || edited.size() == printed.size() + 1);
    if (edited.size() < printed.size())
        return;

    std::size_t printedBars = 0, editedBars = 0;
    for (const ScoreLayout::System& system : edited)
        editedBars += system.barlines.size();
    for (std::size_t s = 0; s < printed.size(); ++s)
    {
        const ScoreLayout::System& a = printed[s];
        const ScoreLayout::System& b = edited[s];
        printedBars += a.barlines.size();
        EXPECT_EQ(print.pageOf(s), editing.pageOf(s));
        EXPECT_EQ(a.firstMeasure, b.firstMeasure);
        EXPECT_NEAR(a.top, b.top, 1e-6);
        EXPECT_NEAR(a.bottom, b.bottom, 1e-6);
        EXPECT_LE(a.barlines.size(), b.barlines.size());
        for (std::size_t i = 0; i < a.barlines.size() && i < b.barlines.size(); ++i)
            EXPECT_NEAR(a.barlines[i], b.barlines[i], 1e-6);
        EXPECT_EQ(a.parts.size(), b.parts.size());
        for (std::size_t i = 0; i < a.parts.size() && i < b.parts.size(); ++i)
        {
            EXPECT_NEAR(a.parts[i].x, b.parts[i].x, 1e-6);
            EXPECT_NEAR(a.parts[i].end, b.parts[i].end, 1e-6);
        }
    }
    EXPECT_TRUE(editedBars == printedBars || editedBars == printedBars + 1);
}

TEST(PageLayoutTest, ManyVoices)
{
    const Score score = scoreWith(60, kMaxVoices);
    for (const PaperSize paper : {PaperSize{2100, 2970}, {2970, 2100}, {8410, 11890}})
    {
        SCOPED_TRACE(testing::Message() << paper.width << " x " << paper.height);
        Score onPaper = score;
        onPaper.paper = paper;
        const PageLayout pages(onPaper);
        EXPECT_EQ(pages.music().systems().front().staffBottoms.size(), kMaxVoices);
        checkPages(pages); // even the smallest one has room for all staves
        EXPECT_EQ(pages.staffHeight() < PageLayout::kReadableStaff, paper.height < 5000);
        checkSameBreaks(onPaper);
    }
    // A usual score is not called hard to read.
    EXPECT_GT(PageLayout(scoreWith(60, 4)).staffHeight(), PageLayout::kReadableStaff);
}

TEST(PageLayoutTest, Upbeat)
{
    Score score = scoreWith(200);
    const auto firstBar = [&] {
        const PageLayout pages(score);
        checkPages(pages);
        checkSameBreaks(score);
        const ScoreLayout::System& system = pages.music().systems().front();
        return system.barlines[0] - system.contentLeft;
    };
    const double whole = firstBar();
    score.upbeat = 48;
    EXPECT_LT(firstBar(), 0.5 * whole); // only as wide as its note needs

    // Every note is at its own time.
    const PageLayout pages(score);
    int time = 0;
    for (const ScoreLayout::System& system : pages.music().systems())
        for (const ScoreLayout::PlacedPart& placed : system.parts)
        {
            EXPECT_EQ(placed.time, time);
            time += placed.part.value.ticks();
        }
    EXPECT_EQ(time, 200 * 48);

    // Also without any notes
    Score empty;
    empty.upbeat = 24;
    checkPages(PageLayout(empty));
    checkSameBreaks(empty);
}

TEST(PageLayoutTest, KeySignature)
{
    // The sharps or flats need the same room at the start of every line.
    const auto firstNotes = [](int fifths) {
        Score score = scoreWith(60);
        score.key.fifths = fifths;
        checkSameBreaks(score);
        const PageLayout pages(score);
        checkPages(pages);
        const auto& systems = pages.music().systems();
        EXPECT_GE(systems.size(), 2u);
        return std::pair(systems[0].parts[0].x - systems[0].left,
                         systems[1].parts[0].x - systems[1].left);
    };
    const auto none = firstNotes(0), two = firstNotes(2), seven = firstNotes(7);
    EXPECT_GT(two.first, none.first);
    EXPECT_GT(seven.first, two.first);
    EXPECT_GT(two.second, none.second);
    EXPECT_GT(seven.second, two.second);
    EXPECT_NEAR(firstNotes(-7).second, seven.second, 5);
}

TEST(PageLayoutTest, VoiceNames)
{
    Score score = scoreWith(100, 2);
    /// @brief Finds how far all lines are moved to the right.
    const auto indent = [&] {
        const PageLayout pages(score);
        checkPages(pages);
        checkSameBreaks(score);
        const auto& systems = pages.music().systems();
        EXPECT_GT(systems.size(), 1u);
        for (const ScoreLayout::System& system : systems)
        {
            EXPECT_EQ(system.left, systems.front().left);
            EXPECT_GT(system.contentLeft, system.left);
            EXPECT_GT(system.parts.front().x, system.contentLeft);
        }
        return systems.front().left - ScoreLayout::kMargin;
    };
    EXPECT_EQ(indent(), 0); // no room without names

    score.voices[1].entry.name = "Violin I";
    const double usual = indent();
    EXPECT_GT(usual, 5 * ScoreLayout::kSpace);
    score.voices[0].entry.name = "Vl."; // the longest one counts
    EXPECT_EQ(indent(), usual);

    // The number of characters counts, not that of bytes.
    score.voices[1].entry.name = "Fl\xc3\xb6te II";
    EXPECT_EQ(indent(), usual);

    // A very long name leaves enough space for the music, even on small paper.
    score.voices[1].entry.name = std::string(300, 'x');
    for (const PaperSize paper : {PaperSize{}, {PaperSize::kMin, 2970}})
    {
        score.paper = paper;
        const PageLayout pages(score);
        const ScoreLayout::System& system = pages.music().systems().front();
        EXPECT_LT(system.left, 0.4 * pages.width() / pages.scale());
        checkPages(pages);
    }
}

TEST(PageLayoutTest, HiddenVoices)
{
    Score score = scoreWith(100, 8);
    const PageLayout all(score);
    EXPECT_EQ(all.music().voices().size(), 8u);
    for (std::size_t v = 0; v < 8; ++v)
        score.voices[v].entry.isShown = v == 2 || v == 5;
    score.voices[5].events.resize(3); // the sheet still goes on until the end
    score.voices[5].clef = Clef::Bass;
    score.tempos[192] = 90;

    const PageLayout some(score);
    const ScoreLayout& music = some.music();
    checkPages(some);
    checkSameBreaks(score);
    EXPECT_EQ(music.voices(), (std::vector<int>{2, 5}));
    EXPECT_EQ(music.staffOf(2), 0);
    EXPECT_EQ(music.staffOf(5), 1);
    EXPECT_EQ(music.score().voices[1].clef, Clef::Bass);
    EXPECT_EQ(music.score().tempos, score.tempos);
    EXPECT_EQ(music.score().heading.subtitle, "Voice 3, Voice 6");
    EXPECT_LT(some.pageCount(), all.pageCount());
    for (const ScoreLayout::System& system : music.systems())
        EXPECT_EQ(system.staffBottoms.size(), 2u);
}

TEST(PageLayoutTest, PartsWithinFrame)
{
    const PageLayout pages(scoreWith(4, 2));
    const ScoreLayout& music = pages.music();
    const ScoreLayout::System& system = music.systems().front();
    const double upper = system.staffBottoms[0] - 2 * ScoreLayout::kSpace; // middle of the staff
    const double lower = system.staffBottoms[1] - 2 * ScoreLayout::kSpace;
    /// @brief Finds the voice and event of all parts in a frame, given by two corners.
    const auto within = [&](double left, double top, double right, double bottom) {
        std::vector<std::pair<int, std::size_t>> found;
        for (const std::size_t i : music.partsWithin(system, {left, top, right - left,
                                                              bottom - top}))
            found.emplace_back(system.parts[i].part.voice, system.parts[i].part.event);
        return found;
    };
    using Found = std::vector<std::pair<int, std::size_t>>;
    const auto xOf = [&](std::size_t event) {
        for (const ScoreLayout::PlacedPart& placed : system.parts)
            if (placed.part.event == event)
                return placed.x;
        return 0.0;
    };
    EXPECT_EQ(within(xOf(1) - 1, upper, xOf(2) + 1, upper + 1), (Found{{0, 1}, {0, 2}}));
    EXPECT_EQ(within(xOf(1) - 1, upper, xOf(1) + 1, lower), (Found{{0, 1}, {1, 1}}));
    EXPECT_EQ(within(xOf(1) + 1, upper, xOf(2) - 1, lower), Found{}); // between the notes
    // The first note of the bass voice is above its staff.
    const double high = music.yOf(system, 1, Pitch::fromMidi(60, false).step);
    ASSERT_LT(high, lower - 2 * ScoreLayout::kSpace);
    EXPECT_EQ(within(xOf(0) - 1, high - 1, xOf(0) + 1, high + 1), (Found{{1, 0}}));
}

TEST(PageLayoutTest, SlursStayClear)
{
    // Steps, leaps, flags, beams, accidentals and rests, in both clefs and over several lines
    Editor editor;
    for (const int voice : {0, 1})
    {
        if (voice > 0)
            editor.addVoice();
        for (int i = 0; i < 90; ++i)
        {
            editor.setInput({{i % 5 == 0 ? 2 : i % 3 == 0 ? 4 : 8, false}, false, false});
            if (i % 11 == 7)
                editor.insertRest();
            else
                editor.pressKey((voice == 0 ? 72 : 50) + (i * 7) % 23 - 11);
        }
    }
    for (const int voice : {0, 1})
        for (std::size_t i = 0; i + 8 < 90; i += 3 + i % 6)
        {
            const std::size_t last = i + 3 + i % 6;
            editor.selectEvent(voice, i);
            editor.extendSelection(voice, last);
            editor.toggleSlur();
        }
    const PageLayout pages(editor.score());
    checkPages(pages);
    checkSameBreaks(editor.score());
    const ScoreLayout& music = pages.music();
    ASSERT_GT(music.systems().size(), 3u);
    std::size_t count = 0;
    std::vector<double> openSides(2); // of slurs that go on in the next line, by voice
    for (const ScoreLayout::System& system : music.systems())
        for (const ScoreLayout::PlacedSlur& slur : system.slurs)
        {
            ++count;
            const double side = slur.arch < 0 ? -1 : 1;
            double& openSide = openSides[static_cast<std::size_t>(slur.voice)];
            if (slur.left == system.contentLeft)
            {
                EXPECT_EQ(side, openSide); // does not change on the way
            }
            openSide = slur.right == system.right ? side : 0;
            EXPECT_GE(slur.left, system.contentLeft);
            EXPECT_LE(slur.right, system.right);
            ASSERT_LT(slur.left, slur.right);
            for (const ScoreLayout::PlacedPart& placed : system.parts)
            {
                if (placed.part.voice != slur.voice || placed.x <= slur.left
                    || placed.x >= slur.right)
                    continue;
                const double curve = slur.yAt(placed.x);
                for (const Pitch& pitch :
                     music.score().voices[static_cast<std::size_t>(slur.voice)]
                         .events[placed.part.event].pitches)
                {
                    const double y = music.yOf(system, slur.voice, pitch.step)
                                     - system.staffBottoms[static_cast<std::size_t>(slur.voice)];
                    EXPECT_GT(side * (curve - y), 0.5 * ScoreLayout::kSpace);
                }
                if (placed.beamedTip)
                {
                    EXPECT_GT(side * (curve - *placed.beamedTip), 0);
                }
            }
            // Within the space of the system
            const double staff = system.staffBottoms[static_cast<std::size_t>(slur.voice)];
            for (const double x : {slur.left, (slur.left + slur.right) / 2, slur.right})
            {
                EXPECT_GT(staff + slur.yAt(x), system.top);
                EXPECT_LT(staff + slur.yAt(x), system.bottom);
            }
        }
    // Those that go on in the next line have two parts.
    EXPECT_GT(count, slursOf(editor.score().voices[0].events).size()
                         + slursOf(editor.score().voices[1].events).size());
}

TEST(PageLayoutTest, FermatasAndTexts)
{
    // On high and low notes, beams, rests and under slurs, next to signs and tempo marks
    Editor editor;
    for (const int voice : {0, 1})
    {
        if (voice > 0)
            editor.addVoice();
        for (int i = 0; i < 80; ++i)
        {
            editor.setInput({{i % 5 == 0 ? 2 : 8, false}, false, false});
            if (i % 11 == 7)
                editor.insertRest();
            else
                editor.pressKey((voice == 0 ? 72 : 50) + (i * 7) % 23 - 11);
        }
        for (std::size_t i = 0; i < 80; i += 3)
        {
            editor.selectEvent(voice, i);
            if (i % 2 == 0)
                editor.toggleFermata();
            editor.setText(i % 4 == 0 ? "a rather long text" : "text");
        }
        editor.selectEvent(voice, 20);
        editor.extendSelection(voice, 30);
        editor.toggleSlur();
    }
    editor.selectEvent(0, 12);
    editor.setTempo(90);
    const int measure = editor.currentMeasure();
    for (const Mark mark : kMarks)
    {
        editor.toggleMark(mark);
        editor.selectMark({measure, mark});
        editor.setText("text of a sign");
    }
    const PageLayout pages(editor.score());
    checkPages(pages);
    checkSameBreaks(editor.score());

    const ScoreLayout& music = pages.music();
    std::size_t fermatas = 0, texts = 0, signs = 0;
    for (const ScoreLayout::System& system : music.systems())
    {
        fermatas += system.fermatas.size();
        texts += system.texts.size();
        signs += system.signs.size();
        for (const ScoreLayout::PlacedFermata& fermata : system.fermatas)
        {
            const double staff = system.staffBottoms[static_cast<std::size_t>(fermata.voice)];
            EXPECT_LT(fermata.y, -4 * ScoreLayout::kSpace); // above the staff
            const auto found = music.elementAt(system, {fermata.x, staff + fermata.y - 1});
            ASSERT_TRUE(found);
            EXPECT_EQ(found->voice, fermata.voice);
            EXPECT_EQ(found->event, fermata.event);
        }
        for (const ScoreLayout::PlacedText& text : system.texts)
        {
            const bool isOfSign = text.voice < 0;
            const double staff =
                isOfSign ? system.markY : system.staffBottoms[static_cast<std::size_t>(text.voice)];
            const double y = staff + text.y;
            EXPECT_GE(text.left, system.contentLeft - 1e-6);
            EXPECT_LE(text.left + text.width, system.right + 1e-6);
            EXPECT_GT(y, system.top);
            const auto found = music.elementAt(system, {text.left + text.width / 2, y});
            ASSERT_TRUE(found); // and not another one in front of it
            EXPECT_EQ(found->voice, text.voice);
            EXPECT_EQ(found->event, text.event);
            EXPECT_EQ(found->mark, text.mark);
            if (isOfSign)
                continue;
            for (const ScoreLayout::PlacedPart& placed : system.parts)
            {
                if (placed.part.voice != text.voice || placed.x < text.left
                    || placed.x > text.left + text.width)
                    continue;
                const auto& events =
                    music.score().voices[static_cast<std::size_t>(text.voice)].events;
                for (const Pitch& pitch : events[placed.part.event].pitches)
                    EXPECT_LT(y + ScoreLayout::kSpace,
                              music.yOf(system, text.voice, pitch.step));
                if (placed.beamedTip && placed.stemUp)
                {
                    EXPECT_LT(text.y + ScoreLayout::kSpace, *placed.beamedTip);
                }
            }
        }
        for (const ScoreLayout::PlacedSign& sign : system.signs)
        {
            const auto found =
                music.elementAt(system, {(sign.left + sign.right) / 2, system.markY});
            ASSERT_TRUE(found);
            EXPECT_LT(found->voice, 0);
            EXPECT_EQ(found->mark, sign.place);
        }
    }
    EXPECT_EQ(fermatas, 28u);
    EXPECT_EQ(texts, 54u + std::size(kMarks));
    EXPECT_EQ(signs, std::size(kMarks));
}

TEST(PageLayoutTest, JoinedRests)
{
    // Voice 1 plays all the time; voice 2 rests in bars 2 to 9 and stops after bar 10.
    constexpr NoteValue whole{1, false};
    const Event note{{Pitch{28, 0}}, whole};
    const Event rest{{}, whole};
    Score score;
    score.voices.resize(2);
    score.voices[0].events.assign(14, note);
    score.voices[1].events.assign(10, rest);
    score.voices[1].events.front() = score.voices[1].events.back() = note;

    /// @brief Lists the number of bars for each joined rest.
    const auto joined = [&] {
        checkPages(PageLayout(score));
        checkSameBreaks(score);
        std::vector<std::size_t> result;
        std::size_t bars = 0;
        const PageLayout pages(score);
        for (const ScoreLayout::System& system : pages.music().systems())
        {
            bars += system.barlines.size();
            for (const ScoreLayout::JoinedRest& joinedRest : system.joinedRests)
                result.push_back(joinedRest.bars);
        }
        EXPECT_EQ(bars, 14u); // however they are written
        return result;
    };
    using Bars = std::vector<std::size_t>;
    EXPECT_EQ(joined(), Bars{}); // only in the sheet for a part of the voices
    score.voices[0].entry.isShown = false;
    EXPECT_EQ(joined(), (Bars{8, 4}));

    // The cursor and the mouse find each of the bars.
    const PageLayout pages(score, ScoreLayout::Purpose::Editing);
    const ScoreLayout& music = pages.music();
    const ScoreLayout::System& system = music.systems().front();
    ASSERT_GE(system.barlines.size(), 9u);
    EXPECT_EQ(system.barlines[1], system.barlines[8]);
    for (std::size_t bar = 0; bar < 9; ++bar)
    {
        EXPECT_EQ(music.barAt(system, music.leftOf(system, bar) + 1), bar);
        EXPECT_EQ(system.parts[bar].part.event, bar);
        EXPECT_EQ(system.parts[bar].isJoined, bar > 0);
        EXPECT_GT(system.parts[bar].x, music.leftOf(system, bar));
        EXPECT_LE(system.parts[bar].end, music.leftOf(system, bar + 1) + 1e-6);
    }

    score.tempos = {{3 * 192, 80}, {5 * 192 + 48, 90}}; // starts another one; within a bar
    EXPECT_EQ(joined(), (Bars{2, 2, 3, 4}));
    score.tempos.clear();
    score.marks[6] = {Mark::Segno};
    EXPECT_EQ(joined(), (Bars{5, 2, 4}));
    score.marks.clear();
    score.voices[1].events[3].dynamic = Dynamic::PP;
    EXPECT_EQ(joined(), (Bars{2, 5, 4}));
    score.voices[1].events[3].dynamic = Dynamic::None;
    score.voices[1].events[3].text = "text";
    EXPECT_EQ(joined(), (Bars{2, 5, 4}));
    score.joinsRests = false;
    EXPECT_EQ(joined(), Bars{});
}

TEST(PageLayoutTest, Repeats)
{
    Score score = scoreWith(16, 2);
    const PageLayout plain(score);
    score.marks = {{0, {Mark::RepeatEnd}}, {1, {Mark::RepeatStart, Mark::RepeatEnd}}};
    checkPages(PageLayout(score));
    checkSameBreaks(score);

    const PageLayout pages(score);
    const ScoreLayout& music = pages.music();
    const ScoreLayout::System& system = music.systems().front();
    ASSERT_GE(system.barlines.size(), 2u);
    ASSERT_EQ(system.repeats.size(), 3u);
    EXPECT_TRUE(system.signs.empty()); // nothing above the staves, which stay where they were
    EXPECT_EQ(system.staffBottoms, plain.music().systems().front().staffBottoms);
    EXPECT_EQ(system.repeats[0].right, system.barlines[0]);
    EXPECT_EQ(system.repeats[1].left, system.barlines[0]);
    EXPECT_EQ(system.repeats[2].right, system.barlines[1]);
    for (const ScoreLayout::PlacedSign& repeat : system.repeats)
    {
        // Clear of the notes, and found by the mouse in each staff
        for (const ScoreLayout::PlacedPart& placed : system.parts)
            EXPECT_TRUE(placed.x + 0.6 * ScoreLayout::kSpace < repeat.left
                        || placed.x - 0.6 * ScoreLayout::kSpace > repeat.right);
        for (const double staffBottom : system.staffBottoms)
        {
            const auto element = music.elementAt(
                system, {(repeat.left + repeat.right) / 2, staffBottom - 2 * ScoreLayout::kSpace});
            ASSERT_TRUE(element);
            EXPECT_LT(element->voice, 0);
            EXPECT_EQ(element->mark, repeat.place);
        }
    }
}

TEST(PageLayoutTest, Endings)
{
    // The first ending goes on in the second line.
    Score score = scoreWith(80, 2);
    const int bars = static_cast<int>(PageLayout(score).music().systems()[0].barlines.size());
    for (int m = 1; m <= bars; ++m)
        score.marks[m] = {Mark::FirstEnding};
    score.marks[bars].insert(Mark::RepeatEnd);
    score.marks[bars + 1] = {Mark::SecondEnding};
    checkPages(PageLayout(score));
    checkSameBreaks(score);

    const PageLayout pages(score);
    const ScoreLayout& music = pages.music();
    std::vector<ScoreLayout::PlacedEnding> pieces;
    for (const ScoreLayout::System& system : music.systems())
        for (const ScoreLayout::PlacedEnding& ending : system.endings)
        {
            pieces.push_back(ending);
            EXPECT_GT(ending.right, ending.left);
            EXPECT_GT(system.endingY, system.top);
            EXPECT_LT(system.endingY, system.staffBottoms[0] - 6 * ScoreLayout::kSpace);
            const auto element = music.elementAt(
                system, {(ending.left + ending.right) / 2, system.endingY + 1});
            ASSERT_TRUE(element);
            EXPECT_EQ(element->mark, ending.place);
        }
    ASSERT_EQ(pieces.size(), 3u);
    const MarkPlace first{1, Mark::FirstEnding};
    EXPECT_EQ(pieces[0].place, first);
    EXPECT_EQ(pieces[1].place, first);
    EXPECT_TRUE(pieces[0].starts && !pieces[0].closes);
    EXPECT_TRUE(!pieces[1].starts && pieces[1].closes);
    EXPECT_TRUE(pieces[2].starts && !pieces[2].closes); // the second one stays open
    EXPECT_LT(pieces[1].right, pieces[2].left);
}

TEST(PageLayoutTest, EditingMatchesPrint)
{
    // Bars of different widths, so that the last line is sometimes almost full.
    bool ownLine = false, ownPage = false;
    Editor editor;
    for (int bar = 0; bar < 250; ++bar)
    {
        SCOPED_TRACE(testing::Message() << "bar " << bar);
        const int denominator = 1 << (bar * 7 % 5);
        editor.setInput({{denominator, false}});
        for (int i = 0; i < denominator; ++i)
            editor.pressKey(60 + (bar + i) % 12);
        const Score& score = editor.score();
        checkSameBreaks(score);
        const PageLayout print(score);
        const PageLayout editing(score, ScoreLayout::Purpose::Editing);
        ownLine = ownLine || editing.music().systems().size() > print.music().systems().size();
        ownPage = ownPage || editing.pageCount() > print.pageCount();
    }
    EXPECT_TRUE(ownLine);
    EXPECT_TRUE(ownPage);

    for (int notes = 0; notes <= 60; ++notes)
    {
        SCOPED_TRACE(testing::Message() << notes << " notes");
        checkSameBreaks(scoreWith(notes, 4));
        checkSameBreaks(scoreWith(notes, 2, {2970, 2100}));
        checkSameBreaks(scoreWith(notes, 4, {2970, 1000}));
        Score score = scoreWith(notes);
        score.heading.title = "Title";
        checkSameBreaks(score);
        score.marks[notes / 4].insert(Mark::Segno); // on the empty bar, if there is one
        checkSameBreaks(score);
        score.tempos[notes / 4 * 192] = 90;
        checkSameBreaks(score);
    }
}

TEST(PageLayoutTest, Triplets)
{
    // Groups of three with a beam, with a rest instead, and of quarter notes
    Editor editor;
    for (int i = 0; i < 90; ++i)
    {
        const int denominator = i % 9 >= 6 ? 4 : 8;
        editor.setInput({{denominator, false, denominator}, false, false, true});
        if (i % 9 == 4)
            editor.insertRest();
        else
            editor.pressKey(48 + (i * 7) % 40);
    }
    editor.selectEvent(0, 0);
    editor.extendSelection(0, 40);
    editor.toggleSlur();
    for (std::size_t i = 0; i < 90; i += 4)
    {
        editor.selectEvent(0, i);
        editor.toggleFermata();
    }
    const PageLayout pages(editor.score());
    checkPages(pages);
    checkSameBreaks(editor.score());

    constexpr double sp = ScoreLayout::kSpace;
    std::size_t beams = 0;
    std::size_t brackets = 0;
    for (const ScoreLayout::System& system : pages.music().systems())
        for (const ScoreLayout::PlacedTriplet& triplet : system.triplets)
        {
            ++(triplet.hasBracket ? brackets : beams);
            const double y = system.staffBottoms[0] + triplet.y;
            EXPECT_GT(y, system.top);
            EXPECT_LT(y, system.bottom);
            EXPECT_LT(triplet.left, triplet.right);
            // Brackets are outside of the staff.
            EXPECT_TRUE(!triplet.hasBracket
                        || (triplet.isAbove ? triplet.y < -4 * sp : triplet.y > 0));
            const double middle = (triplet.left + triplet.right) / 2;
            for (const ScoreLayout::PlacedFermata& fermata : system.fermatas)
            {
                const bool isOver = triplet.isAbove && fermata.x > triplet.left
                                    && fermata.x < triplet.right;
                EXPECT_TRUE(!isOver || fermata.y < triplet.y);
            }
            for (const ScoreLayout::PlacedSlur& slur : system.slurs)
            {
                const bool isOver = (slur.arch < 0) == triplet.isAbove && middle > slur.left
                                    && middle < slur.right;
                EXPECT_TRUE(!isOver
                            || (triplet.isAbove ? slur.yAt(middle) < triplet.y
                                                : slur.yAt(middle) > triplet.y));
            }
        }
    // Triplets divided by a barline would have two brackets, but here all fit into their bars.
    EXPECT_EQ(beams, 10u);
    EXPECT_EQ(brackets, 20u);
}

TEST(PageLayoutTest, BarNumbers)
{
    Score score = scoreWith(400);
    for (const int upbeat : {0, 48})
    {
        score.upbeat = upbeat;
        const PageLayout pages(score);
        const auto& systems = pages.music().systems();
        ASSERT_GT(systems.size(), 3u);
        EXPECT_FALSE(systems[0].barNumber);
        for (std::size_t i = 1; i < systems.size(); ++i)
        {
            // The upbeat itself has no number.
            const int before = static_cast<int>(systems[i].firstMeasure);
            EXPECT_EQ(systems[i].barNumber, upbeat > 0 ? before : before + 1);
            // There is room for it above the staff.
            EXPECT_GT(systems[i].staffBottoms[0] - 7 * ScoreLayout::kSpace, systems[i].top - 1e-6);
        }
    }
}

TEST(PageLayoutTest, Instruments)
{
    using Instruments = std::vector<Instrument>;
    const auto scoreOf = [](const std::vector<std::string>& names) {
        Score score;
        score.voices.clear();
        for (const std::string& name : names)
        {
            score.voices.push_back({});
            score.voices.back().entry.name = name;
        }
        return score;
    };
    const auto of = [](const Score& score) {
        return ScoreLayout(score, 1000, ScoreLayout::Purpose::Print).instruments();
    };
    EXPECT_EQ(of(scoreOf({""})), (Instruments{{0, 0}}));
    EXPECT_EQ(of(scoreOf({"", ""})), (Instruments{{0, 1}})); // probably a piano
    EXPECT_EQ(of(scoreOf({"", "", ""})), (Instruments{{0, 0}, {1, 1}, {2, 2}}));
    EXPECT_EQ(of(scoreOf({"Piano", ""})), (Instruments{{0, 1}}));
    EXPECT_EQ(of(scoreOf({"Violin", "Cello"})), (Instruments{{0, 0}, {1, 1}}));
    EXPECT_EQ(of(scoreOf({"", "Violin", "Piano", ""})), (Instruments{{0, 0}, {1, 1}, {2, 3}}));

    // The left hand does not become a part of the violin when the right one is hidden.
    Score score = scoreOf({"Violin", "Piano", ""});
    score.voices[1].entry.isShown = false;
    EXPECT_EQ(of(score), (Instruments{{0, 0}, {1, 1}}));
    score.voices[0].entry.isShown = false;
    score.voices[1].entry.isShown = true;
    EXPECT_EQ(of(score), (Instruments{{0, 1}}));
}

TEST(PageLayoutTest, MomentsOfPlayback)
{
    // Quarter notes above a half note and a rest
    Score score = scoreWith(100);
    score.voices.push_back({Clef::Bass, {{{Pitch{14, 0}}, {2, false}}, {{}, {2, false}}}});
    const PageLayout pages(score);
    const ScoreLayout& music = pages.music();
    ASSERT_GT(music.systems().size(), 1u);

    const auto first = music.momentAt(0);
    ASSERT_TRUE(first);
    EXPECT_EQ(first->system, 0u);
    EXPECT_EQ(music.momentAt(47), first);
    const auto second = music.momentAt(48);
    ASSERT_TRUE(second);
    EXPECT_GT(second->x, first->x);
    EXPECT_EQ(music.momentAt(-1), std::nullopt);
    EXPECT_EQ(music.momentAt(1000000)->system, music.systems().size() - 1);

    // Always at a note, and never backwards
    ScoreLayout::Moment last = *first;
    for (int time = 0; time < 100 * 48; time += 48)
    {
        const auto moment = music.momentAt(time);
        ASSERT_TRUE(moment);
        EXPECT_TRUE(moment->system > last.system || time == 0 || moment->x > last.x) << time;
        last = *moment;
    }
    EXPECT_FALSE(PageLayout{Score{}}.music().momentAt(-1));
}

/// @brief Arranges two voices on one staff.
/// @param upper Events of the upper voice.
/// @param lower Events of the lower voice.
/// @return The layout.
static ScoreLayout sharedLayout(const std::vector<Event>& upper, const std::vector<Event>& lower)
{
    Score score;
    score.voices = {{Clef::Treble, upper}, {Clef::Treble, lower}};
    score.voices[1].entry.sharesStaff = true;
    return {score, 1000, ScoreLayout::Purpose::Print};
}

TEST(SharedStaffLayoutTest, StemsAndHeads)
{
    const auto note = [](int step, int denominator = 4) {
        return Event{{Pitch{step, 0}}, {denominator, false}};
    };
    const auto firstTwo = [&](const Event& upper, const Event& lower) {
        const ScoreLayout layout = sharedLayout({upper}, {lower});
        const auto& parts = layout.systems()[0].parts;
        return std::pair(parts[0], parts[1]);
    };
    // Far apart: the stems differ, whatever the pitches are.
    auto [upper, lower] = firstTwo(note(38), note(32));
    EXPECT_TRUE(upper.stemUp);
    EXPECT_FALSE(lower.stemUp);
    EXPECT_DOUBLE_EQ(upper.x, lower.x);
    // A second, and crossing voices
    std::tie(upper, lower) = firstTwo(note(33), note(32));
    EXPECT_GT(lower.x, upper.x + ScoreLayout::kSpace);
    std::tie(upper, lower) = firstTwo(note(30), note(34));
    EXPECT_GT(lower.x, upper.x + ScoreLayout::kSpace);
    // The same note shares its head, unless one is open and the other one filled.
    std::tie(upper, lower) = firstTwo(note(33), note(33, 8));
    EXPECT_DOUBLE_EQ(upper.x, lower.x);
    EXPECT_TRUE(lower.sharesHead);
    std::tie(upper, lower) = firstTwo(note(33, 2), note(33));
    EXPECT_GT(lower.x, upper.x + ScoreLayout::kSpace);
    // Rests keep clear of the other voice.
    std::tie(upper, lower) = firstTwo(note(40), Event{{}, {4, false}});
    EXPECT_TRUE(lower.part.isHidden);
    EXPECT_LT(lower.restShift, 0);
    const ScoreLayout layout =
        sharedLayout({Event{{}, {4, false}}, note(38)}, {note(38), note(30)});
    EXPECT_GE(layout.systems()[0].parts[0].restShift, 8);
}

TEST(SharedStaffLayoutTest, OneStaff)
{
    const auto note = [](int step, int denominator) {
        return Event{{Pitch{step, 0}}, {denominator, false}};
    };
    const ScoreLayout layout =
        sharedLayout({note(37, 2), note(36, 2)}, {note(30, 4), note(30, 4), note(29, 2)});
    const ScoreLayout::System& system = layout.systems()[0];
    ASSERT_EQ(system.staffBottoms.size(), 2u);
    EXPECT_DOUBLE_EQ(system.staffBottoms[0], system.staffBottoms[1]);
    EXPECT_FALSE(layout.startsStaff(1));

    // A click on a note finds its voice; elsewhere the preferred one stays.
    const ScoreLayout::PlacedPart& high = system.parts[0];
    const ScoreLayout::PlacedPart& low = system.parts[1];
    for (const int preferred : {0, 1})
    {
        EXPECT_EQ(layout.voiceAt(system, 0, {high.x, layout.yOf(system, 0, 37)}, preferred), 0);
        EXPECT_EQ(layout.voiceAt(system, 0, {low.x, layout.yOf(system, 1, 30)}, preferred), 1);
        EXPECT_EQ(layout.voiceAt(system, 0, {system.right - 1, system.staffBottoms[0]}, preferred),
                  preferred);
    }
}

TEST(ArticulationLayoutTest, ClearOfNotesAndLines)
{
    constexpr double space = ScoreLayout::kSpace;
    for (int step = 24; step <= 44; ++step)
        for (const Articulation articulation : kArticulations)
        {
            Event event{{Pitch{step, 0}}, {4, false}};
            event.articulations = {articulation};
            Score score;
            score.voices[0].events = {event};
            const ScoreLayout layout(score, 1000, ScoreLayout::Purpose::Print);
            const ScoreLayout::System& system = layout.systems()[0];
            const ScoreLayout::PlacedPart& placed = system.parts[0];
            ASSERT_EQ(placed.articulations.size(), 1u);
            const ScoreLayout::PlacedArticulation& sign = placed.articulations[0];
            const double head = -(step - 30) * space / 2;

            // On the side of the head, except for the marcato
            EXPECT_EQ(sign.isAbove, !placed.stemUp || articulation == Articulation::Marcato);
            const double distance = sign.isAbove ? head - sign.y : sign.y - head;
            EXPECT_GE(distance, 0.9 * space) << step;
            const bool isInStaff = sign.y < -0.1 && sign.y > -4 * space + 0.1;
            if (articulation == Articulation::Accent || articulation == Articulation::Marcato)
            {
                EXPECT_FALSE(isInStaff) << step;
            }
            else if (isInStaff)
            {
                EXPECT_NEAR(std::abs(std::remainder(sign.y, space)), space / 2, 1e-6) << step;
            }
            // There is room for it.
            EXPECT_GT(system.staffBottoms[0] + sign.outerY(), system.top);
            EXPECT_LT(system.staffBottoms[0] + sign.outerY(), system.bottom);
        }
}

TEST(ArticulationLayoutTest, InsideOfSlurs)
{
    Event event{{Pitch{36, 0}}, {4, false}};
    event.articulations = {Articulation::Staccato, Articulation::Accent};
    Score score;
    score.voices[0].events = {event, event, event};
    addSlur(score.voices[0].events, {0, 2});
    const ScoreLayout layout(score, 1000, ScoreLayout::Purpose::Print);
    const ScoreLayout::System& system = layout.systems()[0];
    ASSERT_EQ(system.slurs.size(), 1u);
    for (const ScoreLayout::PlacedPart& placed : system.parts)
    {
        ASSERT_EQ(placed.articulations.size(), 2u);
        EXPECT_LT(placed.articulations[1].y, placed.articulations[0].y);
        EXPECT_LT(system.slurs[0].yAt(placed.x), placed.articulations[1].outerY());
    }
}

TEST(ArticulationLayoutTest, RestsOfTheOtherVoice)
{
    Event event{{Pitch{30, 0}}, {4, false}};
    event.articulations = {Articulation::Staccato, Articulation::Accent};
    const ScoreLayout layout = sharedLayout({event}, {Event{{}, {4, false}}});
    const auto& parts = layout.systems()[0].parts;
    ASSERT_EQ(parts[0].articulations.size(), 2u);
    ASSERT_FALSE(parts[0].articulations[1].isAbove);
    // A quarter rest is three spaces high.
    const double restTop = -(4 + parts[1].restShift + 3) * ScoreLayout::kSpace / 2;
    EXPECT_GT(restTop, parts[0].articulations[1].outerY());
}

/// @brief Creates a score in which the time, the key and the clefs change often.
/// @param bars Number of bars.
/// @return The score, with two voices.
static Score changingScore(int bars)
{
    Score score = scoreWith(0, 2);
    constexpr TimeSignature times[] = {{3, 4}, {6, 8}, {2, 4}, {4, 4}};
    for (int m = 1; m < bars; ++m)
    {
        if (m % 2 == 0)
            score.timeChanges[m] = times[m / 2 % 4];
        if (m % 3 == 0)
            score.keyChanges[m] = {m * 5 % 15 - 7};
    }
    for (std::size_t v = 0; v < 2; ++v)
    {
        for (int ticks = 0; ticks < score.measureStart(bars); ticks += 24)
            score.voices[v].events.push_back({{Pitch{v == 0 ? 34 : 22, 0}}, {8, false}});
        for (int m = 1; m < bars; m += 2)
        {
            const int start = score.measureStart(m) + (v == 0 ? 0 : 24);
            score.voices[v].clefChanges[start] = m % 4 == 1 ? Clef::Bass : Clef::Treble;
        }
    }
    tidyChanges(score);
    return score;
}

TEST(ChangesLayoutTest, EveryChangeIsWritten)
{
    for (const int bars : {1, 2, 7, 8, 9, 30, 61})
    {
        SCOPED_TRACE(testing::Message() << bars << " bars");
        const Score score = changingScore(bars);
        checkSameBreaks(score);
        const PageLayout pages(score);
        checkPages(pages);
        std::map<int, int> signatures; // how often each one is written
        std::size_t clefs = 0;
        for (const ScoreLayout::System& system : pages.music().systems())
        {
            const int end = static_cast<int>(system.firstMeasure + system.barlines.size());
            const auto corner = pages.toPage(0, {system.staffRight, system.top});
            EXPECT_LT(corner.m_x, (pages.width() - PageLayout::kMargin) / pages.scale() + 1e-6);
            clefs += system.clefs.size();
            for (const ScoreLayout::PlacedSignature& changed : system.signatures)
            {
                ++signatures[changed.measure];
                // Behind the last barline if it is for the next system
                EXPECT_EQ(changed.left >= system.right - 1e-6, changed.measure == end);
                EXPECT_LE(changed.right, system.staffRight + 1e-6);
                for (const ScoreLayout::PlacedPart& placed : system.parts)
                    EXPECT_TRUE(placed.x < changed.left || placed.x > changed.right);
            }
            for (const ScoreLayout::PlacedClef& clef : system.clefs)
            {
                EXPECT_GT(clef.x, system.contentLeft);
                EXPECT_LT(clef.x, system.right);
                for (const ScoreLayout::PlacedPart& placed : system.parts)
                    if (placed.part.voice == clef.voice)
                    {
                        EXPECT_GT(std::abs(placed.x - clef.x), 1.5 * ScoreLayout::kSpace);
                        EXPECT_EQ(placed.x > clef.x, placed.time >= clef.time);
                    }
            }
        }
        for (int m = 1; m < bars; ++m)
            EXPECT_EQ(signatures[m], score.hasSignatureChange(m) ? 1 : 0) << "bar " << m;
        EXPECT_EQ(clefs, score.voices[0].clefChanges.size() + score.voices[1].clefChanges.size());
    }
}

TEST(ChangesLayoutTest, NotesFollowTheirClef)
{
    Score score = scoreWith(8);
    score.voices[0].clefChanges = {{96, Clef::Bass}};
    const ScoreLayout music(score, 1000, ScoreLayout::Purpose::Print);
    const ScoreLayout::System& system = music.systems().front();
    EXPECT_EQ(system.staffBottoms[0] - music.yOf(system, 0, 30, 95), 0); // E4 on the lowest line
    EXPECT_EQ(system.staffBottoms[0] - music.yOf(system, 0, 18, 96), 0); // G2
    EXPECT_TRUE(system.parts[0].stemUp);
    EXPECT_FALSE(system.parts[4].stemUp); // above the staff now
}

TEST(ChangesLayoutTest, JoinedRestsStopThere)
{
    Score score = scoreWith(0, 2);
    score.voices[0].events.assign(12, {{Pitch{}}, {1, false}});
    score.voices[1].events.assign(12, {{}, {1, false}});
    score.voices[0].entry.isShown = false;
    const auto joined = [&] {
        checkSameBreaks(score);
        std::vector<std::size_t> result;
        const ScoreLayout music(score, 1000, ScoreLayout::Purpose::Print);
        for (const ScoreLayout::System& system : music.systems())
            for (const ScoreLayout::JoinedRest& rest : system.joinedRests)
                result.push_back(rest.bars);
        return result;
    };
    using Bars = std::vector<std::size_t>;
    EXPECT_EQ(joined(), Bars{12});
    score.keyChanges = {{5, {2}}};
    EXPECT_EQ(joined(), (Bars{5, 7}));
    score.keyChanges.clear();
    score.voices[1].clefChanges = {{4 * 192, Clef::Treble}};
    EXPECT_EQ(joined(), (Bars{4, 8}));
    score.voices[1].clefChanges = {{4 * 192 + 48, Clef::Treble}}; // within the fifth bar
    EXPECT_EQ(joined(), (Bars{4, 7}));
}

TEST(ChangesLayoutTest, StavesWithDifferentKeys)
{
    // The widest key signature decides where the notes start.
    const auto leftOf = [](KeySignature key, InstrumentKind lower) {
        Score score = scoreWith(4, 2);
        score.key = key;
        score.voices[1].entry.instrument = lower;
        return PageLayout(score).music().systems()[0].contentLeft;
    };
    EXPECT_DOUBLE_EQ(leftOf({0}, InstrumentKind::AltoSaxophone), leftOf({3}, InstrumentKind::AsWritten));
    EXPECT_DOUBLE_EQ(leftOf({-3}, InstrumentKind::AltoSaxophone), leftOf({-3}, InstrumentKind::AsWritten));

    // A change that only cancels accidentals on one of the staves
    for (const int bars : {1, 2, 7, 8, 9, 30, 61})
    {
        SCOPED_TRACE(testing::Message() << bars << " bars");
        Score score = changingScore(bars);
        score.voices[1].entry.instrument = InstrumentKind::TrumpetBFlat;
        checkSameBreaks(score);
        checkPages(PageLayout(score));
    }
}

TEST(PageLayoutTest, Fingerings)
{
    Score score = scoreWith(1, 2);
    for (Voice& voice : score.voices)
    {
        voice.entry.instrument = InstrumentKind::TrumpetBFlat;
        voice.entry.showsFingerings = true;
        voice.events.clear();
        for (int i = 0; i < 64; ++i) // "1 2 3" has the least space here
            voice.events.push_back({{{i % 9 == 0 ? 42 : 28, i % 9 == 0 ? 0 : 1}}, {16}});
        voice.events[3].hasFermata = true;
        voice.events[5].text = "text";
    }
    for (const bool sharesStaff : {false, true})
    {
        SCOPED_TRACE(sharesStaff);
        score.voices[1].entry.sharesStaff = sharesStaff;
        checkPages(PageLayout(score));
        checkSameBreaks(score);
        const PageLayout pages(score);
        std::size_t count = 0;
        for (const ScoreLayout::System& system : pages.music().systems())
        {
            count += system.fingerings.size();
            std::map<int, const ScoreLayout::PlacedFingering*> previous;
            for (const ScoreLayout::PlacedFingering& fingering : system.fingerings)
            {
                const double y = system.staffBottoms[fingering.voice] + fingering.y;
                EXPECT_GT(y, system.top);
                EXPECT_LT(fingering.y, -4 * ScoreLayout::kSpace); // above the staff
                if (const auto* last = previous[fingering.voice])
                {
                    EXPECT_DOUBLE_EQ(fingering.y, last->y); // a straight line
                    EXPECT_GT(fingering.x - last->x, 2.3 * ScoreLayout::kSpace);
                }
                previous[fingering.voice] = &fingering;
            }
            if (sharesStaff && previous[0] && previous[1])
            {
                EXPECT_LT(previous[0]->y, previous[1]->y - ScoreLayout::kSpace);
            }
            for (const ScoreLayout::PlacedFermata& fermata : system.fermatas)
                EXPECT_LT(fermata.y, previous[fermata.voice]->y);
            for (const ScoreLayout::PlacedText& text : system.texts)
                EXPECT_LT(text.y, previous[text.voice]->y);
        }
        EXPECT_EQ(count, 128u);
    }
}

TEST(PageLayoutTest, Lyrics)
{
    Score plain = scoreWith(0, 2);
    for (Voice& voice : plain.voices)
        for (int i = 0; i < 60; ++i)
            voice.events.push_back({{{i % 7 == 0 ? 22 : 36, 1}}, {i % 3 == 0 ? 4 : 16}});
    plain.voices[0].events[3].dynamic = Dynamic::F;
    for (const bool sharesStaff : {false, true})
    {
        SCOPED_TRACE(sharesStaff);
        plain.voices[1].entry.sharesStaff = sharesStaff;
        Score score = plain;
        std::string text;
        for (int i = 0; i < 10; ++i)
            text += "Strength-ening through a_ i-__sles ";
        setLyrics(score.voices[0].events, 0, parseLyrics(text));
        setLyrics(score.voices[0].events, 3, parseLyrics("*7 la la"));
        setLyrics(score.voices[1].events, 0, parseLyrics("*2 " + text));
        checkPages(PageLayout(score));
        checkSameBreaks(score);

        const PageLayout pages(score);
        std::size_t count = 0;
        std::size_t numbers = 0;
        for (const ScoreLayout::System& system : pages.music().systems())
        {
            count += system.syllables.size();
            std::map<std::pair<int, int>, double> ends; // by voice and row
            for (const ScoreLayout::PlacedSyllable& syllable : system.syllables)
            {
                const double y = ScoreLayout::lyricsY(system, syllable.voice, syllable.row);
                const double left = syllable.x - syllable.width / 2;
                const double right = syllable.x + syllable.width / 2;
                numbers += syllable.isNumbered ? 1 : 0;
                const auto last = ends.try_emplace({syllable.voice, syllable.row}, 0).first;
                EXPECT_GT(left, last->second);
                last->second = right;
                EXPECT_LT(right, system.right);
                EXPECT_LT(y, system.bottom);
                EXPECT_GT(y, system.top);
                for (const double barline : system.barlines)
                    EXPECT_TRUE(right <= barline || left >= barline);
                const double staff = system.staffBottoms[syllable.voice];
                if (sharesStaff && syllable.voice == 0)
                    EXPECT_LT(y, staff - 5 * ScoreLayout::kSpace);
                else
                    EXPECT_GT(y, staff + ScoreLayout::kSpace);
                const auto element = pages.music().elementAt(system, {syllable.x, y});
                ASSERT_TRUE(element);
                EXPECT_EQ(element->event, syllable.event);
                EXPECT_EQ(element->verse, syllable.verse);
            }
            if (!sharesStaff && system.lyricsRows[0] > 0) // clear of the next staff
            {
                EXPECT_LT(ScoreLayout::lyricsY(system, 0, system.lyricsRows[0] - 1),
                          system.staffBottoms[1] - 5 * ScoreLayout::kSpace);
            }
            for (const ScoreLayout::PlacedLyricsLine& line : system.lyricsLines)
            {
                EXPECT_GT(line.right, line.left);
                EXPECT_LE(line.right, system.right);
            }
        }
        std::size_t syllables = 0;
        for (const Voice& voice : score.voices)
            for (const Event& event : voice.events)
                for (const auto& [verse, syllable] : event.lyrics)
                    syllables += syllable.isHeld ? 0 : 1;
        EXPECT_EQ(count, syllables);
        EXPECT_EQ(numbers, 2u); // the verses of the upper voice; the other one has only one
    }

    // Lyrics only make more space where they need it.
    Score score = plain;
    setLyrics(score.voices[0].events, 0, parseLyrics("a"));
    const PageLayout before(plain);
    const PageLayout after(score);
    EXPECT_NEAR(before.music().systems()[0].right, after.music().systems()[0].right, 1e-6);
    EXPECT_EQ(before.music().systems()[0].barlines, after.music().systems()[0].barlines);
}
