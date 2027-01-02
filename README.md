# Rastralo
A small desktop editor for sheet music, for Linux and Windows. Write a score for one instrument or
a whole orchestra, listen to it, and print it or save it as PDF. It is free and open source.

![Rastralo with a score for flute, violin, harp and cello](docs/screenshot.png)

Rastralo is ready to use, but not complete yet. See [what is still missing](#limitations).

[Installing](#installing) · [Features](#features) · [Help](#user-help) · [Building](#building) ·
[Licence](#licence)

## Installing

Download the setup for your system from the [releases](../../releases). It needs Ubuntu 22.04 or
later, a similar system, or Windows 10 or later, each with a 64-bit PC processor (x64).

### Linux

On Debian, Ubuntu, Linux Mint and similar systems, open a terminal in the folder with the download:

```sh
sudo apt install ./rastralo_*_amd64.deb
```

It is then in the applications menu and starts with the command `rastralo`. Files called
`.musicxml` and `.mxl` open with a double-click. If another program opens them already, choose
Rastralo in the properties of such a file. Files called `.xml` can contain anything, so open those
from within Rastralo.

`sudo apt remove rastralo` removes it. For other systems, see
[Installing without a package](docs/building.md#installing-without-a-package).

### Windows

Start the downloaded `.msi` file. It installs Rastralo for all users, which needs the rights of an
administrator, and adds it to the start menu. The computer needs no further libraries.

The setup is not signed, so Windows may warn that the publisher is unknown, or block the downloaded
file. **If nothing happens when you double-click it**, right-click the file, choose **Properties**,
tick **Unblock** at the bottom of the **General** tab, and click **OK**. Then start it again. To make
sure that the file is the original one, compare the output of `Get-FileHash <file>` in PowerShell
with `SHA256SUMS.txt` from the release.

Files called `.musicxml` and `.mxl` open with a double-click, unless another program is set for them
already. In that case, choose Rastralo under **Open with**. Files called `.xml` can contain
anything, so open those from within Rastralo.

A setup with the same or a later version replaces the installed one. To remove Rastralo, use the
list of installed apps in the Windows settings. Its name there contains the version, such as
"Rastralo 0.2.0".

## Features

- Enter notes, chords and rests with the keyboard or an on-screen piano, from whole to
  thirty-second notes, also dotted or as triplets
- Change the pitch and length of notes you have already entered
- Edit on pages that look like the printed ones, at any size from 50 to 300 %
- Select, change, copy and paste notes, also in several voices at once
- Hear notes as you enter or select them, and play the score from the start or from
  any note, with its tempo and loudness markings and jumps; the sheet shows what is being played
- Up to 64 voices with names, one or two on each staff, with a treble or bass clef
- Brackets around the instruments, braces for a piano, and bar numbers at every line
- Show, print and play only some of the voices, for example a sheet for the violins
- A volume for each voice, for example to hear one above the others
- Key signatures, up to seven sharps or flats; moving the whole score to another key
- Time signatures 4/4, 3/4, 2/4 and 6/8; upbeats
- Transposing instruments, such as a trumpet in B♭, and a switch to concert pitch
- Fingerings above the notes for trumpet, cornet and flugelhorn
- Changes of the time signature, key signature or clef within a piece
- Tempo marks at any note
- Loudness, crescendo and decrescendo
- Repeats with first and second endings, segno, coda and the jumps to them
- Ties and slurs
- Lyrics with up to nine verses
- Staccato, tenuto, accents and similar signs, which are also heard when playing
- Fermatas, and text above notes, rests and signs
- Title, subtitle, composer and other text above the music; adjustable paper size
- Automatic copies of unsaved changes, to restore them after a crash
- Open and save MusicXML; print; PDF export

MusicXML files from other programs can also be opened (`.musicxml`, `.xml`, `.mxl`).
Rastralo tells you what it had to leave out or simplify, and does not overwrite
the original when you save.

## Demos

**Open demo** on the File tab has scores to try out. They are in the folder [demos](demos):

| File | Voices | Pages | Shows |
|---|---|---|---|
| `ode-to-joy.musicxml` | Piano | 1 | Chords, triplets, crescendo, fermatas |
| `frere-jacques.musicxml` | Three voices | 2 | A round, lyrics |
| `minuet-in-g.musicxml` | Piano | 2 | Repeats, slurs |
| `amazing-grace.musicxml` | Voice, piano | 1 | Lyrics with three verses, an upbeat |
| `greensleeves.musicxml` | Flute, violin, harp, cello | 4 | 6/8 time, an upbeat, a change of tempo |
| `canon-in-d.musicxml` | Three violins, cello | 4 | Notes down to thirty-seconds |

The music and the lyrics are so old that their copyright has expired. The arrangements are under the licence of
Rastralo.

## Limitations

These are not possible yet:

- Time signatures other than 4/4, 3/4, 2/4 and 6/8
- Chord symbols, grace notes, and ornaments such as trills
- Alto and tenor clefs
- Playing with other sounds than the piano
- Entering notes with a MIDI keyboard, and export as MIDI

The [list of changes](CHANGELOG.md) tells what each version brought.

## User help

`F1` in Rastralo, or **Help** on the File tab, explains how to use it, with a search and all keyboard
shortcuts.

## Building

[Building Rastralo](docs/building.md) explains how to build and test it on Linux and Windows, how
the code is structured, and how to make the setups.

## Contributing

Bug reports, ideas and pull requests are welcome; see [CONTRIBUTING.md](CONTRIBUTING.md).

## Licence

Rastralo is under the [MIT licence](LICENSE).

It contains wxWidgets, TinySoundFont, miniaudio and the Upright Piano KW samples from
FreePats. Their licences are in [licenses.txt](licenses.txt). The About button on the File tab
shows them, too, along with the version of Rastralo. On Linux, PDF export uses
the Cairo library of the system. On Windows, it uses the printer "Microsoft Print to PDF", which is
a part of Windows.
