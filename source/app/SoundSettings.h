#pragma once

/// @brief When and how the piano sounds. The program remembers these settings.
struct SoundSettings
{
    bool onEntry = true;           ///< Play notes when they are entered.
    bool onSelection = true;       ///< Play notes when they are selected.
    int volume = 80;               ///< In percent.
    bool allVoices = false;        ///< Play hidden voices of the score, too.
    bool loudness = true;          ///< Follow the loudness markings and hairpins.
    bool jumps = true;             ///< Follow repeats, "D.S. al Coda" and "D.C. al Coda".

    /// @brief Reads the settings from the configuration of the user.
    /// @return The settings, with defaults for those never saved.
    static SoundSettings load();

    /// @brief Stores the settings in the configuration of the user.
    void save() const;
};
