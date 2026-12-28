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

#include <cstdint>
#include <optional>
#include <string>

using namespace logchain;

namespace {

enum class State : std::uint8_t { idle = 1, running = 2, also_running = 2 };
enum Plain { plain_value };

struct Report {
    const char *name;
    const char *none;
    char tag[4];
    char full[3];
    State state;
    std::optional<int> code;
    std::optional<State> previous;
};

struct Line : Sink {
    std::string last;
    void write(std::string_view line) override { last = line; }
};

template <typename T> std::string console_field(const T &value) {
    Line sink;
    Logger logger(Target(ConsoleRenderer{.journal = JournalMode::Never}, sink));
    logger.info()("m", named("v", value));
    const auto at = sink.last.find("v=");
    return at == std::string::npos ? sink.last : sink.last.substr(at + 2);
}

template <typename T> std::string json_field(const T &value) { return to_json(value); }

TEST(FieldTypes, c_strings) {
    const char *text = "a b";
    const char *none = nullptr;
    char buffer[] = "xy";
    char *pointer = buffer;

    EXPECT_EQ(console_field("plain"), "plain");
    EXPECT_EQ(console_field(text), "\"a b\"");
    EXPECT_EQ(console_field(pointer), "xy");
    EXPECT_EQ(console_field(none), "null");
    EXPECT_EQ(json_field(text), "\"a b\"");
    EXPECT_EQ(json_field(pointer), "\"xy\"");
    EXPECT_EQ(json_field(none), "null");
}

TEST(FieldTypes, enums_are_written_by_name) {
    EXPECT_EQ(console_field(State::idle), "idle");
    EXPECT_EQ(console_field(State::also_running), "running"); // the first one declared
    EXPECT_EQ(console_field(static_cast<State>(9)), "9");
    EXPECT_EQ(console_field(plain_value), "plain_value");
    EXPECT_EQ(json_field(State::idle), "\"idle\"");
    EXPECT_EQ(json_field(static_cast<State>(9)), "9");
}

TEST(FieldTypes, same_named_local_enums_do_not_share_their_names) {
    const auto first = [] {
        enum class Local { alpha };
        return console_field(Local::alpha);
    };
    const auto second = [] {
        enum class Local { beta };
        return console_field(Local::beta);
    };

    EXPECT_EQ(first(), "alpha");
    EXPECT_EQ(second(), "beta");
}

TEST(FieldTypes, optionals) {
    EXPECT_EQ(console_field(std::optional<int>{4}), "4");
    EXPECT_EQ(console_field(std::optional<int>{}), "null");
    EXPECT_EQ(console_field(std::optional<std::string>{"s"}), "s");
    EXPECT_EQ(json_field(std::optional<int>{4}), "4");
    EXPECT_EQ(json_field(std::optional<std::optional<int>>{std::optional<int>{}}), "null");
}

TEST(FieldTypes, members_of_an_aggregate) {
    const Report report{"n", nullptr, "ab", {'x', 'y', 'z'}, State::running, std::nullopt, State::idle};

    EXPECT_EQ(console_field(report),
              "{name=n none=null tag=ab full=xyz state=running code=null previous=idle}");
    EXPECT_EQ(json_field(report), "{\"name\":\"n\",\"none\":null,\"tag\":\"ab\",\"full\":\"xyz\","
                                  "\"state\":\"running\",\"code\":null,\"previous\":\"idle\"}");
}

} // namespace
