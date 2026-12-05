#include "pch.h"
#include <cstdio>
#include <cstring>

static char g_logPath[MAX_PATH];
static void* g_activeSteps[16];
static int g_activeCount = 0;
typedef int(__thiscall* OnStartFunction)(void*);
static OnStartFunction g_originalOnStart = nullptr;
typedef int(__thiscall* OnStopFunction)(void*);
static OnStopFunction g_originalOnStop = nullptr;
typedef int(__thiscall* TickFunction)(void*);
static TickFunction g_originalTick = nullptr;

struct gameVersion
{
    const char* name;
	DWORD exeSize;
    DWORD onStartSlotAddress;
    DWORD onStartFunctionAddress;
	DWORD onStopSlotAddress;
	DWORD onStopFunctionAddress;
    DWORD tickSlotAddress;
    DWORD tickFunctionAddress;
};
static const gameVersion g_gameVersions[] = {
    { "Steam", 35192832, 0x01CD0944, 0x007AD0E0, 0x01CD094C, 0x007ACEE0, 0x01CB6160, 0x005900A0 },
    { "Pirate", 35053568, 0x01CCF9CC, 0x007D59C0, 0x01CCF9D4, 0x007D57C0, 0x01CB5240, 0x005B9510 }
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

static int __fastcall HookedOnStart(void* self, void* unused) {
    int result = g_originalOnStart(self);
    const char* name = *(const char**)((BYTE*)self + 0x14);
    char message[256];

    if(name == nullptr)
		Log("Step started with no name");
    else {
		sprintf_s(message, "Step started: %.100s", name);
		Log(message);
    }
	if (g_activeCount < 16) {
        g_activeSteps[g_activeCount++] = self;  // Store the active step
        sprintf_s(message, "Tracking %d active steps", g_activeCount);
        Log(message);
	} else
    {
		Log("Active steps array is full, cannot track more steps");
    }
	
    return result;
}

static int __fastcall HookedOnStop(void* self, void* unused) {
	int result = g_originalOnStop(self);
	const char* name = *(const char**)((BYTE*)self + 0x14);
	char message[256];
	if (name == nullptr)
		Log("Step stopped with no name");
	else {
		sprintf_s(message, "Step stopped: %.100s", name);
		Log(message);
	}

    for (int i = 0; i < g_activeCount; i++) {
        if (g_activeSteps[i] == self) {
            // Remove the step from the active steps array
			g_activeSteps[i] = g_activeSteps[g_activeCount - 1];
            g_activeCount--;
            break;
        }
    }
    sprintf_s(message, "Tracking %d active steps", g_activeCount);
    Log(message);
    
    return result;
}

static void* GetStepScene(void* step) {
    DWORD* handle = *(DWORD**)((BYTE*)step + 0x11C);
    if (handle == nullptr) return nullptr;
    if ((int)handle[2] >= 0) return nullptr;
    return (void*)handle[0];
}

static int __fastcall HookedTick(void* self, void* unused) {
    static void* g_lastLoggedScene = nullptr;
	int result = g_originalTick(self);

    for (int i = 0; i < g_activeCount; i++) {
        void* scene = GetStepScene(g_activeSteps[i]);
        if (scene == self) {
			DWORD scenState = *(DWORD*)((BYTE*)self + 0x60);
            if (scenState == 4 && scene != g_lastLoggedScene) {
				g_lastLoggedScene = scene;
				char message[256];
				sprintf_s(message, "Scene playing for step: %.100s", *(const char**)((BYTE*)g_activeSteps[i] + 0x14));
				Log(message);
                Log("test");
                break;
            }
        }
    }

	return result;
}

static bool InstallHook(DWORD slotAddress, DWORD expectedFunctionAddress, void* hookFunction, void** originalOut) {
    DWORD* vtableAddress = (DWORD*)slotAddress;
    if (*vtableAddress != expectedFunctionAddress)
        return false;
    DWORD oldProtect;
    DWORD ignored;
    bool canWrite = (VirtualProtect(vtableAddress, sizeof(DWORD), PAGE_READWRITE, &oldProtect) != 0);
    if (canWrite) {
		*originalOut = (void*)expectedFunctionAddress; // Store the original function address
        *vtableAddress = (DWORD)hookFunction;// Replace the on start function with our hook if we can write to the vtable
        VirtualProtect(vtableAddress, sizeof(DWORD), oldProtect, &ignored);
        return true;
    }
    else {
        Log("Failed to write to vtable");
    }
    return false;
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
		// variables for vtable and on start function addresses
        DWORD* vtableAddress = (DWORD*)version->onStartSlotAddress;
        DWORD onStartFunctionAddress = *vtableAddress; // Get the address of the on start function from the vtable
        char line_2[256];
		bool isMatch = (onStartFunctionAddress == version->onStartFunctionAddress);
        const char* matchingVersion = (isMatch) ? "matches" : "does not match";
        
        //logging stuff
        sprintf_s(line, "AC2CutsceneSkip.dll loaded, exe image size: %lu bytes, %s", exeSize, version->name);
        Log(line);
        sprintf_s(line_2, "On start function address %s expected value: 0x%08X, current value is: 0x%08X, at slot 0x%p", matchingVersion, version->onStartFunctionAddress, onStartFunctionAddress, vtableAddress);
        Log(line_2);
        bool installed = InstallHook(version->onStartSlotAddress,version->onStartFunctionAddress, (void*)HookedOnStart,(void**)&g_originalOnStart);
        if (installed)
            Log("OnStart hook installed");
        else
			Log("Failed to install OnStart hook");
		bool stopInstalled = InstallHook(version->onStopSlotAddress, version->onStopFunctionAddress, (void*)HookedOnStop, (void**)&g_originalOnStop);
        if (stopInstalled)
            Log("OnStop hook installed");
        else
            Log("Failed to install OnStop hook");
		bool tickInstalled = InstallHook(version->tickSlotAddress, version->tickFunctionAddress, (void*)HookedTick, (void**)&g_originalTick);
		if (tickInstalled)
			Log("Tick hook installed");
		else
			Log("Failed to install Tick hook");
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