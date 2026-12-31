#include "app/PdfExport.h"

#include <wx/file.h>
#include <wx/filename.h>

namespace pdf
{
bool save(const Score& score, const wxString& path)
{
    const std::string document = create(score, wxFileName(path).GetName());
    wxTempFile file;
    return !document.empty() && file.Open(path) && file.Write(document.data(), document.size())
           && file.Commit();
}
} // namespace pdf
