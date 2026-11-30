#pragma once

#include <windows.h>
#include <shlobj.h>

#include <memory>
#include <string>
#include <vector>

#include "MediaSession.h"
#include "Renderer.h"
#include "Flyout.h"

namespace Gdiplus
{
class Bitmap;
}

class CDeskBand : public IDeskBand2,
                  public IPersistStream,
                  public IObjectWithSite,
                  public IInputObject
{
public:
    // IUnknown
    STDMETHODIMP QueryInterface(REFIID riid, void** ppv);
    STDMETHODIMP_(ULONG) AddRef();
    STDMETHODIMP_(ULONG) Release();

    // IOleWindow
    STDMETHODIMP GetWindow(HWND *phwnd);
    STDMETHODIMP ContextSensitiveHelp(BOOL);

    // IDockingWindow
    STDMETHODIMP ShowDW(BOOL fShow);
    STDMETHODIMP CloseDW(DWORD);
    STDMETHODIMP ResizeBorderDW(const RECT *, IUnknown *, BOOL);

    // IDeskBand (needed for all deskbands)
    STDMETHODIMP GetBandInfo(DWORD dwBandID, DWORD, DESKBANDINFO *pdbi);

    // IDeskBand2 (needed for glass deskband)
    STDMETHODIMP CanRenderComposited(BOOL *pfCanRenderComposited);
    STDMETHODIMP SetCompositionState(BOOL fCompositionEnabled);
    STDMETHODIMP GetCompositionState(BOOL *pfCompositionEnabled);

    // IPersist
    STDMETHODIMP GetClassID(CLSID *pclsid);

    // IPersistStream
    STDMETHODIMP IsDirty();
    STDMETHODIMP Load(IStream *pStm);
    STDMETHODIMP Save(IStream *pStm, BOOL fClearDirty);
    STDMETHODIMP GetSizeMax(ULARGE_INTEGER *pcbSize);

    // IObjectWithSite
    STDMETHODIMP SetSite(IUnknown *pUnkSite);
    STDMETHODIMP GetSite(REFIID riid, void **ppv);

    // IInputObject
    STDMETHODIMP UIActivateIO(BOOL fActivate, MSG *);
    STDMETHODIMP HasFocusIO();
    STDMETHODIMP TranslateAcceleratorIO(MSG *);

    CDeskBand();

protected:
    ~CDeskBand();

    static LRESULT CALLBACK WndProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam);
    void OnFocus(const BOOL fFocus);
    void OnPaint(const HDC hdcIn);
    void OnPlaybackUpdated();
    void DecodeArt(const std::vector<uint8_t>& bytes);
    BandControl HitTest(POINT pt) const;
    void UpdateHover(POINT pt);

    void BeginSeek(POINT pt);
    void UpdateSeek(POINT pt);
    void EndSeek(POINT pt);
    void CancelSeek();
    void SeekFromPoint(POINT pt, bool commit);

    void ShowSettings();
    void ShowContextMenu(POINT screenPoint);
    void ApplySettings();
    void PickTitleFont();
    void PickArtistFont();
    std::wstring BuildSubtitle( bool keepSubtitle = false ) const;
    TrackView BuildTrackView( bool keepSubtitle = false  ) const;
    void ToggleFlyout();
    std::unique_ptr<CFlyout> m_flyout;

private:
    LONG                m_cRef;                 // ref count of deskband
    IUnknown           *m_pSite;                // IObjectWithSite site
    IInputObjectSite   *m_pInputObjectSite;     // parent site that contains deskband
    BOOL                m_fHasFocus;            // whether deskband window currently has focus
    BOOL                m_fIsDirty;             // whether deskband setting has changed
    BOOL                m_fCompositionEnabled;  // whether glass is currently enabled in deskband
    DWORD               m_dwBandID;             // ID of deskband
    HWND                m_hwnd;                 // main window of deskband
    HWND                m_hwndParent;           // parent window of deskband

    CMediaSession                    m_media;          // SMTC polling worker
    std::unique_ptr<Gdiplus::Bitmap> m_art;            // decoded album art
    uint64_t                         m_artToken = 0;   // identifies m_art
    UINT_PTR                         m_scrollTimer  = 0;
    bool                             m_hasSession = false;
    bool                             m_isPlaying = false;
    std::wstring                     m_title;
    std::wstring                     m_artist;
    std::wstring                     m_album;
    std::wstring                     m_sourceName;
    long long                        m_positionMs = 0;
    long long                        m_durationMs = 0;
    long long                        m_scrollEpochMs = 0;
    int                              m_playbackType = 0;
    bool                             m_hasVolume = false;
    float                            m_volume = 1.0f;
    bool                             m_muted = false;
    COLORREF                         m_accent = RGB(0x8B, 0x5C, 0xF6);
    RECT                             m_badgeRect{};
    RECT                             m_previousRect{};
    RECT                             m_nextRect{};
    bool                             m_hasBadge = false;
    bool                             m_hasPrevious = false;
    bool                             m_hasNext = false;
    BandControl                      m_hover = BandControl::None;
    bool                             m_trackingMouse = false;

    BandSettings                     m_settings;
    bool                             m_seeking = false;
    float                            m_seekFraction = 0.0f;
    RECT                             m_progressRect{};
    bool                             m_hasProgress = false;
};

