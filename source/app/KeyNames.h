#pragma once

#include <wx/arrstr.h>

/// @brief Names all key signatures for a list to choose from.
/// @return The major and minor keys with their sharps or flats, such as "D major / B minor (2♯)",
///         from seven flats to seven sharps. The one at index i has i - KeySignature::kMax fifths.
wxArrayString keyNames();
