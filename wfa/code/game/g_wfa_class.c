/*
 * g_wfa_class.c — WFA class system: definitions, selection, and spawning
 */
#include "g_local.h"

//==========================================================================
// Class model/skin table — indexed by wfaClass_t
// Each class has a specific base model and team-colored skin
//==========================================================================
typedef struct {
	const char *model;		// base model name
	const char *redSkin;	// red team skin
	const char *blueSkin;	// blue team skin
} wfaClassModel_t;

static const wfaClassModel_t classModels[CLASS_NUM_CLASSES] = {
	{ "sarge",     "default",       "default" },		// CLASS_NONE
	{ "slash",     "redrecon",      "bluerecon" },		// CLASS_RECON
	{ "bitterman", "redsniper",     "bluesniper" },	// CLASS_SNIPER
	{ "visor",     "redarsonist",   "bluearsonist" },	// CLASS_ARSONIST
	{ "major",     "redgunner",     "bluegunner" },	// CLASS_GUNNER
	{ "keel",      "redcyborg",     "bluecyborg" },	// CLASS_CYBORG
	{ "ranger",    "redmarine",     "bluemarine" },	// CLASS_MARINE
	{ "razor",     "redassassin",   "blueassassin" },	// CLASS_SPY
	{ "sarge",     "redengineer",   "blueengineer" },	// CLASS_ENGINEER
	{ "mynx",      "rednurse",      "bluenurse" },	// CLASS_NURSE
};

//==========================================================================
// Class configuration table
// Indexed by wfaClass_t — CLASS_NONE (0) is unused placeholder
//==========================================================================
wfaClassConfig_t wfaClasses[CLASS_NUM_CLASSES] = {
	// CLASS_NONE
	{
		"None", 100, 0, 1.0f, 0, {0}, {0},
		GREN_NONE, GREN_NONE, 0, qfalse, qfalse
	},
	// CLASS_RECON — fast scout with grapple, scanner, goodyear/flash grenades
	{
		"Recon", 100, 50, 1.3f,
		(1 << WP_PISTOL) | (1 << WP_UZI),
		{ [WP_PISTOL] = 40, [WP_UZI] = 100, [WFA_AMMO_CELLS] = 50 },
		{ [WP_PISTOL] = 80, [WP_UZI] = 200, [WFA_AMMO_CELLS] = 100 },
		GREN_GOODYEAR, GREN_FLASH, 3, qtrue, qtrue
	},
	// CLASS_SNIPER — long range, pipebombs, grapple
	{
		"Sniper", 100, 50, 1.0f,
		(1 << WP_SINGLESHOTGUN) | (1 << WP_RAILGUN) | (1 << WP_SNIPERRIFLE),
		{ [WP_SINGLESHOTGUN] = 16, [WP_RAILGUN] = 10, [WP_SNIPERRIFLE] = 30, [WFA_AMMO_CELLS] = 50 },
		{ [WP_SINGLESHOTGUN] = 32, [WP_RAILGUN] = 20, [WP_SNIPERRIFLE] = 60, [WFA_AMMO_CELLS] = 100 },
		GREN_PIPEBOMB, GREN_HAND, WFA_MAX_PIPEBOMBS, qtrue, qfalse
	},
	// CLASS_ARSONIST — fire/ice weapons, napalm grenades
	{
		"Arsonist", 100, 100, 1.0f,
		(1 << WP_FLAMETHROWER) | (1 << WP_NAPALM_LAUNCHER) | (1 << WP_FREEZEGUN),
		{ [WP_FLAMETHROWER] = 100, [WP_NAPALM_LAUNCHER] = 20, [WP_FREEZEGUN] = 100, [WFA_AMMO_CELLS] = 50 },
		{ [WP_FLAMETHROWER] = 200, [WP_NAPALM_LAUNCHER] = 40, [WP_FREEZEGUN] = 200, [WFA_AMMO_CELLS] = 100 },
		GREN_NAPALM, GREN_HAND, 3, qfalse, qfalse
	},
	// CLASS_GUNNER — heavy firepower
	{
		"Gunner", 100, 200, 0.85f,
		(1 << WP_MACHINEGUN) | (1 << WP_MEGACHAINGUN) | (1 << WP_FLACHETTEGUN),
		{ [WP_MACHINEGUN] = 100, [WP_MEGACHAINGUN] = 200, [WP_FLACHETTEGUN] = 30, [WFA_AMMO_CELLS] = 100 },
		{ [WP_MACHINEGUN] = 200, [WP_MEGACHAINGUN] = 400, [WP_FLACHETTEGUN] = 60, [WFA_AMMO_CELLS] = 200 },
		GREN_SHRAPNEL, GREN_HAND, 2, qfalse, qfalse
	},
	// CLASS_CYBORG — sentry killer, grenade launcher, lightning
	{
		"Cyborg", 100, 150, 1.0f,
		(1 << WP_SENTRYKILLER) | (1 << WP_LIGHTNING) | (1 << WP_GRENADE_LAUNCHER),
		{ [WP_SENTRYKILLER] = 10, [WP_LIGHTNING] = 100, [WP_GRENADE_LAUNCHER] = 15, [WFA_AMMO_CELLS] = 200 },
		{ [WP_SENTRYKILLER] = 20, [WP_LIGHTNING] = 200, [WP_GRENADE_LAUNCHER] = 30, [WFA_AMMO_CELLS] = 400 },
		GREN_SHRAPNEL, GREN_HAND, 2, qfalse, qfalse
	},
	// CLASS_MARINE — rockets, hyperblaster, proximity mines, grapple
	{
		"Marine", 100, 150, 1.0f,
		(1 << WP_SINGLESHOTGUN) | (1 << WP_ROCKET_LAUNCHER) | (1 << WP_HYPERBLASTER),
		{ [WP_SINGLESHOTGUN] = 16, [WP_ROCKET_LAUNCHER] = 30, [WP_HYPERBLASTER] = 80, [WFA_AMMO_CELLS] = 100 },
		{ [WP_SINGLESHOTGUN] = 32, [WP_ROCKET_LAUNCHER] = 60, [WP_HYPERBLASTER] = 160, [WFA_AMMO_CELLS] = 200 },
		GREN_PROXIMITY, GREN_HAND, 4, qtrue, qfalse
	},
	// CLASS_SPY — stealth, disguise, cloak, camera, grapple
	{
		"Assassin", 100, 50, 1.1f,
		(1 << WP_KNIFE) | (1 << WP_PISTOL) | (1 << WP_UZI),
		{ [WP_KNIFE] = 1, [WP_PISTOL] = 40, [WP_UZI] = 100, [WFA_AMMO_CELLS] = 100 },
		{ [WP_KNIFE] = 1, [WP_PISTOL] = 80, [WP_UZI] = 200, [WFA_AMMO_CELLS] = 200 },
		GREN_FLASH, GREN_HAND, 2, qtrue, qfalse
	},
	// CLASS_ENGINEER — sentry gun, supply depot, EMP grenade, grapple
	{
		"Engineer", 100, 100, 1.0f,
		(1 << WP_SHOTGUN) | (1 << WP_IONFUSER),
		{ [WP_SHOTGUN] = 25, [WP_IONFUSER] = 40, [WFA_AMMO_CELLS] = 200 },
		{ [WP_SHOTGUN] = 50, [WP_IONFUSER] = 80, [WFA_AMMO_CELLS] = 400 },
		GREN_EMP, GREN_HAND, 3, qtrue, qfalse
	},
	// CLASS_NURSE — healer, drugs, dart launcher
	{
		"Nurse", 100, 50, 1.0f,
		(1 << WP_SHOTGUN) | (1 << WP_UZI) | (1 << WP_DART_LAUNCHER),
		{ [WP_SHOTGUN] = 25, [WP_UZI] = 100, [WP_DART_LAUNCHER] = 30, [WFA_AMMO_CELLS] = 100 },
		{ [WP_SHOTGUN] = 50, [WP_UZI] = 200, [WP_DART_LAUNCHER] = 60, [WFA_AMMO_CELLS] = 200 },
		GREN_PLAGUE, GREN_HAND, 3, qfalse, qfalse
	},
};

/*
 * WFA_InitClasses — called from G_InitGame
 */
void WFA_InitClasses( void ) {
	memset( level.classCount, 0, sizeof( level.classCount ) );
	memset( level.classLimits, 0, sizeof( level.classLimits ) );
}

/*
 * WFA_ClassName — human-readable name
 */
const char *WFA_ClassName( wfaClass_t playerClass ) {
	if ( playerClass <= CLASS_NONE || playerClass >= CLASS_NUM_CLASSES ) {
		return "None";
	}
	return wfaClasses[playerClass].name;
}

/*
 * WFA_GetClassModel — returns model and skin strings for a class/team combo.
 * Used by ClientUserinfoChanged to force class-appropriate appearances.
 */
void WFA_GetClassModel( wfaClass_t playerClass, int team,
						char *model, int modelSize,
						char *headModel, int headModelSize )
{
	const wfaClassModel_t *cm;
	const char *skin;

	if ( playerClass <= CLASS_NONE || playerClass >= CLASS_NUM_CLASSES ) {
		// no class yet — use default
		return;
	}

	cm = &classModels[playerClass];
	skin = ( team == TEAM_RED ) ? cm->redSkin : cm->blueSkin;

	Com_sprintf( model, modelSize, "%s/%s", cm->model, skin );
	Com_sprintf( headModel, headModelSize, "%s/%s", cm->model, skin );
}

/*
 * WFA_ClassCount_Update — recount all classes per team from live clients
 */
void WFA_ClassCount_Update( void ) {
	int i;
	gclient_t *cl;

	memset( level.classCount, 0, sizeof( level.classCount ) );

	for ( i = 0; i < level.maxclients; i++ ) {
		cl = &level.clients[i];
		if ( cl->pers.connected != CON_CONNECTED ) {
			continue;
		}
		if ( cl->sess.sessionTeam != TEAM_RED && cl->sess.sessionTeam != TEAM_BLUE ) {
			continue;
		}
		if ( cl->sess.playerClass > CLASS_NONE && cl->sess.playerClass < CLASS_NUM_CLASSES ) {
			level.classCount[cl->sess.sessionTeam][cl->sess.playerClass]++;
		}
	}
}

/*
 * WFA_ClassAvailable — check if a team slot exists for this class
 */
qboolean WFA_ClassAvailable( int team, wfaClass_t playerClass ) {
	int limit;

	if ( playerClass <= CLASS_NONE || playerClass >= CLASS_NUM_CLASSES ) {
		return qfalse;
	}
	limit = level.classLimits[playerClass];
	if ( limit <= 0 ) {
		return qtrue;	// 0 = unlimited
	}
	if ( level.classCount[team][playerClass] >= limit ) {
		return qfalse;
	}
	return qtrue;
}

/*
 * WFA_SetClass — assign a class; returns qfalse if not allowed
 */
qboolean WFA_SetClass( gentity_t *ent, wfaClass_t playerClass ) {
	gclient_t *client = ent->client;

	if ( playerClass <= CLASS_NONE || playerClass >= CLASS_NUM_CLASSES ) {
		trap_SendServerCommand( ent - g_entities,
			"print \"Invalid class.\n\"" );
		return qfalse;
	}

	if ( client->sess.sessionTeam != TEAM_RED &&
		 client->sess.sessionTeam != TEAM_BLUE ) {
		trap_SendServerCommand( ent - g_entities,
			"print \"You must join a team first.\n\"" );
		return qfalse;
	}

	if ( !WFA_ClassAvailable( client->sess.sessionTeam, playerClass ) ) {
		trap_SendServerCommand( ent - g_entities,
			va( "print \"Sorry, %s is not available on your team right now.\n\"",
				WFA_ClassName( playerClass ) ) );
		return qfalse;
	}

	// if they're alive and already have a class, queue it for next spawn
	if ( client->sess.playerClass != CLASS_NONE &&
		 client->ps.stats[STAT_HEALTH] > 0 ) {
		client->sess.nextClass = playerClass;
		trap_SendServerCommand( ent - g_entities,
			va( "print \"You will respawn as %s.\n\"",
				WFA_ClassName( playerClass ) ) );
		return qtrue;
	}

	// immediate class assignment
	{
		qboolean wasClassNone = (client->sess.playerClass == CLASS_NONE);
		client->sess.playerClass = playerClass;
		client->sess.nextClass = CLASS_NONE;
		WFA_ClassCount_Update();

		// update configstring so cgame gets the new class model/skin
		ClientUserinfoChanged( ent - g_entities );

		trap_SendServerCommand( ent - g_entities,
			va( "print \"You are now a %s.\n\"", WFA_ClassName( playerClass ) ) );

		// if first class selection, respawn with class loadout
		if ( wasClassNone ) {
			// clear spectator state so ClientSpawn places them in the world
			client->sess.spectatorState = SPECTATOR_NOT;
			ClientSpawn( ent );
		}

		return qtrue;
	}
}

/*
 * WFA_ApplyClassConfig — set health, armor, weapons, speed for the player's
 * class.  Called from ClientSpawn() after the player state is initialized.
 */
void WFA_ApplyClassConfig( gentity_t *ent ) {
	gclient_t *client = ent->client;
	wfaClassConfig_t *cfg;
	int i;

	// if a next-class was queued, apply it now
	if ( client->sess.nextClass != CLASS_NONE ) {
		client->sess.playerClass = client->sess.nextClass;
		client->sess.nextClass = CLASS_NONE;
		WFA_ClassCount_Update();
	}

	if ( client->sess.playerClass <= CLASS_NONE ||
		 client->sess.playerClass >= CLASS_NUM_CLASSES ) {
		return;	// no class selected yet
	}

	cfg = &wfaClasses[client->sess.playerClass];

	// health & armor
	ent->health = cfg->maxHealth;
	client->ps.stats[STAT_HEALTH] = cfg->maxHealth;
	client->ps.stats[STAT_MAX_HEALTH] = cfg->maxHealth;
	client->ps.stats[STAT_ARMOR] = cfg->maxArmor;
	client->pers.maxHealth = cfg->maxHealth;

	// clear weapons, then grant class weapons
	client->ps.stats[STAT_WEAPONS] = 0;
	for ( i = WP_NONE + 1; i < WP_NUM_WEAPONS; i++ ) {
		if ( cfg->weapons & (1 << i) ) {
			client->ps.stats[STAT_WEAPONS] |= (1 << i);
			if ( cfg->startAmmo[i] > 0 ) {
				client->ps.ammo[i] = cfg->startAmmo[i];
			} else {
				client->ps.ammo[i] = 50;	// default starting ammo
			}
		}
	}
	// always give gauntlet/wrench as fallback
	client->ps.stats[STAT_WEAPONS] |= (1 << WP_GAUNTLET);

	// grapple
	if ( cfg->hasGrapple ) {
		client->ps.stats[STAT_WEAPONS] |= (1 << WP_GRAPPLING_HOOK);
	}

	// speed (applied via pmove in bg_pmove.c later, store in ps)
	// For now we'll handle it by setting a custom field or adjusting g_speed

	// grenade type & count
	client->grenadeCount = cfg->maxGrenades;
	client->selectedGrenade = 0;

	// clear WFA status effects
	client->isDisguised = qfalse;
	client->isCloaked = qfalse;
	client->cloakEnergy = (client->sess.playerClass == CLASS_SPY) ? 100 : 0;
	client->isOnFire = qfalse;
	client->isPlagued = qfalse;
	client->isFrozen = qfalse;
	client->isCrippled = qfalse;
	client->sentry = NULL;
	client->depot = NULL;
	client->camera = NULL;
	client->numPipebombs = 0;
	memset( client->pipebombs, 0, sizeof( client->pipebombs ) );
	client->activeDrug = DRUG_NONE;
	client->sentryLevel = 0;
	client->specialCooldown = 0;
	client->scannerNextTime = 0;
}

/*
 * Cmd_Class_f — handle "class <name|number>" console command
 */
void Cmd_Class_f( gentity_t *ent ) {
	char arg[MAX_TOKEN_CHARS];
	wfaClass_t cls;
	int i;

	if ( trap_Argc() < 2 ) {
		trap_SendServerCommand( ent - g_entities,
			"print \"Usage: class <name|number>\n"
			"  1-Recon 2-Sniper 3-Arsonist 4-Gunner 5-Cyborg\n"
			"  6-Marine 7-Assassin 8-Engineer 9-Nurse\n\"" );
		return;
	}

	trap_Argv( 1, arg, sizeof( arg ) );

	// try numeric
	cls = atoi( arg );
	if ( cls > CLASS_NONE && cls < CLASS_NUM_CLASSES ) {
		WFA_SetClass( ent, cls );
		return;
	}

	// try name match
	for ( i = 1; i < CLASS_NUM_CLASSES; i++ ) {
		if ( !Q_stricmp( arg, wfaClasses[i].name ) ) {
			WFA_SetClass( ent, (wfaClass_t)i );
			return;
		}
	}

	// accept "spy" as alias for assassin
	if ( !Q_stricmp( arg, "spy" ) ) {
		WFA_SetClass( ent, CLASS_SPY );
		return;
	}

	trap_SendServerCommand( ent - g_entities,
		va( "print \"%s is not a valid classname.\n\"", arg ) );
}
