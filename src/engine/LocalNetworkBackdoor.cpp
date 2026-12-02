//========= Copyright © 1996-2005, Valve Corporation, All rights reserved. ============//
//
// Purpose: 
//
//=============================================================================//
#include "LocalNetworkBackdoor.h"
#include "server_class.h"
#include "client_class.h"
#include "server.h"
#include "eiface.h"
#include "cdll_engine_int.h"
#include "dt_localtransfer.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

CLocalNetworkBackdoor* g_pLocalNetworkBackdoor = NULL;

#ifndef DEDICATED
// This is called 
void CLocalNetworkBackdoor::InitFastCopy()
{
	if (!GetBaseLocalClient().m_NetChannel->IsLoopback())
		return;


	const CStandardSendProxies* pSendProxies = serverGameDLL->GetStandardSendProxies();
	const CStandardRecvProxies* pRecvProxies = g_ClientDLL->GetStandardRecvProxies();

	int nFastCopyProps = 0;
	int nSlowCopyProps = 0;

	for (int iClass = 0; iClass < GetBaseLocalClient().m_nServerClasses; iClass++)
	{
		ClientClass* pClientClass = GetBaseLocalClient().GetClientClass(iClass);
		if (!pClientClass)
			Error("InitFastCopy - missing client class %d (Should be equivelent of server class: %s)", iClass, GetBaseLocalClient().m_pServerClasses[iClass].m_ClassName);

		ServerClass* pServerClass = SV_FindServerClass(pClientClass->GetName());
		if (!pServerClass)
			Error("InitFastCopy - missing server class %s", pClientClass->GetName());

		LocalTransfer_InitFastCopy(
			pServerClass->m_pTable,
			pSendProxies,
			pClientClass->m_pRecvTable,
			pRecvProxies,
			nSlowCopyProps,
			nFastCopyProps
		);
	}

	int percentFast = (nFastCopyProps * 100) / (nSlowCopyProps + nFastCopyProps + 1);
	if (percentFast <= 45)
	{
		// This may not be a real problem, but at the time this code was added, 67% of the
		// properties were able to be copied without proxies. If percentFast goes to 0 or some
		// really low number suddenly, then something probably got screwed up.
		Assert(false);
		Warning("InitFastCopy: only %d%% fast props. Bug?\n", percentFast);
	}
}
#endif //DEDICATED

void CLocalNetworkBackdoor::StartEntityStateUpdate()
{
	m_EntsAlive.ClearAll();
	m_nEntsCreated = 0;
	m_nEntsChanged = 0;

	// signal client that we start updating entities
	ClientDLL_FrameStageNotify(FRAME_NET_UPDATE_START);
}

void CLocalNetworkBackdoor::EndEntityStateUpdate()
{
	MDLCACHE_CRITICAL_SECTION_(g_pMDLCache);
	ClientDLL_FrameStageNotify(FRAME_NET_UPDATE_POSTDATAUPDATE_START);

	// Handle entities created.
	int i;
	for (i = 0; i < m_nEntsCreated; i++)
	{
		int iEdict = m_EntsCreatedIndices[i];
		if (iEdict < 0 || iEdict >= MAX_EDICTS)
			continue;

		CCachedEntState* pCached = &m_CachedEntState[iEdict];
		IClientNetworkable* pNet = GetCurrentCachedNetworkable(iEdict);
		if (!pNet)
		{
			ClearCachedEntity(iEdict);
			continue;
		}

		pNet->PostDataUpdate(DATA_UPDATE_CREATED);
		pNet->NotifyShouldTransmit(SHOULDTRANSMIT_START);
		pCached->m_bDormant = false;
	}

	// Handle entities changed.
	for (i = 0; i < m_nEntsChanged; i++)
	{
		int iEdict = m_EntsChangedIndices[i];
		if (iEdict < 0 || iEdict >= MAX_EDICTS)
			continue;

		IClientNetworkable* pNet = GetCurrentCachedNetworkable(iEdict);
		if (pNet)
			pNet->PostDataUpdate(DATA_UPDATE_DATATABLE_CHANGED);
		else
			ClearCachedEntity(iEdict);
	}

	ClientDLL_FrameStageNotify(FRAME_NET_UPDATE_POSTDATAUPDATE_END);

	// Handle entities removed (= SV_WriteDeletions() in normal mode)
	int nDWords = m_PrevEntsAlive.GetNumDWords();

	for (i = 0; i < nDWords; i++)
	{
		unsigned long prevEntsAlive = m_PrevEntsAlive.GetDWord(i);
		unsigned long entsAlive = m_EntsAlive.GetDWord(i);
		unsigned long toDelete = (prevEntsAlive ^ entsAlive) & prevEntsAlive;

		if (toDelete)
		{
			for (int iBit = 0; iBit < 32; iBit++)
			{
				if (toDelete & (1u << iBit))
				{
					int iEdict = (i << 5) + iBit;
					if (iEdict < MAX_EDICTS)
						ReleaseCachedNetworkable(iEdict);
				}
			}
		}
	}

	// Remember the previous state of which entities were around.
	m_PrevEntsAlive = m_EntsAlive;

	// end of all entity update activity
	ClientDLL_FrameStageNotify(FRAME_NET_UPDATE_END);

	/*
	#ifdef _DEBUG
	for ( i=0; i <= highest_index; i++ )
	{
	if ( !( m_EntsAlive[i>>5] & (1 << (i & 31)) ) )
	Assert( !m_CachedEntState[i].m_pNetworkable );

	if ( ( m_EntsAlive[i>>5] & (1 << (i & 31)) ) &&
	( m_EntsCreated[i>>5] & (1 << (i & 31)) ) )
	{
	Assert( FindInList( m_EntsCreatedIndices, m_nEntsCreated, i ) );
	}

	if ( (m_EntsAlive[i>>5] & (1 << (i & 31))) &&
	!(m_EntsCreated[i>>5] & (1 << (i & 31))) &&
	(m_EntsChanged[i>>5] & (1 << (i & 31)))
	)
	{
	Assert( FindInList( m_EntsChangedIndices, m_nEntsChanged, i ) );
	}
	}
	#endif
	*/
}


void CLocalNetworkBackdoor::EntState(
	int iEnt,
	int iSerialNum,
	int iClass,
	const SendTable* pSendTable,
	const void* pSourceEnt,
	bool bChanged,
	bool bShouldTransmit)
{
	if (iEnt < 0 || iEnt >= MAX_EDICTS || iEnt >= sv.num_edicts ||
		!sv.edicts || !entitylist)
	{
		AssertOnce(!"CLocalNetworkBackdoor::EntState: invalid entity slot");
		return;
	}

	CCachedEntState* pCached = &m_CachedEntState[iEnt];
	IClientNetworkable* pNet = GetCurrentCachedNetworkable(iEnt);

	// The cached pointer is no longer the object registered for this slot.
	// Forget it without calling through it; the entity may already be gone.
	if (!pNet && pCached->m_pNetworkable)
		ClearCachedEntity(iEnt);

	// The slot may already contain an entity when the backdoor is enabled or
	// when the engine replaces an entity. Adopt the object if it is the same
	// server generation; otherwise release the live object occupying the slot.
	if (!pNet)
	{
		IClientNetworkable* pListedNet = entitylist->GetClientNetworkable(iEnt);
		if (pListedNet)
		{
			IClientUnknown* pUnknown = pListedNet->GetIClientUnknown();
			if (!pUnknown)
			{
				Warning("CLocalNetworkBackdoor::EntState: occupied entity slot %d has no client unknown\n", iEnt);
				return;
			}

			const CBaseHandle& hEntity = pUnknown->GetRefEHandle();
			if (!hEntity.IsValid() || hEntity.GetEntryIndex() != iEnt)
			{
				Warning("CLocalNetworkBackdoor::EntState: occupied entity slot %d has an invalid handle\n", iEnt);
				return;
			}

			if (hEntity.GetSerialNumber() == iSerialNum)
			{
				pNet = pListedNet;
				pCached->m_pNetworkable = pNet;
				pCached->m_iSerialNumber = iSerialNum;
				pCached->m_pDataPointer = pNet->GetDataTableBasePtr();
				pCached->m_bDormant = pNet->IsDormant();
				bChanged = true;
			}
			else
			{
				// This is a different entity occupying the same index.
				pListedNet->Release();
				ClearCachedEntity(iEnt);
			}
		}
	}

	if (!bShouldTransmit)
	{
		if (pNet && pCached->m_iSerialNumber == iSerialNum)
		{
			m_EntsAlive.Set(iEnt);

			// Tell the game code that this entity is now dormant.
			if (!pCached->m_bDormant)
			{
				pNet->NotifyShouldTransmit(SHOULDTRANSMIT_END);
				pCached->m_bDormant = true;
			}
		}
		else
		{
			if (pNet)
				ReleaseCachedNetworkable(iEnt);
			else
				ClearCachedEntity(iEnt);
		}
		return;
	}

	if (!GetBaseLocalClient().m_pServerClasses || iClass < 0 ||
		iClass >= GetBaseLocalClient().m_nServerClasses || !pSendTable || !pSourceEnt)
	{
		Error("CLocalNetworkBackdoor::EntState: invalid class or source for entity %d (class %d)", iEnt, iClass);
		return;
	}

	ClientClass* pClientClass = GetBaseLocalClient().GetClientClass(iClass);
	if (!pClientClass || !pClientClass->m_pCreateFn || !pClientClass->m_pRecvTable)
	{
		Error("CLocalNetworkBackdoor::EntState: missing client class/recv table/create function %d", iClass);
		return;
	}

	bool bExistedAndWasDormant = false;
	if (pNet)
	{
		if (pCached->m_iSerialNumber == iSerialNum)
		{
			bExistedAndWasDormant = pCached->m_bDormant;
		}
		else
		{
			// The server serial changed: this edict slot now represents a new entity.
			ReleaseCachedNetworkable(iEnt);
			pNet = NULL;
		}
	}

	bool bCreated = false;
	DataUpdateType_t updateType = DATA_UPDATE_DATATABLE_CHANGED;
	if (!pNet)
	{
		updateType = DATA_UPDATE_CREATED;
		pNet = pClientClass->m_pCreateFn(iEnt, iSerialNum);
		if (!pNet)
		{
			ClearCachedEntity(iEnt);
			Warning("CLocalNetworkBackdoor::EntState: client create function failed for entity %d class %d\n", iEnt, iClass);
			return;
		}

		IClientUnknown* pUnknown = pNet->GetIClientUnknown();
		if (!pUnknown)
		{
			if (entitylist->GetClientNetworkable(iEnt) == pNet)
				pNet->Release();
			ClearCachedEntity(iEnt);
			Warning("CLocalNetworkBackdoor::EntState: created entity %d has no client unknown\n", iEnt);
			return;
		}

		const CBaseHandle& hEntity = pUnknown->GetRefEHandle();
		if (!hEntity.IsValid() || hEntity.GetEntryIndex() != iEnt ||
			hEntity.GetSerialNumber() != iSerialNum ||
			entitylist->GetClientNetworkable(iEnt) != pNet)
		{
			if (entitylist->GetClientNetworkable(iEnt) == pNet)
				pNet->Release();
			ClearCachedEntity(iEnt);
			Warning("CLocalNetworkBackdoor: created entity %d has an invalid handle\n", iEnt);
			return;
		}

		bCreated = true;
		pCached->m_iSerialNumber = iSerialNum;
		pCached->m_pNetworkable = pNet;
		pCached->m_pDataPointer = pNet->GetDataTableBasePtr();
		pCached->m_bDormant = pNet->IsDormant();
	}

	void* pDataPointer = pNet->GetDataTableBasePtr();
	if (!pDataPointer)
	{
		if (bCreated)
			ReleaseCachedNetworkable(iEnt);
		Warning("CLocalNetworkBackdoor: entity %d has no datatable base pointer\n", iEnt);
		return;
	}

	// The entity may keep the same handle while replacing its backing data.
	if (pCached->m_pDataPointer != pDataPointer)
	{
		pCached->m_pDataPointer = pDataPointer;
		bChanged = true;
	}

	m_EntsAlive.Set(iEnt);

	if (bChanged || bCreated || bExistedAndWasDormant)
	{
		pNet->PreDataUpdate(updateType);

		LocalTransfer_TransferEntity(
			&sv.edicts[iEnt],
			pSendTable,
			pSourceEnt,
			pClientClass->m_pRecvTable,
			pCached->m_pDataPointer,
			bCreated,
			bExistedAndWasDormant,
			iEnt);

		if (bCreated || bExistedAndWasDormant)
		{
			if (m_nEntsCreated < MAX_EDICTS)
				m_EntsCreatedIndices[m_nEntsCreated++] = iEnt;
			else
				Error("CLocalNetworkBackdoor::EntState: created entity list overflow");
		}
		else if (!bCreated)
		{
			if (m_nEntsChanged < MAX_EDICTS)
				m_EntsChangedIndices[m_nEntsChanged++] = iEnt;
			else
				Error("CLocalNetworkBackdoor::EntState: changed entity list overflow");
		}
	}
}


void CLocalNetworkBackdoor::EntityDormant(int iEnt, int iSerialNum)
{
	if (iEnt < 0 || iEnt >= MAX_EDICTS)
		return;

	CCachedEntState* pCached = &m_CachedEntState[iEnt];
	IClientNetworkable* pNet = GetCurrentCachedNetworkable(iEnt);
	if (!pNet)
	{
		if (pCached->m_pNetworkable)
			ClearCachedEntity(iEnt);
		return;
	}

	if (pCached->m_iSerialNumber == iSerialNum)
	{
		m_EntsAlive.Set(iEnt);

		// Tell the game code that this entity is now dormant.
		if (!pCached->m_bDormant)
		{
			pNet->NotifyShouldTransmit(SHOULDTRANSMIT_END);
			pCached->m_bDormant = true;
		}
	}
	else
	{
		ReleaseCachedNetworkable(iEnt);
	}
}


void CLocalNetworkBackdoor::AddToPendingDormantEntityList(unsigned short iEdict)
{
	edict_t* e = &sv.edicts[iEdict];
	if (!(e->m_fStateFlags & FL_EDICT_PENDING_DORMANT_CHECK))
	{
		e->m_fStateFlags |= FL_EDICT_PENDING_DORMANT_CHECK;
		m_PendingDormantEntities.AddToTail(iEdict);
	}
}

void CLocalNetworkBackdoor::ProcessDormantEntities()
{
	FOR_EACH_LL(m_PendingDormantEntities, i)
	{
		int iEdict = m_PendingDormantEntities[i];
		edict_t* e = &sv.edicts[iEdict];

		// Make sure the entity still exists and stil has the dontsend flag set.
		if (e->IsFree() || !(e->m_fStateFlags & FL_EDICT_DONTSEND))
		{
			e->m_fStateFlags &= ~FL_EDICT_PENDING_DORMANT_CHECK;
			continue;
		}

		EntityDormant(iEdict, e->m_NetworkSerialNumber);
		e->m_fStateFlags &= ~FL_EDICT_PENDING_DORMANT_CHECK;
	}
	m_PendingDormantEntities.Purge();
}




void CLocalNetworkBackdoor::ClearState()
{
	// Clear the cache for all the entities.
	for (int i = 0; i < MAX_EDICTS; i++)
	{
		CCachedEntState& ces = m_CachedEntState[i];

		ces.m_pNetworkable = NULL;
		ces.m_iSerialNumber = -1;
		ces.m_bDormant = false;
		ces.m_pDataPointer = NULL;
	}

	m_PrevEntsAlive.ClearAll();
}

void CLocalNetworkBackdoor::StartBackdoorMode()
{
	ClearState();

	if (!entitylist)
		return;

	for (int i = 0; i < MAX_EDICTS; i++)
	{
		IClientNetworkable* pNet = entitylist->GetClientNetworkable(i);
		if (!pNet)
			continue;

		IClientUnknown* pUnknown = pNet->GetIClientUnknown();
		if (!pUnknown)
			continue;

		const CBaseHandle& hEntity = pUnknown->GetRefEHandle();
		if (!hEntity.IsValid() || hEntity.GetEntryIndex() != i)
			continue;

		CCachedEntState& ces = m_CachedEntState[i];
		ces.m_pNetworkable = pNet;
		ces.m_iSerialNumber = hEntity.GetSerialNumber();
		ces.m_bDormant = pNet->IsDormant();
		ces.m_pDataPointer = pNet->GetDataTableBasePtr();
		m_PrevEntsAlive.Set(i);
	}
}

void CLocalNetworkBackdoor::StopBackdoorMode()
{
	ClearState();
}


void CLocalNetworkBackdoor::ForceFlushEntity(int iEntity)
{
	if (iEntity < 0 || iEntity >= MAX_EDICTS)
		return;

	ReleaseCachedNetworkable(iEntity);
}


IClientNetworkable*
CLocalNetworkBackdoor::GetCurrentCachedNetworkable(int iEnt)
{
	// Validate the slot and entity list before looking up either pointer.
	if (iEnt < 0 || iEnt >= MAX_EDICTS || !entitylist)
		return NULL;

	IClientNetworkable* pCached =
		m_CachedEntState[iEnt].m_pNetworkable;

	// A missing cached object is not a valid networkable. In particular, do not
	// allow NULL == NULL below to fall through to a virtual call on pCurrent.
	if (!pCached)
		return NULL;

	IClientNetworkable* pCurrent =
		entitylist->GetClientNetworkable(iEnt);

	// Compare against the entity-list-owned pointer before dereferencing the
	// cached pointer; it may have been destroyed or replaced.
	if (pCurrent != pCached)
		return NULL;

	IClientUnknown* pUnknown =
		pCurrent->GetIClientUnknown();
	if (!pUnknown)
		return NULL;

	const CBaseHandle& hEntity =
		pUnknown->GetRefEHandle();

	if (!hEntity.IsValid() ||
		hEntity.GetEntryIndex() != iEnt ||
		hEntity.GetSerialNumber() !=
		m_CachedEntState[iEnt].m_iSerialNumber)
	{
		return NULL;
	}
	return pCurrent;
}

void CLocalNetworkBackdoor::ClearCachedEntity(int iEnt)
{
	if (iEnt < 0 || iEnt >= MAX_EDICTS)
		return;

	CCachedEntState& cached = m_CachedEntState[iEnt];
	cached.m_pNetworkable = NULL;
	cached.m_iSerialNumber = -1;
	cached.m_bDormant = false;
	cached.m_pDataPointer = NULL;
	m_PrevEntsAlive.Clear(iEnt);
	m_EntsAlive.Clear(iEnt);
}

void CLocalNetworkBackdoor::ReleaseCachedNetworkable(int iEnt)
{
	if (iEnt < 0 || iEnt >= MAX_EDICTS)
		return;

	IClientNetworkable* pCurrent = GetCurrentCachedNetworkable(iEnt);
	// Clear the cache before Release(): it may remove the entity from the list
	// or re-enter engine code.
	ClearCachedEntity(iEnt);
	if (pCurrent)
		pCurrent->Release();
}
