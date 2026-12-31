#pragma once

/// @brief The keys of the piano and what is written on them. The program remembers it.
struct PianoSettings
{
    bool names = false;   ///< The name of each note, such as E5; otherwise only those of the Cs.
    bool notes = false;   ///< Each note on a staff.
    bool allKeys = false; ///< All 88 keys, with a scrollbar; otherwise only C2 to C6.

    /// @brief Reads the settings from the configuration of the user.
    /// @return The settings, with defaults for those never saved.
    static PianoSettings load();

    /// @brief Stores the settings in the configuration of the user.
    void save() const;
};
