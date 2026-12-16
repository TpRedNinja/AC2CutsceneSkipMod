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
typedef void*(*GetMissionManagerFunction)();
static GetMissionManagerFunction g_originalGetMissionManager = nullptr;
typedef void(__thiscall* ShowTransitionFunction)(void*,void*,int);
static ShowTransitionFunction g_originalShowTransition = nullptr;
typedef int(__thiscall* TransitionsResetFunction)(void*);
static TransitionsResetFunction g_originalTransitionsReset = nullptr;
typedef int(*TransitionsEndFunction)();
static TransitionsEndFunction g_originalTransitionsEnd = nullptr;
typedef int(__thiscall* TimerRearmFunction)(void*, float);
static TimerRearmFunction g_originalTimerRearm = nullptr;
static ULONGLONG g_skipRequestedAt = 0;   // GetTickCount64() of the last press
static ULONGLONG g_signalGoneSince = 0;
static bool g_endSkip = false;
static float g_saveScale = 1.0f;
static void* g_boostedScene = nullptr;
static void* g_boostPending = nullptr;
static BYTE g_saveEnable;
static ULONGLONG g_coverWasShownAt = 0;
static bool g_coverUp = false;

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
    DWORD cameraClipVtableAddress;
	DWORD hideHudClipVtableAddress;
	DWORD actingClipVtableAddress;
	DWORD gotoClipVtableAddress;
	DWORD playerActorVtableAddress;
	DWORD interactGateVtableAddress;
	DWORD padInputGateVtableAddress;
	DWORD uiGateVtableAddress;
	DWORD zoneGateVtableAddress;
	DWORD proximityGateVtableAddress;
	DWORD focusGateVtableAddress;
	DWORD villaTriggerGateVtableAddress;
    DWORD getMissionManagerFunctionAddress;
	DWORD showTransitionFunctionAddress;
	DWORD transitionsResetFunctionAddress;
	DWORD transitionsEndFunctionAddress;
	DWORD timerRearmFunctionAddress;
};

static const gameVersion g_gameVersions[] = {
    { "Steam", 35192832, 0x01CD0944, 0x007AD0E0, 0x01CD094C, 0x007ACEE0, 0x01CB6160, 0x005900A0, 0x01E33B5C, 0x0148C3C0, 0x01E33DC4, 0x01515D90,
    0x1CDE1C8, 0x1DE9DD8, 0x1DE1B50, 0x1DEB9E0, 0x1DD6CF8, 0x1DE4580, 0x1DD7CF0, 0x1DCBD08, 0x1CBCBB8, 0x1CC95D0, 0x1E03328, 0x1DC7A90, 
    0x4800E0, 0x487410, 0x486B60, 0x4869C0, 0x434B00 },
    { "Pirate", 35053568, 0x01CCF9CC, 0x007D59C0, 0x01CCF9D4, 0x007D57C0, 0x01CB5240, 0x005B9510, 0x01DA525C, 0x009C85D0, 0x01DA54CC, 0x00A52AE0, 
    0x01CDD248, 0x01E7F2C8, 0x01E77080, 0x01E80ED0, 0x01E6C288, 0x01E79AB0, 0x01E6D250, 0x01E612E0, 0x01CBBC58, 0x01CC8670, 0x01E987E0, 0x01E5D068,
    0x004AAB70, 0x004B1EA0, 0x004B15F0, 0x004B1450, 0x0045FFB0 }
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
	g_boostPending = nullptr; // Clear the pending boost if the step is stopped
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

static void showCover(void* scene) {
	char message[256];
	const float coverDuration = 185.0f; // Duration of the cover in seconds
	if (g_originalGetMissionManager == nullptr || g_originalShowTransition == nullptr) return;
	BYTE* manager = (BYTE*)g_originalGetMissionManager();
	if (manager == nullptr) return;
	BYTE* sceneFirst = *(BYTE**)((BYTE*)scene + 8);
	if (sceneFirst == nullptr) return;
	BYTE* sceneSecond = *(BYTE**)(sceneFirst + 0x6C);
	if (sceneSecond == nullptr) return;
	g_originalShowTransition(manager, sceneSecond, 2);
	DWORD managerState = *(DWORD*)(manager + 0x58);
    void* timerAddress = (void*)(manager + 0x840);
    if (managerState == 1) {
		g_originalTimerRearm(timerAddress, coverDuration);
    }
	sprintf_s(message, "Cover shown for scene: %p, manager: %p, timer: %p, state: %u", scene, manager, timerAddress, managerState);
	Log(message);
}

static void hideCover() {
    char message[256];
    if (g_originalGetMissionManager == nullptr || g_originalTransitionsEnd == nullptr || g_originalTransitionsReset == nullptr) return;
    BYTE* manager = (BYTE*)g_originalGetMissionManager();
	if (manager == nullptr) return;
	DWORD managerState = *(DWORD*)(manager + 0x58);
    if (managerState == 0) return;
	g_originalTransitionsReset(manager);
	g_originalTransitionsEnd();
    sprintf_s(message, "Cover hidden, manager: %p, state: %u", manager, managerState);
    Log(message);
}

static bool CheckSceneSignal(void* scene, bool writeLog) {
	if (g_version == nullptr) return false;
    BYTE* actors = *(BYTE**)((BYTE*)scene + 0x10);
	char message[512];
	if (actors == nullptr) return false;
	int actorCount = *(WORD*)((BYTE*)scene + 0x16)&0x3fff;
    if (actorCount == 0 || actorCount > 500) return false;
	bool playerActorFound = false;
	bool cameraClipFound = false;
	bool hideHudClipFound = false;
	bool playerActingFound = false;
	bool playerGotoFound = false;
    bool actingStateTwo = false;
    bool hardVeto = false;
    bool softVeto = false;
	bool isCutscene = false;
    for (int i = 0; i < actorCount; i++) {
        BYTE* actor = *(BYTE**)(actors + 4 * i);
		if (actor == nullptr) continue;
		DWORD actorVtable = *(DWORD*)actor;
		if (actorVtable == g_version->playerActorVtableAddress) {
			playerActorFound = true;
		}
		BYTE* clip = *(BYTE**)(actor + 0x0C);
		int clipCount = *(WORD*)((BYTE*)actor + 0x12) & 0x3fff;
        if (clip == nullptr || clipCount == 0 || clipCount > 500) continue;
		for (int j = 0; j < clipCount; j++) {
			BYTE* clipEntry = *(BYTE**)(clip + 4 * j);
			if (clipEntry == nullptr) continue;
			DWORD clipVtable = *(DWORD*)clipEntry;
			DWORD clipState = *(DWORD*)(clipEntry + 0x18)>>10&7;
			if (clipState >= 1 && clipState <= 5){
                if (clipVtable == g_version->cameraClipVtableAddress)
				    cameraClipFound = true;
				if (clipVtable == g_version->hideHudClipVtableAddress)
					hideHudClipFound = true;
				if (clipVtable == g_version->actingClipVtableAddress && actorVtable == g_version->playerActorVtableAddress)
					playerActingFound = true;
                if (clipState == 2) {
                    DWORD gateBit = *(DWORD*)(clipEntry + 0x94) & 0x20;
                    if (clipVtable == g_version->actingClipVtableAddress && actorVtable == g_version->playerActorVtableAddress)
						actingStateTwo = true;
                    if (clipVtable == g_version->gotoClipVtableAddress && actorVtable == g_version->playerActorVtableAddress)
                        playerGotoFound = true;
                    if (gateBit != 0) {
                        if (clipVtable == g_version->interactGateVtableAddress || clipVtable == g_version->padInputGateVtableAddress
                            || clipVtable == g_version->uiGateVtableAddress) {
                            hardVeto = true;
                        }
                        if (clipVtable == g_version->zoneGateVtableAddress || clipVtable == g_version->proximityGateVtableAddress 
                            || clipVtable == g_version->focusGateVtableAddress || clipVtable == g_version->villaTriggerGateVtableAddress) {
                            softVeto = true;
                        }

                    }
                }
                    
			}
		}
    }
    bool blocked = false;
	if (hardVeto || (softVeto && !actingStateTwo && !playerGotoFound))
		blocked = true;
    if (!blocked && (cameraClipFound || (hideHudClipFound && playerActingFound)))
        isCutscene = true;
    if (writeLog) {
        sprintf_s(message, "Scene signal: %p, %p, %d"
            "\nPlayer actor found: %s"
            "\nCamera clip found: %s"
            "\nHideHud clip found: %s"
            "\nisCutscene: %s"
            "\nblocked: %s"
            "\nhardVeto: %s"
            "\nsoftVeto: %s"
            "\nactingStateTwo: %s"
            "\nplayerGotoFound: %s"
            "\nplayerActingFound: %s",
            scene, actors, actorCount, playerActorFound ? "true" : "false", cameraClipFound ? "true" : "false", hideHudClipFound ? "true" : "false",
            isCutscene ? "true" : "false", blocked ? "true" : "false", hardVeto ? "true" : "false", softVeto ? "true" : "false", actingStateTwo ? "true" : "false",
            playerGotoFound ? "true" : "false", playerActingFound ? "true" : "false");
        Log(message);
    }
    return isCutscene;
}

static int __fastcall HookedTick(void* self, void* unused) {
	int result = g_originalTick(self);
    if (g_coverUp && g_boostedScene == nullptr && GetTickCount64() - g_coverWasShownAt >= 2000) {
        hideCover();
		g_coverUp = false;
    }
	SYSTEMTIME now;
    GetLocalTime(&now);
    int hour = (now.wHour % 12 == 0) ? 12 : now.wHour % 12;
    const char* ampm = (now.wHour >= 12) ? "PM" : "AM";
	char message[256];
    
    for (int i = 0; i < g_activeCount; i++) {
        void* scene = GetStepScene(g_activeSteps[i]);
        if (scene == self) {
			DWORD sceneState = *(DWORD*)((BYTE*)self + 0x60);
            const char* name = *(const char**)((BYTE*)g_activeSteps[i] + 0x14);
            float* scale = GetClockScale(self);
            BYTE* scaleBase = ((BYTE*)scale - 0x24);
            float* scalefloat2 = (float*)(scaleBase + 0x28);
            BYTE* scaleCheck = (BYTE*)(scaleBase + 0x3C);

            if (sceneState == 4 && g_skipRequestedAt != 0 && GetTickCount64() - g_skipRequestedAt < 250 && CheckSceneSignal(self, false)
                && g_boostPending == nullptr && g_boostedScene == nullptr) {
                if (scale != nullptr && *scale > 0 && *scale < 10) {
					showCover(self);
					g_coverWasShownAt = GetTickCount64();
                    g_coverUp = true;
                    g_boostPending = self;
					Log("Skip requested, cover shown, waiting for 600 milliseconds before applying skip");
                }
            }
            if (g_boostPending == self && GetTickCount64() - g_coverWasShownAt >= 600) {
                g_boostPending = nullptr;
                if (sceneState == 4 && CheckSceneSignal(self, false) && scale != nullptr) {
                    g_saveScale = *scale;
                    g_saveEnable = *scaleCheck;
                    *scaleCheck = 1; // Enable the scale check
                    *scale = 20.0f; // Boost the scene speed to 20x
                    g_boostedScene = self;
                    g_signalGoneSince = 0;
                    g_endSkip = false;
                    sprintf_s(message, "Skip applied for step: %.100s at %02d:%02d:%02d %s, at scale %f, second scale %f, scale check %d", name, hour, now.wMinute, now.wSecond, ampm, g_saveScale, *scalefloat2, g_saveEnable);
                    Log(message);
                }
                else {
                    Log("Skip requested, but scene state changed or signal lost before applying skip");
                }
            }
            if (sceneState == 4 && g_stepStages[i] == 0) {
				char message[256];
				sprintf_s(message, "Scene playing for step: %.100s at %02d:%02d:%02d %s", name, hour, now.wMinute, now.wSecond, ampm);
				Log(message);
                CheckSceneSignal(self, true);
                g_stepStages[i] = 1;
                break;
            } else if(sceneState != 4 && g_stepStages[i] == 1) {
                char message[256];
                sprintf_s(message, "Scene stopped for step: %.100s, at state %u at %02d:%02d:%02d %s", name, sceneState, hour, now.wMinute, now.wSecond, ampm);
                Log(message);
                g_stepStages[i] = 2;
            }
            if (g_boostedScene == self && sceneState == 4) {
                ULONGLONG nowTick = GetTickCount64();
                bool signalNow = CheckSceneSignal(self, false);
                if (signalNow) {
                    g_signalGoneSince = 0;
                }
                else if (g_signalGoneSince == 0) {
                    g_signalGoneSince = nowTick;
                }
                else {
                    if (nowTick - g_signalGoneSince > 300) {
                        g_endSkip = true;
                        sprintf_s(message, "Signal gone for more than 300 milliseconds, ending skip for scene: %.100s at %02d:%02d:%02d %s", name, hour, now.wMinute, now.wSecond, ampm);
                        Log(message);
                    }
                }
				float* scale = GetClockScale(self);
                static int times = 0;
				if (scale != nullptr) {
					float currentScale = *scale;
                    if (currentScale != 20.0f && times < 5)
                    {
						sprintf_s(message, "Scale changed for step: %.100s at %02d:%02d:%02d %s, from scale %f to scale 20.0f", name, hour, now.wMinute, now.wSecond, ampm, currentScale);
						Log(message);
						times++;
                    }
                    if(!g_endSkip)
					    *scale = 20.0f; // Keep the scene speed boosted to 20x
				}
            }
            if (g_boostedScene == self && (sceneState != 4 || g_endSkip)) {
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
                g_endSkip = false;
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
		g_originalGetMissionManager = (GetMissionManagerFunction)version->getMissionManagerFunctionAddress;
		g_originalShowTransition = (ShowTransitionFunction)version->showTransitionFunctionAddress;
		g_originalTransitionsReset = (TransitionsResetFunction)version->transitionsResetFunctionAddress;
		g_originalTransitionsEnd = (TransitionsEndFunction)version->transitionsEndFunctionAddress;
		g_originalTimerRearm = (TimerRearmFunction)version->timerRearmFunctionAddress;
        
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