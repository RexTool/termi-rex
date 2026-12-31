#include "document/note_store.hpp"

#include <sqlite3.h>

#include <algorithm>
#include <cctype>
#include <set>
#include <system_error>
#include <utility>

#include "document/document.hpp"

namespace fs = std::filesystem;

namespace termi_rex::document {

namespace {

class Stmt {
public:
    Stmt() = default;
    ~Stmt() { reset(); }

    Stmt(const Stmt&) = delete;
    Stmt& operator=(const Stmt&) = delete;

    std::expected<void, std::string> prepare(sqlite3* db, const char* sql) {
        reset();
        if (sqlite3_prepare_v2(db, sql, -1, &stmt_, nullptr) != SQLITE_OK) {
            return std::unexpected(std::string(sqlite3_errmsg(db)));
        }
        return {};
    }

    sqlite3_stmt* get() const { return stmt_; }

    void reset() {
        if (stmt_) {
            sqlite3_finalize(stmt_);
            stmt_ = nullptr;
        }
    }

private:
    sqlite3_stmt* stmt_ = nullptr;
};

void bindText(sqlite3_stmt* stmt, int idx, std::string_view text) {
    sqlite3_bind_text(
        stmt,
        idx,
        text.data(),
        static_cast<int>(text.size()),
        SQLITE_TRANSIENT);
}

std::string colText(sqlite3_stmt* stmt, int col) {
    const unsigned char* raw = sqlite3_column_text(stmt, col);
    if (!raw) return {};
    const int bytes = sqlite3_column_bytes(stmt, col);
    return std::string(reinterpret_cast<const char*>(raw), static_cast<std::size_t>(bytes));
}

Note readNoteRow(sqlite3_stmt* stmt) {
    Note n;
    n.id = sqlite3_column_int64(stmt, 0);
    n.title = colText(stmt, 1);
    n.content = colText(stmt, 2);
    n.tags = colText(stmt, 3);
    n.sourcePath = colText(stmt, 4);
    n.createdAt = colText(stmt, 5);
    n.updatedAt = colText(stmt, 6);
    return n;
}

std::string makePreview(std::string_view content, std::size_t maxChars = 80) {
    std::string out;
    out.reserve(std::min(maxChars, content.size()));
    bool prevSpace = false;
    for (char ch : content) {
        const char normalized = (ch == '\n' || ch == '\r' || ch == '\t') ? ' ' : ch;
        if (normalized == ' ') {
            if (prevSpace || out.empty()) continue;
            prevSpace = true;
        } else {
            prevSpace = false;
        }
        out.push_back(normalized);
        if (out.size() >= maxChars) {
            out += "...";
            break;
        }
    }
    return out;
}

std::vector<std::string> extractSearchTokens(std::string_view query, std::size_t minLen = 1) {
    std::vector<std::string> tokens;
    std::string current;
    auto flush = [&]() {
        if (current.size() >= minLen) {
            tokens.push_back(std::move(current));
        }
        current.clear();
    };

    for (unsigned char ch : query) {
        if (std::isalnum(ch) || ch == '_') {
            current.push_back(static_cast<char>(std::tolower(ch)));
        } else {
            flush();
        }
    }
    flush();
    return tokens;
}

std::string buildFtsMatchExpr(const std::vector<std::string>& tokens, std::string_view op) {
    std::string expr;
    for (std::size_t i = 0; i < tokens.size(); ++i) {
        if (i > 0) {
            expr += ' ';
            expr += op;
            expr += ' ';
        }
        expr.push_back('"');
        expr += tokens[i];
        expr += "\"*";
    }
    return expr;
}

std::string escapeLike(std::string_view input) {
    std::string out;
    out.reserve(input.size());
    for (char ch : input) {
        if (ch == '%' || ch == '_' || ch == '\\') {
            out.push_back('\\');
        }
        out.push_back(ch);
    }
    return out;
}

}  // namespace

NoteStore::~NoteStore() {
    close();
}

NoteStore::NoteStore(NoteStore&& other) noexcept : db_(other.db_) {
    other.db_ = nullptr;
}

NoteStore& NoteStore::operator=(NoteStore&& other) noexcept {
    if (this != &other) {
        close();
        db_ = other.db_;
        other.db_ = nullptr;
    }
    return *this;
}

std::string NoteStore::lastError() const {
    return db_ ? std::string(sqlite3_errmsg(db_)) : std::string("database is not open");
}

std::expected<void, std::string> NoteStore::open(const fs::path& dbPath) {
    std::lock_guard lock(mutex_);
    close();

    std::error_code ec;
    if (!dbPath.parent_path().empty()) {
        fs::create_directories(dbPath.parent_path(), ec);
        if (ec) {
            return std::unexpected("failed to create database directory: " + ec.message());
        }
    }

    if (sqlite3_open_v2(
            dbPath.string().c_str(),
            &db_,
            SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE,
            nullptr) != SQLITE_OK) {
        std::string err = lastError();
        close();
        return std::unexpected("failed to open SQLite database: " + err);
    }

    return initializeSchema();
}

std::expected<void, std::string> NoteStore::openInMemory() {
    std::lock_guard lock(mutex_);
    close();
    if (sqlite3_open_v2(
            ":memory:",
            &db_,
            SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE,
            nullptr) != SQLITE_OK) {
        std::string err = lastError();
        close();
        return std::unexpected("failed to open in-memory SQLite database: " + err);
    }
    return initializeSchema();
}

void NoteStore::close() {
    std::lock_guard lock(mutex_);
    if (db_) {
        sqlite3_close(db_);
        db_ = nullptr;
    }
}

std::expected<void, std::string> NoteStore::initializeSchema() {
    static constexpr const char* kSchemaSql = R"SQL(
PRAGMA journal_mode=WAL;
PRAGMA foreign_keys=ON;

CREATE TABLE IF NOT EXISTS notes (
    id INTEGER PRIMARY KEY AUTOINCREMENT,
    title TEXT NOT NULL,
    content TEXT NOT NULL DEFAULT '',
    tags TEXT NOT NULL DEFAULT '',
    source_path TEXT NOT NULL DEFAULT '',
    created_at TEXT NOT NULL DEFAULT (strftime('%Y-%m-%dT%H:%M:%SZ', 'now')),
    updated_at TEXT NOT NULL DEFAULT (strftime('%Y-%m-%dT%H:%M:%SZ', 'now'))
);

CREATE INDEX IF NOT EXISTS idx_notes_title ON notes(title);
CREATE INDEX IF NOT EXISTS idx_notes_source_path ON notes(source_path);

CREATE VIRTUAL TABLE IF NOT EXISTS notes_fts USING fts5(
    title,
    content,
    tags,
    content='notes',
    content_rowid='id'
);

CREATE TRIGGER IF NOT EXISTS notes_ai AFTER INSERT ON notes BEGIN
    INSERT INTO notes_fts(rowid, title, content, tags)
    VALUES (new.id, new.title, new.content, new.tags);
END;

CREATE TRIGGER IF NOT EXISTS notes_ad AFTER DELETE ON notes BEGIN
    INSERT INTO notes_fts(notes_fts, rowid, title, content, tags)
    VALUES ('delete', old.id, old.title, old.content, old.tags);
END;

CREATE TRIGGER IF NOT EXISTS notes_au AFTER UPDATE ON notes BEGIN
    INSERT INTO notes_fts(notes_fts, rowid, title, content, tags)
    VALUES ('delete', old.id, old.title, old.content, old.tags);
    INSERT INTO notes_fts(rowid, title, content, tags)
    VALUES (new.id, new.title, new.content, new.tags);
END;
)SQL";

    char* errMsg = nullptr;
    const int rc = sqlite3_exec(db_, kSchemaSql, nullptr, nullptr, &errMsg);
    if (rc != SQLITE_OK) {
        std::string msg = errMsg ? errMsg : lastError();
        sqlite3_free(errMsg);
        return std::unexpected("failed to initialize schema: " + msg);
    }
    return {};
}

std::expected<Note, std::string> NoteStore::createNote(
    std::string_view title,
    std::string_view content,
    std::string_view tags,
    std::string_view sourcePath) {
    std::lock_guard lock(mutex_);
    if (!db_) return std::unexpected("database is not open");
    if (title.empty()) return std::unexpected("note title cannot be empty");

    Stmt stmt;
    if (auto res = stmt.prepare(
            db_,
            "INSERT INTO notes(title, content, tags, source_path) VALUES (?, ?, ?, ?);");
        !res) {
        return std::unexpected(res.error());
    }

    bindText(stmt.get(), 1, title);
    bindText(stmt.get(), 2, content);
    bindText(stmt.get(), 3, tags);
    bindText(stmt.get(), 4, sourcePath);

    if (sqlite3_step(stmt.get()) != SQLITE_DONE) {
        return std::unexpected("failed to insert note: " + lastError());
    }

    const std::int64_t id = sqlite3_last_insert_rowid(db_);
    auto loaded = getNote(id);
    if (!loaded) return std::unexpected(loaded.error());
    if (!*loaded) return std::unexpected("inserted note could not be read back");
    return **loaded;
}

std::expected<void, std::string> NoteStore::updateNote(
    std::int64_t id,
    std::string_view title,
    std::string_view content,
    std::optional<std::string_view> tags) {
    std::lock_guard lock(mutex_);
    if (!db_) return std::unexpected("database is not open");
    if (title.empty()) return std::unexpected("note title cannot be empty");

    Stmt stmt;
    if (tags.has_value()) {
        if (auto res = stmt.prepare(
                db_,
                "UPDATE notes SET title = ?, content = ?, tags = ?, "
                "updated_at = strftime('%Y-%m-%dT%H:%M:%SZ', 'now') WHERE id = ?;");
            !res) {
            return std::unexpected(res.error());
        }
        bindText(stmt.get(), 1, title);
        bindText(stmt.get(), 2, content);
        bindText(stmt.get(), 3, *tags);
        sqlite3_bind_int64(stmt.get(), 4, id);
    } else {
        if (auto res = stmt.prepare(
                db_,
                "UPDATE notes SET title = ?, content = ?, "
                "updated_at = strftime('%Y-%m-%dT%H:%M:%SZ', 'now') WHERE id = ?;");
            !res) {
            return std::unexpected(res.error());
        }
        bindText(stmt.get(), 1, title);
        bindText(stmt.get(), 2, content);
        sqlite3_bind_int64(stmt.get(), 3, id);
    }

    if (sqlite3_step(stmt.get()) != SQLITE_DONE) {
        return std::unexpected("failed to update note: " + lastError());
    }
    if (sqlite3_changes(db_) == 0) {
        return std::unexpected("note not found");
    }
    return {};
}

std::expected<bool, std::string> NoteStore::deleteNote(std::int64_t id) {
    std::lock_guard lock(mutex_);
    if (!db_) return std::unexpected("database is not open");

    Stmt stmt;
    if (auto res = stmt.prepare(db_, "DELETE FROM notes WHERE id = ?;"); !res) {
        return std::unexpected(res.error());
    }
    sqlite3_bind_int64(stmt.get(), 1, id);

    if (sqlite3_step(stmt.get()) != SQLITE_DONE) {
        return std::unexpected("failed to delete note: " + lastError());
    }
    return sqlite3_changes(db_) > 0;
}

std::expected<std::optional<Note>, std::string> NoteStore::getNote(std::int64_t id) const {
    std::lock_guard lock(mutex_);
    if (!db_) return std::unexpected("database is not open");

    Stmt stmt;
    if (auto res = stmt.prepare(
            db_,
            "SELECT id, title, content, tags, source_path, created_at, updated_at "
            "FROM notes WHERE id = ?;");
        !res) {
        return std::unexpected(res.error());
    }
    sqlite3_bind_int64(stmt.get(), 1, id);

    const int rc = sqlite3_step(stmt.get());
    if (rc == SQLITE_ROW) {
        return readNoteRow(stmt.get());
    }
    if (rc == SQLITE_DONE) {
        return std::nullopt;
    }
    return std::unexpected("failed to read note: " + lastError());
}

std::expected<std::optional<Note>, std::string> NoteStore::findByTitle(std::string_view title) const {
    std::lock_guard lock(mutex_);
    if (!db_) return std::unexpected("database is not open");

    Stmt stmt;
    if (auto res = stmt.prepare(
            db_,
            "SELECT id, title, content, tags, source_path, created_at, updated_at "
            "FROM notes WHERE lower(title) = lower(?) ORDER BY id DESC LIMIT 1;");
        !res) {
        return std::unexpected(res.error());
    }
    bindText(stmt.get(), 1, title);

    const int rc = sqlite3_step(stmt.get());
    if (rc == SQLITE_ROW) {
        return readNoteRow(stmt.get());
    }
    if (rc == SQLITE_DONE) {
        return std::nullopt;
    }
    return std::unexpected("failed to find note by title: " + lastError());
}

std::expected<std::optional<Note>, std::string> NoteStore::findBySourcePath(std::string_view path) const {
    std::lock_guard lock(mutex_);
    if (!db_) return std::unexpected("database is not open");

    Stmt stmt;
    if (auto res = stmt.prepare(
            db_,
            "SELECT id, title, content, tags, source_path, created_at, updated_at "
            "FROM notes WHERE source_path = ? ORDER BY id DESC LIMIT 1;");
        !res) {
        return std::unexpected(res.error());
    }
    bindText(stmt.get(), 1, path);

    const int rc = sqlite3_step(stmt.get());
    if (rc == SQLITE_ROW) {
        return readNoteRow(stmt.get());
    }
    if (rc == SQLITE_DONE) {
        return std::nullopt;
    }
    return std::unexpected("failed to find note by path: " + lastError());
}

std::expected<std::vector<NoteSummary>, std::string> NoteStore::listNotes(int limit, int offset) const {
    std::lock_guard lock(mutex_);
    if (!db_) return std::unexpected("database is not open");

    Stmt stmt;
    if (auto res = stmt.prepare(
            db_,
            "SELECT id, title, tags, content, updated_at "
            "FROM notes ORDER BY updated_at DESC, id DESC LIMIT ? OFFSET ?;");
        !res) {
        return std::unexpected(res.error());
    }
    sqlite3_bind_int(stmt.get(), 1, std::max(1, limit));
    sqlite3_bind_int(stmt.get(), 2, std::max(0, offset));

    std::vector<NoteSummary> results;
    while (true) {
        const int rc = sqlite3_step(stmt.get());
        if (rc == SQLITE_ROW) {
            NoteSummary item;
            item.id = sqlite3_column_int64(stmt.get(), 0);
            item.title = colText(stmt.get(), 1);
            item.tags = colText(stmt.get(), 2);
            item.preview = makePreview(colText(stmt.get(), 3));
            item.updatedAt = colText(stmt.get(), 4);
            results.push_back(std::move(item));
        } else if (rc == SQLITE_DONE) {
            break;
        } else {
            return std::unexpected("failed to list notes: " + lastError());
        }
    }
    return results;
}

std::expected<std::vector<SearchResult>, std::string> NoteStore::searchNotes(
    std::string_view query,
    int limit) const {
    std::lock_guard lock(mutex_);
    if (!db_) return std::unexpected("database is not open");

    const auto tokens = extractSearchTokens(query, 1);
    std::vector<SearchResult> results;

    if (!tokens.empty()) {
        const std::string matchExpr = buildFtsMatchExpr(tokens, "AND");
        Stmt stmt;
        if (auto res = stmt.prepare(
                db_,
                "SELECT n.id, n.title, "
                "snippet(notes_fts, 1, '[', ']', '...', 16), "
                "bm25(notes_fts) "
                "FROM notes_fts "
                "JOIN notes n ON n.id = notes_fts.rowid "
                "WHERE notes_fts MATCH ? "
                "ORDER BY bm25(notes_fts) ASC, n.updated_at DESC LIMIT ?;");
            !res) {
            return std::unexpected(res.error());
        }
        bindText(stmt.get(), 1, matchExpr);
        sqlite3_bind_int(stmt.get(), 2, std::max(1, limit));

        while (true) {
            const int rc = sqlite3_step(stmt.get());
            if (rc == SQLITE_ROW) {
                SearchResult item;
                item.id = sqlite3_column_int64(stmt.get(), 0);
                item.title = colText(stmt.get(), 1);
                item.snippet = colText(stmt.get(), 2);
                item.score = sqlite3_column_double(stmt.get(), 3);
                results.push_back(std::move(item));
            } else if (rc == SQLITE_DONE) {
                break;
            } else {
                return std::unexpected("FTS search failed: " + lastError());
            }
        }
        if (!results.empty()) {
            return results;
        }
    }

    // Fallback LIKE search for exact symbols/substrings or empty token queries.
    const std::string pattern = "%" + escapeLike(query) + "%";
    Stmt stmt;
    if (auto res = stmt.prepare(
            db_,
            "SELECT id, title, content FROM notes "
            "WHERE title LIKE ? ESCAPE '\\' OR content LIKE ? ESCAPE '\\' OR tags LIKE ? ESCAPE '\\' "
            "ORDER BY updated_at DESC, id DESC LIMIT ?;");
        !res) {
        return std::unexpected(res.error());
    }
    bindText(stmt.get(), 1, pattern);
    bindText(stmt.get(), 2, pattern);
    bindText(stmt.get(), 3, pattern);
    sqlite3_bind_int(stmt.get(), 4, std::max(1, limit));

    while (true) {
        const int rc = sqlite3_step(stmt.get());
        if (rc == SQLITE_ROW) {
            SearchResult item;
            item.id = sqlite3_column_int64(stmt.get(), 0);
            item.title = colText(stmt.get(), 1);
            item.snippet = makePreview(colText(stmt.get(), 2), 90);
            item.score = 0.0;
            results.push_back(std::move(item));
        } else if (rc == SQLITE_DONE) {
            break;
        } else {
            return std::unexpected("fallback search failed: " + lastError());
        }
    }
    return results;
}

std::expected<std::vector<Note>, std::string> NoteStore::retrieveRelevantNotes(
    std::string_view query,
    int maxNotes,
    std::optional<std::int64_t> excludeNoteId) const {
    std::lock_guard lock(mutex_);
    if (!db_) return std::unexpected("database is not open");
    const int capped = std::max(1, maxNotes);

    std::vector<Note> notes;
    std::set<std::int64_t> seen;
    if (excludeNoteId.has_value()) {
        seen.insert(*excludeNoteId);
    }

    const auto tokens = extractSearchTokens(query, 2);
    if (!tokens.empty()) {
        const std::string matchExpr = buildFtsMatchExpr(tokens, "OR");
        Stmt stmt;
        if (auto res = stmt.prepare(
                db_,
                "SELECT n.id, n.title, n.content, n.tags, n.source_path, n.created_at, n.updated_at "
                "FROM notes_fts "
                "JOIN notes n ON n.id = notes_fts.rowid "
                "WHERE notes_fts MATCH ? "
                "ORDER BY bm25(notes_fts) ASC, n.updated_at DESC LIMIT ?;");
            !res) {
            return std::unexpected(res.error());
        }
        bindText(stmt.get(), 1, matchExpr);
        sqlite3_bind_int(stmt.get(), 2, capped + 1);

        while (sqlite3_step(stmt.get()) == SQLITE_ROW && static_cast<int>(notes.size()) < capped) {
            Note n = readNoteRow(stmt.get());
            if (seen.insert(n.id).second) {
                notes.push_back(std::move(n));
            }
        }
    }

    if (static_cast<int>(notes.size()) < capped) {
        Stmt stmt;
        if (auto res = stmt.prepare(
                db_,
                "SELECT id, title, content, tags, source_path, created_at, updated_at "
                "FROM notes ORDER BY updated_at DESC, id DESC LIMIT ?;");
            !res) {
            return std::unexpected(res.error());
        }
        sqlite3_bind_int(stmt.get(), 1, capped + 2);
        while (sqlite3_step(stmt.get()) == SQLITE_ROW && static_cast<int>(notes.size()) < capped) {
            Note n = readNoteRow(stmt.get());
            if (seen.insert(n.id).second) {
                notes.push_back(std::move(n));
            }
        }
    }

    return notes;
}

std::expected<Note, std::string> NoteStore::importTextFile(
    const fs::path& filePath,
    std::string_view titleOverride) {
    std::error_code ec;
    if (!fs::exists(filePath, ec) || !fs::is_regular_file(filePath, ec)) {
        return std::unexpected("import source does not exist or is not a regular file: " + filePath.string());
    }

    NoteFile file(filePath);
    std::string content;
    if (!file.load(content)) {
        return std::unexpected("failed to load text file (unreadable or binary): " + filePath.string());
    }

    std::string title = titleOverride.empty() ? filePath.filename().string() : std::string(titleOverride);
    if (title.empty()) {
        title = "Imported Note";
    }

    return createNote(title, content, "", filePath.string());
}

std::expected<void, std::string> NoteStore::exportTextFile(
    std::int64_t id,
    const fs::path& filePath) const {
    auto loaded = getNote(id);
    if (!loaded) return std::unexpected(loaded.error());
    if (!*loaded) return std::unexpected("note not found");

    std::error_code ec;
    if (!filePath.parent_path().empty()) {
        fs::create_directories(filePath.parent_path(), ec);
        if (ec) {
            return std::unexpected("failed to create export directory: " + ec.message());
        }
    }

    NoteFile file(filePath);
    if (!file.save((*loaded)->content)) {
        return std::unexpected("failed to export note to file: " + filePath.string());
    }
    return {};
}

int NoteStore::countNotes() const {
    std::lock_guard lock(mutex_);
    if (!db_) return 0;
    Stmt stmt;
    if (!stmt.prepare(db_, "SELECT COUNT(*) FROM notes;")) {
        return 0;
    }
    if (sqlite3_step(stmt.get()) == SQLITE_ROW) {
        return sqlite3_column_int(stmt.get(), 0);
    }
    return 0;
}

}  // namespace termi_rex::document
