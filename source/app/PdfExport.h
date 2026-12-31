#pragma once

#include "core/Score.h"

#include <wx/string.h>

#include <string>

/// @brief Writing scores as PDF, on pages of their paper size.
namespace pdf
{
/// @brief Typesets a score as a PDF document.
/// @param score The score.
/// @param title Names the document if the score has no title.
/// @return The content of the file; empty on failure.
std::string create(const Score& score, const wxString& title);

/// @brief Saves a score as a PDF file.
///
/// An existing file is only replaced once everything is written.
/// @param score The score.
/// @param path  Path of the file.
/// @return False if the file could not be written.
bool save(const Score& score, const wxString& path);
} // namespace pdf
