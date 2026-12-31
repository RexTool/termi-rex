#include "component/editor_buffer.hpp"

#include <algorithm>
#include <cstddef>

namespace termi_rex::component {

namespace {

std::size_t clampOffset(std::string_view text, int byteOffset) {
    if (byteOffset <= 0) return 0;
    const auto off = static_cast<std::size_t>(byteOffset);
    return std::min(off, text.size());
}

std::size_t utf8Next(std::string_view text, std::size_t pos) {
    if (pos >= text.size()) return text.size();
    ++pos;
    while (pos < text.size() && (static_cast<unsigned char>(text[pos]) & 0xC0) == 0x80) {
        ++pos;
    }
    return pos;
}

}  // namespace

int lineCount(std::string_view text) {
    int count = 1;
    for (char ch : text) {
        if (ch == '\n') ++count;
    }
    return count;
}

std::pair<int, int> lineAndColumn(std::string_view text, int byteOffset) {
    const std::size_t limit = clampOffset(text, byteOffset);
    int line = 1;
    int col = 1;
    for (std::size_t i = 0; i < limit; ++i) {
        if (text[i] == '\n') {
            ++line;
            col = 1;
        } else if ((static_cast<unsigned char>(text[i]) & 0xC0) != 0x80) {
            ++col;
        }
    }
    return {line, col};
}

int offsetForLine(std::string_view text, int lineNumber) {
    if (lineNumber <= 1 || text.empty()) return 0;
    int currentLine = 1;
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (text[i] == '\n') {
            ++currentLine;
            if (currentLine == lineNumber) {
                return static_cast<int>(i + 1);
            }
        }
    }
    // Clamp to the beginning of the last line when lineNumber > lineCount.
    return lineStartOffset(text, static_cast<int>(text.size()));
}

int lineStartOffset(std::string_view text, int byteOffset) {
    std::size_t pos = clampOffset(text, byteOffset);
    while (pos > 0 && text[pos - 1] != '\n') {
        --pos;
    }
    return static_cast<int>(pos);
}

int lineEndOffset(std::string_view text, int byteOffset) {
    std::size_t pos = clampOffset(text, byteOffset);
    while (pos < text.size() && text[pos] != '\n') {
        ++pos;
    }
    return static_cast<int>(pos);
}

int appendOffset(std::string_view text, int byteOffset) {
    const std::size_t pos = clampOffset(text, byteOffset);
    if (pos >= text.size() || text[pos] == '\n') {
        return static_cast<int>(pos);
    }
    return static_cast<int>(utf8Next(text, pos));
}

bool deleteCharAt(std::string& text, int& byteOffset) {
    const std::size_t pos = clampOffset(text, byteOffset);
    if (pos >= text.size()) {
        return false;
    }
    const std::size_t next = utf8Next(text, pos);
    text.erase(pos, next - pos);
    byteOffset = static_cast<int>(std::min(pos, text.size()));
    return true;
}

void openLineBelow(std::string& text, int& byteOffset) {
    const int end = lineEndOffset(text, byteOffset);
    text.insert(static_cast<std::size_t>(end), 1, '\n');
    byteOffset = end + 1;
}

}  // namespace termi_rex::component
