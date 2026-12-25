#include "uci.h"
#include "movegen.h"
#include "tt.h"
#include "magic.h"
#include "evaluate.h"

int main() {
    TT::init();
    Magics::init();
    MoveGen::init();
    Eval::init();
    UCI::loop();
    return 0;
}
