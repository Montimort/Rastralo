#include "audio/PianoSynth.h"

#include <tsf.h>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iterator>
#include <tuple>

namespace
{
constexpr int kPreviewFrames = PianoSynth::kSampleRate; ///< How long play() holds notes: 1 s.
constexpr int kMaxSounding = 1024; ///< Notes at the same time, including those fading out.
constexpr float kGainDb = -6;     ///< Change of the volume that leaves room for chords.
constexpr int kBlockFrames = 64;  ///< Precision of the playback, about 1.5 ms.
constexpr double kTicksPerQuarter = kTicksPerWhole / 4.0; ///< Tempos count quarter notes.

/// @brief Channel for the notes of play().
///
/// Channels keep the notes of different sources apart. Those of the voices come first.
constexpr int kPreviewChannel = kMaxVoices;

constexpr float kLoudest = 0.8f; ///< Louder sound is turned down.

/// @brief How much the volume recovers with each frame after a loud passage: fully in 1 s.
constexpr float kRecovery = 1.0f / PianoSynth::kSampleRate;

/// @brief Rounds off peaks that would be cut otherwise.
/// @param sample The sample, of any size.
/// @return The sample, now between -1 and 1. Quiet ones stay the same.
float limit(float sample)
{
    const float size = std::abs(sample);
    if (size <= kLoudest)
        return sample;
    constexpr float rest = 1 - kLoudest;
    return std::copysign(kLoudest + rest * std::tanh((size - kLoudest) / rest), sample);
}
} // namespace

PianoSynth::PianoSynth() = default;
PianoSynth::~PianoSynth() = default;

void PianoSynth::Close::operator()(tsf* synth) const
{
    tsf_close(synth);
}

bool PianoSynth::load(const std::filesystem::path& soundFont)
{
    std::ifstream file(soundFont, std::ios::binary);
    const std::vector<char> data{std::istreambuf_iterator<char>(file), {}};
    if (data.empty())
        return false;
    std::unique_ptr<tsf, Close> synth(tsf_load_memory(data.data(), static_cast<int>(data.size())));
    if (!synth || tsf_get_presetcount(synth.get()) == 0)
        return false;
    tsf_set_output(synth.get(), TSF_STEREO_INTERLEAVED, kSampleRate, kGainDb);
    // Reserves the memory now, so that playing a note does not have to.
    if (!tsf_set_max_voices(synth.get(), kMaxSounding))
        return false;
    for (int channel = 0; channel <= kPreviewChannel; ++channel)
        if (!tsf_channel_set_presetindex(synth.get(), channel, 0))
            return false;

    const std::lock_guard lock(m_mutex);
    m_synth = std::move(synth);
    m_preview.clear();
    m_playingBack = false;
    return true;
}

void PianoSynth::releasePreview()
{
    for (const int note : m_preview)
        tsf_channel_note_off(m_synth.get(), kPreviewChannel, note);
    m_preview.clear();
}

void PianoSynth::play(const std::vector<int>& notes)
{
    const std::lock_guard lock(m_mutex);
    if (!m_synth)
        return;
    releasePreview();
    for (const int note : notes)
        tsf_channel_note_on(m_synth.get(), kPreviewChannel, note, kNormalStrength);
    m_preview = notes;
    m_previewFrames = kPreviewFrames;
}

void PianoSynth::startPlayback(const std::vector<PlannedNote>& notes,
                               std::vector<TempoChange> tempos)
{
    std::vector<Step> steps;
    for (const PlannedNote& note : notes)
    {
        steps.push_back({note.start, note.voice, note.midi, note.strength});
        steps.push_back({note.start + note.duration, note.voice, note.midi, 0});
    }
    // At the same time, keys go up before they go down again.
    std::sort(steps.begin(), steps.end(), [](const Step& a, const Step& b) {
        return std::tuple(a.time, a.strength > 0) < std::tuple(b.time, b.strength > 0);
    });

    const std::lock_guard lock(m_mutex);
    if (!m_synth)
        return;
    endPlayback();
    m_steps.swap(steps);
    m_tempos.swap(tempos);
    m_nextStep = 0;
    m_time = 0;
    m_playedTime = 0;
    m_playingBack = !m_steps.empty();
}

void PianoSynth::setTempos(std::vector<TempoChange> tempos)
{
    const std::lock_guard lock(m_mutex);
    m_tempos.swap(tempos);
}

void PianoSynth::setVoiceVolumes(const std::vector<float>& volumes)
{
    const std::lock_guard lock(m_mutex);
    if (!m_synth)
        return;
    for (int voice = 0; voice < kMaxVoices; ++voice)
    {
        const auto index = static_cast<std::size_t>(voice);
        tsf_channel_set_volume(m_synth.get(), voice, index < volumes.size() ? volumes[index] : 1);
    }
}

int PianoSynth::currentTempo() const
{
    const auto next = std::upper_bound(
        m_tempos.begin(), m_tempos.end(), m_time,
        [](double time, const TempoChange& change) { return time < change.time; });
    return next == m_tempos.begin() ? kDefaultTempo : std::prev(next)->tempo;
}

void PianoSynth::stopPlayback()
{
    const std::lock_guard lock(m_mutex);
    if (m_synth)
        endPlayback();
}

void PianoSynth::endPlayback()
{
    for (int voice = 0; voice < kMaxVoices; ++voice)
        tsf_channel_note_off_all(m_synth.get(), voice);
    m_playingBack = false;
}

void PianoSynth::playDueSteps()
{
    for (; m_nextStep < m_steps.size() && m_steps[m_nextStep].time <= m_time; ++m_nextStep)
    {
        const Step& step = m_steps[m_nextStep];
        if (step.strength > 0)
            tsf_channel_note_on(m_synth.get(), step.voice, step.midi, step.strength);
        else
            tsf_channel_note_off(m_synth.get(), step.voice, step.midi);
    }
    if (m_nextStep == m_steps.size())
        m_playingBack = false;
}

void PianoSynth::render(float* samples, int frames)
{
    const std::lock_guard lock(m_mutex);
    if (!m_synth)
    {
        std::fill_n(samples, frames * kChannels, 0.0f);
        return;
    }

    if (!m_preview.empty() && (m_previewFrames -= frames) <= 0)
        releasePreview();
    for (int done = 0; done < frames;)
    {
        const int count = std::min(kBlockFrames, frames - done);
        if (m_playingBack)
        {
            playDueSteps();
            m_playedTime = static_cast<int>(m_time);
            m_time += count * currentTempo() * kTicksPerQuarter / 60 / kSampleRate;
        }
        float* block = samples + std::ptrdiff_t{done} * kChannels;
        tsf_render_float(m_synth.get(), block, count, 0);
        applyVolume(block, count);
        done += count;
    }
}

void PianoSynth::applyVolume(float* samples, int frames)
{
    const float volume = m_volume;
    float peak = 0;
    for (int i = 0; i < frames * kChannels; ++i)
    {
        samples[i] *= volume;
        peak = std::max(peak, std::abs(samples[i]));
    }
    // Down at once, but up again slowly, as that would be heard otherwise.
    const float wanted = peak > kLoudest ? kLoudest / peak : 1.0f;
    const float next = std::min(wanted, m_gain + kRecovery * static_cast<float>(frames));
    const float change = (next - m_gain) / static_cast<float>(frames);
    for (int frame = 0; frame < frames; ++frame)
    {
        m_gain += change;
        for (int channel = 0; channel < kChannels; ++channel)
        {
            float& sample = samples[frame * kChannels + channel];
            sample = limit(sample * m_gain);
        }
    }
    m_gain = next;
}
