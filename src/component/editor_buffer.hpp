#pragma once

#include <string>
#include <string_view>
#include <utility>

namespace termi_rex::component {

[[nodiscard]] int lineCount(std::string_view text);
[[nodiscard]] std::pair<int, int> lineAndColumn(std::string_view text, int byteOffset);
[[nodiscard]] int offsetForLine(std::string_view text, int lineNumber);
[[nodiscard]] int lineStartOffset(std::string_view text, int byteOffset);
[[nodiscard]] int lineEndOffset(std::string_view text, int byteOffset);
[[nodiscard]] int appendOffset(std::string_view text, int byteOffset);
bool deleteCharAt(std::string& text, int& byteOffset);
void openLineBelow(std::string& text, int& byteOffset);

}  // namespace termi_rex::component
