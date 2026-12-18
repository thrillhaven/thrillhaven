// The line-by-line repair of a damaged .sam (assets/sam_defaults.h), on synthetic files only: no game data.
#include "sam_defaults.h"
#include <iostream>
#include <string>
#include <vector>

using namespace tpw::assets;
static int failures = 0;
#define CHECK(x) do { if (!(x)) { std::cerr << __LINE__ << ": " #x "\n"; ++failures; } } while (0)

int main() {
    const std::vector<SamRow> table = {
        {0, "", 0, 0, 0, 0, 0, 0},
        {4, "Value", 0, 0, 0, 0, 0, 0},
        {6, "Bounded", 1, 10, 0, 0, 0, 0},
        {10, "Name", 0, 0, 0, 0, 0, 0},
        {11, "Map", 0, 0, 0, 0, 0, 1},
        {1, "Test", 0, 0, 0, 0, 0, 0},
        {12, "", 0, 0, 0, 0, 0, 0}
    };
    const std::string original = "Test.Value 1\nTest.Bounded 2\nTest.Name \"original\"\n";
    SamRepairResult result;
    std::string out, error;
    std::string edit = "# player\r\nTest.Value 987\r\nTest.Name \"my edit\"\r\n";
    CHECK(RepairSam(table, original, edit, out, result, error));
    CHECK(out == edit && !result.repaired);
    edit = "Test.Value 987\nthis is damaged\nTest.Name \"my edit\"\nTest.Bounded 999\n";
    CHECK(RepairSam(table, original, edit, out, result, error));
    CHECK(result.repaired && result.kept == 2 && result.discarded == 2);
    CHECK(out.find(original) == 0);
    CHECK(out.find("Test.Value 987") > out.find("Test.Value 1"));
    CHECK(out.find("Test.Name \"my edit\"") != std::string::npos);
    CHECK(out.find("999") == std::string::npos);
    CHECK(SamUnreadableLine(table, out) == 0);
    std::string again;
    CHECK(RepairSam(table, original, out, again, result, error) && out == again && !result.repaired);
    // Valid maps and combined fields survive, invalid/unclosed maps do not eat later edits.
    edit = "bad\nTest.Value.Bounded 77 3\nTest.Map\n---\n.Q\n---\nTest.Value 88\n";
    CHECK(RepairSam(table, original, edit, out, result, error));
    CHECK(result.kept == 3 && out.find(".Q\n---") != std::string::npos);
    edit = "Test.Map\n---\ninvalid!\nTest.Value 88\n";
    CHECK(RepairSam(table, original, edit, out, result, error));
    CHECK(out.find("Test.Value 88") != std::string::npos && out.find("invalid!") == std::string::npos);
    edit = std::string("bad\0line\n", 9) + "Test.Value 66\n";
    CHECK(RepairSam(table, original, edit, out, result, error));
    CHECK(out.find("Test.Value 66") != std::string::npos && out.find('\0') == std::string::npos);
    CHECK(RepairSam(table, original, "garbage", out, result, error));
    CHECK(result.repaired && result.kept == 0 && out.find(original) == 0);
    out = "untouched";
    CHECK(!RepairSam(std::vector<SamRow>{}, original, edit, out, result, error) && out == "untouched");
    CHECK(!RepairSam(table, "broken", edit, out, result, error) && out == "untouched");
    // Undamaged file with no original at all: returned as it is (nothing to repair).
    CHECK(RepairSam(table, "", edit = "Test.Value 5\n", out, result, error) && out == edit && !result.repaired);
    // Damaged file with no clean source: fails, says so, leaves out untouched, never throws.
    out = "untouched";
    CHECK(!RepairSam(table, "", "Test.Value 5\nbroken line\n", out, result, error) && out == "untouched" && !error.empty());
    CHECK(!result.repaired);
    std::cout << "sam repair: " << failures << " failures\n";
    return failures ? 1 : 0;
}
