#pragma once

#include <windows.h>
#include <endpointvolume.h>
#include <mmdeviceapi.h>

// thread system for contoling windows volumee
class CSystemVolume
{
public:
    CSystemVolume() = default;
    ~CSystemVolume();

    CSystemVolume(const CSystemVolume&) = delete;
    CSystemVolume& operator=(const CSystemVolume&) = delete;

    bool Initialize();

    bool Get(float& level, bool& muted);
    bool SetLevel(float level);
    bool SetMuted(bool muted);

    void Shutdown();

private:
    void Release();

    IMMDeviceEnumerator* m_enumerator = nullptr;
    IAudioEndpointVolume* m_volume = nullptr;
};
