# Plan: lyrics (#2)

Song text below the notes: for each voice, with several verses, and always in step with the notes.

## Approach

**A syllable belongs to its note.** It is stored in the note, like its text or its articulations. So it
stays there when notes are moved, copied or transposed, and while the score plays, the marker also covers
the lyrics.

**The whole text is typed at once.** A **Lyrics** dialog takes the text of a verse and spreads it over the
notes of the voice. The cursor starts at the syllable of the selected note:

```
A-ma-zing grace, how sweet the sound
```

| Typed | Meaning |
|---|---|
| Space or new line | Next word, on the next note |
| `-` | Next syllable of the same word, on the next note |
| `_` | The syllable is held for one more note |
| `*` | This note has no syllable; `*8` leaves out eight notes |
| `~` | A space between two words on the same note |

- Rests and notes that are tied to the one before are skipped on their own. A chord counts as one note.
- The dialog says how many syllables and notes there are, so that a missing hyphen is noticed early.
- It shows the lyrics that are there already in the same form, so they can be corrected.
- Words are not divided automatically, as that depends on the language.

**On the sheet**

- Syllables are centred below their notes. Hyphens stand between the syllables of a word, and a line
  follows the last syllable of a word that is held.
- Each verse has a straight row of its own. With several verses, each row starts with its number.
- Notes move apart where the text needs more space. This changes line breaks, but only in scores with
  lyrics.
- Lyrics stand below the staff, and below loudness markings if there are any. If two voices on a staff
  both have lyrics, those of the upper voice stand above the staff.

**In files**, they are standard MusicXML (`<lyric>`), so they can be exchanged with other programs.

## Decisions

| Question | Recommendation |
|---|---|
| Type the whole text in a dialog, or syllable by syllable on the sheet? | The dialog. A text can be pasted, and it is far less work. Typing on the sheet can follow later |
| How many verses? | Up to 9, as the space they need is the same work for two or nine |
| One text for both voices on a staff, such as soprano and alto? | Give it to one of them. It is then shown once |

## Steps

### 0. Preparation

- [x] Merge the pull request for the fingerings (#38), and start a new branch from `main`.

### 1. Notes with syllables (`core`)

- [x] Add syllables to `Event`, by verse: the text, whether the word goes on, and whether it is held.
- [x] Turn typed text into syllables and back, and spread them over the notes of a voice.
- [x] Keep them in order when notes are changed, split, joined, turned into rests, copied or deleted.
- [x] Add reading and setting the lyrics to the editor, as a single step for undo.
- [x] Test all of this, including umlauts, apostrophes and too few or too many syllables.

### 2. MusicXML

- [x] Write and read `<lyric>` with verses, divided words, and held syllables.
- [x] Read files of other programs: unusual verse numbers, several words on a note, lyrics on chords.
- [x] No longer warn about lyrics, but still about other markings that are left out.

### 3. Layout

- [x] Move notes apart where syllables would touch, also across barlines and with several voices.
- [x] Place the rows, with enough space to the next staff.
- [x] Draw syllables, hyphens, lines for held syllables and verse numbers, also across line breaks.
- [x] Test the distances, and that the sheet on the screen and on paper have the same line breaks.

### 4. Windows

- [x] Add the **Lyrics** dialog with a choice of the verse, and a button for it on the ribbon.
- [x] Open it with a double click on a syllable.
- [ ] Try it by hand.

### 5. Documents

- [x] Describe lyrics in the help, and correct `files.html`, which says that they are left out.
- [x] Update `README.md` (feature and limitation) and the 1.0.0 section of `CHANGELOG.md`.
- [x] Add lyrics to a demo, if there is an old text without copyright for one of them.

## Risks

- **Spacing** is the hardest part: a long syllable on a short note affects all voices of the bar. Widths
  are estimated without the installed fonts, so that line breaks are the same on every computer.
- **Files of other programs** differ in how they mark held syllables. Real files are needed to test this.
- **Version 0.2.0** leaves the lyrics out when it opens such a file, and says so.

## Not part of this

- Typing directly on the sheet, and dividing words automatically
- Complete further verses as a block of text below the music
- Chord symbols (#19), which can reuse the spacing from step 3

## Done when

- a song with two verses can be typed, saved, opened again and printed,
- lyrics survive the exchange with MuseScore in both directions,
- scores without lyrics look exactly as before,
- all tests pass and the static checker finds nothing new.
