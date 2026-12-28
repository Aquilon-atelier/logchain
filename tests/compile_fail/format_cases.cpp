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

// Sources that must not compile (and one that must), see CMakeLists.txt.

#include <logchain/logger.hpp>

#include <string>

int main() {
    logchain::ConsoleSink sink;
    logchain::Logger logger(logchain::target(sink));

#if defined(CASE_VALID)
    const std::string text = "runtime {text}";
    logger.info()("value {} {:>3}", 1, "a", logchain::named("k", 1));
    logger.info()(text);
    logger.info()(logchain::runtime_format(text), 1);
#elif defined(CASE_MISSING_ARGUMENT)
    logger.info()("{} {}", 1);
#elif defined(CASE_BAD_SPECIFIER)
    logger.info()("{:d}", "text");
#elif defined(CASE_NAMED_NOT_FORMATTED)
    logger.log(logchain::LogLevel::info, "{} {}", 1, logchain::named("k", 2));
#elif defined(CASE_UNBALANCED_BRACE)
    LOGCHAIN_LOG_INFO(logger, "{ {}", 1);
#elif defined(CASE_RUNTIME_STRING)
    const std::string text = "{}";
    logger.info()(text, 1);
#else
#error "no case selected"
#endif
}
