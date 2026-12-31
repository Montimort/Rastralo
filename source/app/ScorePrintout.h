#pragma once

#include "layout/PageLayout.h"

#include <wx/cmndata.h>
#include <wx/print.h>

/// @brief Prints a score with the same pages as on the screen and in the PDF.
class ScorePrintout : public wxPrintout
{
public:
    /// @brief Prepares a score for printing.
    /// @param score The score.
    /// @param title Names the print job.
    ScorePrintout(const Score& score, const wxString& title);

    /// @brief Suggests the paper of a score in the print dialog.
    /// @param data  The print settings to change.
    /// @param paper The paper of the score.
    static void choosePaper(wxPrintData& data, PaperSize paper);

    /// @brief Tells whether a page exists.
    /// @param page Number of the page, starting at 1.
    /// @return True if it can be printed.
    bool HasPage(int page) override;

    /// @brief Tells which pages can be printed, and which ones are by default.
    /// @param[out] minPage  Number of the first page.
    /// @param[out] maxPage  Number of the last page.
    /// @param[out] fromPage First page to print by default.
    /// @param[out] toPage   Last page to print by default.
    void GetPageInfo(int* minPage, int* maxPage, int* fromPage, int* toPage) override;

    /// @brief Prints a page.
    ///
    /// On other paper than that of the score, the page is centred, and made smaller if it
    /// does not fit.
    /// @param page Number of the page, starting at 1.
    /// @return False if printing should stop because of a problem.
    bool OnPrintPage(int page) override;

private:
    PageLayout m_pages; ///< The pages to print.
};
