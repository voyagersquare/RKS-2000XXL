#if defined(_WIN32)
 #define WIN32_LEAN_AND_MEAN
 #define NOMINMAX
 #include <windows.h>
 #include <mmdeviceapi.h>
 #include <audioclient.h>
 #pragma comment (lib, "ole32.lib")
#endif

#include "LoopbackCapture.h"

namespace rks
{

LoopbackCapture::LoopbackCapture() : juce::Thread ("RKS PC sound capture") {}

LoopbackCapture::~LoopbackCapture() { stop(); }

void LoopbackCapture::start()
{
    if (isThreadRunning())
        return;
    setError ({});
    fifo.reset();
    startThread (juce::Thread::Priority::high);
}

void LoopbackCapture::stop()
{
    stopThread (2000);
}

juce::String LoopbackCapture::getError() const
{
    const juce::ScopedLock sl (errorLock);
    return error;
}

void LoopbackCapture::setError (const juce::String& e)
{
    const juce::ScopedLock sl (errorLock);
    error = e;
}

void LoopbackCapture::push (const float* left, const float* right, int frames)
{
    if (fifo.getFreeSpace() < frames)
        return; // nobody is reading: drop
    int s1, n1, s2, n2;
    fifo.prepareToWrite (frames, s1, n1, s2, n2);
    fifoBuf.copyFrom (0, s1, left, n1);
    fifoBuf.copyFrom (1, s1, right, n1);
    if (n2 > 0)
    {
        fifoBuf.copyFrom (0, s2, left + n1, n2);
        fifoBuf.copyFrom (1, s2, right + n1, n2);
    }
    fifo.finishedWrite (n1 + n2);
}

void LoopbackCapture::read (float* left, float* right, int n, double outRate)
{
    juce::FloatVectorOperations::clear (left, n);
    juce::FloatVectorOperations::clear (right, n);
    if (! isThreadRunning() || outRate <= 0.0)
    {
        primed = false;
        return;
    }

    const double inRate = captureRate.load();
    const double ratio = inRate / outRate;
    int available = fifo.getNumReady();

    // the PC sends nothing while it is silent: wait for ~30 ms of sound before playing it,
    // and keep the delay below ~250 ms
    if (! primed)
    {
        if (available < (int) (inRate * 0.03))
            return;
        primed = true;
        frac = 0.0;
    }
    if (available > (int) (inRate * 0.25))
    {
        fifo.finishedRead (available - (int) (inRate * 0.05));
        available = fifo.getNumReady();
    }

    const double endPos = frac + n * ratio;
    const int consume = (int) endPos;
    const int needed = juce::jmax (consume, (int) (frac + (n - 1) * ratio) + 1);
    if (needed > available || needed + 1 > scratch.getNumSamples())
    {
        primed = false; // ran out: silence until enough sound has arrived again
        return;
    }

    // scratch[0] = the last frame of the previous block, then the new frames
    float* sL = scratch.getWritePointer (0);
    float* sR = scratch.getWritePointer (1);
    sL[0] = lastL;
    sR[0] = lastR;
    int s1, n1, s2, n2;
    fifo.prepareToRead (needed, s1, n1, s2, n2);
    juce::FloatVectorOperations::copy (sL + 1, fifoBuf.getReadPointer (0, s1), n1);
    juce::FloatVectorOperations::copy (sR + 1, fifoBuf.getReadPointer (1, s1), n1);
    if (n2 > 0)
    {
        juce::FloatVectorOperations::copy (sL + 1 + n1, fifoBuf.getReadPointer (0, s2), n2);
        juce::FloatVectorOperations::copy (sR + 1 + n1, fifoBuf.getReadPointer (1, s2), n2);
    }
    fifo.finishedRead (consume);

    double p = frac;
    for (int i = 0; i < n; ++i, p += ratio)
    {
        const int idx = (int) p;
        const float t = (float) (p - idx);
        left[i] = sL[idx] + (sL[idx + 1] - sL[idx]) * t;
        right[i] = sR[idx] + (sR[idx + 1] - sR[idx]) * t;
    }
    frac = endPos - consume;
    lastL = sL[consume];
    lastR = sR[consume];
}

#if defined(_WIN32)

bool LoopbackCapture::isAvailable() { return true; }

namespace
{
template <typename T> void release (T*& p) { if (p != nullptr) { p->Release(); p = nullptr; } }

// KSDATAFORMAT_SUBTYPE_IEEE_FLOAT / _PCM
const GUID subtypeFloat = { 0x00000003, 0x0000, 0x0010, { 0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71 } };
const GUID subtypePcm   = { 0x00000001, 0x0000, 0x0010, { 0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71 } };
} // namespace

void LoopbackCapture::run()
{
    const bool comOk = SUCCEEDED (CoInitializeEx (nullptr, COINIT_MULTITHREADED));
    IMMDeviceEnumerator* enumerator = nullptr;
    IMMDevice* device = nullptr;
    IAudioClient* client = nullptr;
    IAudioCaptureClient* capture = nullptr;
    WAVEFORMATEX* wfx = nullptr;

    auto fail = [this] (const char* what, HRESULT hr)
    {
        setError (juce::String (what) + " (0x" + juce::String::toHexString ((int) hr) + ")");
    };

    HRESULT hr = CoCreateInstance (__uuidof (MMDeviceEnumerator), nullptr, CLSCTX_ALL,
                                   __uuidof (IMMDeviceEnumerator), (void**) &enumerator);
    if (FAILED (hr)) fail ("MMDeviceEnumerator", hr);
    else if (FAILED (hr = enumerator->GetDefaultAudioEndpoint (eRender, eConsole, &device))) fail ("Nema izlaznog uredaja", hr);
    else if (FAILED (hr = device->Activate (__uuidof (IAudioClient), CLSCTX_ALL, nullptr, (void**) &client))) fail ("IAudioClient", hr);
    else if (FAILED (hr = client->GetMixFormat (&wfx))) fail ("GetMixFormat", hr);
    else if (FAILED (hr = client->Initialize (AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_LOOPBACK,
                                              10000000 /* 1 s */, 0, wfx, nullptr))) fail ("Loopback", hr);
    else if (FAILED (hr = client->GetService (__uuidof (IAudioCaptureClient), (void**) &capture))) fail ("IAudioCaptureClient", hr);
    else if (FAILED (hr = client->Start())) fail ("Start", hr);
    else
    {
        captureRate = (double) wfx->nSamplesPerSec;
        const int channels = wfx->nChannels;
        const int bits = wfx->wBitsPerSample;
        bool isFloat = wfx->wFormatTag == WAVE_FORMAT_IEEE_FLOAT;
        if (wfx->wFormatTag == WAVE_FORMAT_EXTENSIBLE)
            isFloat = IsEqualGUID (reinterpret_cast<WAVEFORMATEXTENSIBLE*> (wfx)->SubFormat, subtypeFloat) != 0;

        std::vector<float> l (48000), r (48000);
        while (! threadShouldExit())
        {
            UINT32 packet = 0;
            while (SUCCEEDED (capture->GetNextPacketSize (&packet)) && packet > 0)
            {
                BYTE* data = nullptr;
                UINT32 frames = 0;
                DWORD flags = 0;
                if (FAILED (capture->GetBuffer (&data, &frames, &flags, nullptr, nullptr)))
                    break;
                if (frames > l.size()) { l.resize (frames); r.resize (frames); }

                for (UINT32 i = 0; i < frames; ++i)
                {
                    float v[2] = { 0.0f, 0.0f };
                    if ((flags & AUDCLNT_BUFFERFLAGS_SILENT) == 0)
                        for (int c = 0; c < juce::jmin (2, channels); ++c)
                        {
                            const BYTE* s = data + ((size_t) i * (size_t) channels + (size_t) c) * (size_t) (bits / 8);
                            if (isFloat && bits == 32)  v[c] = *reinterpret_cast<const float*> (s);
                            else if (bits == 16)        v[c] = *reinterpret_cast<const int16_t*> (s) / 32768.0f;
                            else if (bits == 24)        v[c] = (float) ((int32_t) ((uint32_t) s[0] << 8 | (uint32_t) s[1] << 16 | (uint32_t) s[2] << 24) >> 8) / 8388608.0f;
                            else if (bits == 32)        v[c] = (float) (*reinterpret_cast<const int32_t*> (s) / 2147483648.0);
                        }
                    if (channels == 1) v[1] = v[0];
                    l[i] = v[0];
                    r[i] = v[1];
                }
                capture->ReleaseBuffer (frames);
                push (l.data(), r.data(), (int) frames);
            }
            wait (4);
        }
        client->Stop();
    }

    juce::ignoreUnused (subtypePcm);
    if (wfx != nullptr) CoTaskMemFree (wfx);
    release (capture);
    release (client);
    release (device);
    release (enumerator);
    if (comOk) CoUninitialize();
}

#else

bool LoopbackCapture::isAvailable() { return false; }

void LoopbackCapture::run()
{
    setError ("Snimanje zvuka PC-a radi samo na Windowsima");
}

#endif

} // namespace rks
