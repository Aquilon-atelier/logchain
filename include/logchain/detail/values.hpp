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

#include <array>
#include <cstddef>
#include <meta>
#include <optional>
#include <string.h>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

// ===========================================================================
// What the JSON and console renderers share about the types of the fields.
// ===========================================================================

namespace logchain::detail {

template <typename T> struct is_optional : std::false_type {};

template <typename T> struct is_optional<std::optional<T>> : std::true_type {};

template <typename T> inline constexpr bool is_optional_v = is_optional<T>::value;

// std::string, std::string_view, and C strings (pointers and arrays of char).
template <typename T>
inline constexpr bool is_c_string_v =
    std::is_same_v<std::decay_t<T>, char *> || std::is_same_v<std::decay_t<T>, const char *>;

template <typename T>
inline constexpr bool is_string_v =
    std::is_same_v<T, std::string> || std::is_same_v<T, std::string_view> || is_c_string_v<T>;

// The text of a string field; nullopt for a null pointer. An array is read up
// to its first null character, or whole when it has none.
template <typename T> std::optional<std::string_view> string_value(const T &value) {
    if constexpr (std::is_array_v<T>) {
        return std::string_view(value, ::strnlen(value, std::extent_v<T>));
    } else if constexpr (std::is_pointer_v<T>) {
        if (value == nullptr) {
            return std::nullopt;
        }
        return std::string_view(value);
    } else {
        return std::string_view(value);
    }
}

// Enumerators. Only values and names leave the constant evaluation, no
// reflection (see the comment of members.hpp, GCC PR 127002).
template <typename E> consteval std::size_t enumerator_count() { return std::meta::enumerators_of(^^E).size(); }

template <typename E> consteval auto make_enumerator_table() {
    std::array<std::pair<E, const char *>, enumerator_count<E>()> table{};
    std::size_t i = 0;
    for (const std::meta::info enumerator : std::meta::enumerators_of(^^E)) {
        table[i++] = {std::meta::extract<E>(enumerator),
                      std::define_static_string(std::meta::identifier_of(enumerator))};
    }
    return table;
}

template <typename E> inline constexpr auto enumerator_table = make_enumerator_table<E>();

// The name of the enumerator of `value`; empty when no enumerator has it. The
// first one declared wins when several share the value.
template <typename E> std::string_view enumerator_name(E value) {
    for (const auto &[enumerator, name] : enumerator_table<E>) {
        if (enumerator == value) {
            return name;
        }
    }
    return {};
}

} // namespace logchain::detail
