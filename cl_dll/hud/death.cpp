/***
*
*	Copyright (c) 1996-2002, Valve LLC. All rights reserved.
*	
*	This product contains software technology licensed from Id 
*	Software, Inc. ("Id Technology").  Id Technology (c) 1996 Id Software, Inc. 
*	All Rights Reserved.
*
*   Use, distribution, and modification of this source code and/or resulting
*   object code is restricted to non-commercial enhancements to products from
*   Valve LLC.  All other use, distribution, or modification is prohibited
*   without written permission from Valve LLC.
*
****/
//
// death notice
//
#include "hud.h"
#include "cl_util.h"
#include "parsemsg.h"

#include <string.h>
#include <stdio.h>
#include "draw_util.h"

#include "triangleapi.h"

float color[3];

DECLARE_MESSAGE( m_DeathNotice, DeathMsg )

enum DrawBgType
{
	DB_NONE, 
	DB_KILL,
	DB_DEATH
};

struct DeathNoticeItem 
{
	char szKiller[MAX_PLAYER_NAME_LENGTH*2];
	char szVictim[MAX_PLAYER_NAME_LENGTH*2];
	int iId;	// the index number of the associated sprite
	bool bSuicide;
	bool bTeamKill;
	bool bNonPlayerKill;
	float flDisplayTime;
	float *KillerColor;
	float *VictimColor;
	int iHeadShotId;

	DrawBgType DrawBg;

	bool bNoScope;
	int iAssist;
	char szAssist[MAX_PLAYER_NAME_LENGTH*2];
	float *AssistColor;

	// Visual state for the animated killfeed.  flRowY is kept between frames
	// so rows can glide to their new position when an older row expires.
	float flSpawnTime;
	float flRowY;
	float flLastAnimTime;
};

#define MAX_DEATHNOTICES	4
static int DEATHNOTICE_DISPLAY_TIME = 6;
static int KILLEFFECT_DISPLAY_TIME = 4;
static int KILLICON_DISPLAY_TIME = 1;
#define KILLFEED_FADE_IN_TIME	0.18f
#define KILLFEED_FADE_OUT_TIME	0.45f
#define KILLFEED_SLIDE_TIME	0.20f

#define DEATHNOTICE_TOP		32

DeathNoticeItem rgDeathNoticeList[ MAX_DEATHNOTICES + 1 ];

static float KillfeedClamp01( float value )
{
	if ( value < 0.0f )
		return 0.0f;
	if ( value > 1.0f )
		return 1.0f;
	return value;
}

static float KillfeedEaseOut( float value )
{
	value = KillfeedClamp01( value );
	return 1.0f - (1.0f - value) * (1.0f - value);
}

static void KillfeedSetTextColor( float *colorValue, float alpha )
{
	if ( colorValue )
		DrawUtils::SetConsoleTextColor( colorValue[0] * alpha, colorValue[1] * alpha, colorValue[2] * alpha );
	else
		DrawUtils::SetConsoleTextColor( 255.0f * alpha, 255.0f * alpha, 255.0f * alpha );
}

int CHudDeathNotice :: Init( void )
{
	gHUD.AddHudElem( this );

	HOOK_MESSAGE( DeathMsg );

	hud_deathnotice_time = CVAR_CREATE( "hud_deathnotice_time", "6", 0 );
	m_iFlags = 0;

	return 1;
}

void CHudDeathNotice::Reset(void)
{
	m_killNums = 0;
	m_multiKills = 0;
	m_showIcon = false;
	m_showKill = false;
	m_iconIndex = 0;
	m_killEffectTime = 0;
	m_killIconTime = 0;
}

void CHudDeathNotice :: InitHUDData( void )
{
	memset( rgDeathNoticeList, 0, sizeof(rgDeathNoticeList) );
}


int CHudDeathNotice :: VidInit( void )
{
	m_HUD_d_skull = gHUD.GetSpriteIndex( "d_skull" );
	m_HUD_d_headshot = gHUD.GetSpriteIndex("d_headshot");

	m_KM_Number0 = gHUD.GetSpriteIndex("KM_Number0");
	m_KM_Number1 = gHUD.GetSpriteIndex("KM_Number1");
	m_KM_Number2 = gHUD.GetSpriteIndex("KM_Number2");
	m_KM_Number3 = gHUD.GetSpriteIndex("KM_Number3");
	m_KM_KillText = gHUD.GetSpriteIndex("KM_KillText");
	m_KM_Icon_Head = gHUD.GetSpriteIndex("KM_Icon_Head");
	m_KM_Icon_Knife = gHUD.GetSpriteIndex("KM_Icon_knife");
	m_KM_Icon_Frag = gHUD.GetSpriteIndex("KM_Icon_Frag");

	return 1;
}

void CHudDeathNotice::Shutdown(void)
{
}

int CHudDeathNotice :: Draw( float flTime )
{
	int x, y, r, g, b, i;

	for( i = 0; i < MAX_DEATHNOTICES; i++ )
	{
		if ( rgDeathNoticeList[i].iId == 0 )
			break;  // we've gone through them all

		if ( rgDeathNoticeList[i].flDisplayTime < flTime )
		{ // display time has expired
			// remove the current item from the list
			memmove( &rgDeathNoticeList[i], &rgDeathNoticeList[i+1], sizeof(DeathNoticeItem) * (MAX_DEATHNOTICES - i) );
			i--;  // continue on the next item;  stop the counter getting incremented
			continue;
		}

		rgDeathNoticeList[i].flDisplayTime = min( rgDeathNoticeList[i].flDisplayTime, flTime + DEATHNOTICE_DISPLAY_TIME );

		// CSGO-style killfeed: a translucent panel per row, with a red outline
		// when the local player got the kill.  Rows fade in/out and animate
		// toward their target slot instead of jumping when the list changes.
		{
			int rowH = YRES(18);
			int rowStep = YRES(20);
			int gap = YRES(4);
			static const char szNoScope[] = "NOSCOPE";
			float age = flTime - rgDeathNoticeList[i].flSpawnTime;
			float fade = KillfeedClamp01( age / KILLFEED_FADE_IN_TIME );
			float timeLeft = rgDeathNoticeList[i].flDisplayTime - flTime;
			if ( timeLeft < KILLFEED_FADE_OUT_TIME )
				fade *= KillfeedClamp01( timeLeft / KILLFEED_FADE_OUT_TIME );

			int id = (rgDeathNoticeList[i].iId == -1) ? m_HUD_d_skull : rgDeathNoticeList[i].iId;
			int weaponW = gHUD.GetSpriteRect(id).right - gHUD.GetSpriteRect(id).left;
			int headW = rgDeathNoticeList[i].iHeadShotId ?
				(gHUD.GetSpriteRect(m_HUD_d_headshot).right - gHUD.GetSpriteRect(m_HUD_d_headshot).left) : 0;
			int killerW = rgDeathNoticeList[i].bSuicide ? 0 : DrawUtils::ConsoleStringLen(rgDeathNoticeList[i].szKiller) + gap;
			int victimW = rgDeathNoticeList[i].bNonPlayerKill ? 0 : DrawUtils::ConsoleStringLen(rgDeathNoticeList[i].szVictim);
			int noScopeW = rgDeathNoticeList[i].bNoScope ? DrawUtils::ConsoleStringLen(szNoScope) + gap : 0;
			int assistW = (rgDeathNoticeList[i].iAssist > 0 && rgDeathNoticeList[i].szAssist[0]) ?
				DrawUtils::ConsoleStringLen(rgDeathNoticeList[i].szAssist) + YRES(6) : 0;

			int right = ScreenWidth - (YRES(5) * 3);
			int left = right - (killerW + weaponW + headW + noScopeW + victimW + assistW) - gap * 2;

			if( !g_iUser1 )
				y = YRES(DEATHNOTICE_TOP) + 2 + (rowStep * i);
			else
				y = ScreenHeight / 5 + 2 + (rowStep * i);

			// Newly-created entries enter from just below the feed. Existing
			// entries retain their current position and smoothly follow rows
			// that move up after an entry is removed.
			if ( rgDeathNoticeList[i].flRowY == 0.0f )
				rgDeathNoticeList[i].flRowY = (float)y;
			float animDelta = flTime - rgDeathNoticeList[i].flLastAnimTime;
			if ( animDelta <= 0.0f || animDelta > 0.25f )
				animDelta = 0.016f;
			rgDeathNoticeList[i].flLastAnimTime = flTime;
			float move = KillfeedClamp01( animDelta / KILLFEED_SLIDE_TIME );
			rgDeathNoticeList[i].flRowY += ( y - rgDeathNoticeList[i].flRowY ) * KillfeedEaseOut( move );
			y = (int)rgDeathNoticeList[i].flRowY;

			FillRGBABlend( left, y - YRES(2), right - left, rowH, 10, 10, 10, (int)(145.0f * fade) );

			if (rgDeathNoticeList[i].DrawBg == DB_KILL)
				DrawUtils::DrawOutlinedRect( left, y - YRES(2), right - left, rowH, 240, 60, 60, (int)(255.0f * fade) );
			else if (rgDeathNoticeList[i].DrawBg == DB_DEATH)
				DrawUtils::DrawOutlinedRect( left, y - YRES(2), right - left, rowH, 130, 130, 130, (int)(140.0f * fade) );
			else
				DrawUtils::DrawOutlinedRect( left, y - YRES(2), right - left, rowH, 90, 90, 90, (int)(100.0f * fade) );

			x = left + gap;

			if ( !rgDeathNoticeList[i].bSuicide )
			{
				KillfeedSetTextColor( rgDeathNoticeList[i].KillerColor, fade );
				x = gap + DrawUtils::DrawConsoleString( x, y, rgDeathNoticeList[i].szKiller );
			}

			// Assist sits right next to the killer: "Killer +Assist weapon Victim"
			if ( assistW > 0 )
			{
				DrawUtils::SetConsoleTextColor( 255.0f * fade, 255.0f * fade, 255.0f * fade );
				x = YRES(3) + DrawUtils::DrawConsoleString( x, y, "+" );

				KillfeedSetTextColor( rgDeathNoticeList[i].AssistColor, fade );
				x = DrawUtils::DrawConsoleString( x, y, rgDeathNoticeList[i].szAssist ) + gap;
			}

			r = 255;  g = 80; b = 0;
			if ( rgDeathNoticeList[i].bTeamKill )
			{
				r = 10; g = 240; b = 10;  // display it in sickly green
			}

			// Draw death weapon
			SPR_Set( gHUD.GetSprite(id), (int)(r * fade), (int)(g * fade), (int)(b * fade) );
			SPR_DrawAdditive( 0, x, y, &gHUD.GetSpriteRect(id) );
			x += weaponW;

			if( rgDeathNoticeList[i].iHeadShotId )
			{
				SPR_Set( gHUD.GetSprite(m_HUD_d_headshot), (int)(r * fade), (int)(g * fade), (int)(b * fade) );
				SPR_DrawAdditive( 0, x, y, &gHUD.GetSpriteRect(m_HUD_d_headshot) );
				x += headW;
			}

			if ( rgDeathNoticeList[i].bNoScope )
			{
				DrawUtils::SetConsoleTextColor( 255.0f * fade, 190.0f * fade, 70.0f * fade );
				x = gap + DrawUtils::DrawConsoleString( x, y, szNoScope );
			}

			// Draw victims name (if it was a player that was killed)
			if (!rgDeathNoticeList[i].bNonPlayerKill)
			{
				KillfeedSetTextColor( rgDeathNoticeList[i].VictimColor, fade );
				x = DrawUtils::DrawConsoleString( x, y, rgDeathNoticeList[i].szVictim );
			}

		}
	}

	if (m_showKill)
	{
		m_killEffectTime = min(m_killEffectTime, gHUD.m_flTime + KILLEFFECT_DISPLAY_TIME);

		if (gHUD.m_flTime < m_killEffectTime)
		{
			int r = 255, g = 255, b = 255;
			float alpha = (m_killEffectTime - gHUD.m_flTime) / KILLEFFECT_DISPLAY_TIME;
			int numIndex = -1;

			if (alpha > 0)
			{
				r *= alpha;
				g *= alpha;
				b *= alpha;

				switch (m_multiKills)
				{
				case 1:
				{
					numIndex = m_KM_Number0;
					break;
				}

				case 2:
				{
					numIndex = m_KM_Number1;
					break;
				}

				case 3:
				{
					numIndex = m_KM_Number2;
					break;
				}

				case 4:
				{
					numIndex = m_KM_Number3;
					break;
				}
				}

				if (numIndex != -1)
				{
					int numWidth, numHeight;
					int textWidth, textHeight;
					int iconWidth, iconHeight;

					numWidth = gHUD.GetSpriteRect(numIndex).right - gHUD.GetSpriteRect(numIndex).left;
					numHeight = gHUD.GetSpriteRect(numIndex).bottom - gHUD.GetSpriteRect(numIndex).top;
					textWidth = gHUD.GetSpriteRect(m_KM_KillText).right - gHUD.GetSpriteRect(m_KM_KillText).left;
					textHeight = gHUD.GetSpriteRect(m_KM_KillText).bottom - gHUD.GetSpriteRect(m_KM_KillText).top;
					iconWidth = gHUD.GetSpriteRect(m_KM_Icon_Head).right - gHUD.GetSpriteRect(m_KM_Icon_Head).left;
					iconHeight = gHUD.GetSpriteRect(m_KM_Icon_Head).bottom - gHUD.GetSpriteRect(m_KM_Icon_Head).top;

					if (m_multiKills == 1)
						numWidth += 10;

					y = (25.0 * 0.01 * ScreenHeight) - (iconHeight + textHeight) * 0.5;
					x = (50.0 * 0.01 * ScreenWidth) - (numHeight + textWidth) * 0.5;

					SPR_Set(gHUD.GetSprite(numIndex), r, g, b);
					SPR_DrawAdditive(0, x, y - (gHUD.GetSpriteRect(numIndex).bottom + gHUD.GetSpriteRect(m_KM_KillText).top - gHUD.GetSpriteRect(m_KM_KillText).bottom - gHUD.GetSpriteRect(numIndex).top) * 0.6, &gHUD.GetSpriteRect(numIndex));

					SPR_Set(gHUD.GetSprite(m_KM_KillText), r, g, b);
					SPR_DrawAdditive(0, x + numWidth, y, &gHUD.GetSpriteRect(m_KM_KillText));

					x = (50.0 * 0.01 * ScreenWidth) - (iconWidth) * 0.5;
					y = y + textHeight;

					m_killIconTime = min(m_killIconTime, gHUD.m_flTime + KILLICON_DISPLAY_TIME);

					if (m_showIcon)
					{
						alpha = (m_killIconTime - gHUD.m_flTime) / KILLICON_DISPLAY_TIME;

						if (alpha > 0)
						{
							r *= alpha;
							g *= alpha;
							b *= alpha;

							switch (m_iconIndex)
							{
							case 1:
							{
								SPR_Set(gHUD.GetSprite(m_KM_Icon_Head), r, g, b);
								SPR_DrawAdditive(0, x, y, &gHUD.GetSpriteRect(m_KM_Icon_Head));
								break;
							}

							case 2:
							{
								SPR_Set(gHUD.GetSprite(m_KM_Icon_Knife), r, g, b);
								SPR_DrawAdditive(0, x, y, &gHUD.GetSpriteRect(m_KM_Icon_Knife));
								break;
							}

							case 3:
							{
								SPR_Set(gHUD.GetSprite(m_KM_Icon_Frag), r, g, b);
								SPR_DrawAdditive(0, x, y, &gHUD.GetSpriteRect(m_KM_Icon_Frag));
								break;
							}
							}
						}
					}
				}
			}
		}
		else
		{
			m_showKill = false;
			m_showIcon = false;
		}
	}

	if( i == 0 )
		m_iFlags &= ~HUD_DRAW; // disable hud item

	return 1;
}

// This message handler may be better off elsewhere
int CHudDeathNotice :: MsgFunc_DeathMsg( const char *pszName, int iSize, void *pbuf )
{
	m_iFlags |= HUD_DRAW;

	BufferReader reader( pszName, pbuf, iSize );

	int killer = reader.ReadByte();
	int victim = reader.ReadByte();
	int headshot = reader.ReadByte();
	int multiKills = 0;
	int idx = gEngfuncs.GetLocalPlayer()->index;

	char killedwith[32];
	strncpy( killedwith, "d_", sizeof(killedwith) );
	strcat( killedwith, reader.ReadString() );

	// CSMOE killfeed extras (older servers simply don't send these bytes)
	int iNoScope = (reader.ReadByte() == 1) ? 1 : 0;
	int iAssist = reader.ReadByte();

	//if (gViewPort)
	//	gViewPort->DeathMsg( killer, victim );
	gHUD.m_Scoreboard.DeathMsg( killer, victim );

	gHUD.m_Spectator.DeathMessage(victim);

	for (int j = 0; j < MAX_DEATHNOTICES; j++)
	{
		if (rgDeathNoticeList[j].iId == 0)
			break;

		if (rgDeathNoticeList[j].DrawBg == DB_KILL)
			multiKills++;
	}

	if (1/*cl_killmessage->value*/)
	{
		if (killer == idx && victim != idx)
		{
			m_killNums++;
			m_showIcon = false;

			if (headshot)
			{
				if (!multiKills)
					gEngfuncs.pfnClientCmd("speak \"HeadShot\"\n");

				m_showIcon = true;
				m_iconIndex = 1;
				m_killIconTime = gHUD.m_flTime + KILLICON_DISPLAY_TIME;
			}

			if (!strcmp(killedwith, "d_grenade"))
			{
				if (!multiKills)
					gEngfuncs.pfnClientCmd("speak \"GotIt\"\n");

				m_showIcon = true;
				m_iconIndex = 3;
				m_killIconTime = gHUD.m_flTime + KILLICON_DISPLAY_TIME;
			}
		}

		if (!strcmp(killedwith, "d_knife") && !g_PlayerExtraInfo[killer].zombie)
		{
			if (killer == idx)
			{
				if(!multiKills)
					gEngfuncs.pfnClientCmd("speak \"Humililation\"\n");

				m_showIcon = true;
				m_iconIndex = 2;
				m_killIconTime = gHUD.m_flTime + KILLICON_DISPLAY_TIME;
			}

			if (victim == idx)
			{
				gEngfuncs.pfnClientCmd("speak \"OhNo\"\n");

				m_showIcon = true;
				m_iconIndex = 2;
				m_killIconTime = gHUD.m_flTime + KILLICON_DISPLAY_TIME;
			}
		}

		if (killer == idx && victim != idx)
		{
			switch (multiKills)
			{
			case 0:
			{
				m_showKill = true;
				m_multiKills = 1;
				m_killEffectTime = gHUD.m_flTime + KILLEFFECT_DISPLAY_TIME;
				break;
			}

			case 1:
			{
				gEngfuncs.pfnClientCmd("speak \"DoubleKill\"\n");

				m_showKill = true;
				m_multiKills = 2;
				m_killEffectTime = gHUD.m_flTime + KILLEFFECT_DISPLAY_TIME;
				break;
			}

			case 2:
			{
				gEngfuncs.pfnClientCmd("speak \"TripleKill\"\n");

				m_showKill = true;
				m_multiKills = 3;
				m_killEffectTime = gHUD.m_flTime + KILLEFFECT_DISPLAY_TIME;
				break;
			}

			default:
			{
				gEngfuncs.pfnClientCmd("speak \"MultiKill\"\n");

				m_showKill = true;
				m_multiKills = 4;
				m_killEffectTime = gHUD.m_flTime + KILLEFFECT_DISPLAY_TIME;
				break;
			}
			}

			switch (m_killNums)
			{
			case 5:
			{
				gEngfuncs.pfnClientCmd("speak \"Excellent\"\n");
				break;
			}

			case 10:
			{
				gEngfuncs.pfnClientCmd("speak \"Incredible\"\n");
				break;
			}

			case 15:
			{
				gEngfuncs.pfnClientCmd("speak \"Crazy\"\n");
				break;
			}

			case 20:
			{
				gEngfuncs.pfnClientCmd("speak \"CantBelive\"\n");
				break;
			}

			case 25:
			{
				gEngfuncs.pfnClientCmd("speak \"OutofWorld\"\n");
				break;
			}
			}
		}
	}

	int i;
	for ( i = 0; i < MAX_DEATHNOTICES; i++ )
	{
		if ( rgDeathNoticeList[i].iId == 0 )
			break;
	}
	if ( i == MAX_DEATHNOTICES )
	{ // move the rest of the list forward to make room for this item
		memmove( rgDeathNoticeList, rgDeathNoticeList+1, sizeof(DeathNoticeItem) * MAX_DEATHNOTICES );
		i = MAX_DEATHNOTICES - 1;
	}

	//if (gViewPort)
		//gViewPort->GetAllPlayersInfo();
	gHUD.m_Scoreboard.GetAllPlayersInfo();

	// Get the Killer's name
	const char *killer_name = g_PlayerInfoList[ killer ].name;
	if ( !killer_name )
	{
		killer_name = "";
		rgDeathNoticeList[i].szKiller[0] = 0;
	}
	else
	{
		rgDeathNoticeList[i].KillerColor = GetClientColor( killer );
		strncpy( rgDeathNoticeList[i].szKiller, killer_name, MAX_PLAYER_NAME_LENGTH );
		rgDeathNoticeList[i].szKiller[MAX_PLAYER_NAME_LENGTH-1] = 0;
	}

	// Get the Victim's name
	const char *victim_name = NULL;
	// If victim is -1, the killer killed a specific, non-player object (like a sentrygun)
	if ( ((char)victim) != -1 )
		victim_name = g_PlayerInfoList[ victim ].name;
	if ( !victim_name )
	{
		victim_name = "";
		rgDeathNoticeList[i].szVictim[0] = 0;
	}
	else
	{
		rgDeathNoticeList[i].VictimColor = GetClientColor( victim );
		strncpy( rgDeathNoticeList[i].szVictim, victim_name, MAX_PLAYER_NAME_LENGTH );
		rgDeathNoticeList[i].szVictim[MAX_PLAYER_NAME_LENGTH-1] = 0;
	}

	// Is it a non-player object kill?
	if ( ((char)victim) == -1 )
	{
		rgDeathNoticeList[i].bNonPlayerKill = true;

		// Store the object's name in the Victim slot (skip the d_ bit)
		strncpy( rgDeathNoticeList[i].szVictim, killedwith+2, sizeof(killedwith) );
	}
	else
	{
		if ( killer == victim || killer == 0 )
			rgDeathNoticeList[i].bSuicide = true;

		if ( !strncmp( killedwith, "d_teammate", sizeof(killedwith)  ) )
			rgDeathNoticeList[i].bTeamKill = true;
	}

	rgDeathNoticeList[i].iHeadShotId = headshot;

	// Find the sprite in the list
	int spr = gHUD.GetSpriteIndex( killedwith );

	rgDeathNoticeList[i].iId = spr;

	rgDeathNoticeList[i].flDisplayTime = gHUD.m_flTime + hud_deathnotice_time->value;
	rgDeathNoticeList[i].flSpawnTime = gHUD.m_flTime;
	rgDeathNoticeList[i].flLastAnimTime = gHUD.m_flTime;
	// Start below the visible feed. Draw() will ease this into the bottom
	// slot, while older entries glide upward when the list shifts.
	rgDeathNoticeList[i].flRowY = (float)(ScreenHeight + YRES(20));


	if (victim == idx)
		rgDeathNoticeList[i].DrawBg = DB_DEATH;
	else if (killer == idx)
		rgDeathNoticeList[i].DrawBg = DB_KILL;
	else
		rgDeathNoticeList[i].DrawBg = DB_NONE;

	rgDeathNoticeList[i].bNoScope = (iNoScope != 0);
	rgDeathNoticeList[i].iAssist = 0;
	rgDeathNoticeList[i].szAssist[0] = 0;
	rgDeathNoticeList[i].AssistColor = NULL;

	if (iAssist > 0 && iAssist < MAX_PLAYERS)
	{
		const char *assistName = g_PlayerInfoList[ iAssist ].name;
		if (assistName && *assistName)
		{
			strncpy( rgDeathNoticeList[i].szAssist, assistName, MAX_PLAYER_NAME_LENGTH );
			rgDeathNoticeList[i].szAssist[MAX_PLAYER_NAME_LENGTH-1] = 0;
			rgDeathNoticeList[i].AssistColor = GetClientColor( iAssist );
			rgDeathNoticeList[i].iAssist = iAssist;
		}
	}

	if (rgDeathNoticeList[i].bNonPlayerKill)
	{
		ConsolePrint( rgDeathNoticeList[i].szKiller );
		ConsolePrint( " killed a " );
		ConsolePrint( rgDeathNoticeList[i].szVictim );
		ConsolePrint( "\n" );
	}
	else
	{
		// record the death notice in the console
		if ( rgDeathNoticeList[i].bSuicide )
		{
			ConsolePrint( rgDeathNoticeList[i].szVictim );

			if ( !strncmp( killedwith, "d_world", sizeof(killedwith)  ) )
			{
				ConsolePrint( " died" );
			}
			else
			{
				ConsolePrint( " killed self" );
			}
		}
		else if ( rgDeathNoticeList[i].bTeamKill )
		{
			ConsolePrint( rgDeathNoticeList[i].szKiller );
			ConsolePrint( " killed his teammate " );
			ConsolePrint( rgDeathNoticeList[i].szVictim );
		}
		else
		{
			if( headshot )
				ConsolePrint( "*** ");
			ConsolePrint( rgDeathNoticeList[i].szKiller );
			ConsolePrint( " killed " );
			ConsolePrint( rgDeathNoticeList[i].szVictim );
		}

		if ( *killedwith && (*killedwith > 13 ) && strncmp( killedwith, "d_world", sizeof(killedwith) ) && !rgDeathNoticeList[i].bTeamKill )
		{
			if ( headshot )
				ConsolePrint(" with a headshot from ");
			else
				ConsolePrint(" with ");

			ConsolePrint( killedwith+2 ); // skip over the "d_" part
		}

		if( headshot ) ConsolePrint( " ***");
		ConsolePrint( "\n" );
	}

	return 1;
}




