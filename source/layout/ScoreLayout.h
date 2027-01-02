#pragma once

#include "core/Score.h"

#include <wx/geometry.h>
#include <wx/graphics.h>

#include <optional>
#include <string>
#include <vector>

/// @brief Arranges a score into systems for a given width and draws them.
///
/// Used for the screen as well as for paper. Coordinates start at the top left; their unit
/// is a tenth of the distance between two staff lines. Hidden voices are left out; a voice of
/// the layout is one of those that are shown, see voices().
class ScoreLayout
{
public:
    static constexpr double kSpace = 10;  ///< Distance between staff lines.
    static constexpr double kMargin = 36; ///< Space around the music; the brace is inside.

    /// @brief What the layout is for.
    enum class Purpose
    {
        Editing, ///< With an empty bar at the end, which does not affect the others.
        Print    ///< Without it, but with a final barline.
    };

    /// @brief An articulation at a note.
    struct PlacedArticulation
    {
        Articulation articulation = Articulation::Staccato; ///< The sign.
        double y = 0;        ///< Centre, relative to the lowest staff line.
        bool isAbove = true; ///< Whether it is above the note, or below.

        /// @brief Finds the edge that is further away from the note.
        /// @return Its height, relative to the lowest staff line.
        double outerY() const;
    };

    /// @brief A written symbol and its place within a system.
    struct PlacedPart
    {
        Part part;         ///< The symbol.
        double left = 0;   ///< Start of its column.
        double end = 0;    ///< Where the following note of the voice may start.
        double x = 0;      ///< Centre of the note head.
        int time = 0;      ///< In ticks from the start of the score.
        bool stemUp = true; ///< Direction of the stem.
        bool isJoined = false; ///< A rest that is not drawn itself, but as part of a JoinedRest.
        std::optional<double> beamedTip; ///< End of a stem at a beam; relative like in Beam.
        std::vector<PlacedArticulation> articulations; ///< From the note outwards.

        /// @name Room for the other voice on the staff
        /// @{
        int restShift = 0;         ///< How far a rest is above its usual place, like Pitch::step.
        double accidentalShift = 0; ///< How much further to the left the accidentals are.
        double dotShift = 0;       ///< How much further to the right the dots are.
        bool sharesHead = false;   ///< Whether the highest note has its head in common.
        /// @}
    };

    /// @brief A straight bar joining stems.
    ///
    /// The y coordinates are relative to the lowest staff line.
    struct Beam
    {
        int voice = 0;      ///< Index of the voice.
        double left = 0;    ///< Left end.
        double leftY = 0;   ///< Height of the outer edge at the left end.
        double right = 0;   ///< Right end.
        double rightY = 0;  ///< Height of the outer edge at the right end.
        bool stemUp = true; ///< Direction of the stems; the beam grows towards the heads.
    };

    /// @brief The number of a triplet, as far as it is within a bar.
    ///
    /// The y coordinate is relative to the lowest staff line.
    struct PlacedTriplet
    {
        int voice = 0;           ///< Index of the voice.
        double left = 0;         ///< Left end.
        double right = 0;        ///< Right end.
        double y = 0;            ///< Centre of the number, and height of the bracket.
        bool isAbove = true;     ///< Whether it is above the notes, or below.
        bool hasBracket = false; ///< Whether a bracket shows its notes, rather than a beam.
    };

    /// @brief A slur, as far as it is within a system.
    ///
    /// The y coordinates are relative to the lowest staff line.
    struct PlacedSlur
    {
        int voice = 0;     ///< Index of the voice.
        double left = 0;   ///< Left end.
        double leftY = 0;  ///< Height of the left end.
        double right = 0;  ///< Right end.
        double rightY = 0; ///< Height of the right end.
        double arch = 0;   ///< Height of the control points over its ends; negative for upwards.

        /// @brief Finds the inner edge of the slur.
        /// @param x Horizontal position between both ends.
        /// @return Its height there.
        double yAt(double x) const;
    };

    /// @brief A fermata above a note or rest.
    struct PlacedFermata
    {
        int voice = 0;         ///< Index of the voice.
        std::size_t event = 0; ///< Index of the event.
        double x = 0;          ///< Centre.
        double y = 0;          ///< Lower edge, relative to the lowest staff line.
    };

    /// @brief One of the signs above the bars. All are at System::markY.
    struct PlacedSign
    {
        MarkPlace place;  ///< The sign.
        double left = 0;  ///< Left end.
        double right = 0; ///< Right end.
    };

    /// @brief The bracket of an ending, or the piece of it in one system.
    struct PlacedEnding
    {
        MarkPlace place;     ///< The ending and its first measure.
        double left = 0;     ///< Left end.
        double right = 0;    ///< Right end.
        bool starts = false; ///< Whether it starts here, with its number.
        bool closes = false; ///< Whether it has a line down at its right end.
    };

    /// @brief A text that belongs to an event or to a sign.
    struct PlacedText
    {
        std::string text;      ///< The text in UTF-8.
        double left = 0;       ///< Left end.
        double width = 0;      ///< Space for it; it is drawn smaller if that is not enough.
        double y = 0;          ///< Centre; relative to the lowest staff line, or to the signs.
        int voice = -1;        ///< Index of the voice; negative if it belongs to a sign.
        std::size_t event = 0; ///< Index of the event.
        MarkPlace mark{};      ///< The sign, if it belongs to one.
    };

    /// @brief A fingering above a note. Those of a voice are in a straight line.
    struct PlacedFingering
    {
        std::string text;      ///< See fingeringOf().
        int voice = 0;         ///< Index of the voice.
        std::size_t event = 0; ///< Index of the event.
        double x = 0;          ///< Centre.
        double y = 0;          ///< Centre, relative to the lowest staff line.
    };

    /// @brief A syllable below or above its note.
    struct PlacedSyllable
    {
        std::string text;        ///< The syllable in UTF-8.
        int voice = 0;           ///< Index of the voice.
        std::size_t event = 0;   ///< Index of the event.
        int verse = 0;           ///< The verse, from 0.
        int row = 0;             ///< Its row within the system; see lyricsY().
        double x = 0;            ///< Centre.
        double width = 0;        ///< Space for it.
        bool isNumbered = false; ///< Whether the number of the verse is before it.
    };

    /// @brief The space between syllables of a word, or the line behind one that is held.
    struct PlacedLyricsLine
    {
        int voice = 0;         ///< Index of the voice.
        int row = 0;           ///< Its row within the system; see lyricsY().
        double left = 0;       ///< Left end.
        double right = 0;      ///< Right end.
        bool isHyphen = false; ///< Whether there are hyphens instead of a line.
    };

    /// @brief What a fermata, sign or text belongs to.
    struct Element
    {
        int voice = -1;        ///< Index of the voice in the layout; negative for a sign.
        std::size_t event = 0; ///< Index of the event.
        MarkPlace mark{};      ///< The sign, unless there is a voice.
        std::optional<int> verse{}; ///< The verse, if it is a syllable.
    };

    /// @brief Several bars of rest in all voices, written as one with their number.
    struct JoinedRest
    {
        std::size_t firstBar = 0; ///< Index of the first bar within the system.
        std::size_t bars = 0;     ///< Number of bars, at least two.
        double left = 0;          ///< Left end of the space for all of them.
        double right = 0;         ///< Right end of this space.
    };

    /// @brief A clef that is different from the one before.
    struct PlacedClef
    {
        int voice = 0;            ///< Index of the first voice on the staff.
        Clef clef = Clef::Treble; ///< The new clef.
        int time = 0;             ///< When it starts, in ticks from the start of the score.
        double x = 0;             ///< Centre.
    };

    /// @brief A key or time signature that is different from the one before, on all staves.
    ///
    /// If it starts with the next system, it is announced behind the last barline.
    struct PlacedSignature
    {
        int measure = 0;                        ///< Index of the first measure it applies to.
        double left = 0;                        ///< Left end.
        double right = 0;                       ///< Right end.
        bool changesKey = false; ///< Whether the key changes; see keyChangeOf().
        std::optional<TimeSignature> time{};    ///< The new time signature, if it changes.
    };

    /// @brief One line of music with a staff for each voice.
    struct System
    {
        double top = 0;    ///< Includes the space for ledger lines and the heading.
        double bottom = 0; ///< Includes the space below the last staff.
        std::vector<double> staffBottoms; ///< Lowest staff line, by voice; some share a staff.
        std::vector<double> dynamicYs;    ///< Centre of the loudness markings, by voice.
        double tempoY = 0;                ///< Centre of the tempo marks above the staves.
        double markY = 0;                 ///< Centre of the signs above the staves.
        double left = 0;                  ///< Left end of the staves; the names are before it.
        double right = 0;                 ///< The last barline.
        double staffRight = 0;            ///< Right end of the staves, behind PlacedSignature.
        std::vector<PlacedClef> clefs;    ///< Changes of the clefs, without those at the left end.
        std::vector<PlacedSignature> signatures; ///< The same for key and time signatures.
        std::vector<PlacedPart> parts;    ///< The symbols, ordered by measure and time.
        std::vector<Beam> beams;          ///< The beams of all voices.
        std::vector<PlacedTriplet> triplets; ///< The triplets of all voices.
        std::vector<PlacedSlur> slurs;    ///< The slurs of all voices.
        std::vector<PlacedFingering> fingerings; ///< The fingerings of all voices.
        std::vector<PlacedSyllable> syllables; ///< The lyrics of all voices.
        std::vector<PlacedLyricsLine> lyricsLines; ///< What connects them.
        std::vector<double> lyricsTops;   ///< Top of the first row of lyrics, by voice.
        std::vector<int> lyricsRows;      ///< Number of rows of lyrics, by voice.
        std::vector<PlacedFermata> fermatas; ///< The fermatas of all voices.
        std::vector<PlacedSign> signs;    ///< The signs above the bars.
        std::vector<PlacedSign> repeats;  ///< Starts and ends of repeats, across all staves.
        std::vector<PlacedEnding> endings; ///< The brackets of endings above the staves.
        double endingY = 0;               ///< Height of these brackets.
        std::vector<PlacedText> texts;    ///< The texts of events and signs.
        std::vector<double> barlines;     ///< Right end of each measure; joined ones share it.
        std::vector<JoinedRest> joinedRests; ///< Bars of rest that are joined.
        std::size_t firstMeasure = 0;     ///< Index of the first measure.
        std::optional<int> barNumber;     ///< Number of this one, if it is written above it.
        double contentLeft = 0;           ///< Start of the first measure.
    };

    /// @brief Events to be drawn in another colour.
    struct Highlight
    {
        int voice = 0;              ///< Index of the voice in the layout.
        std::size_t firstEvent = 0; ///< Index of the first event.
        std::size_t lastEvent = 0;  ///< Index of the last event, which is included.
        wxColour colour;            ///< The colour.
        std::optional<MarkPlace> mark{}; ///< A sign instead of events; the voice is negative then.

        /// @brief Tells whether a symbol belongs to these events.
        /// @param part The symbol.
        /// @return True if it does.
        bool contains(const Part& part) const
        {
            return part.voice == voice && part.event >= firstEvent && part.event <= lastEvent;
        }
    };

    /// @brief The place of notes that start together.
    struct Moment
    {
        std::size_t system = 0; ///< Index of the line of music.
        double x = 0;           ///< Centre of the note heads.

        /// @brief Compares two places.
        /// @param o The other place.
        /// @return True if both are the same.
        bool operator==(const Moment& o) const { return system == o.system && x == o.x; }
    };

    /// @brief Creates an empty layout without any systems, to be replaced later.
    ScoreLayout() = default;

    /// @brief Arranges the voices of a score that are shown.
    /// @param score   The score with all voices.
    /// @param width   Available width, including the margins.
    /// @param purpose What the layout is for.
    ScoreLayout(const Score& score, double width, Purpose purpose);

    /// @brief Finds a row of lyrics.
    /// @param system The line of music.
    /// @param voice  Index of the voice in the layout.
    /// @param row    The row, from 0.
    /// @return Its centre.
    static double lyricsY(const System& system, int voice, int row);

    /// @brief Gives access to the score.
    /// @return The score as it was arranged, without hidden voices.
    const Score& score() const { return m_score; }

    /// @brief Tells which voices are shown.
    /// @return For each voice of the layout, its index in the score with all voices.
    const std::vector<int>& voices() const { return m_voices; }

    /// @brief Finds the staff of a voice.
    /// @param voice Index in the score with all voices.
    /// @return Its voice in the layout; the first one if it is hidden.
    int staffOf(int voice) const;

    /// @brief Tells whether a voice is the first one on its staff.
    /// @param voice Index of the voice in the layout.
    /// @return False if it shares the staff of the voice above it.
    bool startsStaff(std::size_t voice) const
    {
        return !m_score.voices[voice].entry.sharesStaff;
    }

    /// @brief Finds the voice at a place on a staff that two of them may share.
    /// @param system    The line of music.
    /// @param voice     One of the voices on the staff.
    /// @param place     The place.
    /// @param preferred The voice to choose if none has a symbol there.
    /// @return A voice on the same staff.
    int voiceAt(const System& system, int voice, const wxPoint2DDouble& place,
                int preferred) const;

    /// @brief Finds a bar.
    /// @param system The line of music.
    /// @param x      A horizontal position.
    /// @return Index within the system; the closest one if the position is beside it.
    std::size_t barAt(const System& system, double x) const;

    /// @brief Finds the notes or rests that started last at a time.
    /// @param time Time in ticks from the start of the score.
    /// @return Their place; nothing if there are none.
    std::optional<Moment> momentAt(int time) const;

    /// @brief Finds where a bar starts. Those that are joined share their space evenly.
    /// @param system The line of music.
    /// @param bar    Index within the system.
    /// @return The x coordinate.
    double leftOf(const System& system, std::size_t bar) const;

    /// @brief Tells which staves belong to the same instrument.
    ///
    /// Each one with several staves has a brace, and several instruments share a bracket.
    /// @return The instruments, by voices of the layout. Hidden voices still decide on it.
    const std::vector<Instrument>& instruments() const { return m_instruments; }

    /// @brief Gives access to the lines of music.
    /// @return The systems from top to bottom, at least one.
    const std::vector<System>& systems() const { return m_systems; }

    /// @brief Tells the space needed for all systems below each other.
    /// @return Height including the margins.
    double height() const { return m_height; }

    /// @brief Tells where the music starts.
    /// @return Height above which everything belongs to the heading, or to the hint in the
    ///         margin.
    double headingBottom() const { return m_headingBottom; }

    /// @brief Finds the symbols that a frame drawn with the mouse touches.
    ///
    /// The centre of the symbol decides horizontally. Vertically, either the staff or a note
    /// has to be within the frame.
    /// @param system The line of music.
    /// @param frame  The frame.
    /// @return Indices into System::parts.
    std::vector<std::size_t> partsWithin(const System& system, const wxRect2DDouble& frame) const;

    /// @brief Finds the fermata, sign, repeat, ending or text at a place.
    /// @param system The line of music.
    /// @param place  The place.
    /// @return What it belongs to, or nothing.
    std::optional<Element> elementAt(const System& system, const wxPoint2DDouble& place) const;

    /// @brief Finds the height of a note.
    /// @param system The line of music.
    /// @param voice  Index of the voice.
    /// @param step   Diatonic position, see Pitch::step.
    /// @param time   When it starts, in ticks from the start of the score, for the clef.
    /// @return Centre of the note head.
    double yOf(const System& system, int voice, int step, int time = 0) const;

    /// @brief Draws one line of music. The first one includes the heading.
    /// @param gc         Where to draw.
    /// @param index      Index of the system.
    /// @param highlights Events to be drawn in another colour.
    void drawSystem(wxGraphicsContext& gc, std::size_t index,
                    const std::vector<Highlight>& highlights = {}) const;

private:
    /// @brief The space that the symbols of a voice need beyond their staff.
    struct StaffNeeds
    {
        double above = 0;         ///< Space above the staff.
        double below = 0;         ///< Space below the staff.
        bool hasDynamics = false; ///< Whether there are loudness markings or hairpins.
    };

    /// @brief Finds the space that a line of music needs around its staves.
    /// @param system The line, with its symbols and beams.
    /// @return The space for each voice.
    std::vector<StaffNeeds> staffNeeds(const System& system) const;

    /// @brief Finds the room for the names before the staves.
    /// @return The width, including that for brace and bracket; 0 if there are no names.
    double namesWidth() const;

    /// @brief Tells whether an instrument has several staves.
    /// @param instrument The instrument.
    /// @return True if it needs a brace.
    bool hasBrace(const Instrument& instrument) const;

    /// @brief Tells whether two voices are on the same staff.
    /// @param a Index of a voice.
    /// @param b Index of another or the same voice.
    /// @return True if they are.
    bool isSameStaff(int a, int b) const
    {
        return m_staves[static_cast<std::size_t>(a)] == m_staves[static_cast<std::size_t>(b)];
    }

    /// @brief Moves the rests of a bar out of the way of the other voice on their staff.
    /// @param system    Contains the symbols, with their sides.
    /// @param firstPart Index of the first symbol of the bar in System::parts.
    void shiftRests(System& system, std::size_t firstPart) const;

    /// @brief Places the articulations of a note, once its stem is known.
    /// @param placed The symbol, which receives them.
    void placeArticulations(PlacedPart& placed) const;

    /// @brief Tells on which side of its note a tie is.
    /// @param placed The note.
    /// @return True if it is above.
    static bool isTieAbove(const PlacedPart& placed)
    {
        return placed.part.side == Side::Alone ? !placed.stemUp : placed.part.side == Side::Upper;
    }

    /// @brief Finds the space between the names and the staves.
    /// @return The width.
    double nameGap() const;

    /// @brief Draws the names of the voices.
    /// @param gc     Where to draw.
    /// @param system The line of music.
    void drawNames(wxGraphicsContext& gc, const System& system) const;

    /// @brief Finds the pitch on the lowest staff line at a symbol.
    /// @param placed The symbol, with its time.
    /// @return Diatonic position, see Pitch::step.
    int bottomStepAt(const PlacedPart& placed) const;

    /// @brief Finds the place for the signatures that change at a measure.
    /// @param measure Index of the measure.
    /// @return What to draw, with its width from 0 on; the width is 0 if nothing changes.
    PlacedSignature signatureOf(std::size_t measure) const;

    /// @brief How a change of the key signature is written on a staff.
    struct KeyChange
    {
        KeySignature key;         ///< What to draw: the new one, or the old one if cancelled.
        bool isCancelled = false; ///< Whether it is drawn with naturals.
    };

    /// @brief Finds out how the key signature changes on the staff of a voice.
    /// @param voice   Index of the voice.
    /// @param measure Index of the measure where the key changes.
    /// @return What to draw.
    KeyChange keyChangeOf(std::size_t voice, int measure) const;

    /// @brief Finds the space for the key signatures at the left end of a system.
    /// @param measure Index of the first measure of the system.
    /// @return Width of the widest one of all staves.
    double keyWidthAt(int measure) const;

    /// @brief Places the clefs that change at the end of a measure, before its barline.
    ///
    /// These are the ones that apply to the next measure, or start after the last note.
    /// @param system  Receives the clefs.
    /// @param measure The measure.
    /// @param number  Index of the measure.
    /// @param right   Right end of the space for them.
    void placeLastClefs(System& system, const Measure& measure, std::size_t number,
                        double right) const;

    /// @brief Draws the clefs at the left end, the signatures and all their changes.
    /// @param gc     Where to draw.
    /// @param system The line of music.
    void drawSignatures(wxGraphicsContext& gc, const System& system) const;

    /// @brief Finds the event that a symbol belongs to.
    /// @param part The symbol.
    /// @return The event.
    const Event& eventOf(const Part& part) const;

    /// @brief Finds the bars of rest that can be joined.
    /// @param measures All measures.
    /// @param printed  Number of measures without the empty one for editing.
    /// @return For each measure the number of those that are joined from there on, usually 1.
    std::vector<std::size_t> joinRests(const std::vector<Measure>& measures,
                                       std::size_t printed) const;

    /// @brief Places several bars of rest that are joined.
    ///
    /// Their symbols are spread over the space for the cursor and the mouse.
    /// @param system   Receives the rests and barlines.
    /// @param measures All measures.
    /// @param first    Index of the first one.
    /// @param bars     Number of bars.
    /// @param left     Left end of the space.
    /// @param right    Right end of the space.
    /// @param barline  The barline behind it.
    void placeJoinedRest(System& system, const std::vector<Measure>& measures, std::size_t first,
                         std::size_t bars, double left, double right, double barline) const;

    /// @brief Finds the colour of a symbol.
    /// @param part       The symbol.
    /// @param highlights Events to be drawn in another colour.
    /// @return The colour.
    static wxColour colourOf(const Part& part, const std::vector<Highlight>& highlights);

    /// @brief Draws the bars of rest that are joined.
    /// @param gc         Where to draw.
    /// @param system     The line of music.
    /// @param highlights Events to be drawn in another colour.
    void drawJoinedRests(wxGraphicsContext& gc, const System& system,
                         const std::vector<Highlight>& highlights) const;

    /// @brief Places the notes of one measure.
    /// @param system  Receives the notes and beams.
    /// @param measure The measure.
    /// @param number  Index of the measure.
    /// @param x       Where the first note starts.
    /// @param scale   How far to spread the notes; 1 for the natural width.
    void placeMeasure(System& system, const Measure& measure, std::size_t number, double x,
                      double scale) const;

    /// @brief Places the beams of a group and adjusts its stems.
    /// @param system Contains the notes and receives the beams.
    /// @param group  Indices into System::parts.
    void placeBeams(System& system, const std::vector<std::size_t>& group) const;

    /// @brief Finds the end of a stem.
    /// @param placed A note that has one.
    /// @return Its height, relative to the lowest staff line.
    double stemTip(const PlacedPart& placed) const;

    /// @brief Finds the points that a slur has to go around.
    /// @param placed The symbol.
    /// @param above  Whether the slur is above the notes, or below.
    /// @return The outermost points on this side, relative to the lowest staff line.
    std::vector<wxPoint2DDouble> outline(const PlacedPart& placed, bool above) const;

    /// @brief Places the number of a triplet.
    /// @param system Contains the notes and beams, and receives the number.
    /// @param parts  Indices into System::parts of the symbols of the triplet, within one bar.
    void placeTriplet(System& system, const std::vector<std::size_t>& parts) const;

    /// @brief Draws the numbers and brackets of the triplets.
    /// @param gc     Where to draw.
    /// @param system The line of music.
    void drawTriplets(wxGraphicsContext& gc, const System& system) const;

    /// @brief Places the slurs of a system, clear of its notes, stems and beams.
    /// @param system Contains the notes and receives the slurs.
    /// @param slurs  The slurs of each voice.
    void placeSlurs(System& system, const std::vector<std::vector<Slur>>& slurs) const;

    /// @brief Finds the free space above a voice.
    /// @param system The notes, slurs, fingerings, fermatas and texts placed so far.
    /// @param voice  Index of the voice.
    /// @param left   Left end of the space.
    /// @param right  Right end of the space.
    /// @return Its lower edge, relative to the lowest staff line; at least above the staff.
    double freeAbove(const System& system, int voice, double left, double right) const;

    /// @brief Places the fingerings, in a straight line for each voice.
    /// @param system Contains the notes and slurs, and receives the fingerings.
    void placeFingerings(System& system) const;

    /// @brief Places the lyrics horizontally.
    /// @param system Contains the notes and barlines, and receives the lyrics.
    void placeLyrics(System& system) const;

    /// @brief Draws the lyrics.
    /// @param gc         Where to draw.
    /// @param system     The line of music.
    /// @param highlights The events in other colours.
    void drawLyrics(wxGraphicsContext& gc, const System& system,
                    const std::vector<Highlight>& highlights) const;

    /// @brief Places the fermatas, and the texts of notes and rests above everything else.
    /// @param system Contains the notes, slurs and fingerings, and receives the fermatas and texts.
    void placeAnnotations(System& system) const;

    /// @brief Places the repeats, and the signs above the bars and their texts horizontally.
    /// @param system Contains the barlines, and receives the repeats, signs and texts.
    /// @return Height of the texts above the signs.
    double placeSigns(System& system) const;

    /// @brief Places the brackets of the endings horizontally.
    /// @param system Contains the barlines, and receives the brackets.
    void placeEndings(System& system) const;

    /// @brief Draws the signs, repeats, endings, fermatas and all texts.
    /// @param gc         Where to draw.
    /// @param system     The line of music.
    /// @param highlights Events and signs to be drawn in another colour.
    void drawAnnotations(wxGraphicsContext& gc, const System& system,
                         const std::vector<Highlight>& highlights) const;

    /// @brief Draws the ties that start at a symbol, or lead to it from the previous system.
    /// @param gc     Where to draw.
    /// @param system The line of music.
    /// @param index  Index into System::parts; not a rest.
    /// @param headX  Centres of the note heads, by pitch.
    void drawTies(wxGraphicsContext& gc, const System& system, std::size_t index,
                  const std::vector<double>& headX) const;

    /// @brief Finds the space that a repeat takes from the notes of a measure.
    /// @param number Index of the measure.
    /// @param mark   Either the start or the end of a repeat.
    /// @return The natural width; 0 if it is not there.
    double repeatWidth(std::size_t number, Mark mark) const;

    /// @brief Calculates the width of a measure that is neither stretched nor squeezed.
    /// @param measure The measure.
    /// @param number  Index of the measure, for its signs.
    /// @return The width.
    double naturalWidth(const Measure& measure, std::size_t number) const;

    /// @brief Draws the text above the music, or a hint if there is none when editing.
    /// @param gc Where to draw.
    void drawHeading(wxGraphicsContext& gc) const;

    /// @brief Draws the hairpins within a system.
    /// @param gc     Where to draw.
    /// @param system The line of music.
    void drawHairpins(wxGraphicsContext& gc, const System& system) const;

    /// @brief Finds where something at a time belongs, even if no note starts there.
    /// @param system The line of music.
    /// @param time   Time in ticks from the start of the score.
    /// @return The x coordinate.
    double xOf(const System& system, int time) const;

    /// @brief Draws the tempo marks above a system.
    /// @param gc     Where to draw.
    /// @param system The line of music.
    void drawTempos(wxGraphicsContext& gc, const System& system) const;

    /// @brief Draws the loudness markings below the staves.
    /// @param gc     Where to draw.
    /// @param system The line of music.
    void drawDynamics(wxGraphicsContext& gc, const System& system) const;

    /// @brief Draws a note, chord or rest with everything attached to it.
    /// @param gc     Where to draw.
    /// @param system The line of music.
    /// @param index  Index into System::parts.
    /// @param colour The colour.
    void drawPart(wxGraphicsContext& gc, const System& system, std::size_t index,
                  const wxColour& colour) const;

    Score m_score;                        ///< The score as it was arranged.
    std::vector<int> m_voices;            ///< See voices().
    std::vector<Instrument> m_instruments; ///< See instruments().
    std::vector<int> m_staves;            ///< Index of the staff, by voice.
    std::vector<bool> m_hasDynamicsAbove; ///< Whether loudness markings are above, by voice.
    std::vector<bool> m_hasLyricsAbove; ///< Whether the lyrics of a voice are above its staff.
    std::vector<std::vector<Side>> m_sides; ///< Where a voice makes room, by voice and event.
    bool m_hasHiddenVoices = false;       ///< Whether voices of the score are left out.
    Purpose m_purpose = Purpose::Editing; ///< What the layout is for.
    std::vector<System> m_systems;        ///< The lines of music.
    double m_width = 0;                   ///< Available width, including the margins.
    double m_height = 0;                  ///< Height of everything.
    double m_headingBottom = 0;           ///< Where the music starts.
};
