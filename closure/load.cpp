#include <windows.h>
#include <thread>
#include <vector>
int main() {
    SetPriorityClass(GetCurrentProcess(), BELOW_NORMAL_PRIORITY_CLASS);
    auto until = GetTickCount64() + 11000;
    std::vector<std::thread> workers;
    for (int i = 0; i < 4; i++)
        workers.emplace_back([=] {
            volatile double x = 1;
            while (GetTickCount64() < until)
                for (int j = 0; j < 50000; j++)
                    x = x * .99999 + 1.;
        });
    for (auto &w : workers)
        w.join();
}
