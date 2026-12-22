/* Process-scoped WASAPI capture. Does not enumerate or capture system audio.
 * Microsoft Application Loopback API (minimum Windows build 20348/20438;
 * Windows 11 recommended). Emits only 48k stereo signed PCM16 little endian.
 * Any diagnostics go to stderr. No driver, file storage, network or injection.
 */
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#include <windows.h>
#include <objbase.h>
#include <audioclient.h>
#include <mmdeviceapi.h>
#include <propvarutil.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <wchar.h>
#include <string.h>
#include <new>

#if __has_include(<audioclientactivationparams.h>)
#include <audioclientactivationparams.h>
using ActivationParams=AUDIOCLIENT_ACTIVATION_PARAMS;
static constexpr wchar_t activationDevice[]=VIRTUAL_AUDIO_DEVICE_PROCESS_LOOPBACK;
static void init_activation(ActivationParams &p,DWORD pid){p={};p.ActivationType=AUDIOCLIENT_ACTIVATION_TYPE_PROCESS_LOOPBACK;p.ProcessLoopbackParams.TargetProcessId=pid;p.ProcessLoopbackParams.ProcessLoopbackMode=PROCESS_LOOPBACK_MODE_INCLUDE_TARGET_PROCESS_TREE;}
#else
// Same documented Windows SDK ABI (32-bit enums + DWORD + enum) for SDKs
// whose headers predate the process-loopback definitions. No system fallback.
struct ActivationParams{uint32_t activationType, processId, loopbackMode;};
static_assert(sizeof(ActivationParams)==12,"Windows process loopback ABI");
static constexpr wchar_t activationDevice[]=L"VAD\\Process_Loopback";
static void init_activation(ActivationParams &p,DWORD pid){p={1u,pid,0u};}
#endif

static constexpr size_t CHUNK=1024, QSIZE=16;
static HANDLE stopEvent;
static BOOL WINAPI on_ctrl(DWORD){if(stopEvent)SetEvent(stopEvent);return TRUE;}
static void warn_hr(const char *msg,HRESULT hr){fprintf(stderr,"%s: 0x%08lX\n",msg,(unsigned long)(uint32_t)hr);}
static bool parse_uint(const wchar_t *s,unsigned long *v){if(!s||!*s)return false;wchar_t *end=nullptr;for(const wchar_t *p=s;*p;p++)if(*p<L'0'||*p>L'9')return false;unsigned long x=wcstoul(s,&end,10);if(!end||*end||x==0||x==0xfffffffful)return false;*v=x;return true;}
static const wchar_t* leaf(const wchar_t* p){const wchar_t *s=wcsrchr(p,L'\\');return s?s+1:p;}

/* The completion handler aggregates the Free-Threaded Marshaler, as does
 * FtmBase in Microsoft's Application Loopback sample. It owns activation
 * memory until the asynchronous operation's callback has completed. */
class Completion final:public IActivateAudioInterfaceCompletionHandler {
    volatile LONG refs=1;
    IUnknown *ftm=nullptr;
public:
    HANDLE done=nullptr;
    IAudioClient *client=nullptr;
    HRESULT result=E_PENDING;
    ActivationParams params{};
    PROPVARIANT blob{};
    HRESULT init(DWORD pid){
        done=CreateEventW(nullptr,TRUE,FALSE,nullptr);
        if(!done)return HRESULT_FROM_WIN32(GetLastError());
        HRESULT h=CoCreateFreeThreadedMarshaler(this,&ftm);if(FAILED(h))return h;
        init_activation(params,pid);blob.vt=VT_BLOB;blob.blob.cbSize=sizeof(params);blob.blob.pBlobData=reinterpret_cast<BYTE*>(&params);return S_OK;
    }
    ~Completion(){if(client)client->Release();if(ftm)ftm->Release();if(done)CloseHandle(done);/* blob references a member, not task memory */}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id,void **out) override{
        if(!out)return E_POINTER;*out=nullptr;
        if(IsEqualIID(id,__uuidof(IUnknown))||IsEqualIID(id,__uuidof(IActivateAudioInterfaceCompletionHandler))||IsEqualIID(id,__uuidof(IAgileObject))){*out=static_cast<IActivateAudioInterfaceCompletionHandler*>(this);AddRef();return S_OK;}
        if(ftm&&IsEqualIID(id,__uuidof(IMarshal)))return ftm->QueryInterface(id,out);
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override{return (ULONG)InterlockedIncrement(&refs);}
    ULONG STDMETHODCALLTYPE Release() override{LONG n=InterlockedDecrement(&refs);if(!n)delete this;return (ULONG)n;}
    HRESULT STDMETHODCALLTYPE ActivateCompleted(IActivateAudioInterfaceAsyncOperation *op) override{
        HRESULT a=E_FAIL;IUnknown *obj=nullptr;HRESULT h=op->GetActivateResult(&a,&obj);
        if(SUCCEEDED(h))h=a;
        if(SUCCEEDED(h)&&obj)h=obj->QueryInterface(__uuidof(IAudioClient),reinterpret_cast<void**>(&client));
        else if(SUCCEEDED(h))h=E_NOINTERFACE;
        if(obj)obj->Release();result=h;SetEvent(done);return S_OK;
    }
};

/* 16 bounded 5.333ms chunks (85.3ms) maximum backlog. Capture always drains
 * WASAPI before blocking on pipe; when consumer stalls, drop oldest chunks.
 * Normal reader receives 1024-byte chunks but pipes have no message boundary. */
struct Queue{
    CRITICAL_SECTION mutex;
    HANDLE available=nullptr,writer=nullptr,output=nullptr;
    BYTE block[QSIZE][CHUNK],partial[CHUNK];
    size_t rd=0,n=0,partialLen=0;
    uint64_t dropped=0,written=0;
    volatile LONG writeError=0;
};
static DWORD WINAPI writer_main(void *arg){
    Queue *q=(Queue*)arg;BYTE local[CHUNK];HANDLE ev[2]={stopEvent,q->available};
    while(WaitForMultipleObjects(2,ev,FALSE,INFINITE)==WAIT_OBJECT_0+1){
        for(;;){
            EnterCriticalSection(&q->mutex);
            bool empty=q->n==0;
            if(!empty){memcpy(local,q->block[q->rd],CHUNK);q->rd=(q->rd+1)%QSIZE;q->n--;}
            LeaveCriticalSection(&q->mutex);
            if(empty)break;
            size_t pos=0;
            while(pos<CHUNK){
                if(WaitForSingleObject(stopEvent,0)==WAIT_OBJECT_0)return 0;
                DWORD done=0;
                if(!WriteFile(q->output,local+pos,(DWORD)(CHUNK-pos),&done,nullptr)||!done){
                    InterlockedExchange(&q->writeError,(LONG)GetLastError());SetEvent(stopEvent);return 1;
                }
                pos+=done;
            }
            q->written++;
        }
    }
    return 0;
}
static void enqueue(Queue &q,const BYTE *data,size_t bytes,bool silence){
    while(bytes){
        size_t k=CHUNK-q.partialLen;if(k>bytes)k=bytes;
        if(silence)memset(q.partial+q.partialLen,0,k);else{memcpy(q.partial+q.partialLen,data,k);data+=k;}
        q.partialLen+=k;bytes-=k;
        if(q.partialLen!=CHUNK)continue;
        EnterCriticalSection(&q.mutex);
        if(q.n==QSIZE){q.rd=(q.rd+1)%QSIZE;q.n--;q.dropped++;}
        memcpy(q.block[(q.rd+q.n)%QSIZE],q.partial,CHUNK);q.n++;
        LeaveCriticalSection(&q.mutex);
        q.partialLen=0;SetEvent(q.available);
    }
}
static bool init_writer(Queue &q){
    InitializeCriticalSection(&q.mutex);
    q.output=GetStdHandle(STD_OUTPUT_HANDLE);
    if(!q.output||q.output==INVALID_HANDLE_VALUE||GetFileType(q.output)==FILE_TYPE_CHAR)return false;
    q.available=CreateEventW(nullptr,FALSE,FALSE,nullptr);if(!q.available)return false;
    q.writer=CreateThread(nullptr,0,writer_main,&q,0,nullptr);
    return q.writer!=nullptr;
}
static void end_writer(Queue &q){
    SetEvent(stopEvent);
    if(q.writer){
        // A pipe consumer can stall; cancellation gives bounded termination.
        for(int i=0;i<5&&WaitForSingleObject(q.writer,20)==WAIT_TIMEOUT;i++)CancelSynchronousIo(q.writer);
        if(WaitForSingleObject(q.writer,100)==WAIT_TIMEOUT){fprintf(stderr,"Pipe writer blocked; terminating capture helper.\n");ExitProcess(0);}
        CloseHandle(q.writer);
    }
    if(q.available)CloseHandle(q.available);
    DeleteCriticalSection(&q.mutex);
}
using ActivateFn=HRESULT(WINAPI*)(LPCWSTR,REFIID,PROPVARIANT*,IActivateAudioInterfaceCompletionHandler*,IActivateAudioInterfaceAsyncOperation**);

static int capture(DWORD pid,HANDLE proc,unsigned seconds){
    HMODULE mm=LoadLibraryExW(L"mmdevapi.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);if(!mm){fprintf(stderr,"Windows process-loopback API unavailable.\n");return 2;}
    auto activate=reinterpret_cast<ActivateFn>(GetProcAddress(mm,"ActivateAudioInterfaceAsync"));
    if(!activate){fprintf(stderr,"Windows process-loopback API unavailable.\n");return 2;}
    Completion *cb=new(std::nothrow) Completion;if(!cb)return 2;
    HRESULT h=cb->init(pid);if(FAILED(h)){warn_hr("Completion setup failed",h);cb->Release();return 2;}
    IActivateAudioInterfaceAsyncOperation *op=nullptr;
    h=activate(activationDevice,__uuidof(IAudioClient),&cb->blob,cb,&op);
    if(FAILED(h)){warn_hr("Process-loopback activation failed (no fallback)",h);cb->Release();return 2;}
    HANDLE activationWait[3]={proc,stopEvent,cb->done};
    DWORD wr=WaitForMultipleObjects(3,activationWait,FALSE,10000);
    if(wr!=WAIT_OBJECT_0+2){fprintf(stderr,"Loopback activation cancelled, timed out, or Cemu exited.\n");if(op)op->Release();cb->Release();return 2;}
    h=cb->result;IAudioClient *client=cb->client;if(client)client->AddRef();if(op)op->Release();cb->Release();
    if(FAILED(h)||!client){warn_hr("Loopback client unavailable (no fallback)",h);return 2;}
    WAVEFORMATEX fmt={};fmt.wFormatTag=WAVE_FORMAT_PCM;fmt.nChannels=2;fmt.nSamplesPerSec=48000;fmt.wBitsPerSample=16;fmt.nBlockAlign=4;fmt.nAvgBytesPerSec=192000;
    h=client->Initialize(AUDCLNT_SHAREMODE_SHARED,AUDCLNT_STREAMFLAGS_LOOPBACK|AUDCLNT_STREAMFLAGS_EVENTCALLBACK|AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM,0,0,&fmt,nullptr);
    if(FAILED(h)){warn_hr("Process-loopback 48k stereo PCM initialization failed",h);client->Release();return 2;}
    HANDLE ready=CreateEventW(nullptr,FALSE,FALSE,nullptr);
    IAudioCaptureClient *samples=nullptr;
    h=client->GetService(__uuidof(IAudioCaptureClient),reinterpret_cast<void**>(&samples));
    if(SUCCEEDED(h)&&ready)h=client->SetEventHandle(ready);else if(SUCCEEDED(h))h=HRESULT_FROM_WIN32(GetLastError());
    if(FAILED(h)||!samples){warn_hr("WASAPI event/capture client setup failed",h);if(ready)CloseHandle(ready);if(samples)samples->Release();client->Release();return 2;}
    Queue q{};
    if(!init_writer(q)){fprintf(stderr,"stdout must be redirected to a binary pipe/file.\n");end_writer(q);samples->Release();CloseHandle(ready);client->Release();return 2;}
    if(WaitForSingleObject(proc,0)!=WAIT_TIMEOUT){end_writer(q);samples->Release();CloseHandle(ready);client->Release();return 0;}
    h=client->Start();
    uint64_t discontinuities=0,framesTotal=0;int rc=0;
    if(FAILED(h)){warn_hr("WASAPI start failed",h);rc=2;}
    else{
        fprintf(stderr,"Cemu PID %lu process-tree capture: S16LE 48k stereo, 1024-byte chunks, no systemwide capture.\n",(unsigned long)pid);
        ULONGLONG start=GetTickCount64();HANDLE events[4]={proc,stopEvent,q.writer,ready};
        while(!seconds||GetTickCount64()-start<(ULONGLONG)seconds*1000u){
            DWORD wait=WaitForMultipleObjects(4,events,FALSE,100);
            if(wait==WAIT_OBJECT_0||wait==WAIT_OBJECT_0+1||wait==WAIT_OBJECT_0+2)break;
            if(wait!=WAIT_OBJECT_0+3&&wait!=WAIT_TIMEOUT){rc=2;break;}
            // Poll after timeouts too (older loopback driver event quirks).
            for(int i=0;i<128;i++){
                UINT32 next=0;h=samples->GetNextPacketSize(&next);if(FAILED(h)||!next)break;
                if(WaitForSingleObject(proc,0)!=WAIT_TIMEOUT||WaitForSingleObject(stopEvent,0)==WAIT_OBJECT_0)break;
                BYTE *data=nullptr;UINT32 frames=0;DWORD flags=0;h=samples->GetBuffer(&data,&frames,&flags,nullptr,nullptr);
                if(FAILED(h))break;
                if(flags&AUDCLNT_BUFFERFLAGS_DATA_DISCONTINUITY)discontinuities++;
                if(frames&&frames<=0x100000u)enqueue(q,data,(size_t)frames*4u,(flags&AUDCLNT_BUFFERFLAGS_SILENT)!=0||!data);
                framesTotal+=frames;h=samples->ReleaseBuffer(frames);if(FAILED(h))break;
            }
            if(FAILED(h)){warn_hr("WASAPI capture ended",h);rc=2;break;}
        }
        client->Stop();
    }
    end_writer(q);
    fprintf(stderr,"Capture ended: frames=%llu chunks written=%llu queue drops=%llu discontinuities=%llu.\n",(unsigned long long)framesTotal,(unsigned long long)q.written,(unsigned long long)q.dropped,(unsigned long long)discontinuities);
    if(q.writeError&&q.writeError!=ERROR_BROKEN_PIPE&&q.writeError!=ERROR_OPERATION_ABORTED)rc=2;
    samples->Release();CloseHandle(ready);client->Release();return rc;
}
int wmain(int argc,wchar_t **argv){
    if(argc<2){fprintf(stderr,"Usage: cemu-audio-loopback.exe PID [--seconds 1..3600] [--image EXACT_PATH] > output.pcm\n");return 1;}
    unsigned long pid=0,seconds=0;if(!parse_uint(argv[1],&pid))return 1;
    const wchar_t *expected=nullptr;
    for(int i=2;i<argc;i++){
        if(wcscmp(argv[i],L"--seconds")==0&&i+1<argc){if(!parse_uint(argv[++i],&seconds)||seconds>3600)return 1;}
        else if(wcscmp(argv[i],L"--image")==0&&i+1<argc)expected=argv[++i];else return 1;
    }
    HANDLE proc=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION|SYNCHRONIZE,FALSE,(DWORD)pid);
    if(!proc){fprintf(stderr,"Cannot open requested Cemu PID.\n");return 2;}
    wchar_t image[32768];DWORD chars=(DWORD)(sizeof(image)/sizeof(*image));
    if(!QueryFullProcessImageNameW(proc,0,image,&chars)||(expected?_wcsicmp(image,expected)!=0:_wcsicmp(leaf(image),L"Cemu.exe")!=0)){
        fprintf(stderr,"PID executable does not match Cemu.exe / supplied exact path. Refusing capture.\n");CloseHandle(proc);return 2;
    }
    stopEvent=CreateEventW(nullptr,TRUE,FALSE,nullptr);if(!stopEvent){CloseHandle(proc);return 2;}
    SetConsoleCtrlHandler(on_ctrl,TRUE);
    HRESULT h=CoInitializeEx(nullptr,COINIT_MULTITHREADED);int rc=2;
    if(SUCCEEDED(h)){rc=capture((DWORD)pid,proc,(unsigned)seconds);CoUninitialize();}else warn_hr("COM initialization failed",h);
    SetConsoleCtrlHandler(on_ctrl,FALSE);CloseHandle(stopEvent);stopEvent=nullptr;CloseHandle(proc);return rc;
}
