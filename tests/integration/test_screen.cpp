#define HEADLESS
#include "../../application/cortex_a7/main.cpp"
#include <cassert>
#include <fcntl.h>
int main() {
    assert(fcntl(0, F_SETFL, fcntl(0, F_GETFL) | O_NONBLOCK) == 0);
    while (!failed && !finished) {
        pump();
        if (ack) {
            assert(sendCmd(ackKind == 'H' ? 'A' : ackKind, received));
            ack = false;
            if (received == 3) {
                toggle();
                assert(paused && waiting);
                usleep(1100000);
                pump();
                assert(!missing && !failed && !outstanding);
                toggle();
                assert(!paused && waiting);
            }
        }
        usleep(1000);
    }
    if (failed)
        sleep(3);
    else
        usleep(250000);
}
