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
#include <logchain/event.hpp>
#include <logchain/stacktrace.hpp>

#include <concepts>
#include <cstddef>
#include <format>
#include <source_location>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <utility>

// ===========================================================================
// The message parameter of a log call.
//
// A message followed by arguments is a std::format string: it is checked at
// compile time against the arguments it formats, that is all of them but a
// leading caused_by(...), and the trailing named(...) or extra(...) fields.
//
// A message with nothing after it is written verbatim: it is not a format
// string, and may be built at run time.
// ===========================================================================

namespace logchain {

// A format string that is only known at run time: it is not checked, and the
// log call throws std::format_error when it does not match the arguments.
struct RuntimeFormat {
    std::string_view text;
};

[[nodiscard]] constexpr RuntimeFormat runtime_format(std::string_view text) noexcept { return RuntimeFormat{text}; }

template <typename... FormatArgs> struct FormatMessage {
    std::string_view message;
    std::source_location loc;

    template <typename S>
        requires std::convertible_to<const S &, std::string_view>
    consteval FormatMessage(const S &m, std::source_location l = std::source_location::current())
        : message(m), loc(l) {
        [[maybe_unused]] const std::format_string<FormatArgs...> check(m);
    }

    constexpr FormatMessage(RuntimeFormat m, std::source_location l = std::source_location::current()) noexcept
        : message(m.text), loc(l) {}
};

namespace detail {

template <typename... Ts> struct named_suffix_count;

template <> struct named_suffix_count<> : std::integral_constant<std::size_t, 0> {};

template <typename FirstT, typename... RestT> struct named_suffix_count<FirstT, RestT...> {
  private:
    static constexpr std::size_t rest_count = named_suffix_count<RestT...>::value;

    static constexpr bool rest_is_all_named = rest_count == sizeof...(RestT);

  public:
    static constexpr std::size_t value = rest_is_all_named && is_named_v<FirstT> ? rest_count + 1 : rest_count;
};

template <typename... Args> inline constexpr std::size_t named_count_v = named_suffix_count<Args...>::value;

// How many of the arguments (caused_by excluded) the message formats.
template <typename... Args> consteval std::size_t format_count() {
    if constexpr (sizeof...(Args) == 0) {
        return 0;
    } else if constexpr (is_extra_v<Args...[sizeof...(Args) - 1]>) {
        return sizeof...(Args) - 1;
    } else {
        return sizeof...(Args) - named_count_v<Args...>;
    }
}

template <typename Tuple, typename Indexes> struct format_message;

template <typename Tuple, std::size_t... Is> struct format_message<Tuple, std::index_sequence<Is...>> {
    using type = FormatMessage<std::tuple_element_t<Is, Tuple>...>;
};

template <typename... Args> struct message_for {
    using type = typename format_message<std::tuple<Args...>, std::make_index_sequence<format_count<Args...>()>>::type;
};

template <> struct message_for<> {
    using type = Located;
};

template <typename... Rest> struct message_for<CausedBy, Rest...> : message_for<Rest...> {};

} // namespace detail

// The type of the message of a log call whose other arguments are `Args`. A
// helper that forwards to Logger::log() declares its message parameter with it:
//
//     template <typename... Args>
//     void my_log(MessageFor<Args...> message, Args &&...args) {
//         logger.log(LogLevel::info, message, std::forward<Args>(args)...);
//     }
template <typename... Args>
using MessageFor = typename detail::message_for<std::remove_cvref_t<Args>...>::type;

} // namespace logchain
