#include "test_framework.hpp"

#include <filesystem>
#include <fstream>
#include <string>
#include <thread>

#include "document/buffer_manager.hpp"
#include "document/document.hpp"
#include "document/note_store.hpp"

namespace fs = std::filesystem;
using namespace termi_rex::document;

namespace {

fs::path tempFile(const std::string& name) {
    return fs::temp_directory_path() / ("termi_rex_" + name);
}

}  // namespace

TEST(note_file_load_missing_save_and_crlf_preservation) {
    const fs::path path = tempFile("doc_crlf.txt");
    fs::remove(path);

    {
        NoteFile nf(path);
        std::string text = "stale";
        EXPECT_TRUE(nf.load(text));
        EXPECT_EQ(text, std::string(""));
    }

    {
        std::ofstream raw(path, std::ios::binary);
        raw << "line1\r\nline2\r\n";
    }

    NoteFile nf(path);
    std::string text;
    EXPECT_TRUE(nf.load(text));
    EXPECT_EQ(text, std::string("line1\nline2\n"));

    text += "line3\n";
    EXPECT_TRUE(nf.save(text));

    std::ifstream verify(path, std::ios::binary);
    std::string rawBytes((std::istreambuf_iterator<char>(verify)), std::istreambuf_iterator<char>());
    fs::remove(path);
    EXPECT_EQ(rawBytes, std::string("line1\r\nline2\r\nline3\r\n"));
}

TEST(note_file_rejects_binary_files) {
    const fs::path path = tempFile("doc_bin.dat");
    {
        std::ofstream raw(path, std::ios::binary);
        raw << std::string("abc\0def", 7);
    }

    NoteFile nf(path);
    std::string text;
    const bool loaded = nf.load(text);
    fs::remove(path);
    EXPECT_FALSE(loaded);
}

TEST(note_store_crud_and_fts_search) {
    NoteStore store;
    auto openRes = store.openInMemory();
    EXPECT_TRUE(openRes.has_value());

    auto n1 = store.createNote("Architecture Plan", "SQLite FTS5 powers fast full text search.", "design");
    auto n2 = store.createNote("Groceries", "Buy coffee beans and oats.", "personal");
    EXPECT_TRUE(n1.has_value());
    EXPECT_TRUE(n2.has_value());
    EXPECT_EQ(store.countNotes(), 2);

    auto fetched = store.getNote(n1->id);
    EXPECT_TRUE(fetched.has_value() && fetched->has_value());
    EXPECT_EQ((*fetched)->title, std::string("Architecture Plan"));

    auto hits = store.searchNotes("sqlite search");
    EXPECT_TRUE(hits.has_value());
    EXPECT_EQ(hits->size(), 1u);
    EXPECT_EQ((*hits)[0].id, n1->id);

    // Punctuation fallback should not throw FTS syntax errors.
    auto symHits = store.searchNotes("coffee...");
    EXPECT_TRUE(symHits.has_value());
    EXPECT_EQ(symHits->size(), 1u);
    EXPECT_EQ((*symHits)[0].id, n2->id);

    EXPECT_TRUE(store.updateNote(n2->id, "Groceries", "Buy espresso beans and oats.").has_value());
    auto updatedHits = store.searchNotes("espresso");
    EXPECT_TRUE(updatedHits.has_value());
    EXPECT_EQ(updatedHits->size(), 1u);

    auto deleted = store.deleteNote(n1->id);
    EXPECT_TRUE(deleted.has_value() && *deleted);
    EXPECT_EQ(store.countNotes(), 1);
}

TEST(note_store_import_export_and_relevance) {
    const fs::path src = tempFile("import_src.txt");
    const fs::path dst = tempFile("export_dst.txt");
    fs::remove(src);
    fs::remove(dst);

    {
        std::ofstream out(src, std::ios::binary);
        out << "Meeting notes:\nDeploy CMake C++23 service on Friday.\n";
    }

    NoteStore store;
    EXPECT_TRUE(store.openInMemory().has_value());

    auto missingImport = store.importTextFile(tempFile("does_not_exist_12345.txt"));
    EXPECT_FALSE(missingImport.has_value());

    auto imported = store.importTextFile(src, "Friday Deploy");
    EXPECT_TRUE(imported.has_value());
    EXPECT_EQ(imported->title, std::string("Friday Deploy"));

    EXPECT_TRUE(store.createNote("Cooking", "Simmer tomato sauce for 30 minutes.").has_value());

    auto relevant = store.retrieveRelevantNotes("When do we deploy CMake?", 1);
    EXPECT_TRUE(relevant.has_value());
    EXPECT_EQ(relevant->size(), 1u);
    EXPECT_EQ((*relevant)[0].id, imported->id);

    EXPECT_TRUE(store.exportTextFile(imported->id, dst).has_value());
    std::ifstream in(dst);
    std::string exported((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    EXPECT_EQ(exported, imported->content);

    fs::remove(src);
    fs::remove(dst);
}

TEST(buffer_manager_handles_multiple_open_tabs) {
    BufferManager bm;
    const int id1 = bm.addBuffer("alpha.txt", "hello", fs::path("alpha.txt"));
    const int id2 = bm.addBuffer("beta.md", "world", fs::path("beta.md"), 42);
    EXPECT_EQ(bm.size(), 2u);
    EXPECT_EQ(bm.active().id, id2);
    EXPECT_TRUE(bm.focusByFilePath(fs::path("alpha.txt")));
    EXPECT_EQ(bm.active().id, id1);

    bm.active().content = "hello modified";
    EXPECT_TRUE(bm.hasUnsavedBuffers());
    EXPECT_FALSE(bm.closeActive(false));

    bm.next();
    EXPECT_EQ(bm.active().id, id2);
    bm.prev();
    EXPECT_EQ(bm.active().id, id1);

    EXPECT_TRUE(bm.closeById(id1, true));
    EXPECT_EQ(bm.size(), 1u);
    EXPECT_EQ(bm.active().id, id2);
    EXPECT_FALSE(bm.hasUnsavedBuffers());
}

TEST(note_store_is_thread_safe_under_concurrent_reads_and_writes) {
    NoteStore store;
    EXPECT_TRUE(store.openInMemory().has_value());
    EXPECT_TRUE(store.createNote("Seed", "SQLite concurrency test note").has_value());

    std::thread reader([&] {
        for (int i = 0; i < 60; ++i) {
            (void)store.countNotes();
            (void)store.retrieveRelevantNotes("concurrency", 3);
        }
    });
    std::thread writer([&] {
        for (int i = 0; i < 30; ++i) {
            (void)store.createNote("Note " + std::to_string(i), "content " + std::to_string(i));
        }
    });
    reader.join();
    writer.join();
    EXPECT_EQ(store.countNotes(), 31);
}
