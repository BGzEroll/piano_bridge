#include "windows.hpp"
#include <audiopolicy.h>
#include <cstdio>
int main() {
    apartment com;
    ComPtr<IMMDevice> d;
    check(enumerator()->GetDefaultAudioEndpoint(eRender, eMultimedia, &d));
    ComPtr<IAudioSessionManager2> mgr;
    check(d->Activate(__uuidof(IAudioSessionManager2), CLSCTX_ALL, nullptr, (void **)mgr.GetAddressOf()));
    ComPtr<IAudioSessionEnumerator> list;
    check(mgr->GetSessionEnumerator(&list));
    int count = 0, active = 0;
    check(list->GetCount(&count));
    for (int i = 0; i < count; i++) {
        ComPtr<IAudioSessionControl> s;
        check(list->GetSession(i, &s));
        AudioSessionState state;
        if (SUCCEEDED(s->GetState(&state)))
            active += state == AudioSessionStateActive;
    }
    printf("qpc=%.3f default_sessions=%d active=%d\n", now(), count, active);
}
