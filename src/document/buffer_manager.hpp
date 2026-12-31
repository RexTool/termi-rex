#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace termi_rex::document {

struct EditorBuffer {
    int id = 0;
    std::string title = "Untitled";
    std::string content;
    std::string originalContent;
    std::optional<std::filesystem::path> filePath;
    std::optional<std::int64_t> noteId;
    int cursorPos = 0;

    [[nodiscard]] bool isModified() const { return content != originalContent; }
};

class BufferManager {
public:
    BufferManager() = default;

    // Adds a new buffer and activates it. Returns its buffer ID.
    int addBuffer(
        std::string title,
        std::string content,
        std::optional<std::filesystem::path> filePath = std::nullopt,
        std::optional<std::int64_t> noteId = std::nullopt);

    // Switches to an existing buffer matching filePath or noteId if present.
    bool focusByFilePath(const std::filesystem::path& path);
    bool focusByNoteId(std::int64_t noteId);
    bool focusById(int bufferId);
    bool focusByIndex(std::size_t index);

    void next();
    void prev();

    // Closes the active buffer (or buffer with bufferId). Returns false if not found
    // or if force == false and buffer has unsaved changes.
    bool closeActive(bool force = false);
    bool closeById(int bufferId, bool force = false);

    [[nodiscard]] bool empty() const { return buffers_.empty(); }
    [[nodiscard]] std::size_t size() const { return buffers_.size(); }
    [[nodiscard]] std::size_t activeIndex() const { return activeIndex_; }
    [[nodiscard]] const std::vector<EditorBuffer>& buffers() const { return buffers_; }

    [[nodiscard]] EditorBuffer& active();
    [[nodiscard]] const EditorBuffer& active() const;
    [[nodiscard]] bool hasUnsavedBuffers() const;

private:
    int nextId_ = 1;
    std::size_t activeIndex_ = 0;
    std::vector<EditorBuffer> buffers_;
};

}  // namespace termi_rex::document
