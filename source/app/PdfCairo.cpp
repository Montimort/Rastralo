// Creates PDF documents with Cairo, which wxGTK uses anyway.
#include "app/PdfExport.h"

#include "layout/PageLayout.h"

#include <wx/graphics.h>

#include <cairo-pdf.h>

#include <memory>

namespace pdf
{
namespace
{
/// @brief Receives a piece of the document from the graphics library.
/// @param document The std::string to append it to.
/// @param data     The bytes.
/// @param length   Number of bytes.
/// @return Always success.
cairo_status_t append(void* document, const unsigned char* data, unsigned int length)
{
    static_cast<std::string*>(document)->append(reinterpret_cast<const char*>(data), length);
    return CAIRO_STATUS_SUCCESS;
}
} // namespace

std::string create(const Score& score, const wxString& title)
{
    const PageLayout pages(score);

    std::string document;
    const std::unique_ptr<cairo_surface_t, decltype(&cairo_surface_destroy)> surface(
        cairo_pdf_surface_create_for_stream(append, &document, pages.width(), pages.height()),
        cairo_surface_destroy);
    cairo_pdf_surface_set_metadata(surface.get(), CAIRO_PDF_METADATA_TITLE,
                                   score.heading.title.empty() ? title.utf8_string().c_str()
                                                               : score.heading.title.c_str());
    cairo_pdf_surface_set_metadata(surface.get(), CAIRO_PDF_METADATA_AUTHOR,
                                   score.heading.composer.c_str());
    cairo_pdf_surface_set_metadata(surface.get(), CAIRO_PDF_METADATA_CREATOR, "Rastralo");
    const std::unique_ptr<cairo_t, decltype(&cairo_destroy)> cairo(cairo_create(surface.get()),
                                                                  cairo_destroy);
    cairo_scale(cairo.get(), pages.scale(), pages.scale());

    wxGraphicsRenderer* renderer = wxGraphicsRenderer::GetCairoRenderer();
    for (std::size_t page = 0; page < pages.pageCount(); ++page)
    {
        // Cairo keeps track of the area that has been drawn on. Unless a background covers
        // everything, that gets very slow with thousands of symbols on a page.
        cairo_save(cairo.get());
        cairo_set_source_rgb(cairo.get(), 1, 1, 1);
        cairo_paint(cairo.get());
        cairo_restore(cairo.get());

        {
            const std::unique_ptr<wxGraphicsContext> gc(
                renderer ? renderer->CreateContextFromNativeContext(cairo.get()) : nullptr);
            if (!gc)
                return {};
            pages.drawPage(*gc, page);
        }
        cairo_show_page(cairo.get());
    }

    cairo_surface_finish(surface.get());
    if (cairo_status(cairo.get()) != CAIRO_STATUS_SUCCESS
        || cairo_surface_status(surface.get()) != CAIRO_STATUS_SUCCESS)
        return {};
    return document;
}
} // namespace pdf
