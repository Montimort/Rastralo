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

## Options

Two things depend on how somebody works, so both are options. They are rarely changed, and get a new
**Options** dialog on the File tab instead of buttons. The program remembers them for the user; they
are not saved in the score. In concert pitch, they make no difference.

| Option | Default | Alternative |
|---|---|---|
| Key signature on the Score tab and in **Transpose** | As written for the selected voice: for a trumpet in B♭, C major gives the piano B♭ major | As it sounds: the key of the whole piece |
| Piano keys and letters enter | The written note: pressing C writes C, and B♭ is heard | The sounding note: pressing B♭ writes C, and B♭ is heard |

The switch between written and concert pitch is not in this dialog. It belongs to the score, and is
used more often, so it gets a button.

Settings that exist already stay on the ribbon, as they are changed while working.

## Steps

Each step in `core`, `layout` and `musicxml` gets its tests along with it.

### 0. Protect what is there

- [x] Add a test that a score without instruments is saved exactly as before.

### 1. Instruments and keys (`core/Score`)

- [x] Add a table of instruments with their name, the distance in semitones from the written to the
      sounding note, and their standard sound in MusicXML:
  - trumpet, cornet, flugelhorn and clarinet in B♭, clarinet in A, horn in F
  - soprano, alto, tenor and baritone saxophone
  - piccolo, guitar and double bass, which only differ by an octave
  - general entries such as "Other in B♭", for instruments that are not listed
- [x] Add the instrument to `VoiceEntry`; "sounds as written" is the default. The type needs another
      name than `Instrument`, which already stands for voices that belong together.
- [x] Let two voices on one staff always have the same instrument, as with the clef (`tidyStaves()`).
- [x] Add `Score::isConcertPitch`.
- [x] Add the key of a voice at a measure. Write keys with more than seven sharps or flats the other
      way round, as `Editor::transposeTo()` does.
- [x] Use the key of the voice in `buildMeasures()`, and copy the new setting in `sheetOf()`.

### 2. Playing (`core/Playback`, `app/MainFrame`)

- [ ] Shift the notes of each voice to their sounding pitch in `planPlayback()`.
- [ ] Do the same for the note heard when entering or selecting it (`MainFrame::playCurrent()`).

### 3. Editing (`core/Editor`)

- [ ] Take the conversion of pitches out of `transposeTo()`, to use it in several places.
- [ ] Keep the sound when the instrument of a voice changes (`setVoices()`), when switching between
      written and concert pitch, and when pasting into a voice with another instrument.
- [ ] Use the key of the voice in `inputKey()`, `setKey()`, `transpose()` and `transposeTo()`.
- [ ] Add both options to the editor, which knows nothing of the dialog, and test each of them:
  - `setKey()` and `transposeTo()` take the written or the sounding key
  - `pressKey()`, `pressLetter()` and `pressOctave()` take the written or the sounding note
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
- [ ] Add the settings for both options, stored like `SoundSettings`, and the **Options** dialog with
      a button on the File tab.
- [ ] Let the key signature on the Score tab and the **Transpose** dialog follow the first option.
- [ ] Let the names and notes on the piano keys follow the second one, so that they name the written
      or the sounding notes.
- [ ] Try all of this by hand, as the windows have no unit tests.

### 7. Texts

- [ ] Describe instruments, concert pitch and the options in the help (`voices.html`, `keys.html`,
      `notes.html`, and the index).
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
- both options work in either setting, and are remembered after a restart,
- scores without transposing instruments look, sound and are saved as before,
- all unit tests pass, and the static checker finds nothing new.
