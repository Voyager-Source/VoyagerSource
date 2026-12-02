//========= Copyright © 1996-2010, Valve Corporation, All rights reserved. ============//
//
// Purpose: Client-side entity to manage per-entity hitbox damage.
//
//=============================================================================//

#include "cbase.h"
#include "c_hitbox_damaged_entity.h"
#include "hud_macros.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

IClientHitboxDamagedEntity::~IClientHitboxDamagedEntity()
{
}

bool __MsgFunc_ApplyHitBoxDamageEffect( const CUsrMsg_ApplyHitBoxDamageEffect &msg )
{
	IClientHitboxDamagedEntity* pDamagedEntity = dynamic_cast<IClientHitboxDamagedEntity*>(cl_entitylist->GetClientEntity(msg.damageent() ));
	if( pDamagedEntity )
	{
		const int damageEffectIndex = msg.damageeffectindex();
		const int particleEffectIndex =  msg.particleeffectindex();
		pDamagedEntity->ApplyDamageEffect( damageEffectIndex, particleEffectIndex );
	}
	return true;
}

class C_HitBoxDamageInitHelper : public CAutoGameSystem
{
	CUserMessageBinder m_UMCMsgApplyHitBoxDamageEffect;
	virtual bool Init()
	{
		for( int i = 0; i < MAX_SPLITSCREEN_PLAYERS; ++i )
		{
			ACTIVE_SPLITSCREEN_PLAYER_GUARD( i );
			HOOK_MESSAGE( ApplyHitBoxDamageEffect );
		}

		return true;
	}
};

C_HitBoxDamageInitHelper g_HitBoxDamageInitHelper;
