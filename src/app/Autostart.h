#pragma once

#include <string>

namespace fur {

bool ApplyAutoStart(bool enabled, std::string* errorText);
bool IsAutoStartEnabled();

}
