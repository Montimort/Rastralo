/// @file
/// @brief Tests for the sound of the piano, without an audio device.

#include "audio/PianoSynth.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <vector>

namespace
{
/// @brief Produces sound without an audio device.
/// @param synth   The synthesizer.
/// @param seconds Length of the sound.
/// @return The samples of all channels, interleaved.
std::vector<float> render(PianoSynth& synth, double seconds)
{
    // In small blocks, like an audio device.
    std::vector<float> samples;
    std::vector<float> block(std::size_t{441} * PianoSynth::kChannels);
    for (int i = 0; i < seconds * 100; ++i)
    {
        synth.render(block.data(), 441);
        samples.insert(samples.end(), block.begin(), block.end());
    }
    return samples;
}

/// @brief Finds the loudest sample.
/// @param samples The samples.
/// @return Its size.
double peak(const std::vector<float>& samples)
{
    double result = 0;
    for (const float sample : samples)
        result = std::max(result, std::abs(static_cast<double>(sample)));
    return result;
}

/// @brief Measures the strength of one frequency in the left channel.
/// @param samples   The samples of all channels, interleaved.
/// @param frequency The frequency in hertz.
/// @return The strength.
double strength(const std::vector<float>& samples, double frequency)
{
    double re = 0;
    double im = 0;
    const std::size_t frames = samples.size() / PianoSynth::kChannels;
    for (std::size_t i = 0; i < frames; ++i)
    {
        const auto sample = static_cast<double>(samples[i * PianoSynth::kChannels]);
        const double phase =
            2 * 3.14159265358979 * frequency * static_cast<double>(i) / PianoSynth::kSampleRate;
        re += sample * std::cos(phase);
        im += sample * std::sin(phase);
    }
    return std::hypot(re, im) / static_cast<double>(frames);
}

/// @brief Calculates the frequency of a key.
/// @param note MIDI number of the key.
/// @return The frequency in hertz.
double frequency(int note)
{
    return 440 * std::pow(2, (note - 69) / 12.0);
}

/// @brief Provides a synthesizer with the piano loaded.
class PianoSynthTest : public testing::Test
{
protected:
    /// @brief Loads the piano.
    void SetUp() override { ASSERT_TRUE(synth.load(PIANO_SOUNDFONT)); }

    PianoSynth synth; ///< The synthesizer to test.
};

/// @brief Runs a test for each key.
class PianoSynthNoteTest : public PianoSynthTest, public testing::WithParamInterface<int>
{
};
} // namespace

TEST(PianoSynthWithoutSamplesTest, StaysSilent)
{
    PianoSynth synth;
    EXPECT_EQ(peak(render(synth, 0.1)), 0);
    synth.play({60}); // must not crash
    EXPECT_FALSE(synth.load("missing.sf2"));
    // Loading still works afterwards.
    EXPECT_TRUE(synth.load(PIANO_SOUNDFONT));
    EXPECT_EQ(peak(render(synth, 0.1)), 0);
}

TEST_P(PianoSynthNoteTest, HasTheRightPitch)
{
    const int note = GetParam();
    synth.play({note});
    const std::vector<float> samples = render(synth, 0.9);
    EXPECT_GT(peak(samples), 0.02);
    // The octave is right, and so is the semitone.
    const double here = strength(samples, frequency(note));
    EXPECT_GT(here, 3 * strength(samples, frequency(note - 1)));
    EXPECT_GT(here, 3 * strength(samples, frequency(note + 1)));
    EXPECT_GT(here, 3 * strength(samples, frequency(note - 12)));
}

// The range of the piano panel
INSTANTIATE_TEST_SUITE_P(Keys, PianoSynthNoteTest, testing::Values(36, 48, 60, 69, 84),
                         testing::PrintToStringParamName());

TEST_F(PianoSynthTest, ChordDoesNotClipAndEnds)
{
    synth.play({48, 52, 55, 60, 64, 67});
    EXPECT_LT(peak(render(synth, 0.9)), 1);
    render(synth, 4);
    EXPECT_LT(peak(render(synth, 0.5)), 0.001); // notes end on their own
}

TEST_F(PianoSynthTest, PlaybackKeepsTime)
{
    // Two quarter notes, at 120 per minute: half a second each.
    synth.startPlayback({{0, 48, 60, 0, 0.6f}, {48, 48, 72, 1, 0.6f}}, {{0, 120}});
    EXPECT_TRUE(synth.isPlayingBack());
    const std::vector<float> first = render(synth, 0.49);
    EXPECT_GT(strength(first, frequency(60)), 3 * strength(first, frequency(59)));
    render(synth, 0.3);
    synth.play({40}); // at the same time
    EXPECT_TRUE(synth.isPlayingBack());
    render(synth, 0.25);
    EXPECT_FALSE(synth.isPlayingBack()); // over after one second
}

TEST_F(PianoSynthTest, PlaybackFollowsTempo)
{
    synth.startPlayback({{0, 48, 60, 0, 0.6f}}, {{0, 60}});
    render(synth, 0.9);
    EXPECT_TRUE(synth.isPlayingBack()); // half the tempo takes longer

    // Half a second for the first quarter note, then a whole one.
    synth.startPlayback({{0, 96, 60, 0, 0.6f}}, {{0, 120}, {48, 60}});
    render(synth, 1.45);
    EXPECT_TRUE(synth.isPlayingBack());
    render(synth, 0.1);
    EXPECT_FALSE(synth.isPlayingBack());
}

TEST_F(PianoSynthTest, TempoCanChangeDuringPlayback)
{
    synth.startPlayback({{0, 96, 60, 0, 0.6f}}, {{0, 60}});
    render(synth, 0.5);
    synth.setTempos({{0, 240}}); // the other 72 ticks take 0.375 seconds
    render(synth, 0.3);
    EXPECT_TRUE(synth.isPlayingBack());
    render(synth, 0.12);
    EXPECT_FALSE(synth.isPlayingBack());
}

TEST_F(PianoSynthTest, StoppingEndsNotes)
{
    synth.startPlayback({{0, 48, 60, 0, 0.6f}}, {});
    synth.stopPlayback();
    EXPECT_FALSE(synth.isPlayingBack());
    render(synth, 3);
    EXPECT_LT(peak(render(synth, 0.5)), 0.001);
}

TEST_F(PianoSynthTest, StrengthAndVolumeMakeADifference)
{
    const auto loudness = [&](float strength) {
        synth.startPlayback({{0, 48, 60, 0, strength}}, {});
        const double result = peak(render(synth, 0.5));
        synth.stopPlayback();
        render(synth, 3);
        return result;
    };
    const double normal = loudness(0.6f);
    const double soft = loudness(0.3f);
    synth.setVolume(0.5f);
    const double quiet = loudness(0.6f);
    EXPECT_LT(soft, 0.7 * normal);
    EXPECT_NEAR(quiet, normal / 2, 0.02);
}

TEST_F(PianoSynthTest, VolumeOfEachVoice)
{
    const auto ratio = [&] { // of the first voice to the second one
        const std::vector<float> samples = render(synth, 0.3);
        return strength(samples, frequency(60)) / strength(samples, frequency(67));
    };
    const std::vector<PlannedNote> notes{{0, 192, 60, 0, 0.5f}, {0, 192, 67, 1, 0.5f}};
    synth.startPlayback(notes, {});
    render(synth, 0.1);
    const double equal = ratio();
    // Notes that are sounding already change, too.
    synth.setVoiceVolumes({0.1f, 1});
    EXPECT_LT(ratio(), 0.3 * equal);
    synth.setVoiceVolumes({0, 1});
    EXPECT_LT(ratio(), 0.05 * equal);
    synth.setVoiceVolumes({}); // back to full volume, even from silence
    EXPECT_GT(ratio(), 0.5 * equal);

    // The volumes stay for the next playback, but do not apply to single notes.
    synth.setVoiceVolumes({0, 0});
    synth.startPlayback(notes, {});
    render(synth, 3);
    EXPECT_LT(peak(render(synth, 0.2)), 0.001);
    synth.stopPlayback();
    synth.play({60});
    EXPECT_GT(peak(render(synth, 0.3)), 0.01);
}

TEST_F(PianoSynthTest, FullScoreDoesNotClip)
{
    std::vector<PlannedNote> many;
    for (int voice = 0; voice < 4; ++voice)
        for (int note = 0; note < 6; ++note)
            many.push_back({0, 48, 40 + 12 * voice + 2 * note, voice, 1});
    synth.startPlayback(many, {});
    EXPECT_LE(peak(render(synth, 0.9)), 1);
}

TEST_F(PianoSynthTest, PlaysManyVoicesAtOnce)
{
    // One note of the last voice comes after four quiet, held ones in each voice.
    std::vector<PlannedNote> many;
    for (int voice = 0; voice < kMaxVoices; ++voice)
        for (const int note : {36, 38, 40, 41})
            many.push_back({0, 96, note, voice, 0.05f});
    many.push_back({12, 84, 85, kMaxVoices - 1, 1});
    synth.startPlayback(many, {{0, 120}});
    render(synth, 0.2);
    const std::vector<float> samples = render(synth, 0.5);
    EXPECT_GT(strength(samples, frequency(85)), 3 * strength(samples, frequency(86)));
}

TEST_F(PianoSynthTest, ManyVoicesAreTurnedDown)
{
    std::vector<PlannedNote> many;
    for (int voice = 0; voice < kMaxVoices; ++voice)
        for (int start = 0; start < 192; start += 24)
            for (const int note : {0, 4, 7})
                many.push_back({start, 24, 40 + voice % 40 + note, voice, 0.6f});
    synth.startPlayback(many, {{0, 120}});
    const std::vector<float> samples = render(synth, 2);
    EXPECT_LE(peak(samples), 1);
    // Only the start of a note may reach the range where peaks are rounded off, as that
    // sounds distorted.
    const auto rounded = std::count_if(samples.begin(), samples.end(),
                                       [](float sample) { return std::abs(sample) > 0.81f; });
    EXPECT_LT(static_cast<double>(rounded), 0.01 * static_cast<double>(samples.size()));

    // The volume is back afterwards.
    render(synth, 5);
    synth.startPlayback({{0, 48, 60, 0, 0.6f}}, {});
    const double after = peak(render(synth, 0.5));
    PianoSynth fresh;
    ASSERT_TRUE(fresh.load(PIANO_SOUNDFONT));
    fresh.startPlayback({{0, 48, 60, 0, 0.6f}}, {});
    EXPECT_NEAR(after, peak(render(fresh, 0.5)), 0.02);
}

TEST_F(PianoSynthTest, TellsHowFarItIs)
{
    // At 120 quarter notes per minute, a second has 96 ticks.
    synth.startPlayback({{0, 192, 60, 0, 0.6f}}, {{0, 120}, {96, 60}});
    EXPECT_EQ(synth.playbackTime(), 0);
    render(synth, 0.5);
    EXPECT_NEAR(synth.playbackTime(), 48, 1);
    render(synth, 1.5);
    EXPECT_NEAR(synth.playbackTime(), 144, 1); // slower in the second half
    synth.startPlayback({{0, 192, 60, 0, 0.6f}}, {{0, 120}});
    EXPECT_EQ(synth.playbackTime(), 0);
}
