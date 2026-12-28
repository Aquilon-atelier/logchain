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

#include <logchain/logger.hpp>

#include <gtest/gtest.h>

#include <concepts>
#include <format>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

using namespace logchain;

namespace {

struct Lines : Sink {
    std::vector<std::string> lines;
    void write(std::string_view line) override { lines.emplace_back(line); }
};

bool ends_with_message(const std::string &line, std::string_view message) { return line.ends_with(message); }

// The message type only depends on the arguments that are formatted.
using NamedInt = decltype(named("k", 1));
static_assert(std::same_as<MessageFor<>, Located>);
static_assert(std::same_as<MessageFor<int &, const char (&)[3]>, FormatMessage<int, char[3]>>);
static_assert(std::same_as<MessageFor<int, NamedInt, NamedInt>, FormatMessage<int>>);
static_assert(std::same_as<MessageFor<NamedInt>, FormatMessage<>>);
static_assert(std::same_as<MessageFor<NamedInt, int>, FormatMessage<NamedInt, int>> ||
              !std::formattable<NamedInt, char>);
static_assert(std::same_as<MessageFor<detail::CausedBy>, Located>);
static_assert(std::same_as<MessageFor<detail::CausedBy, int>, FormatMessage<int>>);

template <typename... Args> void my_log(Logger<Target<ConsoleRenderer>> &logger, MessageFor<Args...> message,
                                        Args &&...args) {
    logger.log(LogLevel::info, message, std::forward<Args>(args)...);
}

class MessageTest : public ::testing::Test {
  protected:
    Lines sink;
    Logger<Target<ConsoleRenderer>> logger{Target(ConsoleRenderer{.source = SourceMode::Short, .journal = JournalMode::Never}, sink)};
};

TEST_F(MessageTest, a_message_alone_is_written_verbatim) {
    const std::string built = "built {at} run time {";

    logger.info()(built);
    logger.info()("literal {}");

    ASSERT_EQ(sink.lines.size(), 2u);
    EXPECT_TRUE(ends_with_message(sink.lines[0], built));
    EXPECT_TRUE(ends_with_message(sink.lines[1], "literal {}"));
}

TEST_F(MessageTest, arguments_are_formatted_by_every_entry_point) {
    int lvalue = 7;
    const std::string name = "bob";

    logger.log(LogLevel::info, "log {} {}", lvalue, name);
    logger.info()("proxy {:>4}", "ab");
    LOGCHAIN_LOG_INFO(logger, "macro {:03}", lvalue);

    ASSERT_EQ(sink.lines.size(), 3u);
    EXPECT_TRUE(ends_with_message(sink.lines[0], "log 7 bob"));
    EXPECT_TRUE(ends_with_message(sink.lines[1], "proxy   ab"));
    EXPECT_TRUE(ends_with_message(sink.lines[2], "macro 007"));
}

TEST_F(MessageTest, a_run_time_format_is_not_checked_and_may_throw) {
    const std::string format = "count {}";

    logger.info()(runtime_format(format), 3);

    ASSERT_EQ(sink.lines.size(), 1u);
    EXPECT_TRUE(ends_with_message(sink.lines[0], "count 3"));
    EXPECT_THROW(logger.info()(runtime_format("{} {}"), 1), std::format_error);
}

TEST_F(MessageTest, a_wrapper_keeps_the_location_of_its_caller) {
    const std::source_location here = std::source_location::current();

    my_log(logger, "wrapped {}", 1); // here.line() + 2

    ASSERT_EQ(sink.lines.size(), 1u);
    EXPECT_NE(sink.lines[0].find(":" + std::to_string(here.line() + 2) + "]"), std::string::npos) << sink.lines[0];
    EXPECT_TRUE(ends_with_message(sink.lines[0], "wrapped 1"));
}

TEST_F(MessageTest, a_cause_is_not_a_format_argument) {
    const std::runtime_error error("broken");

    LOGCHAIN_LOG_ERROR(logger, "while {}", caused_by(error), "reading");
    logger.error()("verbatim {}", caused_by(error));

    ASSERT_EQ(sink.lines.size(), 2u);
    EXPECT_NE(sink.lines[0].find("while reading"), std::string::npos) << sink.lines[0];
    EXPECT_NE(sink.lines[1].find("verbatim {}"), std::string::npos) << sink.lines[1];
}

} // namespace
