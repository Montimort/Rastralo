#pragma once

#include "core/Playback.h"

#include <atomic>
#include <filesystem>
#include <memory>
#include <mutex>
#include <vector>

struct tsf;

/// @brief Turns notes into piano sound.
///
/// render() may run on another thread than the rest.
class PianoSynth
{
public:
    static constexpr int kSampleRate = 44100; ///< Frames per second.
    static constexpr int kChannels = 2;       ///< Stereo; the samples are interleaved.

    /// @brief Creates a synthesizer that is silent until load() succeeds.
    PianoSynth();

    PianoSynth(const PianoSynth&) = delete;            ///< Not copyable.
    PianoSynth(PianoSynth&&) = delete;                 ///< Not movable.
    PianoSynth& operator=(const PianoSynth&) = delete; ///< Not copyable.
    PianoSynth& operator=(PianoSynth&&) = delete;      ///< Not movable.

    /// @brief Releases the samples.
    ~PianoSynth();

    /// @brief Reads a SoundFont (.sf2) and uses its first instrument.
    /// @param soundFont Path of the file.
    /// @return False if the file could not be read.
    bool load(const std::filesystem::path& soundFont);

    /// @brief Plays notes together for a moment and lets go of the previous ones.
    ///
    /// Does not disturb a playback.
    /// @param notes MIDI numbers of the notes.
    void play(const std::vector<int>& notes);

    /// @brief Plays the notes of a score, instead of the previous playback.
    /// @param notes  The notes, as planned by planPlayback().
    /// @param tempos The tempos, sorted by time.
    void startPlayback(const std::vector<PlannedNote>& notes, std::vector<TempoChange> tempos);

    /// @brief Changes the tempos of the running playback.
    /// @param tempos The new tempos, sorted by time.
    void setTempos(std::vector<TempoChange> tempos);

    /// @brief Ends the playback and lets go of its notes.
    void stopPlayback();

    /// @brief Tells whether a playback is running.
    /// @return True until the last note ends or stopPlayback() is called.
    bool isPlayingBack() const { return m_playingBack; }

    /// @brief Tells how far the playback has come.
    /// @return Time in ticks from its start.
    int playbackTime() const { return m_playedTime; }

    /// @brief Changes the volume, also of what is sounding already.
    /// @param volume From 0 to 1.
    void setVolume(float volume) { m_volume = volume; }

    /// @brief Changes the volume of each voice in playbacks, also of what is sounding already.
    ///
    /// Does not affect play(). Has no effect before load().
    /// @param volumes From 0 to 1, by index of the voice. Voices without one are at full volume.
    void setVoiceVolumes(const std::vector<float>& volumes);

    /// @brief Produces the next piece of sound.
    /// @param[out] samples Receives #kChannels samples for each frame.
    /// @param      frames  Number of frames to write.
    void render(float* samples, int frames);

private:
    /// @brief Releases the synthesizer of the audio library.
    struct Close
    {
        /// @brief Called by the smart pointer.
        /// @param synth The synthesizer to release.
        void operator()(tsf* synth) const;
    };

    /// @brief A key going down or up during a playback.
    struct Step
    {
        int time = 0;       ///< When it happens, in ticks from the start of the playback.
        int voice = 0;      ///< Voice of the note, which keeps equal notes apart.
        int midi = 0;       ///< MIDI number of the key.
        float strength = 0; ///< How hard the key is pressed, up to 1; 0 for going up.
    };

    /// @brief Lets go of the notes held by play().
    void releasePreview();

    /// @brief Presses and releases the keys whose time has come.
    void playDueSteps();

    /// @brief Ends the playback and lets go of its notes. The caller holds #m_mutex.
    void endPlayback();

    /// @brief Finds the tempo at the current time of the playback.
    /// @return Quarter notes per minute.
    int currentTempo() const;

    std::mutex m_mutex;                     ///< Protects what render() shares with the rest.
    /// @brief Applies the volume, and turns the sound down where it would be too loud.
    /// @param samples The interleaved samples, which are changed.
    /// @param frames  Number of frames, at least 1.
    void applyVolume(float* samples, int frames);

    std::unique_ptr<tsf, Close> m_synth;    ///< The audio library; null until loaded.
    std::vector<int> m_preview;             ///< Notes held by play().
    int m_previewFrames = 0;                ///< Frames until those are released.
    std::vector<Step> m_steps;              ///< The playback, sorted by time.
    std::size_t m_nextStep = 0;             ///< Index of the first step still to come.
    std::vector<TempoChange> m_tempos;      ///< Tempos of the playback, sorted by time.
    double m_time = 0;                      ///< Current time of the playback, in ticks.
    std::atomic<int> m_playedTime{0};       ///< The same in whole ticks, for other threads.
    std::atomic<bool> m_playingBack{false}; ///< Whether a playback is running.
    float m_gain = 1;                       ///< Below 1 while many notes would be too loud.
    std::atomic<float> m_volume{1};         ///< From 0 to 1.
};
