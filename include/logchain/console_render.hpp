// Copyright (c) 2026 Sylvain Ladoux
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     https://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.
//

#pragma once

#include <logchain/context.hpp>
#include <logchain/detail/members.hpp>
#include <logchain/detail/timestamp.hpp>
#include <logchain/detail/values.hpp>
#include <logchain/event.hpp>
#include <logchain/stacktrace.hpp>

#include <charconv>
#include <cstddef>
#include <cstdlib>
#include <meta>
#include <optional>
#include <source_location>
#include <string>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <vector>

#if defined(_WIN32)
#include <io.h>
#ifndef STDOUT_FILENO
#define STDOUT_FILENO 1
#endif
#ifndef STDERR_FILENO
#define STDERR_FILENO 2
#endif
#define LOGCHAIN_ISATTY _isatty
#else
#include <sys/stat.h>
#include <unistd.h>
#define LOGCHAIN_ISATTY isatty
#endif

namespace logchain {

enum class ColorMode { Auto, Always, Never };

// Journal mode: output shaped for a stream captured by
// journald (systemd service). Each line gets a "<N>" priority prefix
// (sd-daemon convention, stripped by journald) and the timestamp is omitted
// because journald records its own.
//   Auto   : enabled when the stream written to is connected to the journal.
//   Always : always enabled.
//   Never  : never enabled (plain console output).
enum class JournalMode { Auto, Always, Never };

namespace detail {

// ===========================================================================
// Console colors
// ===========================================================================

inline constexpr std::string_view ansi_reset = "\033[0m";
inline constexpr std::string_view ansi_gray = "\033[90m";
inline constexpr std::string_view ansi_cyan = "\033[36m";
inline constexpr std::string_view ansi_green = "\033[32m";
inline constexpr std::string_view ansi_yellow = "\033[33m";
inline constexpr std::string_view ansi_red = "\033[31m";
inline constexpr std::string_view ansi_bright_red = "\033[91m";

inline constexpr std::string_view console_level_name(LogLevel level) {

    switch (level) {
    case LogLevel::trace:
        return "TRACE";

    case LogLevel::debug:
        return "DEBUG";

    case LogLevel::info:
        return "INFO ";

    case LogLevel::warning:
        return "WARN ";

    case LogLevel::error:
        return "ERROR";

    case LogLevel::fatal:
        return "FATAL";
    }

    return "?????";
}

inline constexpr std::string_view console_level_color(LogLevel level) {

    switch (level) {
    case LogLevel::trace:
        return ansi_gray;

    case LogLevel::debug:
        return ansi_cyan;

    case LogLevel::info:
        return ansi_green;

    case LogLevel::warning:
        return ansi_yellow;

    case LogLevel::error:
        return ansi_red;

    case LogLevel::fatal:
        return ansi_bright_red;
    }

    return {};
}

// The descriptor of the standard output, assumed when a renderer is called
// without the descriptor of a sink.
inline constexpr int standard_output = STDOUT_FILENO;

// Resolves ColorMode once per rendered line (Auto queries the terminal).
// `descriptor` is what the line is written to, when known.
inline bool console_use_color(ColorMode colors, std::optional<int> descriptor) {

    switch (colors) {
    case ColorMode::Always:
        return true;

    case ColorMode::Never:
        return false;

    case ColorMode::Auto:
        return descriptor.has_value() && LOGCHAIN_ISATTY(*descriptor) != 0;
    }

    return false;
}

// ===========================================================================
// Journal mode
// ===========================================================================

// True when `descriptor` is a stream systemd connected to the journal.
// systemd sets JOURNAL_STREAM="<device>:<inode>" for such services; comparing
// it with fstat(descriptor) avoids false positives when the stream was
// redirected elsewhere. POSIX only: always false on Windows.
inline bool journal_connected([[maybe_unused]] int descriptor) {

#if defined(_WIN32)
    return false;
#else
    const char *env = std::getenv("JOURNAL_STREAM");

    if (env == nullptr) {
        return false;
    }

    const std::string_view value{env};
    const auto colon = value.find(':');

    if (colon == std::string_view::npos) {
        return false;
    }

    const char *const first = value.data();
    const char *const middle = first + colon;
    const char *const last = first + value.size();

    unsigned long long device = 0;
    unsigned long long inode = 0;

    const auto device_result = std::from_chars(first, middle, device);
    const auto inode_result = std::from_chars(middle + 1, last, inode);

    if (device_result.ec != std::errc{} || device_result.ptr != middle || inode_result.ec != std::errc{} ||
        inode_result.ptr != last) {
        return false;
    }

    struct stat st;

    if (fstat(descriptor, &st) != 0) {
        return false;
    }

    return static_cast<unsigned long long>(st.st_dev) == device && static_cast<unsigned long long>(st.st_ino) == inode;
#endif
}

inline bool journal_stdout_connected() { return journal_connected(STDOUT_FILENO); }

// Auto for one descriptor. The detection of the standard streams runs once per
// process (the environment and these streams do not change under a running
// service).
inline bool journal_detected(int descriptor) {

    if (descriptor == STDOUT_FILENO) {
        static const bool connected = journal_connected(STDOUT_FILENO);
        return connected;
    }

    if (descriptor == STDERR_FILENO) {
        static const bool connected = journal_connected(STDERR_FILENO);
        return connected;
    }

    return journal_connected(descriptor);
}

// Resolves JournalMode. `descriptor` is what the line is written to, when known.
inline bool console_use_journal(JournalMode mode, std::optional<int> descriptor) {

    switch (mode) {
    case JournalMode::Always:
        return true;

    case JournalMode::Never:
        return false;

    case JournalMode::Auto:
        return descriptor.has_value() && journal_detected(*descriptor);
    }

    return false;
}

// syslog(3) priorities, as understood by the "<N>" prefix.
inline constexpr int journal_priority(LogLevel level) {

    switch (level) {
    case LogLevel::trace:
    case LogLevel::debug:
        return 7; // LOG_DEBUG

    case LogLevel::info:
        return 6; // LOG_INFO

    case LogLevel::warning:
        return 4; // LOG_WARNING

    case LogLevel::error:
        return 3; // LOG_ERR

    case LogLevel::fatal:
        return 2; // LOG_CRIT
    }

    return 6;
}

// Prefixes EVERY line of `out` with "<N>": journald turns each line into its
// own entry, so stack-trace frames and multi-line messages must carry the
// event's priority too.
inline void apply_journal_priority(std::string &out, LogLevel level) {

    std::string prefix = "<";
    prefix += std::to_string(journal_priority(level));
    prefix += '>';

    std::string result;
    result.reserve(out.size() + prefix.size() * 4);

    result += prefix;

    for (const char ch : out) {
        result += ch;

        if (ch == '\n') {
            result += prefix;
        }
    }

    out = std::move(result);
}

inline void append_console_level(std::string &out, LogLevel level, bool use_color) {

    const auto name = console_level_name(level);

    if (use_color) {
        out += console_level_color(level);
    }

    out += name;

    if (use_color) {
        out += ansi_reset;
    }
}

// ===========================================================================
// Console string rendering
// ===========================================================================

inline void append_console_string(std::string &out, std::string_view value) {

    bool needs_quotes = false;

    for (const char ch : value) {
        if (ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r' || ch == '"' || ch == '\\') {

            needs_quotes = true;
            break;
        }
    }

    if (!needs_quotes) {
        out += value;
        return;
    }

    out.push_back('"');

    for (const char ch : value) {
        switch (ch) {
        case '"':
            out += "\\\"";
            break;

        case '\\':
            out += "\\\\";
            break;

        case '\n':
            out += "\\n";
            break;

        case '\r':
            out += "\\r";
            break;

        case '\t':
            out += "\\t";
            break;

        default:
            out.push_back(ch);
            break;
        }
    }

    out.push_back('"');
}

// ===========================================================================
// Console aggregate reflection
// ===========================================================================

// Members are reached through member_count<T>() / member_at<T, I>()
// (detail/members.hpp) instead of a static array of reflections: see the
// comment there (GCC PR 127002, same-named local classes).

template <typename T> void append_console_value(std::string &out, const T &value);

template <typename T, std::size_t I> void append_console_members(const T &obj, std::string &out) {

    if constexpr (I < member_count<T>()) {

        if constexpr (I > 0) {
            out += ' ';
        }

        constexpr auto name = std::define_static_string(std::meta::identifier_of(member_at<T, I>()));

        out += std::string_view(name);
        out += '=';

        append_console_value(out, obj.[:member_at<T, I>():]);

        append_console_members<T, I + 1>(obj, out);
    }
}

// ===========================================================================
// Console value rendering
// ===========================================================================

template <typename T> void append_console_value(std::string &out, const T &value) {

    using D = std::remove_cv_t<T>;

    if constexpr (is_string_v<D>) {

        if (const auto text = string_value(value)) {
            append_console_string(out, *text);
        } else {
            out += "null";
        }

    } else if constexpr (std::is_same_v<D, bool>) {

        out += value ? "true" : "false";

    } else if constexpr (std::is_arithmetic_v<D>) {

        out += std::to_string(value);

    } else if constexpr (std::is_enum_v<D>) {

        if (const auto name = enumerator_name(value); !name.empty()) {
            out += name;
        } else {
            out += std::to_string(std::to_underlying(value));
        }

    } else if constexpr (is_optional_v<D>) {

        if (value) {
            append_console_value(out, *value);
        } else {
            out += "null";
        }

    } else if constexpr (std::is_class_v<D> && std::is_aggregate_v<D>) {

        out.push_back('{');

        append_console_members<D, 0>(value, out);

        out.push_back('}');

    } else {

        static_assert(!sizeof(T), "ConsoleRenderer: unsupported type.");
    }
}

// ===========================================================================
// Context traversal
// ===========================================================================

inline void append_console_fields(const RootNode &, std::string &) {}

template <typename T, typename ParentNode>
void append_console_fields(const ContextNode<T, ParentNode> &node, std::string &out) {

    // Parents first: preserve source argument order.
    append_console_fields(*node.parent, out);

    out += "  ";
    out += node.name;
    out += '=';

    append_console_value(out, node.value);
}

// ===========================================================================
// Call site (SourceMode::Short / Full)
//
//   [<timestamp>:<LEVEL>:<file>:<line>] <message>  <fields>
//
// Full additionally ends the line with a  function="..."  field.
// Without color the text is identical; with color, everything but the level
// is gray. Events without a location keep the default layout.
// ===========================================================================

inline void append_console_gray(std::string &out, std::string_view text, bool use_color) {

    if (use_color) {
        out += ansi_gray;
    }

    out += text;

    if (use_color) {
        out += ansi_reset;
    }
}

template <typename Event>
void append_console_located_prefix(std::string &out, const Event &event, SourceMode mode, bool use_color,
                                   bool with_timestamp) {

    std::string_view level_name = console_level_name(event.level);

    while (!level_name.empty() && level_name.back() == ' ') {
        level_name.remove_suffix(1);
    }

    const std::string_view file = event.where->file_name();

    std::string head = "[";

    if (with_timestamp) {
        head += format_timestamp(event.timestamp);
        head += ':';
    }

    std::string tail = ":";
    tail += (mode == SourceMode::Short) ? source_basename(file) : file;
    tail += ':';
    tail += std::to_string(event.where->line());
    tail += ']';

    append_console_gray(out, head, use_color);

    if (use_color) {
        out += console_level_color(event.level);
    }

    out += level_name;

    if (use_color) {
        out += ansi_reset;
    }

    append_console_gray(out, tail, use_color);

    out += ' ';
}

template <typename Event> void append_console_function(std::string &out, const Event &event, bool use_color) {

    std::string field = "function=";

    append_console_string(field, event.where->function_name());

    // The two spaces separating fields stay outside the gray run.
    out += "  ";
    append_console_gray(out, field, use_color);
}

// ===========================================================================
// Stack trace (see stacktrace.hpp for when one is printed)
//
//   <the usual event line>
//     #0 app::Service::run() at /src/service.cpp:42
//     #1 main at /src/main.cpp:10
//
// One line per frame, below the event line, in gray when colors are enabled.
// The file part is omitted when the file is unknown; so is the line when it
// is zero (glibc frames, for instance, have no debug information).
// ===========================================================================

inline void append_console_stacktrace(std::string &out, const std::vector<StackFrame> &frames, bool use_color) {

    for (std::size_t i = 0; i < frames.size(); ++i) {
        const StackFrame &frame = frames[i];

        std::string text = "  #";
        text += std::to_string(i);
        text += ' ';
        text += frame.function.empty() ? std::string_view{"??"} : std::string_view{frame.function};

        if (!frame.file.empty()) {
            text += " at ";
            text += frame.file;

            if (frame.line != 0) {
                text += ':';
                text += std::to_string(frame.line);
            }
        }

        out += '\n';
        append_console_gray(out, text, use_color);
    }
}

} // namespace detail

// ===========================================================================
// Console renderer
// ===========================================================================

struct ConsoleRenderer {

    ColorMode colors = ColorMode::Auto;
    SourceMode source = SourceMode::Never;
    // Print the stack trace of a traced exception passed with caused_by(...)
    // (error and fatal events only). Independent of `source`; ignored when
    // LOGCHAIN_WITH_STACKTRACE is not defined.
    bool stacktrace = true;
    // Journal mode (see JournalMode). Kept last so existing designated
    // initializers ({.colors = ..., .source = ..., .stacktrace = ...}) still
    // compile.
    JournalMode journal = JournalMode::Auto;

    // As written to the standard output.
    template <typename Event, typename NodeT>
    std::string render(const Event &event, const Context<NodeT> &context) const {
        return render(event, context, detail::standard_output);
    }

    // As written to `descriptor`; nullopt when the destination is neither a
    // terminal nor the journal, or unknown.
    template <typename Event, typename NodeT>
    std::string render(const Event &event, const Context<NodeT> &context, std::optional<int> descriptor) const {

        std::string out;

        out.reserve(event.message.size() + 96);

        const bool use_color = detail::console_use_color(colors, descriptor);
        const bool use_journal = detail::console_use_journal(journal, descriptor);
        const bool located = source != SourceMode::Never && event.where.has_value();

        if (located) {
            detail::append_console_located_prefix(out, event, source, use_color, !use_journal);
        } else {
            if (!use_journal) {
                out += detail::format_timestamp(event.timestamp);
                out += ' ';
            }

            out += '[';

            detail::append_console_level(out, event.level, use_color);

            out += "] ";
        }

        out += event.message;

        detail::append_console_fields(*context.underlying_node(), out);

        if (located && source == SourceMode::Full) {
            detail::append_console_function(out, event, use_color);
        }

        if (stacktrace) {
            detail::append_console_stacktrace(out, detail::resolve_event_stack_frames(event), use_color);
        }

        if (use_journal) {
            detail::apply_journal_priority(out, event.level);
        }

        return out;
    }
};

} // namespace logchain

#undef LOGCHAIN_ISATTY
