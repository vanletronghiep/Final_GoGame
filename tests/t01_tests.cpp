#include "Types.h"

#include <iostream>
#include <cassert>

void testCoordinates() {
    std::cout << "[Test 1: Coordinates Verification]" << std::endl;

    // 1. Valid conversions
    assert(toGoCoordinate({18, 0}, 19) == "A1");
    assert(toGoCoordinate({0, 18}, 19) == "T19");
    assert(toGoCoordinate({15, 3}, 19) == "D4");

    // 2. Parsing valid strings
    assert((parseGoCoordinate("A1", 19) == Point{18, 0}));
    assert((parseGoCoordinate("d4", 19) == Point{15, 3}));

    // 3. Strict rejection of letter 'I' / 'i'
    assert(parseGoCoordinate("I1", 19) == std::nullopt);
    assert(parseGoCoordinate("i10", 19) == std::nullopt);

    // 4. Out-of-bounds and invalid formats
    assert(parseGoCoordinate("Z5", 19) == std::nullopt);
    assert(parseGoCoordinate("A0", 19) == std::nullopt);
    assert(parseGoCoordinate("A20", 19) == std::nullopt);

    // 5. Move text serialization and parsing
    assert(moveToText(Move::pass(), 19) == "pass");
    assert(moveToText(Move::place(Point{15, 3}), 19) == "D4");
    assert((parseMoveText("pass", 19) == Move::pass()));

    std::cout << "-> Test 1: All core assertions passed successfully!" << std::endl;
}

int main() {
    testCoordinates();
    std::cout << "\n==========================================" << std::endl;
    std::cout << ">>> T01 Verification: 1/1 tests PASSED <<<" << std::endl;
    std::cout << "==========================================" << std::endl;
    return 0;
}
