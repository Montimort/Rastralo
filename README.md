# Rastralo
A small desktop editor for sheet music, for Linux and Windows. Write a score for one instrument or
a whole orchestra, listen to it, and print it or save it as PDF. It is free and open source.

![Rastralo with a score for flute, violin, harp and cello](docs/screenshot.png)

**This is a beta version.** See [what is still missing](#limitations-of-the-beta).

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
[Installing without a package](#installing-without-a-package).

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
"Rastralo 0.1.0 beta".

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
- Tempo marks at any note
- Loudness, crescendo and decrescendo
- Repeats with first and second endings, segno, coda and the jumps to them
- Ties and slurs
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
| `frere-jacques.musicxml` | Three voices | 1 | A round |
| `minuet-in-g.musicxml` | Piano | 2 | Repeats, slurs |
| `greensleeves.musicxml` | Flute, violin, harp, cello | 4 | 6/8 time, an upbeat, a change of tempo |
| `canon-in-d.musicxml` | Three violins, cello | 4 | Notes down to thirty-seconds |

The music is so old that its copyright has expired. The arrangements are under the licence of
Rastralo.

## Limitations of the beta

These are not possible yet:

- Changes of the time signature, key signature or clef within a piece
- Time signatures other than 4/4, 3/4, 2/4 and 6/8
- Lyrics, chord symbols, grace notes, and ornaments such as trills
- Alto and tenor clefs, and transposing instruments
- Playing with other sounds than the piano
- Entering notes with a MIDI keyboard, and export as MIDI

The [list of changes](CHANGELOG.md) tells what each version brought. As this is a beta, keep copies
of important scores.

## User help

`F1` in Rastralo, or **Help** on the File tab, explains how to use it, with a search and all keyboard
shortcuts. The pages are HTML files in the folder [source/app/help](source/app/help); new
behaviour is described there. `rastralo.hhc` is the table of contents and `rastralo.hhk` the
index. The pages may only use simple HTML, without style sheets.

## Building

You need CMake 3.16 or later, a C++17 compiler and Git. On Linux you also need the
development files of GTK 3, Cairo and X11, for example on Ubuntu:

```sh
sudo apt install build-essential cmake git pkg-config libgtk-3-dev libcairo2-dev libx11-dev
```

Then, in this folder:

```sh
cmake -S source -B source/build
cmake --build source/build -j
source/build/Rastralo
```

The first run of CMake downloads wxWidgets, the audio libraries, the piano samples
and GoogleTest, so it needs an internet connection, and the first build takes a while.

On Windows, `build-msi.bat` needs Git, Ninja, Clang and the Build Tools for Visual Studio besides
CMake; see [Setup for Windows](#setup-for-windows).

### Tests

The unit tests use GoogleTest and are built along with the program. To run them:

```sh
cd source/build
ctest --output-on-failure -j 8
ctest --output-on-failure -R PageLayout   # only some of them
```

`-DRASTRALO_BUILD_TESTS=OFF` leaves them out, and GoogleTest is not downloaded then.

### Looking for mistakes

To look for common mistakes with clang-tidy (`sudo apt install clang-tidy`, before CMake
configures the project), or to find memory errors and undefined behaviour while the tests
run:

```sh
cmake --build source/build --target lint

cmake -S source -B source/build-sanitize -DCMAKE_BUILD_TYPE=Debug -DRASTRALO_SANITIZE=ON
cmake --build source/build-sanitize -j
cd source/build-sanitize
ctest --output-on-failure -j 8
```

`source/.clang-tidy` lists the checks. The second build is a separate one, as it makes the
program slower.

### Test coverage

To see which lines of the code the unit tests reach, use a build with Clang (`sudo apt install
clang-14 llvm-14`):

```sh
cmake -S source -B build-coverage -DCMAKE_BUILD_TYPE=Debug -DRASTRALO_COVERAGE=ON \
      -DCMAKE_C_COMPILER=clang-14 -DCMAKE_CXX_COMPILER=clang++-14
cmake --build build-coverage -j
cmake --build build-coverage --target coverage
xdg-open build-coverage/coverage/html/index.html
```

The last but one command runs the tests, shows a table and writes the report. Editors can read
`build-coverage/coverage/coverage.lcov`. The windows in `app` have no unit tests, but count as well.
A warning about functions with mismatched data is harmless: these are small functions that some of
the test programs contain, but do not use.

If CMake says that Clang cannot compile a simple program, it does not find the C++ standard library.
`clang++-14 -v` shows which GCC it has selected; for version 12, install `libstdc++-12-dev`.

### Documentation of the code

The code is documented with Doxygen comments. If Doxygen is installed (`sudo apt install
doxygen graphviz`) when CMake configures the project, this creates web pages from them:

```sh
cmake --build source/build --target docs
xdg-open source/build/docs/html/index.html
```

### Structure of the code

The code in `source` is divided into parts, each with its own folder and library. A part only
uses those above it:

| Folder | Content |
|---|---|
| `core` | The score, editing it, and planning what is played; without wxWidgets |
| `musicxml` | Reading and writing MusicXML, and the automatic copies |
| `audio` | The sound of the piano |
| `layout` | Arranging and drawing the music, for the screen and for paper |
| `app` | The windows, printing and PDF export |

## Making the setups

### Package for Linux

On Debian, Ubuntu, Linux Mint and similar systems, make a package and install it:

```sh
./build-deb.sh
sudo apt install ./build-release/rastralo_*_amd64.deb
```

The script builds Rastralo in the folder `build-release`, apart from other builds.

The package brings along the menu entry and the file types; `sudo apt remove rastralo` removes it.
It works on the version of the system it was made on, and usually on later ones, but not on
earlier ones. If you pass on a package that you have changed, set who looks after it, with
`./build-deb.sh -DRASTRALO_MAINTAINER="Name <address>"`. Everybody can read that.

#### Installing without a package

This installs Rastralo for all users after building:

```sh
sudo cmake --install source/build --prefix /usr/local
sudo update-desktop-database /usr/local/share/applications
sudo update-mime-database /usr/local/share/mime
```

To install it only for yourself, leave out `sudo` and use `~/.local` instead of `/usr/local`. The
folder `~/.local/bin` has to be in your `PATH`, which may need a new login.

`source/build/install_manifest.txt` lists the installed files, in case you want to remove them.

### Setup for Windows

This makes a setup in the folder `build-release`, apart from other builds:

```bat
.\build-msi.bat
```

It downloads the WiX Toolset, which does not have to be installed. Start
the `.msi` file from there then. It installs Rastralo for all users, which needs the rights of
an administrator, and adds it to the start menu. The computer needs no further libraries.

### Passing the program on without a setup

`piano.sf2`, `help.htb` and the folder `demos` have to be next to the program, or in
`share/rastralo` if the program is in the folder `bin` beside it. Otherwise it stays silent, or has
no help or demos. The build and the installation put them there. Include `LICENSE` and
`licenses.txt` as well.

## Contributing

Bug reports, ideas and pull requests are welcome; see [CONTRIBUTING.md](CONTRIBUTING.md).

## Licence

Rastralo is under the [MIT licence](LICENSE).

It contains wxWidgets, TinySoundFont, miniaudio and the Upright Piano KW samples from
FreePats. Their licences are in [licenses.txt](licenses.txt). The About button on the File tab
shows them, too, along with the version of Rastralo. On Linux, PDF export uses
the Cairo library of the system. On Windows, it uses the printer "Microsoft Print to PDF", which is
a part of Windows.
