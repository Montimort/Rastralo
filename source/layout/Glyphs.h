#pragma once

#include "core/Score.h"

#include <wx/graphics.h>

/// @brief Music symbols drawn as vector shapes, so no music font is needed.
///
/// The parameter "sp" is always the distance between two staff lines; it sets the size.
/// Call setColour() before drawing.
namespace glyphs
{
/// @brief Half the width of a note head, in staff spaces.
constexpr double kHeadHalfWidth = 0.62;

/// @brief Chooses the colour of the following symbols.
/// @param gc     Where to draw.
/// @param colour Colour of lines and filled shapes.
/// @param sp     Distance between two staff lines, which decides on the line width.
void setColour(wxGraphicsContext& gc, const wxColour& colour, double sp);

/// @brief Draws a note head: open for whole and half notes, otherwise filled.
/// @param gc          Where to draw.
/// @param x           Centre of the head.
/// @param y           Centre of the head.
/// @param sp          Distance between two staff lines.
/// @param denominator Note value, for example 4 for a quarter note.
void noteHead(wxGraphicsContext& gc, double x, double y, double sp, int denominator);

/// @brief Finds the position of the stem for a note head.
/// @param x  Centre of the head.
/// @param sp Distance between two staff lines.
/// @param up Whether the stem points up, on the right of the head.
/// @return The x coordinate of the stem.
double stemX(double x, double sp, bool up);

/// @brief Draws a stem including its flags.
/// @param gc          Where to draw.
/// @param x           Centre of the note head.
/// @param startY      End of the stem at the head.
/// @param tipY        The other end, where the flags are.
/// @param sp          Distance between two staff lines.
/// @param up          Whether the stem points up.
/// @param denominator Note value, which decides on the number of flags.
void stem(wxGraphicsContext& gc, double x, double startY, double tipY, double sp, bool up,
          int denominator);

/// @brief Draws the dot of a dotted note or rest.
/// @param gc Where to draw.
/// @param x  Centre of the dot.
/// @param y  Centre of the dot.
/// @param sp Distance between two staff lines.
void dot(wxGraphicsContext& gc, double x, double y, double sp);

/// @brief Draws a sharp, flat or natural sign.
/// @param gc    Where to draw.
/// @param x     Centre of the sign.
/// @param y     Height of the note that it belongs to.
/// @param sp    Distance between two staff lines.
/// @param alter Positive for a sharp, negative for a flat, 0 for a natural.
void accidental(wxGraphicsContext& gc, double x, double y, double sp, int alter);

/// @brief Draws a rest.
/// @param gc          Where to draw.
/// @param x           Centre of the rest.
/// @param y           The middle staff line.
/// @param sp          Distance between two staff lines.
/// @param denominator Length, for example 4 for a quarter rest.
void rest(wxGraphicsContext& gc, double x, double y, double sp, int denominator);

/// @brief Draws a clef.
/// @param gc          Where to draw.
/// @param x           Centre of the clef.
/// @param staffBottom The lowest staff line.
/// @param sp          Distance between two staff lines.
/// @param clef        Treble or bass.
void clef(wxGraphicsContext& gc, double x, double staffBottom, double sp, Clef clef);

/// @brief Draws the brace that joins several staves.
/// @param gc     Where to draw.
/// @param x      Right edge of the brace.
/// @param top    Upper end.
/// @param bottom Lower end.
/// @param sp     Distance between two staff lines.
void brace(wxGraphicsContext& gc, double x, double top, double bottom, double sp);

/// @brief Draws the bracket that joins the staves of several instruments.
/// @param gc     Where to draw.
/// @param x      Right edge of its thick line; its tips go on to the right.
/// @param top    Upper line of the first staff.
/// @param bottom Lower line of the last staff.
/// @param sp     Staff line distance.
void bracket(wxGraphicsContext& gc, double x, double top, double bottom, double sp);

/// @brief Draws a crescendo or diminuendo, or a piece of one.
/// @param gc           Where to draw.
/// @param left         Left end.
/// @param right        Right end.
/// @param y            Centre line.
/// @param leftOpening  Half the distance between the two lines at the left end.
/// @param rightOpening Half the distance between the two lines at the right end.
/// @param sp           Distance between two staff lines.
void hairpin(wxGraphicsContext& gc, double left, double right, double y, double leftOpening,
             double rightOpening, double sp);

/// @brief Draws an articulation.
/// @param gc           Where to draw.
/// @param articulation The sign.
/// @param x            Centre of the sign.
/// @param y            Centre of the sign.
/// @param sp           Distance between two staff lines.
/// @param isAbove      Whether it is above its note; some are upside down below it.
void articulation(wxGraphicsContext& gc, Articulation articulation, double x, double y, double sp,
                  bool isAbove);

/// @brief Tells how much space an articulation needs, including the thickness of its lines.
/// @param articulation The sign.
/// @param sp           Distance between two staff lines.
/// @return Half its height.
double articulationHalfHeight(Articulation articulation, double sp);

/// @brief Draws a fermata: an arc over a dot.
/// @param gc     Where to draw.
/// @param x      Centre of the sign.
/// @param bottom Lower edge of the sign.
/// @param sp     Distance between two staff lines.
void fermata(wxGraphicsContext& gc, double x, double bottom, double sp);

/// @brief Draws a segno, the sign that "D.S." jumps back to.
/// @param gc Where to draw.
/// @param x  Centre of the sign.
/// @param y  Centre of the sign.
/// @param sp Distance between two staff lines.
void segno(wxGraphicsContext& gc, double x, double y, double sp);

/// @brief Draws a coda sign.
/// @param gc Where to draw.
/// @param x  Centre of the sign.
/// @param y  Centre of the sign.
/// @param sp Distance between two staff lines.
void coda(wxGraphicsContext& gc, double x, double y, double sp);

/// @brief Draws the lines at the start or the end of a repeat, a thick and a thin one.
/// @param gc      Where to draw.
/// @param x       Centre of the thick line, where a usual barline would be.
/// @param top     Upper end.
/// @param bottom  Lower end.
/// @param sp      Distance between two staff lines.
/// @param isStart Whether the thin line is on the right, for the start of a repeat.
void repeatLines(wxGraphicsContext& gc, double x, double top, double bottom, double sp,
                 bool isStart);

/// @brief Draws the two dots of a repeat in one staff.
/// @param gc          Where to draw.
/// @param x           The same as for repeatLines().
/// @param staffBottom The lowest staff line.
/// @param sp          Distance between two staff lines.
/// @param isStart     Whether the dots are on the right, for the start of a repeat.
void repeatDots(wxGraphicsContext& gc, double x, double staffBottom, double sp, bool isStart);

/// @brief Draws a rest for several bars, with their number above the staff.
/// @param gc          Where to draw.
/// @param left        Left end.
/// @param right       Right end.
/// @param staffBottom The lowest staff line.
/// @param sp          Distance between two staff lines.
/// @param bars        Number of bars.
/// @param colour      Colour of the rest and the number.
void joinedRest(wxGraphicsContext& gc, double left, double right, double staffBottom, double sp,
                std::size_t bars, const wxColour& colour);

/// @brief Finds the space that a key signature takes.
/// @param key The key signature.
/// @return Width in staff spaces, 0 if it has no sharps or flats.
double keySignatureWidth(KeySignature key);

/// @brief Draws the sharps or flats of a key signature.
/// @param gc          Where to draw.
/// @param left        Left end.
/// @param staffBottom The lowest staff line.
/// @param sp          Distance between two staff lines.
/// @param clef        The clef, which decides about their heights.
/// @param key         The key signature.
/// @param isCancelled Whether to draw naturals instead, as it does not apply any more.
void keySignature(wxGraphicsContext& gc, double left, double staffBottom, double sp, Clef clef,
                  KeySignature key, bool isCancelled = false);

/// @brief Draws a smaller clef, for a change within a line of music.
/// @param gc          Where to draw.
/// @param x           Centre of the clef.
/// @param staffBottom The lowest staff line.
/// @param sp          Distance between two staff lines.
/// @param clef        Treble or bass.
void smallClef(wxGraphicsContext& gc, double x, double staffBottom, double sp, Clef clef);

/// @brief Draws a time signature.
/// @param gc          Where to draw.
/// @param x           Centre of the digits.
/// @param staffBottom The lowest staff line.
/// @param sp          Distance between two staff lines.
/// @param time        The time signature.
/// @param colour      Colour of the digits, which are drawn as text.
void timeSignature(wxGraphicsContext& gc, double x, double staffBottom, double sp,
                   TimeSignature time, const wxColour& colour);
} // namespace glyphs
