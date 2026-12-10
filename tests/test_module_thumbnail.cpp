#include "TestHelper.h"
#include "TestFiles.h"
#include "Core/ImageHeader.h"
#include "Core/ModuleThumbnail.h"
#include <random>

using test::TempDir;
namespace fs = std::filesystem;

namespace {

std::string PngBytes(unsigned int width, unsigned int height) {
    std::string out("\x89PNG\r\n\x1a\n", 8);
    out += std::string("\0\0\0\x0d", 4) + "IHDR";
    for (unsigned int v : { width, height }) {
        out += (char)((v >> 24) & 0xFF);
        out += (char)((v >> 16) & 0xFF);
        out += (char)((v >> 8) & 0xFF);
        out += (char)(v & 0xFF);
    }
    out += std::string("\x08\x06\0\0\0", 5);
    return out;
}

std::string JpegBytes(unsigned int width, unsigned int height, bool withExtraSegment) {
    std::string out("\xFF\xD8", 2);
    if (withExtraSegment) out += std::string("\xFF\xE0\x00\x10" "JFIF\0\x01\x01\0\0\x01\0\x01\0\0", 18);
    out += std::string("\xFF\xC0\x00\x11\x08", 5);
    out += (char)(height >> 8);
    out += (char)(height & 0xFF);
    out += (char)(width >> 8);
    out += (char)(width & 0xFF);
    out += std::string("\x03\x01\x22\x00\x02\x11\x01\x03\x11\x01", 10);
    return out;
}

bool ReadInfo(const std::string& bytes, ImageHeader::Info& info) {
    return ImageHeader::Read(reinterpret_cast<const unsigned char*>(bytes.data()), bytes.size(), info);
}

}

TEST(png_dimensions_are_read_from_the_header) {
    ImageHeader::Info info;
    REQUIRE(ReadInfo(PngBytes(128, 64), info));
    CHECK(info.format == ImageHeader::Format::Png);
    CHECK(info.width == 128 && info.height == 64);
    CHECK(!ReadInfo(PngBytes(0, 64), info));
    CHECK(!ReadInfo(PngBytes(64, 0), info));
    CHECK(!ReadInfo(PngBytes(0x80000000u, 64), info));
}

TEST(jpeg_dimensions_are_read_from_the_frame_header) {
    ImageHeader::Info info;
    REQUIRE(ReadInfo(JpegBytes(300, 200, false), info));
    CHECK(info.format == ImageHeader::Format::Jpeg);
    CHECK(info.width == 300 && info.height == 200);
    REQUIRE(ReadInfo(JpegBytes(48, 48, true), info));
    CHECK(info.width == 48 && info.height == 48);
    CHECK(!ReadInfo(JpegBytes(0, 10, false), info));
}

TEST(truncated_and_foreign_data_is_rejected) {
    ImageHeader::Info info;
    const std::string png = PngBytes(10, 10);
    for (size_t cut = 0; cut < png.size(); cut++) CHECK(!ReadInfo(png.substr(0, cut), info) || cut >= 24);
    const std::string jpeg = JpegBytes(10, 10, true);
    for (size_t cut = 0; cut < 20; cut++) CHECK(!ReadInfo(jpeg.substr(0, cut), info));
    CHECK(!ReadInfo("GIF89a....................", info));
    CHECK(!ReadInfo("<svg xmlns='http://www.w3.org/2000/svg'/>", info));
    CHECK(!ReadInfo("", info));
    CHECK(!ImageHeader::Read(nullptr, 10, info));
    CHECK(!ReadInfo(std::string("\xFF\xD8\xFF\xDA\x00\x08", 6), info));
    CHECK(!ReadInfo(std::string("\xFF\xD8\xFF\xE0\x00\x01", 6), info));
}

TEST(random_bytes_never_read_out_of_bounds) {
    std::mt19937 rng(4242);
    for (int round = 0; round < 5000; round++) {
        std::string bytes;
        const size_t length = rng() % 80;
        for (size_t i = 0; i < length; i++) bytes += (char)(rng() & 0xFF);
        if (rng() % 2) bytes = "\xFF\xD8" + bytes;
        else if (rng() % 2) bytes = PngBytes(rng() % 600, rng() % 600).substr(0, rng() % 40) + bytes;
        ImageHeader::Info info;
        if (ReadInfo(bytes, info)) CHECK(info.width > 0 && info.height > 0);
    }
}

TEST(thumbnails_are_found_by_name_and_validated) {
    TempDir dir;
    CHECK(ModuleThumbnail::FindInFolder(dir.Path("Mod")).empty());
    REQUIRE(test::WriteText(dir.Path("Mod/thumb.jpg"), JpegBytes(64, 64, true)));
    CHECK(fs::path(ModuleThumbnail::FindInFolder(dir.Path("Mod"))).filename() == "thumb.jpg");
    REQUIRE(test::WriteText(dir.Path("Mod/thumb.png"), PngBytes(64, 64)));
    CHECK(fs::path(ModuleThumbnail::FindInFolder(dir.Path("Mod"))).filename() == "thumb.png");

    std::vector<unsigned char> bytes;
    std::string decoder;
    CHECK(ModuleThumbnail::Load(dir.Path("Mod/thumb.png"), bytes, decoder));
    CHECK(decoder == ".png");
    CHECK(!bytes.empty());
    CHECK(ModuleThumbnail::Load(dir.Path("Mod/thumb.jpg"), bytes, decoder));
    CHECK(decoder == ".jpg");
}

TEST(a_declared_thumbnail_is_found_and_preferred) {
    TempDir dir;
    REQUIRE(test::WriteText(dir.Path("Mod/FBXImportAssimp.png"), PngBytes(64, 64)));
    CHECK(ModuleThumbnail::FindInFolder(dir.Path("Mod")).empty());
    CHECK(fs::path(ModuleThumbnail::FindInFolder(dir.Path("Mod"), "FBXImportAssimp.png")).filename() == "FBXImportAssimp.png");
    REQUIRE(test::WriteText(dir.Path("Mod/thumb.png"), PngBytes(64, 64)));
    CHECK(fs::path(ModuleThumbnail::FindInFolder(dir.Path("Mod"), "FBXImportAssimp.png")).filename() == "FBXImportAssimp.png");
    CHECK(fs::path(ModuleThumbnail::FindInFolder(dir.Path("Mod"), "Missing.png")).filename() == "thumb.png");
}

TEST(declared_thumbnail_names_cannot_leave_the_module_folder) {
    TempDir dir;
    REQUIRE(test::WriteText(dir.Path("outside.png"), PngBytes(16, 16)));
    REQUIRE(test::WriteText(dir.Path("Mod/notes.txt"), "x"));
    for (const char* bad : { "../outside.png", "..", "sub/../../outside.png", ".hidden.png", "notes.txt", "C:outside.png" }) {
        CHECK_MSG(ModuleThumbnail::FindInFolder(dir.Path("Mod"), bad).empty(), bad);
    }
    REQUIRE(test::WriteText(dir.Path("Mod/real.png"), PngBytes(16, 16)));
    std::error_code ec;
    fs::create_symlink(dir.Path("outside.png"), dir.Path("Mod/linked.png"), ec);
    if (!ec) CHECK(ModuleThumbnail::FindInFolder(dir.Path("Mod"), "linked.png").empty());
}

TEST(thumbnail_extension_does_not_decide_the_decoder) {
    TempDir dir;
    REQUIRE(test::WriteText(dir.Path("Mod/thumb.png"), JpegBytes(32, 32, false)));
    std::vector<unsigned char> bytes;
    std::string decoder;
    REQUIRE(ModuleThumbnail::Load(dir.Path("Mod/thumb.png"), bytes, decoder));
    CHECK(decoder == ".jpg");
}

TEST(oversized_or_invalid_thumbnails_are_refused) {
    TempDir dir;
    std::vector<unsigned char> bytes;
    std::string decoder;
    REQUIRE(test::WriteText(dir.Path("Mod/big_dims.png"), PngBytes(513, 100)));
    CHECK(!ModuleThumbnail::Load(dir.Path("Mod/big_dims.png"), bytes, decoder));
    CHECK(bytes.empty() && decoder.empty());
    REQUIRE(test::WriteText(dir.Path("Mod/ok_edge.png"), PngBytes(512, 512)));
    CHECK(ModuleThumbnail::Load(dir.Path("Mod/ok_edge.png"), bytes, decoder));
    REQUIRE(test::WriteText(dir.Path("Mod/huge_file.png"), PngBytes(10, 10) + std::string(ModuleThumbnail::kMaxFileBytes, 'x')));
    CHECK(!ModuleThumbnail::Load(dir.Path("Mod/huge_file.png"), bytes, decoder));
    REQUIRE(test::WriteText(dir.Path("Mod/text.png"), "not an image at all"));
    CHECK(!ModuleThumbnail::Load(dir.Path("Mod/text.png"), bytes, decoder));
    REQUIRE(test::WriteText(dir.Path("Mod/empty.png"), ""));
    CHECK(!ModuleThumbnail::Load(dir.Path("Mod/empty.png"), bytes, decoder));
    CHECK(!ModuleThumbnail::Load(dir.Path("Mod/missing.png"), bytes, decoder));
    CHECK(!ModuleThumbnail::Load(dir.Path("Mod"), bytes, decoder));
}

TEST(symlinked_thumbnails_are_ignored) {
    TempDir dir;
    REQUIRE(test::WriteText(dir.Path("elsewhere/secret.png"), PngBytes(16, 16)));
    std::error_code ec;
    fs::create_directories(dir.Path("Mod"), ec);
    fs::create_symlink(dir.Path("elsewhere/secret.png"), dir.Path("Mod/thumb.png"), ec);
    if (ec) {
        std::printf("    skipped: symbolic links are not available here\n");
        return;
    }
    CHECK(ModuleThumbnail::FindInFolder(dir.Path("Mod")).empty());
    std::vector<unsigned char> bytes;
    std::string decoder;
    CHECK(!ModuleThumbnail::Load(dir.Path("Mod/thumb.png"), bytes, decoder));
}

TEST_MAIN()
