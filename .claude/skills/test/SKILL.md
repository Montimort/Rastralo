---
name: test
description: Build Rastralo, run all unit tests and the static checker (clang-tidy). ALWAYS use this before saying that work on this project is finished, fixed or working, whenever code, tests or CMake files were changed, and also when the user asks to test or check the project.
---

# Test Rastralo

Run these steps from the root folder of the project, after the last change. Results from
before that change do not count.

## 1. Build

```sh
cmake -S source -B build && cmake --build build -j 8 > /tmp/rastralo-build.log 2>&1; echo "build: $?"
grep -E "warning:|error:" /tmp/rastralo-build.log | sort -u
```

`build` is also the folder VS Code uses. Stop if the build fails: the old test programs are
still there, and their results would mean nothing.

Only files that were compiled again show their warnings.

## 2. Unit tests and static checker

They do not depend on each other, so run them at the same time, as two tool calls in one
message. The checker takes about 50 seconds.

```sh
ctest --test-dir build --output-on-failure -j 8 | tail -40
```

```sh
cmake --build build --target lint > /tmp/rastralo-lint.log 2>&1; echo "lint: $?"
sed 's/\x1b\[[0-9;]*m//g' /tmp/rastralo-lint.log | grep -E "(warning|error):" | sed "s#$PWD/##" | sort -u
```

- `lint: 0` does not mean that there are no findings; read the list.
- An `error:` such as a header that was not found makes the other findings worthless. Solve
  that first.
- If there is no `lint` target, clang-tidy is not installed. Tell the user; do not skip it
  silently.

## 3. Judge the results

- All tests have to pass. Never remove or weaken a test or a check to get there.
- Fix the compiler warnings and lint findings that your change caused.
- Findings that were there before: mention them briefly, but do not fix them without being
  asked. If it is unclear whether one is new, compare with `git diff`.
- If a finding is a false alarm, say why. Prefer clearer code to `NOLINT`; ask before
  changing `source/.clang-tidy`.

## 4. Report

Say how many tests passed and what the checker found. Work is only finished if both ran after
the last change and nothing new is left. If something failed or could not run, say so plainly
instead of calling the work finished.

The tests do not cover the windows (clicking, ribbon, dialogs, printing). If the change is
about those, say what was not tested.
