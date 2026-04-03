/*
 * g_wfa_abilities.c — WFA class-specific special abilities
 *
 * Spy:      disguise, cloak, camera
 * Recon:    motion scanner
 * Engineer: supply depot (sentry is in g_wfa_sentry.c)
 * Cyborg:   plasma bomb
 */
#include "g_local.h"

// forward declarations
static void WFA_DrugThink( gentity_t *ent );

//==========================================================================
// Utility — grenade name lookup
//==========================================================================

const char *WFA_GrenName( int grenType ) {
	switch ( grenType ) {
	case GREN_HAND:			return "Hand Grenade";
	case GREN_FLASH:		return "Flash Grenade";
	case GREN_NAPALM:		return "Napalm Grenade";
	case GREN_PLAGUE:		return "Plague Grenade";
	case GREN_EMP:			return "EMP Grenade";
	case GREN_PIPEBOMB:		return "Pipe Bomb";
	case GREN_TURRET:		return "Turret Grenade";
	case GREN_GOODYEAR:		return "Goodyear Grenade";
	case GREN_MAGNOTRON:	return "Magnotron Grenade";
	case GREN_PROXIMITY:	return "Proximity Mine";
	case GREN_SHRAPNEL:		return "Shrapnel Grenade";
	default:				return "Grenade";
	}
}

//==========================================================================
// SPY — Disguise
//==========================================================================

/*
 * Cmd_Disguise_f — "disguise"
 * Spy disguises as a random enemy class. Breaks on attack or damage.
 */
void Cmd_Disguise_f( gentity_t *ent ) {
	gclient_t *client = ent->client;

	if ( client->sess.playerClass != CLASS_SPY ) {
		trap_SendServerCommand( ent-g_entities, "print \"Only assassins can disguise themselves.\n\"" );
		return;
	}

	if ( client->isDisguised ) {
		// drop disguise
		client->isDisguised = qfalse;
		trap_SendServerCommand( -1, va("disguise %d 0 0", ent-g_entities) );
		trap_SendServerCommand( ent-g_entities, "print \"Disguise removed.\n\"" );
		return;
	}

	if ( level.time < client->specialCooldown ) {
		trap_SendServerCommand( ent-g_entities, "print \"Ability on cooldown.\n\"" );
		return;
	}

	// pick enemy team
	if ( client->sess.sessionTeam == TEAM_RED ) {
		client->disguiseTeam = TEAM_BLUE;
	} else if ( client->sess.sessionTeam == TEAM_BLUE ) {
		client->disguiseTeam = TEAM_RED;
	} else {
		return;
	}

	// pick a random class that enemy team has (or just random)
	client->disguiseClass = CLASS_RECON + (rand() % (CLASS_NUM_CLASSES - 1));
	client->isDisguised = qtrue;
	client->disguiseExpireTime = level.time + WFA_DISGUISE_TIME;
	client->specialCooldown = level.time + 3000; // 3s cooldown to re-disguise

	// broadcast disguise info to all clients
	trap_SendServerCommand( -1, va("disguise %d %d %d",
		ent-g_entities, client->disguiseClass, client->disguiseTeam) );

	trap_SendServerCommand( ent-g_entities, va("print \"Disguised as %s %s.\n\"",
		client->disguiseTeam == TEAM_RED ? "Red" : "Blue",
		WFA_ClassName( client->disguiseClass )) );
}

/*
 * WFA_BreakDisguise — called when spy attacks or takes damage
 */
void WFA_BreakDisguise( gentity_t *ent ) {
	if ( ent->client && ent->client->isDisguised ) {
		ent->client->isDisguised = qfalse;
		trap_SendServerCommand( -1, va("disguise %d 0 0", ent-g_entities) );
		trap_SendServerCommand( ent-g_entities, "print \"Disguise broken!\n\"" );
	}
}

//==========================================================================
// SPY — Cloak
//==========================================================================

/*
 * Cmd_Cloak_f — "cloak"
 * Toggle invisibility. Drains cells over time.
 */
void Cmd_Cloak_f( gentity_t *ent ) {
	gclient_t *client = ent->client;

	if ( client->sess.playerClass != CLASS_SPY ) {
		trap_SendServerCommand( ent-g_entities, "print \"Only assassins can cloak.\n\"" );
		return;
	}

	if ( client->isCloaked ) {
		client->isCloaked = qfalse;
		trap_SendServerCommand( ent-g_entities, "print \"^3Cloaking Disengaged!, You are now visible\n\"" );
		trap_SendServerCommand( ent-g_entities, "cloakthirdperson 0" );
		return;
	}

	if ( client->cloakEnergy <= 0 ) {
		trap_SendServerCommand( ent-g_entities, "print \"Not enough energy to cloak.\n\"" );
		return;
	}

	client->isCloaked = qtrue;
	trap_SendServerCommand( ent-g_entities, "print \"Cloaked.\n\"" );
	trap_SendServerCommand( ent-g_entities, "cloakthirdperson 1" );
}

/*
 * WFA_CloakThink — drain cloak energy each second, called from status think
 */
void WFA_CloakThink( gentity_t *ent ) {
	gclient_t *client = ent->client;

	if ( !client->isCloaked ) {
		return;
	}

	client->cloakEnergy -= WFA_CLOAK_DRAIN;
	if ( client->cloakEnergy <= 0 ) {
		client->cloakEnergy = 0;
		client->isCloaked = qfalse;
		trap_SendServerCommand( ent-g_entities, "print \"Cloak energy depleted.\n\"" );
		trap_SendServerCommand( ent-g_entities, "cloakthirdperson 0" );
	}

	// send cloak energy update to client (energy, maxEnergy)
	trap_SendServerCommand( ent-g_entities, va("updatecloak %d %d", client->cloakEnergy, WFA_CLOAK_MAX_ENERGY) );
}

/*
 * WFA_BreakCloak — attacking decloaks the spy
 */
void WFA_BreakCloak( gentity_t *ent ) {
	if ( ent->client && ent->client->isCloaked ) {
		ent->client->isCloaked = qfalse;
		ent->s.eFlags &= ~EF_NODRAW;
		ent->r.svFlags &= ~SVF_NOCLIENT;
		trap_SendServerCommand( ent-g_entities, "print \"Cloak broken!\n\"" );
	}
}

//==========================================================================
// SPY — Camera
//==========================================================================

/*
 * WFA_CameraDie — camera entity destroyed
 */
void WFA_CameraDie( gentity_t *self, gentity_t *inflictor, gentity_t *attacker,
					int damage, int mod ) {
	if ( self->r.ownerNum >= 0 && self->r.ownerNum < MAX_CLIENTS ) {
		gentity_t *owner = &g_entities[self->r.ownerNum];
		if ( owner->client ) {
			owner->client->camera = NULL;
			owner->client->viewingCamera = qfalse;
			trap_SendServerCommand( self->r.ownerNum, "usecamera 0" );
			trap_SendServerCommand( self->r.ownerNum, "print \"^3Camera Destroyed.\n\"" );
			trap_SendServerCommand( self->r.ownerNum, "specactive" );
		}
	}
	G_FreeEntity( self );
}

/*
 * Cmd_Camera_f — "camera" / "spycam"
 * Deploy a camera entity at current location. Spy sees through it.
 * First press: deploy. Second press: toggle view. Third press: remove.
 */
void Cmd_Camera_f( gentity_t *ent ) {
	gclient_t *client = ent->client;
	gentity_t *cam;

	if ( client->sess.playerClass != CLASS_SPY ) {
		trap_SendServerCommand( ent-g_entities, "print \"Only assassins can use cameras.\n\"" );
		return;
	}

	// if we already have a camera, toggle viewing
	if ( client->camera ) {
		if ( client->viewingCamera ) {
			// turn off camera view (camera stays deployed)
			client->viewingCamera = qfalse;
			trap_SendServerCommand( ent-g_entities, "usecamera 0" );
			trap_SendServerCommand( ent-g_entities, "print \"Camera View Turned Off.\n\"" );
		} else {
			// turn on camera view
			client->viewingCamera = qtrue;
			trap_SendServerCommand( ent-g_entities,
				va( "usecamera %d", client->camera->s.number ) );
		}
		return;
	}

	// cells cost
	if ( client->ps.ammo[WFA_AMMO_CELLS] < WFA_CELLS_CAMERA ) {
		trap_SendServerCommand( ent-g_entities, "print \"^3Not enough cells for a Camera.\n\"" );
		return;
	}
	client->ps.ammo[WFA_AMMO_CELLS] -= WFA_CELLS_CAMERA;

	cam = G_Spawn();
	cam->classname = "spycam";
	cam->r.ownerNum = ent->s.number;
	VectorCopy( ent->r.currentOrigin, cam->s.origin );
	VectorCopy( ent->r.currentOrigin, cam->r.currentOrigin );
	cam->s.eType = ET_GENERAL;
	cam->s.modelindex = G_ModelIndex( "models/specials/alarm/alarm.md3" );
	cam->r.svFlags = SVF_USE_CURRENT_ORIGIN;
	cam->health = 30;
	cam->takedamage = qtrue;
	cam->die = WFA_CameraDie;
	cam->parent = ent;

	// small bounding box, can be shot
	VectorSet( cam->r.mins, -4, -4, -4 );
	VectorSet( cam->r.maxs, 4, 4, 4 );
	cam->r.contents = CONTENTS_SOLID;

	trap_LinkEntity( cam );
	client->camera = cam;
	client->viewingCamera = qfalse;

	trap_SendServerCommand( ent-g_entities, "print \"^3Camera on.\n\"" );
	trap_SendServerCommand( ent-g_entities, "specactive \"Camera\"" );
}

//==========================================================================
// RECON — Motion Scanner
//==========================================================================

#define WFA_SCANNER_INTERVAL	3000	// pulse every 3 seconds
#define WFA_SCANNER_RADIUS		1000	// detection range

/*
 * WFA_ScannerThink — periodic enemy detection for recon class
 * Called from WFA_AbilityThink per frame
 */
void WFA_ScannerThink( gentity_t *ent ) {
	gclient_t	*client = ent->client;
	int			i, count;
	gentity_t	*other;
	vec3_t		diff;

	if ( !wfaClasses[client->sess.playerClass].hasScanner ) {
		return;
	}

	if ( level.time < client->scannerNextTime ) {
		return;
	}

	client->scannerNextTime = level.time + WFA_SCANNER_INTERVAL;

	// count enemies within range
	count = 0;
	for ( i = 0; i < level.maxclients; i++ ) {
		other = &g_entities[i];
		if ( !other->inuse || !other->client )
			continue;
		if ( other->client->ps.stats[STAT_HEALTH] <= 0 )
			continue;
		if ( other->client->sess.sessionTeam == client->sess.sessionTeam )
			continue;
		// disguised spies evade scanner
		if ( other->client->isDisguised )
			continue;
		VectorSubtract( other->r.currentOrigin, ent->r.currentOrigin, diff );
		if ( VectorLength( diff ) < WFA_SCANNER_RADIUS ) {
			count++;
		}
	}

	if ( count > 0 ) {
		trap_SendServerCommand( ent-g_entities,
			va( "print \"Scanner: %d enem%s nearby.\n\"", count, count == 1 ? "y" : "ies" ) );
	}
}

//==========================================================================
// ENGINEER — Supply Depot
//==========================================================================

#define WFA_DEPOT_RADIUS	128
#define WFA_DEPOT_HEAL		2		// HP per second to nearby teammates
#define WFA_DEPOT_ARMOR		1		// armor per second to nearby teammates
#define WFA_DEPOT_AMMO_INTERVAL	3000	// ammo restock every 3s
#define WFA_DEPOT_HEALTH	200

static void WFA_DepotThink( gentity_t *self ) {
	int			i;
	gentity_t	*other;
	gclient_t	*ownerClient;
	vec3_t		diff;

	self->nextthink = level.time + 1000;

	// find owner
	if ( self->r.ownerNum < 0 || self->r.ownerNum >= MAX_CLIENTS ) {
		G_FreeEntity( self );
		return;
	}
	ownerClient = g_entities[self->r.ownerNum].client;
	if ( !ownerClient || ownerClient->depot != self ) {
		G_FreeEntity( self );
		return;
	}

	// heal and resupply nearby teammates
	for ( i = 0; i < level.maxclients; i++ ) {
		other = &g_entities[i];
		if ( !other->inuse || !other->client )
			continue;
		if ( other->client->ps.stats[STAT_HEALTH] <= 0 )
			continue;
		if ( other->client->sess.sessionTeam != ownerClient->sess.sessionTeam )
			continue;

		VectorSubtract( other->r.currentOrigin, self->r.currentOrigin, diff );
		if ( VectorLength( diff ) > WFA_DEPOT_RADIUS )
			continue;

		// heal
		if ( other->health < other->client->ps.stats[STAT_MAX_HEALTH] ) {
			other->health += WFA_DEPOT_HEAL;
			if ( other->health > other->client->ps.stats[STAT_MAX_HEALTH] ) {
				other->health = other->client->ps.stats[STAT_MAX_HEALTH];
			}
			other->client->ps.stats[STAT_HEALTH] = other->health;
		}

		// repair armor
		{
			wfaClassConfig_t *cfg = &wfaClasses[other->client->sess.playerClass];
			if ( other->client->ps.stats[STAT_ARMOR] < cfg->maxArmor ) {
				other->client->ps.stats[STAT_ARMOR] += WFA_DEPOT_ARMOR;
				if ( other->client->ps.stats[STAT_ARMOR] > cfg->maxArmor )
					other->client->ps.stats[STAT_ARMOR] = cfg->maxArmor;
			}
		}

		// resupply ammo and grenades (every 3s interval, use generic1 as timer)
		if ( level.time - self->s.generic1 >= WFA_DEPOT_AMMO_INTERVAL ) {
			wfaClassConfig_t *cfg = &wfaClasses[other->client->sess.playerClass];
			int w;
			// weapon ammo
			for ( w = 0; w < WP_NUM_WEAPONS; w++ ) {
				if ( cfg->maxAmmo[w] > 0 &&
					 other->client->ps.ammo[w] < cfg->maxAmmo[w] ) {
					other->client->ps.ammo[w] += cfg->startAmmo[w] / 4;
					if ( other->client->ps.ammo[w] > cfg->maxAmmo[w] )
						other->client->ps.ammo[w] = cfg->maxAmmo[w];
				}
			}
			// grenades
			if ( other->client->grenadeCount < cfg->maxGrenades ) {
				other->client->grenadeCount++;
			}
		}
	}

	// update ammo timer
	if ( level.time - self->s.generic1 >= WFA_DEPOT_AMMO_INTERVAL ) {
		self->s.generic1 = level.time;
	}
}

/*
 * WFA_DepotDie — called when supply depot is destroyed
 */
static void WFA_DepotDie( gentity_t *self, gentity_t *inflictor, gentity_t *attacker,
						   int damage, int mod ) {
	if ( self->r.ownerNum >= 0 && self->r.ownerNum < MAX_CLIENTS ) {
		gentity_t *owner = &g_entities[self->r.ownerNum];
		if ( owner->client && owner->client->depot == self ) {
			owner->client->depot = NULL;
			trap_SendServerCommand( self->r.ownerNum, "print \"Your supply depot was destroyed!\n\"" );
			trap_SendServerCommand( self->r.ownerNum, "specactive" );
		}
	}
	G_FreeEntity( self );
}

/*
 * Cmd_Depot_f — "depot"
 * Engineer deploys or removes a supply depot.
 */
void Cmd_Depot_f( gentity_t *ent ) {
	gclient_t	*client = ent->client;
	gentity_t	*depot;

	if ( client->sess.playerClass != CLASS_ENGINEER ) {
		trap_SendServerCommand( ent-g_entities, "print \"Only Engineers can build depots.\n\"" );
		return;
	}

	// if we already have a depot, destroy it
	if ( client->depot ) {
		G_FreeEntity( client->depot );
		client->depot = NULL;
		trap_SendServerCommand( ent-g_entities, "print \"Depot removed.\n\"" );
		trap_SendServerCommand( ent-g_entities, "specactive" );
		return;
	}

	// cells cost
	if ( client->ps.ammo[WFA_AMMO_CELLS] < WFA_CELLS_DEPOT ) {
		trap_SendServerCommand( ent-g_entities,
			va( "print \"^3You need %d cells for a Supply Depot.\n\"", WFA_CELLS_DEPOT ) );
		return;
	}
	client->ps.ammo[WFA_AMMO_CELLS] -= WFA_CELLS_DEPOT;

	depot = G_Spawn();
	depot->classname = "wfa_depot";
	depot->r.ownerNum = ent->s.number;
	VectorCopy( ent->r.currentOrigin, depot->s.origin );
	VectorCopy( ent->r.currentOrigin, depot->r.currentOrigin );
	depot->s.eType = ET_GENERAL;
	if ( client->sess.sessionTeam == TEAM_RED ) {
		depot->s.modelindex = G_ModelIndex( "models/specials/engdepot/redengdepot.md3" );
	} else {
		depot->s.modelindex = G_ModelIndex( "models/specials/engdepot/blueengdepot.md3" );
	}
	depot->health = WFA_DEPOT_HEALTH;
	depot->takedamage = qtrue;
	depot->die = WFA_DepotDie;

	VectorSet( depot->r.mins, -16, -16, 0 );
	VectorSet( depot->r.maxs, 16, 16, 32 );
	depot->r.contents = CONTENTS_SOLID;
	depot->clipmask = MASK_SOLID;

	depot->think = WFA_DepotThink;
	depot->nextthink = level.time + 1000;
	depot->s.generic1 = level.time;	// ammo timer

	trap_LinkEntity( depot );
	client->depot = depot;

	trap_SendServerCommand( ent-g_entities, "print \"^3Supply Depot on.\n\"" );
	trap_SendServerCommand( ent-g_entities, "specactive SupplyDepot" );
}

//==========================================================================
// CYBORG — Plasma Bomb
//==========================================================================

#define WFA_PLASMABOMB_DAMAGE	200
#define WFA_PLASMABOMB_RADIUS	250
#define WFA_PLASMABOMB_COOLDOWN	15000

#define WFA_PLASMABOMB_FUSE_SHORT	2000
#define WFA_PLASMABOMB_FUSE_MEDIUM	4000
#define WFA_PLASMABOMB_FUSE_LONG	8000

/*
 * Cmd_PlasmaBomb_f — "plasmabomb [short|medium|long]"
 * Cyborg throws a delayed plasma bomb that does heavy splash damage.
 * Timer can be short (2s), medium (4s), or long (8s).
 */
void Cmd_PlasmaBomb_f( gentity_t *ent ) {
	gclient_t	*client = ent->client;
	gentity_t	*bolt;
	vec3_t		forward, start;
	char		arg[MAX_TOKEN_CHARS];
	int			fuseTime;

	if ( client->sess.playerClass != CLASS_CYBORG ) {
		trap_SendServerCommand( ent-g_entities, "print \"Only Cyborgs can use plasma bombs.\n\"" );
		return;
	}

	if ( level.time < client->specialCooldown ) {
		trap_SendServerCommand( ent-g_entities, "print \"Ability on cooldown.\n\"" );
		return;
	}

	// cells cost
	if ( client->ps.ammo[WFA_AMMO_CELLS] < WFA_CELLS_PLASMABOMB ) {
		trap_SendServerCommand( ent-g_entities,
			"print \"^3Not enough cells (50) for Plasma Bomb.\n\"" );
		return;
	}
	client->ps.ammo[WFA_AMMO_CELLS] -= WFA_CELLS_PLASMABOMB;

	// parse timer mode
	trap_Argv( 1, arg, sizeof( arg ) );
	if ( Q_stricmp( arg, "short" ) == 0 ) {
		fuseTime = WFA_PLASMABOMB_FUSE_SHORT;
	} else if ( Q_stricmp( arg, "long" ) == 0 ) {
		fuseTime = WFA_PLASMABOMB_FUSE_LONG;
	} else {
		fuseTime = WFA_PLASMABOMB_FUSE_MEDIUM;	// default
	}

	AngleVectors( client->ps.viewangles, forward, NULL, NULL );
	CalcMuzzlePoint( ent, forward, NULL, NULL, start );

	bolt = G_Spawn();
	bolt->classname = "wfa_plasmabomb";
	bolt->nextthink = level.time + fuseTime;
	bolt->think = G_ExplodeMissile;
	bolt->s.eType = ET_MISSILE;
	bolt->r.svFlags = SVF_USE_CURRENT_ORIGIN;
	bolt->s.weapon = WP_PLASMAGUN;
	bolt->s.eFlags = EF_BOUNCE_HALF;
	if ( client->sess.sessionTeam == TEAM_RED ) {
		bolt->s.modelindex = G_ModelIndex( "models/specials/plasmabomb/redplasmabomb.md3" );
	} else {
		bolt->s.modelindex = G_ModelIndex( "models/specials/plasmabomb/blueplasmacore.md3" );
	}
	bolt->r.ownerNum = ent->s.number;
	bolt->parent = ent;
	bolt->damage = WFA_PLASMABOMB_DAMAGE;
	bolt->splashDamage = WFA_PLASMABOMB_DAMAGE;
	bolt->splashRadius = WFA_PLASMABOMB_RADIUS;
	bolt->methodOfDeath = MOD_PLASMABOMB;
	bolt->splashMethodOfDeath = MOD_PLASMABOMB;
	bolt->clipmask = MASK_SHOT;

	bolt->s.pos.trType = TR_GRAVITY;
	bolt->s.pos.trTime = level.time - 50;  // MISSILE_PRESTEP_TIME
	VectorCopy( start, bolt->s.pos.trBase );
	VectorScale( forward, 500, bolt->s.pos.trDelta );
	SnapVector( bolt->s.pos.trDelta );
	VectorCopy( start, bolt->r.currentOrigin );

	client->specialCooldown = level.time + WFA_PLASMABOMB_COOLDOWN;

	trap_SendServerCommand( ent-g_entities,
		va("print \"Plasma bomb thrown! (%s fuse)\\n\"",
			fuseTime == WFA_PLASMABOMB_FUSE_SHORT ? "short" :
			fuseTime == WFA_PLASMABOMB_FUSE_LONG ? "long" : "medium") );
}

/*
 * Cmd_Defuse_f — "defuse"
 * Cyborg defuses a nearby plasmabomb.
 */
void Cmd_Defuse_f( gentity_t *ent ) {
	gclient_t	*client = ent->client;
	gentity_t	*target = NULL;
	float		bestDist = 128.0f;	// max defuse range
	gentity_t	*bestTarget = NULL;
	vec3_t		v;
	float		dist;

	if ( client->sess.playerClass != CLASS_CYBORG ) {
		trap_SendServerCommand( ent-g_entities, "print \"Only Cyborgs can defuse plasma bombs.\n\"" );
		return;
	}

	// find nearest plasmabomb
	while ( (target = G_Find( target, FOFS(classname), "wfa_plasmabomb" )) != NULL ) {
		VectorSubtract( target->r.currentOrigin, ent->r.currentOrigin, v );
		dist = VectorLength( v );
		if ( dist < bestDist ) {
			bestDist = dist;
			bestTarget = target;
		}
	}

	if ( !bestTarget ) {
		trap_SendServerCommand( ent-g_entities, "print \"^3Plasmabomb not detected.\n\"" );
		return;
	}

	// defuse — if it's your own bomb, always succeeds
	// if it's an enemy bomb, 75% chance of success
	if ( bestTarget->r.ownerNum == ent->s.number ||
		 (rand() % 4) != 0 ) {
		G_FreeEntity( bestTarget );
		trap_SendServerCommand( ent-g_entities, "print \"^3Plasmabomb defused.\n\"" );
	} else {
		trap_SendServerCommand( ent-g_entities, "print \"^3Mistake defusing Plasmabomb.\n\"" );
		// failed defuse detonates it immediately
		bestTarget->nextthink = level.time;
	}
}

//==========================================================================
// Per-frame ability processing
//==========================================================================

/*
 * WFA_AbilityThink — called each frame per living client from g_active.c
 */
static void WFA_KamikazeThink( gentity_t *ent );

void WFA_AbilityThink( gentity_t *ent ) {
	gclient_t *client = ent->client;

	if ( !client || client->ps.stats[STAT_HEALTH] <= 0 ) {
		return;
	}

	if ( client->sess.playerClass <= CLASS_NONE ||
		 client->sess.playerClass >= CLASS_NUM_CLASSES ) {
		return;
	}

	// scanner pulse for recon
	WFA_ScannerThink( ent );

	// cloak drain for spy
	WFA_CloakThink( ent );

	// nurse drug effects
	WFA_DrugThink( ent );

	// cyborg kamikaze countdown
	WFA_KamikazeThink( ent );

	// nurse passive proximity heal — heal nearby teammates 2 HP per second
	if ( client->sess.playerClass == CLASS_NURSE &&
		 level.time >= client->nextHealTime ) {
		int		i;
		vec3_t	diff;
		float	dist;
		gentity_t *other;

		client->nextHealTime = level.time + 1000;

		for ( i = 0; i < level.maxclients; i++ ) {
			other = &g_entities[i];
			if ( !other->inuse || !other->client || other == ent ) {
				continue;
			}
			if ( other->client->ps.stats[STAT_HEALTH] <= 0 ) {
				continue;
			}
			if ( other->client->sess.sessionTeam != client->sess.sessionTeam ) {
				continue;
			}
			if ( other->client->ps.stats[STAT_HEALTH] >= other->client->ps.stats[STAT_MAX_HEALTH] ) {
				continue;
			}
			VectorSubtract( other->r.currentOrigin, ent->r.currentOrigin, diff );
			dist = VectorLength( diff );
			if ( dist <= 256.0f ) {
				other->health += 2;
				if ( other->health > other->client->ps.stats[STAT_MAX_HEALTH] ) {
					other->health = other->client->ps.stats[STAT_MAX_HEALTH];
				}
				other->client->ps.stats[STAT_HEALTH] = other->health;
			}
		}
	}

	// disguise expiry
	if ( client->isDisguised && level.time >= client->disguiseExpireTime ) {
		client->isDisguised = qfalse;
		trap_SendServerCommand( ent-g_entities, "print \"Disguise expired.\n\"" );
	}

	// nurse drug expiry
	if ( client->activeDrug != DRUG_NONE && level.time >= client->drugExpireTime ) {
		client->activeDrug = DRUG_NONE;
		trap_SendServerCommand( ent-g_entities, "print \"Drug effect worn off.\n\"" );
	}
}

//==========================================================================
// NURSE — Drug System
//==========================================================================

#define WFA_DRUG_DURATION		15000	// 15 seconds
#define WFA_DRUG_COOLDOWN		5000	// 5s between uses
#define WFA_DRUG_REGEN_RATE		3		// HP per second from regen drug

static const char *drugNames[] = {
	"none", "jump", "speed", "regen", "resist",
	"hallucinate", "plague", "tranq"
};

/*
 * Cmd_Drug_f — "drug <type>"
 * Nurse administers a buff drug to self.
 * Hostile drugs (hallucinate, plague, tranq) are delivered via darts.
 */
void Cmd_Drug_f( gentity_t *ent ) {
	gclient_t	*client = ent->client;
	char		arg[MAX_TOKEN_CHARS];
	drugType_t	drug = DRUG_NONE;
	int			i;

	if ( client->sess.playerClass != CLASS_NURSE ) {
		trap_SendServerCommand( ent-g_entities, "print \"Only Nurses can use drugs.\n\"" );
		return;
	}

	if ( level.time < client->specialCooldown ) {
		trap_SendServerCommand( ent-g_entities, "print \"Drug on cooldown.\n\"" );
		return;
	}

	trap_Argv( 1, arg, sizeof( arg ) );

	if ( !arg[0] ) {
		trap_SendServerCommand( ent-g_entities,
			"print \"Usage: drug <jump|speed|regen|resist>\n\"" );
		return;
	}

	// match drug name
	for ( i = 1; i < DRUG_NUM_TYPES; i++ ) {
		if ( Q_stricmp( arg, drugNames[i] ) == 0 ) {
			drug = (drugType_t)i;
			break;
		}
	}

	if ( drug == DRUG_NONE ) {
		trap_SendServerCommand( ent-g_entities,
			"print \"Unknown drug. Use: jump, speed, regen, resist\n\"" );
		return;
	}

	// only buff drugs can be self-administered
	if ( drug >= DRUG_HALLUCINATE ) {
		trap_SendServerCommand( ent-g_entities,
			"print \"Hostile drugs are delivered via darts.\n\"" );
		return;
	}

	client->activeDrug = drug;
	client->drugExpireTime = level.time + WFA_DRUG_DURATION;
	client->specialCooldown = level.time + WFA_DRUG_COOLDOWN;

	trap_SendServerCommand( ent-g_entities,
		va( "print \"Administered %s drug.\n\"", drugNames[drug] ) );
}

/*
 * WFA_ApplyDrugHit — apply a hostile drug to a target via dart impact
 * Called from Weapon_DartLauncher when dart hits an enemy.
 */
void WFA_ApplyDrugHit( gentity_t *target, gentity_t *attacker, drugType_t drug ) {
	if ( !target->client ) {
		return;
	}

	switch ( drug ) {
	case DRUG_HALLUCINATE:
		target->client->activeDrug = DRUG_HALLUCINATE;
		target->client->drugExpireTime = level.time + 10000;
		trap_SendServerCommand( target-g_entities, "print \"You've been drugged!\n\"" );
		break;
	case DRUG_PLAGUE:
		target->client->isPlagued = qtrue;
		target->client->plagueExpireTime = level.time + 10000;
		target->client->plagueAttacker = attacker->s.number;
		G_Sound( target, CHAN_AUTO, G_SoundIndex("sound/specials/plague/plague.wav") );
		break;
	case DRUG_TRANQ:
		target->client->isCrippled = qtrue;
		target->client->crippledExpireTime = level.time + 8000;
		trap_SendServerCommand( target-g_entities, "print \"You've been tranquilized!\n\"" );
		break;
	default:
		break;
	}
}

/*
 * WFA_DrugThink — apply per-second drug buff effects
 * Called from WFA_AbilityThink
 */
static void WFA_DrugThink( gentity_t *ent ) {
	gclient_t *client = ent->client;

	if ( client->activeDrug == DRUG_NONE ) {
		return;
	}

	switch ( client->activeDrug ) {
	case DRUG_REGEN:
		if ( ent->health < client->ps.stats[STAT_MAX_HEALTH] ) {
			ent->health += WFA_DRUG_REGEN_RATE;
			if ( ent->health > client->ps.stats[STAT_MAX_HEALTH] ) {
				ent->health = client->ps.stats[STAT_MAX_HEALTH];
			}
			client->ps.stats[STAT_HEALTH] = ent->health;
		}
		break;
	// jump, speed, resist are checked at point of use (pmove / damage calc)
	default:
		break;
	}
}

//==========================================================================
// ENGINEER — Sentry Gun
//==========================================================================

static void WFA_SentryThink( gentity_t *self );

/*
 * Cmd_Sentry_f — "sentry"
 * Engineer builds or upgrades sentry gun at current location.
 */
void Cmd_Sentry_f( gentity_t *ent ) {
	gclient_t	*client = ent->client;
	gentity_t	*sentry;

	if ( client->sess.playerClass != CLASS_ENGINEER ) {
		trap_SendServerCommand( ent-g_entities, "print \"Only Engineers can build sentries.\n\"" );
		return;
	}

	// if we already have a sentry, try to upgrade or repair
	if ( client->sentry && client->sentry->inuse ) {
		// repair if damaged and at max level, or upgrade if not max
		if ( client->sentryLevel >= WFA_MAX_SENTRY_LEVEL ) {
			int maxHp = WFA_SENTRY_HEALTH_3;
			if ( client->sentry->health >= maxHp ) {
				trap_SendServerCommand( ent-g_entities, "print \"Sentry is at full health and max level.\n\"" );
				return;
			}
			if ( client->ps.ammo[WFA_AMMO_CELLS] < WFA_CELLS_SENTRY_REPAIR ) {
				trap_SendServerCommand( ent-g_entities, "print \"^3You need Cells to repair the sentry gun.\n\"" );
				return;
			}
			client->ps.ammo[WFA_AMMO_CELLS] -= WFA_CELLS_SENTRY_REPAIR;
			client->sentry->health += 50;
			if ( client->sentry->health > maxHp )
				client->sentry->health = maxHp;
			trap_SendServerCommand( ent-g_entities,
				va( "print \"Sentry repaired (%d/%d HP).\n\"", client->sentry->health, maxHp ) );
			return;
		}
		// need cells to upgrade
		if ( client->ps.ammo[WFA_AMMO_CELLS] < WFA_CELLS_SENTRY_UPGRADE ) {
			trap_SendServerCommand( ent-g_entities,
				va( "print \"^3You need %d cells to upgrade sentry gun.\n\"", WFA_CELLS_SENTRY_UPGRADE ) );
			return;
		}
		client->ps.ammo[WFA_AMMO_CELLS] -= WFA_CELLS_SENTRY_UPGRADE;
		client->sentryLevel++;
		client->sentry->health = (client->sentryLevel == 2) ? WFA_SENTRY_HEALTH_2 : WFA_SENTRY_HEALTH_3;
		// update turret model for cgame
		if ( client->sentryLevel == 2 ) {
			client->sentry->s.modelindex2 = G_ModelIndex( "models/specials/sentrygun/sentryturret2.md3" );
		} else {
			client->sentry->s.modelindex2 = G_ModelIndex( "models/specials/sentrygun/sentryturret3.md3" );
		}
		client->sentry->s.frame = client->sentryLevel;
		trap_LinkEntity( client->sentry );
		trap_SendServerCommand( ent-g_entities,
			va( "print \"Sentry upgraded to level %d.\n\"", client->sentryLevel ) );
		return;
	}

	// build new sentry — cells cost
	if ( client->ps.ammo[WFA_AMMO_CELLS] < WFA_CELLS_SENTRY ) {
		trap_SendServerCommand( ent-g_entities,
			va( "print \"^3You need %d cells to create a sentry.  You only have %d.\n\"",
				WFA_CELLS_SENTRY, client->ps.ammo[WFA_AMMO_CELLS] ) );
		return;
	}
	client->ps.ammo[WFA_AMMO_CELLS] -= WFA_CELLS_SENTRY;

	sentry = G_Spawn();
	sentry->classname = "wfa_sentry";
	sentry->r.ownerNum = ent->s.number;
	VectorCopy( ent->r.currentOrigin, sentry->s.origin );
	VectorCopy( ent->r.currentOrigin, sentry->r.currentOrigin );
	// place slightly in front of engineer
	{
		vec3_t forward;
		AngleVectors( client->ps.viewangles, forward, NULL, NULL );
		VectorMA( sentry->r.currentOrigin, 64, forward, sentry->r.currentOrigin );
		VectorCopy( sentry->r.currentOrigin, sentry->s.origin );
	}

	sentry->s.eType = ET_GENERAL;
	sentry->s.modelindex = G_ModelIndex( "models/specials/sentrygun/sentrystand.md3" );
	sentry->s.modelindex2 = G_ModelIndex( "models/specials/sentrygun/sentryturret1.md3" );
	sentry->s.frame = 1;	// sentry level for cgame
	sentry->health = WFA_SENTRY_HEALTH_1;
	sentry->takedamage = qtrue;

	VectorSet( sentry->r.mins, -16, -16, 0 );
	VectorSet( sentry->r.maxs, 16, 16, 40 );
	sentry->r.contents = CONTENTS_SOLID;
	sentry->clipmask = MASK_SOLID;

	sentry->think = WFA_SentryThink;
	sentry->nextthink = level.time + 1000;

	// die function — clean up owner reference
	sentry->die = WFA_SentryDie;

	trap_LinkEntity( sentry );

	client->sentry = sentry;
	client->sentryLevel = 1;

	trap_SendServerCommand( ent-g_entities, "print \"Sentry gun deployed (level 1).\n\"" );
	trap_SendServerCommand( ent-g_entities, "specactive SentryGun" );
}

/*
 * WFA_SentryDie — called when sentry is destroyed
 */
void WFA_SentryDie( gentity_t *self, gentity_t *inflictor, gentity_t *attacker,
					int damage, int mod ) {
	gentity_t *owner;

	if ( self->r.ownerNum >= 0 && self->r.ownerNum < MAX_CLIENTS ) {
		owner = &g_entities[self->r.ownerNum];
		if ( owner->client && owner->client->sentry == self ) {
			owner->client->sentry = NULL;
			owner->client->sentryLevel = 0;
			trap_SendServerCommand( self->r.ownerNum, "print \"Your sentry was destroyed!\n\"" );
			trap_SendServerCommand( self->r.ownerNum, "specactive" );
		}
	}

	G_FreeEntity( self );
}

#define WFA_SENTRY_RANGE_1		500
#define WFA_SENTRY_RANGE_2		700
#define WFA_SENTRY_RANGE_3		900
#define WFA_SENTRY_DAMAGE_1		8
#define WFA_SENTRY_DAMAGE_2		12
#define WFA_SENTRY_DAMAGE_3		16
#define WFA_SENTRY_FIRE_RATE	200		// ms between shots

/*
 * WFA_SentryThink — autonomous targeting and firing
 */
static void WFA_SentryThink( gentity_t *self ) {
	int			i;
	gentity_t	*target, *bestTarget;
	gclient_t	*ownerClient;
	vec3_t		diff;
	float		dist, bestDist;
	float		range;
	int			damage;
	trace_t		tr;

	self->nextthink = level.time + WFA_SENTRY_FIRE_RATE;

	if ( self->r.ownerNum < 0 || self->r.ownerNum >= MAX_CLIENTS ) {
		G_FreeEntity( self );
		return;
	}
	ownerClient = g_entities[self->r.ownerNum].client;
	if ( !ownerClient || ownerClient->sentry != self ) {
		G_FreeEntity( self );
		return;
	}

	// determine stats by level
	switch ( ownerClient->sentryLevel ) {
	case 3:
		range = WFA_SENTRY_RANGE_3;
		damage = WFA_SENTRY_DAMAGE_3;
		break;
	case 2:
		range = WFA_SENTRY_RANGE_2;
		damage = WFA_SENTRY_DAMAGE_2;
		break;
	default:
		range = WFA_SENTRY_RANGE_1;
		damage = WFA_SENTRY_DAMAGE_1;
		break;
	}

	// find closest visible enemy
	bestTarget = NULL;
	bestDist = range + 1;

	for ( i = 0; i < level.maxclients; i++ ) {
		target = &g_entities[i];
		if ( !target->inuse || !target->client )
			continue;
		if ( target->client->ps.stats[STAT_HEALTH] <= 0 )
			continue;
		if ( target->client->sess.sessionTeam == ownerClient->sess.sessionTeam )
			continue;
		// disguised spies fool sentries
		if ( target->client->isDisguised &&
			 target->client->disguiseTeam == ownerClient->sess.sessionTeam )
			continue;
		// cloaked spies are invisible to sentries
		if ( target->client->isCloaked )
			continue;

		VectorSubtract( target->r.currentOrigin, self->r.currentOrigin, diff );
		dist = VectorLength( diff );
		if ( dist > range || dist >= bestDist )
			continue;

		// line of sight check
		trap_Trace( &tr, self->r.currentOrigin, NULL, NULL,
			target->r.currentOrigin, self->s.number, MASK_SHOT );
		if ( tr.entityNum != target->s.number )
			continue;

		bestTarget = target;
		bestDist = dist;
	}

	if ( !bestTarget ) {
		return;
	}

	// fire at target
	G_Damage( bestTarget, self, &g_entities[self->r.ownerNum],
		NULL, NULL, damage, 0, MOD_SENTRY );
	G_Sound( self, CHAN_WEAPON, G_SoundIndex("sound/specials/sentrygun/sentryfire.wav") );
}

//==========================================================================
// SNIPER — Decoy (fake player entity)
//==========================================================================

static void WFA_DecoyThink( gentity_t *self ) {
	// decoy lasts 30 seconds then vanishes
	if ( level.time > self->timestamp ) {
		if ( self->r.ownerNum >= 0 && self->r.ownerNum < MAX_CLIENTS ) {
			g_entities[self->r.ownerNum].client->decoy = NULL;
		}
		G_FreeEntity( self );
		return;
	}
	self->nextthink = level.time + 1000;
}

static void WFA_DecoyDie( gentity_t *self, gentity_t *inflictor, gentity_t *attacker,
						   int damage, int mod ) {
	if ( self->r.ownerNum >= 0 && self->r.ownerNum < MAX_CLIENTS ) {
		g_entities[self->r.ownerNum].client->decoy = NULL;
	}
	G_FreeEntity( self );
}

void Cmd_Decoy_f( gentity_t *ent ) {
	gclient_t	*client = ent->client;
	gentity_t	*decoy;
	vec3_t		forward, pos;

	if ( client->decoy ) {
		// remove existing decoy
		G_FreeEntity( client->decoy );
		client->decoy = NULL;
		trap_SendServerCommand( ent-g_entities, "print \"^3Decoy Off.\n\"" );
		return;
	}

	if ( level.time < client->specialCooldown ) {
		trap_SendServerCommand( ent-g_entities, "print \"Decoy not ready.\n\"" );
		return;
	}

	AngleVectors( ent->client->ps.viewangles, forward, NULL, NULL );
	VectorMA( ent->r.currentOrigin, 64, forward, pos );

	decoy = G_Spawn();
	decoy->classname = "wfa_decoy";
	decoy->s.eType = ET_PLAYER;
	decoy->r.svFlags = SVF_USE_CURRENT_ORIGIN;
	decoy->clipmask = MASK_PLAYERSOLID;
	decoy->r.contents = CONTENTS_BODY;
	VectorCopy( pos, decoy->s.origin );
	VectorCopy( pos, decoy->r.currentOrigin );
	VectorCopy( pos, decoy->s.pos.trBase );
	decoy->s.pos.trType = TR_STATIONARY;

	// look like the owner
	decoy->s.clientNum = ent->s.clientNum;
	decoy->s.modelindex = ent->s.modelindex;
	decoy->s.modelindex2 = ent->s.modelindex2;

	VectorSet( decoy->r.mins, -15, -15, -24 );
	VectorSet( decoy->r.maxs, 15, 15, 32 );

	decoy->health = 50;
	decoy->takedamage = qtrue;
	decoy->die = WFA_DecoyDie;
	decoy->r.ownerNum = ent->s.number;
	decoy->parent = ent;

	decoy->think = WFA_DecoyThink;
	decoy->nextthink = level.time + 1000;
	decoy->timestamp = level.time + 30000;	// 30 second lifetime

	trap_LinkEntity( decoy );
	client->decoy = decoy;
	client->specialCooldown = level.time + 15000;

	trap_SendServerCommand( ent-g_entities, "print \"Decoy deployed.\n\"" );
}

//==========================================================================
// CYBORG — Kamikaze self-destruct
//==========================================================================

#define WFA_KAMI_COUNTDOWN		10000	// 10 seconds
#define WFA_KAMI_DAMAGE			500
#define WFA_KAMI_RADIUS			350

void Cmd_Kamikaze_f( gentity_t *ent ) {
	gclient_t *client = ent->client;

	if ( client->sess.playerClass != CLASS_CYBORG ) {
		trap_SendServerCommand( ent-g_entities, "print \"Only Cyborgs can self-destruct.\n\"" );
		return;
	}

	if ( client->kamikazeActive ) {
		trap_SendServerCommand( ent-g_entities, "print \"Self-destruct already engaged!\n\"" );
		return;
	}

	client->kamikazeActive = qtrue;
	client->kamikazeTime = level.time + WFA_KAMI_COUNTDOWN;

	// broadcast warning
	trap_SendServerCommand( -1, va("print \"%s^7 has engaged self-destruct!\n\"",
		client->pers.netname) );
	trap_SendServerCommand( ent-g_entities, "print \"SELF-DESTRUCT IN 10 SECONDS!\n\"" );
}

static void WFA_KamikazeThink( gentity_t *ent ) {
	gclient_t *client = ent->client;

	if ( !client->kamikazeActive ) {
		return;
	}

	if ( client->ps.stats[STAT_HEALTH] <= 0 ) {
		client->kamikazeActive = qfalse;
		return;
	}

	if ( level.time >= client->kamikazeTime ) {
		// DETONATE — huge splash damage at own location
		G_RadiusDamage( ent->r.currentOrigin, ent, WFA_KAMI_DAMAGE,
			WFA_KAMI_RADIUS, ent, MOD_KAMIKAZE );

		// kill self
		G_Damage( ent, ent, ent, NULL, NULL, 10000, DAMAGE_NO_PROTECTION, MOD_KAMIKAZE );
		client->kamikazeActive = qfalse;
	} else {
		// countdown warnings at 5, 3, 2, 1
		int remaining = (client->kamikazeTime - level.time) / 1000;
		static int lastWarning = -1;
		if ( remaining <= 5 && remaining != lastWarning &&
			 (remaining == 5 || remaining == 3 || remaining == 2 || remaining == 1) ) {
			trap_SendServerCommand( ent-g_entities,
				va("cp \"%d\"", remaining) );
			lastWarning = remaining;
		}
	}
}

//==========================================================================
// ENGINEER — Alarm (proximity alert)
//==========================================================================

#define WFA_ALARM_RANGE		500
#define WFA_ALARM_INTERVAL	2000	// check every 2 seconds

static void WFA_AlarmThink( gentity_t *self ) {
	int		i;
	vec3_t	diff;
	float	dist;
	gentity_t *owner;

	if ( self->r.ownerNum < 0 || self->r.ownerNum >= MAX_CLIENTS ) {
		G_FreeEntity( self );
		return;
	}

	owner = &g_entities[self->r.ownerNum];
	if ( !owner->inuse || !owner->client ) {
		G_FreeEntity( self );
		return;
	}

	self->nextthink = level.time + WFA_ALARM_INTERVAL;

	for ( i = 0; i < level.maxclients; i++ ) {
		gentity_t *other = &g_entities[i];
		if ( !other->inuse || !other->client ) {
			continue;
		}
		if ( other->client->ps.stats[STAT_HEALTH] <= 0 ) {
			continue;
		}
		if ( other->client->sess.sessionTeam == owner->client->sess.sessionTeam ) {
			continue;
		}
		// disguised spies fool the alarm
		if ( other->client->isDisguised &&
			 other->client->disguiseTeam == owner->client->sess.sessionTeam ) {
			continue;
		}
		// cloaked spies are invisible
		if ( other->client->isCloaked ) {
			continue;
		}

		VectorSubtract( other->r.currentOrigin, self->r.currentOrigin, diff );
		dist = VectorLength( diff );
		if ( dist <= WFA_ALARM_RANGE ) {
			// play team-specific alarm sound at the alarm entity
			if ( owner->client->sess.sessionTeam == TEAM_RED ) {
				G_Sound( self, CHAN_AUTO, G_SoundIndex( "sound/specials/alarm/alarmred.wav" ) );
			} else {
				G_Sound( self, CHAN_AUTO, G_SoundIndex( "sound/specials/alarm/alarmblue.wav" ) );
			}
			// alert the engineer with text too
			trap_SendServerCommand( self->r.ownerNum,
				va("print \"^3Alarm triggered by %s\n\"", other->client->pers.netname) );
			// alert teammates nearby
			{
				int j;
				for ( j = 0; j < level.maxclients; j++ ) {
					gentity_t *mate = &g_entities[j];
					if ( !mate->inuse || !mate->client || j == self->r.ownerNum ) {
						continue;
					}
					if ( mate->client->sess.sessionTeam != owner->client->sess.sessionTeam ) {
						continue;
					}
					trap_SendServerCommand( j,
						va("print \"ALARM: Enemy detected near %s^7's alarm!\n\"",
							owner->client->pers.netname) );
				}
			}
			break;	// one alert per cycle
		}
	}
}

static void WFA_AlarmDie( gentity_t *self, gentity_t *inflictor, gentity_t *attacker,
						   int damage, int mod ) {
	if ( self->r.ownerNum >= 0 && self->r.ownerNum < MAX_CLIENTS ) {
		g_entities[self->r.ownerNum].client->alarm = NULL;
		trap_SendServerCommand( self->r.ownerNum, "print \"Your alarm was destroyed.\n\"" );
	}
	G_FreeEntity( self );
}

void Cmd_Alarm_f( gentity_t *ent ) {
	gclient_t	*client = ent->client;
	gentity_t	*alrm;
	vec3_t		forward, pos;
	trace_t		tr;

	if ( client->sess.playerClass != CLASS_ENGINEER &&
		 client->sess.playerClass != CLASS_MARINE ) {
		trap_SendServerCommand( ent-g_entities, "print \"Only Engineers and Marines can deploy alarms.\n\"" );
		return;
	}

	if ( client->alarm ) {
		G_FreeEntity( client->alarm );
		client->alarm = NULL;
		trap_SendServerCommand( ent-g_entities, "print \"^3Alarm off.\n\"" );
		return;
	}

	// cells cost
	if ( client->ps.ammo[WFA_AMMO_CELLS] < WFA_CELLS_ALARM ) {
		trap_SendServerCommand( ent-g_entities, "print \"^3Not enough cells for an Alarm.\n\"" );
		return;
	}

	// place on wall in front of player
	AngleVectors( ent->client->ps.viewangles, forward, NULL, NULL );
	VectorMA( ent->r.currentOrigin, 64, forward, pos );
	trap_Trace( &tr, ent->r.currentOrigin, NULL, NULL, pos, ent->s.number, MASK_SOLID );

	if ( tr.fraction == 1.0f ) {
		trap_SendServerCommand( ent-g_entities, "print \"Must place alarm on a wall.\n\"" );
		return;
	}

	client->ps.ammo[WFA_AMMO_CELLS] -= WFA_CELLS_ALARM;

	alrm = G_Spawn();
	alrm->classname = "wfa_alarm";
	alrm->s.eType = ET_GENERAL;
	alrm->s.modelindex = G_ModelIndex( "models/specials/alarm/alarm.md3" );
	alrm->r.svFlags = SVF_USE_CURRENT_ORIGIN;
	alrm->clipmask = MASK_SOLID;
	alrm->r.contents = CONTENTS_SOLID;
	VectorCopy( tr.endpos, alrm->s.origin );
	VectorCopy( tr.endpos, alrm->r.currentOrigin );
	VectorSet( alrm->r.mins, -4, -4, -4 );
	VectorSet( alrm->r.maxs, 4, 4, 4 );

	alrm->health = 30;
	alrm->takedamage = qtrue;
	alrm->die = WFA_AlarmDie;
	alrm->r.ownerNum = ent->s.number;
	alrm->parent = ent;

	alrm->think = WFA_AlarmThink;
	alrm->nextthink = level.time + WFA_ALARM_INTERVAL;

	trap_LinkEntity( alrm );
	client->alarm = alrm;

	trap_SendServerCommand( ent-g_entities, "print \"^3Alarm on.\n\"" );
}

//==========================================================================
// ENGINEER — Laser Defense (beam trap)
//==========================================================================

#define WFA_LASER_DAMAGE	5		// damage per hit
#define WFA_LASER_INTERVAL	200		// check/damage every 200ms
#define WFA_LASER_RANGE		512	// max beam length

static void WFA_LaserThink( gentity_t *self ) {
	int		i;
	trace_t tr;
	vec3_t	end, diff;
	float	dist;
	gentity_t *owner;

	if ( self->r.ownerNum < 0 || self->r.ownerNum >= MAX_CLIENTS ) {
		G_FreeEntity( self );
		return;
	}
	owner = &g_entities[self->r.ownerNum];
	if ( !owner->inuse || !owner->client ) {
		G_FreeEntity( self );
		return;
	}

	self->nextthink = level.time + WFA_LASER_INTERVAL;

	// beam goes in the direction of the stored angles
	VectorMA( self->r.currentOrigin, WFA_LASER_RANGE, self->movedir, end );

	// check for players crossing the beam
	for ( i = 0; i < level.maxclients; i++ ) {
		gentity_t *other = &g_entities[i];
		if ( !other->inuse || !other->client ) {
			continue;
		}
		if ( other->client->ps.stats[STAT_HEALTH] <= 0 ) {
			continue;
		}
		if ( other->client->sess.sessionTeam == owner->client->sess.sessionTeam ) {
			continue;
		}

		// simplified check — is the player close to the beam line?
		{
			vec3_t beamDir, toPlayer, cross;
			float beamLen, crossLen;

			VectorSubtract( end, self->r.currentOrigin, beamDir );
			beamLen = VectorNormalize( beamDir );
			VectorSubtract( other->r.currentOrigin, self->r.currentOrigin, toPlayer );

			// project onto beam
			dist = DotProduct( toPlayer, beamDir );
			if ( dist < 0 || dist > beamLen ) {
				continue;
			}

			// distance from beam line
			VectorMA( self->r.currentOrigin, dist, beamDir, cross );
			VectorSubtract( other->r.currentOrigin, cross, diff );
			crossLen = VectorLength( diff );

			if ( crossLen <= 24.0f ) {	// player bbox radius
				// LOS check to make sure beam isn't blocked by wall
				trap_Trace( &tr, self->r.currentOrigin, NULL, NULL,
					other->r.currentOrigin, self->s.number, MASK_SHOT );
				if ( tr.entityNum == other->s.number ) {
					G_Damage( other, self, owner, NULL, NULL,
						WFA_LASER_DAMAGE, 0, MOD_LASER );
				}
			}
		}
	}
}

static void WFA_LaserDie( gentity_t *self, gentity_t *inflictor, gentity_t *attacker,
						   int damage, int mod ) {
	if ( self->r.ownerNum >= 0 && self->r.ownerNum < MAX_CLIENTS ) {
		g_entities[self->r.ownerNum].client->laser = NULL;
		trap_SendServerCommand( self->r.ownerNum, "print \"Your laser was destroyed.\n\"" );
	}
	G_FreeEntity( self );
}

void Cmd_Laser_f( gentity_t *ent ) {
	gclient_t	*client = ent->client;
	gentity_t	*las;
	vec3_t		forward, pos;
	trace_t		tr;

	if ( client->sess.playerClass != CLASS_GUNNER ) {
		trap_SendServerCommand( ent-g_entities, "print \"Only Gunners can deploy lasers.\n\"" );
		return;
	}

	if ( client->laser ) {
		G_FreeEntity( client->laser );
		client->laser = NULL;
		trap_SendServerCommand( ent-g_entities, "print \"Laser removed.\n\"" );
		return;
	}

	// cells cost
	if ( client->ps.ammo[WFA_AMMO_CELLS] < WFA_CELLS_LASER ) {
		trap_SendServerCommand( ent-g_entities, "print \"^3Not enough cells for laser.\n\"" );
		return;
	}

	// place on wall, beam shoots outward
	AngleVectors( ent->client->ps.viewangles, forward, NULL, NULL );
	VectorMA( ent->r.currentOrigin, 64, forward, pos );
	trap_Trace( &tr, ent->r.currentOrigin, NULL, NULL, pos, ent->s.number, MASK_SOLID );

	if ( tr.fraction == 1.0f ) {
		trap_SendServerCommand( ent-g_entities, "print \"Must place laser on a wall.\n\"" );
		return;
	}

	client->ps.ammo[WFA_AMMO_CELLS] -= WFA_CELLS_LASER;

	las = G_Spawn();
	las->classname = "wfa_laser";
	las->s.eType = ET_BEAM;
	las->s.modelindex = G_ModelIndex( "models/specials/laserdef/laserdef.md3" );
	las->r.svFlags = SVF_USE_CURRENT_ORIGIN;
	las->clipmask = MASK_SOLID;
	las->r.contents = CONTENTS_SOLID;
	VectorCopy( tr.endpos, las->s.origin );
	VectorCopy( tr.endpos, las->r.currentOrigin );
	VectorSet( las->r.mins, -4, -4, -4 );
	VectorSet( las->r.maxs, 4, 4, 4 );

	// beam direction = reverse of approach (outward from wall)
	VectorNegate( forward, las->movedir );
	// set beam endpoint for cgame (origin2 used by CG_Beam)
	{
		vec3_t beamEnd;
		VectorMA( tr.endpos, WFA_LASER_RANGE, las->movedir, beamEnd );
		VectorCopy( beamEnd, las->s.origin2 );
	}

	las->health = 30;
	las->takedamage = qtrue;
	las->die = WFA_LaserDie;
	las->r.ownerNum = ent->s.number;
	las->parent = ent;

	las->think = WFA_LaserThink;
	las->nextthink = level.time + WFA_LASER_INTERVAL;

	trap_LinkEntity( las );
	client->laser = las;

	trap_SendServerCommand( ent-g_entities, "print \"Laser deployed.\n\"" );
}

//==========================================================================
// EMP — Disable abilities on affected players
//==========================================================================

void WFA_EMPDisableAbilities( gentity_t *target ) {
	gclient_t *client;

	if ( !target || !target->client ) {
		return;
	}
	client = target->client;

	// break disguise
	if ( client->isDisguised ) {
		WFA_BreakDisguise( target );
	}

	// break cloak
	if ( client->isCloaked ) {
		WFA_BreakCloak( target );
	}

	// cancel kamikaze countdown
	if ( client->kamikazeActive ) {
		client->kamikazeActive = qfalse;
		trap_SendServerCommand( target-g_entities, "print \"EMP cancelled your self-destruct!\n\"" );
	}

	// release grapple hook
	if ( client->hook ) {
		Weapon_HookFree( client->hook );
	}

	// drain cloak energy
	client->cloakEnergy = 0;
}

//==========================================================================
// RADIO — Team communication callout system
//==========================================================================

typedef struct {
	const char *cmd;
	const char *text;
	const char *wavPath;	// WAV file suffix (team sound path prefix added by caller)
} radioCallout_t;

static const radioCallout_t offenseCallouts[] = {
	{ "attack",      "Attack Now!",                      "o_attack" },
	{ "strike",      "Launching Offensive Strike!",      "o_strike" },
	{ "haveflag",    "Have Flag, Need Escort!",          "o_escort" },
	{ "enemydown",   "Enemy Defenses Are Down!",         "o_net" },
	{ "flagexposed", "Enemy Flag Unprotected!",          "o_flag" },
	{ "patrol",      "On Patrol!",                       "s_patrol" },
	{ "offense",     "On Offense!",                      "o_on" },
	{ NULL, NULL, NULL }
};

static const radioCallout_t defenseCallouts[] = {
	{ "ondefense",   "On Defense!",                      "d_on" },
	{ "flagdanger",  "Flag In Danger!",                  "d_danger" },
	{ "flagsecure",  "Flagroom Is Secure!",              "d_secured" },
	{ "defenseset",  "Defensive Network Set!",           "d_net" },
	{ "needdef",     "We Need More Defense!",            "d_need" },
	{ "incelev",     "INCOMING: Elevator",               "d_elevator" },
	{ "incramp",     "INCOMING: Ramp",                   "d_ramp" },
	{ "incbalc",     "INCOMING: Balcony",                "d_balcony" },
	{ "incwater",    "INCOMING: Water",                  "d_water" },
	{ NULL, NULL, NULL }
};

static const radioCallout_t reportCallouts[] = {
	{ "report",      "Reporting For Duty!",              NULL },
	{ "affirm",      "Affirmative!",                     "s_affirm" },
	{ "negative",    "Negative!",                        "s_neg" },
	{ "spyseen",     "WARNING: Assassin spotted!",       "d_spy" },
	{ "killsniper",  "WARNING: Snipers in Midfield!",   "o_sniper" },
	{ NULL, NULL, NULL }
};

static void WFA_SendRadio( gentity_t *ent, const char *text, const char *wavPath,
						   const char *radioType ) {
	gclient_t	*client = ent->client;
	int			team = client->sess.sessionTeam;
	int			i;
	const char	*teamPrefix;

	teamPrefix = (team == TEAM_RED) ? "sound/radio/red" : "sound/radio/blue";

	for ( i = 0; i < level.maxclients; i++ ) {
		gentity_t *other = &g_entities[i];
		if ( !other->inuse || !other->client ) {
			continue;
		}
		if ( other->client->sess.sessionTeam != team ) {
			continue;
		}
		if ( wavPath ) {
			trap_SendServerCommand( i,
				va("%s %s/%s.wav %s\n", radioType, teamPrefix, wavPath, text) );
		} else {
			trap_SendServerCommand( i,
				va("print \"[RADIO] %s^7: %s\\n\"",
					client->pers.netname, text) );
		}
	}
}

void Cmd_Radio_f( gentity_t *ent ) {
	gclient_t	*client = ent->client;
	char		arg[MAX_TOKEN_CHARS];
	int			i;
	int			team;

	if ( !client ) {
		return;
	}

	team = client->sess.sessionTeam;
	if ( team != TEAM_RED && team != TEAM_BLUE ) {
		trap_SendServerCommand( ent-g_entities, "print \"Radio is for team play only.\n\"" );
		return;
	}

	trap_Argv( 1, arg, sizeof( arg ) );

	if ( !arg[0] ) {
		trap_SendServerCommand( ent-g_entities,
			"print \"Usage: radio <callout>\\nOffense: attack, strike, haveflag, enemydown, flagexposed, patrol, offense\\nDefense: ondefense, flagdanger, flagsecure, defenseset, needdef, incelev, incramp, incbalc, incwater\\nReport: report, affirm, negative, spyseen, killsniper\\n\"" );
		return;
	}

	// search offense callouts
	for ( i = 0; offenseCallouts[i].cmd; i++ ) {
		if ( Q_stricmp( arg, offenseCallouts[i].cmd ) == 0 ) {
			WFA_SendRadio( ent, offenseCallouts[i].text, offenseCallouts[i].wavPath, "wforadio" );
			return;
		}
	}

	// search defense callouts
	for ( i = 0; defenseCallouts[i].cmd; i++ ) {
		if ( Q_stricmp( arg, defenseCallouts[i].cmd ) == 0 ) {
			WFA_SendRadio( ent, defenseCallouts[i].text, defenseCallouts[i].wavPath, "wfdradio" );
			return;
		}
	}

	// search report callouts
	for ( i = 0; reportCallouts[i].cmd; i++ ) {
		if ( Q_stricmp( arg, reportCallouts[i].cmd ) == 0 ) {
			WFA_SendRadio( ent, reportCallouts[i].text, reportCallouts[i].wavPath, "wfteamplay" );
			return;
		}
	}

	trap_SendServerCommand( ent-g_entities, "print \"Unknown radio callout.\n\"" );
}

//==========================================================================
// wfteamplay / wfdradio / wforadio — direct radio commands from cgame menus
//==========================================================================

void Cmd_WFTeamplay_f( gentity_t *ent ) {
	gclient_t	*client = ent->client;
	char		buf[1024];
	int			team, i;

	if ( !client ) return;
	team = client->sess.sessionTeam;
	if ( team != TEAM_RED && team != TEAM_BLUE ) return;

	// reconstruct the full argument string
	trap_Argv( 1, buf, sizeof( buf ) );
	if ( !buf[0] ) return;

	// relay to all teammates as-is
	for ( i = 0; i < level.maxclients; i++ ) {
		gentity_t *other = &g_entities[i];
		if ( !other->inuse || !other->client ) continue;
		if ( other->client->sess.sessionTeam != team ) continue;
		trap_SendServerCommand( i, va("wfteamplay %s", buf) );
	}
}

void Cmd_WFDRadio_f( gentity_t *ent ) {
	gclient_t	*client = ent->client;
	char		buf[1024];
	int			team, i;

	if ( !client ) return;
	team = client->sess.sessionTeam;
	if ( team != TEAM_RED && team != TEAM_BLUE ) return;

	trap_Argv( 1, buf, sizeof( buf ) );
	if ( !buf[0] ) return;

	for ( i = 0; i < level.maxclients; i++ ) {
		gentity_t *other = &g_entities[i];
		if ( !other->inuse || !other->client ) continue;
		if ( other->client->sess.sessionTeam != team ) continue;
		trap_SendServerCommand( i, va("wfdradio %s", buf) );
	}
}

void Cmd_WFORadio_f( gentity_t *ent ) {
	gclient_t	*client = ent->client;
	char		buf[1024];
	int			team, i;

	if ( !client ) return;
	team = client->sess.sessionTeam;
	if ( team != TEAM_RED && team != TEAM_BLUE ) return;

	trap_Argv( 1, buf, sizeof( buf ) );
	if ( !buf[0] ) return;

	for ( i = 0; i < level.maxclients; i++ ) {
		gentity_t *other = &g_entities[i];
		if ( !other->inuse || !other->client ) continue;
		if ( other->client->sess.sessionTeam != team ) continue;
		trap_SendServerCommand( i, va("wforadio %s", buf) );
	}
}

//==========================================================================
// NURSE — Medical Depot (separate from Engineer's Supply Depot)
//==========================================================================

#define WFA_MEDDEPOT_RADIUS		128
#define WFA_MEDDEPOT_HEAL		3		// HP per second
#define WFA_MEDDEPOT_HEALTH		150

static void WFA_MedDepotThink( gentity_t *self ) {
	int			i;
	gentity_t	*other;
	gclient_t	*ownerClient;
	vec3_t		diff;

	self->nextthink = level.time + 1000;

	if ( self->r.ownerNum < 0 || self->r.ownerNum >= MAX_CLIENTS ) {
		G_FreeEntity( self );
		return;
	}
	ownerClient = g_entities[self->r.ownerNum].client;
	if ( !ownerClient || ownerClient->meddepot != self ) {
		G_FreeEntity( self );
		return;
	}

	for ( i = 0; i < level.maxclients; i++ ) {
		other = &g_entities[i];
		if ( !other->inuse || !other->client )
			continue;
		if ( other->client->ps.stats[STAT_HEALTH] <= 0 )
			continue;
		if ( other->client->sess.sessionTeam != ownerClient->sess.sessionTeam )
			continue;

		VectorSubtract( other->r.currentOrigin, self->r.currentOrigin, diff );
		if ( VectorLength( diff ) > WFA_MEDDEPOT_RADIUS )
			continue;

		// heal
		if ( other->health < other->client->ps.stats[STAT_MAX_HEALTH] ) {
			other->health += WFA_MEDDEPOT_HEAL;
			if ( other->health > other->client->ps.stats[STAT_MAX_HEALTH] ) {
				other->health = other->client->ps.stats[STAT_MAX_HEALTH];
			}
			other->client->ps.stats[STAT_HEALTH] = other->health;
		}

		// cure plague
		if ( other->client->isPlagued ) {
			other->client->isPlagued = qfalse;
			other->client->plagueExpireTime = 0;
		}

		// cure fire
		if ( other->client->isOnFire ) {
			other->client->isOnFire = qfalse;
			other->client->fireExpireTime = 0;
		}
	}
}

static void WFA_MedDepotDie( gentity_t *self, gentity_t *inflictor, gentity_t *attacker,
							  int damage, int mod ) {
	if ( self->r.ownerNum >= 0 && self->r.ownerNum < MAX_CLIENTS ) {
		g_entities[self->r.ownerNum].client->meddepot = NULL;
		trap_SendServerCommand( self->r.ownerNum, "print \"Your medical depot was destroyed.\n\"" );
	}
	G_FreeEntity( self );
}

void Cmd_MedDepot_f( gentity_t *ent ) {
	gclient_t	*client = ent->client;
	gentity_t	*depot;

	if ( client->sess.playerClass != CLASS_NURSE ) {
		trap_SendServerCommand( ent-g_entities, "print \"Only Nurses can deploy medical depots.\n\"" );
		return;
	}

	if ( client->meddepot ) {
		G_FreeEntity( client->meddepot );
		client->meddepot = NULL;
		trap_SendServerCommand( ent-g_entities, "print \"Medical depot removed.\n\"" );
		return;
	}

	// cells cost
	if ( client->ps.ammo[WFA_AMMO_CELLS] < WFA_CELLS_MEDDEPOT ) {
		trap_SendServerCommand( ent-g_entities,
			va( "print \"^3Need %d cells for a Medical Depot.\n\"", WFA_CELLS_MEDDEPOT ) );
		return;
	}
	client->ps.ammo[WFA_AMMO_CELLS] -= WFA_CELLS_MEDDEPOT;

	depot = G_Spawn();
	depot->classname = "wfa_meddepot";
	depot->r.ownerNum = ent->s.number;
	VectorCopy( ent->r.currentOrigin, depot->s.origin );
	VectorCopy( ent->r.currentOrigin, depot->r.currentOrigin );
	depot->s.eType = ET_GENERAL;
	if ( client->sess.sessionTeam == TEAM_RED ) {
		depot->s.modelindex = G_ModelIndex( "models/specials/meddepot/redmeddepot.md3" );
	} else {
		depot->s.modelindex = G_ModelIndex( "models/specials/meddepot/bluemeddepot.md3" );
	}
	depot->health = WFA_MEDDEPOT_HEALTH;
	depot->takedamage = qtrue;
	depot->die = WFA_MedDepotDie;

	VectorSet( depot->r.mins, -16, -16, 0 );
	VectorSet( depot->r.maxs, 16, 16, 32 );
	depot->r.contents = CONTENTS_SOLID;
	depot->clipmask = MASK_SOLID;

	depot->think = WFA_MedDepotThink;
	depot->nextthink = level.time + 1000;

	trap_LinkEntity( depot );
	client->meddepot = depot;

	trap_SendServerCommand( ent-g_entities, "print \"^3Medical Depot on.\n\"" );
}

//==========================================================================
// setdrug — Nurse self-administers a drug (from cgame menu)
// depotdrug — interactive drug dispensing at depot
//==========================================================================

void Cmd_SetDrug_f( gentity_t *ent ) {
	gclient_t	*client = ent->client;
	char		arg[MAX_TOKEN_CHARS];
	int			drugIndex;

	if ( client->sess.playerClass != CLASS_NURSE ) {
		trap_SendServerCommand( ent-g_entities, "print \"Only Nurses can administer drugs.\n\"" );
		return;
	}

	trap_Argv( 1, arg, sizeof( arg ) );
	drugIndex = atoi( arg );

	if ( drugIndex < 1 || drugIndex > 7 ) {
		trap_SendServerCommand( ent-g_entities, "print \"Usage: setdrug <1-7>\n\"" );
		return;
	}

	// map 1-7 to drugType_t: 1=regen,2=resist,3=jump,4=speed,5=damage(resist),6=armor(resist),7=biosphere(regen)
	// In original WFA: 1=Regen, 2=Resistance, 3=Jump, 4=Speed, 5=Damage, 6=Armor, 7=BioSphere
	// Map to our drugType_t
	{
		drugType_t drug;
		switch ( drugIndex ) {
			case 1: drug = DRUG_REGEN; break;
			case 2: drug = DRUG_RESIST; break;
			case 3: drug = DRUG_JUMP; break;
			case 4: drug = DRUG_SPEED; break;
			case 5: drug = DRUG_RESIST; break;  // Damage = resist variant
			case 6: drug = DRUG_RESIST; break;  // Armor = resist variant
			case 7: drug = DRUG_REGEN; break;   // BioSphere = regen variant
			default: drug = DRUG_REGEN; break;
		}
		WFA_ApplyDrugHit( ent, ent, drug );
	}
}

void Cmd_DepotDrug_f( gentity_t *ent ) {
	gclient_t	*client = ent->client;
	char		arg[MAX_TOKEN_CHARS];
	int			drugIndex;
	gentity_t	*depot;
	vec3_t		diff;

	// must be near a friendly depot or meddepot
	depot = NULL;
	{
		gentity_t *check = NULL;
		float bestDist = 256.0f;

		while ( (check = G_Find( check, FOFS(classname), "wfa_depot" )) != NULL ) {
			if ( check->r.ownerNum < 0 || check->r.ownerNum >= MAX_CLIENTS ) continue;
			if ( g_entities[check->r.ownerNum].client->sess.sessionTeam != client->sess.sessionTeam ) continue;
			VectorSubtract( ent->r.currentOrigin, check->r.currentOrigin, diff );
			if ( VectorLength( diff ) < bestDist ) {
				bestDist = VectorLength( diff );
				depot = check;
			}
		}
		check = NULL;
		while ( (check = G_Find( check, FOFS(classname), "wfa_meddepot" )) != NULL ) {
			if ( check->r.ownerNum < 0 || check->r.ownerNum >= MAX_CLIENTS ) continue;
			if ( g_entities[check->r.ownerNum].client->sess.sessionTeam != client->sess.sessionTeam ) continue;
			VectorSubtract( ent->r.currentOrigin, check->r.currentOrigin, diff );
			if ( VectorLength( diff ) < bestDist ) {
				bestDist = VectorLength( diff );
				depot = check;
			}
		}
	}

	if ( !depot ) {
		trap_SendServerCommand( ent-g_entities, "print \"You need to be near a depot.\n\"" );
		return;
	}

	trap_Argv( 1, arg, sizeof( arg ) );
	drugIndex = atoi( arg );
	if ( drugIndex < 1 || drugIndex > 7 ) {
		trap_SendServerCommand( ent-g_entities, "print \"Usage: depotdrug <1-7>\n\"" );
		return;
	}

	{
		drugType_t drug;
		switch ( drugIndex ) {
			case 1: drug = DRUG_REGEN; break;
			case 2: drug = DRUG_RESIST; break;
			case 3: drug = DRUG_JUMP; break;
			case 4: drug = DRUG_SPEED; break;
			case 5: drug = DRUG_RESIST; break;
			case 6: drug = DRUG_RESIST; break;
			case 7: drug = DRUG_REGEN; break;
			default: drug = DRUG_REGEN; break;
		}
		WFA_ApplyDrugHit( ent, ent, drug );
	}
}

//==========================================================================
// laserd — Gunner deploys laser defense (alias for Cmd_Laser_f)
//==========================================================================

void Cmd_LaserD_f( gentity_t *ent ) {
	Cmd_Laser_f( ent );
}

//==========================================================================
// supplydepot — Engineer supply depot (alias for Cmd_Depot_f)
//==========================================================================

void Cmd_SupplyDepot_f( gentity_t *ent ) {
	Cmd_Depot_f( ent );
}

//==========================================================================
// changeclass — alias for Cmd_Class_f (used by cgame menus)
//==========================================================================

void Cmd_ChangeClass_f( gentity_t *ent ) {
	Cmd_Class_f( ent );
}

//==========================================================================
// grenswitch — toggle between primary and secondary grenade types
//==========================================================================

void Cmd_GrenSwitch_f( gentity_t *ent ) {
	wfaClassConfig_t *cfg;

	if ( !ent->client )
		return;
	if ( ent->client->sess.playerClass <= CLASS_NONE ||
		 ent->client->sess.playerClass >= CLASS_NUM_CLASSES )
		return;

	cfg = &wfaClasses[ent->client->sess.playerClass];
	if ( cfg->grenadeType2 == GREN_NONE ) {
		trap_SendServerCommand( ent - g_entities,
			"print \"Your class only has one grenade type.\n\"" );
		return;
	}

	ent->client->selectedGrenade = ent->client->selectedGrenade ? 0 : 1;

	if ( ent->client->selectedGrenade == 0 ) {
		trap_SendServerCommand( ent - g_entities,
			va("print \"Grenade type: %s\n\"",
				WFA_GrenName( cfg->grenadeType )) );
	} else {
		trap_SendServerCommand( ent - g_entities,
			va("print \"Grenade type: %s\n\"",
				WFA_GrenName( cfg->grenadeType2 )) );
	}
}

//==========================================================================
// special — activate primary special ability for current class
//==========================================================================

void Cmd_Special_f( gentity_t *ent ) {
	if ( !ent->client )
		return;
	switch ( ent->client->sess.playerClass ) {
	case CLASS_RECON:	/* scanner is passive */				break;
	case CLASS_SNIPER:	Cmd_Decoy_f( ent );					break;
	case CLASS_ARSONIST:	/* no deployable special */			break;
	case CLASS_GUNNER:	Cmd_Laser_f( ent );					break;
	case CLASS_CYBORG:	Cmd_PlasmaBomb_f( ent );			break;
	case CLASS_MARINE:	/* detpipe is separate */				break;
	case CLASS_SPY:		Cmd_Cloak_f( ent );					break;
	case CLASS_ENGINEER:	Cmd_Sentry_f( ent );				break;
	case CLASS_NURSE:	Cmd_MedDepot_f( ent );				break;
	default:
		trap_SendServerCommand( ent - g_entities, "print \"No special ability for your class.\n\"" );
		break;
	}
}

//==========================================================================
// autospecial — activate the secondary/auto special for current class
//==========================================================================

void Cmd_AutoSpecial_f( gentity_t *ent ) {
	if ( !ent->client )
		return;
	switch ( ent->client->sess.playerClass ) {
	case CLASS_SNIPER:	Cmd_Decoy_f( ent );					break;
	case CLASS_GUNNER:	Cmd_Laser_f( ent );					break;
	case CLASS_CYBORG:	Cmd_Kamikaze_f( ent );				break;
	case CLASS_MARINE:	Cmd_Depot_f( ent );					break;
	case CLASS_SPY:		Cmd_Disguise_f( ent );				break;
	case CLASS_ENGINEER:	Cmd_Sentry_f( ent );				break;
	case CLASS_NURSE:	Cmd_Drug_f( ent );					break;
	default:
		trap_SendServerCommand( ent - g_entities, "print \"No auto-special for your class.\n\"" );
		break;
	}
}

//==========================================================================
// autodrug — nurse re-administers current drug buff to self
//==========================================================================

void Cmd_AutoDrug_f( gentity_t *ent ) {
	drugType_t drug;

	if ( !ent->client )
		return;
	if ( ent->client->sess.playerClass != CLASS_NURSE ) {
		trap_SendServerCommand( ent - g_entities, "print \"Only Nurses can use autodrug.\n\"" );
		return;
	}
	if ( level.time < ent->client->specialCooldown ) {
		trap_SendServerCommand( ent - g_entities, "print \"Drug on cooldown.\n\"" );
		return;
	}
	// re-administer current drug, or default to regen
	drug = ent->client->activeDrug;
	if ( drug <= DRUG_NONE || drug >= DRUG_HALLUCINATE )
		drug = DRUG_REGEN;

	ent->client->activeDrug = drug;
	ent->client->drugExpireTime = level.time + WFA_DRUG_DURATION;
	ent->client->specialCooldown = level.time + WFA_DRUG_COOLDOWN;
	trap_SendServerCommand( ent - g_entities,
		va( "print \"Auto-drug: %s.\n\"", drugNames[drug] ) );
}
