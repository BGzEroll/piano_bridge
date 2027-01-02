#pragma once
// FP-40 only. Move capture/release to a second MMCSS thread and hand
// packets to the rendering thread with a bounded SPSC queue.
struct mailbox {
 struct block {UINT32 n; DWORD flags; UINT64 pos,stamp; BYTE pcm[441*6];};
 block slots[8]{};
 alignas(64) std::atomic<unsigned> head{};
 alignas(64) std::atomic<unsigned> tail{};
 std::atomic<HRESULT> result{};
 event ready, quit;
 double thread_ms=0;
 std::thread reader;
 void launch(HANDLE input, IAudioCaptureClient* service){
 reader=std::thread([=,this]{
  apartment com;
  priority pr;
  double start=used(GetCurrentThread());
  HANDLE events[]={quit.h,input};
  while(WaitForMultipleObjects(2,events,FALSE,200)==1){
   unsigned k=head;
   if(k-tail==8){result=AUDCLNT_E_BUFFER_ERROR;break;}
   auto &b=slots[k%8];BYTE* p;
   auto hr=service->GetBuffer(&p,&b.n,&b.flags,&b.pos,&b.stamp);
   if(hr==AUDCLNT_S_BUFFER_EMPTY)continue;
   if(FAILED(hr)){result=hr;break;}
   if(b.n>441){service->ReleaseBuffer(b.n);result=E_FAIL;break;}
   if(!(b.flags&AUDCLNT_BUFFERFLAGS_SILENT))memcpy(b.pcm,p,b.n*6);
   hr=service->ReleaseBuffer(b.n);if(FAILED(hr)){result=hr;break;}
   head=k+1;ready.signal();
  }
  thread_ms=used(GetCurrentThread())-start;
  ready.signal();
 });
 }
 HRESULT take(BYTE** p,UINT32* n,DWORD* flags,UINT64* pos,UINT64* stamp){
   if(result)return result.load();
   if(head==tail)return AUDCLNT_S_BUFFER_EMPTY;
   auto &b=slots[tail%8];*p=b.pcm;*n=b.n;*flags=b.flags;*pos=b.pos;*stamp=b.stamp;return S_OK;
 }
 ~mailbox(){quit.signal();if(reader.joinable())reader.join();printf("reader_ms=%.4f\n",thread_ms);}
};
