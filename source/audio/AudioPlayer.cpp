#include "audio/AudioPlayer.h"

#include <miniaudio.h>

/// @brief The audio device. It is only defined here to keep the audio library out of the
///        header.
struct AudioPlayer::Device
{
    ma_device device{};       ///< The device of the audio library.
    bool initialised = false; ///< Whether it has to be released.

    /// @brief Creates a device that is not in use yet.
    Device() = default;

    Device(const Device&) = delete;            ///< Not copyable.
    Device(Device&&) = delete;                 ///< Not movable.
    Device& operator=(const Device&) = delete; ///< Not copyable.
    Device& operator=(Device&&) = delete;      ///< Not movable.

    /// @brief Stops and releases the device, if it was initialised.
    ~Device()
    {
        if (initialised)
            ma_device_uninit(&device);
    }
};

AudioPlayer::AudioPlayer(const std::filesystem::path& soundFont)
{
    if (!m_synth.load(soundFont))
        return;

    auto device = std::make_unique<Device>();
    ma_device_config config = ma_device_config_init(ma_device_type_playback);
    config.playback.format = ma_format_f32;
    config.playback.channels = PianoSynth::kChannels;
    config.sampleRate = PianoSynth::kSampleRate;
    config.pUserData = &m_synth;
    config.dataCallback = [](ma_device* source, void* output, const void*, ma_uint32 frames) {
        static_cast<PianoSynth*>(source->pUserData)
            ->render(static_cast<float*>(output), static_cast<int>(frames));
    };
    if (ma_device_init(nullptr, &config, &device->device) != MA_SUCCESS)
        return;
    device->initialised = true;
    if (ma_device_start(&device->device) == MA_SUCCESS)
        m_device = std::move(device);
}

AudioPlayer::~AudioPlayer() = default;
