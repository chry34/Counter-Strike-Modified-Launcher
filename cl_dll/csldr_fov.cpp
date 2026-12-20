#include "hud.h"
#include "cl_util.h"
#include "csldr_fov.h"

#include <math.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static inline float CsldrDegrees(float rad)
{
	return rad * (180.0f / (float)M_PI);
}

static inline float CsldrRadians(float deg)
{
	return deg * ((float)M_PI / 180.0f);
}

float g_csldrFovScale = 1.0f;
int g_csldrFovValueOriginal = 90;

static float currentFov = 90.0f;
static float destFov = 90.0f;
static float initialFov = 90.0f;
static float fovTime = 0.0f;
static float fovLerp = 0.0f;

static cvar_t *fov_horplus = NULL;
static cvar_t *fov_lerp = NULL;
static cvar_t *r_adjust_fov = NULL;

void CSLDR_FovInit(void)
{
	fov_horplus = CVAR_CREATE("fov_horplus", "1", FCVAR_ARCHIVE);
	fov_lerp = CVAR_CREATE("fov_lerp", "0", FCVAR_ARCHIVE);
	r_adjust_fov = gEngfuncs.pfnGetCvarPointer("r_adjust_fov");

	float def = (gHUD.default_fov && gHUD.default_fov->value > 0.0f) ? gHUD.default_fov->value : 90.0f;
	currentFov = def;
	destFov = def;
	initialFov = def;
	g_csldrFovValueOriginal = (int)def;
	g_csldrFovScale = def / 90.0f;
	fovTime = 0.0f;
	fovLerp = 0.0f;
}

float CSLDR_GetCurrentFov(void)
{
	if (!fov_horplus || !fov_horplus->value)
		return currentFov;

	// Avoid double Hor+ scaling when Xash3D's r_adjust_fov is already active
	if (r_adjust_fov && r_adjust_fov->value)
		return currentFov;

	float w = (float)ScreenWidth;
	float h = (float)ScreenHeight;

	if (h > 0.0f && fabsf((w / h) - (4.0f / 3.0f)) > 0.001f)
		return CsldrDegrees(atanf(tanf(CsldrRadians(currentFov) * 0.5f) * (w / h * 0.75f))) * 2.0f;

	return currentFov;
}

static void SetFov(float fov)
{
	g_csldrFovScale = fov / 90.0f;
	currentFov = fov;
}

static void ForceDestFov(void)
{
	initialFov = destFov;
	SetFov(destFov);
}

static float FovInterp(float a, float b, float f)
{
	f -= 1.0f;
	return (b - a) * sqrtf(1.0f - f * f) + a;
}

void CSLDR_FovThink(void)
{
	if ((int)destFov == (int)initialFov)
		return;

	if (fovLerp <= 0.0f)
	{
		ForceDestFov();
		return;
	}

	float clientTime = gEngfuncs.GetClientTime();

	// if player disconnects and reconnects, don't break the fov
	if (clientTime < fovTime)
	{
		ForceDestFov();
		return;
	}

	float f = (clientTime - fovTime) / fovLerp;

	if (f >= 1.0f)
	{
		ForceDestFov();
		return;
	}

	if (f < 0.0f)
		f = 0.0f;

	SetFov(FovInterp(initialFov, destFov, f));
}

void CSLDR_SetFOV(int fov)
{
	if (fov < 1 || fov > 180)
		fov = (gHUD.default_fov && gHUD.default_fov->value > 0.0f) ? (int)gHUD.default_fov->value : 90;

	g_csldrFovValueOriginal = fov;

	float target = (float)fov;
	if ((int)destFov == (int)target)
		return;

	float lerp = fov_lerp ? fov_lerp->value : 0.0f;
	fovLerp = lerp;
	initialFov = currentFov;
	fovTime = gEngfuncs.GetClientTime();
	destFov = target;

	if (lerp <= 0.0f)
		ForceDestFov();
}
