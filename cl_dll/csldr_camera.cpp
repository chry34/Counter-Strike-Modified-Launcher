#include "hud.h"
#include "cl_util.h"
#include "const.h"
#include "com_model.h"
#include "studio.h"
#include "r_studioint.h"
#include "cl_entity.h"
#include "ref_params.h"

#include "csldr_camera.h"

#include <math.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

extern engine_studio_api_t IEngineStudio;

static cvar_t *camera_movement_scale = NULL;
static cvar_t *camera_movement_interp = NULL;

static inline float CsldrDegrees(float rad)
{
	return rad * (180.0f / (float)M_PI);
}

static void CsldrAngleLerp(const vec3_t &a, const vec3_t &b, float t, vec3_t &dst)
{
	for (int i = 0; i < 3; i++)
	{
		float dt = b[i] - a[i];

		if (dt < -180.0f)
			dt += 360.0f;
		else if (dt > 180.0f)
			dt -= 360.0f;

		dst[i] = a[i] + t * dt;
	}
}

#define CSLDR_MAX_CAMERA_ANGLE 30.0f

void CSLDR_CameraInit(void)
{
	camera_movement_scale = CVAR_CREATE("camera_movement_scale", "0.5", FCVAR_ARCHIVE);
	camera_movement_interp = CVAR_CREATE("camera_movement_interp", "0", FCVAR_ARCHIVE);
}

static mstudioanim_t *GetAnim(studiohdr_t *hdr, model_t *model, mstudioseqdesc_t *seqdesc)
{
	if (!seqdesc->seqgroup)
		return (mstudioanim_t *)((byte *)hdr + seqdesc->animindex);

	mstudioseqgroup_t *pseqgroup = (mstudioseqgroup_t *)((byte *)hdr + hdr->seqgroupindex) + seqdesc->seqgroup;
	cache_user_t *seqs = (cache_user_t *)model->submodels;

	if (!seqs)
	{
		seqs = (cache_user_t *)IEngineStudio.Mem_Calloc(16, sizeof(cache_user_t));
		if (!seqs)
			return NULL;
		model->submodels = (dmodel_t *)seqs;
	}

	if (!IEngineStudio.Cache_Check(&seqs[seqdesc->seqgroup]))
	{
		IEngineStudio.LoadCacheFile(pseqgroup->name, &seqs[seqdesc->seqgroup]);
	}

	if (!seqs[seqdesc->seqgroup].data)
		return NULL;

	return (mstudioanim_t *)((byte *)seqs[seqdesc->seqgroup].data + seqdesc->animindex);
}

static float UnpackScale(int frame, mstudioanim_t *anim, int offset)
{
	if (!offset)
		return 0.0f;

	mstudioanimvalue_t *bone_frame = (mstudioanimvalue_t *)((byte *)anim + offset);
	int index = frame;

	while (bone_frame->num.total && index >= bone_frame->num.total)
	{
		index -= bone_frame->num.total;
		bone_frame += bone_frame->num.valid;
		bone_frame++;
	}

	if (index >= bone_frame->num.valid)
		index = bone_frame->num.valid;
	else
		index += 1;

	return (float)bone_frame[index].value;
}

static void UnpackRotation(vec3_t &angles, int frame, mstudiobone_t *bone, mstudioanim_t *anim)
{
	angles[0] = CsldrDegrees(bone->value[3] + bone->scale[3] *
		UnpackScale(frame, anim, anim->offset[3]));

	angles[1] = CsldrDegrees(bone->value[4] + bone->scale[4] *
		UnpackScale(frame, anim, anim->offset[4]));

	angles[2] = CsldrDegrees(bone->value[5] + bone->scale[5] *
		UnpackScale(frame, anim, anim->offset[5]));
}

static int GetCameraBone(studiohdr_t *hdr)
{
	mstudioattachment_t *a = (mstudioattachment_t *)((byte *)hdr + hdr->attachmentindex);
	mstudiobone_t *bones = (mstudiobone_t *)((byte *)hdr + hdr->boneindex);

	for (int i = 0; i < hdr->numattachments; i++, a++)
	{
		if (a->bone < 0 || a->bone >= hdr->numbones)
			continue;

		if (!strcmp(bones[a->bone].name, "camera"))
			return a->bone;
	}

	return -1;
}

static void CameraCalcMovement(cl_entity_t *vm, vec3_t &angles)
{
	VectorClear(angles);

	if (!vm)
		return;

	model_t *model = vm->model;
	if (!model || model->type != mod_studio)
		return;

	studiohdr_t *hdr = (studiohdr_t *)model->cache.data;
	if (!hdr || hdr->numseq <= 0 || hdr->numattachments <= 0 ||
		!hdr->attachmentindex || !hdr->boneindex || !hdr->seqindex)
		return;

	int bone_index = GetCameraBone(hdr);
	if (bone_index == -1)
		return;

	int sequence = vm->curstate.sequence;
	if (sequence < 0 || sequence >= hdr->numseq)
		sequence = 0;

	mstudioseqdesc_t *seqdesc = (mstudioseqdesc_t *)((byte *)hdr + hdr->seqindex) + sequence;
	if (seqdesc->numframes <= 0 || seqdesc->fps <= 0)
		return;

	mstudioanim_t *animBase = GetAnim(hdr, model, seqdesc);
	if (!animBase)
		return;

	mstudioanim_t *anim = animBase + bone_index;
	mstudiobone_t *bone = (mstudiobone_t *)((byte *)hdr + hdr->boneindex) + bone_index;

	float clientTime = gEngfuncs.GetClientTime();
	float anim_time = (clientTime - vm->curstate.animtime) * seqdesc->fps;

	int frame = (int)floorf(anim_time);
	if (frame < 0)
		frame = 0;
	int next_frame = frame + 1;
	float t = anim_time - (float)frame;
	if (t < 0.0f)
		t = 0.0f;
	else if (t > 1.0f)
		t = 1.0f;

	if (seqdesc->flags & STUDIO_LOOPING)
	{
		frame %= seqdesc->numframes;
		next_frame %= seqdesc->numframes;
	}
	else
	{
		if (frame >= seqdesc->numframes)
			frame = seqdesc->numframes - 1;
		if (next_frame >= seqdesc->numframes)
			next_frame = seqdesc->numframes - 1;
	}

	vec3_t angles1, angles2;
	UnpackRotation(angles1, frame, bone, anim);
	UnpackRotation(angles2, next_frame, bone, anim);

	CsldrAngleLerp(angles1, angles2, t, angles);
}

void CSLDR_CameraApplyMovement(ref_params_t *pparams)
{
	if (!pparams || pparams->spectator || g_iUser1)
		return;

	static studiohdr_t *last_hdr = NULL;
	static vec3_t prevMove(0, 0, 0), curMove(0, 0, 0);
	static float lerpTime = 0.0f;

	if (!camera_movement_scale || !camera_movement_scale->value)
		return;

	cl_entity_t *vm = gEngfuncs.GetViewModel();
	if (!vm)
		return;

	vec3_t new_movement;
	CameraCalcMovement(vm, new_movement);

	float clientTime = gEngfuncs.GetClientTime();
	model_t *model = vm->model;
	studiohdr_t *hdr = model ? (studiohdr_t *)model->cache.data : NULL;

	if (hdr != last_hdr)
	{
		last_hdr = hdr;

		if (camera_movement_interp && camera_movement_interp->value > 0.0f)
		{
			lerpTime = clientTime;
			prevMove = curMove;
		}
	}

	if (lerpTime > 0.0f && camera_movement_interp && camera_movement_interp->value > 0.0f)
	{
		float frac = (clientTime - lerpTime) / camera_movement_interp->value;

		if (frac < 0.0f || frac >= 1.0f)
		{
			curMove = new_movement;
			lerpTime = 0.0f;
		}
		else
		{
			CsldrAngleLerp(prevMove, new_movement, frac, curMove);
		}
	}
	else
	{
		curMove = new_movement;
		lerpTime = 0.0f;
	}

	float scale = camera_movement_scale ? camera_movement_scale->value : 0.0f;

	for (int i = 0; i < 3; i++)
	{
		float angle = curMove[i];
		if (angle > CSLDR_MAX_CAMERA_ANGLE)
			angle = CSLDR_MAX_CAMERA_ANGLE;
		else if (angle < -CSLDR_MAX_CAMERA_ANGLE)
			angle = -CSLDR_MAX_CAMERA_ANGLE;

		pparams->viewangles[i] += angle * scale;
	}
}
