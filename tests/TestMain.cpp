#include "TestSuite.h"
#include <iostream>

int main(int argc, char** argv)
{
    if (argc > 1) return Tests::runTest(argv[1], std::cout);
    return Tests::runAll(std::cout) == 0 ? 0 : 1;
}
