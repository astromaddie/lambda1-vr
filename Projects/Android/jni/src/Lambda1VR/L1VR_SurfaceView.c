#include <stdio.h>
#include <ctype.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>
#include <pthread.h>
#include <sys/prctl.h>					// for prctl( PR_SET_NAME )
#ifndef L1VR_NATIVE_FRAME
#include <android/log.h>
#include <android/native_window_jni.h>	// for native window JNI
#include <android/input.h>
#endif

#include "argtable3.h"
#include "VrInput.h"
#include "VrCvars.h"
#include "VrCommon.h"
#ifdef L1VR_STEAM_FRAME
#include "VrEyeMath.h"
#endif

#include <common/common.h>
#include <common/library.h>
#include <common/cvardef.h>
#include <common/xash3d_types.h>
#include <engine/keydefs.h>
#include <client/touch.h>
#include <client/client.h>

#ifdef L1VR_NATIVE_FRAME
#include "VrFrameMap.h"
void CL_FinishVRFrame(void);
#else
#include "../gl4es/src/gl/loader.h"
#endif


//Let's go to the maximum!
extern float SS_MULTIPLIER;

//Where the game data is, the same folder the Java side uses
#ifndef L1VR_NATIVE_FRAME
#ifdef L1VR_STEAM_FRAME
#define L1VR_DATA_DIR "/sdcard/Documents/Lambda1VR"
#else
#define L1VR_DATA_DIR "/sdcard/xash"
#endif
#endif

/* global arg_xxx structs */
struct arg_dbl *ss;
struct arg_int *cpu;
struct arg_int *gpu;
struct arg_int *msaa;
struct arg_end *end;

char **argv;
int argc=0;

extern convar_t	*r_lefthand;

/*
================================================================================

LAMBDA1VR Stuff

================================================================================
*/

typedef void (*pfnChangeGame)( const char *progname );
extern int Host_Main( int argc, const char **argv, const char *progname, int bChangeGame, pfnChangeGame func );

#ifdef L1VR_NATIVE_FRAME
// Client packets can change the active menu during the first Host_Frame.
// Choose the presentation mode after those packets, before drawing either view.
static bool layerLocked, screenForPair, scopeForPair, drawingPair;
static float vignette, scopeMask;

float VR_FrameVignette(void) { return vignette; }
float VR_FrameScopeMask(void) { return scopeMask; }

static float ApproachMask(float value, float goal, float rate)
{
	return value + fmaxf(-rate, fminf(rate, goal - value));
}

void VR_LockFrameLayer(void)
{
	if (drawingPair && !layerLocked)
	{
		screenForPair = VR_UseScreenLayer();
		layerLocked = true;

		// The vignette texture and the edge clears share one aperture per pair.
		const float limit = fminf(1.0f, fmaxf(0.0f, vr_comfort_mask->value));
		vignette = limit > 0 ? ApproachMask(vignette, player_moving ? limit : 0, limit * 0.10f) : 0;
		scopeMask = ApproachMask(scopeMask, scopeForPair ? 0.75f : 0, 0.075f);
	}
}
#endif

bool VR_UseScreenLayer()
{
#ifdef L1VR_NATIVE_FRAME
	if (layerLocked)
		return screenForPair;
#endif
#ifdef L1VR_STEAM_FRAME
	if (vr_flat_screen != NULL && vr_flat_screen->integer != 0)
	{
		return true;
	}
#endif
	return (showingScreenLayer || cls.demoplayback || cls.state == ca_cinematic || cls.key_dest != key_game);
}

extern int runStatus;
void L1VR_exit(int exitCode)
{
	runStatus = exitCode;
}

void rotateAboutOrigin(float x, float y, float rotation, vec2_t out)
{
	out[0] = cosf(DEG2RAD(-rotation)) * x  +  sinf(DEG2RAD(-rotation)) * y;
	out[1] = cosf(DEG2RAD(-rotation)) * y  -  sinf(DEG2RAD(-rotation)) * x;
}

static void UnEscapeQuotes( char *arg )
{
	char *last = NULL;
	while( *arg ) {
		if( *arg == '"' && *last == '\\' ) {
			char *c_curr = arg;
			char *c_last = last;
			while( *c_curr ) {
				*c_last = *c_curr;
				c_last = c_curr;
				c_curr++;
			}
			*c_last = '\0';
		}
		last = arg;
		arg++;
	}
}

static int ParseCommandLine(char *cmdline, char **argv)
{
	char *bufp;
	char *lastp = NULL;
	int argc, last_argc;
	argc = last_argc = 0;
	for ( bufp = cmdline; *bufp; ) {
		while ( isspace(*bufp) ) {
			++bufp;
		}
		if ( *bufp == '"' ) {
			++bufp;
			if ( *bufp ) {
				if ( argv ) {
					argv[argc] = bufp;
				}
				++argc;
			}
			while ( *bufp && ( *bufp != '"' || *lastp == '\\' ) ) {
				lastp = bufp;
				++bufp;
			}
		} else {
			if ( *bufp ) {
				if ( argv ) {
					argv[argc] = bufp;
				}
				++argc;
			}
			while ( *bufp && ! isspace(*bufp) ) {
				++bufp;
			}
		}
		if ( *bufp ) {
			if ( argv ) {
				*bufp = '\0';
			}
			++bufp;
		}
		if( argv && last_argc != argc ) {
			UnEscapeQuotes( argv[last_argc] );
		}
		last_argc = argc;
	}
	if ( argv ) {
		argv[argc] = NULL;
	}
	return(argc);
}



void setWorldPosition( float x, float y, float z )
{
    positionDeltaThisFrame[0] = (worldPosition[0] - x);
    positionDeltaThisFrame[1] = (worldPosition[1] - y);
    positionDeltaThisFrame[2] = (worldPosition[2] - z);

    worldPosition[0] = x;
    worldPosition[1] = y;
    worldPosition[2] = z;
}


void VR_SetHMDOrientation(float pitch, float yaw, float roll)
{
	VectorSet(hmdorientation, pitch, yaw, roll);

	if (!VR_UseScreenLayer() || playerYaw == -999.0)
	{
		playerYaw = yaw;
	}
}

void VR_SetHMDPosition( float x, float y, float z )
{
	static bool s_useScreen = false;
	
	setWorldPosition( x, y, z );

	VectorSet(hmdPosition, x, y, z);

    if (s_useScreen != VR_UseScreenLayer())
    {
		s_useScreen = VR_UseScreenLayer();

		//Record player height on transition
        playerHeight = y;
    }

	if (!VR_UseScreenLayer())
    {
    	if (vr_enable_crouching->value > 0.0f && vr_enable_crouching->value < 0.98f) {
            //Do we trigger crouching based on player height?
            if (hmdPosition[1] < (playerHeight * vr_enable_crouching->value) &&
                ducked == DUCK_NOTDUCKED) {
                ducked = DUCK_CROUCHED;
                sendButtonAction("+crouch", 1);
            } else if (hmdPosition[1] > (playerHeight * (vr_enable_crouching->value + 0.02f)) &&
                ducked == DUCK_CROUCHED) {
                ducked = DUCK_NOTDUCKED;
                sendButtonAction("+crouch", 0);
            }
        }
	}
}

bool isMultiplayer()
{
	return (CL_GetMaxClients() > 1);
}

bool isScopeEngaged()
{
#ifdef L1VR_NATIVE_FRAME
	if (drawingPair)
		return scopeForPair;
#endif
	return (cl.scr_fov != 0 &&	cl.scr_fov  < vrFOV);
}

bool isPlayerDead()
{
    return ( cls.key_dest == key_game ) && cl.frame.client.health <= 0.0;
}

void Host_BeginFrame();
void Host_Frame();
void Host_EndFrame();

void VR_GetMove( float *forward, float *side, float *yaw, float *pitch, float *roll )
{
	//This is pretty crazy, but due to the way the angles are sent between the client and server
	//they are truncated, which results in a small rounding down, over time this leads to a yaw drift
	//which doesn't take long to start affecting the accuracy of the sniper rifle, or simply leave you
	// not facing the direction you started in!
	static float driftCorrection = 0;
	//Update our drift correction
	driftCorrection += YAWDRIFTPERFRAME;
	if (driftCorrection > 360.0F)
	{
		driftCorrection = 0;
	}

	*forward = remote_movementForward + positional_movementForward;
    *side = remote_movementSideways + positional_movementSideways;
	*yaw = hmdorientation[YAW] + snapTurn + driftCorrection;
	*pitch = hmdorientation[PITCH];
	*roll = hmdorientation[ROLL];
}

float VR_GetScreenLayerDistance()
{
	return (4.5f);
}

// vr_stereo_side carries VR_EYE_LEFT_MONO / VR_EYE_RIGHT_MONO (2/3) while a scope is engaged.
static int VR_ResolveEye(int eye)
{
	if (eye >= ovrMaxNumEyes)
		eye -= ovrMaxNumEyes;

	return (eye < 0 || eye >= ovrMaxNumEyes) ? 0 : eye;
}

static bool VR_GetEyeFov(int eye, XrFovf *fov)
{
	if (!gAppState.SessionActive || gAppState.Projections == NULL)
		return false;

	// The screen layer is a flat quad the runtime places itself; an asymmetric
	// projection would skew the menu on it.
	if (VR_UseScreenLayer())
		return false;

	*fov = gAppState.Projections[VR_ResolveEye(eye)].fov;
	return true;
}

bool VR_GetVRProjection(int eye, float zNear, float zFar, float gameFovX, float* projection)
{
	XrFovf fov;
	if (!VR_GetEyeFov(eye, &fov))
		return false;

	// A scope narrows the frustum in tangent space, which keeps the asymmetry the headset
	// reported. Replacing it with a symmetric frustum is what left black gaps at the edges.
	if (isScopeEngaged() && gameFovX > 0.0f && vrFOV > 0)
	{
		float zoom = tanf(DEG2RAD(vrFOV * 0.5f)) / tanf(DEG2RAD(gameFovX * 0.5f));
		if (zoom > 1.0f)
		{
			fov.angleLeft = atanf(tanf(fov.angleLeft) / zoom);
			fov.angleRight = atanf(tanf(fov.angleRight) / zoom);
			fov.angleUp = atanf(tanf(fov.angleUp) / zoom);
			fov.angleDown = atanf(tanf(fov.angleDown) / zoom);
		}
	}

	// Local, not gAppState.ProjectionMatrices[eye]: after the mono remap that would
	// overwrite eye 0's cached matrix with a zoomed one.
	XrMatrix4x4f m;
	XrMatrix4x4f_CreateProjectionFov(&m, GRAPHICS_OPENGL_ES, fov, zNear, zFar);

	memcpy(projection, m.m, 16 * sizeof(float));
	return true;
}

void VR_Get2DOffset(int eye, int width, int height, float *dx, float *dy)
{
	*dx = 0.0f;
	*dy = 0.0f;

	XrFovf fov;
	if (!VR_GetEyeFov(eye, &fov))
		return;

	// An asymmetric frustum puts the optical axis away from the centre of the eye buffer,
	// by opposite amounts in each eye. 2D content drawn at the buffer centre would not fuse.
	// The straight-ahead ray lands at x_ndc = -(tanR + tanL) / (tanR - tanL).
	float tanL = tanf(fov.angleLeft);
	float tanR = tanf(fov.angleRight);
	float tanD = tanf(fov.angleDown);
	float tanU = tanf(fov.angleUp);

	if (tanR - tanL > 0.0f)
		*dx = -(tanR + tanL) / (2.0f * (tanR - tanL)) * (float)width;

	// Negated: the engine's 2D space is y-down, NDC is y-up.
	if (tanU - tanD > 0.0f)
		*dy = (tanU + tanD) / (2.0f * (tanU - tanD)) * (float)height;
}

#ifdef L1VR_STEAM_FRAME
// which way the 2D space turns for a positive view roll (it's y-down, so the other way to the world)
#define HUD_ROLL_SIGN -1.0f

/*
Where an eye is for the world render, from the runtime's own eye pose in head space (the same
poses and predicted time the layer is submitted with). offset is in world units, in the
head-aligned engine axes. cantDegrees is the eye's turn relative to the head about cantAxis,
0 when there is none. False when the eye isn't to be moved: the mono eyes of a scope, and the
flat screen layer, where it's the middle that's wanted.
*/
bool VR_GetEyeTransform(int eye, float worldScale, vec3_t offset, float* cantDegrees, vec3_t cantAxis)
{
	*cantDegrees = 0.0f;
	if (eye < 0 || eye >= ovrMaxNumEyes || !gAppState.SessionActive || gAppState.Projections == NULL || VR_UseScreenLayer())
		return false;

	const XrPosef* pose = &gAppState.Projections[eye].pose;
	const float position[3] = {pose->position.x, pose->position.y, pose->position.z};
	const float quat[4] = {pose->orientation.x, pose->orientation.y, pose->orientation.z, pose->orientation.w};
	float offsetOut[3];
	VrEye_ToEngineOffset(position, worldScale, offsetOut);
	VectorSet(offset, offsetOut[0], offsetOut[1], offsetOut[2]);

	float axis[3];
	float degrees;
	if (VrEye_CantAxisAngle(quat, axis, &degrees))
	{
		VectorSet(cantAxis, axis[0], axis[1], axis[2]);
		*cantDegrees = degrees;
	}
	return true;
}

/*
How far to shift the 2D content (the HUD) in an eye's image, in pixels, positive to the right,
so that it sits vr_hud_distance metres ahead of the head. 0 for the mono eyes and the screen layer.
*/
float VR_GetHudShift(int eye)
{
	if (eye < 0 || eye >= ovrMaxNumEyes || !gAppState.SessionActive || gAppState.Projections == NULL ||
		VR_UseScreenLayer() || vr_hud_distance == NULL)
		return 0.0f;

	const XrView* view = &gAppState.Projections[eye];
	const int width = gAppState.Renderer.FrameBuffer[eye].Width;
	const float shift = VrEye_HudShiftPixels(view->pose.position.x, view->fov.angleLeft, view->fov.angleRight,
											 width, vr_hud_distance->value);

	static bool logged[ovrMaxNumEyes];
	if (!logged[eye])
	{
		logged[eye] = true;
		ALOGI("[openxr] hud: eye %d at x %.1f mm, focal length %.0f px, vr_hud_distance %.2f m, shift %.1f px",
			  eye, view->pose.position.x * 1000.0f, VrEye_FocalPixels(view->fov.angleLeft, view->fov.angleRight, width),
			  vr_hud_distance->value, shift);
	}
	return shift;
}

/*
How far to turn the 2D content (the HUD and the text of scripted sequences) so that it stays level
with the world when the head rolls: the roll the world is drawn with, the other way. 0 on the screen
layer (a world-locked panel, it never rolls with the head) and in a scope.
*/
/*
Whether the camera-facing sprites (a plain sprite, glows, muzzle flashes) face the view with the roll taken
out, so they stay upright in the world when the head tilts, as the HUD does. Not in a scope, where the whole
view is the gun's.
*/
bool VR_BillboardsLevel()
{
	return gAppState.SessionActive && !VR_UseScreenLayer() && !isScopeEngaged() && vr_hud_level != NULL && vr_hud_level->integer != 0;
}

float VR_GetHudRoll(int eye)
{
	if (eye < 0 || eye >= ovrMaxNumEyes || !gAppState.SessionActive || VR_UseScreenLayer() || isScopeEngaged() ||
		vr_hud_level == NULL || vr_hud_level->integer == 0)
		return 0.0f;

	const float roll = cl.refdef.viewangles[ROLL];
	static bool logged = false;
	if (!logged && fabsf(roll) > 5.0f)
	{
		logged = true;
		ALOGI("[vr] hud kept level: the view rolls %.1f degrees, the HUD is turned the other way", roll);
	}
	return HUD_ROLL_SIGN * roll;
}
#endif

void R_ChangeDisplaySettings( int width, int height, qboolean fullscreen );

int VR_SetRefreshRate(int refreshRate)
{
	if (strstr(gAppState.OpenXRHMD, "meta") != NULL)
	{
		OXR(gAppState.pfnRequestDisplayRefreshRate(gAppState.Session, (float) refreshRate));
		return refreshRate;
	}

	return 0;
}

//All the stuff we want to do each frame specifically for this game
void VR_FrameSetup()
{
	static bool usingScreenLayer = true; //Starts off using the screen layer
	if (usingScreenLayer != VR_UseScreenLayer())
	{
		usingScreenLayer = VR_UseScreenLayer();
		R_ChangeDisplaySettings(gAppState.Width, gAppState.Height, false);

		VR_SetRefreshRate(vr_refresh->value);
	}

	char buffer[32];
	sprintf(buffer, "%d", vrFOV);
	vr_hmd_fov_x = Cvar_Set2("vr_hmd_fov_x", buffer, true);
}

static inline bool isHostAlive()
{
	return (host.state != HOST_SHUTDOWN &&
			host.state != HOST_CRASHED);
}

void COM_SetRandomSeed( int lSeed );

long shutdownCountdown;


void Android_MessageBox(const char *title, const char *text)
{
    ALOGE("%s %s", title, text);
}



convar_t 	*vibration_enable;
convar_t	*vr_smoothturn;
convar_t	*vr_turn_angle;
#ifdef L1VR_NATIVE_FRAME
static convar_t *vr_smooth_turn_speed;
static frameTurn_t turn;
#endif
convar_t	*vr_reloadtimeoutms;
convar_t	*vr_positional_factor;
convar_t	*vr_walkdirection;
convar_t	*vr_weapon_pitchadjust;
convar_t	*vr_crowbar_pitchadjust;
convar_t	*vr_weapon_recoil;
convar_t	*vr_weapon_stabilised;
convar_t	*vr_lasersight;
convar_t	*vr_hmd_fov_x;
convar_t	*vr_hud_yoffset;
convar_t	*vr_refresh;
convar_t	*vr_control_scheme;
convar_t	*vr_enable_crouching;
convar_t	*vr_height_adjust;
convar_t	*vr_flashlight_model;
convar_t	*vr_hand_model;
convar_t	*vr_mirror_weapons;
convar_t	*vr_weapon_backface_culling;
convar_t	*vr_comfort_mask;
convar_t	*vr_controller_ladders;
convar_t	*vr_controller_tracking_haptic;
convar_t	*vr_highlight_actionables;
convar_t	*vr_headtorch;
convar_t	*vr_reversetorch;
convar_t	*vr_quick_crouchjump;
convar_t	*vr_stereo_side;
convar_t	*vr_gesture_triggered_use;
convar_t	*vr_use_gesture_boundary;
#ifdef L1VR_STEAM_FRAME
convar_t	*vr_hud_distance;
convar_t	*vr_hud_level;
convar_t	*vr_refresh_rate;
convar_t	*vr_resolution_scale;
convar_t	*vr_flat_screen;
#endif


#ifndef L1VR_NATIVE_FRAME
void initialize_gl4es();
#endif

void VR_Init()
{
	//Initialise all our variables
	playerYaw = -999.0f; // ensure we get the first player yaw once available
	showingScreenLayer = false;
	remote_movementSideways = 0.0f;
	remote_movementForward = 0.0f;
	positional_movementSideways = 0.0f;
	positional_movementForward = 0.0f;
	snapTurn = 0.0f;
	ducked = DUCK_NOTDUCKED;
	player_moving = false;

	//init randomiser
	srand(time(NULL));

	//Create Cvars
    vr_smoothturn = Cvar_Get( "vr_smoothturn", "0", CVAR_ARCHIVE, "Enables smooth turning" );
#ifdef L1VR_NATIVE_FRAME
	turn = (frameTurn_t){0};
	vr_turn_angle = Cvar_Get( "vr_turn_angle", "45", CVAR_ARCHIVE, "Snap turn angle in degrees" );
	vr_smooth_turn_speed = Cvar_Get( "vr_smooth_turn_speed", "120", CVAR_ARCHIVE, "Full-stick smooth turn speed in degrees per second (30-360)" );
#else
	vr_turn_angle = Cvar_Get( "vr_turn_angle", "45", CVAR_ARCHIVE, "Sets the angle for snap-turn, set to < 10.0 to enable smooth turning" );
#endif
	vr_reloadtimeoutms = Cvar_Get( "vr_reloadtimeoutms", "200", CVAR_ARCHIVE, "How quickly the grip trigger needs to be release to initiate a reload" );
	vr_positional_factor = Cvar_Get( "vr_positional_factor", "3000", CVAR_ARCHIVE, "Number that makes positional tracking work" );
    vr_walkdirection = Cvar_Get( "vr_walkdirection", "1", CVAR_ARCHIVE, "1 - Use HMD for direction, 0 - Use off-hand controller for direction" );
	vr_weapon_pitchadjust = Cvar_Get( "vr_weapon_pitchadjust", "-20.0", CVAR_ARCHIVE, "gun pitch angle adjust" );
	vr_crowbar_pitchadjust = Cvar_Get( "vr_crowbar_pitchadjust", "-25.0", CVAR_ARCHIVE, "crowbar pitch angle adjust" );
    vr_weapon_recoil = Cvar_Get( "vr_weapon_recoil", "0", CVAR_ARCHIVE, "Enables weapon recoil in VR, default is disabled, warning could make you sick" );
	vr_weapon_stabilised = Cvar_Get( "vr_weapon_stabilised", "0", CVAR_READ_ONLY, "Whether user has engaged weapon stabilisation or not" );
    vr_lasersight = Cvar_Get( "vr_lasersight", "0", CVAR_ARCHIVE, "Enables laser-sight" );

	if (strstr(gAppState.OpenXRHMD, "pico") != NULL)
	{
		vr_hud_yoffset = Cvar_Get("vr_hud_yoffset", "60", CVAR_ARCHIVE, "y offset for the HUD" );
		vr_refresh = Cvar_Get("vr_refresh", "72", CVAR_ARCHIVE, "Refresh Rate");
	}
	else // Meta / Quest / Default
	{
		vr_hud_yoffset = Cvar_Get("vr_hud_yoffset", "0", CVAR_ARCHIVE, "y offset for the HUD" );
		vr_refresh = Cvar_Get("vr_refresh", "80", CVAR_ARCHIVE, "Refresh Rate");
	}

	vr_control_scheme = Cvar_Get( "vr_control_scheme", "0", CVAR_ARCHIVE, "Controller Layout scheme" );
	vr_enable_crouching = Cvar_Get( "vr_enable_crouching", "0.85", CVAR_ARCHIVE, "To enable real-world crouching trigger, set this to a value that multiplied by the user's height will trigger crouch mechanic" );
    vr_height_adjust = Cvar_Get( "vr_height_adjust", "0.0", CVAR_ARCHIVE, "Additional height adjustment for in-game player (in metres)" );
    vr_flashlight_model = Cvar_Get( "vr_flashlight_model", "1", CVAR_ARCHIVE, "Set to 0 to prevent drawing the flashlight model" );
    vr_hand_model = Cvar_Get( "vr_hand_model", "1", CVAR_ARCHIVE, "Set to 0 to prevent drawing the hand models" );
	vr_mirror_weapons = Cvar_Get( "vr_mirror_weapons", "0", CVAR_ARCHIVE, "Set to 1 to mirror the weapon models (for left handed use)" );
    vr_weapon_backface_culling = Cvar_Get( "vr_weapon_backface_culling", "0", CVAR_ARCHIVE, "Use to enable whether back face culling is used on weapon viewmodel" );
	vr_comfort_mask = Cvar_Get( "vr_comfort_mask", "0.0", CVAR_ARCHIVE, "Use to reduce motion sickness, 0.0 is off, 1.0 is fully obscured, probably go with 0.7, anything less than 0.5 is barely visible" );
    vr_controller_ladders = Cvar_Get( "vr_controller_ladders", "0", CVAR_ARCHIVE, "Set to 0 to use ladder climb direction based on HMD, otherwise off-hand controller angle is used" );
	vr_controller_tracking_haptic = Cvar_Get( "vr_controller_tracking_haptic", "1", CVAR_ARCHIVE, "Set to 0 to disable haptic blip when dominant controller loses tracking" );
	vr_highlight_actionables = Cvar_Get( "vr_highlight_actionables", "1", CVAR_ARCHIVE, "Set to 0 to disable highlighting of actionable objects/entities" );
	vr_headtorch = Cvar_Get( "vr_headtorch", "0", CVAR_ARCHIVE, "Set to 1 to enable head-torch flashlight mode" );
	vr_reversetorch = Cvar_Get( "vr_reversetorch", "0", CVAR_ARCHIVE, "Set to 1 to enable reverse-direction flashlight mode" );
#ifdef L1VR_STEAM_FRAME
    // The Frame has a button for crouch, so double clicking jump isn't also crouch unless asked for.
    // And use is the grips: this cvar makes the game take use from each hand, within a short reach of it
    // (the automatic use by gesture is off on the Frame, the grips do it)
    vr_quick_crouchjump = Cvar_Get( "vr_quick_crouchjump", "0", CVAR_ARCHIVE, "Set to 1 to enable quick crouch-jump mode (double clicking jump button triggers duck)" );
    vr_gesture_triggered_use = Cvar_Get( "vr_gesture_triggered_use", "1", CVAR_ARCHIVE, "On the Steam Frame: 1 is a short reach from each hand for the grips to use (0 is the old 64 units from the weapon hand, and no use from the other hand)" );
#else
    vr_quick_crouchjump = Cvar_Get( "vr_quick_crouchjump", "1", CVAR_ARCHIVE, "Set to 0 to disable quick crouch-jump mode (double clicking jump button triggers duck)" );
    vr_gesture_triggered_use = Cvar_Get( "vr_gesture_triggered_use", "1", CVAR_ARCHIVE, "Set to 0 to disable use gesture, 1 to enable" );
#endif
    vr_use_gesture_boundary = Cvar_Get( "vr_use_gesture_boundary", "0.35", CVAR_ARCHIVE, "Use gesture boundary" );
#ifdef L1VR_STEAM_FRAME
    {
        // The Frame's controller map changed some defaults that an earlier run may have saved, so
        // set them once (this number goes up when the map changes defaults again)
        convar_t* frameMap = Cvar_Get( "vr_frame_map", "0", CVAR_ARCHIVE, "Version of the Steam Frame controller map the saved settings were made for" );
        if (frameMap->integer < 1) {
            Cvar_SetFloat( "vr_quick_crouchjump", 0.0f );
            Cvar_SetFloat( "vr_gesture_triggered_use", 1.0f );
            Cvar_SetFloat( "vr_frame_map", 1.0f );
        }
    }
    vr_hud_distance = Cvar_Get( "vr_hud_distance", "1.0", CVAR_ARCHIVE, "How far ahead the HUD sits, in metres" );
#ifdef L1VR_NATIVE_FRAME
    vr_refresh_rate = Cvar_Get("vr_refresh_rate", "120", CVAR_ARCHIVE, "Preferred headset refresh rate");
#else
    vr_refresh_rate = Cvar_Get( "vr_refresh_rate", "90", CVAR_ARCHIVE, "The display refresh rate to ask for, the highest the runtime offers that isn't over this" );
#endif
    vr_resolution_scale = Cvar_Get( "vr_resolution_scale", "1.25", CVAR_ARCHIVE, "Eye image size as a multiple of the runtime's recommended one (1.25 is the panel's 2160 on the Steam Frame), 0.5 to 2" );
    vr_flat_screen = Cvar_Get( "vr_flat_screen", "0", CVAR_ARCHIVE, "1 shows the game on a flat screen in front of you instead of around you. The controllers only point and click then, like in a menu" );
    vr_hud_level = Cvar_Get( "vr_hud_level", "1", CVAR_ARCHIVE, "1 keeps the HUD, text, and camera-facing sprites level when the head rolls, 0 lets them roll with the head" );
#endif

    //Not to be changed by users, as it will be overwritten anyway
	vr_stereo_side = Cvar_Get( "vr_stereo_side", "0", CVAR_READ_ONLY, "Eye being drawn" );

	//Set up backpack weapon string (this depends on the game)
	g_pszBackpackWeapon = getenv("VR_BACKPACK_WEAPON");
	if (g_pszBackpackWeapon == NULL)
	{
		g_pszBackpackWeapon = "weapon_crowbar";
	}
}


#ifdef L1VR_NATIVE_FRAME
void VR_FrameTurn(const ovrInputStateTrackedRemote *controller)
{
	const bool playing = controller && cls.state == ca_active && !cl.refdef.paused &&
		!cl.refdef.intermission && !cls.disable_screen && gAppState.Focused;
	const bool smooth = vr_smoothturn->value != 0;
	const float delta = VrFrameMap_Turn(&turn, playing ? gAppState.FrameState.predictedDisplayTime : 0,
		playing ? controller->Joystick.x : 0, smooth, vr_smooth_turn_speed->value, vr_turn_angle->value);
	player_moving |= smooth && delta != 0;
	snapTurn += delta;
	if (snapTurn > 180.0f) snapTurn -= 360.0f;
	if (snapTurn < -180.0f) snapTurn += 360.0f;
}
#endif

void VR_HandleControllerInput() {
	TBXR_UpdateControllers();
#ifdef L1VR_NATIVE_FRAME
	// Menus and one-controller schemes bypass VR_FrameTurn entirely.
	static int server, scheme;
	if (VR_UseScreenLayer() || server != cl.servercount || scheme != vr_control_scheme->integer)
		turn = (frameTurn_t){0};
	server = cl.servercount;
	scheme = vr_control_scheme->integer;
#endif
	
	//Call additional control schemes here
	switch (vr_control_scheme->integer)
	{
		case RIGHT_HANDED_DEFAULT:
			HandleInput_Default(&rightTrackedRemoteState_new, &rightTrackedRemoteState_old, &rightRemoteTracking_new,
								&leftTrackedRemoteState_new, &leftTrackedRemoteState_old, &leftRemoteTracking_new,
								xrButton_A, xrButton_B, xrButton_X, xrButton_Y);
			break;
		case RIGHT_HANDED_ALT:
			HandleInput_Alt(&rightTrackedRemoteState_new, &rightTrackedRemoteState_old, &rightRemoteTracking_new,
							&leftTrackedRemoteState_new, &leftTrackedRemoteState_old, &leftRemoteTracking_new,
							xrButton_A, xrButton_B, xrButton_X, xrButton_Y);
			break;
		case RIGHT_HANDED_ALT2:
			HandleInput_Alt2(&rightTrackedRemoteState_new, &rightTrackedRemoteState_old, &rightRemoteTracking_new,
							&leftTrackedRemoteState_new, &leftTrackedRemoteState_old, &leftRemoteTracking_new,
							xrButton_A, xrButton_B, xrButton_X, xrButton_Y);
			break;
		case ONE_CONTROLLER_RIGHT:
			HandleInput_OneController(&rightTrackedRemoteState_new, &rightTrackedRemoteState_old, &rightRemoteTracking_new,
							&leftTrackedRemoteState_new, &leftTrackedRemoteState_old, &leftRemoteTracking_new,
							xrButton_A, xrButton_B, xrButton_X, xrButton_Y);
			break;
		case LEFT_HANDED_DEFAULT:
			HandleInput_Default(&leftTrackedRemoteState_new, &leftTrackedRemoteState_old, &leftRemoteTracking_new,
								&rightTrackedRemoteState_new, &rightTrackedRemoteState_old, &rightRemoteTracking_new,
								xrButton_X, xrButton_Y, xrButton_A, xrButton_B);
			break;
		case LEFT_HANDED_ALT:
			HandleInput_Alt(&leftTrackedRemoteState_new, &leftTrackedRemoteState_old, &leftRemoteTracking_new,
							 &rightTrackedRemoteState_new, &rightTrackedRemoteState_old, &rightRemoteTracking_new,
							 xrButton_X, xrButton_Y, xrButton_A, xrButton_B);
			break;
		case LEFT_HANDED_ALT_2:
			HandleInput_Alt2(&leftTrackedRemoteState_new, &leftTrackedRemoteState_old, &leftRemoteTracking_new,
							&rightTrackedRemoteState_new, &rightTrackedRemoteState_old, &rightRemoteTracking_new,
							xrButton_X, xrButton_Y, xrButton_A, xrButton_B);
			break;
		case ONE_CONTROLLER_LEFT:
			HandleInput_OneController(&leftTrackedRemoteState_new, &leftTrackedRemoteState_old, &leftRemoteTracking_new,
							&rightTrackedRemoteState_new, &rightTrackedRemoteState_old, &rightRemoteTracking_new,
							xrButton_X, xrButton_Y, xrButton_A, xrButton_B);
			break;
	}
}

#ifdef L1VR_NATIVE_FRAME
int main(int count, char **args)
{
    argc = count;
    argv = args;
#else
void * AppThreadFunction( void * parm )
{
	gAppThread = (ovrAppThread *) parm;

	java.Vm = gAppThread->JavaVm;
	(*java.Vm)->AttachCurrentThread( java.Vm, &java.Env, NULL );
	java.ActivityObject = gAppThread->ActivityObject;

	prctl( PR_SET_NAME, (long)"AppThreadFunction", 0, 0, 0 );
#endif

	xash_initialised = false;
	

	TBXR_InitialiseOpenXR();

	Host_Main(argc, (const char**)argv, "valve", false, NULL);

	VR_Init();

	TBXR_EnterVR();
#ifdef L1VR_STEAM_FRAME
	{
		// the eye image size, from vr_resolution_scale (the engine set up its screen before it was known)
		extern void R_ChangeDisplaySettingsFast( int width, int height );
		TBXR_SetEyeScale( vr_resolution_scale->value );
		R_ChangeDisplaySettingsFast( (int)gAppState.Width, (int)gAppState.Height );
	}
#endif
	TBXR_InitRenderer();
	TBXR_InitActions();
	TBXR_WaitForSessionActive();

#ifndef L1VR_NATIVE_FRAME
	chdir(L1VR_DATA_DIR);
#endif

	bool destroyed = false;
	while (!destroyed)
	{
		//We are now shutting down
		if (runStatus == 0)
		{
			destroyed = true;
		}
		else
		{
			TBXR_FrameSetup();

#ifdef L1VR_STEAM_FRAME
			{
				//The positional movement scaling goes by vr_refresh. SteamVR picks the rate for
				//the app, so take it from the frame period rather than from what's on offer.
				static int lastRate = 0;
				const XrDuration period = gAppState.FrameState.predictedDisplayPeriod;
				const int rate = period > 0 ? (int)(1e9 / (double)period + 0.5) : 0;
				if (rate > 0 && rate != lastRate)
				{
					char text[16];
					Q_snprintf(text, sizeof(text), "%d", rate);
					Cvar_Set2("vr_refresh", text, true);
					ALOGI("[openxr] frame period %.2f ms, vr_refresh %s", period / 1e6, text);
					lastRate = rate;
				}
			}
			if (!TBXR_ShouldRender())
			{
				//Standby: keep the frame loop going, but the game waits too
				TBXR_submitFrame();
				continue;
			}
#endif

			//Call the game drawing code to populate the cylinder layer texture
			//if we are now shutting down, drop out here
			if (isHostAlive())
			{
				//Seed the random number generator the same for each eye to ensure electricity is drawn the same
				int lSeed = rand();

				//Set everything up
				Host_BeginFrame();

#ifdef L1VR_NATIVE_FRAME
				scopeForPair = isScopeEngaged();
				drawingPair = true;
#endif
				// Render the eye images.
				for (int eye = 0; eye < ovrMaxNumEyes && isHostAlive(); eye++)
				{
					if (!TBXR_prepareEyeBuffer(eye))
						break;

					if (gAppState.FrameState.shouldRender)
					{
						if (isScopeEngaged())
						{
							//Now do the drawing for this eye - Force the set as it is a "read only" cvar
							char buffer[5];
							Q_snprintf(buffer, 5, "%i", eye + 2);
							Cvar_Set2("vr_stereo_side", buffer, true);
						}
						else
						{
							//Now do the drawing for this eye - Force the set as it is a "read only" cvar
							char buffer[5];
							Q_snprintf(buffer, 5, "%i", eye);
							Cvar_Set2("vr_stereo_side", buffer, true);
						}


						//Sow the seed
						COM_SetRandomSeed(lSeed);

						Host_Frame();
					}

					//Hacky edge stuff that should really be done better
					{
						ovrRenderer *renderer = &gAppState.Renderer;
						ovrFramebuffer *frameBuffer = &(renderer->FrameBuffer[eye]);

						GL( glEnable( GL_SCISSOR_TEST ) );
						GL( glViewport( 0, 0, frameBuffer->Width, frameBuffer->Height ) );

						// Explicitly clear the border texels to black because OpenGL-ES does not support GL_CLAMP_TO_BORDER.
						// Clear to fully opaque black.
						GL( glClearColor( 0.0f, 0.0f, 0.0f, 1.0f ) );

						//Glide comfort mask in and out
#ifdef L1VR_NATIVE_FRAME
						const float currentVLevel = fmaxf(vignette, scopeMask);
#else
						static float currentVLevel = 0.0f;

						//Hack to surround scope sight with blackness
						const float scopeSize = 0.75;
						if (isScopeEngaged())
						{
							if (currentVLevel < scopeSize)
								currentVLevel += scopeSize * 0.05;
						}
						else if (player_moving && vr_comfort_mask->value > 0.0f)
						{
							if (currentVLevel <  vr_comfort_mask->value)
								currentVLevel += vr_comfort_mask->value * 0.05;
						} else{
							float v = (vr_comfort_mask->value == 0) ? scopeSize : vr_comfort_mask->value;
							if (currentVLevel >  0.0f)
								currentVLevel -= v * 0.05;
						}

#endif
						bool useMask = (currentVLevel > 0.0f && currentVLevel <= 1.0f);

						float left, right, bottom, top;
						if (useMask)
						{
							//Centre the aperture on the optical axis, not on the middle of the
							//buffer, so it lines up with the vignette quad the engine draws
							//through the shifted 2D ortho. glScissor is y-up, so dy is negated.
							float dx, dy;
							VR_Get2DOffset(eye, frameBuffer->Width, frameBuffer->Height, &dx, &dy);

							float cx = (frameBuffer->Width / 2.0f) + dx;
							float cy = (frameBuffer->Height / 2.0f) - dy;
							float hw = (frameBuffer->Width / 2.0f) * (1.0f - currentVLevel);
							float hh = (frameBuffer->Height / 2.0f) * (1.0f - currentVLevel);

							left = cx - hw;
							right = frameBuffer->Width - (cx + hw);
							bottom = cy - hh;
							top = frameBuffer->Height - (cy + hh);

							if (left < 0.0f) left = 0.0f;
							if (right < 0.0f) right = 0.0f;
							if (bottom < 0.0f) bottom = 0.0f;
							if (top < 0.0f) top = 0.0f;
						}
						else
						{
							//Border texels only - these stay on the real buffer edges
							left = right = bottom = top = 1;
						}

						// bottom
						GL( glScissor( 0, 0, frameBuffer->Width, bottom ) );
						GL( glClear( GL_COLOR_BUFFER_BIT ) );
						// top
						GL( glScissor( 0, frameBuffer->Height - top, frameBuffer->Width, top ) );
						GL( glClear( GL_COLOR_BUFFER_BIT ) );
						// left
						GL( glScissor( 0, 0, left, frameBuffer->Height ) );
						GL( glClear( GL_COLOR_BUFFER_BIT ) );
						// right
						GL( glScissor( frameBuffer->Width - right, 0, right, frameBuffer->Height ) );
						GL( glClear( GL_COLOR_BUFFER_BIT ) );


						GL( glScissor( 0, 0, 0, 0 ) );
						GL( glDisable( GL_SCISSOR_TEST ) );
					}

					TBXR_finishEyeBuffer(eye);
#ifdef L1VR_NATIVE_FRAME
					// A menu or cinema quad only uses the first swapchain.
					if (VR_UseScreenLayer()) break;
#endif
				}

#ifdef L1VR_NATIVE_FRAME
				CL_FinishVRFrame();
#endif
				Host_EndFrame();

				TBXR_submitFrame();
#ifdef L1VR_NATIVE_FRAME
				layerLocked = drawingPair = false;
#endif
			}
		}
	}

	{
	    //Make sure we actually shutdown
	    Host_Shutdown( );

		TBXR_LeaveVR();

		//Ask Java to shut down
		VR_Shutdown();

		exit(0); // in case Java doesn't do the job
	}

#ifdef L1VR_NATIVE_FRAME
    return 0;
#else
	return NULL;
#endif
}

#ifdef L1VR_NATIVE_FRAME
void VR_Shutdown(void)
{
    L1VR_exit(0);
}
#else
/*
================================================================================

Activity lifecycle

================================================================================
*/


jmethodID android_shutdown;
static JavaVM *jVM;
static jobject jniCallbackObj=0;

int JNI_OnLoad(JavaVM* vm, void* reserved)
{
	JNIEnv *env;
	//jni_shutdown needs this, nothing else sets it
	jVM = vm;
	if((*vm)->GetEnv(vm, (void**) &env, JNI_VERSION_1_4) != JNI_OK)
	{
		ALOGE("Failed JNI_OnLoad");
		return -1;
	}

	return JNI_VERSION_1_4;
}

void jni_shutdown()
{
	ALOGV("Calling: jni_shutdown");
	JNIEnv *env;
	jobject tmp;
	if (((*jVM)->GetEnv(jVM, (void**) &env, JNI_VERSION_1_4))<0)
	{
		(*jVM)->AttachCurrentThread( jVM, &env, NULL );
	}
	return (*env)->CallVoidMethod(env, jniCallbackObj, android_shutdown);
}

void VR_Shutdown()
{
    jni_shutdown();
}

JNIEXPORT jlong JNICALL Java_com_drbeef_lambda1vr_GLES3JNILib_onCreate( JNIEnv * env, jclass activityClass, jobject activity,
																	   jstring commandLineParams)
{
	ALOGV( "    GLES3JNILib::onCreate()" );

	/* the global arg_xxx structs are initialised within the argtable */
	void *argtable[] = {
			ss   = arg_dbl0("s", "supersampling", "<double>", "super sampling value (e.g. 1.0)"),
            cpu   = arg_int0("c", "cpu", "<int>", "CPU perf index 1-3 (default: 2)"),
            gpu   = arg_int0("g", "gpu", "<int>", "GPU perf index 1-3 (default: 3)"),
			msaa   = arg_int0("m", "msaa", "<int>", "MSAA (default: 4)"),
			end     = arg_end(20)
	};

	jboolean iscopy;
	const char *arg = (*env)->GetStringUTFChars(env, commandLineParams, &iscopy);

	char *cmdLine = NULL;
	if (arg && strlen(arg))
	{
		cmdLine = strdup(arg);
	}

	(*env)->ReleaseStringUTFChars(env, commandLineParams, arg);

	ALOGV("Command line %s", cmdLine);
	argv = malloc(sizeof(char*) * 255);
	argc = ParseCommandLine(strdup(cmdLine), argv);

	/* verify the argtable[] entries were allocated sucessfully */
	if (arg_nullcheck(argtable) == 0) {
		/* Parse the command line as defined by argtable[] */
		arg_parse(argc, argv, argtable);

        if (ss->count > 0 && ss->dval[0] > 0.0)
        {
            SS_MULTIPLIER = ss->dval[0];
        }
	}

	initialize_gl4es();

	ovrAppThread * appThread = (ovrAppThread *) malloc( sizeof( ovrAppThread ) );
	ovrAppThread_Create( appThread, env, activity, activityClass );

	surfaceMessageQueue_Enable(&appThread->MessageQueue, true);
	surfaceMessage message;
	surfaceMessage_Init(&message, MESSAGE_ON_CREATE, MQ_WAIT_PROCESSED);
	surfaceMessageQueue_PostMessage(&appThread->MessageQueue, &message);

	return (jlong)((size_t)appThread);
}


JNIEXPORT void JNICALL Java_com_drbeef_lambda1vr_GLES3JNILib_onStart( JNIEnv * env, jobject obj, jlong handle, jobject obj1)
{
	ALOGV( "    GLES3JNILib::onStart()" );

	jniCallbackObj = (jobject)((*env)->NewGlobalRef(env, obj1));
	jclass callbackClass = (*env)->GetObjectClass(env, jniCallbackObj);
	android_shutdown = (*env)->GetMethodID(env, callbackClass,"shutdown","()V");

	ovrAppThread * appThread = (ovrAppThread *)((size_t)handle);
	surfaceMessage message;
	surfaceMessage_Init( &message, MESSAGE_ON_START, MQ_WAIT_PROCESSED );
	surfaceMessageQueue_PostMessage( &appThread->MessageQueue, &message );
}

JNIEXPORT void JNICALL Java_com_drbeef_lambda1vr_GLES3JNILib_onResume( JNIEnv * env, jobject obj, jlong handle )
{
	ALOGV( "    GLES3JNILib::onResume()" );
	ovrAppThread * appThread = (ovrAppThread *)((size_t)handle);
	surfaceMessage message;
	surfaceMessage_Init( &message, MESSAGE_ON_RESUME, MQ_WAIT_PROCESSED );
	surfaceMessageQueue_PostMessage( &appThread->MessageQueue, &message );
}

JNIEXPORT void JNICALL Java_com_drbeef_lambda1vr_GLES3JNILib_onPause( JNIEnv * env, jobject obj, jlong handle )
{
	ALOGV( "    GLES3JNILib::onPause()" );
	ovrAppThread * appThread = (ovrAppThread *)((size_t)handle);
	surfaceMessage message;
	surfaceMessage_Init( &message, MESSAGE_ON_PAUSE, MQ_WAIT_PROCESSED );
	surfaceMessageQueue_PostMessage( &appThread->MessageQueue, &message );
}

JNIEXPORT void JNICALL Java_com_drbeef_lambda1vr_GLES3JNILib_onStop( JNIEnv * env, jobject obj, jlong handle )
{
	ALOGV( "    GLES3JNILib::onStop()" );
	ovrAppThread * appThread = (ovrAppThread *)((size_t)handle);
	surfaceMessage message;
	surfaceMessage_Init( &message, MESSAGE_ON_STOP, MQ_WAIT_PROCESSED );
	surfaceMessageQueue_PostMessage( &appThread->MessageQueue, &message );
}

JNIEXPORT void JNICALL Java_com_drbeef_lambda1vr_GLES3JNILib_onDestroy( JNIEnv * env, jobject obj, jlong handle )
{
	ALOGV( "    GLES3JNILib::onDestroy()" );
	ovrAppThread * appThread = (ovrAppThread *)((size_t)handle);
	surfaceMessage message;
	surfaceMessage_Init( &message, MESSAGE_ON_DESTROY, MQ_WAIT_PROCESSED );
	surfaceMessageQueue_PostMessage( &appThread->MessageQueue, &message );
	surfaceMessageQueue_Enable( &appThread->MessageQueue, false );

	ovrAppThread_Destroy( appThread, env );
	free( appThread );
}

/*
================================================================================

Surface lifecycle

================================================================================
*/

JNIEXPORT void JNICALL Java_com_drbeef_lambda1vr_GLES3JNILib_onSurfaceCreated( JNIEnv * env, jobject obj, jlong handle, jobject surface )
{
	ALOGV( "    GLES3JNILib::onSurfaceCreated()" );
	ovrAppThread * appThread = (ovrAppThread *)((size_t)handle);

	ANativeWindow * newNativeWindow = ANativeWindow_fromSurface( env, surface );
	if ( ANativeWindow_getWidth( newNativeWindow ) < ANativeWindow_getHeight( newNativeWindow ) )
	{
		// An app that is relaunched after pressing the home button gets an initial surface with
		// the wrong orientation even though android:screenOrientation="landscape" is set in the
		// manifest. The choreographer callback will also never be called for this surface because
		// the surface is immediately replaced with a new surface with the correct orientation.
		ALOGE( "        Surface not in landscape mode!" );
	}

	ALOGV( "        NativeWindow = ANativeWindow_fromSurface( env, surface )" );
	appThread->NativeWindow = newNativeWindow;
	surfaceMessage message;
	surfaceMessage_Init( &message, MESSAGE_ON_SURFACE_CREATED, MQ_WAIT_PROCESSED );
	surfaceMessage_SetPointerParm( &message, 0, appThread->NativeWindow );
	surfaceMessageQueue_PostMessage( &appThread->MessageQueue, &message );
}

JNIEXPORT void JNICALL Java_com_drbeef_lambda1vr_GLES3JNILib_onSurfaceChanged( JNIEnv * env, jobject obj, jlong handle, jobject surface )
{
	ALOGV( "    GLES3JNILib::onSurfaceChanged()" );
	ovrAppThread * appThread = (ovrAppThread *)((size_t)handle);

	ANativeWindow * newNativeWindow = ANativeWindow_fromSurface( env, surface );
	if ( ANativeWindow_getWidth( newNativeWindow ) < ANativeWindow_getHeight( newNativeWindow ) )
	{
		// An app that is relaunched after pressing the home button gets an initial surface with
		// the wrong orientation even though android:screenOrientation="landscape" is set in the
		// manifest. The choreographer callback will also never be called for this surface because
		// the surface is immediately replaced with a new surface with the correct orientation.
		ALOGE( "        Surface not in landscape mode!" );
	}

	if ( newNativeWindow != appThread->NativeWindow )
	{
		if ( appThread->NativeWindow != NULL )
		{
			surfaceMessage message;
			surfaceMessage_Init( &message, MESSAGE_ON_SURFACE_DESTROYED, MQ_WAIT_PROCESSED );
			surfaceMessageQueue_PostMessage( &appThread->MessageQueue, &message );
			ALOGV( "        ANativeWindow_release( NativeWindow )" );
			ANativeWindow_release( appThread->NativeWindow );
			appThread->NativeWindow = NULL;
		}
		if ( newNativeWindow != NULL )
		{
			ALOGV( "        NativeWindow = ANativeWindow_fromSurface( env, surface )" );
			appThread->NativeWindow = newNativeWindow;
			surfaceMessage message;
			surfaceMessage_Init( &message, MESSAGE_ON_SURFACE_CREATED, MQ_WAIT_PROCESSED );
			surfaceMessage_SetPointerParm( &message, 0, appThread->NativeWindow );
			surfaceMessageQueue_PostMessage( &appThread->MessageQueue, &message );
		}
	}
	else if ( newNativeWindow != NULL )
	{
		ANativeWindow_release( newNativeWindow );
	}
}

JNIEXPORT void JNICALL Java_com_drbeef_lambda1vr_GLES3JNILib_onSurfaceDestroyed( JNIEnv * env, jobject obj, jlong handle )
{
	ALOGV( "    GLES3JNILib::onSurfaceDestroyed()" );
	ovrAppThread * appThread = (ovrAppThread *)((size_t)handle);
	surfaceMessage message;
	surfaceMessage_Init( &message, MESSAGE_ON_SURFACE_DESTROYED, MQ_WAIT_PROCESSED );
	surfaceMessageQueue_PostMessage( &appThread->MessageQueue, &message );
	ALOGV( "        ANativeWindow_release( NativeWindow )" );
	ANativeWindow_release( appThread->NativeWindow );
	appThread->NativeWindow = NULL;
}
#endif
