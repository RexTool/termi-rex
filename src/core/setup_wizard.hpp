#pragma once

#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

#include "core/config.hpp"

namespace termi_rex::core {

struct DetectedLocalAi {
    bool hasOllama = false;
    std::vector<std::string> ollamaModels;
    std::string localCliTool;  // e.g. "llama-cli" or "mlx_lm.generate" if found
};

// Scans the machine for pre-installed local AI tools and Ollama models.
[[nodiscard]] DetectedLocalAi detectLocalAi();

// Parses the text output of `ollama list` into model names.
[[nodiscard]] std::vector<std::string> parseOllamaListOutput(std::string_view output);

// Returns true if an interactive first-run setup should run (config missing and TTY attached).
[[nodiscard]] bool shouldRunFirstTimeSetup(const std::filesystem::path& explicitConfigPath);

// Interactive color-coded setup wizard using the provided streams (testable with stringstreams).
AppConfig runSetupWizard(
    const AppConfig& baseConfig,
    const std::filesystem::path& savePath,
    std::istream& in = std::cin,
    std::ostream& out = std::cout,
    bool useColor = true,
    const DetectedLocalAi* predetected = nullptr);

}  // namespace termi_rex::core
