#pragma once

#include <filesystem>
#include <iostream>
#include <string>

#include "core/config.hpp"

namespace termi_rex::core {

// Returns true if an interactive first-run setup should run (config missing and TTY attached).
[[nodiscard]] bool shouldRunFirstTimeSetup(const std::filesystem::path& explicitConfigPath);

// Interactive color-coded setup wizard using the provided streams (testable with stringstreams).
AppConfig runSetupWizard(
    const AppConfig& baseConfig,
    const std::filesystem::path& savePath,
    std::istream& in = std::cin,
    std::ostream& out = std::cout,
    bool useColor = true);

}  // namespace termi_rex::core
