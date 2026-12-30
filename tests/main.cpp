#include "Test.h"
#include <cstdlib>
#include <exception>
#include <string_view>

std::vector<TestCase>& allTests() { static std::vector<TestCase> tests; return tests; }
int& failures() { static int count = 0; return count; }

/** With a group name, runs that group only. TKT_ONLY=words picks the tests whose names have those words. */
int main (int argc, char** argv)
{
    int ran = 0;
    std::cout.precision (6);
    const char* only = std::getenv ("TKT_ONLY");
    for (const auto& test : allTests())
    {
        if (argc > 1 && test.group != argv[1]) continue;
        if (only != nullptr && std::string_view (test.name).find (only) == std::string_view::npos) continue;
        ++ran;
        const int before = failures();
        std::cout << "[" << test.group << "] " << test.name << "\n";
        try { test.run(); }
        catch (const std::exception& e) { ++failures(); std::cout << "    threw: " << e.what() << "\n"; }
        std::cout << (failures() == before ? "    pass\n" : "    FAIL\n") << std::flush;
    }
    std::cout << ran << " tests, " << failures() << " failed checks\n";
    return ran > 0 && failures() == 0 ? 0 : 1;
}
