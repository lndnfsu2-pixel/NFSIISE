// peak <pid> [samples]: prints the audio peak meter of the process' sessions on the default
// render device (non-zero = the process is playing sound).
#define COBJMACROS
#define INITGUID
#include <windows.h>
#include <mmdeviceapi.h>
#include <audiopolicy.h>
#include <endpointvolume.h>
#include <stdio.h>
#include <stdlib.h>

// IAudioMeterInformation (declared by hand: not visible from C in the mingw headers)
static const GUID IID_Meter = { 0xC02216F6, 0x8C67, 0x4B5B, { 0x9D, 0x00, 0xD0, 0x08, 0xE7, 0x3E, 0x00, 0x64 } };
typedef struct MeterVtbl { void *qi, *addref, *release; HRESULT (STDMETHODCALLTYPE *GetPeakValue)(void *self, float *p); } MeterVtbl;
typedef struct Meter { MeterVtbl *v; } Meter;

int main(int argc, char **argv)
{
    if (argc < 2) return 1;
    DWORD pid = strtoul(argv[1], 0, 0);
    int samples = argc > 2 ? atoi(argv[2]) : 20;
    CoInitialize(NULL);
    IMMDeviceEnumerator *en = NULL;
    if (FAILED(CoCreateInstance(&CLSID_MMDeviceEnumerator, NULL, CLSCTX_ALL, &IID_IMMDeviceEnumerator, (void **)&en))) return 2;
    IMMDevice *dev = NULL;
    if (FAILED(IMMDeviceEnumerator_GetDefaultAudioEndpoint(en, eRender, eConsole, &dev))) return 3;
    IAudioSessionManager2 *mgr = NULL;
    if (FAILED(IMMDevice_Activate(dev, &IID_IAudioSessionManager2, CLSCTX_ALL, NULL, (void **)&mgr))) return 4;
    IAudioSessionEnumerator *se = NULL;
    IAudioSessionManager2_GetSessionEnumerator(mgr, &se);
    int n = 0, found = 0;
    IAudioSessionEnumerator_GetCount(se, &n);
    for (int i = 0; i < n; ++i)
    {
        IAudioSessionControl *c = NULL;
        IAudioSessionEnumerator_GetSession(se, i, &c);
        IAudioSessionControl2 *c2 = NULL;
        IAudioSessionControl_QueryInterface(c, &IID_IAudioSessionControl2, (void **)&c2);
        DWORD spid = 0;
        IAudioSessionControl2_GetProcessId(c2, &spid);
        if (spid == pid)
        {
            found = 1;
            AudioSessionState st;
            IAudioSessionControl_GetState(c, &st);
            Meter *m = NULL;
            IAudioSessionControl_QueryInterface(c, &IID_Meter, (void **)&m);
            float maxPeak = 0;
            for (int s = 0; s < samples; ++s)
            {
                float p = 0;
                m->v->GetPeakValue(m, &p);
                if (p > maxPeak) maxPeak = p;
                Sleep(100);
            }
            printf("session %d of pid %lu: state %d (1=active), max peak over %d00 ms = %.3f\n", i, pid, (int)st, samples, maxPeak);
        }
    }
    if (!found) printf("no audio session for pid %lu\n", pid);
    return 0;
}
