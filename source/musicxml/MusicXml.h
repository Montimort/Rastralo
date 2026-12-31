#pragma once

#include "core/Score.h"

#include <wx/string.h>

#include <set>
#include <string>

/// @brief Reading and writing scores as MusicXML.
namespace musicxml
{
/// @brief A score read from a file, with notes on what could not be kept.
struct ImportResult
{
    Score score; ///< The score as far as it could be read.
    /// @brief Whether the file was saved by this program.
    ///
    /// Files from other programs may contain more than we can keep.
    bool writtenByRastralo = false;
    /// @brief What was left out or changed, as sentences for the user.
    std::set<std::string> warnings;
    /// @brief For a copy made by Backup, path of the file of the user as it was then.
    wxString original{};
};

/// @brief Converts a score to MusicXML.
/// @param score    The score.
/// @param original For a copy, path of the file it belongs to; empty otherwise.
/// @return The document in UTF-8.
std::string toXml(const Score& score, const wxString& original = {});

/// @brief Saves a score as MusicXML.
///
/// An existing file is only replaced once everything is written.
/// @param score    The score.
/// @param path     Path of the file.
/// @param original For a copy, path of the file it belongs to; empty otherwise.
/// @return False if the file could not be written.
bool save(const Score& score, const wxString& path, const wxString& original = {});

/// @brief Reads a plain or compressed (.mxl) MusicXML file.
/// @param path Path of the file.
/// @return The score and what had to be left out or changed.
/// @throws std::runtime_error with a message for the user if the file cannot be read.
ImportResult load(const wxString& path);
} // namespace musicxml
