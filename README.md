# YSEdit

**YSEdit** is a lightweight terminal text editor for the Shay ecosystem. It is designed for keyboard-first editing of Shay source files while remaining useful for ordinary text files.

## Current features

- Opens and edits a file passed on the command line.
- Saves with **Ctrl+S** and exits with **Ctrl+X** (Ctrl+Q remains an alias).
- Prompts to save, discard, or cancel when exiting with unsaved changes.
- Loads local syntax definitions from `~/.ysedit/syntax`, so additional languages can be highlighted without rebuilding YSEdit.
- Arrow keys, Home/End, Page Up/Down, Backspace, and Delete.
- Tab characters are preserved and displayed at 8-column tab stops; horizontal scrolling and cursor placement account for their visual width.
- Interactive search with **Ctrl+F**, then **Ctrl+N** / **Ctrl+P** to jump between matches.
- Line numbers, filename/status bar, and a modified indicator.
- Restores the shell's previous terminal screen and cursor on exit, like nano.
- Syntax coloring is driven by local `.txt` syntax definitions, including keywords, comments, strings, numbers, variables, and configurable literal-token categories.
- Uses the terminal's own ANSI palette instead of fixed RGB colors.

## Configuration and themes

YSEdit reads `~/.yseditrc` at startup. If it does not exist, built-in defaults are used. Example:

```ini
syntax_dir = ~/.ysedit/syntax

[color]
keyword = #56B6C2
string = #98C379
number = #E5C07B
comment = #6B7280
special = #C678DD
line_number = #7F848E
status_bar = bg:#30343B
```

Colors accept hexadecimal RGB values in `#RRGGBB` format. Use `bg:#RRGGBB` for a background color (for example, the status bar). Named ANSI colors such as `cyan`, `bright_black`, `dim`, `reverse`, and `default` remain supported for compatibility. Hex colors use 24-bit terminal color support. Set `NO_COLOR` to disable colors; `TERM=dumb` also disables them.

## Custom syntax definitions

YSEdit loads every `.txt` file in `~/.ysedit/syntax` (or the directory set by `syntax_dir`). Definitions are plain text and do not require rebuilding YSEdit. Definitions are section-based. The parser accepts the following sections:

- `[syntax]`: `name` and comma-separated `extensions`.
- `[keywords]`: one keyword per line.
- `[special]`, `[suffix]`, `[brackets]`, and `[math]`: one literal token per line.
- `[if]`: entry-dependent rules in the form `if !#entryuse follw <entry-name> use [section-name]`. The referenced section is activated only when the source contains a matching `!#entryuse <entry-name>` directive.
- `[if]` also supports `if <entry-name> presnt colr 'entry-name' #RRGGBB`. When that entry is imported, only its name inside `!#entryuse <entry-name>` is colored; other occurrences of the same word are unchanged.
- Any section referenced by an `[if]` rule (such as `[inout]` or `[err]`): one literal token per line. Activated tokens use the configurable `conditional` color.
- `[comments]`: `line = ...` for a line-comment prefix.
- `[strings]`: `quotes = ...` for the quote characters to recognize.
- `[variables]`: `declarations = ...` for comma-separated declaration keywords.

For example, this definition demonstrates the extended token sections without requiring any language-specific code in YSEdit:

```ini
[syntax]
name = Example
extensions = .example, .exf

[keywords]
hostpor
runloopfor
execfunc
ifthe

[special]
@#
@$
@%
@%$
|%

[suffix]
xtd::

[brackets]
{
}

[math]
+
-
<
>
*

[strings]
quotes = "'"
```

Configured literal tokens are matched longest-first, so a token such as `@%# YSEdit

**YSEdit** is a lightweight terminal text editor for the Shay ecosystem. It is designed for keyboard-first editing of Shay source files while remaining useful for ordinary text files.

## Current features

- Opens and edits a file passed on the command line.
- Saves with **Ctrl+S** and exits with **Ctrl+X** (Ctrl+Q remains an alias).
- Prompts to save, discard, or cancel when exiting with unsaved changes.
- Loads local syntax definitions from `~/.ysedit/syntax`, so additional languages can be highlighted without rebuilding YSEdit.
- Arrow keys, Home/End, Page Up/Down, Backspace, and Delete.
- Tab characters are preserved and displayed at 8-column tab stops; horizontal scrolling and cursor placement account for their visual width.
- Interactive search with **Ctrl+F**, then **Ctrl+N** / **Ctrl+P** to jump between matches.
- Line numbers, filename/status bar, and a modified indicator.
- Restores the shell's previous terminal screen and cursor on exit, like nano.
- Syntax coloring for Shay keywords, strings, and numbers. Keyword highlighting uses the repository's `syntax/keywords.txt`; a built-in keyword set is used when fetching is unavailable.
- Uses the terminal's own ANSI palette instead of fixed RGB colors.

## Configuration and themes

YSEdit reads `~/.yseditrc` at startup. If it does not exist, built-in defaults are used. Example:

```ini
syntax_dir = ~/.ysedit/syntax

[color]
keyword = #56B6C2
string = #98C379
number = #E5C07B
comment = #6B7280
special = #C678DD
line_number = #7F848E
status_bar = bg:#30343B
```

Colors accept hexadecimal RGB values in `#RRGGBB` format. Use `bg:#RRGGBB` for a background color (for example, the status bar). Named ANSI colors such as `cyan`, `bright_black`, `dim`, `reverse`, and `default` remain supported for compatibility. Hex colors use 24-bit terminal color support. Set `NO_COLOR` to disable colors; `TERM=dumb` also disables them.

## Custom syntax definitions

YSEdit loads every `.txt` file in `~/.ysedit/syntax` (or the directory set by `syntax_dir`). Definitions are plain text and do not require rebuilding YSEdit.  is recognized as a whole rather than as `@%` followed by another character. Token categories receive separate configurable colors: `special`, `suffix`, `bracket`, and `math`.

The repository includes starter definitions in `syntax/` for Shay, Python, and C++. Copy or edit them in your personal syntax directory to customize highlighting. Unrecognized file extensions are displayed without syntax highlighting.

## Build

Requires a C++17 compiler. You can build with GNU Make or CMake.

### GNU Make (Linux, macOS, or MSYS2)

    make
    ./build/ysedit hello.shay

Useful targets:

    make debug
    make release
    make run FILE=hello.shay
    make clean
    make install

Override the compiler with `make CXX=clang++`, or customize `CXXFLAGS`.

### CMake (cross-platform)

    cmake -S . -B build
    cmake --build build
    ./build/ysedit hello.shay

### Windows (MSYS2 MinGW)

Install CMake and a MinGW-w64 C++ compiler in your MSYS2 environment, then:

    cmake -S . -B build -G "MinGW Makefiles"
    cmake --build build
    ./build/ysedit.exe hello.shay

### Windows (Visual Studio)

    cmake -S . -B build
    cmake --build build --config Release
    .\build\Release\ysedit.exe hello.shay

## Controls

| Key | Action |
| --- | --- |
| Arrow keys | Move cursor |
| Home / End | Start / end of line |
| Page Up / Page Down | Move by a screen |
| Enter | Insert a line break |
| Tab | Insert a tab character |
| Backspace / Delete | Delete text |
| Ctrl+F | Search |\n| Ctrl+N / Ctrl+P | Next / previous search match |\n| Ctrl+S | Save |
| Ctrl+X | Quit (prompts to save, discard, or cancel if modified) |
| Ctrl+Q | Legacy quit shortcut (same behavior as Ctrl+X) |

## Project status

YSEdit now has its first functional editor foundation, configurable colors, and file-based syntax definitions. Syntax highlighting is loaded locally at startup and does not require network access.

## License

GPL-3.0. See [LICENSE](LICENSE).
