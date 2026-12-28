namespace scl2::abstractfs { class filesystem; } // also declared by the filesystem draft
#include <abstractfs_catalog.hpp>
#include <fileio.hpp>
#include <cassert>
#include <fstream>

namespace fs = std::filesystem;
using scl2::filesystem::list_directory;

#ifdef OS_WINDOWS
static std::generator<scl2::filesystem::ntfs_file_entry> records() {
    scl2::filesystem::ntfs_file_entry entry{};
    entry.FileReferenceNumber = entry.ParentFileReferenceNumber = 5;
    entry.FileName = L".";
    entry.FileAttributes = FILE_ATTRIBUTE_DIRECTORY;
    co_yield entry;
    entry.FileReferenceNumber = 6;
    entry.FileName = L"photos";
    co_yield entry;
    entry.ParentFileReferenceNumber = 6;
    entry.FileReferenceNumber = 7;
    entry.FileName = L"a.jpg";
    entry.FileAttributes = FILE_ATTRIBUTE_NORMAL;
    co_yield entry;
}
#endif

int main() {
    fs::create_directories("photos");
    std::ofstream("photos/a.jpg") << "abc";
    const auto native = list_directory("photos");
    assert(native && native->size() == 1 && native->front().name == "a.jpg");
    assert(!list_directory("photos/missing"));

    scl2::abstractfs::file_handle retained;
    {
        scl2::abstractfs::catalog tree;
        assert(tree.add("date/a.jpg", fs::absolute("photos/a.jpg")));
        auto original = tree.resolve("date/a.jpg");
        assert(original && tree.link("tag/a.jpg", *original));
        assert(*tree.resolve("tag/a.jpg") == *original);
        assert(scl2::readFile(std::get<fs::path>(**original)).size() == 3);
        assert(tree.add("empty", scl2::bytearray{}));
        retained = *tree.resolve("empty");
        assert(!tree.link("empty", *original));
        assert(!tree.link("date", *original));
        assert(!tree.link("empty/child", *original));
        assert(!tree.link("../outside", *original));
#ifdef OS_WINDOWS
        assert(!tree.link("album/C:/a.jpg", *original));
        assert(!tree.link("album/C:a.jpg", *original));
#endif
        assert(!tree.add("relative", fs::path("a.jpg")));
        assert(!tree.resolve("date") && !tree.resolve("missing"));
        const auto root = list_directory(tree, {});
        assert(root && root->size() == 3);
        auto moved = std::move(tree);
        const auto tags = list_directory(moved, "tag");
        assert(tags && tags->size() == 1 && tags->front().name == native->front().name);
        assert(tags->front().type == native->front().type);
        assert(list_directory(moved, "empty").error() == std::errc::not_a_directory);
        assert(list_directory(moved, "other").error() == std::errc::no_such_file_or_directory);
    }
    assert(std::get<scl2::bytearray>(*retained).empty());
#ifdef OS_WINDOWS
    scl2::filesystem::ntfs_frn_index index;
    assert(list_directory(index, 5).error() == std::errc::no_such_file_or_directory);
    assert(index.build(records(), 42) && index.last_usn() == 42);
    const auto root = list_directory(index, 5);
    assert(root && root->size() == 1 && root->front().id == 6);
    assert(root->front().type == fs::file_type::directory);
    const auto photos = list_directory(index, *root->front().id);
    assert(photos && photos->size() == 1 && photos->front().id == 7);
    assert(photos->front().name == native->front().name);
    assert(photos->front().type == native->front().type);
    assert(list_directory(index, 7).error() == std::errc::not_a_directory);
#endif
}
