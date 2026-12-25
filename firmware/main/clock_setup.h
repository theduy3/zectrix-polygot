#pragma once

#include <ctime>
#include <optional>
#include <string_view>

namespace monica {

std::optional<std::tm> ParseLocalTime(std::string_view input);

}  // namespace monica
