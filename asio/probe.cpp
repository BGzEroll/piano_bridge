#include "api.hpp"
int main(int argc, char **argv) {
    setbuf(stdout, nullptr);
    try {
        asio::profile session;
        asio::input d;
        d.open(argc > 1 ? atoi(argv[1]) : -1);
    } catch (HRESULT e) {
        printf("error=%lx\n", e);
        return 1;
    }
}
