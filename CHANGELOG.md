# Changelog

All notable changes to this project will be documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [Unreleased]

### Added

- Format strings are checked at compile time. `MessageFor<Args...>` declares the message parameter of a logging helper, and `runtime_format()` passes a format string only known at run time. See [Messages and Fields](docs/messages.md).
- Field values can be C strings (`const char *`, `char *`, arrays of `char`), enumerations (written by name) and `std::optional`, at any depth of an aggregate.
- `Sink::descriptor()`: the file descriptor a sink writes to, used by `ConsoleRenderer` to detect the terminal and the journal.
- `JournalMode` option (`journal`) for `ConsoleRenderer`: when the standard output is connected to the systemd journal, each line carries its priority (`<N>`) and the timestamp is omitted. See [Running as a Daemon (systemd)](docs/daemon.md).

### Changed

- `ConsoleRenderer` now defaults to `JournalMode::Auto`. The console output changes only for a process whose standard output is connected to the journal; use `.journal = JournalMode::Never` to keep the previous output.
- **Breaking:** a message followed by arguments must be a constant expression that matches them. Use `runtime_format()` for a string built at run time. A message with no argument is unchanged.
- **Breaking:** a logging helper that forwards arguments declares its message as `MessageFor<Args...>` instead of `Located`.
- `JournalMode::Auto` and `ColorMode::Auto` examine the stream the sink writes to (standard output or standard error) instead of the standard output only. A sink that does not give a descriptor (`FileSink`, a sink of your own) gets neither colors nor journal layout in `Auto`.

### Fixed

- The library no longer imposes its warning options, `-Werror` or sanitizers on the projects that use it.
- `LOGCHAIN_ENABLE_THREAD_SANITIZERS` is the declared option: the sanitizer was declared under another name than the one read.
- `ColorMode::Auto` no longer writes escape sequences into a file when the standard output is a terminal.
- Tests no longer share files when run in parallel.

## [1.0.0] - 2026-10-28

### Added

- Initial stable release.
- C++26 static reflection.
- Enable CMake Config mode.
- Enable source location and stack trace.

[Unreleased]: https://github.com/Aquilon-atelier/logchain/compare/v1.0.0...HEAD
[1.0.0]: https://github.com/Aquilon-atelier/logchain/releases/tag/v1.0.0
