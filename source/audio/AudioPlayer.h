#pragma once

#include "audio/PianoSynth.h"

#include <memory>

/// @brief Plays notes through the default audio device.
///
/// Without a device, or without the piano samples, it stays silent.
class AudioPlayer
{
public:
    /// @brief Loads the piano and starts the audio device.
    /// @param soundFont Path of the SoundFont file with the piano samples.
    explicit AudioPlayer(const std::filesystem::path& soundFont);

    AudioPlayer(const AudioPlayer&) = delete;            ///< Not copyable: m_device uses m_synth.
    AudioPlayer(AudioPlayer&&) = delete;                 ///< Not movable.
    AudioPlayer& operator=(const AudioPlayer&) = delete; ///< Not copyable.
    AudioPlayer& operator=(AudioPlayer&&) = delete;      ///< Not movable.

    /// @brief Stops the audio device.
    ~AudioPlayer();

    /// @brief Tells whether anything can be heard.
    /// @return True if both the piano and an audio device are available.
    bool isAvailable() const { return m_device != nullptr; }

    /// @brief Gives access to the synthesizer, for playing notes.
    /// @return The synthesizer. Playing without a device has no effect.
    PianoSynth& synth() { return m_synth; }

private:
    struct Device;

    PianoSynth m_synth;               ///< Produces the sound that the device asks for.
    std::unique_ptr<Device> m_device; ///< Null if silent. Stops before the synth goes away.
};
