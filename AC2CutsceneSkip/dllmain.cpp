#include "pch.h"
#include <cstdio>
#include <cstring>
#include <share.h>
#include <Xinput.h>
#pragma comment(lib, "Xinput9_1_0.lib")
#include <d3d9.h>
#include <cmath>

// ===== Constant Variables =====
// ===== General Limits =====
const int messageSize = 256; // size of log message buffer
const int maxSteps = 64; // maximum number of active steps to track
const int maxBlockedSteps = 256; // most listed steps that can be running at once
const int maxListCount = 500; // most actors or clips a list can have

// ===== Skip Input =====
const int keyDownBit = 0x80; // bit for key down in keyboard frame
const int pressWindow = 250; // 250 milliseconds for skip key press window
const int skippableWindow = 250; // how recently a skip had to be possible for the prompt to show
const int keyBoardCurrentFrameOffset = 0x21E10; // offset for current keyboard frame in input update function
const int keyBoardPreviousFrameOffset = 0x21F10; // offset for previous keyboard frame in input update function
const int padFirstButtonOffset = 0x18; // first button byte of this frame
const int padPreviousGap = 0x10; // last frame's bytes sit this far before
const int padButtonCount = 16; // number of button bytes
const int buttonNameSize = 16; // size of the button name buffer
const char* xboxButtonNames[padButtonCount] = { "A", "X", "Y", "B", "DPadDown", "DPadLeft", "DPadUp", "DPadRight", "Back", "Start", "-", "LB", "-", "RB", "LS", "RS"};
const char* psButtonNames[padButtonCount] = { "X_ps", "Square", "Triangle", "Circle", "DPadDown", "DPadLeft", "DPadUp", "DPadRight", "Share", "Options", "-", "L1", "-", 
"R1", "L3", "R3" };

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
// finding a scene's ID in the game's handle table
const int handleFlagsOffset = 0x4;
const DWORD handleIndexMask = 0xC3FFFFFF;
const int handleTableOffset = 0x8C;
const int handleChunkSize = 12;
const int handleChunkShift = 14;
const int handleSlotMask = 0x3FFF;
const int handleSlotSize = 16;
const int handleIdOffset = 12;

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
const int gotoCountOffset = 0x76; // how many characters a walk clip moves
const int gotoDoneListOffset = 0x70; // pointer to one "done" byte per character
const int gotoArrivedListOffset = 0xBC; // pointer to one "arrived" byte per character

// ===== Game Clock =====
const int clockOffset = 0x5C0; // offset for clock in world
const int clockScaleOffset = 0x24; // offset for clock scale in clock
const int clockSecondScaleOffset = 0x28; // offset for second clock scale in clock
const int clockScaleEnableOffset = 0x3C; // offset for clock scale enable in clock
const int maxNormalScale = 10; // maximum normal scale value for clock
const float speedMultiplier = 20.0f; // 20x speed
const float normalSpeed = 1.0f; // game speed is always put back to this after a skip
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
const int coverUseCountOffset = 0x888; // how many times the cover is in use, 0 = already reset
const int coverTransitionType = 2; // transition type for cover
const float coverDuration = 185.0f; // Duration of the cover in seconds

// ===== Skip End Rules =====
const int signalGoneDelay = 300; // 300 milliseconds
const int signalFreshDelay = 120; // only speed up if a cutscene was seen this recently (ms)
const int handOverDelay = 100; // quiet time before the skip moves to another scene
const int maxSkipTime = 180000; // 3 minutes, 700 milliseconds is test value
const int moveKeys[] = { 0x11, 0x1E, 0x1F, 0x20, 0xC8, 0xD0, 0xCB, 0xCD }; // W, A, S, D, Up, Down, Left, Right key codes
const int moveHoldDelay = 1000; // 1 second, 100 milliseconds is test value
const int stickThreshold = 12000; // threshold for how far the stick must be pushed to trigger a skip end
const int promptOpenWindow = 500; // 500 milliseconds for prompt open window
const int noProgressDelay = 6000; // 6 seconds for no progress delay
const int loadingNoProgressDelay = 20000; // 20 seconds for loading no progress delay
const int loadingRecentWindow = 1000; // 1 second for loading recent window
// the only scenes whose stuck walk clips we finish
const char* const unstickSceneNames[] = {
    "SQ01_M04_S04_HideSpotTuto",
    "Palazzo Encounter",
    "SQ02_M03_S02_MeetLeo",
    "SQ04_M03_S02_Scene_LaVolpeRunAway",
    "Cinematic Dante retreats inside",
    "Scene Complete 1",
    "Scene Complete 2",
    "Outro",
};

// ===== Mute =====
const int volumeBaseOffset = 0xE4; //offset for first volume value in the settings object
const int firstMutedLine = 1; // first volume line muted (line 0, master, is left alone)
const int lastMutedLine = 6; // last volume line muted
const int mutedLineCount = lastMutedLine - firstMutedLine + 1; // number of lines muted
const float mutedVolume = -96.0f; // silence, in db
const int maxVoiceClips = 128; // most clips remembered in one skip
const int soundActionOffset = 0x70; // where the sound action sits in the clip
const int soundHandleOffset = 0x7C; // where the handle pointer sits in the clip
const int soundObjectOffset = 0x84; // where the sound object sits in the clip
const float voiceFadeTime = 0.1f; // the fade when stopping

// ===== Frame Hook ====
const BYTE callOpCode = 0xE8; // the first byte of the call
const int callLength = 5; // length of the call
const int presentDeviceOffset = 0xC; // where the Direct3D device sits in the game's render device object
const float promptMargin = 0.045f; // gap from the screen edges, as a part of the screen height

// ===== Game Bug Fixes =====
const int listFixLength = 15; // bytes we replace
// the game's loop: reads the next entry, then checks if there is one
const BYTE listReadOriginal[listFixLength] = { 0x8B, 0x7C, 0xA8, 0x04, 0x83, 0xC5, 0x01, 0x3B, 0xAE, 0x0C, 0x02, 0x00, 0x00, 0x7C, 0xBE };
// fixed loop: checks first, then reads
const BYTE listReadFixed[listFixLength] = { 0x45, 0x3B, 0xAE, 0x0C, 0x02, 0x00, 0x00, 0x7D, 0x06, 0x8B, 0x3C, 0xA8, 0xEB, 0xBF, 0x90 };

// ===== Dead Audio Fix =====
// the game sometimes gives the sound engine a position that is not a number, which kills all game sound
const int setPositionLength = 7; // bytes we move out of the sound engine's set position function
const BYTE setPositionOriginal[setPositionLength] = { 0x83, 0xEC, 0x2C, 0x8B, 0x44, 0x24, 0x30 };
const int positionValueCount = 6; // position x, y, z and direction x, y, z
const DWORD floatExponentBits = 0x7F800000; // all of these set = the float is not a number or infinite
const int soundSuccess = 1; // what the sound engine returns when a call worked
const int maxBadPositionLogs = 10; // how many dropped positions get a log line
const int jumpLength = 5; // length of a jmp instruction
const BYTE jumpOpCode = 0xE9;
const BYTE nopOpCode = 0x90;

// ===== Crash Log =====
const int crashStackSlots = 128; // how many stack values are checked for code addresses
const int crashLineSize = 512; // size of one crash log line
const DWORD executePages = PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY; // memory that holds code

// ===== Selected Input Device =====
const int inputManagerInnerOffset = 0x4; // first hop from the input manager
const int deviceListOffset = 0x4; // second hop, to the device list
const int selectedDeviceOffset = 0x594; // index of the device picked in the options
const int firstDeviceTypeOffset = 0x5A0; // type of device 0
const int deviceSlotSize = 0x218; // bytes from one device to the next
const int deviceSlotCount = 8; // the most devices the list holds
const int keyboardDeviceType = 0; // keyboard and mouse, anything else is a controller

// ===== Prompt Circle =====
const int ringSegments = 96; // straight pieces that make up a full circle
const float fullTurn = 6.2831853f; // a whole circle in radians
const float quarterTurn = 1.5707963f; // used to start the arc at the top
const float ringRadius = 0.022f; // circle size, part of the screen height
const float ringThickness = 0.005f; // line width, part of the screen height
const float minRingThickness = 2.0f; // thinnest line, in pixels
const D3DCOLOR discColor = 0x8C000000; // see-through black behind the circle
const D3DCOLOR trackColor = 0x4DFFFFFF; // faint full ring
const D3DCOLOR arcColor = 0xF2FFFFFF; // bright part that fills
const DWORD shapeVertexFormat = D3DFVF_XYZRHW | D3DFVF_DIFFUSE; // points are screen pixels with a color
struct shapeVertex { // one corner of a shape
    float x;
    float y;
    float z;
    float rhw;
    D3DCOLOR color;
};

// ===== Prompt Text =====
const float textHeight = 0.024f; // letter height, part of the screen height
const char* textFontName = "Segoe UI"; // font for the prompt
const int textPadding = 2; // spare pixels around the words.
struct textPicture {
    IDirect3DTexture9* texture = nullptr;
    int width;
    int height;
};
const char* skippingWords = "Skipping"; // shown over the cover
const D3DCOLOR textColor = 0xF2FFFFFF; // color of the words
const D3DCOLOR coverTextColor = 0xFF000000; // dark words, because the cover is light
const char* holdWord = "Hold"; // shown when the skip is a hold
const char* pressWord = "Press"; // shown when it's a press
const D3DCOLOR shadowColor = 0xCC000000; // dark copy behind the words
const float shadowOffset = 2.0f; // how far the shadow sits, in pixels
const float textGap = 0.008f; // space between words and circle, part of the screen height
const int keyNameSize = 32; // size of the key name buffer
const int scanCodeMask = 0x7F; // the key number without the extended bit
const int extendedKeyBit = 0x80; // set for keys like the arrows
const int scanCodeShift = 16; // where Windows wants the key number
const LONG extendedKeyFlag = 0x01000000; // how Windows marks an extended key
const DWORD textVertexFormat = D3DFVF_XYZRHW | D3DFVF_DIFFUSE | D3DFVF_TEX1; // screen pixels, color and a picture
struct textVertex { // one corner of the words
    float x;
    float y;
    float z;
    float rhw;
    D3DCOLOR color;
    float u;
    float v;
};

// ===== Don't Skip List =====
const char* sceneNotValid[] = { "P01_M01_S02_Animus_Scene",  "P01_M01_S05_Animus_Scene", "P01_M02_S01_Hallway_Bark_Scene", 
"P01_M02_S01_Panel_Scene", "P01_M02_S02_Doors_Scene", "P01_M02_S02_Spawn_Guard", "P01_M02_S02_Wait_Scene", "P01_M02_S02_Hallway_Bark",
"P01_M02_S02_KillCoordinator_Scene", "P01_M02_S02_Ambush_Scene", "P01_M02_S03_Elevator_Scene", "P01_M02_S03_Office_Bark_Scene", "P01_M02_S03_Kill_Coordinator",
"P01_M01_SpecialCounter_AB", "P01_M02_S03_Follow_First_Stop", "P01_M04_LucyRandomBarks_AB", "P01_M02_S04_EagleVision_Scene", "P01_M02_S05_Elevator2_Scene", 
"P01_M02_S05_SpecialCounter_Scene", "P01_M02_S05_Outro_Scene", "P01_M03_S01_Credit", "P01_M04_S01_Intro_Scene", "P01_M04_S01_Talk_Scene", 
"P01_M04_S01_Kill_Coordinator_Scene", "P01_M04_S03_HallWay", "P01_M04_S02_Meeting_Scene", "P01_M04_SXX_Animus_Scene", "P01_M04_S03_ShaunOptional_Scene",
"P01_M04_S05_RebeccaOptional_Scene", "P01_M04_S07_LucyOptional_Scene", "P01_M04_S04_ShaunBark_Scene", "P01_M04_S08_LucyOptional2_Scene", 
"P01_M04_S06_RebeccaBark_Scene", "Santa Maria Novella RHP 07_LOOP", "Santa Maria Novella RHP 08_LOOP", "Santa Maria Novella RHP 09_LOOP",
"Santa Maria Novella RHP 10_LOOP", "Santa Maria Novella RHP 11_LOOP", "Santa Maria Novella RHP 12_LOOP", "Santa Maria Novella RHP 13_LOOP",
"San Marco RHP 14_LOOP", "San Marco RHP 15_LOOP", "San Marco RHP 16_LOOP", "San Marco RHP 17_LOOP", "San Marco RHP 18_LOOP", "San Marco RHP 19_LOOP",
"San Giovanni RHP 01_LOOP", "San Giovanni RHP 02_LOOP", "San Giovanni RHP 03_LOOP", "San Giovanni RHP 04_LOOP", "San Giovanni RHP 05_LOOP", "San Giovanni RHP 06_LOOP", 
"San Giovanni RHP 07_LOOP", "Pickpocket_SpawnCheck", "MissionStep_0", "ContextTuto_Gen_Fir_Feathers Body", "ContextTuto_Gen_Fir_ADB_TemplarIcon Body",
"ContextTuto_Gen_Fir_ADB_LGSIcon Body", "ContextTuto_Gen_Fir_ADB_GlyphIcon Body", "ContextTuto_Gen_Fir_ADB_GlyphAvailable Body", "ContextTuto_Gen_Fir_ADB_ActivateGlyph Body",
"AnimusDatabase Body", "BlendWater Body", "BodyCheckReminder Body", "BrokenArmor Body", "CatchbackReminder1 Body", "CatchbackReminder2 Body", "CatchbackReminder3 Body",
"CodexPhilo1st Body", "CodexPhilo4th Body", "DamagedArmor Body", "EagleVisionSecret2 Body", "GroupManip_Replacement Body", "HiddenBladePlateReminder Body", 
"HorseFight Body", "HorseSteering Body", "LeapOfFaithReminder Body", "LowLife Body", "LootReminder Body", "Notoriety_Herald Body", "Notoriety_Official Body", 
"Notoriety_Poster Body", "OOB Body", "PoisonRefill Body", "PoleSwing Body", "Rooftops Body", "SprintReminder Body", "TackleReminder Body", "ThievesUseReminder Body", 
"CourtisanUseReminder Body", "MercenariesUseReminder Body", "Vil_00_Pres_Perma", "Vil_02_Pres_Perma", "Vil_03_Pres_Perma", "Vil_04_Pres_Perma",
"Vil_05_Pres_Perma", "Vil_06_Pres_Perma", "Vil_07_Pres_Perma", "Vil_08_Pres_Perma", "Vil_00_SANCT_S02_001", "Vil_00_SANCT_S02_002", "Vil_00_SANCT_S02_003",
"Vil_00_SANCT_S02_004", "Vil_00_SANCT_S02_005", "Vil_00_SANCT_S02_006", "Vil_00_SANCT_S03", "Vil_02_ARCH_S02", "Vil_06_FEATH_S01_bis", "Vil_06_FEATH_S02",
"Villa RHP_LOOP", "BookForeverAnEver", "Wait until quit condition", "ContextTuto_Gen_Villa_Feathers Body", "ContextTuto_Gen_Villa_ADB_GlyphAvailable Body",
"Tower Near Citadel", "Torre Rognosa", "Torre Cisterna", "Small Church Tuscany", "Near Ruins", "Abbaye Monte Oliveto", "Farm No1", "Farm No2", "Farm No3",
"ContextTuto_Gen_Tos_ADB_ActivateGlyph Body", "ContextTuto_Gen_Tos_ADB_GlyphAvailable Body", "ContextTuto_Gen_Tos_ADB_GlyphIcon Body", "ContextTuto_Gen_Tos_ADB_LGSIcon Body",
"ContextTuto_Gen_Tos_ADB_TemplarIcon Body", "ContextTuto_Gen_Tos_Feathers Body", "P02_M01_S01_Animus_Room", "P02_M02_S01_RebeccaOptional_Scene", "P02_M03_S02_Shaun_Noglyph",
"P02_M04_S01_Training_Room_Intro_Scene", "P02_M04_S02_Sensors_Scene", "P02_M04_S02_Bleeding_Guard_Scene", "P02_M04_S02_Bleeding_Bird_Scene", "P02_M04_S02_Bleeding_Thief_Scene", 
"P02_M04_S02_Bleeding_Horse_Scene", "P02_M04_S02_Bleeding_Archer_Scene", "P02_M04_S02_Bleeding_Courtesan_Scene", "P02_M04_S02_Bleeding_Fight_Scene", 
"P02_M04_ShawnAndRebecca_Idle", "P02_M04_S03_Training_Room_Outro_Scene", "P02_M05_S01_Flashbacks_Scene", "P02_M02_S03_Outro_Scene", "ContextTuto_Gen_Ven_ADB_ActivateGlyph Body", "ContextTuto_Gen_Ven_ADB_GlyphAvailable Body",
"ContextTuto_Gen_Ven_ADB_GlyphIcon Body", "ContextTuto_Gen_Ven_ADB_LGSIcon Body", "ContextTuto_Gen_Ven_ADB_TemplarIcon Body", "ContextTuto_Gen_Ven_Feathers Body",
"CommercialDestrict_RHP01", "CommercialDestrict_RHP02", "CommercialDestrict_RHP03_SMGloriosa", "CommercialDestrict_RHP04", "CommercialDestrict_RHP05",
"P02_M06_S02_Animus_Scene", "P02_M06_S03_AnimusRoom_Lucy", "CommercialDestrict_RHP01_LOOP", "CommercialDestrict_RHP02_LOOP", "CommercialDestrict_RHP03_SMGloriosa_LOOP",
"CommercialDestrict_RHP04_LOOP", "CommercialDestrict_RHP05_LOOP", "CulturalDestrict_RHP01_LOOP", "CulturalDestrict_RHP02_SMVisitazione_LOOP", "CulturalDestrict_RHP03_LOOP",
"CulturalDestrict_RHP04_LOOP", "CulturalDestrict_RHP05_SMCarmini_LOOP", "MilitaryDestrict_RHP07_LOOP ", "MilitaryDestrict_RHP07_LOOP",
"AdministrativeDestrict_RHP01_SanMarco_LOOP", "AdministrativeDestrict_RHP02_LOOP", "AdministrativeDestrict_RHP03_SanStephano_LOOP", "Abey_LOOP ", "Tour Forli_LOOP ", 
"LightHouse Docks_LOOP", "Church OnHill_LOOP", "Tower Forest_LOOP ", "Tower NearMountain_LOOP ", "Church NearMountain_LOOP ", "Tower FlowedVillage_LOOP ", 
"Tower MainVillage_LOOP ", "DLC special missions Body", "SwimReminder Body", "BoatReminder2 Body", "BoatReminder1 Body", "ContextTuto_Gen_Wet_Feathers Body", 
"ContextTuto_Gen_Wet_ADB_TemplarIcon Body", "ContextTuto_Gen_Wet_ADB_LGSIcon Body", "ContextTuto_Gen_Wet_ADB_GlyphIcon Body", "ContextTuto_Gen_Wet_ADB_GlyphAvailable Body", 
"ContextTuto_Gen_Wet_ADB_ActivateGlyph Body", "ContextTuto_Villa_AuditoreCrypt_1 Body", "ContextTuto_Gen_Villa_ADB_TemplarIcon Body", "ContextTuto_Gen_Villa_ADB_LGSIcon Body",
"ContextTuto_Gen_Villa_ADB_GlyphIcon Body", "ContextTuto_Gen_Villa_ADB_ActivateGlyph Body", "Tower Near Citadel_LOOP", "Torre Rognosa_LOOP", "Torre Cisterna_LOOP",
"Small Church Tuscany_LOOP", "Near Ruins_LOOP", "Abbaye Monte Oliveto_LOOP", "Farm No1_LOOP", "Farm No2_LOOP", "Farm No3_LOOP", "MilitaryDestrict_RHP01_STGiovani_LOOP ", 
"MilitaryDestrict_RHP02_Arsenal_LOOP ", "MilitaryDestrict_RHP03_LOOP ", "MilitaryDestrict_RHP04_Castello_LOOP ", "MilitaryDestrict_RHP05_SanZaccaria_LOOP",
"MilitaryDestrict_RHP06_LOOP ", "MilitaryDestrict_RHP08", "Oltrarno RHP 28_LOOP", "Oltrarno RHP 27_LOOP", "Oltrarno RHP 26_LOOP", "Oltrarno RHP 25_LOOP", "Oltrarno RHP 24_LOOP",
"Oltrarno RHP 21_LOOP", "Oltrarno RHP 20_LOOP", "MilitaryDestrict_RHP08_LOOP ", "IndustrialDestrict_RHP01_LOOP", "IndustrialDestrict_RHP02_SanGiobbe", 
"IndustrialDestrict_RHP03", "IndustrialDestrict_RHP04", "IndustrialDestrict_RHP05", "IndustrialDestrict_RHP06", "P03_M01_S01_Intro_Scene", "P03_M01_S07_Vidic_Scene",
"P03_M01_S08_Fucked_Scene"}; // step names that are never skipped, if theirs nothing in there then its for testing
const DWORD sceneIdNotValid[] = { 955820763, 2359603378, 2359603379, 504247459, 2359603386, 2359603388, 2359603387, 2359603385, 2359603364, 2359603365, 2359603368, 2359603371, 
2359603372, 2359603307, 2575080576, 2359603311, 2359603286, 2359603283, 2359603279, 2359603317, 2359603280, 2359603314, 2359603315, 2359603316, 2359603287, 1551859389, 
2359603288, 2215515892 }; // scene IDs that are never skipped

// ===== Global Variables =====
// ===== Logging =====
static char g_logPath[MAX_PATH]; // full path of the log file

// ===== Step Tracking =====
static void* g_activeSteps[maxSteps]; // mission steps running now
static int g_stepStages[maxSteps]; // per step: 0 new, 1 scene playing, 2 scene stopped
static int g_activeCount = 0; // how many steps are tracked
static void* g_blockedSteps[maxBlockedSteps]; // running steps that are on the don't skip list
static int g_blockedCount = 0; // how many blocked steps there are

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
typedef int(__thiscall* PresentFunction)(void*, int, int, int, int);
static PresentFunction g_originalPresent = nullptr;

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
static bool g_canUnstick = false; // this skip started on a scene with a stuck walk
static float g_saveScale = 1.0f; // game speed before the skip
static BYTE g_saveEnable; // speed enable byte before the skip
static float* g_boostedClock = nullptr; // the clock we sped up
static ULONGLONG g_skippableAt = 0; // last time a scene could be skipped

// ===== Cover Screen & World Loading =====
static bool g_coverUp = false; // the cover is showing
static ULONGLONG g_coverWasShownAt = 0; // when it went up
static ULONGLONG g_waitStartedAt = 0; // when we started waiting to hide it
static int g_lastWorldReady = -1; // last ready result, -1 before the first check
static ULONGLONG g_worldReadyAt = 0; // when the world last became ready
static textPicture g_skippingText; // the "Skipping" picture, made once
static textPicture g_hintWordText; // Hold or Press
static textPicture g_keyNameText; // the key
static textPicture g_padNameText; // the button

// ===== End Rules =====
static ULONGLONG g_lastSignalAt = 0; // when the followed scene last showed a cutscene
static bool g_moveKeyHeld = false; // a movement key is down
static ULONGLONG g_movingSince = 0; // when movement started
static ULONGLONG g_promptSeenAt = 0; // when a prompt was last seen
static DWORD g_checkpoint = 0; // the scene's last checkpoint
static ULONGLONG g_progressAt = 0; // when the checkpoint last changed
static ULONGLONG g_loadingScreenAt = 0; // when loading was last seen
static void* g_stuckScene = nullptr; // scene whose skip gave up, not offered again

// ===== Mute =====
static float g_savedVolumes[mutedLineCount]; // volumes from before the skip
static bool g_isMuted = false; // the game is muted right now
static BYTE* g_voiceClips[maxVoiceClips]; // voice clips seen during the skip
static int g_voiceClipCount = 0; // how many are stored

// ===== Settings =====
static char g_iniPath[MAX_PATH]; // full path of the ini file
static int g_skipKey; // keyboard skip key code, read from the ini
static int g_padCurrentFrameOffset; // skip button byte this frame, 0 = no button
static int g_padPreviousFrameOffset; // skip button byte last frame
static bool g_holdToSkip; // true = hold, false = press
static int g_holdTime; // hold length in milliseconds
static ULONGLONG g_keyHoldStartedAt; // when the key went down, 0 = up
static ULONGLONG g_padHoldStartedAt; // same for the button
static bool g_keyHoldFired; // this key hold already skipped
static bool g_padHoldFired; // same for button
static void* g_holdingPad; // the pad object doing the holding
static const char* g_padButtonName = ""; // button name to show

// ===== Crash Log State =====
static LPTOP_LEVEL_EXCEPTION_FILTER g_previousCrashFilter = nullptr; // the handler that was there before ours
static volatile LONG g_crashLogged = 0; // 1 once a crash has been written, so it's only written once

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
    DWORD presentCallAddress;
    DWORD presentFunctionAddress;
    DWORD inputManagerAddress; // pointer to the game's input manager
    DWORD handleManagerAddress; // the game's table of object IDs
    DWORD listReadAddress; // the list loop that reads one past the end
    DWORD setPositionAddress; // Dead audio fix: the sound engine's set position function
};

static const gameVersion g_gameVersions[] = {
    { "Steam", 35192832, 0x01CD0944, 0x007AD0E0, 0x01CD094C, 0x007ACEE0, 0x01CB6160, 0x005900A0, 0x01E33B5C, 0x0148C3C0, 0x01E33DC4, 0x01515D90,
    0x1CDE1C8, 0x1DE9DD8, 0x1DE1B50, 0x1DEB9E0, 0x1DD6CF8, 0x1DE4580, 0x1DD7CF0, 0x1DCBD08, 0x1CBCBB8, 0x1CC95D0, 0x1E03328, 0x1DC7A90, 
    0x4800E0, 0x487410, 0x486B60, 0x4869C0, 0x434B00, 0x0042CBC0, 0x004421A0, 0x02210B30, 0x0223DCEC, 0x01DE0068, 0x02210AB0, 0x01CC46A8, 
    0x01CC50B0, 0x0048D710, 0x0048D570, 0x01CD3A20, 0x015D4E5B, 0x015D8430, 0x0223DBC0, 0x0223DD00, 0x01814BC4, 0x0170BFF0 },
    { "Pirate", 35053568, 0x01CCF9CC, 0x007D59C0, 0x01CCF9D4, 0x007D57C0, 0x01CB5240, 0x005B9510, 0x01DA525C, 0x009C85D0, 0x01DA54CC, 0x00A52AE0, 
    0x01CDD248, 0x01E7F2C8, 0x01E77080, 0x01E80ED0, 0x01E6C288, 0x01E79AB0, 0x01E6D250, 0x01E612E0, 0x01CBBC58, 0x01CC8670, 0x01E987E0, 0x01E5D068,
    0x004AAB70, 0x004B1EA0, 0x004B15F0, 0x004B1450, 0x0045FFB0, 0x00458350, 0x0046D230, 0x02212500, 0x02214E24, 0x01E755A8, 0x02212480, 0x01CC3748, 
    0x01CC4150, 0x004B8190, 0x004B7FF0, 0x01CD2AA0, 0x00B0823B, 0x00B0B810, 0x02214D00, 0x02214E38, 0x01AAD5A4, 0x00C44AF0 }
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
    FILE* file = _fsopen(g_logPath, "a", _SH_DENYNO);   // "a" = add to the end of the file
    if (!file) return; // couldn't open the log
    fprintf(file, "%s\n", text);
    fclose(file);
}

// ===== Crash Log =====
// writes a line with plain Windows calls, safer than Log when the game's memory may be damaged
static void CrashLine(HANDLE file, const char* text) {
    DWORD written = 0;
    WriteFile(file, text, (DWORD)strlen(text), &written, nullptr);
    WriteFile(file, "\r\n", 2, &written, nullptr);
}
// the file name part of a path
static const char* FileName(const char* path) {
    const char* slash = strrchr(path, '\\');
    return slash ? slash + 1 : path;
}
// turns an address into "module+0xoffset", false if it isn't inside a module
static bool DescribeAddress(DWORD address, char* out, int size, bool codeOnly) {
    MEMORY_BASIC_INFORMATION info;
    if (VirtualQuery((void*)address, &info, sizeof(info)) == 0) return false;
    if (info.State != MEM_COMMIT || info.Type != MEM_IMAGE) return false;
    if (codeOnly && (info.Protect & executePages) == 0) return false;
    char path[MAX_PATH];
    if (GetModuleFileNameA((HMODULE)info.AllocationBase, path, MAX_PATH) == 0) return false;
    sprintf_s(out, size, "%s+0x%X", FileName(path), address - (DWORD)info.AllocationBase);
    return true;
}
// lists the loaded modules that don't come from the Windows folder
static void LogModules(HANDLE file) {
    char windowsFolder[MAX_PATH];
    UINT windowsLength = GetWindowsDirectoryA(windowsFolder, MAX_PATH);
    char line[crashLineSize];
    char path[MAX_PATH];
    BYTE* address = nullptr;
    void* lastBase = nullptr;
    MEMORY_BASIC_INFORMATION info;
    CrashLine(file, "    Loaded modules (outside the Windows folder):");
    // walk the whole address space, one region at a time
    while (VirtualQuery(address, &info, sizeof(info)) != 0) {
        if (info.State == MEM_COMMIT && info.Type == MEM_IMAGE && info.AllocationBase != lastBase) {
            lastBase = info.AllocationBase;
            if (GetModuleFileNameA((HMODULE)info.AllocationBase, path, MAX_PATH) != 0 && _strnicmp(path, windowsFolder, windowsLength) != 0) {
                sprintf_s(line, "      %08X  %s", (DWORD)info.AllocationBase, path);
                CrashLine(file, line);
            }
        }
        BYTE* next = (BYTE*)info.BaseAddress + info.RegionSize;
        if (next <= address) break; // reached the end
        address = next;
    }
}
// runs when nothing else handled a crash, writes what happened to the log
static LONG WINAPI CrashFilter(EXCEPTION_POINTERS* exception) {
    if (InterlockedExchange(&g_crashLogged, 1) != 0) return EXCEPTION_CONTINUE_SEARCH; // already written
    HANDLE file = CreateFileA(g_logPath, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file != INVALID_HANDLE_VALUE) {
        EXCEPTION_RECORD* record = exception->ExceptionRecord;
        CONTEXT* context = exception->ContextRecord;
        char line[crashLineSize];
        char place[crashLineSize / 2];
        DWORD address = (DWORD)record->ExceptionAddress;
        SYSTEMTIME now;
        GetLocalTime(&now);
        if (!DescribeAddress(address, place, sizeof(place), false)) strcpy_s(place, "not inside a module");
        sprintf_s(line, "!!! CRASH at %02d:%02d:%02d: code 0x%08X at %08X %s", now.wHour, now.wMinute, now.wSecond, record->ExceptionCode, address, place);
        CrashLine(file, line);
        // for an access violation, say what memory it tried to use
        if (record->ExceptionCode == EXCEPTION_ACCESS_VIOLATION && record->NumberParameters >= 2) {
            ULONG_PTR kind = record->ExceptionInformation[0];
            const char* action = (kind == 0) ? "reading" : (kind == 1) ? "writing" : "executing";
            sprintf_s(line, "    %s address 0x%08X", action, (DWORD)record->ExceptionInformation[1]);
            CrashLine(file, line);
        }
        sprintf_s(line, "    EAX=%08X EBX=%08X ECX=%08X EDX=%08X ESI=%08X EDI=%08X EBP=%08X ESP=%08X",
            context->Eax, context->Ebx, context->Ecx, context->Edx, context->Esi, context->Edi, context->Ebp, context->Esp);
        CrashLine(file, line);
        // values on the stack that point into code are likely the callers
        CrashLine(file, "    Code addresses on the stack (possible callers):");
        DWORD* stack = (DWORD*)context->Esp;
        for (int i = 0; i < crashStackSlots; i++) {
            DWORD value = 0;
            SIZE_T read = 0;
            // stops instead of crashing again if the stack can't be read
            if (!ReadProcessMemory(GetCurrentProcess(), stack + i, &value, sizeof(value), &read)) break;
            if (!DescribeAddress(value, place, sizeof(place), true)) continue;
            sprintf_s(line, "      [ESP+%03X] %08X %s", i * 4, value, place);
            CrashLine(file, line);
        }
        LogModules(file);
        CloseHandle(file);
    }
    // let whoever was there before us have it too
    if (g_previousCrashFilter != nullptr) return g_previousCrashFilter(exception);
    return EXCEPTION_CONTINUE_SEARCH;
}
// puts our crash handler on top, keeping the one that was there
static void InstallCrashLogger() {
    LPTOP_LEVEL_EXCEPTION_FILTER previous = SetUnhandledExceptionFilter(CrashFilter);
    if (previous != CrashFilter) g_previousCrashFilter = previous;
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
// true if this step name is on the not valid list
static bool IsSceneNotValid(const char* name) {
    if (name == nullptr) return false;
    for (const auto& sceneName : sceneNotValid) {
        if (strcmp(sceneName, name) == 0) return true;
    }
    return false;
}
// true if this scene ID is on the don't skip list
static bool IsSceneIdNotValid(DWORD id) {
    if (id == 0) return false;
    for (const auto& sceneId : sceneIdNotValid) {
        if (id == sceneId) return true;
    }
    return false;
}
// adds a starting step to the list
static int __fastcall HookedOnStart(void* self, void* unused) {
    int result = g_originalOnStart(self); // run the game's own function first
    const char* name = *(const char**)((BYTE*)self + nameOffset);
    if (IsSceneNotValid(name)) { // on the list, so don't log or track it
        if (g_blockedCount < maxBlockedSteps) {
            g_blockedSteps[g_blockedCount] = self;
            g_blockedCount++;
        } else {
            Log("Blocked steps array is full");
        }
        return result; 
    } 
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
    if (IsSceneNotValid(name)) { // on the list, forget it and skip the logging
        for (int i = 0; i < g_blockedCount; i++) {
            if (g_blockedSteps[i] == self) {
                g_blockedSteps[i] = g_blockedSteps[g_blockedCount - 1];
                g_blockedCount--;
                break;
            }
        }
        return result; 
    } 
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
// the scene's permanent ID, or 0 if it can't be read
static DWORD GetSceneId(void* scene) {
    if (g_version == nullptr) return 0;
    BYTE* object = *(BYTE**)((BYTE*)scene + sceneParentOffset);
    if (object == nullptr) return 0;
    DWORD flags = *(DWORD*)(object + handleFlagsOffset) & handleIndexMask;
    if (flags == 0) return 0;
    DWORD index = flags - 1;
    BYTE* chunks = *(BYTE**)(g_version->handleManagerAddress + handleTableOffset);
    if (chunks == nullptr) return 0;
    BYTE* base = *(BYTE**)(chunks + (handleChunkSize * (index >> handleChunkShift)));
    if (base == nullptr) return 0;
    return *(DWORD*)(base + (handleSlotSize * (index & handleSlotMask)) + handleIdOffset);
}
// puts the sped up clock back to normal
static void RestoreClock() {
    if (g_boostedClock == nullptr) return;
    if (g_saveScale > normalSpeed) g_saveScale = normalSpeed;
    *g_boostedClock = g_saveScale;
    BYTE* enable = ((BYTE*)g_boostedClock - clockScaleOffset) + clockScaleEnableOffset;
    *enable = g_saveEnable;
    g_boostedClock = nullptr;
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
    int useCount = *(int*)(manager + coverUseCountOffset);
    if (useCount <= 0) return; // the game already reset the cover, resetting it twice crashes the next skip
	// call the functions to remove the cover and log the result
	g_originalTransitionsReset(manager);
	g_originalTransitionsEnd();
    sprintf_s(message, "Cover hidden, manager: %p, state: %u", manager, managerState);
    Log(message);
}

// ===== Mute =====
// saves the volumes, then silences them
static void MuteGame() {
    if (g_version == nullptr || g_isMuted) return; // don't mute the game if it's already muted
    // get settings object
	BYTE* settings = *(BYTE**)g_version->volumeSettingsAddress;
	if (settings == nullptr) return; // didn't get the right object so leave so we don't crash
    // save each original volume value and write a new volume
    for (int line = firstMutedLine; line <= lastMutedLine; line++) {
        float* volume = (float*)(settings + volumeBaseOffset + (4*line));
        g_savedVolumes[line - firstMutedLine] = *volume;
        *volume = mutedVolume;
    }
    g_isMuted = true;
	Log("Game muted");
}
// puts the saved volumes back
static void UnmuteGame() {
    if (!g_isMuted) return; // the game isn't muted so don't try and unmute
    // get settings object
    BYTE* settings = *(BYTE**)g_version->volumeSettingsAddress;
    if (settings == nullptr) return; // didn't get the right object so leave so we don't crash
    // restore the original volume value
    for (int line = firstMutedLine; line <= lastMutedLine; line++) {
        float* volume = (float*)(settings + volumeBaseOffset + (4 * line));
        *volume = g_savedVolumes[line - firstMutedLine];
    }
    g_isMuted = false;
    Log("Game unmuted");
}
// remembers each voice clip that played during a skip.
static void RememberVoiceClips(BYTE* clip) {
    // check if any saved clips equals the passed clip
    for (int i = 0; i < g_voiceClipCount; i++) {
        if (g_voiceClips[i] == clip) return; // we already stored this clip so nothing to do
    }
    if (g_voiceClipCount >= maxVoiceClips) return; // we have reached the limit of the amount we can store
    g_voiceClips[g_voiceClipCount] = clip;
    g_voiceClipCount++;
    char message[messageSize];
    sprintf_s(message, "Voice clip remembered: %p, total %d", clip, g_voiceClipCount);
    Log(message);
}
// stops voice clips
static void StopVoiceClips() {
    char message[messageSize];
    if (anyEqual(nullptr, g_version, g_originalSoundIsPlaying, g_originalSoundStop)) return;
    int stopped = 0;
    for (int i = 0; i < g_voiceClipCount; i++) {
        BYTE* clip = g_voiceClips[i];
        DWORD clipVtable = *(DWORD*)clip;
        if (clipVtable != g_version->soundPlayClipVtableAddress) continue;
        DWORD actionVtable = *(DWORD*)(clip + soundActionOffset);
        if (actionVtable != g_version->sendSoundEventActionVtableAddress) continue;
        DWORD* handle = *(DWORD**)(clip + soundHandleOffset);
        if (handle == nullptr) continue;
        if ((DWORD)handle == g_version->emptyPointerAddress) continue;
        if ((int)handle[handleValidIndex] >= 0) continue;
        DWORD sound = handle[0];
        void* soundObject = (clip + soundObjectOffset);
        if (g_originalSoundIsPlaying(soundObject, sound)) {
            g_originalSoundStop(soundObject, sound, voiceFadeTime);
            stopped++;
        }
    }
    sprintf_s(message, "Stopped %d of %d voice clips", stopped, g_voiceClipCount);
    Log(message);
    g_voiceClipCount = 0;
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
                if (clipVtable == g_version->memoryBriefingClipVtableAddress && anyEqual(clipState, clipRunningState, promptSecondState) && *(BYTE*)(clipEntry + promptFlagOffset) == 0)
					g_promptSeenAt = GetTickCount64();
                // remember the voice clips
                if (g_isMuted && clipVtable == g_version->soundPlayClipVtableAddress)
                    RememberVoiceClips(clipEntry);
                if (clipState == clipRunningState) {
                    if (clipVtable == g_version->actingClipVtableAddress && actorVtable == g_version->playerActorVtableAddress)
						actingStateTwo = true;
                    if (clipVtable == g_version->gotoClipVtableAddress && actorVtable == g_version->playerActorVtableAddress)
                        playerGotoFound = true;
                    bool isGateClip = anyEqual(clipVtable, g_version->interactGateVtableAddress,
                        g_version->padInputGateVtableAddress, g_version->uiGateVtableAddress, g_version->zoneGateVtableAddress,
                        g_version->proximityGateVtableAddress, g_version->focusGateVtableAddress, g_version->villaTriggerGateVtableAddress,
                        g_version->loadingConditionClipVtableAddress);
                    if (isGateClip) {
                        DWORD gateBit = *(DWORD*)(clipEntry + gateFlagOffset) & gateBlockingBit;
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
// true if this scene is on the unstick list
static bool IsUnstickScene(const char* name) {
    if (name == nullptr) return false;
    for (const char* sceneName : unstickSceneNames) {
        if (strcmp(sceneName, name) == 0) return true;
    }
    return false;
}
// marks stuck characters as arrived so their walk clips can finish
static void UnStickWalkClips(void* scene) {
    if (anyEqual(nullptr, g_version, scene)) return;
    BYTE* actors = *(BYTE**)((BYTE*)scene + actorListOffset);
    if (actors == nullptr) return;
    int actorCount = *(WORD*)((BYTE*)scene + actorCountOffset)& countMask;
    if (actorCount > maxListCount) return;
    char message[messageSize];
    // Actor loop
    for (int i = 0; i < actorCount; i++) {
        BYTE* actor = *(BYTE**)(actors + (4 * i));
        if (actor == nullptr) continue;
        BYTE* clips = *(BYTE**)(actor + clipListOffset);
        int clipCount = *(WORD*)(actor + clipCountOffset) & countMask;
        if (clips == nullptr || clipCount > maxListCount) continue;
        // Clip loop
        for (int j = 0; j < clipCount; j++) {
            BYTE* clip = *(BYTE**)(clips + (4 * j));
            if (clip == nullptr) continue;
            if (*(DWORD*)clip != g_version->gotoClipVtableAddress) continue;
            DWORD clipState = *(DWORD*)(clip + clipStateOffset) >> clipStateShift & clipStateMask;
            if (clipState != clipRunningState) continue;
            BYTE* done = *(BYTE**)(clip + gotoDoneListOffset);
            BYTE* arrived = *(BYTE**)(clip + gotoArrivedListOffset);
            int walkers = *(WORD*)(clip + gotoCountOffset) & countMask;
            if (done == nullptr || walkers > maxListCount) continue;
            int marked = 0;
            // Character loop
            for (int k = 0; k < walkers; k++) {
                if (done[k] != 0) continue;
                if (arrived != nullptr) {
                    arrived[k] = 1;
                }
                done[k] = 1;
                marked++;
            }
            if (marked > 0) {
                sprintf_s(message, "Unstuck walk clip %p, marked %d characters as arrived", clip, marked);
                Log(message);
            }
        }
    }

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
// true if the player picked a controller in the options
static bool IsControllerSelected() {
    if (g_version == nullptr) return false;
    BYTE* inputManager = *(BYTE**)(g_version->inputManagerAddress);
    if (inputManager == nullptr) return false;
    BYTE* inner = *(BYTE**)(inputManager + inputManagerInnerOffset);
    if (inner == nullptr) return false;
    BYTE* deviceList = *(BYTE**)(inner + deviceListOffset);
    if (deviceList == nullptr) return false;
    int index = *(int*)(deviceList + selectedDeviceOffset);
    if (index < 0 || index >= deviceSlotCount) return false;
    int type = *(int*)(deviceList + firstDeviceTypeOffset + (deviceSlotSize * index));
    return type != keyboardDeviceType;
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
            StopVoiceClips();
            UnmuteGame();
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
    DWORD sceneState = *(DWORD*)((BYTE*)self + sceneStateOffset);
    const char* name = "no step"; // stays like this for scenes no step owns
    bool isBlocked = false; // this scene belongs to a step on the don't skip list
    for (int i = 0; i < g_blockedCount; i++) {
        if (GetStepScene(g_blockedSteps[i]) == self) {
            isBlocked = true;
            break;
        }
    }
    if (IsSceneIdNotValid(GetSceneId(self))) isBlocked = true; // scenes with no step are listed by ID
    if (self == g_stuckScene) {
        if (sceneState != scenePlayingState) {
            g_stuckScene = nullptr;
        } else { // no prompt and no skip until this scene is done
            isBlocked = true;
        }
    }
    // find the step that owns this scene
    for (int i = 0; i < g_activeCount; i++) {
        void* scene = GetStepScene(g_activeSteps[i]);
        if (scene == self) {
            name = *(const char**)((BYTE*)g_activeSteps[i] + nameOffset);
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
        }
    }
    // game speed values for this scene
    float* scale = GetClockScale(self);
    BYTE* scaleBase = ((BYTE*)scale - clockScaleOffset);
    float* scalefloat2 = (float*)(scaleBase + clockSecondScaleOffset);
    BYTE* scaleCheck = (BYTE*)(scaleBase + clockScaleEnableOffset);
    // a press would skip this scene right now
    if (sceneState == scenePlayingState && CheckSceneSignal(self, false) && !promptOpen && allEqual(nullptr, g_boostPending, g_boostedScene)
        && scale != nullptr && *scale > 0 && *scale < maxNormalScale && !isBlocked) {
        g_skippableAt = GetTickCount64();
    }
    // start a skip: fresh press, a cutscene, no other skip running, & no prompt open
    if (sceneState == scenePlayingState && g_skipRequestedAt != 0 && GetTickCount64() - g_skipRequestedAt < pressWindow && CheckSceneSignal(self, false)
        && allEqual(nullptr, g_boostPending, g_boostedScene) && !promptOpen && !isBlocked) {
        if (scale != nullptr && *scale > 0 && *scale < maxNormalScale) { // speed is still normal
            showCover(self);
            MuteGame();
            g_coverWasShownAt = GetTickCount64();
            g_coverUp = true;
            g_waitStartedAt = 0;
            g_boostPending = self;
            g_stuckScene = nullptr; // skipping a different scene, forget the old one
            Log("Skip requested, cover shown, waiting for 600 milliseconds before applying skip");
            sprintf_s(message, "Skip started on scene ID: %lu", GetSceneId(self));
            Log(message);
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
            g_boostedClock = scale;
            // reset the end rule timers
            g_checkpoint = *(DWORD*)((BYTE*)self + sceneCheckpointOffset);
            g_progressAt = GetTickCount64();
            g_loadingScreenAt = 0;
            g_movingSince = 0;
            g_lastSignalAt = GetTickCount64();
            g_endSkip = false;
            g_canUnstick = IsUnstickScene(name); // only listed scenes get unstuck
            sprintf_s(message, "Skip applied for step: %.100s at %02d:%02d:%02d %s, at scale %f, second scale %f, scale check %d", name, hour, now.wMinute, now.wSecond, ampm, g_saveScale, *scalefloat2, g_saveEnable);
            Log(message);
        }
        else {
            Log("Skip requested, but scene state changed or signal lost before applying skip");
        }
    }
    if (g_boostedScene != nullptr && sceneState == scenePlayingState && CheckSceneSignal(self, false)){ // a cutscene is showing during a skip
        if (isBlocked) {
            if (!g_endSkip) {
                g_endSkip = true;
                sprintf_s(message, "Listed scene started, ending skip at %02d:%02d:%02d %s", hour, now.wMinute, now.wSecond, ampm);
                Log(message);
            }
        } else if (self == g_boostedScene) {
            g_lastSignalAt = GetTickCount64();
        } else if ((GetTickCount64() - g_lastSignalAt) > handOverDelay) {
            g_boostedScene = self;
            g_lastSignalAt = GetTickCount64();
            g_checkpoint = *(DWORD*)((BYTE*)self+sceneCheckpointOffset);
            g_progressAt = GetTickCount64(); // start the progress timer again for the new scene
            sprintf_s(message, "Skip moved to scene ID: %lu", GetSceneId(self));
            Log(message);
            // the new scene uses a different clock
            if (scale != nullptr && scale != g_boostedClock) {
                RestoreClock();
                g_saveScale = *scale;
                g_saveEnable = *scaleCheck;
                g_boostedClock = scale;
                *scale = speedMultiplier;
                *scaleCheck = 1;
            }
        }
    }
    // the skipped scene just stopped, so drop to normal speed now instead of waiting for the signal to age out
    if (self == g_boostedScene && sceneState != scenePlayingState && (GetTickCount64() - g_lastSignalAt) <= signalFreshDelay) {
        g_lastSignalAt = GetTickCount64() - signalFreshDelay - 1; // count the cutscene as gone, the speed is set below
    }
    // end rules: checked while skipping
    if (g_boostedScene != nullptr) {
        ULONGLONG nowTick = GetTickCount64();
        // rule 1: the cutscene signal is gone for more than 300 milliseconds
        if (worldReady == 1 && (nowTick-g_lastSignalAt) > signalGoneDelay && !g_endSkip){
            g_endSkip = true;
            sprintf_s(message, "Signal gone for more than 300 milliseconds, ending skip for scene: %.100s at %02d:%02d:%02d %s", name, hour, now.wMinute, now.wSecond, ampm);
            Log(message);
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
        }
        else if (g_movingSince == 0) {
            g_movingSince = nowTick;
        }
        else if ((nowTick - g_movingSince) > moveHoldDelay && !g_endSkip) {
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
        if (self == g_boostedScene && g_checkpoint != checkpoint) { // only the followed scene counts as progress
            g_checkpoint = checkpoint;
            g_progressAt = nowTick;
        }
        bool isloading = g_loadingScreenAt != 0 && (GetTickCount64() - g_loadingScreenAt) < loadingRecentWindow;
        int progressLimit = isloading ? loadingNoProgressDelay : noProgressDelay;
        if ((nowTick - g_progressAt) > progressLimit && !g_endSkip) {
            g_endSkip = true;
            g_stuckScene = g_boostedScene; // remember it so it isn't offered again
            if (g_canUnstick && (nowTick - g_lastSignalAt) <= signalFreshDelay) { // a character may never arrive, which would hold the scene forever
                UnStickWalkClips(g_boostedScene);
            }
            sprintf_s(message, "No progress for more than %d milliseconds, ending skip for scene: %.100s at %02d:%02d:%02d %s", progressLimit, name, hour, now.wMinute, now.wSecond, ampm);
            Log(message);
        }
        float* scale = GetClockScale(self);
        // limits the "scale changed" log to the first 5 times it happens, to avoid flooding the log
        static int times = 0;
        if (scale != nullptr && scale == g_boostedClock) {
            float currentScale = *scale;
            if (currentScale != speedMultiplier && times < maxScaleChangeLogs)
            {
                sprintf_s(message, "Scale changed for step: %.100s at %02d:%02d:%02d %s, from scale %f to scale %f", name, hour, now.wMinute, now.wSecond, ampm, currentScale, speedMultiplier);
                Log(message);
                times++;
            }
            // the game can reset the speed, so set it every frame while skipping, unless the skip is ending
            if (!g_endSkip) {
                bool signalFresh = (nowTick - g_lastSignalAt) <= signalFreshDelay;
                if (signalFresh) {
                    *scale = speedMultiplier; // Keep the scene speed boosted to 20x
                    *scaleCheck = 1;
                } else { // no cutscene right now (loading or gameplay), run at normal speed
                    if (g_saveScale > normalSpeed) // if its more than 1x then set it to normal speed
                        *scale = normalSpeed;
                    else // if not then the saved scale
                        *scale = g_saveScale;
                    *scaleCheck = g_saveEnable;
                }
            }
        }
    }
    // end the skip: restore the speed (scene stopped or a rule fired)
    if (g_boostedScene != nullptr && g_endSkip) {
        RestoreClock();
        sprintf_s(message, "Scale restored for step: %.100s at %02d:%02d:%02d %s, to scale %f, scaleCheck to %d", name, hour, now.wMinute, now.wSecond, ampm, g_saveScale, g_saveEnable);
        Log(message);
        g_boostedScene = nullptr;
        g_endSkip = false;
    }

	return result;
}

// ===== Input Hooks =====
static bool IsSkipTriggered(bool isDown, bool wasDown, ULONGLONG& startedAt, bool& fired) {
    if (!g_holdToSkip) return isDown && !wasDown;
    if (!isDown) {
        startedAt = 0;
        fired = false;
        return false;
    }
    if (startedAt == 0) {
        startedAt = GetTickCount64();
    }
    if (fired || (GetTickCount64() - startedAt) < g_holdTime) return false;
    fired = true;
    return true;
}
// how far the current hold is 0 = not holding, 1 = full
static float GetHoldProgress() {
    if (!g_holdToSkip) return 0.0f;
    ULONGLONG startedAt = 0; // when the hold we're showing began
    if (g_keyHoldStartedAt != 0 && !g_keyHoldFired) startedAt = g_keyHoldStartedAt;
    else if (g_padHoldStartedAt != 0 && !g_padHoldFired) startedAt = g_padHoldStartedAt;
    if (startedAt == 0) return 0.0f;
    float progress = (float)(GetTickCount64() - startedAt) / g_holdTime;
    if (progress > 1.0f) progress = 1.0f;
    return progress;
}
// the skip key's name as Windows spells it
static void GetSkipKeyName(char* name, int size) {
    LONG keyInfo = (g_skipKey & scanCodeMask) << scanCodeShift;
    if (g_skipKey & extendedKeyBit) {
        keyInfo |= extendedKeyFlag;
    }
    if (GetKeyNameTextA(keyInfo, name, size) == 0) {
        name[0] = '\0';
    }
}
// hooks the keyboard inputs
static int __fastcall HookedInputUpdate(void* self, void* unused, int a2) {
	int result = g_originalInputUpdate(self, a2); // call the game's own function first
    BYTE* keyboard = (BYTE*)self + keyBoardCurrentFrameOffset; // current frame, 256 bytes
	BYTE* previous = (BYTE*)self + keyBoardPreviousFrameOffset; // previous frame
    bool isDown = (keyboard[g_skipKey] & keyDownBit) != 0;
    bool wasDown = (previous[g_skipKey] & keyDownBit) != 0;
    // pressed this frame and not last frame
    if (IsSkipTriggered(isDown, wasDown, g_keyHoldStartedAt, g_keyHoldFired)) {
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
// hooks the controller inputs
static int __fastcall HookedPadUpdate(void* self, void* unused) {
	int result = g_originalPadUpdate(self);
	BYTE* pad = (BYTE*)self + g_padCurrentFrameOffset; // current frame, 1 byte
	BYTE* previous = (BYTE*)self + g_padPreviousFrameOffset; // previous frame
    bool isDown = g_padCurrentFrameOffset != 0 && *pad != 0;
    bool wasDown = *previous != 0;
    if (isDown || self == g_holdingPad) {
        if (isDown)
            g_holdingPad = self;
        if (IsSkipTriggered(isDown, wasDown, g_padHoldStartedAt, g_padHoldFired)) {
            g_skipRequestedAt = GetTickCount64();
            Log("Skip Button Pressed");
        }
    }
	return result;
}
// logs the screen size go figure
static void LogScreenSize(void* self) {
    char message[messageSize];
    IDirect3DDevice9* device = *(IDirect3DDevice9**)((BYTE*)self + presentDeviceOffset);
    if (device == nullptr) return;
    IDirect3DSurface9* backBuffer = nullptr; // the picture being built for this frame
    if (FAILED(device->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &backBuffer))) {
        Log("Couldn't get the back buffer");
        return;
    }
    D3DSURFACE_DESC desc;
    if (SUCCEEDED(backBuffer->GetDesc(&desc))) {
        sprintf_s(message, "Screen size: %u x %u", desc.Width, desc.Height);
        Log(message);
    }
    backBuffer->Release(); // give it back, or the game can't reset the screen
}
// draws part of a ring, clockwise from the top, an inner radius of 0 makes a disc.
static void DrawCircle(IDirect3DDevice9* device, float centerX, float centerY, float innerRadius, float outerRadius, float fraction, D3DCOLOR ringColor) {
    int segments = (int)(ringSegments * fraction);
    if (segments < 1) return;
    shapeVertex vertices[(ringSegments + 1) * 2];
    for (int i = 0; i <= segments; i++) {
        float angle = ((fullTurn * i) / ringSegments) - quarterTurn;
        vertices[i * 2] = { centerX + (cosf(angle) * outerRadius), centerY + (sinf(angle) * outerRadius), 0.0f, 1.0f, ringColor };
        vertices[i * 2 + 1] = { centerX + (cosf(angle) * innerRadius), centerY + (sinf(angle) * innerRadius), 0.0f, 1.0f, ringColor };
    }
    device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, segments * 2, vertices, sizeof(shapeVertex));
}
// turns words into a white texture, true if it worked
static bool CreateTextPicture(IDirect3DDevice9* device, const char* text, int fontHeight, textPicture& picture) {
    // the font
    HDC dc = CreateCompatibleDC(nullptr);
    if (dc == nullptr) return false;
    HFONT font = CreateFontA(-fontHeight, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, 
        ANTIALIASED_QUALITY, DEFAULT_PITCH, textFontName);
    if (font == nullptr) {
        DeleteDC(dc);
        return false;
    }
    HGDIOBJ oldFont = SelectObject(dc, font);
    // measure the words
    SIZE size;
    GetTextExtentPoint32A(dc, text, (int)strlen(text), &size);
    int width = size.cx + (textPadding * 2);
    int height = size.cy + (textPadding * 2);
    // a blank bitmap to write on
    BITMAPINFO info = { sizeof(BITMAPINFOHEADER), width, -height, 1, 32, BI_RGB };
    void* pixels = nullptr;
    HBITMAP bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &pixels, nullptr, 0);
    if (bitmap == nullptr) {
        SelectObject(dc, oldFont);
        DeleteObject(font);
        DeleteDC(dc);
        return false;
    }
    // write the words
    HGDIOBJ oldBitmap = SelectObject(dc, bitmap);
    SetTextColor(dc, RGB(255, 255, 255));
    SetBkColor(dc, RGB(0, 0, 0));
    TextOutA(dc, textPadding, textPadding, text, (int)strlen(text));
    GdiFlush();
    // copy into a texture
    bool made = false;
    if (SUCCEEDED(device->CreateTexture(width, height, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &picture.texture, nullptr))) {
        D3DLOCKED_RECT locked;
        if (SUCCEEDED(picture.texture->LockRect(0, &locked, nullptr, 0))) {
            for (int y = 0; y < height; y++) {
                DWORD* from = (DWORD*)pixels + y * width;
                DWORD* to = (DWORD*)((BYTE*)locked.pBits + y * locked.Pitch);
                for (int x = 0; x < width; x++) {
                    DWORD brightness = from[x] & 0xFF;
                    to[x] = (brightness << 24) | 0x00FFFFFF; // makes the letters white and everything else see-through
                }
            }
            picture.texture->UnlockRect(0);
            picture.width = width;
            picture.height = height;
            made = true;
        }
    }
    // clean up
    SelectObject(dc, oldBitmap);
    SelectObject(dc, oldFont);
    DeleteObject(bitmap);
    DeleteObject(font);
    DeleteDC(dc);
    if (!made && picture.texture != nullptr) {
        picture.texture->Release();
        picture.texture = nullptr;
    }
    return made;
}
// draws a text picture with its top left at left, top
static void DrawTextPicture(IDirect3DDevice9* device, const textPicture& picture, float left, float top, D3DCOLOR color) {
    // keeps the letters sharp
    float x = floorf(left) - 0.5f;
    float y = floorf(top) - 0.5f;
    float right = x + picture.width;
    float bottom = y + picture.height;
    textVertex corners[4]{ { x, y, 0.0f, 1.0f, color, 0.0f, 0.0f }, 
        { right, y, 0.0f, 1.0f, color, 1.0f, 0.0f },
        { x, bottom, 0.0f, 1.0f, color, 0.0f, 1.0f },
        { right, bottom, 0.0f, 1.0f, color, 1.0f, 1.0f } 
    };
    // device calls
    device->SetFVF(textVertexFormat);
    device->SetTexture(0, picture.texture);
    device->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_MODULATE);
    device->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
    device->SetTextureStageState(0, D3DTSS_COLORARG2, D3DTA_DIFFUSE);
    device->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_MODULATE);
    device->SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_TEXTURE);
    device->SetTextureStageState(0, D3DTSS_ALPHAARG2, D3DTA_DIFFUSE);
    device->SetTextureStageState(0, D3DTSS_TEXCOORDINDEX, 0);
    device->SetTextureStageState(0, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE);
    device->SetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_POINT);
    device->SetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_POINT);
    device->SetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
    device->SetSamplerState(0, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
    device->SetSamplerState(0, D3DSAMP_SRGBTEXTURE, FALSE);
    device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, corners, sizeof(textVertex));
}
// white words with a dark shadow, so they read on any background
static void DrawShadowedText(IDirect3DDevice9* device, const textPicture& picture, float left, float top) {
    DrawTextPicture(device, picture, left + shadowOffset, top + shadowOffset, shadowColor);
    DrawTextPicture(device, picture, left, top, textColor);
}
// draws the skip prompt bottom right
static void DrawPrompt(void* self) {
    IDirect3DDevice9* device = *(IDirect3DDevice9**)((BYTE*)self + presentDeviceOffset);
    if (device == nullptr) return;
    IDirect3DSurface9* backBuffer = nullptr; // the picture being built for this frame
    if (FAILED(device->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &backBuffer))) return;
    IDirect3DSurface9* oldTarget = nullptr; // what the game was drawing on
    if (FAILED(device->GetRenderTarget(0, &oldTarget))) {
        backBuffer->Release(); // give it back, or the game can't reset the screen
        return;
    }
    // save the games settings
    D3DVIEWPORT9 oldViewport;
    device->GetViewport(&oldViewport);
    RECT oldScissor;
    device->GetScissorRect(&oldScissor);
    // work out where the circle goes.
    D3DSURFACE_DESC desc;
    backBuffer->GetDesc(&desc);
    float radius = desc.Height * ringRadius;
    float thickness = desc.Height * ringThickness;
    if (thickness < minRingThickness) thickness = minRingThickness;
    float margin = desc.Height * promptMargin;
    float centerX = desc.Width - margin - radius;
    float centerY = desc.Height - margin - radius;
    IDirect3DStateBlock9* oldState = nullptr; // the game's drawing settings
    if (FAILED(device->CreateStateBlock(D3DSBT_ALL, &oldState))) {
        oldTarget->Release();
        backBuffer->Release();
        return;
    }
    device->SetRenderTarget(0, backBuffer);
    if (SUCCEEDED(device->BeginScene())) {
        device->SetVertexShader(nullptr);
        device->SetPixelShader(nullptr);
        device->SetFVF(shapeVertexFormat);
        device->SetTexture(0, nullptr);
        device->SetRenderState(D3DRS_ZENABLE, FALSE);
        device->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
        device->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
        device->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
        device->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
        device->SetRenderState(D3DRS_BLENDOP, D3DBLENDOP_ADD);
        device->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
        device->SetRenderState(D3DRS_LIGHTING, FALSE);
        device->SetRenderState(D3DRS_FOGENABLE, FALSE);
        device->SetRenderState(D3DRS_STENCILENABLE, FALSE);
        device->SetRenderState(D3DRS_SCISSORTESTENABLE, FALSE);
        device->SetRenderState(D3DRS_COLORWRITEENABLE, 0xF);
        device->SetRenderState(D3DRS_SRGBWRITEENABLE, FALSE);
        device->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
        device->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_DIFFUSE);
        device->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1);
        device->SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_DIFFUSE);
        device->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
        device->SetTextureStageState(1, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
        if (!g_coverUp) { // no circle over the cover screen
            DrawCircle(device, centerX, centerY, 0.0f, radius, 1.0f, discColor);
            DrawCircle(device, centerX, centerY, radius - thickness, radius, 1.0f, trackColor);
            DrawCircle(device, centerX, centerY, radius - thickness, radius, GetHoldProgress(), arcColor);
            if (g_hintWordText.texture == nullptr) {
                CreateTextPicture(device, g_holdToSkip ? holdWord : pressWord, (int)(desc.Height * textHeight), g_hintWordText);
            }
            if (g_keyNameText.texture == nullptr) {
                char keyName[keyNameSize];
                GetSkipKeyName(keyName, keyNameSize);
                CreateTextPicture(device, keyName, (int)(desc.Height * textHeight), g_keyNameText);
            }
            if (g_padNameText.texture == nullptr) {
                CreateTextPicture(device, g_padButtonName, (int)(desc.Height * textHeight), g_padNameText);
            }
            const textPicture& buttonText = IsControllerSelected() ? g_padNameText : g_keyNameText;
            if (g_hintWordText.texture != nullptr && buttonText.texture != nullptr) {
                float innerWidth = (radius - thickness) * 2.0f;
                float gap = desc.Height * textGap;
                float nameLeft = centerX - (buttonText.width / 2.0f);
                float nameTop = centerY - (buttonText.height / 2.0f);
                float wordRight = centerX - radius - gap;
                float wordTop = centerY - (g_hintWordText.height / 2.0f);
                if (buttonText.width > innerWidth) {
                    nameLeft = wordRight - buttonText.width;
                    wordRight = nameLeft - gap;
                }
                DrawShadowedText(device, buttonText, nameLeft, nameTop);
                DrawShadowedText(device, g_hintWordText, wordRight - g_hintWordText.width, wordTop);
            }
        } else { // the cover is up, say so
            if (g_skippingText.texture == nullptr) CreateTextPicture(device, skippingWords, (int)(desc.Height*textHeight),g_skippingText);
            if (g_skippingText.texture != nullptr) {
                float left = desc.Width - margin - g_skippingText.width;
                float top = centerY - (g_skippingText.height / 2.0f);
                DrawTextPicture(device, g_skippingText, left, top, coverTextColor);
            }
        }
        device->EndScene();
    }
    // put everything back
    device->SetRenderTarget(0, oldTarget);
    oldState->Apply();
    device->SetViewport(&oldViewport);
    device->SetScissorRect(&oldScissor);
    oldTarget->Release();
    backBuffer->Release();
    oldState->Release();
}
// runs once per frame, right before the game shows it
static int __fastcall HookedPresent(void* self, void* unused, int a2, int a3, int a4, int a5) {
    static bool logged = false; // so we only log on the first frame
    if (!logged) {
        logged = true;
        Log("Frame Hook Running");
        LogScreenSize(self);
        InstallCrashLogger(); // again, in case the game replaced our handler while starting
    }
    if (g_coverUp || (g_skippableAt != 0 && (GetTickCount64() - g_skippableAt) < skippableWindow)) {
        DrawPrompt(self);
    }
    return g_originalPresent(self, a2, a3, a4, a5); // let the game show the frame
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
// points on call instruction in the game at our function
static bool InstallCallHook(DWORD callAddress, DWORD expectedFunctionAddress, void* hookFunction, void** originalOut) {
    BYTE* call = (BYTE*)callAddress;
    if (*call != callOpCode) return false; // not a call, leave it alone
    DWORD target = (DWORD)(callAddress + callLength + *(int*)(call + 1)); // where the call goes now
    if (target != expectedFunctionAddress) return false; // not the function we expected
    DWORD oldProtect;
    DWORD ignored;
    if (VirtualProtect(call, callLength, PAGE_EXECUTE_READWRITE, &oldProtect) == 0) return false; // couldn't unlock the code
    *originalOut = (void*)expectedFunctionAddress;
    *(int*)(call + 1) = (DWORD)hookFunction - (callAddress + callLength); // a call stores the distance from the next instruction, not an address
    VirtualProtect(call, callLength, oldProtect, &ignored); // lock it again
    FlushInstructionCache(GetCurrentProcess(), call, callLength); // make the CPU re-read the changed code
    return true;
}
// fixes the game's loop that reads one past the end of a list
static bool FixListRead(DWORD address) {
    BYTE* code = (BYTE*)address;
    if (memcmp(code, listReadOriginal, listFixLength) != 0) return false; // not the bytes we expected, leave it alone
    DWORD oldProtect;
    DWORD ignored;
    if (VirtualProtect(code, listFixLength, PAGE_EXECUTE_READWRITE, &oldProtect) == 0) return false; // couldn't unlock the code
    memcpy(code, listReadFixed, listFixLength);
    VirtualProtect(code, listFixLength, oldProtect, &ignored); // lock it again
    FlushInstructionCache(GetCurrentProcess(), code, listFixLength); // make the CPU re-read the changed code
    return true;
}
// ===== Dead Audio Fix =====
typedef int(__cdecl* SetPositionFunction)(DWORD object, const DWORD* position, DWORD listener);
static SetPositionFunction g_originalSetPosition = nullptr;
// drops any position that is not a number, so it never reaches the sound mix
static int __cdecl HookedSetPosition(DWORD object, const DWORD* position, DWORD listener) {
    for (int i = 0; i < positionValueCount; i++) {
        if ((position[i] & floatExponentBits) != floatExponentBits) continue; // this value is a normal number
        static int logged = 0;
        static DWORD lastObject = 0; // so the same object isn't written over and over
        if (object != lastObject && logged < maxBadPositionLogs) {
            logged++;
            lastObject = object;
            char message[messageSize];
            sprintf_s(message, "Dropped a broken sound position, object %08lX", object);
            Log(message);
        }
        return soundSuccess; // tell the game it worked, the sound keeps its last good position
    }
    return g_originalSetPosition(object, position, listener);
}
// puts a jump to our check at the start of the set position function
static bool FixSoundPosition(DWORD address) {
    BYTE* code = (BYTE*)address;
    if (memcmp(code, setPositionOriginal, setPositionLength) != 0) return false; // not the bytes we expected, leave it alone
    // the moved bytes plus a jump back, so we can still call the game's function
    BYTE* trampoline = (BYTE*)VirtualAlloc(nullptr, setPositionLength + jumpLength, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (trampoline == nullptr) return false;
    memcpy(trampoline, code, setPositionLength);
    trampoline[setPositionLength] = jumpOpCode;
    *(int*)(trampoline + setPositionLength + 1) = (int)((code + setPositionLength) - (trampoline + setPositionLength + jumpLength));
    g_originalSetPosition = (SetPositionFunction)trampoline;

    DWORD oldProtect;
    DWORD ignored;
    if (VirtualProtect(code, setPositionLength, PAGE_EXECUTE_READWRITE, &oldProtect) == 0) return false; // couldn't unlock the code
    BYTE jump[setPositionLength];
    memset(jump, nopOpCode, setPositionLength);
    jump[0] = jumpOpCode;
    *(int*)(jump + 1) = (int)((BYTE*)&HookedSetPosition - (code + jumpLength));
    memcpy(code, jump, setPositionLength);
    VirtualProtect(code, setPositionLength, oldProtect, &ignored); // lock it again
    FlushInstructionCache(GetCurrentProcess(), code, setPositionLength); // make the CPU re-read the changed code
    return true;
}
// loads settings from the ini file
static void LoadSettings() {
    // get the keyboard skip key
    int key = (int)GetPrivateProfileIntA("Controls", "SkipKey", 0, g_iniPath);
    if (key > 0 && key < 256) g_skipKey = key;
    char message[messageSize];
    sprintf_s(message, "Settings: skip key 0x%02X", g_skipKey);
    Log(message);

    // get the controller skip button
    char buttonName[buttonNameSize];
    GetPrivateProfileStringA("Controls", "SkipButton", "", buttonName, buttonNameSize, g_iniPath);
    for (int i = 0; i < padButtonCount; i++) {
        if (_stricmp(buttonName, xboxButtonNames[i]) == 0 || _stricmp(buttonName, psButtonNames[i]) == 0) {
            g_padCurrentFrameOffset = (padFirstButtonOffset + i);
            g_padPreviousFrameOffset = (g_padCurrentFrameOffset - padPreviousGap);
            g_padButtonName = _stricmp(buttonName, xboxButtonNames[i]) == 0 ? xboxButtonNames[i] : psButtonNames[i];
            if (_stricmp(g_padButtonName, "X_ps") == 0) g_padButtonName = "X";
            break;
        }
    }
    sprintf_s(message, "Settings: skip button %s, offset: 0x%02X", buttonName, g_padCurrentFrameOffset);
    Log(message);

    // get remainder of settings
    g_holdToSkip = GetPrivateProfileIntA("Controls", "HoldToSkip", 0, g_iniPath) != 0;
    int time = (int)GetPrivateProfileIntA("Controls", "HoldTime", 0, g_iniPath);
    if (time > 0) g_holdTime = time;
    sprintf_s(message, "Settings: hold to skip: %s, hold time: %d", g_holdToSkip ? "True" : "False", g_holdTime);
    Log(message);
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
    InstallCrashLogger();
    Log("Crash logger installed");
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
        LoadSettings();
        // install hooks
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
        // frame hook, for drawing the prompt later
        bool presentInstalled = InstallCallHook(version->presentCallAddress, version->presentFunctionAddress, (void*)HookedPresent, (void**)&g_originalPresent);
        if (presentInstalled)
            Log("Frame hook installed");
        else
            Log("Failed to install frame hook");
        bool listFixed = FixListRead(version->listReadAddress);
        if (listFixed)
            Log("List read fix installed");
        else
            Log("Failed to install list read fix");
        bool soundFixed = FixSoundPosition(version->setPositionAddress);
        if (soundFixed)
            Log("Dead audio fix installed");
        else
            Log("Failed to install dead audio fix");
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
        GetModuleFileNameA(hModule, g_iniPath, MAX_PATH);
		// variable to hold the last occurrence of '.' in the path, so we can replace it with ".log"
        char* dotLog = strrchr(g_logPath, '.');
        if (dotLog) strcpy_s(dotLog, MAX_PATH - (dotLog - g_logPath), ".log");
        char* dotIni = strrchr(g_iniPath, '.');
        if (dotIni) strcpy_s(dotIni, MAX_PATH - (dotIni - g_iniPath), ".ini");
		// create a new thread to run the startup code, so we don't block the main thread
		HANDLE mThread = CreateThread(nullptr, 0, StartupThread, nullptr, 0, nullptr);

		if (mThread == nullptr)
			Log("Failed to create startup thread");
		else
		    CloseHandle(mThread);
    }
    return TRUE;
}