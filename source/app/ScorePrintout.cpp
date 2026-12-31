#include "app/ScorePrintout.h"

#include <wx/dcprint.h>
#include <wx/graphics.h>
#include <wx/math.h>
#include <wx/paper.h>

#include <algorithm>
#include <memory>

ScorePrintout::ScorePrintout(const Score& score, const wxString& title)
    : wxPrintout(title), m_pages(score)
{
}

void ScorePrintout::choosePaper(wxPrintData& data, PaperSize paper)
{
    // Both are for the upright sheet: known sizes in tenths of a millimetre, others in whole ones.
    const wxSize sheet(std::min(paper.width, paper.height), std::max(paper.width, paper.height));
    data.SetOrientation(paper.width > paper.height ? wxLANDSCAPE : wxPORTRAIT);
    data.SetPaperSize({wxRound(sheet.x / 10.0), wxRound(sheet.y / 10.0)});
    data.SetPaperId(wxThePrintPaperDatabase->GetSize(sheet)); // or none, for others
}

bool ScorePrintout::HasPage(int page)
{
    return page >= 1 && page <= static_cast<int>(m_pages.pageCount());
}

void ScorePrintout::GetPageInfo(int* minPage, int* maxPage, int* fromPage, int* toPage)
{
    *minPage = *fromPage = 1;
    *maxPage = *toPage = static_cast<int>(m_pages.pageCount());
}

bool ScorePrintout::OnPrintPage(int page)
{
    const auto* dc = dynamic_cast<const wxPrinterDC*>(GetDC());
    if (!dc || !HasPage(page))
        return false;
    const std::unique_ptr<wxGraphicsContext> gc(wxGraphicsContext::Create(*dc));
    if (!gc)
        return false;

    // Another paper may have been chosen in the dialog: then the page is centred, and
    // made smaller if needed.
    const wxRect paper = GetPaperRectPixels();
    // As in the PDF export, a background avoids that many symbols take very long.
    gc->SetPen(*wxTRANSPARENT_PEN);
    gc->SetBrush(*wxWHITE_BRUSH);
    gc->DrawRectangle(paper.x, paper.y, paper.width, paper.height);
    int resolutionX = 0, resolutionY = 0;
    GetPPIPrinter(&resolutionX, &resolutionY);
    const double width = m_pages.width() * resolutionX / 72;
    const double height = m_pages.height() * resolutionY / 72;
    double fit = std::min(paper.width / width, paper.height / height);
    if (fit > 0.99)
        fit = 1; // only rounded differently
    gc->Translate(paper.x + (paper.width - width * fit) / 2,
                  paper.y + (paper.height - height * fit) / 2);
    gc->Scale(fit * m_pages.scale() * resolutionX / 72, fit * m_pages.scale() * resolutionY / 72);
    m_pages.drawPage(*gc, static_cast<std::size_t>(page) - 1);
    return true;
}
