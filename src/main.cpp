#include "uci.h"
#include "movegen.h"
#include "tt.h"
#include "magic.h"
#include <iostream>

int main() {
    TT::init();
    Magics::init();
    MoveGen::init();
    UCI::loop();
    return 0;
}
