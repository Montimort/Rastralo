# Building Rastralo

[Tests](#tests) · [Looking for mistakes](#looking-for-mistakes) · [Test coverage](#test-coverage) ·
[Documentation of the code](#documentation-of-the-code) ·
[Structure of the code](#structure-of-the-code) · [User help](#user-help) ·
[Making the setups](#making-the-setups)

You need CMake 3.16 or later, a C++17 compiler and Git. On Linux you also need the
development files of GTK 3, Cairo and X11, for example on Ubuntu:

```sh
sudo apt install build-essential cmake git pkg-config libgtk-3-dev libcairo2-dev libx11-dev
```

Then, in the main folder of the project:

```sh
cmake -S source -B source/build
cmake --build source/build -j
source/build/Rastralo
```

The first run of CMake downloads wxWidgets, the audio libraries, the piano samples
and GoogleTest, so it needs an internet connection, and the first build takes a while.

On Windows, `build-msi.bat` needs Git, Ninja, Clang and the Build Tools for Visual Studio besides
CMake; see [Setup for Windows](#setup-for-windows).

## Tests

The unit tests use GoogleTest and are built along with the program. To run them:

```sh
cd source/build
ctest --output-on-failure -j 8
ctest --output-on-failure -R PageLayout   # only some of them
```

`-DRASTRALO_BUILD_TESTS=OFF` leaves them out, and GoogleTest is not downloaded then.

## Looking for mistakes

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

## Test coverage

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

## Documentation of the code

The code is documented with Doxygen comments. If Doxygen is installed (`sudo apt install
doxygen graphviz`) when CMake configures the project, this creates web pages from them:

```sh
cmake --build source/build --target docs
xdg-open source/build/docs/html/index.html
```

## Structure of the code

The code in `source` is divided into parts, each with its own folder and library. A part only
uses those above it:

| Folder | Content |
|---|---|
| `core` | The score, editing it, and planning what is played; without wxWidgets |
| `musicxml` | Reading and writing MusicXML, and the automatic copies |
| `audio` | The sound of the piano |
| `layout` | Arranging and drawing the music, for the screen and for paper |
| `app` | The windows, printing and PDF export |

## User help

The pages of the help are HTML files in the folder [source/app/help](../source/app/help); new
behaviour is described there. `rastralo.hhc` is the table of contents and `rastralo.hhk` the
index. The pages may only use simple HTML, without style sheets.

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

### Installing without a package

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
