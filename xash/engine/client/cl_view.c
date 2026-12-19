/*
cl_view.c - player rendering positioning
Copyright (C) 2009 Uncle Mike

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.
*/

#ifndef XASH_DEDICATED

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

/*
===============
V_SetupRefDef

update refdef values each frame
===============
*/
void V_SetupRefDef( void )
{
	cl_entity_t	*clent;
	int		size;
	int		sb_lines;

	clent = CL_GetLocalPlayer ();

	clgame.entities->curstate.scale = clgame.movevars.waveHeight;
	clgame.viewent.curstate.modelindex = cl.predicted.viewmodel;
	clgame.viewent.model = Mod_Handle( clgame.viewent.curstate.modelindex );
	clgame.viewent.curstate.number = cl.playernum + 1;
	clgame.viewent.curstate.entityType = ET_NORMAL;
	clgame.viewent.index = cl.playernum + 1;

	cl.refdef.movevars = &clgame.movevars;
	cl.refdef.health = cl.frame.client.health;
	cl.refdef.playernum = cl.playernum;
	cl.refdef.max_entities = clgame.maxEntities;
	cl.refdef.maxclients = cl.maxclients;
	cl.refdef.time = cl.time;
	cl.refdef.frametime = host.frametime;
	//cl.refdef.frametime = cl.time - cl.oldtime;
	cl.refdef.demoplayback = cls.demoplayback;
	cl.refdef.smoothing = 0;
	cl.refdef.viewsize = scr_viewsize->integer;
	cl.refdef.onlyClientDraw = 0;	// reset clientdraw
	cl.refdef.hardware = true;	// always true
	cl.refdef.spectator = (clent->curstate.spectator != 0);
	cl.refdef.nextView = 0;

	SCR_AddDirtyPoint( 0, 0 );
	SCR_AddDirtyPoint( scr_width->integer - 1, scr_height->integer - 1 );

	if( cl.refdef.viewsize >= 120 )
		sb_lines = 0;		// no status bar at all
	else if( cl.refdef.viewsize >= 110 )
		sb_lines = 24;		// no inventory
	else sb_lines = 48;

	size = min( scr_viewsize->integer, 100 );

	cl.refdef.viewport[2] = scr_width->integer * size / 100;
	cl.refdef.viewport[3] = scr_height->integer * size / 100;

	if( cl.refdef.viewport[3] > scr_height->integer - sb_lines )
		cl.refdef.viewport[3] = scr_height->integer - sb_lines;
	if( cl.refdef.viewport[3] > scr_height->integer )
		cl.refdef.viewport[3] = scr_height->integer;

	cl.refdef.viewport[0] = (scr_width->integer - cl.refdef.viewport[2]) / 2;
	cl.refdef.viewport[1] = (scr_height->integer - sb_lines - cl.refdef.viewport[3]) / 2;

	cl.scr_fov = bound( 10.0f, cl.scr_fov, 150.0f );

	// calc FOV
	cl.refdef.fov_x = cl.scr_fov; // this is a final fov value
	cl.refdef.fov_y = V_CalcFov( &cl.refdef.fov_x, cl.refdef.viewport[2], cl.refdef.viewport[3] );

	// adjust FOV for widescreen
	if( glState.wideScreen && r_adjust_fov->integer )
		V_AdjustFov( &cl.refdef.fov_x, &cl.refdef.fov_y, cl.refdef.viewport[2], cl.refdef.viewport[3], false );

	if( CL_IsPredicted( ) && !cl.refdef.demoplayback )
	{
		//VectorMA( cl.predicted.origin, cl.lerpBack, cl.predicted.error, cl.predicted.origin );
		VectorCopy( cl.predicted.origin, cl.refdef.simorg );
		VectorCopy( cl.predicted.velocity, cl.refdef.simvel );
		VectorCopy( cl.predicted.viewofs, cl.refdef.viewheight );
		VectorCopy( cl.predicted.punchangle, cl.refdef.punchangle );
		cl.refdef.onground   = cl.predicted.onground != -1;
		cl.refdef.waterlevel = cl.predicted.waterlevel;
	}
	else
	{
		VectorCopy( cl.frame.client.origin, cl.refdef.simorg );
		VectorCopy( cl.frame.client.view_ofs, cl.refdef.viewheight );
		VectorCopy( cl.frame.client.velocity, cl.refdef.simvel );
		VectorCopy( cl.frame.client.punchangle, cl.refdef.punchangle );
		cl.refdef.onground   = cl.frame.client.flags & FL_ONGROUND ? 1 : 0;
		cl.refdef.waterlevel = cl.frame.client.waterlevel;
	}
}

/*
===============
V_SetupOverviewState

Get initial overview values
===============
*/
void V_SetupOverviewState( void )
{
	ref_overview_t	*ov = &clgame.overView;
	float		mapAspect, screenAspect, aspect;

	ov->rotated = ( world.size[1] <= world.size[0] ) ? true : false;

	// calculate nearest aspect
	mapAspect = world.size[!ov->rotated] / world.size[ov->rotated];
	screenAspect = (float)glState.width / (float)glState.height;
	aspect = max( mapAspect, screenAspect );

	ov->zNear = world.maxs[2];
	ov->zFar = world.mins[2];
	ov->flZoom = ( 8192.0f / world.size[ov->rotated] ) / aspect;

	VectorAverage( world.mins, world.maxs, ov->origin );
}

/*
===============
V_WriteOverviewScript

Create overview scrip file
===============
*/
void V_WriteOverviewScript( void )
{
	ref_overview_t	*ov = &clgame.overView;
	string		filename;
	file_t		*f;

	Q_snprintf( filename, sizeof( filename ), "overviews/%s.txt", clgame.mapname );

	f = FS_Open( filename, "w", false );
	if( !f ) return;

	FS_Printf( f, "// overview description file for %s.bsp\n\n", clgame.mapname );
	FS_Print( f, "global\n{\n" );
	FS_Printf( f, "\tZOOM\t%.2f\n", ov->flZoom );
	FS_Printf( f, "\tORIGIN\t%.f\t%.f\t%.f\n", ov->origin[0], ov->origin[1], ov->zFar + 1 );
	FS_Printf( f, "\tROTATED\t%i\n", ov->rotated ? 1 : 0 );
	FS_Print( f, "}\n\nlayer\n{\n" );
	FS_Printf( f, "\tIMAGE\t\"overviews/%s.bmp\"\n", clgame.mapname );
	FS_Printf( f, "\tHEIGHT\t%.f\n", ov->zFar + 1 );	// ???
	FS_Print( f, "}\n" );

	FS_Close( f );
}

/*
===============
V_ProcessOverviewCmds

Transform user movement into overview adjust
===============
*/
void V_ProcessOverviewCmds( usercmd_t *cmd )
{
	ref_overview_t	*ov = &clgame.overView;
	int		sign = 1;

	if( !gl_overview->integer ) return;

	if( ov->flZoom < 0.0f ) sign = -1;

	if( cmd->upmove > 0.0f ) ov->zNear += 1.0f;
	else if( cmd->upmove < 0.0f ) ov->zNear -= 1.0f;

	if( cmd->buttons & IN_JUMP ) ov->zFar += 1.0f;
	else if( cmd->buttons & IN_DUCK ) ov->zFar -= 1.0f;

	if( cmd->buttons & IN_FORWARD ) ov->origin[ov->rotated] -= sign * 1.0f;
	else if( cmd->buttons & IN_BACK ) ov->origin[ov->rotated] += sign * 1.0f;

	if( ov->rotated )
	{
		if( cmd->buttons & ( IN_RIGHT|IN_MOVERIGHT ))
			ov->origin[0] -= sign * 1.0f;
		else if( cmd->buttons & ( IN_LEFT|IN_MOVELEFT ))
			ov->origin[0] += sign * 1.0f;
	}
	else
	{
		if( cmd->buttons & ( IN_RIGHT|IN_MOVERIGHT ))
			ov->origin[1] += sign * 1.0f;
		else if( cmd->buttons & ( IN_LEFT|IN_MOVELEFT ))
			ov->origin[1] -= sign * 1.0f;
	}

	if( cmd->buttons & IN_ATTACK ) ov->flZoom += 0.01f;
	else if( cmd->buttons & IN_ATTACK2 ) ov->flZoom -= 0.01f;

	if( ov->flZoom == 0.0f ) ov->flZoom = 0.0001f; // to prevent disivion by zero
}

/*
===============
V_MergeOverviewRefdef

merge refdef with overview settings
===============
*/
void V_MergeOverviewRefdef( ref_params_t *fd )
{
	ref_overview_t	*ov = &clgame.overView;
	float		aspect;
	float		size_x, size_y;
	vec2_t		mins, maxs;

	if( !gl_overview->integer ) return;

	// NOTE: Xash3D may use 16:9 or 16:10 aspects
	aspect = (float)glState.width / (float)glState.height;

	size_x = fabs( 8192.0f / ov->flZoom );
	size_y = fabs( 8192.0f / (ov->flZoom * aspect ));

	// compute rectangle
	ov->xLeft = -(size_x / 2);
	ov->xRight = (size_x / 2);
	ov->xTop = -(size_y / 2);
	ov->xBottom = (size_y / 2);

	if( gl_overview->integer == 1 )
	{
		Con_NPrintf( 0, " Overview: Zoom %.2f, Map Origin (%.2f, %.2f, %.2f), Z Min %.2f, Z Max %.2f, Rotated %i\n",
		ov->flZoom, ov->origin[0], ov->origin[1], ov->origin[2], ov->zNear, ov->zFar, ov->rotated );
	}

	VectorCopy( ov->origin, fd->vieworg );
	fd->vieworg[2] = ov->zFar + ov->zNear;
	Vector2Copy( fd->vieworg, mins );
	Vector2Copy( fd->vieworg, maxs );

	mins[!ov->rotated] += ov->xLeft;
	maxs[!ov->rotated] += ov->xRight;
	mins[ov->rotated] += ov->xTop;
	maxs[ov->rotated] += ov->xBottom;

	fd->viewangles[0] = 90.0f;
	fd->viewangles[1] = 90.0f;
	fd->viewangles[2] = (ov->rotated) ? (ov->flZoom < 0.0f) ? 180.0f : 0.0f : (ov->flZoom < 0.0f) ? -90.0f : 90.0f;

	Mod_SetOrthoBounds( mins, maxs );
}

/*
===============
V_ProcessShowTexturesCmds

navigate around texture atlas
===============
*/
void V_ProcessShowTexturesCmds( usercmd_t *cmd )
{
	static int	oldbuttons;
	int		changed;
	int		pressed, released;

	if( !gl_showtextures->integer ) return;

	changed = (oldbuttons ^ cmd->buttons);
	pressed =  changed & cmd->buttons;
	released = changed & (~cmd->buttons);

	if( released & ( IN_RIGHT|IN_MOVERIGHT ))
		Cvar_SetFloat( "r_showtextures", gl_showtextures->integer + 1 );
	if( released & ( IN_LEFT|IN_MOVELEFT ))
		Cvar_SetFloat( "r_showtextures", max( 1, gl_showtextures->integer - 1 ));
	oldbuttons = cmd->buttons;
}

/* start */

#include "maths.h"

convar_t *camera_movement_scale;
convar_t *camera_movement_interp;

void CameraInit(void)
{
	//CVAR_ARCHIVE_FAST(camera_movement_scale, 1);
	//CVAR_ARCHIVE_FAST(camera_movement_interp, 0);
	
	camera_movement_scale = Cvar_Get( "m_scale", "0.5", CVAR_ARCHIVE, "bonelighting lambert value" );
	camera_movement_interp = Cvar_Get( "m_interp", "0.5", CVAR_ARCHIVE, "bonelighting lambert value" );
}

static mstudioanim_t *GetAnim(studiohdr_t *hdr, model_t *model, mstudioseqdesc_t *seqdesc)
{
	byte *data;
	cache_user_t *seqs;

	if (!seqdesc->seqgroup)
		return (mstudioanim_t *)((byte *)hdr + seqdesc->animindex);

	seqs = (cache_user_t *)model->submodels;
	data = (byte *)seqs[seqdesc->seqgroup].data;

	return (mstudioanim_t *)&data[seqdesc->animindex];
}

static float UnpackScale(int frame, mstudioanim_t *anim, int offset)
{
	int index;
	mstudioanimvalue_t *bone_frame;

	if (!offset)
		return 0;

	bone_frame = (mstudioanimvalue_t *)((byte *)anim + offset);
	index = frame;

	while (1)
	{
		if (index < bone_frame->num.total)
			break;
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

static void UnpackRotation(vec3_t angles, int frame, mstudiobone_t *bone, mstudioanim_t *anim)
{
	/* unpack the bone rotation */
	angles[0] = Degrees(bone->value[3] + bone->scale[3] *
		UnpackScale(frame, anim, anim->offset[3]));

	angles[1] = Degrees(bone->value[4] + bone->scale[4] *
		UnpackScale(frame, anim, anim->offset[4]));

	angles[2] = Degrees(bone->value[5] + bone->scale[5] *
		UnpackScale(frame, anim, anim->offset[5]));
}

static int GetCameraBone(studiohdr_t *hdr)
{
	int i;
	mstudioattachment_t *a;
	mstudiobone_t *b;

	a = (mstudioattachment_t *)((byte *)hdr + hdr->attachmentindex);

	for (i = 0; i < hdr->numattachments; i++, a++)
	{
		b = (mstudiobone_t *)((byte *)hdr + hdr->boneindex) + a->bone;
		if (!strcmp(b->name, "camera"))
			return a->bone;
	}

	return -1;
}

static void CameraCalcMovement(cl_entity_t *vm, vec3_t angles)
{
	model_t *model;
	studiohdr_t *hdr;
	int bone_index;
	int sequence;
	mstudioseqdesc_t *seqdesc;
	mstudioanim_t *anim;
	mstudiobone_t *bone;
	float anim_time, t;
	int frame, next_frame;
	vec3_t angles1, angles2;

	VectorClear(angles);

	model = vm->model;
	if (!model)
		return;

	hdr = (studiohdr_t *)model->cache.data;
	if (!hdr)
		return;

	bone_index = GetCameraBone(hdr);
	if (bone_index == -1)
		return;

	sequence = vm->curstate.sequence;
	if (sequence >= hdr->numseq)
		sequence = 0;

	seqdesc = (mstudioseqdesc_t *)((byte *)hdr + hdr->seqindex) + sequence;

	anim = GetAnim(hdr, model, seqdesc) + bone_index;
	bone = (mstudiobone_t *)((byte *)hdr + hdr->boneindex) + bone_index;

	anim_time = (cl.time - vm->curstate.animtime) * seqdesc->fps;

	frame = (int)floor(anim_time);
	next_frame = frame + 1;
	t = anim_time - frame;

	if (seqdesc->flags & STUDIO_LOOPING)
	{
		frame %= seqdesc->numframes;
		next_frame %= seqdesc->numframes;
	}
	else
	{
		frame = MIN(frame, seqdesc->numframes - 1);
		next_frame = MIN(next_frame, seqdesc->numframes - 1);
	}

	UnpackRotation(angles1, frame, bone, anim);
	UnpackRotation(angles2, next_frame, bone, anim);

	AngleLerp(angles1, angles2, t, angles);
	return;
}

static cl_entity_t* GAME_EXPORT gettings( void )
{
	return &clgame.viewent;
}

void CameraApplyMovement(ref_params_t *pparams)
{
	static studiohdr_t *last_hdr;
	static vec3_t prevMove, curMove;
	static float lerpTime;

	vec3_t new_movement;
	float scale;
	cl_entity_t *vm;
	model_t *model;
	studiohdr_t *hdr;
	
	player_info_t *info;
	
	int index;
	
	/* */
	RI.currententity = &clgame.viewent;
	RI.currentmodel = RI.currententity->model;
	if( !RI.currentmodel ) return;

	RI.currententity->curstate.renderamt = R_ComputeFxBlend( RI.currententity );

	// hack the depth range to prevent view model from poking into walls
	pglDepthRange( gldepthmin, gldepthmin + 0.3f * ( gldepthmax - gldepthmin ));

	// backface culling for left-handed weapons
	RI.currententity->curstate.scale = 1.0f;
	RI.currententity->curstate.frame = 0;
	RI.currententity->curstate.framerate = 1.0f;
	if( !cl.weaponstarttime )
		cl.weaponstarttime = cl.time;
	RI.currententity->curstate.animtime = cl.weaponstarttime;
	RI.currententity->curstate.sequence = cl.weaponseq;
	
	cl_entity_t *entity = RI.currententity;
	
	vm = entity;
	/* */
	if( cls.key_dest == key_menu && !index )
    {
        // we are in menu.
        info = &menu.playerinfo;
    }
    else
    {

        if( index < 0 || index > cl.maxclients )
            return; // bad client ?
        info = &cl.players[index];

    }
	
	if(vm == NULL)
	   return;
	
	CameraCalcMovement(vm, new_movement);

	/* check if weapon has changed */
	model = vm->model;
	hdr = model ? (studiohdr_t *)model->cache.data : NULL;

	if (hdr != last_hdr)
	{
		last_hdr = hdr;

		if (camera_movement_interp->value)
		{
			lerpTime = cl.time;
			VectorCopy(curMove, prevMove);
		}
	}

	if (lerpTime)
	{
		float frac = (cl.time - lerpTime) / camera_movement_interp->value;

		if (frac < 0 || frac >= 1)
		{
			/* just copy */
			VectorCopy(new_movement, curMove);
			lerpTime = 0;
		}
		else
		{
			AngleLerp(prevMove, new_movement, frac, curMove);
		}
	}
	else
	{
		/* just copy */
		VectorCopy(new_movement, curMove);
	}

	scale = camera_movement_scale->value;

	/*zpparams->viewangles[0] += curMove[0] * scale;
	pparams->viewangles[1] += curMove[1] * scale;
	pparams->viewangles[2] += curMove[2] * scale;*/
	
	Cbuf_AddText(va("cl_view_x %f;cl_view_y %f; cl_view_z %f\n", curMove[0] * scale, curMove[1] * scale, curMove[2] * scale));
} 

/* end */

/*
===============
V_CalcRefDef

sets cl.refdef view values
===============
*/
void V_CalcRefDef( void )
{
	R_Set2DMode( false );
	tr.framecount++;	// g-cont. keep actual frame for all viewpasses

	do
	{
		clgame.dllFuncs.pfnCalcRefdef( &cl.refdef );
		V_MergeOverviewRefdef( &cl.refdef );
		R_RenderFrame( &cl.refdef, true );
		cl.refdef.onlyClientDraw = false;
		
	    //Just does not work TODO: fix crash
    	CameraApplyMovement(&cl.refdef);
    	CameraInit();
    
    
         
	} while( cl.refdef.nextView );

	// Xash3D extension. draw debug triangles on a server
	SV_DrawDebugTriangles ();

	SCR_AddDirtyPoint( cl.refdef.viewport[0], cl.refdef.viewport[1] );
	SCR_AddDirtyPoint( cl.refdef.viewport[0] + cl.refdef.viewport[2] - 1, cl.refdef.viewport[1] + cl.refdef.viewport[3] - 1 );
}

//============================================================================

/*
==================
V_RenderView

==================
*/
void V_RenderView( void )
{
	if( !cl.video_prepped || ( !ui_renderworld->value && UI_IsVisible() && !cl.background ))
		return; // still loading

	if( cl.frame.valid && ( cl.force_refdef || !cl.refdef.paused ))
	{
		cl.force_refdef = false;

		R_ClearScene ();
		CL_AddEntities ();
		V_SetupRefDef ();
	}

	V_CalcRefDef ();
}

/*
==================
V_PreRender

==================
*/
qboolean V_PreRender( void )
{
	// too early
	if( !glw_state.initialized )
		return false;

	if( host.state == HOST_NOFOCUS && !( host.force_draw_version && ( host.force_draw_version_time > host.realtime ) ) )
		return false;

	if( host.state == HOST_SLEEP )
		return false;

	// if the screen is disabled (loading plaque is up)
	if( cls.disable_screen )
	{
		if(( host.realtime - cls.disable_screen ) > cl_timeout->value )
		{
			MsgDev( D_NOTE, "V_PreRender: loading plaque timed out.\n" );
			cls.disable_screen = 0.0f;
		}
		return false;
	}
	
	R_BeginFrame( !cl.refdef.paused );

	return true;
}

/*
==================
V_PostRender

==================
*/
void V_PostRender( void )
{
	qboolean	draw_2d = false;

	R_Set2DMode( true );

	if( cls.state == ca_active )
	{
		SCR_TileClear();
		CL_DrawHUD( CL_ACTIVE );
		VGui_Paint();
	}

	switch( cls.scrshot_action )
	{
	case scrshot_inactive:
	case scrshot_normal:
	case scrshot_snapshot:
		draw_2d = true;
		break;
	default:
		break;
	}

	if( draw_2d )
	{
		Touch_Draw();
		SCR_RSpeeds();
		SCR_NetSpeeds();
		SCR_DrawFPS();
		R_Strobe_DrawDebugInfo( );

		SCR_DrawPos();
		SV_DrawOrthoTriangles();
		CL_DrawDemoRecording();
		R_ShowTextures();
		CL_DrawHUD( CL_CHANGELEVEL );

		Con_DrawConsole();
		UI_UpdateMenu( host.realtime );
		SCR_DrawNetGraph();
		Con_DrawVersion();
#if 0
		Joy_DrawOnScreenKeyboard();
#endif
#ifdef XASH_IMGUI
		ImGui_ImplGL_NewFrame();

        ImGui_ImplGL_OnGUI();

		ImGui_ImplGL_Render();
#endif

		Con_DrawDebug(); // must be last
		S_ExtraUpdate();
	}

	SCR_MakeScreenShot();
	R_EndFrame();
}
#endif // XASH_DEDICATED
