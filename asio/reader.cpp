#include "source.hpp"
int main(int argc, char **argv) {
    setbuf(stdout, nullptr);
    try {
        asio::profile com;
        asio::source src;
        if (argc < 3)
            return 2;
        int n = atoi(argv[1]), ms = atoi(argv[2]), mode = argc > 3 ? atoi(argv[3]) : 0;
        if (!ms) {
            src.open(n, mode);
            return 0;
        }
        src.prepare(n, ms, mode);
        double t = now(), cpu = asio::cpu();
        src.start();
        asio::pump(ms);
        src.stop();
        printf("elapsed=%.5f cpu_ms=%.5f\n", now() - t, asio::cpu() - cpu);
        src.write(false);
    } catch (HRESULT e) {
        printf("error=%lx\n", e);
        return 1;
    }
}
