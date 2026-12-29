#include "windows.hpp"
#include <d3d11.h>
#include <cstdio>
// Low priority off-screen work, no display or power settings.
int main(int argc, char **argv) {
    if (argc != 4)
        return 2;
    int seconds = atoi(argv[1]), workers = atoi(argv[2]), copies = atoi(argv[3]);
    SetPriorityClass(GetCurrentProcess(), BELOW_NORMAL_PRIORITY_CLASS);
    vector<double> sums(workers);
    vector<std::thread> threads;
    double start = now(), end = start + seconds * 1000;
    for (int i = 0; i < workers; i++)
        threads.emplace_back([&, i] {
            double d = i;
            while (now() < end) {
                for (int j = 1; j < 6000; j++)
                    d = std::sqrt(d + j);
            }
            sums[i] = d;
        });
    unsigned loops = 0;
    if (copies) {
        ComPtr<ID3D11Device> device;
        ComPtr<ID3D11DeviceContext> context;
        auto hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, nullptr, 0,
                                    D3D11_SDK_VERSION, &device, nullptr, &context);
        printf("gpu_hr=%lx\n", hr);
        if (SUCCEEDED(hr)) {
            D3D11_TEXTURE2D_DESC desc{};
            desc.Width = desc.Height = 2048;
            desc.MipLevels = 1;
            desc.ArraySize = 1;
            desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
            desc.SampleDesc.Count = 1;
            ComPtr<ID3D11Texture2D> a, b;
            check(device->CreateTexture2D(&desc, nullptr, &a));
            check(device->CreateTexture2D(&desc, nullptr, &b));
            D3D11_QUERY_DESC query{D3D11_QUERY_EVENT, 0};
            ComPtr<ID3D11Query> done;
            check(device->CreateQuery(&query, &done));
            while (now() < end) {
                for (int i = 0; i < copies; i++) {
                    context->CopyResource(b.Get(), a.Get());
                    a.Swap(b);
                }
                context->End(done.Get());
                context->Flush();
                do {
                    Sleep(1);
                } while (context->GetData(done.Get(), nullptr, 0, 0) == S_FALSE);
                ++loops;
            }
        }
    }
    for (auto &t : threads)
        t.join();
    printf("start=%.4f end=%.4f gpu_batches=%u bytes_per_batch=%lld sum=%.5f\n", start, now(), loops,
           16777216LL * copies, workers ? sums[0] : 0);
}
