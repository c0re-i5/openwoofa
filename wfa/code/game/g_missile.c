/*
===========================================================================
Copyright (C) 1999-2005 Id Software, Inc.

This file is part of Quake III Arena source code.

Quake III Arena source code is free software; you can redistribute it
and/or modify it under the terms of the GNU General Public License as
published by the Free Software Foundation; either version 2 of the License,
or (at your option) any later version.

Quake III Arena source code is distributed in the hope that it will be
useful, but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with Foobar; if not, write to the Free Software
Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA  02110-1301  USA
===========================================================================
*/
//
#include "g_local.h"

#define	MISSILE_PRESTEP_TIME	50

/*
================
G_BounceMissile

================
*/
void G_BounceMissile( gentity_t *ent, trace_t *trace ) {
	vec3_t	velocity;
	float	dot;
	int		hitTime;

	// reflect the velocity on the trace plane
	hitTime = level.previousTime + ( level.time - level.previousTime ) * trace->fraction;
	BG_EvaluateTrajectoryDelta( &ent->s.pos, hitTime, velocity );
	dot = DotProduct( velocity, trace->plane.normal );
	VectorMA( velocity, -2*dot, trace->plane.normal, ent->s.pos.trDelta );

	if ( ent->s.eFlags & EF_BOUNCE_HALF ) {
		VectorScale( ent->s.pos.trDelta, 0.65, ent->s.pos.trDelta );
		// check for stop
		if ( trace->plane.normal[2] > 0.2 && VectorLength( ent->s.pos.trDelta ) < 40 ) {
			G_SetOrigin( ent, trace->endpos );
			return;
		}
	}

	VectorAdd( ent->r.currentOrigin, trace->plane.normal, ent->r.currentOrigin);
	VectorCopy( ent->r.currentOrigin, ent->s.pos.trBase );
	ent->s.pos.trTime = level.time;
}


/*
================
G_ExplodeMissile

Explode a missile without an impact
================
*/
void G_ExplodeMissile( gentity_t *ent ) {
	vec3_t		dir;
	vec3_t		origin;

	BG_EvaluateTrajectory( &ent->s.pos, level.time, origin );
	SnapVector( origin );
	G_SetOrigin( ent, origin );

	// we don't have a valid direction, so just point straight up
	dir[0] = dir[1] = 0;
	dir[2] = 1;

	ent->s.eType = ET_GENERAL;
	G_AddEvent( ent, EV_MISSILE_MISS, DirToByte( dir ) );

	ent->freeAfterEvent = qtrue;

	// splash damage
	if ( ent->splashDamage ) {
		if( G_RadiusDamage( ent->r.currentOrigin, ent->parent, ent->splashDamage, ent->splashRadius, ent
			, ent->splashMethodOfDeath ) ) {
			g_entities[ent->r.ownerNum].client->accuracy_hits++;
		}
	}

	trap_LinkEntity( ent );
}


#ifdef MISSIONPACK
/*
================
ProximityMine_Explode
================
*/
static void ProximityMine_Explode( gentity_t *mine ) {
	G_ExplodeMissile( mine );
	// if the prox mine has a trigger free it
	if (mine->activator) {
		G_FreeEntity(mine->activator);
		mine->activator = NULL;
	}
}

/*
================
ProximityMine_Die
================
*/
static void ProximityMine_Die( gentity_t *ent, gentity_t *inflictor, gentity_t *attacker, int damage, int mod ) {
	ent->think = ProximityMine_Explode;
	ent->nextthink = level.time + 1;
}

/*
================
ProximityMine_Trigger
================
*/
void ProximityMine_Trigger( gentity_t *trigger, gentity_t *other, trace_t *trace ) {
	vec3_t		v;
	gentity_t	*mine;

	if( !other->client ) {
		return;
	}

	// trigger is a cube, do a distance test now to act as if it's a sphere
	VectorSubtract( trigger->s.pos.trBase, other->s.pos.trBase, v );
	if( VectorLength( v ) > trigger->parent->splashRadius ) {
		return;
	}


	if ( g_gametype.integer >= GT_TEAM ) {
		// don't trigger same team mines
		if (trigger->parent->s.generic1 == other->client->sess.sessionTeam) {
			return;
		}
	}

	// ok, now check for ability to damage so we don't get triggered thru walls, closed doors, etc...
	if( !CanDamage( other, trigger->s.pos.trBase ) ) {
		return;
	}

	// trigger the mine!
	mine = trigger->parent;
	mine->s.loopSound = 0;
	G_AddEvent( mine, EV_PROXIMITY_MINE_TRIGGER, 0 );
	mine->nextthink = level.time + 500;

	G_FreeEntity( trigger );
}

/*
================
ProximityMine_Activate
================
*/
static void ProximityMine_Activate( gentity_t *ent ) {
	gentity_t	*trigger;
	float		r;

	ent->think = ProximityMine_Explode;
	ent->nextthink = level.time + g_proxMineTimeout.integer;

	ent->takedamage = qtrue;
	ent->health = 1;
	ent->die = ProximityMine_Die;

	ent->s.loopSound = G_SoundIndex( "sound/weapons/proxmine/wstbtick.wav" );

	// build the proximity trigger
	trigger = G_Spawn ();

	trigger->classname = "proxmine_trigger";

	r = ent->splashRadius;
	VectorSet( trigger->r.mins, -r, -r, -r );
	VectorSet( trigger->r.maxs, r, r, r );

	G_SetOrigin( trigger, ent->s.pos.trBase );

	trigger->parent = ent;
	trigger->r.contents = CONTENTS_TRIGGER;
	trigger->touch = ProximityMine_Trigger;

	trap_LinkEntity (trigger);

	// set pointer to trigger so the entity can be freed when the mine explodes
	ent->activator = trigger;
}

/*
================
ProximityMine_ExplodeOnPlayer
================
*/
static void ProximityMine_ExplodeOnPlayer( gentity_t *mine ) {
	gentity_t	*player;

	player = mine->enemy;
	player->client->ps.eFlags &= ~EF_TICKING;

	if ( player->client->invulnerabilityTime > level.time ) {
		G_Damage( player, mine->parent, mine->parent, vec3_origin, mine->s.origin, 1000, DAMAGE_NO_KNOCKBACK, MOD_JUICED );
		player->client->invulnerabilityTime = 0;
		G_TempEntity( player->client->ps.origin, EV_JUICED );
	}
	else {
		G_SetOrigin( mine, player->s.pos.trBase );
		// make sure the explosion gets to the client
		mine->r.svFlags &= ~SVF_NOCLIENT;
		mine->splashMethodOfDeath = MOD_PROXIMITY_MINE;
		G_ExplodeMissile( mine );
	}
}

/*
================
ProximityMine_Player
================
*/
static void ProximityMine_Player( gentity_t *mine, gentity_t *player ) {
	if( mine->s.eFlags & EF_NODRAW ) {
		return;
	}

	G_AddEvent( mine, EV_PROXIMITY_MINE_STICK, 0 );

	if( player->s.eFlags & EF_TICKING ) {
		player->activator->splashDamage += mine->splashDamage;
		player->activator->splashRadius *= 1.50;
		mine->think = G_FreeEntity;
		mine->nextthink = level.time;
		return;
	}

	player->client->ps.eFlags |= EF_TICKING;
	player->activator = mine;

	mine->s.eFlags |= EF_NODRAW;
	mine->r.svFlags |= SVF_NOCLIENT;
	mine->s.pos.trType = TR_LINEAR;
	VectorClear( mine->s.pos.trDelta );

	mine->enemy = player;
	mine->think = ProximityMine_ExplodeOnPlayer;
	if ( player->client->invulnerabilityTime > level.time ) {
		mine->nextthink = level.time + 2 * 1000;
	}
	else {
		mine->nextthink = level.time + 10 * 1000;
	}
}
#endif

/*
================
G_MissileImpact
================
*/
void G_MissileImpact( gentity_t *ent, trace_t *trace ) {
	gentity_t		*other;
	qboolean		hitClient = qfalse;
#ifdef MISSIONPACK
	vec3_t			forward, impactpoint, bouncedir;
	int				eFlags;
#endif
	other = &g_entities[trace->entityNum];

	// check for bounce
	if ( !other->takedamage &&
		( ent->s.eFlags & ( EF_BOUNCE | EF_BOUNCE_HALF ) ) ) {
		G_BounceMissile( ent, trace );
		G_AddEvent( ent, EV_GRENADE_BOUNCE, 0 );
		return;
	}

#ifdef MISSIONPACK
	if ( other->takedamage ) {
		if ( ent->s.weapon != WP_PROX_LAUNCHER ) {
			if ( other->client && other->client->invulnerabilityTime > level.time ) {
				//
				VectorCopy( ent->s.pos.trDelta, forward );
				VectorNormalize( forward );
				if (G_InvulnerabilityEffect( other, forward, ent->s.pos.trBase, impactpoint, bouncedir )) {
					VectorCopy( bouncedir, trace->plane.normal );
					eFlags = ent->s.eFlags & EF_BOUNCE_HALF;
					ent->s.eFlags &= ~EF_BOUNCE_HALF;
					G_BounceMissile( ent, trace );
					ent->s.eFlags |= eFlags;
				}
				ent->target_ent = other;
				return;
			}
		}
	}
#endif
	// Ion Fuser heal mode — hitting a teammate restores armor instead of dealing damage
	if ( other->takedamage && other->client &&
		 ent->methodOfDeath == MOD_IONFUSER &&
		 OnSameTeam( other, &g_entities[ent->r.ownerNum] ) &&
		 other != &g_entities[ent->r.ownerNum] ) {
		int healAmount = ent->damage;
		other->client->ps.stats[STAT_ARMOR] += healAmount;
		if ( other->client->ps.stats[STAT_ARMOR] > 200 ) {
			other->client->ps.stats[STAT_ARMOR] = 200;
		}
		trap_SendServerCommand( other-g_entities, va("print \"Armor repaired +%d\n\"", healAmount) );
		// skip normal damage path, still do explosion effects
	} else

	// impact damage
	if (other->takedamage) {
		// FIXME: wrong damage direction?
		if ( ent->damage ) {
			vec3_t	velocity;

			if( LogAccuracyHit( other, &g_entities[ent->r.ownerNum] ) ) {
				g_entities[ent->r.ownerNum].client->accuracy_hits++;
				hitClient = qtrue;
			}
			BG_EvaluateTrajectoryDelta( &ent->s.pos, level.time, velocity );
			if ( VectorLength( velocity ) == 0 ) {
				velocity[2] = 1;	// stepped on a grenade
			}
			G_Damage (other, ent, &g_entities[ent->r.ownerNum], velocity,
				ent->s.origin, ent->damage, 
				0, ent->methodOfDeath);
		}
	}

#ifdef MISSIONPACK
	if( ent->s.weapon == WP_PROX_LAUNCHER ) {
		if( ent->s.pos.trType != TR_GRAVITY ) {
			return;
		}

		// if it's a player, stick it on to them (flag them and remove this entity)
		if( other->s.eType == ET_PLAYER && other->health > 0 ) {
			ProximityMine_Player( ent, other );
			return;
		}

		SnapVectorTowards( trace->endpos, ent->s.pos.trBase );
		G_SetOrigin( ent, trace->endpos );
		ent->s.pos.trType = TR_STATIONARY;
		VectorClear( ent->s.pos.trDelta );

		G_AddEvent( ent, EV_PROXIMITY_MINE_STICK, trace->surfaceFlags );

		ent->think = ProximityMine_Activate;
		ent->nextthink = level.time + 2000;

		vectoangles( trace->plane.normal, ent->s.angles );
		ent->s.angles[0] += 90;

		// link the prox mine to the other entity
		ent->enemy = other;
		ent->die = ProximityMine_Die;
		VectorCopy(trace->plane.normal, ent->movedir);
		VectorSet(ent->r.mins, -4, -4, -4);
		VectorSet(ent->r.maxs, 4, 4, 4);
		trap_LinkEntity(ent);

		return;
	}
#endif

	if (!strcmp(ent->classname, "hook")) {
		gentity_t *nent;
		vec3_t v;

		nent = G_Spawn();
		if ( other->takedamage && other->client ) {

			G_AddEvent( nent, EV_MISSILE_HIT, DirToByte( trace->plane.normal ) );
			nent->s.otherEntityNum = other->s.number;

			ent->enemy = other;

			v[0] = other->r.currentOrigin[0] + (other->r.mins[0] + other->r.maxs[0]) * 0.5;
			v[1] = other->r.currentOrigin[1] + (other->r.mins[1] + other->r.maxs[1]) * 0.5;
			v[2] = other->r.currentOrigin[2] + (other->r.mins[2] + other->r.maxs[2]) * 0.5;

			SnapVectorTowards( v, ent->s.pos.trBase );	// save net bandwidth
		} else {
			VectorCopy(trace->endpos, v);
			G_AddEvent( nent, EV_MISSILE_MISS, DirToByte( trace->plane.normal ) );
			ent->enemy = NULL;
		}

		SnapVectorTowards( v, ent->s.pos.trBase );	// save net bandwidth

		nent->freeAfterEvent = qtrue;
		// change over to a normal entity right at the point of impact
		nent->s.eType = ET_GENERAL;
		ent->s.eType = ET_GRAPPLE;

		G_SetOrigin( ent, v );
		G_SetOrigin( nent, v );

		ent->think = Weapon_HookThink;
		ent->nextthink = level.time + FRAMETIME;

		ent->parent->client->ps.pm_flags |= PMF_GRAPPLE_PULL;
		VectorCopy( ent->r.currentOrigin, ent->parent->client->ps.grapplePoint);

		trap_LinkEntity( ent );
		trap_LinkEntity( nent );

		return;
	}

	// is it cheaper in bandwidth to just remove this ent and create a new
	// one, rather than changing the missile into the explosion?

	if ( other->takedamage && other->client ) {
		G_AddEvent( ent, EV_MISSILE_HIT, DirToByte( trace->plane.normal ) );
		ent->s.otherEntityNum = other->s.number;
	} else if( trace->surfaceFlags & SURF_METALSTEPS ) {
		G_AddEvent( ent, EV_MISSILE_MISS_METAL, DirToByte( trace->plane.normal ) );
	} else {
		G_AddEvent( ent, EV_MISSILE_MISS, DirToByte( trace->plane.normal ) );
	}

	ent->freeAfterEvent = qtrue;

	// change over to a normal entity right at the point of impact
	ent->s.eType = ET_GENERAL;

	SnapVectorTowards( trace->endpos, ent->s.pos.trBase );	// save net bandwidth

	G_SetOrigin( ent, trace->endpos );

	// splash damage (doesn't apply to person directly hit)
	if ( ent->splashDamage ) {
		if( G_RadiusDamage( trace->endpos, ent->parent, ent->splashDamage, ent->splashRadius, 
			other, ent->splashMethodOfDeath ) ) {
			if( !hitClient ) {
				g_entities[ent->r.ownerNum].client->accuracy_hits++;
			}
		}
	}

	trap_LinkEntity( ent );
}

/*
================
G_RunMissile
================
*/
void G_RunMissile( gentity_t *ent ) {
	vec3_t		origin;
	trace_t		tr;
	int			passent;

	// get current position
	BG_EvaluateTrajectory( &ent->s.pos, level.time, origin );

	// if this missile bounced off an invulnerability sphere
	if ( ent->target_ent ) {
		passent = ent->target_ent->s.number;
	}
#ifdef MISSIONPACK
	// prox mines that left the owner bbox will attach to anything, even the owner
	else if (ent->s.weapon == WP_PROX_LAUNCHER && ent->count) {
		passent = ENTITYNUM_NONE;
	}
#endif
	else {
		// ignore interactions with the missile owner
		passent = ent->r.ownerNum;
	}
	// trace a line from the previous position to the current position
	trap_Trace( &tr, ent->r.currentOrigin, ent->r.mins, ent->r.maxs, origin, passent, ent->clipmask );

	if ( tr.startsolid || tr.allsolid ) {
		// make sure the tr.entityNum is set to the entity we're stuck in
		trap_Trace( &tr, ent->r.currentOrigin, ent->r.mins, ent->r.maxs, ent->r.currentOrigin, passent, ent->clipmask );
		tr.fraction = 0;
	}
	else {
		VectorCopy( tr.endpos, ent->r.currentOrigin );
	}

	trap_LinkEntity( ent );

	if ( tr.fraction != 1 ) {
		// never explode or bounce on sky
		if ( tr.surfaceFlags & SURF_NOIMPACT ) {
			// If grapple, reset owner
			if (ent->parent && ent->parent->client && ent->parent->client->hook == ent) {
				ent->parent->client->hook = NULL;
			}
			G_FreeEntity( ent );
			return;
		}
		G_MissileImpact( ent, &tr );
		if ( ent->s.eType != ET_MISSILE ) {
			return;		// exploded
		}
	}
#ifdef MISSIONPACK
	// if the prox mine wasn't yet outside the player body
	if (ent->s.weapon == WP_PROX_LAUNCHER && !ent->count) {
		// check if the prox mine is outside the owner bbox
		trap_Trace( &tr, ent->r.currentOrigin, ent->r.mins, ent->r.maxs, ent->r.currentOrigin, ENTITYNUM_NONE, ent->clipmask );
		if (!tr.startsolid || tr.entityNum != ent->r.ownerNum) {
			ent->count = 1;
		}
	}
#endif
	// check think function after bouncing
	G_RunThink( ent );
}


//=============================================================================

/*
=================
fire_plasma

=================
*/
gentity_t *fire_plasma (gentity_t *self, vec3_t start, vec3_t dir) {
	gentity_t	*bolt;

	VectorNormalize (dir);

	bolt = G_Spawn();
	bolt->classname = "plasma";
	bolt->nextthink = level.time + 10000;
	bolt->think = G_ExplodeMissile;
	bolt->s.eType = ET_MISSILE;
	bolt->r.svFlags = SVF_USE_CURRENT_ORIGIN;
	bolt->s.weapon = WP_PLASMAGUN;
	bolt->r.ownerNum = self->s.number;
	bolt->parent = self;
	bolt->damage = 20;
	bolt->splashDamage = 15;
	bolt->splashRadius = 20;
	bolt->methodOfDeath = MOD_PLASMA;
	bolt->splashMethodOfDeath = MOD_PLASMA_SPLASH;
	bolt->clipmask = MASK_SHOT;
	bolt->target_ent = NULL;

	bolt->s.pos.trType = TR_LINEAR;
	bolt->s.pos.trTime = level.time - MISSILE_PRESTEP_TIME;		// move a bit on the very first frame
	VectorCopy( start, bolt->s.pos.trBase );
	VectorScale( dir, 2000, bolt->s.pos.trDelta );
	SnapVector( bolt->s.pos.trDelta );			// save net bandwidth

	VectorCopy (start, bolt->r.currentOrigin);

	return bolt;
}	

//=============================================================================


/*
=================
fire_grenade
=================
*/
gentity_t *fire_grenade (gentity_t *self, vec3_t start, vec3_t dir) {
	gentity_t	*bolt;

	VectorNormalize (dir);

	bolt = G_Spawn();
	bolt->classname = "grenade";
	bolt->nextthink = level.time + 2500;
	bolt->think = G_ExplodeMissile;
	bolt->s.eType = ET_MISSILE;
	bolt->r.svFlags = SVF_USE_CURRENT_ORIGIN;
	bolt->s.weapon = WP_GRENADE_LAUNCHER;
	bolt->s.eFlags = EF_BOUNCE_HALF;
	bolt->r.ownerNum = self->s.number;
	bolt->parent = self;
	bolt->damage = 100;
	bolt->splashDamage = 100;
	bolt->splashRadius = 150;
	bolt->methodOfDeath = MOD_GRENADE;
	bolt->splashMethodOfDeath = MOD_GRENADE_SPLASH;
	bolt->clipmask = MASK_SHOT;
	bolt->target_ent = NULL;

	bolt->s.pos.trType = TR_GRAVITY;
	bolt->s.pos.trTime = level.time - MISSILE_PRESTEP_TIME;		// move a bit on the very first frame
	VectorCopy( start, bolt->s.pos.trBase );
	VectorScale( dir, 700, bolt->s.pos.trDelta );
	SnapVector( bolt->s.pos.trDelta );			// save net bandwidth

	VectorCopy (start, bolt->r.currentOrigin);

	return bolt;
}

//=============================================================================
// WFA grenade system — type-specific grenades per class
//=============================================================================

static void WFA_NapalmGrenadeExplode( gentity_t *ent ) {
	// napalm sets nearby players on fire
	gentity_t *target = NULL;
	float radius = 200;
	vec3_t v;
	float dist;

	while ( (target = G_Find(target, FOFS(classname), "player")) != NULL ) {
		if ( !target->client || target->health <= 0 )
			continue;
		if ( target == &g_entities[ent->r.ownerNum] )
			continue;
		VectorSubtract( target->r.currentOrigin, ent->r.currentOrigin, v );
		dist = VectorLength( v );
		if ( dist > radius )
			continue;
		// light them on fire
		if ( !target->client->isOnFire ) {
			target->client->isOnFire = qtrue;
			target->client->fireExpireTime = level.time + 6000;
			target->client->fireAttacker = ent->r.ownerNum;
			G_Sound( target, CHAN_AUTO, G_SoundIndex("sound/specials/onfire/onfire.wav") );
		}
	}
	G_ExplodeMissile( ent );
}

static void WFA_PlagueGrenadeExplode( gentity_t *ent ) {
	// plague grenade infects nearby players
	gentity_t *target = NULL;
	float radius = 200;
	vec3_t v;
	float dist;

	while ( (target = G_Find(target, FOFS(classname), "player")) != NULL ) {
		if ( !target->client || target->health <= 0 )
			continue;
		if ( target == &g_entities[ent->r.ownerNum] )
			continue;
		VectorSubtract( target->r.currentOrigin, ent->r.currentOrigin, v );
		dist = VectorLength( v );
		if ( dist > radius )
			continue;
		if ( !target->client->isPlagued ) {
			target->client->isPlagued = qtrue;
			target->client->plagueExpireTime = level.time + 10000;
			target->client->plagueAttacker = ent->r.ownerNum;
			G_Sound( target, CHAN_AUTO, G_SoundIndex("sound/specials/plague/plague.wav") );
		}
	}
	G_ExplodeMissile( ent );
}

static void WFA_FlashGrenadeExplode( gentity_t *ent ) {
	// flash/concussion grenade — damage + knockback + blind nearby enemies
	float radius = 300;
	gentity_t *target = NULL;
	vec3_t v;
	float dist;
	int i;

	// blind enemies within radius
	for ( i = 0; i < level.maxclients; i++ ) {
		target = &g_entities[i];
		if ( !target->inuse || !target->client || target->health <= 0 )
			continue;
		if ( target->client->sess.sessionTeam == TEAM_SPECTATOR )
			continue;
		// don't blind teammates (except self is ok for balance)
		if ( target != &g_entities[ent->r.ownerNum] && OnSameTeam( target, &g_entities[ent->r.ownerNum] ) )
			continue;
		VectorSubtract( target->r.currentOrigin, ent->r.currentOrigin, v );
		dist = VectorLength( v );
		if ( dist > radius )
			continue;
		// scale duration by distance (closer = longer blind)
		{
			int duration = (int)(3000 * (1.0f - dist / radius));
			if ( duration < 500 ) duration = 500;
			trap_SendServerCommand( target - g_entities, va("flash %d", duration) );
		}
	}

	G_ExplodeMissile( ent );
}

static void WFA_EMPGrenadeExplode( gentity_t *ent ) {
	// EMP grenade — destroys nearby sentries, drains energy/cells, disables abilities
	gentity_t *target = NULL;
	float radius = 250;
	vec3_t v;
	float dist;
	int i;

	// find and damage sentries
	while ( (target = G_Find(target, FOFS(classname), "wfa_sentry")) != NULL ) {
		VectorSubtract( target->r.currentOrigin, ent->r.currentOrigin, v );
		dist = VectorLength( v );
		if ( dist > radius )
			continue;
		G_Damage( target, ent, &g_entities[ent->r.ownerNum], NULL, NULL,
			200, 0, MOD_GRENADE_SPLASH );
	}

	// also destroy alarms and lasers
	target = NULL;
	while ( (target = G_Find(target, FOFS(classname), "wfa_alarm")) != NULL ) {
		VectorSubtract( target->r.currentOrigin, ent->r.currentOrigin, v );
		dist = VectorLength( v );
		if ( dist > radius )
			continue;
		G_Damage( target, ent, &g_entities[ent->r.ownerNum], NULL, NULL,
			200, 0, MOD_GRENADE_SPLASH );
	}
	target = NULL;
	while ( (target = G_Find(target, FOFS(classname), "wfa_laser")) != NULL ) {
		VectorSubtract( target->r.currentOrigin, ent->r.currentOrigin, v );
		dist = VectorLength( v );
		if ( dist > radius )
			continue;
		G_Damage( target, ent, &g_entities[ent->r.ownerNum], NULL, NULL,
			200, 0, MOD_GRENADE_SPLASH );
	}

	// disable abilities on enemy players in radius
	for ( i = 0; i < level.maxclients; i++ ) {
		gentity_t *player = &g_entities[i];
		if ( !player->inuse || !player->client ) continue;
		if ( player->client->ps.stats[STAT_HEALTH] <= 0 ) continue;
		// don't EMP teammates
		if ( OnSameTeam( player, &g_entities[ent->r.ownerNum] ) ) continue;
		VectorSubtract( player->r.currentOrigin, ent->r.currentOrigin, v );
		dist = VectorLength( v );
		if ( dist > radius ) continue;
		WFA_EMPDisableAbilities( player );
	}

	G_ExplodeMissile( ent );
}

static void WFA_PipebombThink( gentity_t *ent ) {
	// pipebombs just sit and wait for remote detonation
	ent->nextthink = level.time + 30000;	// timeout after 30s
	ent->think = G_ExplodeMissile;
}

//==========================================================================
// Proximity mine — sits on ground, detects enemies within range, detonates
//==========================================================================
#define WFA_PROXY_DETECT_RANGE	200
#define WFA_PROXY_ARM_TIME		1500	// 1.5s arming delay after landing
#define WFA_PROXY_LIFETIME		30000	// 30s total lifetime

static void WFA_ProximityThink( gentity_t *ent ) {
	int			i;
	gentity_t	*target;
	vec3_t		v;
	float		dist;

	// lifetime expired
	if ( level.time > ent->timestamp + WFA_PROXY_LIFETIME ) {
		G_ExplodeMissile( ent );
		return;
	}

	// still arming
	if ( level.time < ent->timestamp + WFA_PROXY_ARM_TIME ) {
		ent->nextthink = level.time + 100;
		return;
	}

	// scan for enemies
	for ( i = 0; i < level.maxclients; i++ ) {
		target = &g_entities[i];
		if ( !target->inuse || !target->client || target->health <= 0 )
			continue;
		if ( target->client->sess.sessionTeam == TEAM_SPECTATOR )
			continue;
		if ( OnSameTeam( target, &g_entities[ent->r.ownerNum] ) )
			continue;
		VectorSubtract( target->r.currentOrigin, ent->r.currentOrigin, v );
		dist = VectorLength( v );
		if ( dist < WFA_PROXY_DETECT_RANGE ) {
			G_ExplodeMissile( ent );
			return;
		}
	}

	ent->nextthink = level.time + 100;
}

static void WFA_ProximityLand( gentity_t *ent ) {
	// stop bouncing, stick to ground, begin proximity detection
	ent->s.pos.trType = TR_STATIONARY;
	VectorCopy( ent->r.currentOrigin, ent->s.pos.trBase );
	ent->s.pos.trDelta[0] = 0;
	ent->s.pos.trDelta[1] = 0;
	ent->s.pos.trDelta[2] = 0;
	ent->s.eFlags &= ~EF_BOUNCE_HALF;
	ent->timestamp = level.time;	// record landing time for arm delay
	ent->think = WFA_ProximityThink;
	ent->nextthink = level.time + WFA_PROXY_ARM_TIME;
	G_Sound( ent, CHAN_AUTO, G_SoundIndex("sound/weapons2/grenades/proxy.wav") );
}

//==========================================================================
// Magnotron — magnetic grenade that pulls enemies toward it then detonates
//==========================================================================
#define WFA_MAGNO_ATTRACT_RANGE	400
#define WFA_MAGNO_PULL_FORCE	200		// velocity added toward grenade per tick
#define WFA_MAGNO_LIFETIME		5000	// detonates after 5s
#define WFA_MAGNO_DAMAGE		120

static void WFA_MagnotronThink( gentity_t *ent ) {
	int			i;
	gentity_t	*target;
	vec3_t		v;
	float		dist;

	// lifetime expired — detonate
	if ( level.time > ent->timestamp + WFA_MAGNO_LIFETIME ) {
		G_ExplodeMissile( ent );
		return;
	}

	// pull enemies toward grenade
	for ( i = 0; i < level.maxclients; i++ ) {
		target = &g_entities[i];
		if ( !target->inuse || !target->client || target->health <= 0 )
			continue;
		if ( target->client->sess.sessionTeam == TEAM_SPECTATOR )
			continue;
		if ( OnSameTeam( target, &g_entities[ent->r.ownerNum] ) )
			continue;
		VectorSubtract( ent->r.currentOrigin, target->r.currentOrigin, v );
		dist = VectorLength( v );
		if ( dist > WFA_MAGNO_ATTRACT_RANGE || dist < 1 )
			continue;
		// scale pull force by proximity (closer = stronger)
		VectorNormalize( v );
		VectorScale( v, WFA_MAGNO_PULL_FORCE * (1.0f - dist / WFA_MAGNO_ATTRACT_RANGE), v );
		VectorAdd( target->client->ps.velocity, v, target->client->ps.velocity );
	}

	ent->nextthink = level.time + 100;
}

static void WFA_MagnotronLand( gentity_t *ent ) {
	// stick to ground and begin attracting enemies
	ent->s.pos.trType = TR_STATIONARY;
	VectorCopy( ent->r.currentOrigin, ent->s.pos.trBase );
	ent->s.pos.trDelta[0] = 0;
	ent->s.pos.trDelta[1] = 0;
	ent->s.pos.trDelta[2] = 0;
	ent->s.eFlags &= ~EF_BOUNCE_HALF;
	ent->timestamp = level.time;
	ent->think = WFA_MagnotronThink;
	ent->nextthink = level.time + 100;
}

//==========================================================================
// Goodyear — bouncing betty mine, floats and detonates near enemies
//==========================================================================
#define WFA_GOODYEAR_DETECT_RANGE	150
#define WFA_GOODYEAR_BOUNCE_VEL		300		// upward velocity on each bounce
#define WFA_GOODYEAR_LIFETIME		20000

static void WFA_GoodyearThink( gentity_t *ent ) {
	int			i;
	gentity_t	*target;
	vec3_t		v;
	float		dist;

	// lifetime expired
	if ( level.time > ent->timestamp + WFA_GOODYEAR_LIFETIME ) {
		G_ExplodeMissile( ent );
		return;
	}

	// detect enemies
	for ( i = 0; i < level.maxclients; i++ ) {
		target = &g_entities[i];
		if ( !target->inuse || !target->client || target->health <= 0 )
			continue;
		if ( target->client->sess.sessionTeam == TEAM_SPECTATOR )
			continue;
		if ( OnSameTeam( target, &g_entities[ent->r.ownerNum] ) )
			continue;
		VectorSubtract( target->r.currentOrigin, ent->r.currentOrigin, v );
		dist = VectorLength( v );
		if ( dist < WFA_GOODYEAR_DETECT_RANGE ) {
			// bounce up before detonating
			ent->s.pos.trDelta[2] = WFA_GOODYEAR_BOUNCE_VEL;
			ent->s.pos.trType = TR_GRAVITY;
			ent->s.pos.trTime = level.time;
			VectorCopy( ent->r.currentOrigin, ent->s.pos.trBase );
			ent->think = G_ExplodeMissile;
			ent->nextthink = level.time + 400;	// detonate at apex
			return;
		}
	}

	ent->nextthink = level.time + 100;
}

static void WFA_GoodyearLand( gentity_t *ent ) {
	ent->s.pos.trType = TR_STATIONARY;
	VectorCopy( ent->r.currentOrigin, ent->s.pos.trBase );
	ent->s.pos.trDelta[0] = 0;
	ent->s.pos.trDelta[1] = 0;
	ent->s.pos.trDelta[2] = 0;
	ent->s.eFlags &= ~EF_BOUNCE_HALF;
	ent->timestamp = level.time;
	ent->think = WFA_GoodyearThink;
	ent->nextthink = level.time + 100;
	G_Sound( ent, CHAN_AUTO, G_SoundIndex("sound/weapons2/grenades/goodyear.wav") );
}

//==========================================================================
// Turret grenade — hovers in place and fires rail slugs at enemies
//==========================================================================
#define WFA_GRENTURRET_RANGE		800
#define WFA_GRENTURRET_DAMAGE		40
#define WFA_GRENTURRET_FIRERATE		1500	// ms between shots
#define WFA_GRENTURRET_LIFETIME		20000
#define WFA_GRENTURRET_HOVER_HEIGHT	64

static void WFA_TurretGrenadeThink( gentity_t *ent ) {
	int			i;
	gentity_t	*target, *best;
	vec3_t		dir, forward;
	float		dist, bestDist;
	trace_t		tr;

	// lifetime expired
	if ( level.time > ent->timestamp + WFA_GRENTURRET_LIFETIME ) {
		G_ExplodeMissile( ent );
		return;
	}

	// maintain hover height
	{
		vec3_t ground;
		trace_t gtr;
		VectorCopy( ent->r.currentOrigin, ground );
		ground[2] -= 256;
		trap_Trace( &gtr, ent->r.currentOrigin, NULL, NULL, ground, ent->s.number, MASK_SOLID );
		if ( gtr.fraction < 1.0f ) {
			float floorZ = gtr.endpos[2] + WFA_GRENTURRET_HOVER_HEIGHT;
			if ( ent->r.currentOrigin[2] < floorZ ) {
				ent->r.currentOrigin[2] = floorZ;
				VectorCopy( ent->r.currentOrigin, ent->s.pos.trBase );
			}
		}
	}

	// find closest visible enemy
	best = NULL;
	bestDist = WFA_GRENTURRET_RANGE;
	for ( i = 0; i < level.maxclients; i++ ) {
		target = &g_entities[i];
		if ( !target->inuse || !target->client || target->health <= 0 )
			continue;
		if ( target->client->sess.sessionTeam == TEAM_SPECTATOR )
			continue;
		if ( OnSameTeam( target, &g_entities[ent->r.ownerNum] ) )
			continue;
		VectorSubtract( target->r.currentOrigin, ent->r.currentOrigin, dir );
		dist = VectorLength( dir );
		if ( dist > bestDist )
			continue;
		// line of sight check
		trap_Trace( &tr, ent->r.currentOrigin, NULL, NULL,
			target->r.currentOrigin, ent->s.number, MASK_SHOT );
		if ( tr.entityNum != i )
			continue;
		best = target;
		bestDist = dist;
	}

	if ( best && level.time >= ent->pain_debounce_time ) {
		// fire a rail-style trace at the target
		VectorSubtract( best->r.currentOrigin, ent->r.currentOrigin, forward );
		VectorNormalize( forward );
		G_Damage( best, ent, &g_entities[ent->r.ownerNum], forward, ent->r.currentOrigin,
			WFA_GRENTURRET_DAMAGE, 0, MOD_TURRET );
		// visual: snap a rail trail
		{
			gentity_t *tent = G_TempEntity( ent->r.currentOrigin, EV_RAILTRAIL );
			VectorCopy( best->r.currentOrigin, tent->s.origin2 );
			tent->s.clientNum = ent->r.ownerNum;
		}
		ent->pain_debounce_time = level.time + WFA_GRENTURRET_FIRERATE;
	}

	ent->nextthink = level.time + 100;
}

static void WFA_TurretGrenadeLand( gentity_t *ent ) {
	// begin hovering and targeting
	ent->s.pos.trType = TR_STATIONARY;
	VectorCopy( ent->r.currentOrigin, ent->s.pos.trBase );
	ent->s.pos.trDelta[0] = 0;
	ent->s.pos.trDelta[1] = 0;
	ent->s.pos.trDelta[2] = 0;
	ent->s.eFlags &= ~EF_BOUNCE_HALF;
	ent->timestamp = level.time;
	ent->pain_debounce_time = level.time;	// can fire immediately
	ent->think = WFA_TurretGrenadeThink;
	ent->nextthink = level.time + 100;
}

/*
=================
fire_wfa_grenade — fire a class-specific grenade
=================
*/
gentity_t *fire_wfa_grenade( gentity_t *self, vec3_t start, vec3_t dir, int grenType ) {
	gentity_t	*bolt;

	VectorNormalize( dir );

	bolt = G_Spawn();
	bolt->classname = "wfa_grenade";
	bolt->s.eType = ET_MISSILE;
	bolt->r.svFlags = SVF_USE_CURRENT_ORIGIN;
	bolt->s.weapon = WP_GRENADE_LAUNCHER;
	bolt->s.eFlags = EF_BOUNCE_HALF;
	bolt->r.ownerNum = self->s.number;
	bolt->parent = self;
	bolt->clipmask = MASK_SHOT;
	bolt->target_ent = NULL;

	bolt->s.pos.trType = TR_GRAVITY;
	bolt->s.pos.trTime = level.time - MISSILE_PRESTEP_TIME;
	VectorCopy( start, bolt->s.pos.trBase );
	VectorScale( dir, 700, bolt->s.pos.trDelta );
	SnapVector( bolt->s.pos.trDelta );
	VectorCopy( start, bolt->r.currentOrigin );

	// default settings
	bolt->damage = 100;
	bolt->splashDamage = 100;
	bolt->splashRadius = 150;
	bolt->methodOfDeath = MOD_GRENADE;
	bolt->splashMethodOfDeath = MOD_GRENADE_SPLASH;
	bolt->nextthink = level.time + 2500;
	bolt->think = G_ExplodeMissile;

	// customize per grenade type
	bolt->s.generic1 = grenType;	// send grenade subtype to cgame
	switch ( grenType ) {
	case GREN_HAND:
		// standard frag grenade — defaults are fine
		bolt->s.modelindex = G_ModelIndex( "models/weapons2/wfgrenade/handgrenade.md3" );
		break;

	case GREN_FLASH:
		bolt->damage = 80;
		bolt->splashDamage = 80;
		bolt->splashRadius = 200;
		bolt->methodOfDeath = MOD_GRENADE;
		bolt->think = WFA_FlashGrenadeExplode;
		bolt->s.modelindex = G_ModelIndex( "models/weapons2/wfgrenade/handgrenade.md3" );
		break;

	case GREN_NAPALM:
		bolt->damage = 60;
		bolt->splashDamage = 60;
		bolt->splashRadius = 200;
		bolt->methodOfDeath = MOD_NAPALMGRENADE;
		bolt->splashMethodOfDeath = MOD_NAPALMGRENADE;
		bolt->think = WFA_NapalmGrenadeExplode;
		bolt->s.modelindex = G_ModelIndex( "models/weapons2/wfgrenade/longgrenade.md3" );
		break;

	case GREN_PLAGUE:
		bolt->damage = 40;
		bolt->splashDamage = 40;
		bolt->splashRadius = 200;
		bolt->methodOfDeath = MOD_PLAGUEGRENADE;
		bolt->splashMethodOfDeath = MOD_PLAGUEGRENADE;
		bolt->think = WFA_PlagueGrenadeExplode;
		bolt->s.modelindex = G_ModelIndex( "models/weapons2/wfgrenade/pgrenade.md3" );
		break;

	case GREN_EMP:
		bolt->damage = 50;
		bolt->splashDamage = 50;
		bolt->splashRadius = 250;
		bolt->methodOfDeath = MOD_EMPGRENADE;
		bolt->splashMethodOfDeath = MOD_EMPGRENADE;
		bolt->think = WFA_EMPGrenadeExplode;
		bolt->s.modelindex = G_ModelIndex( "models/weapons2/wfgrenade/magnotron.md3" );
		break;

	case GREN_PIPEBOMB:
		bolt->classname = "wfa_pipebomb";
		bolt->damage = 120;
		bolt->splashDamage = 120;
		bolt->splashRadius = 200;
		bolt->methodOfDeath = MOD_PIPEBOMB;
		bolt->splashMethodOfDeath = MOD_PIPEBOMB;
		bolt->nextthink = level.time + 1000;	// arm after 1s
		bolt->think = WFA_PipebombThink;
		bolt->s.modelindex = G_ModelIndex( "models/weapons2/wfgrenade/detpipe.md3" );
		// track on owner
		if ( self->client ) {
			if ( self->client->numPipebombs < WFA_MAX_PIPEBOMBS ) {
				self->client->pipebombs[self->client->numPipebombs] = bolt;
				self->client->numPipebombs++;
			}
		}
		break;

	case GREN_SHRAPNEL:
		bolt->damage = 120;
		bolt->splashDamage = 120;
		bolt->splashRadius = 180;
		bolt->s.modelindex = G_ModelIndex( "models/weapons2/wfgrenade/handgrenade.md3" );
		break;

	case GREN_PROXIMITY:
		bolt->classname = "wfa_proximity";
		bolt->damage = 100;
		bolt->splashDamage = 100;
		bolt->splashRadius = 200;
		bolt->methodOfDeath = MOD_PROXIMITY;
		bolt->splashMethodOfDeath = MOD_PROXIMITY;
		bolt->nextthink = level.time + 2500;
		bolt->think = WFA_ProximityLand;
		bolt->s.modelindex = G_ModelIndex( "models/weapons2/wfgrenade/handgrenade.md3" );
		break;

	case GREN_MAGNOTRON:
		bolt->classname = "wfa_magnotron";
		bolt->damage = WFA_MAGNO_DAMAGE;
		bolt->splashDamage = WFA_MAGNO_DAMAGE;
		bolt->splashRadius = 250;
		bolt->methodOfDeath = MOD_MAGNOTRON;
		bolt->splashMethodOfDeath = MOD_MAGNOTRON;
		bolt->nextthink = level.time + 2500;
		bolt->think = WFA_MagnotronLand;
		bolt->s.modelindex = G_ModelIndex( "models/weapons2/wfgrenade/magnotron.md3" );
		break;

	case GREN_GOODYEAR:
		bolt->classname = "wfa_goodyear";
		bolt->damage = 90;
		bolt->splashDamage = 90;
		bolt->splashRadius = 180;
		bolt->methodOfDeath = MOD_GOODYEAR;
		bolt->splashMethodOfDeath = MOD_GOODYEAR;
		bolt->nextthink = level.time + 2500;
		bolt->think = WFA_GoodyearLand;
		bolt->s.modelindex = G_ModelIndex( "models/weapons2/wfgrenade/w_goodyear.md3" );
		break;

	case GREN_TURRET:
		bolt->classname = "wfa_grenturret";
		bolt->damage = WFA_GRENTURRET_DAMAGE;
		bolt->splashDamage = 80;
		bolt->splashRadius = 150;
		bolt->methodOfDeath = MOD_TURRET;
		bolt->splashMethodOfDeath = MOD_TURRET;
		bolt->nextthink = level.time + 2500;
		bolt->think = WFA_TurretGrenadeLand;
		bolt->s.modelindex = G_ModelIndex( "models/weapons2/wfgrenade/turret.md3" );
		break;

	default:
		break;
	}

	return bolt;
}

//=============================================================================


/*
=================
fire_bfg
=================
*/
gentity_t *fire_bfg (gentity_t *self, vec3_t start, vec3_t dir) {
	gentity_t	*bolt;

	VectorNormalize (dir);

	bolt = G_Spawn();
	bolt->classname = "bfg";
	bolt->nextthink = level.time + 10000;
	bolt->think = G_ExplodeMissile;
	bolt->s.eType = ET_MISSILE;
	bolt->r.svFlags = SVF_USE_CURRENT_ORIGIN;
	bolt->s.weapon = WP_BFG;
	bolt->r.ownerNum = self->s.number;
	bolt->parent = self;
	bolt->damage = 100;
	bolt->splashDamage = 100;
	bolt->splashRadius = 120;
	bolt->methodOfDeath = MOD_BFG;
	bolt->splashMethodOfDeath = MOD_BFG_SPLASH;
	bolt->clipmask = MASK_SHOT;
	bolt->target_ent = NULL;

	bolt->s.pos.trType = TR_LINEAR;
	bolt->s.pos.trTime = level.time - MISSILE_PRESTEP_TIME;		// move a bit on the very first frame
	VectorCopy( start, bolt->s.pos.trBase );
	VectorScale( dir, 2000, bolt->s.pos.trDelta );
	SnapVector( bolt->s.pos.trDelta );			// save net bandwidth
	VectorCopy (start, bolt->r.currentOrigin);

	return bolt;
}

//=============================================================================

/*
=================
WFA_SentryKillerThink — homing think for sentrykiller missile
Steers toward nearest enemy sentry gun within 1000 units
=================
*/
#define SK_SEARCH_RADIUS	1000.0f
#define SK_TURN_RATE		0.15f
#define SK_SPEED			330.0f
#define SK_AIM_Z_OFFSET		16.0f

static void WFA_SentryKillerThink( gentity_t *self ) {
	gentity_t	*target;
	gentity_t	*bestTarget;
	vec3_t		v, dir;
	float		dist, bestDist;
	trace_t		tr;
	int			ownerTeam;

	// lifetime check — explode after 5 seconds
	if ( level.time > self->timestamp ) {
		G_ExplodeMissile( self );
		return;
	}

	// get owner's team
	ownerTeam = -1;
	if ( self->parent && self->parent->client ) {
		ownerTeam = self->parent->client->sess.sessionTeam;
	}

	// validate existing target
	if ( self->enemy ) {
		if ( !self->enemy->inuse || self->enemy->health <= 0 ) {
			self->enemy = NULL;
		} else {
			// check line of sight
			trap_Trace( &tr, self->r.currentOrigin, NULL, NULL,
				self->enemy->r.currentOrigin, self->s.number, MASK_SHOT );
			if ( tr.fraction < 1.0f && tr.entityNum != (self->enemy - g_entities) ) {
				self->enemy = NULL;
			}
		}
	}

	// search for nearest enemy sentry if no target
	if ( !self->enemy ) {
		bestTarget = NULL;
		bestDist = SK_SEARCH_RADIUS;

		target = NULL;
		while ( (target = G_Find( target, FOFS(classname), "wfa_sentry" )) != NULL ) {
			if ( target->health <= 0 )
				continue;
			if ( target->parent == self->parent )
				continue;
			// team check
			if ( target->parent && target->parent->client
				&& target->parent->client->sess.sessionTeam == ownerTeam )
				continue;

			VectorSubtract( target->r.currentOrigin, self->r.currentOrigin, v );
			dist = VectorLength( v );
			if ( dist > SK_SEARCH_RADIUS )
				continue;

			// line of sight check
			trap_Trace( &tr, self->r.currentOrigin, NULL, NULL,
				target->r.currentOrigin, self->s.number, MASK_SHOT );
			if ( tr.fraction < 1.0f && tr.entityNum != (target - g_entities) )
				continue;

			if ( dist < bestDist ) {
				bestDist = dist;
				bestTarget = target;
			}
		}

		self->enemy = bestTarget;
	}

	// steer toward target
	if ( self->enemy ) {
		VectorSubtract( self->enemy->r.currentOrigin, self->r.currentOrigin, dir );
		dir[2] += SK_AIM_Z_OFFSET;
		VectorNormalize( dir );

		// blend current direction with target direction
		VectorScale( dir, SK_TURN_RATE, dir );
		VectorAdd( dir, self->movedir, dir );
		VectorNormalize( dir );

		VectorCopy( dir, self->movedir );
		VectorScale( dir, SK_SPEED, self->s.pos.trDelta );
		SnapVector( self->s.pos.trDelta );

		self->s.pos.trTime = level.time;
		VectorCopy( self->r.currentOrigin, self->s.pos.trBase );

		self->nextthink = level.time + 50;
	} else {
		// no target — search again soon
		self->nextthink = level.time + 100;
	}
}

/*
=================
fire_sentrykiller — homing anti-sentry missile
=================
*/
gentity_t *fire_sentrykiller( gentity_t *self, vec3_t start, vec3_t dir ) {
	gentity_t	*bolt;

	VectorNormalize( dir );

	bolt = G_Spawn();
	bolt->classname = "sentrykiller";
	bolt->s.eType = ET_MISSILE;
	bolt->r.svFlags = SVF_USE_CURRENT_ORIGIN;
	bolt->s.weapon = WP_SENTRYKILLER;
	bolt->r.ownerNum = self->s.number;
	bolt->parent = self;
	bolt->damage = WFA_SENTRYKILLER_DAMAGE;
	bolt->splashDamage = WFA_SENTRYKILLER_SPLASH;
	bolt->splashRadius = WFA_SENTRYKILLER_RADIUS;
	bolt->methodOfDeath = MOD_SENTRYKILLER;
	bolt->splashMethodOfDeath = MOD_SKILLER_SPLASH;
	bolt->clipmask = MASK_SHOT;
	bolt->target_ent = NULL;
	bolt->enemy = NULL;

	// homing setup
	bolt->think = WFA_SentryKillerThink;
	bolt->nextthink = level.time + 20;
	bolt->timestamp = level.time + 5000;	// 5 second lifetime
	VectorCopy( dir, bolt->movedir );		// store initial direction for blending

	bolt->s.pos.trType = TR_LINEAR;
	bolt->s.pos.trTime = level.time - MISSILE_PRESTEP_TIME;
	VectorCopy( start, bolt->s.pos.trBase );
	VectorScale( dir, SK_SPEED, bolt->s.pos.trDelta );
	SnapVector( bolt->s.pos.trDelta );
	VectorCopy( start, bolt->r.currentOrigin );

	// set model for cgame
	bolt->s.modelindex = G_ModelIndex( "models/weapons2/sentrykiller/sentrykiller_1.MD3" );

	return bolt;
}


/*
=================
fire_rocket
=================
*/
gentity_t *fire_rocket (gentity_t *self, vec3_t start, vec3_t dir) {
	gentity_t	*bolt;

	VectorNormalize (dir);

	bolt = G_Spawn();
	bolt->classname = "rocket";
	bolt->nextthink = level.time + 15000;
	bolt->think = G_ExplodeMissile;
	bolt->s.eType = ET_MISSILE;
	bolt->r.svFlags = SVF_USE_CURRENT_ORIGIN;
	bolt->s.weapon = WP_ROCKET_LAUNCHER;
	bolt->r.ownerNum = self->s.number;
	bolt->parent = self;
	bolt->damage = 100;
	bolt->splashDamage = 100;
	bolt->splashRadius = 120;
	bolt->methodOfDeath = MOD_ROCKET;
	bolt->splashMethodOfDeath = MOD_ROCKET_SPLASH;
	bolt->clipmask = MASK_SHOT;
	bolt->target_ent = NULL;

	bolt->s.pos.trType = TR_LINEAR;
	bolt->s.pos.trTime = level.time - MISSILE_PRESTEP_TIME;		// move a bit on the very first frame
	VectorCopy( start, bolt->s.pos.trBase );
	VectorScale( dir, 900, bolt->s.pos.trDelta );
	SnapVector( bolt->s.pos.trDelta );			// save net bandwidth
	VectorCopy (start, bolt->r.currentOrigin);

	return bolt;
}

/*
=================
fire_grapple
=================
*/
gentity_t *fire_grapple (gentity_t *self, vec3_t start, vec3_t dir) {
	gentity_t	*hook;

	VectorNormalize (dir);

	hook = G_Spawn();
	hook->classname = "hook";
	hook->nextthink = level.time + 10000;
	hook->think = Weapon_HookFree;
	hook->s.eType = ET_MISSILE;
	hook->r.svFlags = SVF_USE_CURRENT_ORIGIN;
	hook->s.weapon = WP_GRAPPLING_HOOK;
	hook->r.ownerNum = self->s.number;
	hook->methodOfDeath = MOD_GRAPPLE;
	hook->clipmask = MASK_SHOT;
	hook->parent = self;
	hook->target_ent = NULL;

	hook->s.pos.trType = TR_LINEAR;
	hook->s.pos.trTime = level.time - MISSILE_PRESTEP_TIME;		// move a bit on the very first frame
	hook->s.otherEntityNum = self->s.number; // use to match beam in client
	VectorCopy( start, hook->s.pos.trBase );
	VectorScale( dir, 800, hook->s.pos.trDelta );
	SnapVector( hook->s.pos.trDelta );			// save net bandwidth
	VectorCopy (start, hook->r.currentOrigin);

	self->client->hook = hook;

	return hook;
}


#ifdef MISSIONPACK
/*
=================
fire_nail
=================
*/
#define NAILGUN_SPREAD	500

gentity_t *fire_nail( gentity_t *self, vec3_t start, vec3_t forward, vec3_t right, vec3_t up ) {
	gentity_t	*bolt;
	vec3_t		dir;
	vec3_t		end;
	float		r, u, scale;

	bolt = G_Spawn();
	bolt->classname = "nail";
	bolt->nextthink = level.time + 10000;
	bolt->think = G_ExplodeMissile;
	bolt->s.eType = ET_MISSILE;
	bolt->r.svFlags = SVF_USE_CURRENT_ORIGIN;
	bolt->s.weapon = WP_NAILGUN;
	bolt->r.ownerNum = self->s.number;
	bolt->parent = self;
	bolt->damage = 20;
	bolt->methodOfDeath = MOD_NAIL;
	bolt->clipmask = MASK_SHOT;
	bolt->target_ent = NULL;

	bolt->s.pos.trType = TR_LINEAR;
	bolt->s.pos.trTime = level.time;
	VectorCopy( start, bolt->s.pos.trBase );

	r = random() * M_PI * 2.0f;
	u = sin(r) * crandom() * NAILGUN_SPREAD * 16;
	r = cos(r) * crandom() * NAILGUN_SPREAD * 16;
	VectorMA( start, 8192 * 16, forward, end);
	VectorMA (end, r, right, end);
	VectorMA (end, u, up, end);
	VectorSubtract( end, start, dir );
	VectorNormalize( dir );

	scale = 555 + random() * 1800;
	VectorScale( dir, scale, bolt->s.pos.trDelta );
	SnapVector( bolt->s.pos.trDelta );

	VectorCopy( start, bolt->r.currentOrigin );

	return bolt;
}	


/*
=================
fire_prox
=================
*/
gentity_t *fire_prox( gentity_t *self, vec3_t start, vec3_t dir ) {
	gentity_t	*bolt;

	VectorNormalize (dir);

	bolt = G_Spawn();
	bolt->classname = "prox mine";
	bolt->nextthink = level.time + 3000;
	bolt->think = G_ExplodeMissile;
	bolt->s.eType = ET_MISSILE;
	bolt->r.svFlags = SVF_USE_CURRENT_ORIGIN;
	bolt->s.weapon = WP_PROX_LAUNCHER;
	bolt->s.eFlags = 0;
	bolt->r.ownerNum = self->s.number;
	bolt->parent = self;
	bolt->damage = 0;
	bolt->splashDamage = 100;
	bolt->splashRadius = 150;
	bolt->methodOfDeath = MOD_PROXIMITY_MINE;
	bolt->splashMethodOfDeath = MOD_PROXIMITY_MINE;
	bolt->clipmask = MASK_SHOT;
	bolt->target_ent = NULL;
	// count is used to check if the prox mine left the player bbox
	// if count == 1 then the prox mine left the player bbox and can attack to it
	bolt->count = 0;

	//FIXME: we prolly wanna abuse another field
	bolt->s.generic1 = self->client->sess.sessionTeam;

	bolt->s.pos.trType = TR_GRAVITY;
	bolt->s.pos.trTime = level.time - MISSILE_PRESTEP_TIME;		// move a bit on the very first frame
	VectorCopy( start, bolt->s.pos.trBase );
	VectorScale( dir, 700, bolt->s.pos.trDelta );
	SnapVector( bolt->s.pos.trDelta );			// save net bandwidth

	VectorCopy (start, bolt->r.currentOrigin);

	return bolt;
}
#endif
