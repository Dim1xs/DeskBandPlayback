#include <windows.h>
#include <strsafe.h>
#include <olectl.h>
#include <shlobj.h>
#include "ClassFactory.h"

// {9C4E7A12-8F36-4D5B-A129-6C84F037D5E2}
CLSID CLSID_DeskBandPlayback = { 0x9c4e7a12, 0x8f36, 0x4d5b,
                              { 0xa1, 0x29, 0x6c, 0x84, 0xf0, 0x37, 0xd5, 0xe2 } };

HINSTANCE g_hInst = NULL;
long      g_cDllRef = 0;

STDAPI DllUnregisterServer(); 

STDAPI_(BOOL) DllMain(HINSTANCE hInstance, DWORD dwReason, void*)
{
    if (dwReason == DLL_PROCESS_ATTACH)
    {
        g_hInst = hInstance;
        DisableThreadLibraryCalls(hInstance);
    }
    return TRUE;
}

STDAPI DllGetClassObject(REFCLSID rclsid, REFIID riid, void** ppv)
{
    HRESULT hr = CLASS_E_CLASSNOTAVAILABLE;

    if (IsEqualCLSID(CLSID_DeskBandPlayback, rclsid))
    {
        hr = E_OUTOFMEMORY;
        CClassFactory* pClassFactory = new CClassFactory();
        if (pClassFactory)
        {
            hr = pClassFactory->QueryInterface(riid, ppv);
            pClassFactory->Release();
        }
    }
    return hr;
}

STDAPI DllCanUnloadNow()
{
    return g_cDllRef > 0 ? S_FALSE : S_OK;
}

static HRESULT CreateClassesKey(const WCHAR* pszSubkey, HKEY* phKey)
{
    WCHAR szPath[MAX_PATH];
    HRESULT hr = StringCchPrintfW(szPath, ARRAYSIZE(szPath),
        L"Software\\Classes\\%s", pszSubkey);
    if (FAILED(hr)) return hr;

    return HRESULT_FROM_WIN32(RegCreateKeyExW(HKEY_CURRENT_USER, szPath, 0, NULL,
        REG_OPTION_NON_VOLATILE, KEY_WRITE,
        NULL, phKey, NULL));
}

static HRESULT RegSetSz(HKEY hKey, const WCHAR* pszValue, const WCHAR* pszData)
{
    const DWORD cb = static_cast<DWORD>((lstrlenW(pszData) + 1) * sizeof(WCHAR));
    return HRESULT_FROM_WIN32(RegSetValueExW(hKey, pszValue, 0, REG_SZ,
        reinterpret_cast<const BYTE*>(pszData), cb));
}

static HRESULT RegisterServer()
{
    WCHAR szCLSID[40];
    StringFromGUID2(CLSID_DeskBandPlayback, szCLSID, ARRAYSIZE(szCLSID));

    WCHAR szSubkey[MAX_PATH];
    HRESULT hr = StringCchPrintfW(szSubkey, ARRAYSIZE(szSubkey), L"CLSID\\%s", szCLSID);
    if (FAILED(hr)) return hr;

    HKEY hKey = NULL;
    hr = CreateClassesKey(szSubkey, &hKey);
    if (FAILED(hr)) return hr;
    hr = RegSetSz(hKey, NULL, L"DeskBand Playback");
    RegCloseKey(hKey);
    if (FAILED(hr)) return hr;

    hr = StringCchPrintfW(szSubkey, ARRAYSIZE(szSubkey),
        L"CLSID\\%s\\InprocServer32", szCLSID);
    if (FAILED(hr)) return hr;

    hr = CreateClassesKey(szSubkey, &hKey);
    if (FAILED(hr)) return hr;

    WCHAR szModule[MAX_PATH];
    if (!GetModuleFileNameW(g_hInst, szModule, ARRAYSIZE(szModule)))
        hr = HRESULT_FROM_WIN32(GetLastError());
    else
        hr = RegSetSz(hKey, NULL, szModule);

    if (SUCCEEDED(hr))
        hr = RegSetSz(hKey, L"ThreadingModel", L"Apartment");

    RegCloseKey(hKey);
    return hr;
}

static HRESULT RegisterComCat()
{
    WCHAR szCLSID[40], szCat[40];
    StringFromGUID2(CLSID_DeskBandPlayback, szCLSID, ARRAYSIZE(szCLSID));
    StringFromGUID2(CATID_DeskBand, szCat, ARRAYSIZE(szCat));

    WCHAR szSubkey[MAX_PATH];
    HRESULT hr = StringCchPrintfW(szSubkey, ARRAYSIZE(szSubkey),
        L"CLSID\\%s\\Implemented Categories\\%s", szCLSID, szCat);
    if (FAILED(hr)) return hr;

    HKEY hKey = NULL;
    hr = CreateClassesKey(szSubkey, &hKey);
    if (SUCCEEDED(hr)) RegCloseKey(hKey);
    return hr;
}

STDAPI DllRegisterServer()
{
    HRESULT hr = RegisterServer();
    if (SUCCEEDED(hr))
        hr = RegisterComCat();
    else
        DllUnregisterServer();

    return hr;
}

STDAPI DllUnregisterServer()
{
    WCHAR szCLSID[40];
    StringFromGUID2(CLSID_DeskBandPlayback, szCLSID, ARRAYSIZE(szCLSID));

    WCHAR szPath[MAX_PATH];
    HRESULT hr = StringCchPrintfW(szPath, ARRAYSIZE(szPath),
        L"Software\\Classes\\CLSID\\%s", szCLSID);
    if (FAILED(hr)) return hr;

    LSTATUS s = RegDeleteTreeW(HKEY_CURRENT_USER, szPath);
    if (s == ERROR_FILE_NOT_FOUND) s = ERROR_SUCCESS;
    return HRESULT_FROM_WIN32(s);
}