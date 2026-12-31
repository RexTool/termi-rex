#include "document/buffer_manager.hpp"

#include <algorithm>
#include <utility>

namespace termi_rex::document {

int BufferManager::addBuffer(
    std::string title,
    std::string content,
    std::optional<std::filesystem::path> filePath,
    std::optional<std::int64_t> noteId) {
    EditorBuffer buf;
    buf.id = nextId_++;
    buf.title = title.empty() ? "Untitled" : std::move(title);
    buf.originalContent = content;
    buf.content = std::move(content);
    buf.filePath = std::move(filePath);
    buf.noteId = noteId;
    buf.cursorPos = 0;

    buffers_.push_back(std::move(buf));
    activeIndex_ = buffers_.size() - 1;
    return buffers_.back().id;
}

bool BufferManager::focusByFilePath(const std::filesystem::path& path) {
    std::error_code ec;
    const auto targetAbs = std::filesystem::weakly_canonical(path, ec);
    for (std::size_t i = 0; i < buffers_.size(); ++i) {
        if (!buffers_[i].filePath.has_value()) continue;
        std::error_code ec2;
        const auto curAbs = std::filesystem::weakly_canonical(*buffers_[i].filePath, ec2);
        if ((!ec && !ec2 && curAbs == targetAbs) ||
            buffers_[i].filePath->string() == path.string()) {
            activeIndex_ = i;
            return true;
        }
    }
    return false;
}

bool BufferManager::focusByNoteId(std::int64_t noteId) {
    for (std::size_t i = 0; i < buffers_.size(); ++i) {
        if (buffers_[i].noteId.has_value() && *buffers_[i].noteId == noteId) {
            activeIndex_ = i;
            return true;
        }
    }
    return false;
}

bool BufferManager::focusById(int bufferId) {
    for (std::size_t i = 0; i < buffers_.size(); ++i) {
        if (buffers_[i].id == bufferId) {
            activeIndex_ = i;
            return true;
        }
    }
    return false;
}

bool BufferManager::focusByIndex(std::size_t index) {
    if (index >= buffers_.size()) return false;
    activeIndex_ = index;
    return true;
}

void BufferManager::next() {
    if (buffers_.empty()) return;
    activeIndex_ = (activeIndex_ + 1) % buffers_.size();
}

void BufferManager::prev() {
    if (buffers_.empty()) return;
    activeIndex_ = (activeIndex_ + buffers_.size() - 1) % buffers_.size();
}

bool BufferManager::closeActive(bool force) {
    if (buffers_.empty()) return false;
    return closeById(buffers_[activeIndex_].id, force);
}

bool BufferManager::closeById(int bufferId, bool force) {
    for (std::size_t i = 0; i < buffers_.size(); ++i) {
        if (buffers_[i].id != bufferId) continue;
        if (!force && buffers_[i].isModified()) {
            return false;
        }
        buffers_.erase(buffers_.begin() + static_cast<std::ptrdiff_t>(i));
        if (buffers_.empty()) {
            activeIndex_ = 0;
        } else if (activeIndex_ >= buffers_.size()) {
            activeIndex_ = buffers_.size() - 1;
        } else if (i < activeIndex_) {
            --activeIndex_;
        }
        return true;
    }
    return false;
}

EditorBuffer& BufferManager::active() {
    return buffers_[activeIndex_];
}

const EditorBuffer& BufferManager::active() const {
    return buffers_[activeIndex_];
}

bool BufferManager::hasUnsavedBuffers() const {
    return std::any_of(buffers_.begin(), buffers_.end(), [](const EditorBuffer& b) {
        return b.isModified();
    });
}

}  // namespace termi_rex::document
