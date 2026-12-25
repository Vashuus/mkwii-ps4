#include <stdio.h>

int main(void) {
    fputs("[mkwii-ps4-smoke] reached main()\n", stderr);
    if (fflush(stderr) != 0) {
        return 1;
    }

    fputs("[mkwii-ps4-smoke] stdio flush passed\n", stderr);
    return fflush(stderr) == 0 ? 0 : 1;
}
