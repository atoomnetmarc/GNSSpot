# Agent Rules Index

## Core Rules

- **Expert**: We are all experts, be succinct.
- **Hobby-grade project**: Be gentle with advice, but be honest if code smells
- **Update docs on code change**: When code changes, check if any `.md` needs updating
- **Language**: Everything in English; reply in the user's language
- **No doxing**: Never document absolute paths, real SSIDs, or GPS coordinates
- **Prove calculations**: Use Python to validate; do not reason manually

## Quick Reference

All detailed coding rules are in [`docs/CODING_STYLE.md`](docs/CODING_STYLE.md). Key reminders:

- Run `clang-format -i` on new/modified files before committing
- Run `pio run` after code modifications
- Run `pio check` for `clang-tidy`. It changes files, because [`platformio.ini`](platformio.ini) sets `--fix`
- Run `pio test -e native` before marking work complete (host tests)
- Detect and match existing file coding style (`.clang-format` + `.clang-tidy`)
- No God-files; refactor at ~500 lines
- No historic references in comments
- Modern C++: `#pragma once`, `nullptr`, `constexpr`
- LLVM naming: `CamelCase` classes, `camelBack` methods/members, `UPPER_CASE` constants
- No fancy tricks; maintainability is key
