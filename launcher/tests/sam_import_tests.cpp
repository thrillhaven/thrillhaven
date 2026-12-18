// Importer plumbing for a player's .sam, on synthetic files only (no game data). The repair source is the player's own
// verified copy (importer.h KeepOriginal); a synthetic file can never match the manifest's hashes, so no copy is kept
// here and these tests cover the cases without one: an undamaged edit is kept as it is, a damaged file is left as it
// is and reported, nothing throws. Repair from a clean copy is covered by sam_repair_tests.cpp.
#include "importer.h"
#include "sam_defaults.h"
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>

using namespace tpw::assets;
namespace fs = std::filesystem;
static int failures = 0;
#define CHECK(x) do { if (!(x)) { std::cerr << __LINE__ << ": " #x "\n"; ++failures; } } while (0)
static void Write(const std::string& path, const std::string& text) {
    fs::create_directories(fs::path(path).parent_path());
    std::ofstream out(path, std::ios::binary); out << text;
}
static std::string Read(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), {});
}
static SamRow Row(int type, const std::string& name) {
    SamRow row{}; row.type = type;
    name.copy(row.name, sizeof row.name - 1);
    return row;
}
int main(int argc, char** argv) {
    if (argc != 2) return 2;
    // A fresh folder of its own under the given one, removed at the end; a failed run's stays for a look.
    const std::string root = argv[1] + std::string("/sam-import-") +
                             std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
    if (fs::exists(root)) { std::cerr << "test directory already exists\n"; return 2; }
    const char* dest = "data/online.sam";   // a real manifest name; the content below is invented
    const std::vector<SamRow> rows = {Row(0, ""), Row(4, "Value"), Row(1, "Test"), Row(12, "")};
    SetSamTable(dest, rows.data(), rows.size());
    ImporterConfig cfg; cfg.dataRoot = root; cfg.editions = kEditionUsPc;
    Importer layout(cfg);
    const auto* record = FindByDest(kEditionUsPc, dest);
    CHECK(record);
    if (!record) return 1;
    const std::string path = layout.DestinationPath(kEditionUsPc, *record);
    const std::string edit = "Test.Value 987\n";
    std::string error;
    // Undamaged edit: kept byte for byte, counted as edited, nothing repaired, nothing reported.
    Write(path, edit);
    {
        Importer imp(cfg); CHECK(imp.Open(error));
        CHECK(Read(path) == edit && imp.Status(kEditionUsPc).edited == 1);
        CHECK(imp.LastOpenCheck().edited.size() == 1 && imp.LastOpenCheck().unrepaired.empty());
        CHECK(imp.Status(kEditionUsPc).repaired == 0);
        // Damaged while open, no clean copy kept: verify succeeds, the file stays as it is.
        const std::string damaged = edit + "damaged line\n";
        Write(path, damaged);
        CHECK(imp.VerifyEdition(kEditionUsPc, error) == 0 && error.empty());
        CHECK(Read(path) == damaged);
        CHECK(imp.Status(kEditionUsPc).repaired == 0);
    }
    // At the next start the log names it: no clean copy, left as it is.
    {
        Importer imp(cfg); CHECK(imp.Open(error));
        const auto check = imp.LastOpenCheck();
        CHECK(check.unrepaired.size() == 1 && check.edited.size() == 1);
        CHECK(check.Kept().find("no clean copy") != std::string::npos);
        CHECK(Read(path) == edit + "damaged line\n");
    }
    // An edited settings file by itself cannot supply a missing disc.
    const std::string missing = root + "/missing-disc";
    Write(root + "/drop/" + dest, edit);
    cfg.dataRoot = missing;
    {
        Importer imp(cfg); CHECK(imp.Open(error));
        const auto report = imp.Import({root + "/drop"});
        CHECK(report.errors.empty());
        CHECK(!fs::exists(imp.DestinationPath(kEditionUsPc, *record)));
        CHECK(imp.Status(kEditionUsPc).edited == 0);
    }
    if (!failures) fs::remove_all(root);
    std::cout << "sam import: " << failures << " failures\n";
    return failures ? 1 : 0;
}
