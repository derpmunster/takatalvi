#include "Test.h"
#include <exception>

std::vector<TestCase>& allTests() { static std::vector<TestCase> tests; return tests; }
int& failures() { static int count = 0; return count; }

/** With a group name, runs that group only. */
int main (int argc, char** argv)
{
    int ran = 0;
    std::cout.precision (6);
    for (const auto& test : allTests())
    {
        if (argc > 1 && test.group != argv[1]) continue;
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
