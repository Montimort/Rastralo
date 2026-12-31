#include "app/KeyNames.h"

#include "core/Score.h"

#include <cstdlib>

namespace
{
/// @brief The major and minor keys by their signature, from seven flats to seven sharps.
constexpr const char* kKeys[] = {
    "C♭ major / A♭ minor", "G♭ major / E♭ minor", "D♭ major / B♭ minor", "A♭ major / F minor",
    "E♭ major / C minor",  "B♭ major / G minor",  "F major / D minor",   "C major / A minor",
    "G major / E minor",   "D major / B minor",   "A major / F♯ minor",  "E major / C♯ minor",
    "B major / G♯ minor",  "F♯ major / D♯ minor", "C♯ major / A♯ minor"};
} // namespace

wxArrayString keyNames()
{
    wxArrayString names;
    int fifths = -KeySignature::kMax;
    for (const char* name : kKeys)
    {
        wxString label = wxString::FromUTF8(name);
        if (fifths != 0)
            label += wxString::Format(" (%d", std::abs(fifths))
                     + wxString::FromUTF8(fifths > 0 ? "♯)" : "♭)");
        names.push_back(label);
        ++fifths;
    }
    return names;
}
