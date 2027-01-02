# Changes

<!-- Every paragraph is a single line, as GitHub keeps line breaks in the text of a release. -->

## v1.0.0

**This version is still under development and has not been released yet.** The changes below are already implemented; more will follow.

### New

- **Transposing instruments:** choose an instrument such as a trumpet in B♭, a horn in F or an alto saxophone for each voice under **Edit voices**. The notes stay as the player reads them, sound at the right pitch, and each staff has its own key signature.
- **Concert pitch:** this button on the Score tab shows all voices as they sound. It also turns a melody for the piano into a part for a trumpet; the help describes how.
- **Fingerings:** for a trumpet, cornet or flugelhorn in B♭, the valves to press can stand above the notes. Tick **Fingerings** for the voice under **Edit voices**.
- **Lyrics:** type or paste the text of a song with **Lyrics** on the Markings tab, in up to nine verses for each voice. Rastralo puts the syllables below the notes, draws hyphens and lines, and makes space where it is needed. The new demo "Amazing Grace" has three verses, and "Frère Jacques" now has its text.
- **MusicXML:** instruments and lyrics are saved, and also read from files of other programs.

### Changed

- **Edit voices** is less crowded: the volumes of all voices have moved to **Edit volumes** on the Sound tab, and the buttons **All** and **None** are now called **Show all** and **Show only the first**.

### Fixed

- **Transpose** could write a later key signature with too many sharps or flats, if the key changed from many flats to many sharps within the piece.

### Good to know

- Version 0.2.0 does not know transposing instruments. It plays their notes as they are written, so they sound too high or too low, and it loses the instruments when saving. It leaves out lyrics as well.

## v0.2.0

Two voices can now share a staff, the time, key and clef can change within a piece, and notes can have staccato, accents and similar signs. This is the first version that is not a beta.

### New

- **Changes within a piece:** the time signature, key signature and clef can change anywhere. Switch on **From here on** on the Score tab first, and your next choice starts at the selected note or the cursor.
- **Two voices on one staff:** for example a long note above faster ones, or soprano and alto of a choir. **Second voice** on the Score tab adds one.
- **Articulation:** staccato, staccatissimo, tenuto, accent and marcato, on the Markings tab. You also hear them when playing.
- **Following the music:** while playing, the sheet highlights the notes that you hear, and scrolls along.
- **MusicXML:** all of this is saved, and also read from files of other programs. Key changes, for example, no longer turn into accidentals.

### Good to know

- To update, install the new version over the old one.
- Version 0.1.0 does not know what is new here. It leaves such things out or simplifies them, so do not save these scores with it.
- Not possible yet: time signatures other than 4/4, 3/4, 2/4 and 6/8, lyrics, chord symbols, grace notes, ornaments, alto and tenor clefs, sounds other than the piano, and MIDI. The [README](https://github.com/Montimort/rastralo#limitations) has the full list.
- It needs Ubuntu 22.04 or later, a similar system, or Windows 10 or later, each with a 64-bit PC processor (x64).
- The setup for Windows is not signed, so Windows may warn that the publisher is unknown, or block the file. If nothing happens when you double-click it, right-click the file, choose **Properties**, tick **Unblock**, click **OK**, and start it again.

Something does not work? Please [report it](https://github.com/Montimort/rastralo/issues/new/choose).

## v0.1.0-BETA

The first public version of Rastralo, a small desktop editor for sheet music, for Linux and Windows.

### What it can do

- **Writing:** notes, chords, rests, triplets, ties and slurs, entered with the computer keyboard or a piano on the screen. Notes can be changed, copied and moved later, also in several voices at once.
- **Scores:** up to 64 voices with names, each on its own staff with a treble or bass clef; all key signatures; 4/4, 3/4, 2/4 and 6/8 time; upbeats. The whole score can be moved to another key.
- **Markings:** tempo, loudness, crescendo and decrescendo, fermatas, text, repeats with first and second endings, segno and coda.
- **Playing:** with the sound of a piano, from any note, following the tempo, loudness, repeats and jumps. Each voice has its own volume.
- **Printing and PDF:** with adjustable paper size, also for only some of the voices.
- **Files:** opens and saves MusicXML, and opens files from other programs. It tells you what it had to leave out, and does not overwrite their files.
- **Safety:** copies unsaved changes every two minutes, and offers to restore them after a crash.
- **Getting started:** five demos under **Open demo** on the File tab, and a help with `F1`.

### Good to know

- This is a beta, so keep copies of important scores.
- Not possible yet: changes of the time, key or clef within a piece, two voices on one staff, lyrics, chord symbols, grace notes, staccato and similar signs, sounds other than the piano, and MIDI. The [README](https://github.com/Montimort/rastralo/blob/v0.1.0-beta/README.md#limitations-of-the-beta) has the full list.
- It needs Ubuntu 22.04 or later, a similar system, or Windows 10 or later, each with a 64-bit PC processor (x64).
- The setup for Windows is not signed, so Windows may warn that the publisher is unknown, or block the file. If nothing happens when you double-click it, right-click the file, choose **Properties**, tick **Unblock**, click **OK**, and start it again.

Something does not work? Please [report it](https://github.com/Montimort/rastralo/issues/new/choose).
