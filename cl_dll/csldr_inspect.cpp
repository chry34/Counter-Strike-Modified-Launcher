#include "hud.h"
#include "cl_util.h"
#include "const.h"
#include "com_model.h"
#include "studio.h"
#include "cl_entity.h"
#include "event_api.h"

#include "csldr_inspect.h"

#include "../port/external/sdk/weapon_anims.h"
#include "../port/external/sdk/weapontype.h"

extern int g_iUser1;

static float inspectEndTime;
static float oldViewAnimTime;
static int oldViewSequence;

static int currentWeaponId = WEAPON_NONE;
static bool currentInReload = false;
static bool currentInSpecialReload = false;

void CSLDR_InspectUpdate(int weaponId, bool inReload, bool inSpecialReload)
{
	currentWeaponId = weaponId;
	currentInReload = inReload;
	currentInSpecialReload = inSpecialReload;
}

static void SetInspectTime(studiohdr_t *hdr, int seq)
{
	mstudioseqdesc_t *desc = (mstudioseqdesc_t *)((byte *)hdr + hdr->seqindex) + seq;

	float duration = (desc->fps > 0) ? (float)desc->numframes / desc->fps : 0.0f;
	inspectEndTime = gEngfuncs.GetClientTime() + duration;
}

static const int inspectAnims[] =
{
	0, /* none */
	7, /* p228 */
	13, /* glock */
	5, /* scout */
	4, /* hegrenade */
	7, /* xm1014 */
	4, /* c4 */
	6, /* mac10 */
	6, /* aug */
	4, /* smokegrenade */
	16, /* elite */
	6, /* fiveseven */
	6, /* ump45 */
	5, /* sg550 */
	6, /* galil */
	6, /* famas */
	16, /* usp */
	13, /* glock18 */
	6, /* awp */
	6, /* mp5n */
	5, /* m249 */
	7, /* m3 */
	14, /* m4a1 */
	6, /* tmp */
	5, /* g3sg1 */
	4, /* flashbang */
	6, /* deagle */
	6, /* sg552 */
	6, /* ak47 */
	8, /* knife */
	6, /* p90 */
};

static int LookupInspect(int curSequence, int weaponID)
{
	if (weaponID <= WEAPON_NONE || weaponID >= (int)(sizeof(inspectAnims) / sizeof(inspectAnims[0])))
		return -1;

	if (weaponID == WEAPON_USP)
	{
		if ((curSequence >= USP_UNSIL_IDLE) &&
			(curSequence != inspectAnims[weaponID]))
			return inspectAnims[weaponID] + 1;
	}
	else if (weaponID == WEAPON_M4A1)
		if ((curSequence >= M4A1_UNSIL_IDLE) &&
			(curSequence != inspectAnims[weaponID]))
			return inspectAnims[weaponID] + 1;

	return inspectAnims[weaponID];
}

static void Inspect_f(void)
{
	cl_entity_t *vm;
	studiohdr_t *studiohdr;
	int sequence;

	if (g_iUser1) /* spectating, don't inspect */
		return;

	if (currentInReload || currentInSpecialReload)
		return;

	vm = gEngfuncs.GetViewModel();
	if (!vm || !vm->model)
		return;

	switch (currentWeaponId)
	{
		/* don't inspect if doing silencer stuff on usp/m4a1 */
		case WEAPON_USP:

			switch (vm->curstate.sequence)
			{
				case USP_ATTACH_SILENCER:
				case USP_DETACH_SILENCER:
					return;
			}

			break;

		case WEAPON_M4A1:

			switch (vm->curstate.sequence)
			{
				case M4A1_ATTACH_SILENCER:
				case M4A1_DETACH_SILENCER:
					return;
			}

			break;
	}

	studiohdr = (studiohdr_t *)vm->model->cache.data;
	if (!studiohdr)
		return;

	sequence = LookupInspect(vm->curstate.sequence, currentWeaponId);
	if (sequence < 0 || sequence >= studiohdr->numseq)
	{
		/* inspecting not supported or there's
		no inspect animation in this model */
		return;
	}

	SetInspectTime(studiohdr, sequence);

	gEngfuncs.pEventAPI->EV_WeaponAnimation(sequence, vm->curstate.body);
}

static bool IsIdleSequence(int seq)
{
	/* most idle animations have index of 0 */
	if (seq == 0)
		return true;

	/* handle idle animations that aren't 0 */
	switch (currentWeaponId)
	{
		case WEAPON_ELITE:
			return seq == ELITE_IDLE_LEFTEMPTY;
		case WEAPON_USP:
			return seq == USP_UNSIL_IDLE;
		case WEAPON_GLOCK18:
			return seq == GLOCK18_IDLE2 || seq == GLOCK18_IDLE3;
		case WEAPON_M4A1:
			return seq == M4A1_UNSIL_IDLE;
	}

	return false;
}

void CSLDR_InspectThink(void)
{
	float clientTime = gEngfuncs.GetClientTime();

	if (inspectEndTime > clientTime)
	{
		cl_entity_t *vm = gEngfuncs.GetViewModel();
		if (!vm)
			return;

		if ((vm->curstate.animtime != oldViewAnimTime) &&
			IsIdleSequence(vm->curstate.sequence))
		{
			/* animation has changed and it's the idle animation, change back to inspect */
			vm->curstate.sequence = oldViewSequence;
			vm->curstate.animtime = oldViewAnimTime;
		}

		/* update vars */
		oldViewSequence = vm->curstate.sequence;
		oldViewAnimTime = vm->curstate.animtime;
	}
}

void CSLDR_InspectInit(void)
{
	gEngfuncs.pfnAddCommand("lookat", Inspect_f);
}
