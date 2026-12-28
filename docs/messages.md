Previous step [Getting Started](getting_started.md) · [Index](index.md) · Next step [Rendering](rendering.md)

# Messages and Fields

## The message

A message followed by arguments is a `std::format` string. It is checked **at compile time**: a missing argument, a wrong specifier or an unbalanced brace does not compile.

```cpp
logger.info()("{} requests in {:.1f} s", count, seconds);   // checked
logger.info()("{} requests in {} s", count);                // does not compile
```

The format string uses all the arguments but:

* a `caused_by(ex)` given right after the message;
* the trailing `named(...)` or `extra(...)` arguments, which are fields.

```cpp
LOG_ERROR(logger, "request {} failed", caused_by(ex), request_id, extra(user));
```

A message with **no argument** is written verbatim. It is not a format string: braces are ordinary characters, and it may be built at run time.

```cpp
logger.info()(build_message());
```

### A format string known at run time

`runtime_format()` gives up the check. The log call then throws `std::format_error` when the string does not match the arguments.

```cpp
logger.info()(runtime_format(translated), count);
```

## Field values

The values of `named()`, `extra()` and of a context can be:

| Type | Console | JSON |
| :--- | :------ | :--- |
| `std::string`, `std::string_view`, `const char *`, `char *`, array of `char` | text, quoted when needed | string |
| null `const char *` | `null` | `null` |
| `bool`, integers, floating point | value | value |
| enumeration | name of the enumerator, or its number when no enumerator has the value | string, or number |
| `std::optional<T>` | the value, or `null` | the value, or `null` |
| aggregate of these types | `{member=value ...}` | object |

When several enumerators share a value, the first one declared is written. An array of `char` is read up to its first null character, or whole when it has none. A C string must be null terminated.

Other pointers are refused at compile time.

Previous step [Getting Started](getting_started.md) · [Index](index.md) · Next step [Rendering](rendering.md)
