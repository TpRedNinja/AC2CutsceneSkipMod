#include "pch.h"
#include <cstdio>
#include <cstring>

//global variables
static char g_logPath[MAX_PATH];
static void* g_activeSteps[16];
static int g_stepStages[16];
static int g_activeCount = 0;
typedef int(__thiscall* OnStartFunction)(void*);
static OnStartFunction g_originalOnStart = nullptr;
typedef int(__thiscall* OnStopFunction)(void*);
static OnStopFunction g_originalOnStop = nullptr;
typedef int(__thiscall* TickFunction)(void*);
static TickFunction g_originalTick = nullptr;
typedef int(__thiscall* InputUpdateFunction)(void*, int);
static InputUpdateFunction g_originalInputUpdate = nullptr;
typedef int(__thiscall* PadUpdateFunction)(void*);
static PadUpdateFunction g_originalPadUpdate = nullptr;
static ULONGLONG g_skipRequestedAt = 0;   // GetTickCount64() of the last press
static float g_saveScale = 1.0f;
static void* g_boostedScene = nullptr;
static BYTE g_saveEnable;
static BYTE g_saveIsCutscene;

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
	DWORD inputUpdateSlotAddress;
	DWORD inputUpdateFunctionAddress;
	DWORD padUpdateSlotAddress;
	DWORD padUpdateFunctionAddress;
    DWORD isCutsceneAddress;
};

static const gameVersion g_gameVersions[] = {
    { "Steam", 35192832, 0x01CD0944, 0x007AD0E0, 0x01CD094C, 0x007ACEE0, 0x01CB6160, 0x005900A0,  0x01E33B5C, 0x0148C3C0, 0x01E33DC4, 0x01515D90, 0x2213230 },
    { "Pirate", 35053568, 0x01CCF9CC, 0x007D59C0, 0x01CCF9D4, 0x007D57C0, 0x01CB5240, 0x005B9510,  0x01DA525C, 0x009C85D0, 0x01DA54CC, 0x00A52AE0, 0x2214A80 }
};

static const gameVersion* g_version = nullptr;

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
		g_stepStages[g_activeCount] = 0;  // Reset the logged state for this step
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
			g_stepStages[i] = g_stepStages[g_activeCount - 1];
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

static float* GetClockScale(void* scene) {
    BYTE* sceneFirst = *(BYTE**)((BYTE*)scene + 8);
    if (sceneFirst == nullptr) return nullptr;
    BYTE* sceneSecond = *(BYTE**)(sceneFirst + 0x6C);
    if (sceneSecond == nullptr) return nullptr;
    return (float*)(sceneSecond + 0x5C0 + 0x24);
}

static int __fastcall HookedTick(void* self, void* unused) {
	int result = g_originalTick(self);
	SYSTEMTIME now;
    GetLocalTime(&now);
    int hour = (now.wHour % 12 == 0) ? 12 : now.wHour % 12;
    const char* ampm = (now.wHour >= 12) ? "PM" : "AM";
	char message[256];
    BYTE* manager = *(BYTE**)(g_version -> isCutsceneAddress);
	BYTE isCutscene = 0;
    if (manager != nullptr) {
		isCutscene = *(BYTE*)(manager + 0x1C);
    }

    if (isCutscene != g_saveIsCutscene) {
        g_saveIsCutscene = isCutscene;
        sprintf_s(message, "isCutscene changed to %d at %02d:%02d:%02d %s", isCutscene, hour, now.wMinute, now.wSecond, ampm);
        Log(message);
    }
    
    for (int i = 0; i < g_activeCount; i++) {
        void* scene = GetStepScene(g_activeSteps[i]);
        if (scene == self) {
			DWORD sceneState = *(DWORD*)((BYTE*)self + 0x60);
            const char* name = *(const char**)((BYTE*)g_activeSteps[i] + 0x14);
            if (sceneState == 4 && g_skipRequestedAt != 0 && GetTickCount64() - g_skipRequestedAt < 250) {
				float* scale = GetClockScale(self);
				BYTE* scaleBase = ((BYTE*)scale-0x24);
                float* scalefloat2 = (float*)(scaleBase + 0x28);
				BYTE* scaleCheck = (BYTE*)(scaleBase + 0x3C);
                if (scale != nullptr && *scale > 0 && *scale < 10) {
                    g_saveScale = *scale;
					g_saveEnable = *scaleCheck;
					*scaleCheck = 1; // Enable the scale check
					*scale = 40.0f; // Boost the scene speed to 40x
					g_boostedScene = self;
					sprintf_s(message, "Skip applied for step: %.100s at %02d:%02d:%02d %s, at scale %f, second scale %f, scale check %d", name, hour, now.wMinute, now.wSecond, ampm, g_saveScale, *scalefloat2, g_saveEnable);
                    Log(message);
                }
            }
            if (sceneState == 4 && g_stepStages[i] == 0) {
				char message[256];
				sprintf_s(message, "Scene playing for step: %.100s at %02d:%02d:%02d %s", name, hour, now.wMinute, now.wSecond, ampm);
				Log(message);
                g_stepStages[i] = 1;
                break;
            } else if(sceneState != 4 && g_stepStages[i] == 1) {
                char message[256];
                sprintf_s(message, "Scene stopped for step: %.100s, at state %u at %02d:%02d:%02d %s", name, sceneState, hour, now.wMinute, now.wSecond, ampm);
                Log(message);
                g_stepStages[i] = 2;
            }
            if (g_boostedScene == self && sceneState == 4) {
				float* scale = GetClockScale(self);
                static int times = 0;
				if (scale != nullptr) {
					float currentScale = *scale;
                    if (currentScale != 40.0f && times < 5)
                    {
						sprintf_s(message, "Scale changed for step: %.100s at %02d:%02d:%02d %s, from scale %f to scale 40.0f", name, hour, now.wMinute, now.wSecond, ampm, currentScale);
						Log(message);
						times++;
                    }
					*scale = 40.0f; // Keep the scene speed boosted to 40x
				}
            }
            if (g_boostedScene == self && sceneState != 4) {
				float* scale = GetClockScale(self);
				BYTE* scaleBase = ((BYTE*)scale - 0x24);
				BYTE* scaleCheck = (BYTE*)(scaleBase + 0x3C);
                if (scale != nullptr) {
                    *scale = g_saveScale; // Restore the original scale
					*scaleCheck = g_saveEnable; // Restore the original scale check
                    sprintf_s(message, "Scale restored for step: %.100s at %02d:%02d:%02d %s, to scale %f, scaleCheck to %d", name, hour, now.wMinute, now.wSecond, ampm, g_saveScale, g_saveEnable);
                    Log(message);
                }
				g_boostedScene = nullptr;
            }
        }
    }

	return result;
}

static int __fastcall HookedInputUpdate(void* self, void* unused, int a2) {
	int result = g_originalInputUpdate(self, a2);
    BYTE* keyboard = (BYTE*)self + 0x21E10; // current frame, 256 bytes
	BYTE* previous = (BYTE*)self + 0x21F10; // previous frame
    const int skipKey = 0x12; // DIK_E, temporary until the ini
    if ((keyboard[skipKey] & 0x80) && !(previous[skipKey] & 0x80)) {
        g_skipRequestedAt = GetTickCount64();
        Log("Skip key pressed");
    }
    return result;
}

static int __fastcall HookedPadUpdate(void* self, void* unused) {
	int result = g_originalPadUpdate(self);
	BYTE* pad = (BYTE*)self + 0x25; // current frame, 1 byte
	BYTE* previous = (BYTE*)self + 0x15; // previous frame
	if (*pad != 0 && *previous == 0) {
        g_skipRequestedAt = GetTickCount64();
		Log("Skip button pressed");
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
        g_version = version;
        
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
		bool inputInstalled = InstallHook(version->inputUpdateSlotAddress, version->inputUpdateFunctionAddress, (void*)HookedInputUpdate, (void**)&g_originalInputUpdate);
		if (inputInstalled)
			Log("InputUpdate hook installed");
        else
			Log("Failed to install InputUpdate hook");
		bool padInstalled = InstallHook(version->padUpdateSlotAddress, version->padUpdateFunctionAddress, (void*)HookedPadUpdate, (void**)&g_originalPadUpdate);
		if (padInstalled)
			Log("PadUpdate hook installed");
        else
			Log("Failed to install PadUpdate hook");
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