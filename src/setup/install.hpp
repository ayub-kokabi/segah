#pragma once

#include <windows.h>

#include <functional>

namespace segah::setup {

using ProgressCallback = std::function<void(float)>;

bool Install(HINSTANCE instance, const ProgressCallback& progress);

void Uninstall(const ProgressCallback& progress);

}
