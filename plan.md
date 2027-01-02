# Plan: transposing instruments

For [issue #35](https://github.com/Montimort/Rastralo/issues/35), planned for version 1.0.0.

## Goal

- Each voice can have an instrument, such as "Trumpet in B♭".
- Playing sounds right: a written C of this trumpet sounds as B♭.
- Each voice has the key signature that its player reads. If the piano is in B♭ major, the trumpet
  part is in C major.
- MusicXML files keep the instruments, also those from other programs.
- A switch shows the whole score either in written pitch, as the players read it, or in concert
  pitch, as it sounds.

Not part of this: fingerings. They build on the instrument of a voice and come later.

## Approach

**Notes are stored the way they are shown.** In written pitch, a voice contains what its player
reads. Switching to concert pitch converts the notes, in one step that can be undone. The layout,
note entry, ties and accidentals keep working almost as they are; only the sound and the key
signature need to know about the instrument.

**There is one key for the piece.** `Score::key` and `Score::keyChanges` stay in concert pitch. The
key of each voice is derived from them, so that keys cannot contradict each other.

## Decisions to make

Both are still open. The steps below assume the recommendations.

1. **Which key does the Score tab show and set?**
   - Recommended: the one on the staff of the selected voice. With the trumpet selected, the user
     chooses C major, and the piano gets B♭ major.
   - Alternative: always the concert key.
2. **What do the on-screen piano and the letters enter in written pitch?**
   - Recommended: the written note. The user presses C, sees C and hears B♭, as on the trumpet. To
     enter a melody from a piano book, they switch to concert pitch first.
   - Alternative: the sounding note.

## Steps

Each step in `core`, `layout` and `musicxml` gets its tests along with it.

### 0. Protect what is there

- [ ] Add a test that a score without instruments is saved exactly as before.

### 1. Instruments and keys (`core/Score`)

- [ ] Add a table of instruments with their name, the distance in semitones from the written to the
      sounding note, and their standard sound in MusicXML:
  - trumpet, cornet, flugelhorn and clarinet in B♭, clarinet in A, horn in F
  - soprano, alto, tenor and baritone saxophone
  - piccolo, guitar and double bass, which only differ by an octave
  - general entries such as "Other in B♭", for instruments that are not listed
- [ ] Add the instrument to `VoiceEntry`; "sounds as written" is the default. The type needs another
      name than `Instrument`, which already stands for voices that belong together.
- [ ] Let two voices on one staff always have the same instrument, as with the clef (`tidyStaves()`).
- [ ] Add `Score::isConcertPitch`.
- [ ] Add the key of a voice at a measure. Write keys with more than seven sharps or flats the other
      way round, as `Editor::transposeTo()` does.
- [ ] Use the key of the voice in `buildMeasures()`, and copy the new setting in `sheetOf()`.

### 2. Playing (`core/Playback`, `app/MainFrame`)

- [ ] Shift the notes of each voice to their sounding pitch in `planPlayback()`.
- [ ] Do the same for the note heard when entering or selecting it (`MainFrame::playCurrent()`).

### 3. Editing (`core/Editor`)

- [ ] Take the conversion of pitches out of `transposeTo()`, to use it in several places.
- [ ] Keep the sound when the instrument of a voice changes (`setVoices()`), when switching between
      written and concert pitch, and when pasting into a voice with another instrument.
- [ ] Use the key of the voice in `inputKey()`, `setKey()`, `transpose()` and `transposeTo()`.
- [ ] Check the range of the piano against the sounding note.

### 4. Drawing (`layout/ScoreLayout`)

- [ ] Draw the key signature of each staff, at the start of a line and where the key changes,
      including the naturals that cancel an old one.
- [ ] Let the widest key signature set the space, so that the notes of all staves stay aligned.

### 5. MusicXML (`musicxml/MusicXml`)

- [ ] Always save in written pitch, with the `<transpose>` element and the sound of the instrument.
      A field of our own remembers that the score was shown in concert pitch.
- [ ] Read `<transpose>`, and find the instrument by its sound and distance.
- [ ] Convert the key of each part to concert pitch before comparing them. Such files then no longer
      cause the warning "Different key signatures at the same time".
- [ ] Turn distances that are not in the table into sounding notes, and warn about it.
- [ ] Test files of other programs, for example MuseScore, in both directions.

### 6. Windows (`app`)

- [ ] Add a list of instruments to each row of **Edit voices**.
- [ ] Add a **Concert pitch** button to the Score tab.
- [ ] Let the key signature on the Score tab and the **Transpose** dialog follow the selected voice.
- [ ] Try all of this by hand, as the windows have no unit tests.

### 7. Texts

- [ ] Describe instruments and concert pitch in the help (`voices.html`, `keys.html`, and the index).
- [ ] Update the features and limitations in the README.

## Risks

- **Rare spellings:** there are no double sharps or flats, so a written F♭ for trumpet can come back
  as E after switching the view or saving in concert pitch. The sound stays the same.
- **Older versions:** version 0.2.0 ignores `<transpose>`, and plays such files at the written
  pitch. This belongs in the list of changes.
- **Parts without a key signature:** horn and trumpet parts are sometimes written that way. They
  still get the key of the score, and the existing warning.

## Done when

- a score for trumpet in B♭ and piano sounds right, and shows C major above B♭ major,
- it looks and sounds the same after saving and opening it,
- switching to concert pitch and back changes nothing that can be heard,
- scores without transposing instruments look, sound and are saved as before,
- all unit tests pass, and the static checker finds nothing new.
