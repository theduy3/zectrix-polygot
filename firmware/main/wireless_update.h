#pragma once

#include <string_view>

#include "esp_err.h"

namespace monica::wireless_update {

enum class Status { Updated, NoUpdate, Failed, NotConfigured };

esp_err_t InitConfigStore();
bool CheckWiFi();
bool HandleConsoleCommand(std::string_view line);
Status Run();

}  // namespace monica::wireless_update
