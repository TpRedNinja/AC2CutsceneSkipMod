#include "pch.h"
#include <cstdio>
#include <cstring>

static char g_logPath[MAX_PATH];

struct gameVersion
{
    const char* name;
	DWORD exeSize;
    DWORD vtableAddress;
    DWORD tickFunctionAddress;
};
static const gameVersion g_gameVersions[] = {
    { "Steam", 35192832, 0x01CD0918, 0x007AD0A0 },
    { "Pirate", 35053568, 0x01CCF9A0, 0x007D5980 }
};

static void Log(const char* text)
{
    FILE* file = nullptr;
    fopen_s(&file, g_logPath, "a");   // "a" = add to the end of the file
    if (!file) return;
    fprintf(file, "%s\n", text);
    fclose(file);
}

static const gameVersion* FindGameVersion(DWORD exeSize)
{
	for (const auto& version : g_gameVersions)
	{
		if (version.exeSize == exeSize)
			return &version;
	}
	return nullptr;
}

static DWORD GetExeImageSize() {
    BYTE* baseAddress = (BYTE*)GetModuleHandleA(nullptr);  // Get handle to the current executable module
	IMAGE_DOS_HEADER* dosHeader = (IMAGE_DOS_HEADER*)baseAddress;  // Cast to IMAGE_DOS_HEADER
	IMAGE_NT_HEADERS* ntHeaders = (IMAGE_NT_HEADERS*)(baseAddress + dosHeader->e_lfanew);  // Get NT headers
	return ntHeaders->OptionalHeader.SizeOfImage;  // Return the size of the image
}

static DWORD WINAPI StartupThread(LPVOID lpParam)
{
	// variables for logging
    char line[256];
    char header[256];
    SYSTEMTIME now;
    DWORD exeSize = GetExeImageSize();
    const gameVersion* version = FindGameVersion(exeSize);
    GetLocalTime(&now);
    int hour = (now.wHour % 12 == 0) ? 12 : now.wHour % 12;
    const char* ampm = (now.wHour >= 12) ? "PM" : "AM";
    
    // log this at the start of a new log
    sprintf_s(header, "==================== AC2CutsceneSkip log at %02d-%02d-%04d %02d:%02d:%02d %s ====================", now.wMonth, now.wDay,  now.wYear, hour, now.wMinute, now.wSecond, ampm);
    Log(header);
	// if the exe size doesn't match any known version, log it as unknown
    if (version == nullptr) {
        sprintf_s(line, "AC2CutsceneSkip.dll loaded, exe image size: %lu bytes, unknown game version", exeSize);
        Log(line);
    }
	else // if the exe size matches a known version, log it as such
    {
		DWORD* vtableAddress = (DWORD*)version->vtableAddress;
		DWORD tickFunctionAddress = *vtableAddress; // Get the address of the tick function from the vtable
		char line_2[256];
		const char* matchingVersion = (tickFunctionAddress == version->tickFunctionAddress) ? "matches" : "does not match";
		sprintf_s(line_2, "Tick function address %s expected value: 0x%08X, current value is: 0x%08X, at slot 0x%p", matchingVersion, version->tickFunctionAddress, tickFunctionAddress, vtableAddress);
		Log(line_2);
        sprintf_s(line, "AC2CutsceneSkip.dll loaded, exe image size: %lu bytes, %s", exeSize, version->name);
        Log(line);
    }
	return 0;
}

BOOL APIENTRY DllMain(HMODULE hModule, DWORD reason, LPVOID lpReserved)
{	
    if (reason == DLL_PROCESS_ATTACH)
    {
        // our own path, e.g. C:\...\AC2CutsceneSkip.asi, then swap the extension for .log
        GetModuleFileNameA(hModule, g_logPath, MAX_PATH);
		// variable to hold the last occurrence of '.' in the path, so we can replace it with ".log"
        char* dot = strrchr(g_logPath, '.');
        if (dot) strcpy_s(dot, MAX_PATH - (dot - g_logPath), ".log");
		// create a new thread to run the startup code, so we don't block the main thread
		HANDLE mThread = CreateThread(nullptr, 0, StartupThread, nullptr, 0, nullptr);

		if (mThread == nullptr)
			Log("Failed to create startup thread");
		else
		    CloseHandle(mThread);
    }
    return TRUE;
}