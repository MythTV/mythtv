# Instructions for AI coding agents

This is the only copy of these instructions.  `CLAUDE.md` and `GEMINI.md`
are symlinks to this file; always edit `AGENTS.md`.

MythTV is a C++20 / Qt 6 (6.4.0 or later) digital video recorder.  It runs
on Linux, FreeBSD, NetBSD, OpenBSD, macOS, Windows and Android, so don't
assume Linux outside of platform specific code.

## Layout

- `mythtv/libs/`, `mythtv/programs/`: the core libraries and programs.
- `mythplugins/`: the plugins, built separately against installed headers.
- `mythtv/bindings/`: the Perl, PHP and Python bindings.
- `mythtv/html/backend/`, `mythtv/html/frontend/`: web application sources.
- `mythtv/html/apps/`: the built web applications.  Never edit by hand.
- `mythtv/external/`, `mythtv/html/3rdParty/`: third party code.  Don't
  modify, reformat or clean up unless that is the task.

## Making changes

- Change only what the task needs.  Don't reformat, rename or modernize
  nearby code.  Suggest unrelated cleanups; don't include them.
- Read the surrounding code and the callers first.  Look for an existing
  helper, particularly in `libmythbase`, before writing a new one.
- Find the root cause of a bug.  Don't hide the symptom.
- Don't invent APIs, settings, database columns or protocol commands.
  Check that they exist, and that Qt functions exist in Qt 6.4.  Use
  `QT_VERSION_CHECK` for anything newer.
- Don't add a dependency without asking.
- Double check the finished change by rereading the whole diff.

There are two build systems.  When adding, removing or renaming a source
file, update both the `CMakeLists.txt` and the `.pro` file.

Changes to the network protocol or the database schema affect other files,
including the bindings.  Follow the checklists in the comments in
`mythtv/libs/libmythbase/mythversion.h.in`.  Ask before making either.

## C and C++ style

The project standard is <https://www.mythtv.org/wiki/Coding_Standards>.  If
you can't read that page, follow this list and the surrounding code.

- Never put an assignment inside a conditional.  Assign first, then test:

  ```cpp
  // Wrong
  if ((file = open(path)) == nullptr)

  // Right
  file = open(path);
  if (file == nullptr)
  ```

- Avoid infinite loops such as `while (true)` and `for (;;)`.  State the
  exit condition clearly at the top of the loop, not in a `break` buried in
  the body:

  ```cpp
  // Wrong
  while (true)
  {
      QString line = stream.readLine();
      if (line.isNull())
          break;
      process(line);
  }

  // Right
  QString line = stream.readLine();
  while (!line.isNull())
  {
      process(line);
      line = stream.readLine();
  }

  // Also right, and safer if the body uses "continue"
  for (QString line = stream.readLine(); !line.isNull();
       line = stream.readLine())
  {
      process(line);
  }
  ```

- Indent with four spaces, never tabs.  Put opening braces on their own
  line.
- Prefix member variables with `m_` (`m_likeThis`), and class constants
  with `k`.
- Initialize every variable when it is declared, one declaration per line.
  Give members default initializers in the class: `int m_count {0};`.
- Use `nullptr`, `override`, `using`, `static constexpr`, `std::array` and
  `[[maybe_unused]]` instead of `NULL`, repeated `virtual`, `typedef`,
  numeric `#define`s, C arrays and `Q_UNUSED`.
- Use `std::chrono` types for times and durations, not bare integers.  See
  `mythchrono.h`.
- Connect signals with function pointers, not `SIGNAL()` and `SLOT()`.
- Log with `LOG(VB_xxx, LOG_xxx, ...)`, not `qDebug()` or `std::cout`.
- Use `MSqlQuery` with `prepare()` and `bindValue()`.  Never build SQL by
  concatenating values.
- Wrap text that the user sees in `tr()`.  Don't translate log messages.
- Comment on why, not what.  Don't describe the change or its history; that
  belongs in the commit message.

## Static analysis

Before writing C++, read `.clang-tidy` and `.clazy` in the top directory,
and write code that passes the checks they enable.  They are the authority
if they disagree with this file.  The comments explain why some checks are
disabled; don't "fix" code for a disabled check.

After writing code, run the tools on each file you changed, if they are
installed.  Don't rely on having read the configuration.  Clang-tidy and
clazy both need a tree that was configured and built with clang, so use a
separate build directory.  Only repeat the first three commands if the
directory doesn't exist, or if files were added or build options changed:

```
cmake --preset qt6 -B build-clang \
    -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++
cmake --build build-clang
cmake --build build-clang -t compdb
clang-tidy -p . <file.cpp>
clazy-standalone -p . -checks="$(sed 's://.*::' .clazy | xargs | tr ' ' ',')" <file.cpp>
```

`.clang-tidy` needs clang-tidy 19 or later.  Clazy doesn't read `.clazy` by
itself, so the list of checks must be passed to it as shown.

- Add no new warnings.  Leave existing warnings alone unless asked.
- Fix the code rather than suppressing the warning.  For a false positive,
  use `NOLINTNEXTLINE(check-name)` with the specific check, and say why.
- Don't change `.clang-tidy`, `.clazy` or the cppcheck files to silence a
  warning.

## Building and testing

Run these from the top directory.  See `README.CMake.md` for details.

```
cmake --preset qt6
cmake --build build-qt6
cmake --build build-qt6 -t tests
```

- Don't run `cmake --install` unless asked.  It could overwrite a MythTV
  that is in use.
- Add or update a unit test when the code can be tested without hardware or
  a database.  Tests use QtTest and are in `test/test_*` directories next to
  the code.  Copy all of `mythtv/libs/libmythbase/test/test_template`,
  including its `CMakeLists.txt`, to start a new one.
- Never run MythTV programs or tests against someone's real database or
  recordings.
- Say exactly what you built, ran and tested.  If you couldn't build or run
  a tool, say so.  Never claim a result you didn't see.

## Commits

- Commit only when asked.  Never push, or open a pull request or issue,
  without being asked.
- The author is the developer you are working for, using their existing git
  identity.  Never make yourself the author, or change the git
  configuration.
- Credit yourself in a trailer with your actual name and model, such as
  `Co-authored-by: Claude Opus 5.6 <noreply@anthropic.com>` or
  `Co-authored-by: ChatGPT <noreply@openai.com>`.
- Make one logical change per commit.  Each commit must build by itself.
  Keep cleanups separate from changes in behavior.
- Start the subject with the area, such as `AirPlay: Compensate for clock
  drift.`  Keep it under about 75 characters.
- In the body, say what was wrong and why this fixes it, in plain language
  wrapped at about 75 columns.  Don't list the files that changed.
