#include "pch.h"
#include <cstdio>
#include <cstring>
#include <Xinput.h>
#pragma comment(lib, "Xinput9_1_0.lib")

// ===== Constant Variables =====
// ===== General Limits =====
const int messageSize = 256; // size of log message buffer
const int maxSteps = 64; // maximum number of active steps to track
const int maxListCount = 500; // most actors or clips a list can have

// ===== Skip Input =====
const int skipKey = 0x12; // DIK_E, temporary until the ini
const int keyDownBit = 0x80; // bit for key down in keyboard frame
const int pressWindow = 250; // 250 milliseconds for skip key press window
const int keyBoardCurrentFrameOffset = 0x21E10; // offset for current keyboard frame in input update function
const int keyBoardPreviousFrameOffset = 0x21F10; // offset for previous keyboard frame in input update function
const int padCurrentFrameOffset = 0x25; // offset for RB button this frame
const int padPreviousFrameOffset = 0x15; // offset for RB button last frame

// ===== Step & Scene Layout =====
const int nameOffset = 0x14; // offset for step name in on start and on stop functions
const int sceneHandleOffset = 0x11C; // offset for scene handle in step
const int handleValidIndex = 2; // index for checking if scene handle is valid
const int sceneStateOffset = 0x60; // offset for scene state in scene
const int scenePlayingState = 4; // state value for scene playing
const int sceneCheckpointOffset = 0x68; // offset for scene checkpoint in scene
const int sceneParentOffset = 0x8; // offset of the scene's parent object (not another scene)
const int worldOffset = 0x6C; // offset of the world pointer inside that parent object
const int actorListOffset = 0x10; // offset for actor list in scene
const int actorCountOffset = 0x16; // offset for actor count in scene
const int countMask = 0x3fff; // bitmask for actor count and clip count

// ===== Clips =====
const int clipListOffset = 0x0C; // offset for clip list in actor
const int clipCountOffset = 0x12; // offset for clip count in actor
const int clipStateOffset = 0x18; // offset for clip state in clip
const int clipStateShift = 10; // shift for clip state in clip
const int clipStateMask = 7; // mask for clip state in clip
const int firstActiveState = 1; // first active state for clip
const int lastActiveState = 5; // last active state for clip
const int clipRunningState = 2; // running state for clip
const int promptSecondState = 3; // second state for prompt clip
const int promptFlagOffset = 0x77; // offset for prompt flag in clip
const int gateFlagOffset = 0x94; // offset for gate flag in clip
const int gateBlockingBit = 0x20; // bit for gate blocking in gate flag

// ===== Game Clock =====
const int clockOffset = 0x5C0; // offset for clock in world
const int clockScaleOffset = 0x24; // offset for clock scale in clock
const int clockSecondScaleOffset = 0x28; // offset for second clock scale in clock
const int clockScaleEnableOffset = 0x3C; // offset for clock scale enable in clock
const int maxNormalScale = 10; // maximum normal scale value for clock
const float speedMultiplier = 20.0f; // 20x speed
const int maxScaleChangeLogs = 5; // maximum number of scale change logs to avoid spamming

// ===== Cover screen & World Loading =====
const int boostDelay = 600; // 600 milliseconds
const int minCoverTime = 2000; // 2 seconds
const int maxCoverTime = 30000; // 30 seconds
const int worldSettleDelay = 300; // 300 milliseconds
const int worldPendingOffset = 0x10; // offset for world pending in world state manager
const int coverStateOffset = 0x58; // offset for cover state in mission manager
const int coverStartingState = 1; // state value for cover starting
const int coverTimerOffset = 0x840; // offset for cover timer in mission manager
const int coverTransitionType = 2; // transition type for cover
const float coverDuration = 185.0f; // Duration of the cover in seconds

// ===== Skip End Rules =====
const int signalGoneDelay = 300; // 300 milliseconds
const int maxSkipTime = 180000; // 3 minutes, 700 milliseconds is test value
const int moveKeys[] = { 0x11, 0x1E, 0x1F, 0x20, 0xC8, 0xD0, 0xCB, 0xCD }; // W, A, S, D, Up, Down, Left, Right key codes
const int moveHoldDelay = 1000; // 1 second, 100 milliseconds is test value
const int stickThreshold = 12000; // threshold for how far the stick must be pushed to trigger a skip end
const int promptOpenWindow = 500; // 500 milliseconds for prompt open window
const int noProgressDelay = 6000; // 6 seconds for no progress delay
const int loadingNoProgressDelay = 20000; // 20 seconds for loading no progress delay
const int loadingRecentWindow = 1000; // 1 second for loading recent window

// ===== Mute =====
const int volumeBaseOffset = 0xE4; //offset for first volume value in the settings object
const int firstMutedLine = 1; // first volume line muted (line 0, master, is left alone)
const int lastMutedLine = 6; // last volume line muted
const int mutedLineCount = lastMutedLine - firstMutedLine + 1; // number of lines muted
const float mutedVolume = -96.0f; // silence, in db

// ===== Global Variables =====
// ===== Logging =====
static char g_logPath[MAX_PATH]; // full path of the log file

// ===== Step Tracking =====
static void* g_activeSteps[maxSteps]; // mission steps running now
static int g_stepStages[maxSteps]; // per step: 0 new, 1 scene playing, 2 scene stopped
static int g_activeCount = 0; // how many steps are tracked

// ===== Hooked Game Functions =====
typedef int(__thiscall* OnStartFunction)(void*);
static OnStartFunction g_originalOnStart = nullptr; // a mission step starts
typedef int(__thiscall* OnStopFunction)(void*);
static OnStopFunction g_originalOnStop = nullptr; // a mission step stops
typedef int(__thiscall* TickFunction)(void*);
static TickFunction g_originalTick = nullptr; // a scene's update, every frame
typedef int(__thiscall* InputUpdateFunction)(void*, int);
static InputUpdateFunction g_originalInputUpdate = nullptr; // keyboard is read
typedef int(__thiscall* PadUpdateFunction)(void*);
static PadUpdateFunction g_originalPadUpdate = nullptr; // controller is read

// ===== Game Functions We Call =====
typedef void*(*GetMissionManagerFunction)();
static GetMissionManagerFunction g_originalGetMissionManager = nullptr; // gets the manager that owns the cover
typedef void(__thiscall* ShowTransitionFunction)(void*,void*,int);
static ShowTransitionFunction g_originalShowTransition = nullptr; // shows the cover screen
typedef int(__thiscall* TransitionsResetFunction)(void*);
static TransitionsResetFunction g_originalTransitionsReset = nullptr; // first step of removing the cover screen
typedef int(*TransitionsEndFunction)();
static TransitionsEndFunction g_originalTransitionsEnd = nullptr; // second step of removing the cover screen
typedef int(__thiscall* TimerRearmFunction)(void*, float);
static TimerRearmFunction g_originalTimerRearm = nullptr; // restarts the cover timer with our duration
typedef void*(*GetCurrentWorld)();
static GetCurrentWorld g_originalGetCurrentWorld = nullptr; // gets the current world
typedef bool(__thiscall* WorldIsReadyFunction)(void*);
static WorldIsReadyFunction g_originalWorldIsReady = nullptr; // true once the world has loaded
typedef bool(__thiscall* SoundIsPlayingFunction)(void*, DWORD);
static SoundIsPlayingFunction g_originalSoundIsPlaying = nullptr; // is a voice line playing
typedef void(__thiscall* SoundStopFunction)(void*, DWORD, float);
static SoundStopFunction g_originalSoundStop = nullptr; // stops a voice line

// ===== Skip State =====
static ULONGLONG g_skipRequestedAt = 0; // time of the last skip press
static void* g_boostPending = nullptr; // scene waiting to be sped up
static void* g_boostedScene = nullptr; // scene being sped up now
static bool g_endSkip = false; // an end rule has fired
static float g_saveScale = 1.0f; // game speed before the skip
static BYTE g_saveEnable; // speed enable byte before the skip

// ===== Cover Screen & World Loading =====
static bool g_coverUp = false; // the cover is showing
static ULONGLONG g_coverWasShownAt = 0; // when it went up
static ULONGLONG g_waitStartedAt = 0; // when we started waiting to hide it
static int g_lastWorldReady = -1; // last ready result, -1 before the first check
static ULONGLONG g_worldReadyAt = 0; // when the world last became ready

// ===== End Rules =====
static ULONGLONG g_signalGoneSince = 0; // when the cutscene signal disappeared
static bool g_moveKeyHeld = false; // a movement key is down
static ULONGLONG g_movingSince = 0; // when movement started
static ULONGLONG g_promptSeenAt = 0; // when a prompt was last seen
static DWORD g_checkpoint = 0; // the scene's last checkpoint
static ULONGLONG g_progressAt = 0; // when the checkpoint last changed
static ULONGLONG g_loadingScreenAt = 0; // when loading was last seen

struct gameVersion
{
    const char* name; // which game version
	DWORD exeSize;
    DWORD onStartSlotAddress; // Hooks: table slot and original function
    DWORD onStartFunctionAddress;
	DWORD onStopSlotAddress;
	DWORD onStopFunctionAddress;
    DWORD tickSlotAddress;
    DWORD tickFunctionAddress;
	DWORD inputUpdateSlotAddress;
	DWORD inputUpdateFunctionAddress;
	DWORD padUpdateSlotAddress;
	DWORD padUpdateFunctionAddress;
    DWORD cameraClipVtableAddress; // Cutscene signal
	DWORD hideHudClipVtableAddress;
	DWORD actingClipVtableAddress;
	DWORD gotoClipVtableAddress;
	DWORD playerActorVtableAddress;
	DWORD interactGateVtableAddress; // Clips that hold a scene
	DWORD padInputGateVtableAddress;
	DWORD uiGateVtableAddress;
	DWORD zoneGateVtableAddress;
	DWORD proximityGateVtableAddress;
	DWORD focusGateVtableAddress;
	DWORD villaTriggerGateVtableAddress;
	DWORD getMissionManagerFunctionAddress; // Cover screen
	DWORD showTransitionFunctionAddress;
	DWORD transitionsResetFunctionAddress;
	DWORD transitionsEndFunctionAddress;
	DWORD timerRearmFunctionAddress;
	DWORD getCurrentWorldFunctionAddress; // World loading
    DWORD worldIsReadyFunctionAddress;
    DWORD worldStateManagerAddress;
    DWORD emptyPointerAddress;
	DWORD memoryBriefingClipVtableAddress; // Accept/Decline prompt
    DWORD volumeSettingsAddress; // Mute
    DWORD soundPlayClipVtableAddress; // Voice lines
    DWORD sendSoundEventActionVtableAddress;
    DWORD soundIsPlayingFunctionAddress;
    DWORD soundStopFunctionAddress;
	DWORD loadingConditionClipVtableAddress; // Loading check for the no progress rule
};

static const gameVersion g_gameVersions[] = {
    { "Steam", 35192832, 0x01CD0944, 0x007AD0E0, 0x01CD094C, 0x007ACEE0, 0x01CB6160, 0x005900A0, 0x01E33B5C, 0x0148C3C0, 0x01E33DC4, 0x01515D90,
    0x1CDE1C8, 0x1DE9DD8, 0x1DE1B50, 0x1DEB9E0, 0x1DD6CF8, 0x1DE4580, 0x1DD7CF0, 0x1DCBD08, 0x1CBCBB8, 0x1CC95D0, 0x1E03328, 0x1DC7A90, 
    0x4800E0, 0x487410, 0x486B60, 0x4869C0, 0x434B00, 0x0042CBC0, 0x004421A0, 0x02210B30, 0x0223DCEC, 0x01DE0068, 0x02210AB0, 0x01CC46A8, 
    0x01CC50B0, 0x0048D710, 0x0048D570, 0x01CD3A20 },
    { "Pirate", 35053568, 0x01CCF9CC, 0x007D59C0, 0x01CCF9D4, 0x007D57C0, 0x01CB5240, 0x005B9510, 0x01DA525C, 0x009C85D0, 0x01DA54CC, 0x00A52AE0, 
    0x01CDD248, 0x01E7F2C8, 0x01E77080, 0x01E80ED0, 0x01E6C288, 0x01E79AB0, 0x01E6D250, 0x01E612E0, 0x01CBBC58, 0x01CC8670, 0x01E987E0, 0x01E5D068,
    0x004AAB70, 0x004B1EA0, 0x004B15F0, 0x004B1450, 0x0045FFB0, 0x00458350, 0x0046D230, 0x02212500, 0x02214E24, 0x01E755A8, 0x02212480, 0x01CC3748, 
    0x01CC4150, 0x004B8190, 0x004B7FF0, 0x01CD2AA0 }
};

static const gameVersion* g_version = nullptr;
// ===== Comparison Helpers =====
// true if all the values equal the first one
template<typename T, typename...Args>
bool allEqual(T value, Args... args) {
	return ((args == value) && ...);
}
// true if any value equals the first one
template<typename T, typename...Args>
bool anyEqual(T value, Args... args) {
	return ((args == value) || ...);
}
// true if any value is greater than or equal to the first one
template<typename T, typename...Args>
bool anyGreaterEqual(T value, Args... args) {
	return ((args >= value) || ...);
}
// true if any value is less than or equal to the first one
template<typename T, typename...Args>
bool anyLessEqual(T value, Args... args) {
	return ((args <= value) || ...);
}
// probably wont need this but better to have it and not need it then to not have it and need it
// true if none equal the first one
template<typename T, typename...Args>
bool allNotEqual(T value, Args... args) {
    return ((args != value) && ...);
}

// ===== Logging =====
// logging function no shit
static void Log(const char* text)
{
    FILE* file = nullptr;
    fopen_s(&file, g_logPath, "a");   // "a" = add to the end of the file
    if (!file) return; // couldnt open the log
    fprintf(file, "%s\n", text);
    fclose(file);
}

// ===== Game Version =====
// picks the address row that matches the exe size
static const gameVersion* FindGameVersion(DWORD exeSize)
{
	for (const auto& version : g_gameVersions)
	{
		if (version.exeSize == exeSize)
			return &version;
	}
	return nullptr;
}
// size of the running exe, used to tell versions apart
static DWORD GetExeImageSize() {
    BYTE* baseAddress = (BYTE*)GetModuleHandleA(nullptr);  // Get handle to the current executable module
	IMAGE_DOS_HEADER* dosHeader = (IMAGE_DOS_HEADER*)baseAddress;  // Cast to IMAGE_DOS_HEADER
	IMAGE_NT_HEADERS* ntHeaders = (IMAGE_NT_HEADERS*)(baseAddress + dosHeader->e_lfanew);  // Get NT headers
	return ntHeaders->OptionalHeader.SizeOfImage;  // Return the size of the image
}

// ===== Mission Step Hooks =====
// adds a starting step to the list
static int __fastcall HookedOnStart(void* self, void* unused) {
    int result = g_originalOnStart(self); // run the game's own function first
    const char* name = *(const char**)((BYTE*)self + nameOffset);
    char message[messageSize];

    if(name == nullptr)
		Log("Step started with no name");
    else {
		sprintf_s(message, "Step started: %.100s", name);
		Log(message);
    }
	if (g_activeCount < maxSteps) { // only if there's room in the array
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
// removes a stopped step from the list
static int __fastcall HookedOnStop(void* self, void* unused) {
	int result = g_originalOnStop(self); // run the game's own function first
	const char* name = *(const char**)((BYTE*)self + nameOffset);
	char message[messageSize];
	if (name == nullptr)
		Log("Step stopped with no name");
	else {
		sprintf_s(message, "Step stopped: %.100s", name);
		Log(message);
	}
    // find the step, then move the last one into its place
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

// ===== Scene Helpers =====
// the scene a step is playing, or null
static void* GetStepScene(void* step) {
    DWORD* handle = *(DWORD**)((BYTE*)step + sceneHandleOffset);
    if (handle == nullptr) return nullptr;
    if ((int)handle[handleValidIndex] >= 0) return nullptr; // link isn't valid
    return (void*)handle[0];
}
// address of the game speed for this scene
static float* GetClockScale(void* scene) {
    BYTE* sceneFirst = *(BYTE**)((BYTE*)scene + sceneParentOffset);
    if (sceneFirst == nullptr) return nullptr;
    BYTE* sceneSecond = *(BYTE**)(sceneFirst + worldOffset);
    if (sceneSecond == nullptr) return nullptr;
    return (float*)(sceneSecond + clockOffset + clockScaleOffset);
}

// ===== Cover Screen =====
// shows the game's transition screen over the skip
static void showCover(void* scene) {
	char message[messageSize]; // message variable for logging
	// exit function if any of these are nullptr
	if (anyEqual(nullptr, g_originalGetMissionManager, g_originalShowTransition)) return;
	BYTE* manager = (BYTE*)g_originalGetMissionManager();
	if (manager == nullptr) return;
	BYTE* sceneFirst = *(BYTE**)((BYTE*)scene + sceneParentOffset);
	if (sceneFirst == nullptr) return;
	BYTE* sceneSecond = *(BYTE**)(sceneFirst + worldOffset);
	if (sceneSecond == nullptr) return;
    // call the function
	g_originalShowTransition(manager, sceneSecond, coverTransitionType);
	// get the state and timer address for logging and to rearm the timer
	DWORD managerState = *(DWORD*)(manager + coverStateOffset);
    void* timerAddress = (void*)(manager + coverTimerOffset);
    // make the cover last as long as we need
    if (managerState == coverStartingState) {
		g_originalTimerRearm(timerAddress, coverDuration);
    }
	sprintf_s(message, "Cover shown for scene: %p, manager: %p, timer: %p, state: %u", scene, manager, timerAddress, managerState);
	Log(message);
}
// removes the cover
static void hideCover() {
    char message[messageSize]; // message variable for logging
	// exit function if any of these are nullptr
    if (anyEqual(nullptr, g_originalGetMissionManager, g_originalTransitionsEnd, g_originalTransitionsReset)) return;
	// get the manager and its state, exit if the manager is nullptr or the state is 0
    BYTE* manager = (BYTE*)g_originalGetMissionManager();
	if (manager == nullptr) return;
	DWORD managerState = *(DWORD*)(manager + coverStateOffset);
    if (managerState == 0) return;
	// call the functions to remove the cover and log the result
	g_originalTransitionsReset(manager);
	g_originalTransitionsEnd();
    sprintf_s(message, "Cover hidden, manager: %p, state: %u", manager, managerState);
    Log(message);
}

// ===== World Loading =====
// true once nothing is loading
static bool IsWorldReady() {
	// exit function if any of these are nullptr
	if (anyEqual(nullptr, g_version, g_originalGetCurrentWorld, g_originalWorldIsReady)) return false;
	// check the world state manager for a pending world, if there is one then the world isn't ready
    BYTE* manager = *(BYTE**)g_version->worldStateManagerAddress;
    if (manager != nullptr) {
        DWORD pendingValue = *(DWORD*)(manager + worldPendingOffset);
        if (pendingValue != g_version->emptyPointerAddress) return false; // a load is still pending
    }
	void* world = g_originalGetCurrentWorld();
    if (world == nullptr) return true; // no world to wait for
	return g_originalWorldIsReady(world);
}

// ===== Cutscene Signal =====
// true if this scene is a cutscene, also records prompts and loading
static bool CheckSceneSignal(void* scene, bool writeLog) {
	// need a known game version
	if (g_version == nullptr) return false;
    BYTE* actors = *(BYTE**)((BYTE*)scene + actorListOffset);
	char message[messageSize*2];
	if (actors == nullptr) return false;
	int actorCount = *(WORD*)((BYTE*)scene + actorCountOffset)&countMask;
    if (actorCount == 0 || actorCount > maxListCount) return false; // empty or garbage
	//variables to track if certain actors and clips are found
	bool playerActorFound = false;
	bool cameraClipFound = false;
	bool hideHudClipFound = false;
	bool playerActingFound = false;
	bool playerGotoFound = false;
    bool actingStateTwo = false;
    bool hardVeto = false;
    bool softVeto = false;
	bool isCutscene = false;
	// loop through all actors in the scene
    for (int i = 0; i < actorCount; i++) {
        BYTE* actor = *(BYTE**)(actors + 4 * i);
		if (actor == nullptr) continue;
		DWORD actorVtable = *(DWORD*)actor;
		if (actorVtable == g_version->playerActorVtableAddress) {
			playerActorFound = true;
		}
		BYTE* clip = *(BYTE**)(actor + clipListOffset);
		int clipCount = *(WORD*)((BYTE*)actor + clipCountOffset) & countMask;
        if (clip == nullptr || clipCount == 0 || clipCount > maxListCount) continue;
        // look through this actor's clips
		for (int j = 0; j < clipCount; j++) {
			BYTE* clipEntry = *(BYTE**)(clip + 4 * j);
			if (clipEntry == nullptr) continue;
			DWORD clipVtable = *(DWORD*)clipEntry;
			DWORD clipState = *(DWORD*)(clipEntry + clipStateOffset)>> clipStateShift&clipStateMask;
            // only active clips matter
			if (clipState >= firstActiveState && clipState <= lastActiveState){
                if (clipVtable == g_version->cameraClipVtableAddress)
				    cameraClipFound = true;
				if (clipVtable == g_version->hideHudClipVtableAddress)
					hideHudClipFound = true;
				if (clipVtable == g_version->actingClipVtableAddress && actorVtable == g_version->playerActorVtableAddress)
					playerActingFound = true;
                // an Accept/Decline prompt is up
                if (clipVtable == g_version->memoryBriefingClipVtableAddress && anyEqual(clipState, clipRunningState, promptSecondState) && *(BYTE*)(clipEntry + promptFlagOffset) == 0) {
					g_promptSeenAt = GetTickCount64();
                }
                if (clipState == clipRunningState) {
                    DWORD gateBit = *(DWORD*)(clipEntry + gateFlagOffset) & gateBlockingBit;
                    if (clipVtable == g_version->actingClipVtableAddress && actorVtable == g_version->playerActorVtableAddress)
						actingStateTwo = true;
                    if (clipVtable == g_version->gotoClipVtableAddress && actorVtable == g_version->playerActorVtableAddress)
                        playerGotoFound = true;
                    // this clip is holding the scene
                    if (gateBit != 0) {
                        // waiting on the player, never skip
                        if (anyEqual(clipVtable, g_version->interactGateVtableAddress, g_version->padInputGateVtableAddress, g_version->uiGateVtableAddress)) {
                            hardVeto = true;
                        }
                        // waiting on the position, block unless the player is being moved or acted
                        if (anyEqual(clipVtable, g_version->zoneGateVtableAddress, g_version->proximityGateVtableAddress, 
                            g_version->focusGateVtableAddress, g_version->villaTriggerGateVtableAddress)) {
                            softVeto = true;
                        }
                        // waiting on loading
						if (clipVtable == g_version->loadingConditionClipVtableAddress) {
							g_loadingScreenAt = GetTickCount64();
						}
                    }
                }
                    
			}
		}
    }
    // cutscene = not blocked, and a camera clip or hidden HUD with the player acting
    bool blocked = false;
	if (hardVeto || (softVeto && !actingStateTwo && !playerGotoFound))
		blocked = true;
    if (!blocked && (cameraClipFound || (hideHudClipFound && playerActingFound)))
        isCutscene = true;
    // print everything found, for testing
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

// ===== Controller =====
// true if the left stick is pushed on any controller
static bool IsStickMoved() {
    DWORD windowProcess = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &windowProcess);
    if (windowProcess != GetCurrentProcessId()) return false; // ignore input when the game isn't in front
	for (DWORD i = 0; i < XUSER_MAX_COUNT; i++) {
		XINPUT_STATE state;
        if (XInputGetState(i, &state) != ERROR_SUCCESS) continue; // no controller in this slot
        if (anyGreaterEqual(stickThreshold, state.Gamepad.sThumbLX, state.Gamepad.sThumbLY) || anyLessEqual(-stickThreshold, state.Gamepad.sThumbLX, state.Gamepad.sThumbLY)) 
            return true;
	}
	return false;
}

// ===== Scene Tick Hook =====
static int __fastcall HookedTick(void* self, void* unused) {
    // variables
	int result = g_originalTick(self); // run the game's own update first
    int worldReady = IsWorldReady(); // 1 if the world is loaded

    // log when ready changes, and note when it became ready
    if (worldReady != g_lastWorldReady) {
        g_lastWorldReady = worldReady;
        if (worldReady == 1) {
            g_worldReadyAt = GetTickCount64();
        }
        char message[messageSize];
        sprintf_s(message, "World ready: %s", worldReady ? "true" : "false");
        Log(message);
    }

    // the skip is over but the cover is still up
    if (g_coverUp && allEqual(nullptr, g_boostPending, g_boostedScene)) {
		ULONGLONG currentTime = GetTickCount64(); // get the current time in milliseconds
		if (g_waitStartedAt == 0) { // if this is default value set it to current time
			g_waitStartedAt = currentTime;
        }
		// bools to check if the cover has been shown long enough, if the world is settled, and if we've waited too long
		bool shownLongEnough = (currentTime - g_coverWasShownAt >= minCoverTime);
        bool worldSettled = worldReady == 1 && (currentTime - g_worldReadyAt >= worldSettleDelay);
		bool waitedTooLong = (currentTime - g_waitStartedAt >= maxCoverTime);

		// hide the cover if it's been shown long enough and either the world is settled or we've waited too long
        if (shownLongEnough && (worldSettled || waitedTooLong)) {
            hideCover();
            g_coverUp = false;
			char message[messageSize];
			sprintf_s(message, "Cover wait ended after %llu milliseconds, world settled: %s", currentTime - g_waitStartedAt, worldSettled ? "true" : "false");
			Log(message);
            g_waitStartedAt = 0;
        }
    }

	// variables for the current time and formatting for logging
	SYSTEMTIME now; // clock time for log messages
    GetLocalTime(&now);
    int hour = (now.wHour % 12 == 0) ? 12 : now.wHour % 12;
    const char* ampm = (now.wHour >= 12) ? "PM" : "AM";
	char message[messageSize];

	CheckSceneSignal(self, false); // every scene is checked, to catch prompts and loading
    bool promptOpen = g_promptSeenAt != 0 && (GetTickCount64() - g_promptSeenAt) < promptOpenWindow; // seen recently enough to count as open
    // log the prompt once, not every frame
    static bool promptWasOpen = false;
    if (promptOpen != promptWasOpen) {
		promptWasOpen = promptOpen;
        if (promptOpen)
            Log("Accept/Decline prompt seen");
    }
    // find the step that owns this scene
    for (int i = 0; i < g_activeCount; i++) {
        void* scene = GetStepScene(g_activeSteps[i]);
        if (scene == self) {
			DWORD sceneState = *(DWORD*)((BYTE*)self + sceneStateOffset);
            const char* name = *(const char**)((BYTE*)g_activeSteps[i] + nameOffset);
            // game speed values for this scene
            float* scale = GetClockScale(self);
            BYTE* scaleBase = ((BYTE*)scale - clockScaleOffset);
            float* scalefloat2 = (float*)(scaleBase + clockSecondScaleOffset);
            BYTE* scaleCheck = (BYTE*)(scaleBase + clockScaleEnableOffset);

			// start a skip: fresh press, a cutscene, no other skip running, & no prompt open
            if (sceneState == scenePlayingState && g_skipRequestedAt != 0 && GetTickCount64() - g_skipRequestedAt < pressWindow && CheckSceneSignal(self, false)
                && allEqual(nullptr, g_boostPending, g_boostedScene) && !promptOpen) {
                // speed is still normal
                if (scale != nullptr && *scale > 0 && *scale < maxNormalScale) {
					showCover(self);
					g_coverWasShownAt = GetTickCount64();
                    g_coverUp = true;
                    g_waitStartedAt = 0;
                    g_boostPending = self;
					Log("Skip requested, cover shown, waiting for 600 milliseconds before applying skip");
                }
            }
            // speed up once the cover has had time to appear
            if (g_boostPending == self && GetTickCount64() - g_coverWasShownAt >= (boostDelay)) {
                g_boostPending = nullptr;
                if (sceneState == scenePlayingState && CheckSceneSignal(self, false) && scale != nullptr) {
                    g_saveScale = *scale; // remember, to restore later
                    g_saveEnable = *scaleCheck; // remember, to restore later
                    *scaleCheck = 1; // Enable the scale check
                    *scale = speedMultiplier; // Boost the scene speed to 20x
                    g_boostedScene = self;
                    // reset the end rule timers
					g_checkpoint = *(DWORD*)((BYTE*)self + sceneCheckpointOffset);
					g_progressAt = GetTickCount64();
					g_loadingScreenAt = 0;
					g_movingSince = 0;
                    g_signalGoneSince = 0;
                    g_endSkip = false;
                    sprintf_s(message, "Skip applied for step: %.100s at %02d:%02d:%02d %s, at scale %f, second scale %f, scale check %d", name, hour, now.wMinute, now.wSecond, ampm, g_saveScale, *scalefloat2, g_saveEnable);
                    Log(message);
                }
                else {
                    Log("Skip requested, but scene state changed or signal lost before applying skip");
                }
            }
            // logging: first time this scene is seen playing
            if (sceneState == scenePlayingState && g_stepStages[i] == 0) {
				char message[messageSize];
				sprintf_s(message, "Scene playing for step: %.100s at %02d:%02d:%02d %s", name, hour, now.wMinute, now.wSecond, ampm);
				Log(message);
                CheckSceneSignal(self, true);
                g_stepStages[i] = 1;
                break;
            } else if(sceneState != scenePlayingState && g_stepStages[i] == 1) { // log once when it stops
                char message[messageSize];
                sprintf_s(message, "Scene stopped for step: %.100s, at state %u at %02d:%02d:%02d %s", name, sceneState, hour, now.wMinute, now.wSecond, ampm);
                Log(message);
                g_stepStages[i] = 2;
            }
            // end rules: checked while skipping
            if (g_boostedScene == self && sceneState == scenePlayingState) {
                ULONGLONG nowTick = GetTickCount64();
				// rule 1: the cutscene signal is gone for more than 300 milliseconds
                bool signalNow = CheckSceneSignal(self, false);
                if (signalNow) {
                    g_signalGoneSince = 0;
                }
                else if (g_signalGoneSince == 0) {
                    g_signalGoneSince = nowTick;
                }
                else {
                    if (nowTick - g_signalGoneSince > signalGoneDelay) {
                        g_endSkip = true;
                        sprintf_s(message, "Signal gone for more than 300 milliseconds, ending skip for scene: %.100s at %02d:%02d:%02d %s", name, hour, now.wMinute, now.wSecond, ampm);
                        Log(message);
                    }
                }
                // rule 2: the cover has been shown for more than the maximum skip time
                if ((nowTick - g_coverWasShownAt) > maxSkipTime && !g_endSkip)
                {
					g_endSkip = true;
                    sprintf_s(message, "Time cap hit 3 minutes, ending skip for scene: %.100s at %02d:%02d:%02d %s", name, hour, now.wMinute, now.wSecond, ampm);
					Log(message);
                }
				// rule 3: the player is moving for more than 1 second
                if (!g_moveKeyHeld && !IsStickMoved()) {
                    g_movingSince = 0;
                } else if (g_movingSince == 0) {
                    g_movingSince = nowTick;
                } else if ((nowTick-g_movingSince) > moveHoldDelay && !g_endSkip) {
                    g_endSkip = true;
					sprintf_s(message, "Movement held for more than 1 second, ending skip for scene: %.100s at %02d:%02d:%02d %s", name, hour, now.wMinute, now.wSecond, ampm);
					Log(message);
                }
				// rule 4: an Accept/Decline prompt is open
                if (promptOpen && !g_endSkip) {
                    g_endSkip = true;
					sprintf_s(message, "Accept/Decline prompt open, ending skip for scene: %.100s at %02d:%02d:%02d %s", name, hour, now.wMinute, now.wSecond, ampm);
					Log(message);
                }
				// rule 5: no progress for more than the specified delay
				DWORD checkpoint = *(DWORD*)((BYTE*)self + sceneCheckpointOffset);
                if (g_checkpoint != checkpoint) {
					g_checkpoint = checkpoint;
					g_progressAt = nowTick;
                }
				bool isloading = g_loadingScreenAt != 0 && (GetTickCount64() - g_loadingScreenAt) < loadingRecentWindow;
                int progressLimit = isloading ? loadingNoProgressDelay : noProgressDelay;
				if ((nowTick - g_progressAt) > progressLimit && !g_endSkip) {
					g_endSkip = true;
					sprintf_s(message, "No progress for more than %d milliseconds, ending skip for scene: %.100s at %02d:%02d:%02d %s", progressLimit, name, hour, now.wMinute, now.wSecond, ampm);
					Log(message);
				}
				float* scale = GetClockScale(self);
				// limits the "scale changed" log to the first 5 times it happens, to avoid flooding the log
                static int times = 0;
				if (scale != nullptr) {
					float currentScale = *scale;
                    if (currentScale != speedMultiplier && times < maxScaleChangeLogs)
                    {
						sprintf_s(message, "Scale changed for step: %.100s at %02d:%02d:%02d %s, from scale %f to scale %f", name, hour, now.wMinute, now.wSecond, ampm, currentScale, speedMultiplier);
						Log(message);
						times++;
                    }
					// the game can reset the speed, so set it every frame while skipping, unless the skip is ending
                    if(!g_endSkip)
					    *scale = speedMultiplier; // Keep the scene speed boosted to 20x
				}
            }
            // end the skip: restore the speed (scene stopped or a rule fired)
            if (g_boostedScene == self && (sceneState != scenePlayingState || g_endSkip)) {
				float* scale = GetClockScale(self);
				BYTE* scaleBase = ((BYTE*)scale - clockScaleOffset);
				BYTE* scaleCheck = (BYTE*)(scaleBase + clockScaleEnableOffset);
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

// ===== Input Hooks =====
static int __fastcall HookedInputUpdate(void* self, void* unused, int a2) {
	int result = g_originalInputUpdate(self, a2);
    BYTE* keyboard = (BYTE*)self + keyBoardCurrentFrameOffset; // current frame, 256 bytes
	BYTE* previous = (BYTE*)self + keyBoardPreviousFrameOffset; // previous frame
    // pressed this frame and not last frame
    if ((keyboard[skipKey] & keyDownBit) && !(previous[skipKey] & keyDownBit)) {
        g_skipRequestedAt = GetTickCount64();
        Log("Skip key pressed");
    }
	// note whether any of the movement keys are being held, for ending the skip if the player is moving
    g_moveKeyHeld = false;
    for (const auto& key : moveKeys) {
        if (keyboard[key] & keyDownBit) {
			g_moveKeyHeld = true;
			break;
        }
    }
    return result;
}

static int __fastcall HookedPadUpdate(void* self, void* unused) {
	int result = g_originalPadUpdate(self);
	BYTE* pad = (BYTE*)self + padCurrentFrameOffset; // current frame, 1 byte
	BYTE* previous = (BYTE*)self + padPreviousFrameOffset; // previous frame
    // RB pressed this frame and not last frame
	if (*pad != 0 && *previous == 0) {
        g_skipRequestedAt = GetTickCount64();
		Log("Skip button pressed");
	}
	return result;
}

// ===== Hook Installer =====
// swaps one entry in a game function table for ours
static bool InstallHook(DWORD slotAddress, DWORD expectedFunctionAddress, void* hookFunction, void** originalOut) {
    DWORD* vtableAddress = (DWORD*)slotAddress;
    if (*vtableAddress != expectedFunctionAddress) return false; // not what we expected, leave it alone
    DWORD oldProtect;
    DWORD ignored;
    bool canWrite = (VirtualProtect(vtableAddress, sizeof(DWORD), PAGE_READWRITE, &oldProtect) != 0); // the table is read-only, so unlock it
    if (canWrite) {
		*originalOut = (void*)expectedFunctionAddress; // Store the original function address
        *vtableAddress = (DWORD)hookFunction;// point the entry at our hook
        VirtualProtect(vtableAddress, sizeof(DWORD), oldProtect, &ignored); // lock it again
        return true;
    }
    else {
        Log("Failed to write to vtable");
    }
    return false;
}

// ===== Startup =====
// finds the game version, loads addresses, installs hooks
static DWORD WINAPI StartupThread(LPVOID lpParam)
{
	// variables for logging
    char line[messageSize];
    char header[messageSize];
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
        char line_2[messageSize];
		bool isMatch = (onStartFunctionAddress == version->onStartFunctionAddress);
        const char* matchingVersion = (isMatch) ? "matches" : "does not match";
        g_version = version;
        // game functions we call directly
		g_originalGetMissionManager = (GetMissionManagerFunction)version->getMissionManagerFunctionAddress;
		g_originalShowTransition = (ShowTransitionFunction)version->showTransitionFunctionAddress;
		g_originalTransitionsReset = (TransitionsResetFunction)version->transitionsResetFunctionAddress;
		g_originalTransitionsEnd = (TransitionsEndFunction)version->transitionsEndFunctionAddress;
		g_originalTimerRearm = (TimerRearmFunction)version->timerRearmFunctionAddress;
		g_originalGetCurrentWorld = (GetCurrentWorld)version->getCurrentWorldFunctionAddress;
		g_originalWorldIsReady = (WorldIsReadyFunction)version->worldIsReadyFunctionAddress;
		g_originalSoundIsPlaying = (SoundIsPlayingFunction)version->soundIsPlayingFunctionAddress;
		g_originalSoundStop = (SoundStopFunction)version->soundStopFunctionAddress;
        
        //logging stuff
        sprintf_s(line, "AC2CutsceneSkip.dll loaded, exe image size: %lu bytes, %s", exeSize, version->name);
        Log(line);
        sprintf_s(line_2, "On start function address %s expected value: 0x%08X, current value is: 0x%08X, at slot 0x%p", matchingVersion, version->onStartFunctionAddress, onStartFunctionAddress, vtableAddress);
        Log(line_2);
        // install the five hooks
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

// ===== DLL Entry Point =====
// runs when the game loads the mod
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