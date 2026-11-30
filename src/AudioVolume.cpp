#include "AudioVolume.h"

#include <algorithm>

CSystemVolume::~CSystemVolume()
{
    Shutdown();
}

void CSystemVolume::Release()
{
    if (m_volume)
    {
        m_volume->Release();
        m_volume = nullptr;
    }
    if (m_enumerator)
    {
        m_enumerator->Release();
        m_enumerator = nullptr;
    }
}

bool CSystemVolume::Initialize()
{
    if (m_volume)
    {
        return true;
    }

    if (!m_enumerator)
    {
        IMMDeviceEnumerator* enumerator = nullptr;
        const HRESULT hr = CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr,
            CLSCTX_ALL, IID_PPV_ARGS(&enumerator));
        if (FAILED(hr) || !enumerator)
        {
            return false;
        }
        m_enumerator = enumerator;
    }

    IMMDevice* device = nullptr;
    if (FAILED(m_enumerator->GetDefaultAudioEndpoint(eRender, eConsole, &device)) ||
        !device)
    {
        return false;
    }

    IAudioEndpointVolume* volume = nullptr;
    const HRESULT hr = device->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_ALL,
        nullptr, reinterpret_cast<void**>(&volume));
    device->Release();

    if (FAILED(hr) || !volume)
    {
        return false;
    }

    m_volume = volume;
    return true;
}

bool CSystemVolume::Get(float& level, bool& muted)
{
    if (!m_volume && !Initialize())
    {
        return false;
    }

    float value = 0.0f;
    BOOL isMuted = FALSE;
    if (m_volume->GetMasterVolumeLevelScalar(&value) != S_OK ||
        m_volume->GetMute(&isMuted) != S_OK)
    {
        Release();
        return false;
    }

    level = std::clamp(value, 0.0f, 1.0f);
    muted = isMuted != FALSE;
    return true;
}

bool CSystemVolume::SetLevel(float level)
{
    if (!m_volume && !Initialize())
    {
        return false;
    }

    const float clamped = std::clamp(level, 0.0f, 1.0f);
    if (m_volume->SetMasterVolumeLevelScalar(clamped, nullptr) != S_OK)
    {
        Release();
        return false;
    }

    if (clamped > 0.0f)
    {
        m_volume->SetMute(FALSE, nullptr);
    }
    return true;
}

bool CSystemVolume::SetMuted(bool muted)
{
    if (!m_volume && !Initialize())
    {
        return false;
    }

    if (m_volume->SetMute(muted ? TRUE : FALSE, nullptr) != S_OK)
    {
        Release();
        return false;
    }
    return true;
}

void CSystemVolume::Shutdown()
{
    Release();
}
