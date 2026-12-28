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

// The console renderer looks at the stream the line is written to.

#include <logchain/logger.hpp>

#include <gtest/gtest.h>

#include <cstdlib>
#include <fcntl.h>
#include <iostream>
#include <optional>
#include <sstream>
#include <string>
#include <sys/stat.h>
#include <unistd.h>

using namespace logchain;

namespace {

// A sink that says it writes to `fd`.
struct DescriptorSink : Sink {
    std::optional<int> fd;
    std::string last;

    explicit DescriptorSink(std::optional<int> d) : fd(d) {}
    void write(std::string_view line) override { last = line; }
    std::optional<int> descriptor() const noexcept override { return fd; }
};

struct Pipe {
    int ends[2]{-1, -1};

    Pipe() { EXPECT_EQ(::pipe(ends), 0); }
    ~Pipe() {
        ::close(ends[0]);
        ::close(ends[1]);
    }

    // What systemd would put in JOURNAL_STREAM for this stream.
    std::string journal_stream() const {
        struct stat st {};
        EXPECT_EQ(::fstat(ends[1], &st), 0);
        return std::to_string(st.st_dev) + ":" + std::to_string(st.st_ino);
    }
};

class StreamDetection : public ::testing::Test {
  protected:
    void TearDown() override { ::unsetenv("JOURNAL_STREAM"); }
};

std::string line_for(DescriptorSink &sink, const ConsoleRenderer &renderer = {}) {
    Logger logger(Target(renderer, sink));
    logger.error()("m");
    return sink.last;
}

TEST_F(StreamDetection, console_sink_knows_the_standard_streams) {
    std::ostringstream other;

    EXPECT_EQ(ConsoleSink{}.descriptor(), 1);
    EXPECT_EQ(ConsoleSink{std::cout}.descriptor(), 1);
    EXPECT_EQ(ConsoleSink{std::cerr}.descriptor(), 2);
    EXPECT_EQ(ConsoleSink{std::clog}.descriptor(), 2);
    EXPECT_EQ(ConsoleSink{other}.descriptor(), std::nullopt);
}

TEST_F(StreamDetection, the_journal_is_detected_on_the_stream_of_the_sink) {
    Pipe journal;
    Pipe elsewhere;
    ::setenv("JOURNAL_STREAM", journal.journal_stream().c_str(), 1);

    DescriptorSink connected{journal.ends[1]};
    DescriptorSink redirected{elsewhere.ends[1]};
    DescriptorSink unknown{std::nullopt};

    EXPECT_TRUE(line_for(connected).starts_with("<3>")) << connected.last;
    EXPECT_FALSE(line_for(redirected).starts_with("<")) << redirected.last;
    EXPECT_FALSE(line_for(unknown).starts_with("<")) << unknown.last;
}

TEST_F(StreamDetection, colors_follow_the_terminal_of_the_sink) {
    const int terminal = ::posix_openpt(O_RDWR | O_NOCTTY);
    ASSERT_GE(terminal, 0);
    Pipe pipe;
    const ConsoleRenderer renderer{.journal = JournalMode::Never};

    DescriptorSink tty{terminal};
    DescriptorSink piped{pipe.ends[1]};
    DescriptorSink unknown{std::nullopt};

    EXPECT_NE(line_for(tty, renderer).find('\x1b'), std::string::npos);
    EXPECT_EQ(line_for(piped, renderer).find('\x1b'), std::string::npos);
    EXPECT_EQ(line_for(unknown, renderer).find('\x1b'), std::string::npos);

    ::close(terminal);
}

// Standard error connected to the journal, standard output not: the case of a
// service whose output is redirected. Run in a fresh process, since the
// detection of the standard streams is done once.
void log_to_standard_error_connected_to_the_journal() {
    Pipe journal;
    ::setenv("JOURNAL_STREAM", journal.journal_stream().c_str(), 1);
    ::dup2(journal.ends[1], STDERR_FILENO);

    ConsoleSink sink(std::cerr);
    Logger logger(target(sink));
    logger.error()("to the journal");

    char text[64]{};
    const ssize_t size = ::read(journal.ends[0], text, sizeof text - 1);
    std::exit(size > 0 && std::string_view(text).starts_with("<3>") ? 0 : 1);
}

TEST_F(StreamDetection, standard_error_alone_connected_to_the_journal) {
    GTEST_FLAG_SET(death_test_style, "threadsafe");

    EXPECT_EXIT(log_to_standard_error_connected_to_the_journal(), ::testing::ExitedWithCode(0), "");
}

} // namespace
