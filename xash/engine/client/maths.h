#include "common.h"
#include "client.h"
#include "const.h"
#include "entity_types.h"
#include "gl_local.h"
#include "vgui_draw.h"

#include "touch.h" // IN_TouchDraw( )
#include "joyinput.h" // Joy_DrawOnScreenKeyboard( )
#ifdef XASH_IMGUI
#include "imgui_impl_xash.h"
#endif


#include "mathlib.h"
#include "r_studioint.h"
#include "studio.h" 
#include "pm_local.h"
#include "cl_tent.h"

#include <math.h>

#define F_PI (float)3.14159265358979323846

inline static int Rint(float x)
{
	return (int)((x < 0) ? (x - 0.5f) : (x + 0.5f));
}

inline static float Degrees(float rad)
{
	return rad * (180.0f / F_PI);
}

inline static float Radians(float deg)
{
	return deg * (F_PI / 180.0f);
}

inline static void AngleLerp(const vec3_t a, const vec3_t b, float t, vec3_t dst)
{
	/* crappy but it's fast */
	int i;
	float dt;

	for (i = 0; i < 3; i++)
	{
		dt = b[i] - a[i];

		if (dt < -180)
			dt += 360;
		else if (dt > 180)
			dt -= 360;

		dst[i] = a[i] + t * dt;
	}
}

#define MAX(a, b) (((a) > (b)) ? (a) : (b))
#define MIN(a, b) (((a) < (b)) ? (a) : (b))
#define CLAMP(a, b, c) (((a) > (c)) ? (c) : (((a) < (b)) ? (b) : (a)))