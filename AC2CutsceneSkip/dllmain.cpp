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

BOOL APIENTRY DllMain(HMODULE hModule, DWORD reason, LPVOID lpReserved)
{
	char line[256];
    if (reason == DLL_PROCESS_ATTACH)
    {
        // our own path, e.g. C:\...\AC2CutsceneSkip.asi, then swap the extension for .log
        GetModuleFileNameA(hModule, g_logPath, MAX_PATH);
		DWORD exeSize = GetExeImageSize();
		const gameVersion* version = FindGameVersion(exeSize);
        char* dot = strrchr(g_logPath, '.');
        if (dot) strcpy_s(dot, MAX_PATH - (dot - g_logPath), ".log");
        if (version == nullptr) {
			sprintf_s(line, "AC2CutsceneSkip.dll loaded at %p, exe image size: %lu bytes, unknown game version", hModule, exeSize);
            Log(line);
        }
        else
        {
            sprintf_s(line, "AC2CutsceneSkip.dll loaded at %p, exe image size: %lu bytes, %s", hModule, exeSize, version->name);
            Log("AC2CutsceneSkip loaded");
            Log(line);
        }
		
    }
    return TRUE;
}