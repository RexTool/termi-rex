#pragma once

#include <cstdint>
#include <expected>
#include <filesystem>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

struct sqlite3;

namespace termi_rex::document {

struct Note {
    std::int64_t id = 0;
    std::string title;
    std::string content;
    std::string tags;
    std::string sourcePath;
    std::string createdAt;
    std::string updatedAt;
};

struct NoteSummary {
    std::int64_t id = 0;
    std::string title;
    std::string tags;
    std::string preview;
    std::string updatedAt;
};

struct SearchResult {
    std::int64_t id = 0;
    std::string title;
    std::string snippet;
    double score = 0.0;
};

class NoteStore {
public:
    NoteStore() = default;
    ~NoteStore();

    NoteStore(const NoteStore&) = delete;
    NoteStore& operator=(const NoteStore&) = delete;
    NoteStore(NoteStore&& other) noexcept;
    NoteStore& operator=(NoteStore&& other) noexcept;

    [[nodiscard]] std::expected<void, std::string> open(const std::filesystem::path& dbPath);
    [[nodiscard]] std::expected<void, std::string> openInMemory();
    void close();
    [[nodiscard]] bool isOpen() const { return db_ != nullptr; }

    [[nodiscard]] std::expected<Note, std::string> createNote(
        std::string_view title,
        std::string_view content = "",
        std::string_view tags = "",
        std::string_view sourcePath = "");

    [[nodiscard]] std::expected<void, std::string> updateNote(
        std::int64_t id,
        std::string_view title,
        std::string_view content,
        std::optional<std::string_view> tags = std::nullopt);

    [[nodiscard]] std::expected<bool, std::string> deleteNote(std::int64_t id);

    [[nodiscard]] std::expected<std::optional<Note>, std::string> getNote(std::int64_t id) const;
    [[nodiscard]] std::expected<std::optional<Note>, std::string> findByTitle(std::string_view title) const;
    [[nodiscard]] std::expected<std::optional<Note>, std::string> findBySourcePath(std::string_view path) const;

    [[nodiscard]] std::expected<std::vector<NoteSummary>, std::string> listNotes(
        int limit = 100,
        int offset = 0) const;

    [[nodiscard]] std::expected<std::vector<SearchResult>, std::string> searchNotes(
        std::string_view query,
        int limit = 25) const;

    [[nodiscard]] std::expected<std::vector<Note>, std::string> retrieveRelevantNotes(
        std::string_view query,
        int maxNotes = 5,
        std::optional<std::int64_t> excludeNoteId = std::nullopt) const;

    [[nodiscard]] std::expected<Note, std::string> importTextFile(
        const std::filesystem::path& filePath,
        std::string_view titleOverride = "");

    [[nodiscard]] std::expected<void, std::string> exportTextFile(
        std::int64_t id,
        const std::filesystem::path& filePath) const;

    [[nodiscard]] int countNotes() const;

private:
    sqlite3* db_ = nullptr;
    mutable std::recursive_mutex mutex_;

    [[nodiscard]] std::expected<void, std::string> initializeSchema();
    [[nodiscard]] std::string lastError() const;
};

}  // namespace termi_rex::document
