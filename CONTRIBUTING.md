# Contributing to Rastralo

Thank you for your interest! Rastralo is a hobby project, so an answer may take a while.

## Bugs and ideas

[Report a bug](https://github.com/Montimort/rastralo/issues/new/choose) with the form
there. The most useful thing is a score with which it happens, packed into a `.zip` file.

For ideas, look at the [limitations](README.md#limitations) first, and then open an issue. Reports about how Rastralo reads files from other programs are welcome, too.

## Changing the code

Please open an issue before you start on anything larger, so that no work is wasted. Small
corrections can come as a pull request right away.

[Building Rastralo](docs/building.md) explains how to build it and
[where to find what](docs/building.md#structure-of-the-code). For a pull request:

- Keep it to one topic, and say what it changes and why.
- Run the [unit tests](docs/building.md#tests) and
  [clang-tidy](docs/building.md#looking-for-mistakes). All tests have to pass, and clang-tidy
  should find nothing. GitHub checks both as well.
- Add a test for what you change in `core`, `musicxml`, `audio` or `layout`. The windows in `app`
  have no unit tests, so say what you tried by hand.
- Describe new behaviour in the [user help](docs/building.md#user-help).
- Follow the style of the code around it. Functions, classes and members have a short Doxygen
  comment, and lines have about 100 characters at most.

## Demos

New scores for the folder `demos` are welcome if anyone may use them: the composer has been dead for
more than 70 years, and the arrangement is your own. Save them with Rastralo.

## Licence

Rastralo is under the [MIT licence](LICENSE). With a contribution, you agree that it is published
under the same licence.
