#include "hud.h"
#include "cl_util.h"
#include "const.h"
#include "pm_shared.h"
#include "com_weapons.h"
#include "csldr_crosshair.h"
#include "csldr_fov.h"

#ifndef HIDEHUD_CROSSHAIR
#define HIDEHUD_CROSSHAIR (1 << 6)
#endif

#include <math.h>

extern int g_iUser1;

enum CsldrWeaponId
{
	CSLDR_WEAPON_NONE = 0,
	CSLDR_WEAPON_P228,
	CSLDR_WEAPON_GLOCK,
	CSLDR_WEAPON_SCOUT,
	CSLDR_WEAPON_HEGRENADE,
	CSLDR_WEAPON_XM1014,
	CSLDR_WEAPON_C4,
	CSLDR_WEAPON_MAC10,
	CSLDR_WEAPON_AUG,
	CSLDR_WEAPON_SMOKEGRENADE,
	CSLDR_WEAPON_ELITE,
	CSLDR_WEAPON_FIVESEVEN,
	CSLDR_WEAPON_UMP45,
	CSLDR_WEAPON_SG550,
	CSLDR_WEAPON_GALIL,
	CSLDR_WEAPON_FAMAS,
	CSLDR_WEAPON_USP,
	CSLDR_WEAPON_GLOCK18,
	CSLDR_WEAPON_AWP,
	CSLDR_WEAPON_MP5N,
	CSLDR_WEAPON_M249,
	CSLDR_WEAPON_M3,
	CSLDR_WEAPON_M4A1,
	CSLDR_WEAPON_TMP,
	CSLDR_WEAPON_G3SG1,
	CSLDR_WEAPON_FLASHBANG,
	CSLDR_WEAPON_DEAGLE,
	CSLDR_WEAPON_SG552,
	CSLDR_WEAPON_AK47,
	CSLDR_WEAPON_KNIFE,
	CSLDR_WEAPON_P90
};

static cvar_t *xhair_enable = NULL;

static cvar_t *xhair_gap = NULL;
static cvar_t *xhair_size = NULL;
static cvar_t *xhair_thick = NULL;
static cvar_t *xhair_pad = NULL;
static cvar_t *xhair_dot = NULL;
static cvar_t *xhair_t = NULL;
static cvar_t *xhair_dynamic_scale = NULL;
static cvar_t *xhair_gap_useweaponvalue = NULL;
static cvar_t *xhair_dynamic_move = NULL;

static cvar_t *xhair_color_r = NULL;
static cvar_t *xhair_color_g = NULL;
static cvar_t *xhair_color_b = NULL;
static cvar_t *xhair_alpha = NULL;
static cvar_t *xhair_additive = NULL;

void CSLDR_CrosshairInit(void)
{
	xhair_enable = CVAR_CREATE("xhair_enable", "0", FCVAR_ARCHIVE);

	xhair_gap = CVAR_CREATE("xhair_gap", "0", FCVAR_ARCHIVE);
	xhair_size = CVAR_CREATE("xhair_size", "4", FCVAR_ARCHIVE);
	xhair_thick = CVAR_CREATE("xhair_thick", "0", FCVAR_ARCHIVE);
	xhair_pad = CVAR_CREATE("xhair_pad", "0", FCVAR_ARCHIVE);
	xhair_dot = CVAR_CREATE("xhair_dot", "0", FCVAR_ARCHIVE);
	xhair_t = CVAR_CREATE("xhair_t", "0", FCVAR_ARCHIVE);
	xhair_dynamic_scale = CVAR_CREATE("xhair_dynamic_scale", "0", FCVAR_ARCHIVE);
	xhair_gap_useweaponvalue = CVAR_CREATE("xhair_gap_useweaponvalue", "0", FCVAR_ARCHIVE);
	xhair_dynamic_move = CVAR_CREATE("xhair_dynamic_move", "1", FCVAR_ARCHIVE);

	xhair_color_r = CVAR_CREATE("xhair_color_r", "0", FCVAR_ARCHIVE);
	xhair_color_g = CVAR_CREATE("xhair_color_g", "1", FCVAR_ARCHIVE);
	xhair_color_b = CVAR_CREATE("xhair_color_b", "0", FCVAR_ARCHIVE);
	xhair_alpha = CVAR_CREATE("xhair_alpha", "1", FCVAR_ARCHIVE);
	xhair_additive = CVAR_CREATE("xhair_additive", "0", FCVAR_ARCHIVE);
}

bool CSLDR_CrosshairEnabled(void)
{
	return xhair_enable && xhair_enable->value != 0.0f;
}

static inline int CsldrRint(float x)
{
	return (int)((x < 0.0f) ? (x - 0.5f) : (x + 0.5f));
}

static inline int ClampByte(float v)
{
	int iv = CsldrRint(v * 255.0f);
	if (iv < 0)
		return 0;
	if (iv > 255)
		return 255;
	return iv;
}

static int ScaleForRes(float value, int height)
{
	// "default" resolution is 640x480
	return CsldrRint(value * ((float)height / 480.0f));
}

typedef void (*pfnFill_t)(int x, int y, int w, int h, int r, int g, int b, int a);

static void DrawCrosshairSection(pfnFill_t pfnFill, int x0, int y0, int x1, int y1, int r, int g, int b, int a)
{
	int w = x1 - x0;
	int h = y1 - y0;
	if (w > 0 && h > 0)
		pfnFill(x0, y0, w, h, r, g, b, a);
}

static void DrawCrosshairPadding(int pad, int x0, int y0, int x1, int y1, int a)
{
	if (pad <= 0 || x1 <= x0 || y1 <= y0)
		return;

	int w = x1 - x0;
	int h = y1 - y0;

	// top, bottom, left, right border strips without overlapping the inner rectangle
	gEngfuncs.pfnFillRGBABlend(x0 - pad, y0 - pad, w + pad * 2, pad, 0, 0, 0, a);
	gEngfuncs.pfnFillRGBABlend(x0 - pad, y1, w + pad * 2, pad, 0, 0, 0, a);
	gEngfuncs.pfnFillRGBABlend(x0 - pad, y0, pad, h, 0, 0, 0, a);
	gEngfuncs.pfnFillRGBABlend(x1, y0, pad, h, 0, 0, 0, a);
}

enum
{
	CSLDR_ACCURACY_NONE = 0,
	CSLDR_ACCURACY_JUMP = (1 << 0),
	CSLDR_ACCURACY_RUN = (1 << 1),
	CSLDR_ACCURACY_DUCK = (1 << 2),
	CSLDR_ACCURACY_INACCURATE = (1 << 3),
	CSLDR_ACCURACY_VERY_INACCURATE = (1 << 4)
};

static int CSLDR_GetWeaponAccuracyFlags(int weaponId)
{
	switch (weaponId)
	{
	case CSLDR_WEAPON_P228:
	case CSLDR_WEAPON_FIVESEVEN:
	case CSLDR_WEAPON_DEAGLE:
		return (CSLDR_ACCURACY_DUCK | CSLDR_ACCURACY_RUN | CSLDR_ACCURACY_JUMP);

	case CSLDR_WEAPON_MAC10:
	case CSLDR_WEAPON_UMP45:
	case CSLDR_WEAPON_MP5N:
	case CSLDR_WEAPON_TMP:
		return CSLDR_ACCURACY_JUMP;

	case CSLDR_WEAPON_AUG:
	case CSLDR_WEAPON_GALIL:
	case CSLDR_WEAPON_M249:
	case CSLDR_WEAPON_SG552:
	case CSLDR_WEAPON_AK47:
	case CSLDR_WEAPON_P90:
		return (CSLDR_ACCURACY_RUN | CSLDR_ACCURACY_JUMP);

	case CSLDR_WEAPON_FAMAS:
		return (g_iWeaponFlags & WPNSTATE_FAMAS_BURST_MODE)
			? (CSLDR_ACCURACY_VERY_INACCURATE | CSLDR_ACCURACY_RUN | CSLDR_ACCURACY_JUMP)
			: (CSLDR_ACCURACY_RUN | CSLDR_ACCURACY_JUMP);

	case CSLDR_WEAPON_USP:
		return (g_iWeaponFlags & WPNSTATE_USP_SILENCED)
			? (CSLDR_ACCURACY_INACCURATE | CSLDR_ACCURACY_DUCK | CSLDR_ACCURACY_RUN | CSLDR_ACCURACY_JUMP)
			: (CSLDR_ACCURACY_DUCK | CSLDR_ACCURACY_RUN | CSLDR_ACCURACY_JUMP);

	case CSLDR_WEAPON_GLOCK18:
		return (g_iWeaponFlags & WPNSTATE_GLOCK18_BURST_MODE)
			? (CSLDR_ACCURACY_VERY_INACCURATE | CSLDR_ACCURACY_DUCK | CSLDR_ACCURACY_RUN | CSLDR_ACCURACY_JUMP)
			: (CSLDR_ACCURACY_DUCK | CSLDR_ACCURACY_RUN | CSLDR_ACCURACY_JUMP);

	case CSLDR_WEAPON_M4A1:
		return (g_iWeaponFlags & WPNSTATE_M4A1_SILENCED)
			? (CSLDR_ACCURACY_INACCURATE | CSLDR_ACCURACY_RUN | CSLDR_ACCURACY_JUMP)
			: (CSLDR_ACCURACY_RUN | CSLDR_ACCURACY_JUMP);
	}

	return CSLDR_ACCURACY_NONE;
}

#define MAX_XHAIR_GAP 15.0f

static float GetCrosshairGap(int weaponId)
{
	static float xhairGap = 0.0f;
	static int lastShotsFired = 0;
	static float xhairPrevTime = 0.0f;
	float minGap, deltaGap;

	switch (weaponId)
	{
	case CSLDR_WEAPON_P228:
	case CSLDR_WEAPON_HEGRENADE:
	case CSLDR_WEAPON_SMOKEGRENADE:
	case CSLDR_WEAPON_FIVESEVEN:
	case CSLDR_WEAPON_USP:
	case CSLDR_WEAPON_GLOCK18:
	case CSLDR_WEAPON_AWP:
	case CSLDR_WEAPON_FLASHBANG:
	case CSLDR_WEAPON_DEAGLE:
		minGap = 8.0f;
		deltaGap = 3.0f;
		break;

	case CSLDR_WEAPON_SCOUT:
	case CSLDR_WEAPON_SG550:
	case CSLDR_WEAPON_SG552:
		minGap = 5.0f;
		deltaGap = 3.0f;
		break;

	case CSLDR_WEAPON_XM1014:
		minGap = 9.0f;
		deltaGap = 4.0f;
		break;

	case CSLDR_WEAPON_C4:
	case CSLDR_WEAPON_UMP45:
	case CSLDR_WEAPON_M249:
		minGap = 6.0f;
		deltaGap = 3.0f;
		break;

	case CSLDR_WEAPON_MAC10:
		minGap = 9.0f;
		deltaGap = 3.0f;
		break;

	case CSLDR_WEAPON_AUG:
		minGap = 3.0f;
		deltaGap = 3.0f;
		break;

	case CSLDR_WEAPON_MP5N:
		minGap = 6.0f;
		deltaGap = 2.0f;
		break;

	case CSLDR_WEAPON_M3:
		minGap = 8.0f;
		deltaGap = 6.0f;
		break;

	case CSLDR_WEAPON_TMP:
	case CSLDR_WEAPON_KNIFE:
	case CSLDR_WEAPON_P90:
		minGap = 7.0f;
		deltaGap = 3.0f;
		break;

	case CSLDR_WEAPON_G3SG1:
		minGap = 6.0f;
		deltaGap = 4.0f;
		break;

	case CSLDR_WEAPON_AK47:
		minGap = 4.0f;
		deltaGap = 4.0f;
		break;

	default:
		minGap = 4.0f;
		deltaGap = 3.0f;
		break;
	}

	if (!xhair_gap_useweaponvalue->value)
		minGap = 4.0f;

	float baseMinGap = minGap;
	float absMinGap = baseMinGap * 0.5f;

	int flags = CSLDR_GetWeaponAccuracyFlags(weaponId);
	if (xhair_dynamic_move->value && flags)
	{
		if (!(g_iPlayerFlags & FL_ONGROUND) && (flags & CSLDR_ACCURACY_JUMP))
		{
			minGap *= 2.0f;
		}
		else if ((g_iPlayerFlags & FL_DUCKING) && (flags & CSLDR_ACCURACY_DUCK))
		{
			minGap *= 0.5f;
		}
		else
		{
			float runLimit;

			switch (weaponId)
			{
			case CSLDR_WEAPON_AUG:
			case CSLDR_WEAPON_GALIL:
			case CSLDR_WEAPON_FAMAS:
			case CSLDR_WEAPON_M249:
			case CSLDR_WEAPON_M4A1:
			case CSLDR_WEAPON_SG552:
			case CSLDR_WEAPON_AK47:
				runLimit = 140.0f;
				break;

			case CSLDR_WEAPON_P90:
				runLimit = 170.0f;
				break;

			default:
				runLimit = 0.0f;
				break;
			}

			if (g_flPlayerSpeed > runLimit && (flags & CSLDR_ACCURACY_RUN))
				minGap *= 1.5f;
		}

		if (flags & CSLDR_ACCURACY_INACCURATE)
			minGap *= 1.4f;

		if (flags & CSLDR_ACCURACY_VERY_INACCURATE)
			minGap *= 1.4f;

		minGap = baseMinGap + (minGap - baseMinGap) * xhair_dynamic_scale->value;
		if (minGap < absMinGap)
			minGap = absMinGap;
	}

	float clientTime = gEngfuncs.GetClientTime();
	if (xhairPrevTime > clientTime)
		xhairPrevTime = clientTime;

	float deltaTime = clientTime - xhairPrevTime;
	xhairPrevTime = clientTime;

	if (g_iShotsFired <= lastShotsFired)
	{
		// decay the crosshair as if running at 100 fps
		xhairGap -= (100.0f * deltaTime) * (0.013f * xhairGap + 0.1f);
	}
	else
	{
		xhairGap += deltaGap * xhair_dynamic_scale->value;
		if (xhairGap > MAX_XHAIR_GAP)
			xhairGap = MAX_XHAIR_GAP;
	}

	if (g_iShotsFired > 600)
		g_iShotsFired = 1;

	lastShotsFired = g_iShotsFired;

	if (xhairGap < minGap)
		xhairGap = minGap;

	return xhairGap + xhair_gap->value;
}

bool CSLDR_ShouldDrawCrosshair(int weaponId)
{
	if (!CSLDR_CrosshairEnabled())
		return false;

	if (gHUD.m_pCvarDraw && !gHUD.m_pCvarDraw->value)
		return false;

	int fov = g_csldrFovValueOriginal;

	if (gEngfuncs.IsSpectateOnly())
	{
		if (g_iUser1 != OBS_IN_EYE)
			return false;

		if (fov <= 44)
			return false;

		return true;
	}

	if (gHUD.m_iIntermission)
		return false;

	if (g_iUser1 != OBS_IN_EYE && (gHUD.m_iHideHUDDisplay & (HIDEHUD_WEAPONS | HIDEHUD_ALL)))
		return false;

	if (gHUD.m_iHideHUDDisplay & HIDEHUD_CROSSHAIR)
		return false;

	if (g_iWeaponFlags & WPNSTATE_SHIELD_DRAWN)
		return false;

	if (fov <= 54)
		return false;

	switch (weaponId)
	{
	case CSLDR_WEAPON_SCOUT:
	case CSLDR_WEAPON_SG550:
	case CSLDR_WEAPON_AWP:
	case CSLDR_WEAPON_G3SG1:
		return false;
	default:
		break;
	}

	return true;
}

void CSLDR_DrawCrosshair(int weaponId)
{
	if (!CSLDR_ShouldDrawCrosshair(weaponId))
		return;

	if (gEngfuncs.IsSpectateOnly())
		weaponId = CSLDR_WEAPON_NONE;

	int center_x = ScreenWidth / 2;
	int center_y = ScreenHeight / 2;

	int gap = ScaleForRes(GetCrosshairGap(weaponId), ScreenHeight);
	int length = ScaleForRes(xhair_size->value, ScreenHeight);
	int thickness = ScaleForRes(xhair_thick->value, ScreenHeight);
	if (thickness < 1)
		thickness = 1;

	wrect_t inner;
	inner.left = center_x - gap - thickness / 2;
	inner.right = inner.left + 2 * gap + thickness;
	inner.top = center_y - gap - thickness / 2;
	inner.bottom = inner.top + 2 * gap + thickness;

	wrect_t outer;
	outer.left = inner.left - length;
	outer.right = inner.right + length;
	outer.top = inner.top - length;
	outer.bottom = inner.bottom + length;

	int y0 = center_y - thickness / 2;
	int x0 = center_x - thickness / 2;
	int y1 = y0 + thickness;
	int x1 = x0 + thickness;

	int r = ClampByte(xhair_color_r->value);
	int g = ClampByte(xhair_color_g->value);
	int b = ClampByte(xhair_color_b->value);
	int a = ClampByte(xhair_alpha->value);

	pfnFill_t pfnFill = xhair_additive->value ? gEngfuncs.pfnFillRGBA : gEngfuncs.pfnFillRGBABlend;

	if (xhair_dot->value)
		DrawCrosshairSection(pfnFill, x0, y0, x1, y1, r, g, b, a);

	if (!xhair_t->value)
		DrawCrosshairSection(pfnFill, x0, outer.top, x1, inner.top, r, g, b, a);

	DrawCrosshairSection(pfnFill, x0, inner.bottom, x1, outer.bottom, r, g, b, a);
	DrawCrosshairSection(pfnFill, outer.left, y0, inner.left, y1, r, g, b, a);
	DrawCrosshairSection(pfnFill, inner.right, y0, outer.right, y1, r, g, b, a);

	int pad = (int)xhair_pad->value;
	if (pad > 0)
	{
		if (xhair_dot->value)
			DrawCrosshairPadding(pad, x0, y0, x1, y1, a);

		if (!xhair_t->value)
			DrawCrosshairPadding(pad, x0, outer.top, x1, inner.top, a);

		DrawCrosshairPadding(pad, x0, inner.bottom, x1, outer.bottom, a);
		DrawCrosshairPadding(pad, outer.left, y0, inner.left, y1, a);
		DrawCrosshairPadding(pad, inner.right, y0, outer.right, y1, a);
	}
}
