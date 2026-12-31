// Creates PDF documents on Windows, with the printer for them that is a part of the system.
#include "app/PdfExport.h"

#include "app/PdfUpdate.h"
#include "app/ScorePrintout.h"

#include <wx/dcprint.h>
#include <wx/file.h>
#include <wx/filename.h>
#include <wx/log.h>
#include <wx/stopwatch.h>
#include <wx/strconv.h>
#include <wx/utils.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <utility>
#include <vector>

#include <wx/msw/wrapwin.h>

#include <winspool.h>

namespace pdf
{
namespace
{
/// How long to wait for the printer if the file does not grow, in milliseconds.
constexpr long kPatience = 60000;

/// Sheets that the printer knows, for scores on paper that it does not know: A3, A2 and ANSI E.
constexpr PaperSize kLargeSheets[] = {{2970, 4200}, {4200, 5940}, {8636, 11176}};

/// @brief A file name for temporary use; the file is deleted in the end.
class TemporaryFile
{
public:
    TemporaryFile() : m_path(wxFileName::CreateTempFileName("rastralo")) {}
    ~TemporaryFile()
    {
        const wxLogNull quiet; // the printer may still use it after a failure
        if (!m_path.empty())
            wxRemoveFile(m_path);
    }
    TemporaryFile(const TemporaryFile&) = delete;
    TemporaryFile& operator=(const TemporaryFile&) = delete;

    /// @brief Gives access to the name.
    /// @return The path; empty if the file could not be created.
    const wxString& path() const { return m_path; }

private:
    wxString m_path; ///< Path of the file.
};

/// @brief Looks for the printer "Microsoft Print to PDF".
///
/// Its driver tells which one it is, as users can rename printers.
/// @return Name of the printer; empty if there is none.
wxString findPrinter()
{
    DWORD size = 0;
    DWORD count = 0;
    ::EnumPrintersW(PRINTER_ENUM_LOCAL, nullptr, 2, nullptr, 0, &size, &count);
    if (size == 0)
        return {};
    // The names are stored behind the entries.
    std::vector<PRINTER_INFO_2W> printers(size / sizeof(PRINTER_INFO_2W) + 1);
    if (!::EnumPrintersW(PRINTER_ENUM_LOCAL, nullptr, 2, reinterpret_cast<BYTE*>(printers.data()),
                         size, &size, &count))
        return {};
    const auto end = printers.begin() + static_cast<std::ptrdiff_t>(count);
    const auto found = std::find_if(printers.begin(), end, [](const PRINTER_INFO_2W& printer) {
        return wxString(printer.pDriverName).IsSameAs("Microsoft Print To PDF", false);
    });
    return found == end ? wxString() : wxString(found->pPrinterName);
}

/// @brief Prepares the printer for some paper.
/// @param data  The printer and the file to print to.
/// @param paper The paper to ask for.
/// @return The printer; nothing if it is not available or uses other paper.
std::unique_ptr<wxPrinterDC> openPrinter(wxPrintData data, PaperSize paper)
{
    ScorePrintout::choosePaper(data, paper);
    auto dc = std::make_unique<wxPrinterDC>(data);
    if (!dc->IsOk())
        return nullptr;
    // The printer silently takes A4 instead of sizes that it does not know.
    const wxRect sheet = dc->GetPaperRect();
    const wxSize resolution = dc->GetPPI();
    const auto isNear = [](int pixels, int perInch, int expected) {
        return std::abs(pixels * 254.0 / perInch - expected) < 10; // a millimetre
    };
    if (!isNear(sheet.width, resolution.x, paper.width)
        || !isNear(sheet.height, resolution.y, paper.height))
        return nullptr;
    return dc;
}

/// @brief Prints all pages of a score.
/// @param printout The score.
/// @param dc       The printer.
/// @return False if there was a problem.
bool print(ScorePrintout& printout, wxPrinterDC& dc)
{
    if (!printout.SetUp(dc) || !dc.StartDoc(printout.GetTitle()))
        return false;
    bool isComplete = true;
    for (int page = 1; isComplete && printout.HasPage(page); ++page)
    {
        dc.StartPage();
        isComplete = printout.OnPrintPage(page);
        dc.EndPage();
    }
    dc.EndDoc();
    return isComplete;
}

/// @brief Reads a document as soon as the printer has finished it.
///
/// Windows writes the file in the background, after the program has printed everything.
/// @param path Path of the file.
/// @return The content of the file; empty if it is not finished in time.
std::string readWhenFinished(const wxString& path)
{
    const wxLogNull quiet; // the file cannot be opened while the printer writes it
    wxStopWatch sinceGrowth;
    wxFileOffset lastLength = 0;
    while (sinceGrowth.Time() < kPatience)
    {
        if (wxFile file; file.Open(path))
        {
            const wxFileOffset length = file.Length();
            if (length > 0)
            {
                std::string document(static_cast<std::size_t>(length), '\0');
                // Every PDF document ends with this mark, and perhaps a line break.
                const std::size_t end = document.size() - std::min<std::size_t>(document.size(), 16);
                if (file.Read(document.data(), document.size()) == length
                    && document.find("%%EOF", end) != std::string::npos)
                    return document;
            }
            if (length != lastLength)
            {
                lastLength = length;
                sinceGrowth.Start();
            }
        }
        wxMilliSleep(50);
    }
    return {};
}

/// @brief Encodes text for a PDF document.
/// @param text The text.
/// @return The text as PDF expects it.
std::string encode(const wxString& text)
{
    const wxScopedCharBuffer utf16 = text.mb_str(wxMBConvUTF16BE());
    return PdfUpdate::textString(std::string(utf16.data(), utf16.length()));
}
} // namespace

std::string create(const Score& score, const wxString& title)
{
    const wxString printer = findPrinter();
    if (printer.empty())
    {
        wxLogError("The printer \"Microsoft Print to PDF\" is missing. It can be added in the "
                   "Windows settings, under the optional features.");
        return {};
    }
    const TemporaryFile file;
    if (file.path().empty())
        return {};

    wxPrintData data;
    data.SetPrinterName(printer);
    data.SetFilename(file.path());
    const PaperSize paper = score.paper;
    std::unique_ptr<wxPrinterDC> dc = openPrinter(data, paper);
    const bool isLarger = !dc;
    for (PaperSize sheet : kLargeSheets)
    {
        if (paper.width > paper.height)
            std::swap(sheet.width, sheet.height);
        if (!dc && paper.width <= sheet.width && paper.height <= sheet.height)
            dc = openPrinter(data, sheet);
    }
    if (!dc)
    {
        wxLogError("The printer \"%s\" is not available for paper of this size.", printer);
        return {};
    }

    const wxString name =
        score.heading.title.empty() ? title : wxString::FromUTF8(score.heading.title);
    ScorePrintout printout(score, name);
    if (!print(printout, *dc))
        return {};
    std::string document = readWhenFinished(file.path());
    if (document.empty())
        return {};

    // The printer does not know the composer, and only writes titles in English correctly.
    PdfUpdate update(std::move(document));
    update.setProperties(encode(name), encode(wxString::FromUTF8(score.heading.composer)));
    constexpr double kPoints = 72 / 254.0; // in a tenth of a millimetre
    if (isLarger && !update.cropPages(paper.width * kPoints, paper.height * kPoints))
        wxLogWarning("The pages of the PDF are larger than the paper of the score.");
    return update.finish();
}
} // namespace pdf
