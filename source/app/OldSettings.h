#pragma once

class wxConfigBase;

/// @brief Copies the settings from the time when the program was called Partitura.
///
/// They include where copies of scores are that were not saved. This only happens once, so that later
/// changes are kept. The old settings stay as they are.
/// @param old     The settings under the old name; may be empty.
/// @param current The settings of the program.
void takeOverOldSettings(wxConfigBase& old, wxConfigBase& current);
