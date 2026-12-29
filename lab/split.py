from pathlib import Path
exec(Path('lab/auto.py').read_text())
patch('struct audio_stats {','#include "split.hpp"\nstruct audio_stats {')
patch('ComPtr<IAudioCaptureClient> capture;', 'auto capture=std::make_unique<split_capture>();')
patch('check(in.client->GetService(IID_PPV_ARGS(&capture)));','')
patch('check(in.client->Start());','capture->start(in);check(in.client->Start());')
patch('in.client->Stop();','capture->finish();in.client->Stop();')
s=s.replace('in.ready.h','capture->notified.h')
Path('build-lab/instrumented.hpp').write_text(s)

