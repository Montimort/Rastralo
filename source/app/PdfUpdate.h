#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <utility>
#include <vector>

/// @brief Corrects a finished PDF document by appending new versions of some of its objects.
///
/// This only understands documents that are written as plainly as those of "Microsoft Print to
/// PDF". Others stay as they are.
class PdfUpdate
{
public:
    /// @brief Reads the end of a document, which tells where everything is.
    /// @param document The content of the file.
    explicit PdfUpdate(std::string document);

    /// @brief Replaces the title, the author and the program that created the document.
    /// @param title  The title, encoded with textString().
    /// @param author The author, encoded with textString().
    void setProperties(const std::string& title, const std::string& author);

    /// @brief Cuts all pages to a smaller size, and keeps what is in their centre.
    /// @param width  The new width in points.
    /// @param height The new height in points.
    /// @return False if the pages were not found.
    bool cropPages(double width, double height);

    /// @brief Finishes the document.
    /// @return The content of the file with the corrections.
    std::string finish() const;

    /// @brief Encodes text for a document.
    /// @param utf16 The text in UTF-16, with the high byte first.
    /// @return The text as PDF expects it.
    static std::string textString(const std::string& utf16);

private:
    /// @brief Finds an object.
    /// @param number Number of the object.
    /// @return Its content without the frame around it; nothing if it is not there.
    std::optional<std::string> object(const std::string& number) const;

    std::string m_document; ///< The original document.
    std::string m_info;     ///< Number of the object with the title; empty if unknown.
    std::string m_root;     ///< Number of the object that everything starts from.
    std::string m_size;     ///< One more than the highest number of an object.
    std::string m_xref;     ///< Position of the table with the positions of the objects.
    /// Numbers and new contents of the changed objects.
    std::vector<std::pair<std::string, std::string>> m_changes;
};
