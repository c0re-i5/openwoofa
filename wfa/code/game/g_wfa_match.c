/*
==========================================================================
g_wfa_match.c — WFA Match Mode, Referee System, and Map Vote
==========================================================================
*/

#include "g_local.h"

//==========================================================================
// Map list — loaded from maplist.cfg
//==========================================================================

#define WFA_MAX_MAPS		26	// max per gametype (CTF or CP)

typedef struct {
	char	mapname[64];
	int		timelimit;
	int		caplimit;
	char	maptype[32];		// "ctf" or "commandpoint"
} wfaMapEntry_t;

static wfaMapEntry_t	wfaMapsCTF[WFA_MAX_MAPS];
static int				wfaNumCTFMaps;
static wfaMapEntry_t	wfaMapsCP[WFA_MAX_MAPS];
static int				wfaNumCPMaps;

// map votes: per-slot tallies
static int	wfaMapVotes[WFA_MAX_MAPS];
// per-player: which slot they voted for (-1 = not voted)
static int	wfaPlayerVote[MAX_CLIENTS];
// per-player: how many times they changed their vote
static int	wfaPlayerVoteChanges[MAX_CLIENTS];

//==========================================================================
// Match / Referee state
//==========================================================================

static qboolean	wfaMatchMode;		// server is in match mode
static qboolean	wfaMatchPaused;		// timeout active
static int		wfaRefereeNum = -1;	// clientNum of the current referee (-1 = none)
static int		wfaTimeoutSavedTimelimit;	// saved timelimit during timeout
static int		wfaMatchTimelimitSaved;

//==========================================================================
// Map list loading
//==========================================================================

static void WFA_StripQuotes( char *out, const char *in, int outSize ) {
	const char *src = in;
	char *dst = out;
	int count = 0;
	while ( *src && count < outSize - 1 ) {
		if ( *src != '"' ) {
			*dst++ = *src;
			count++;
		}
		src++;
	}
	*dst = '\0';
}

void WFA_LoadMapList( void ) {
	fileHandle_t	f;
	int				len;
	char			buf[16384];
	char			*p, *token;
	int				inBlock = 0;
	char			curMap[64] = "";
	int				curTimelimit = 31;
	int				curCaplimit = 12;
	char			curMaptype[32] = "ctf";
	char			mapFile[64];

	wfaNumCTFMaps = 0;
	wfaNumCPMaps = 0;
	memset( wfaMapsCTF, 0, sizeof(wfaMapsCTF) );
	memset( wfaMapsCP, 0, sizeof(wfaMapsCP) );

	trap_Cvar_VariableStringBuffer( "g_mapFile", mapFile, sizeof(mapFile) );
	if ( !mapFile[0] ) {
		Q_strncpyz( mapFile, "maplist.cfg", sizeof(mapFile) );
	}

	len = trap_FS_FOpenFile( mapFile, &f, FS_READ );
	if ( !f || len <= 0 ) {
		G_Printf( "WFA_LoadMapList: could not open %s\n", mapFile );
		return;
	}
	if ( len >= (int)sizeof(buf) - 1 ) {
		len = sizeof(buf) - 1;
	}
	trap_FS_Read( buf, len, f );
	buf[len] = '\0';
	trap_FS_FCloseFile( f );

	p = buf;
	while ( 1 ) {
		token = COM_Parse( &p );
		if ( !token[0] ) break;

		if ( token[0] == '{' ) {
			inBlock = 1;
			curMap[0] = '\0';
			curTimelimit = 31;
			curCaplimit = 12;
			Q_strncpyz( curMaptype, "ctf", sizeof(curMaptype) );
			continue;
		}
		if ( token[0] == '}' ) {
			inBlock = 0;
			if ( curMap[0] ) {
				if ( !Q_stricmp( curMaptype, "ctf" ) && wfaNumCTFMaps < WFA_MAX_MAPS ) {
					wfaMapEntry_t *e = &wfaMapsCTF[wfaNumCTFMaps++];
					Q_strncpyz( e->mapname, curMap, sizeof(e->mapname) );
					e->timelimit = curTimelimit;
					e->caplimit = curCaplimit;
					Q_strncpyz( e->maptype, curMaptype, sizeof(e->maptype) );
				} else if ( !Q_stricmp( curMaptype, "commandpoint" ) && wfaNumCPMaps < WFA_MAX_MAPS ) {
					wfaMapEntry_t *e = &wfaMapsCP[wfaNumCPMaps++];
					Q_strncpyz( e->mapname, curMap, sizeof(e->mapname) );
					e->timelimit = curTimelimit;
					e->caplimit = curCaplimit;
					Q_strncpyz( e->maptype, curMaptype, sizeof(e->maptype) );
				}
			}
			continue;
		}

		if ( !inBlock ) continue;

		if ( !Q_stricmp( token, "map" ) ) {
			token = COM_Parse( &p );
			WFA_StripQuotes( curMap, token, sizeof(curMap) );
		} else if ( !Q_stricmp( token, "timelimit" ) ) {
			token = COM_Parse( &p );
			curTimelimit = atoi( token );
		} else if ( !Q_stricmp( token, "caplimit" ) ) {
			token = COM_Parse( &p );
			curCaplimit = atoi( token );
		} else if ( !Q_stricmp( token, "maptype" ) ) {
			token = COM_Parse( &p );
			WFA_StripQuotes( curMaptype, token, sizeof(curMaptype) );
		}
	}

	G_Printf( "WFA_LoadMapList: loaded %d CTF maps, %d CP maps from %s\n",
				wfaNumCTFMaps, wfaNumCPMaps, mapFile );
}

//==========================================================================
// Match mode helpers
//==========================================================================

qboolean WFA_IsMatchMode( void ) {
	return wfaMatchMode;
}

qboolean WFA_IsMatchPaused( void ) {
	return wfaMatchPaused;
}

int WFA_GetReferee( void ) {
	return wfaRefereeNum;
}

void WFA_InitMatch( void ) {
	wfaMatchMode = qfalse;
	wfaMatchPaused = qfalse;
	wfaRefereeNum = -1;
	wfaTimeoutSavedTimelimit = 0;
	wfaMatchTimelimitSaved = 0;
	WFA_ResetMapVotes();
}

void WFA_ResetMapVotes( void ) {
	int i;
	memset( wfaMapVotes, 0, sizeof(wfaMapVotes) );
	for ( i = 0; i < MAX_CLIENTS; i++ ) {
		wfaPlayerVote[i] = -1;
		wfaPlayerVoteChanges[i] = 0;
	}
}

//==========================================================================
// Map vote command: "mvote <slotnum>"
//==========================================================================

void Cmd_MapVote_f( gentity_t *ent ) {
	int		slot;
	int		clientNum = ent - g_entities;
	int		numMaps;
	char	mapname[64];
	wfaMapEntry_t *mapList;

	if ( !g_allowVote.integer ) {
		trap_SendServerCommand( clientNum, "print \"^3Voting has been disabled by the server administrator.\n\"" );
		return;
	}

	if ( ent->client->sess.sessionTeam == TEAM_SPECTATOR ) {
		trap_SendServerCommand( clientNum, "print \"^3Spectators cannot vote.\n\"" );
		return;
	}

	if ( trap_Argc() < 2 ) {
		trap_SendServerCommand( clientNum, "print \"^3You must pick a map slot number.\n\"" );
		return;
	}

	{
		char arg[8];
		trap_Argv( 1, arg, sizeof(arg) );
		slot = atoi( arg ) - 1;	// convert 1-based to 0-based
	}

	// determine which list based on current gametype
	if ( g_gametype.integer == 8 ) {	// command point
		mapList = wfaMapsCP;
		numMaps = wfaNumCPMaps;
	} else {
		mapList = wfaMapsCTF;
		numMaps = wfaNumCTFMaps;
	}

	if ( slot < 0 || slot >= WFA_MAX_MAPS ) {
		trap_SendServerCommand( clientNum, "print \"^3You did not pick a valid map slot (1-26).\n\"" );
		return;
	}

	if ( slot >= numMaps || !mapList[slot].mapname[0] ) {
		trap_SendServerCommand( clientNum, "print \"^3Map Slots labeled NONE are not valid selections.\n\"" );
		return;
	}

	// can't vote for the current map
	trap_Cvar_VariableStringBuffer( "mapname", mapname, sizeof(mapname) );
	if ( !Q_stricmp( mapList[slot].mapname, mapname ) ) {
		trap_SendServerCommand( clientNum, "print \"^3You CAN NOT vote for the current map.\n\"" );
		return;
	}

	if ( wfaPlayerVoteChanges[clientNum] >= 5 ) {
		trap_SendServerCommand( clientNum, "print \"^3You may only change your vote 5 times.\n\"" );
		return;
	}

	// remove previous vote
	if ( wfaPlayerVote[clientNum] >= 0 ) {
		wfaMapVotes[wfaPlayerVote[clientNum]]--;
	}

	wfaPlayerVote[clientNum] = slot;
	wfaMapVotes[slot]++;
	wfaPlayerVoteChanges[clientNum]++;

	trap_SendServerCommand( clientNum, va("print \"Vote cast for %s.\n\"", mapList[slot].mapname) );

	// broadcast updated vote tallies to all clients
	WFA_SendMapVotes();
}

void WFA_SendMapVotes( void ) {
	trap_SendServerCommand( -1, va("mapvotes %i %i %i %i %i %i %i %i %i %i %i %i %i %i %i %i %i %i %i %i %i %i %i %i %i %i",
		wfaMapVotes[0], wfaMapVotes[1], wfaMapVotes[2], wfaMapVotes[3],
		wfaMapVotes[4], wfaMapVotes[5], wfaMapVotes[6], wfaMapVotes[7],
		wfaMapVotes[8], wfaMapVotes[9], wfaMapVotes[10], wfaMapVotes[11],
		wfaMapVotes[12], wfaMapVotes[13], wfaMapVotes[14], wfaMapVotes[15],
		wfaMapVotes[16], wfaMapVotes[17], wfaMapVotes[18], wfaMapVotes[19],
		wfaMapVotes[20], wfaMapVotes[21], wfaMapVotes[22], wfaMapVotes[23],
		wfaMapVotes[24], wfaMapVotes[25]) );
}

// Send the mapvotemenu command to open the vote UI on one client
void WFA_SendMapVoteMenu( int clientNum ) {
	int numMaps;
	if ( g_gametype.integer == 8 ) {
		numMaps = wfaNumCPMaps;
	} else {
		numMaps = wfaNumCTFMaps;
	}
	trap_SendServerCommand( clientNum, va("mapvotemenu \"%i\"", numMaps) );
}

// Get the winning map and apply it at intermission
const char *WFA_GetWinningMap( void ) {
	int best = -1;
	int bestVotes = 0;
	int i, numMaps;
	wfaMapEntry_t *mapList;

	if ( g_gametype.integer == 8 ) {
		mapList = wfaMapsCP;
		numMaps = wfaNumCPMaps;
	} else {
		mapList = wfaMapsCTF;
		numMaps = wfaNumCTFMaps;
	}

	for ( i = 0; i < numMaps; i++ ) {
		if ( wfaMapVotes[i] > bestVotes ) {
			bestVotes = wfaMapVotes[i];
			best = i;
		}
	}

	if ( best >= 0 ) {
		return mapList[best].mapname;
	}

	// no votes: cycle to next map in list
	{
		char currentMap[64];
		trap_Cvar_VariableStringBuffer( "mapname", currentMap, sizeof(currentMap) );
		for ( i = 0; i < numMaps; i++ ) {
			if ( !Q_stricmp( mapList[i].mapname, currentMap ) ) {
				int next = (i + 1) % numMaps;
				return mapList[next].mapname;
			}
		}
	}

	// fallback: first map in list
	if ( numMaps > 0 ) {
		return mapList[0].mapname;
	}
	return NULL;
}

// Get custom limits for a map
qboolean WFA_GetMapLimits( const char *mapname, int *timelimit, int *caplimit ) {
	int i, numMaps;
	wfaMapEntry_t *mapList;

	if ( g_gametype.integer == 8 ) {
		mapList = wfaMapsCP;
		numMaps = wfaNumCPMaps;
	} else {
		mapList = wfaMapsCTF;
		numMaps = wfaNumCTFMaps;
	}

	for ( i = 0; i < numMaps; i++ ) {
		if ( !Q_stricmp( mapList[i].mapname, mapname ) ) {
			*timelimit = mapList[i].timelimit;
			*caplimit = mapList[i].caplimit;
			return qtrue;
		}
	}
	return qfalse;
}

// Get the map list names for sending to the cgame (for the vote menu)
void WFA_GetMapNames( int clientNum ) {
	int i, numMaps;
	wfaMapEntry_t *mapList;
	char buf[MAX_STRING_CHARS];

	if ( g_gametype.integer == 8 ) {
		mapList = wfaMapsCP;
		numMaps = wfaNumCPMaps;
	} else {
		mapList = wfaMapsCTF;
		numMaps = wfaNumCTFMaps;
	}

	// build a list as configstring-style data:  mapname1\mapname2\...
	buf[0] = '\0';
	for ( i = 0; i < numMaps && i < WFA_MAX_MAPS; i++ ) {
		if ( i > 0 ) Q_strcat( buf, sizeof(buf), "\\" );
		Q_strcat( buf, sizeof(buf), mapList[i].mapname );
	}
	// pad remaining slots with NONE
	for ( ; i < WFA_MAX_MAPS; i++ ) {
		if ( i > 0 ) Q_strcat( buf, sizeof(buf), "\\" );
		Q_strcat( buf, sizeof(buf), "NONE" );
	}

	trap_SendServerCommand( clientNum, va("mapnames \"%s\"", buf) );
}

//==========================================================================
// Referee system — authentication
//==========================================================================

static qboolean WFA_IsReferee( gentity_t *ent ) {
	return ( wfaRefereeNum == ent - g_entities );
}

static qboolean WFA_RequireReferee( gentity_t *ent ) {
	int clientNum = ent - g_entities;
	if ( !WFA_IsReferee( ent ) ) {
		trap_SendServerCommand( clientNum, "print \"^3You are not the Referee.\n\"" );
		return qfalse;
	}
	return qtrue;
}

// "ref_password <password>" — become the referee
void Cmd_RefPassword_f( gentity_t *ent ) {
	int clientNum = ent - g_entities;
	char arg[MAX_STRING_TOKENS];
	char refpass[64];

	if ( trap_Argc() < 2 ) {
		trap_SendServerCommand( clientNum, "print \"^3Type ref_password password.\n\"" );
		return;
	}

	trap_Argv( 1, arg, sizeof(arg) );

	trap_Cvar_VariableStringBuffer( "refpassword", refpass, sizeof(refpass) );
	if ( !refpass[0] ) {
		trap_SendServerCommand( clientNum, "print \"^3The Referee has been disabled on this server\n\"" );
		return;
	}

	if ( Q_stricmp( arg, refpass ) != 0 ) {
		trap_SendServerCommand( clientNum, "print \"^3Sorry, password is not valid\n\"" );
		return;
	}

	if ( wfaRefereeNum >= 0 && wfaRefereeNum != clientNum ) {
		trap_SendServerCommand( clientNum, "print \"^3Sorry, there already is a Referee.\n\"" );
		return;
	}

	wfaRefereeNum = clientNum;
	trap_SendServerCommand( -1, va("print \"^3%s is now the Referee.\n\"",
		ent->client->pers.netname) );
	G_LogPrintf( "%s used the RefPassword\n", ent->client->pers.netname );
}

// "ref_leave" — step down as referee
void Cmd_RefLeave_f( gentity_t *ent ) {
	int clientNum = ent - g_entities;

	if ( !WFA_IsReferee( ent ) ) {
		if ( wfaRefereeNum < 0 ) {
			trap_SendServerCommand( clientNum, "print \"^3Right now, there is no Referee.\n\"" );
		} else {
			trap_SendServerCommand( clientNum, va("print \"^3The Referee is %s.\n\"",
				g_entities[wfaRefereeNum].client->pers.netname) );
		}
		return;
	}

	wfaRefereeNum = -1;
	trap_SendServerCommand( clientNum, "print \"^3You are no longer the Referee.\n\"" );
}

// "ref_status" — show who is referee
void Cmd_RefStatus_f( gentity_t *ent ) {
	int clientNum = ent - g_entities;

	if ( wfaRefereeNum < 0 ) {
		trap_SendServerCommand( clientNum, "print \"^3Right now, there is no Referee.\n\"" );
	} else {
		trap_SendServerCommand( clientNum, va("print \"^3The Referee is %s.\n\"",
			g_entities[wfaRefereeNum].client->pers.netname) );
	}
}

//==========================================================================
// Referee commands — require authentication
//==========================================================================

// ref_matchmode [on/off]
void Cmd_RefMatchMode_f( gentity_t *ent ) {
	int clientNum = ent - g_entities;
	char arg[16];
	char cfgname[64];
	char mapname[64];

	if ( !WFA_RequireReferee( ent ) ) return;

	if ( trap_Argc() < 2 ) {
		trap_SendServerCommand( clientNum, "print \"^3Type ref_matchmode [on/off].\n\"" );
		return;
	}

	trap_Argv( 1, arg, sizeof(arg) );
	trap_Cvar_VariableStringBuffer( "mapname", mapname, sizeof(mapname) );

	if ( !Q_stricmp( arg, "on" ) ) {
		wfaMatchMode = qtrue;
		// load the matchmode config
		if ( g_gametype.integer == 8 ) {
			Com_sprintf( cfgname, sizeof(cfgname), "cp-matchmode" );
		} else {
			Com_sprintf( cfgname, sizeof(cfgname), "ctf-matchmode" );
		}
		trap_SendServerCommand( -1, va("print \"^3Match Mode has been turned ON by the Referee.\n\"") );
		trap_SendConsoleCommand( EXEC_APPEND, va("exec %s.cfg\n", cfgname) );
	} else if ( !Q_stricmp( arg, "off" ) ) {
		wfaMatchMode = qfalse;
		// load the normal config
		if ( g_gametype.integer == 8 ) {
			Com_sprintf( cfgname, sizeof(cfgname), "cp-%s", mapname );
		} else {
			Com_sprintf( cfgname, sizeof(cfgname), "ctf-%s", mapname );
		}
		trap_SendServerCommand( -1, va("print \"^3Match Mode has been turned OFF by the Referee.\n\"") );
		trap_SendConsoleCommand( EXEC_APPEND, va("exec %s.cfg\n", cfgname) );
	} else {
		trap_SendServerCommand( clientNum, "print \"^3Type ref_matchmode [on/off].\n\"" );
	}
}

// ref_warmup [value in seconds]
void Cmd_RefWarmup_f( gentity_t *ent ) {
	int clientNum = ent - g_entities;
	char arg[16];

	if ( !WFA_RequireReferee( ent ) ) return;

	if ( trap_Argc() < 2 ) {
		trap_SendServerCommand( clientNum, "print \"^3Type ref_warmup [value] in seconds.\n\"" );
		return;
	}

	trap_Argv( 1, arg, sizeof(arg) );

	trap_Cvar_Set( "g_wf_warmup", arg );
	trap_SendServerCommand( -1, va("print \"^1Referee set Warmup Time to %s.\n\"", arg) );
}

// ref_gametype [CTF/CP]
void Cmd_RefGametype_f( gentity_t *ent ) {
	int clientNum = ent - g_entities;
	char arg[16];

	if ( !WFA_RequireReferee( ent ) ) return;

	if ( trap_Argc() < 2 ) {
		trap_SendServerCommand( clientNum, "print \"^3Type ref_gametype CTF or CP.\n\"" );
		return;
	}

	trap_Argv( 1, arg, sizeof(arg) );

	if ( !Q_stricmp( arg, "ctf" ) ) {
		trap_SendConsoleCommand( EXEC_APPEND, "g_gametype 4\n" );
		trap_SendServerCommand( -1, "print \"^1Referee set GameType to CTF.\n\"" );
	} else if ( !Q_stricmp( arg, "cp" ) || !Q_stricmp( arg, "commandpoint" ) ) {
		trap_SendConsoleCommand( EXEC_APPEND, "g_gametype 8\n" );
		trap_SendServerCommand( -1, "print \"^1Referee set GameType to Command Point.\n\"" );
	} else {
		trap_SendServerCommand( clientNum, "print \"^3Type ref_gametype CTF or CP.\n\"" );
	}
}

// ref_caplimit [value]
void Cmd_RefCaplimit_f( gentity_t *ent ) {
	int clientNum = ent - g_entities;
	char arg[16];

	if ( !WFA_RequireReferee( ent ) ) return;

	if ( trap_Argc() < 2 ) {
		trap_SendServerCommand( clientNum, "print \"^3Type ref_caplimit [value].\n\"" );
		return;
	}

	trap_Argv( 1, arg, sizeof(arg) );
	trap_SendConsoleCommand( EXEC_APPEND, va("capturelimit %s\n", arg) );
	trap_SendServerCommand( -1, va("print \"^1Referee set CaptureLimit to %s.\n\"", arg) );
}

// ref_matchtime [value in minutes]
void Cmd_RefMatchtime_f( gentity_t *ent ) {
	int clientNum = ent - g_entities;
	char arg[16];

	if ( !WFA_RequireReferee( ent ) ) return;

	if ( trap_Argc() < 2 ) {
		trap_SendServerCommand( clientNum, "print \"^3Type ref_matchtime [value] in minutes.\n\"" );
		return;
	}

	trap_Argv( 1, arg, sizeof(arg) );
	trap_SendConsoleCommand( EXEC_APPEND, va("timelimit %s\n", arg) );
	trap_SendServerCommand( -1, va("print \"^1Referee set TimeLimit to %s.\n\"", arg) );
}

// ref_map [mapname]
void Cmd_RefMap_f( gentity_t *ent ) {
	int clientNum = ent - g_entities;
	char arg[64];
	char checkPath[128];
	fileHandle_t fh;

	if ( !WFA_RequireReferee( ent ) ) return;

	if ( trap_Argc() < 2 ) {
		trap_SendServerCommand( clientNum, "print \"^3Type ref_map [mapname].\n\"" );
		return;
	}

	trap_Argv( 1, arg, sizeof(arg) );

	// verify map exists
	Com_sprintf( checkPath, sizeof(checkPath), "maps/%s.bsp", arg );
	if ( trap_FS_FOpenFile( checkPath, &fh, FS_READ ) <= 0 ) {
		trap_SendServerCommand( clientNum, va("print \"This server does not have a map named %s.\n\"", arg) );
		return;
	}
	trap_FS_FCloseFile( fh );

	trap_SendConsoleCommand( EXEC_APPEND, va("map %s\n", arg) );
}

// ref_nextmap [mapname]
void Cmd_RefNextmap_f( gentity_t *ent ) {
	int clientNum = ent - g_entities;
	char arg[64];
	char checkPath[128];
	fileHandle_t fh;

	if ( !WFA_RequireReferee( ent ) ) return;

	if ( trap_Argc() < 2 ) {
		trap_SendServerCommand( clientNum, "print \"^3Type ref_nextmap [mapname].\n\"" );
		return;
	}

	trap_Argv( 1, arg, sizeof(arg) );

	// verify map exists
	Com_sprintf( checkPath, sizeof(checkPath), "maps/%s.bsp", arg );
	if ( trap_FS_FOpenFile( checkPath, &fh, FS_READ ) <= 0 ) {
		trap_SendServerCommand( clientNum, va("print \"This server does not have a map named %s.\n\"", arg) );
		return;
	}
	trap_FS_FCloseFile( fh );

	trap_Cvar_Set( "g_theNextMap", arg );
	trap_SendServerCommand( -1, va("print \"^1Referee set nextmap to %s.\n\"", arg) );
}

// ref_classlimits <classname|all|reset> [value]
void Cmd_RefClasslimits_f( gentity_t *ent ) {
	int clientNum = ent - g_entities;
	char arg1[32], arg2[16];
	int argc = trap_Argc();
	int value, i;

	if ( !WFA_RequireReferee( ent ) ) return;

	if ( argc < 2 ) {
		trap_SendServerCommand( clientNum, "print \"^3You must use /ref_classlimits <classname | all | reset> <value>.\n\"" );
		return;
	}

	trap_Argv( 1, arg1, sizeof(arg1) );

	if ( !Q_stricmp( arg1, "reset" ) ) {
		// reset class limits to server defaults
		for ( i = 0; i < CLASS_NUM_CLASSES; i++ ) {
			level.classLimits[i] = 0;
		}
		trap_SendServerCommand( -1, "print \"^3The Referee has returned the classlimits to server defaults.\n\"" );
		return;
	}

	if ( argc < 3 ) {
		trap_SendServerCommand( clientNum, "print \"^3You must use /ref_classlimits <classname or all> <value>.\n\"" );
		return;
	}

	trap_Argv( 2, arg2, sizeof(arg2) );
	value = atoi( arg2 );

	if ( value < 0 ) {
		trap_SendServerCommand( clientNum, "print \"^3You must specify a positive (or zero) value.\n\"" );
		return;
	}

	if ( !Q_stricmp( arg1, "all" ) ) {
		for ( i = 1; i < CLASS_NUM_CLASSES; i++ ) {
			level.classLimits[i] = value;
		}
		trap_SendServerCommand( -1, va("print \"^3The Referee has set all classlimits to %i.\n\"", value) );
	} else {
		// find matching class
		int found = -1;
		for ( i = 1; i < CLASS_NUM_CLASSES; i++ ) {
			if ( !Q_stricmp( arg1, WFA_ClassName( (wfaClass_t)i ) ) ) {
				found = i;
				break;
			}
		}
		if ( found < 0 ) {
			trap_SendServerCommand( clientNum, "print \"^3Invalid classname specified.\n\"" );
			return;
		}
		level.classLimits[found] = value;
		trap_SendServerCommand( -1, va("print \"^3The Referee has set the %s classlimit to %i.\n\"",
			WFA_ClassName( (wfaClass_t)found ), value) );
	}
}

// ref_clearbans
void Cmd_RefClearbans_f( gentity_t *ent ) {
	if ( !WFA_RequireReferee( ent ) ) return;

	trap_Cvar_Set( "g_banIPs", "" );
	trap_SendServerCommand( -1, "print \"^1The Referee has cleared all temporary bans.\n\"" );
}

// ref_timeout [on/off]
void Cmd_RefTimeout_f( gentity_t *ent ) {
	int clientNum = ent - g_entities;
	char arg[16];
	char tlStr[32];

	if ( !WFA_RequireReferee( ent ) ) return;

	if ( trap_Argc() < 2 ) {
		trap_SendServerCommand( clientNum, "print \"You must type timeout ON or OFF to call a timeout.\n\"" );
		return;
	}

	trap_Argv( 1, arg, sizeof(arg) );

	if ( !Q_stricmp( arg, "on" ) ) {
		if ( wfaMatchPaused ) {
			trap_SendServerCommand( clientNum, "print \"^3Timeout is already active.\n\"" );
			return;
		}
		wfaMatchPaused = qtrue;
		// save current timelimit and set to large value to freeze the clock
		trap_Cvar_VariableStringBuffer( "timelimit", tlStr, sizeof(tlStr) );
		wfaTimeoutSavedTimelimit = atoi( tlStr );
		trap_Cvar_Set( "timelimit", "0" );
		trap_SendServerCommand( -1, "cp \"The REFEREE has called a TIMEOUT.\n\"" );
	} else if ( !Q_stricmp( arg, "off" ) ) {
		if ( !wfaMatchPaused ) {
			trap_SendServerCommand( clientNum, "print \"^3There is no timeout to end.\n\"" );
			return;
		}
		wfaMatchPaused = qfalse;
		// restore timelimit
		if ( wfaTimeoutSavedTimelimit > 0 ) {
			trap_Cvar_Set( "timelimit", va("%i", wfaTimeoutSavedTimelimit) );
			trap_SendServerCommand( -1, va("print \"Time added back to the clock is %i\n\"",
				wfaTimeoutSavedTimelimit) );
		}
		trap_SendServerCommand( -1, "cp \"The REFEREE has ended the TIMEOUT.\n\"" );
	} else {
		trap_SendServerCommand( clientNum, "print \"You must type timeout ON or OFF to call a timeout.\n\"" );
	}
}

// ref_pspass [password/none]
void Cmd_RefPspass_f( gentity_t *ent ) {
	int clientNum = ent - g_entities;
	char arg[64];

	if ( !WFA_RequireReferee( ent ) ) return;

	if ( trap_Argc() < 2 ) {
		trap_SendServerCommand( clientNum, "print \"^3Type ref_pspass password/none.\n\"" );
		return;
	}

	trap_Argv( 1, arg, sizeof(arg) );

	if ( !Q_stricmp( arg, "none" ) ) {
		trap_Cvar_Set( "g_password", "" );
		trap_SendServerCommand( -1, "print \"^1Private server password removed.\n\"" );
	} else {
		trap_Cvar_Set( "g_password", arg );
		trap_SendServerCommand( -1, va("print \"^1Private server password set to %s.\n\"", arg) );
	}
}

// ref_restartmap
void Cmd_RefRestartmap_f( gentity_t *ent ) {
	if ( !WFA_RequireReferee( ent ) ) return;
	trap_SendConsoleCommand( EXEC_APPEND, "map_restart\n" );
}

// ref_observer <playername|playerid|all>
void Cmd_RefObserver_f( gentity_t *ent ) {
	int clientNum = ent - g_entities;
	char arg[MAX_STRING_TOKENS];
	int i;

	if ( !WFA_RequireReferee( ent ) ) return;

	if ( trap_Argc() < 2 ) {
		trap_SendServerCommand( clientNum, "print \"^3Type ref_observer playername, playerid or all.\n\"" );
		return;
	}

	trap_Argv( 1, arg, sizeof(arg) );

	if ( !Q_stricmp( arg, "all" ) ) {
		for ( i = 0; i < level.maxclients; i++ ) {
			if ( g_entities[i].inuse && g_entities[i].client &&
				 g_entities[i].client->sess.sessionTeam != TEAM_SPECTATOR &&
				 i != wfaRefereeNum ) {
				SetTeam( &g_entities[i], "spectator" );
				trap_SendServerCommand( i, "print \"^3You have been put in observer by the Referee.\n\"" );
			}
		}
	} else {
		// try as player id
		int target = atoi( arg );
		qboolean found = qfalse;

		if ( target >= 0 && target < level.maxclients && g_entities[target].inuse && g_entities[target].client ) {
			SetTeam( &g_entities[target], "spectator" );
			trap_SendServerCommand( target, "print \"^3You have been put in observer by the Referee.\n\"" );
			found = qtrue;
		}

		if ( !found ) {
			// try by name
			for ( i = 0; i < level.maxclients; i++ ) {
				if ( g_entities[i].inuse && g_entities[i].client &&
					 !Q_stricmp( g_entities[i].client->pers.netname, arg ) ) {
					SetTeam( &g_entities[i], "spectator" );
					trap_SendServerCommand( i, "print \"^3You have been put in observer by the Referee.\n\"" );
					found = qtrue;
					break;
				}
			}
		}

		if ( !found ) {
			trap_SendServerCommand( clientNum, "print \"^3Type ref_observer playername, playerid or all.\n\"" );
		}
	}
}

// ref_showplayers — list all connected players with IDs and IPs
void Cmd_RefShowplayers_f( gentity_t *ent ) {
	int clientNum = ent - g_entities;
	int i;
	char userinfo[MAX_INFO_STRING];

	if ( !WFA_RequireReferee( ent ) ) return;

	for ( i = 0; i < level.maxclients; i++ ) {
		if ( !g_entities[i].inuse || !g_entities[i].client ) continue;

		trap_GetUserinfo( i, userinfo, sizeof(userinfo) );
		trap_SendServerCommand( clientNum, va("print \"^3Player: [%s]    ID: [%i]    IP: [%s].\n\"",
			g_entities[i].client->pers.netname, i, Info_ValueForKey( userinfo, "ip" ) ) );
	}
}

// ref_respawnrules [on/off]
void Cmd_RefRespawnrules_f( gentity_t *ent ) {
	int clientNum = ent - g_entities;
	char arg[16];

	if ( !WFA_RequireReferee( ent ) ) return;

	if ( trap_Argc() < 2 ) {
		trap_SendServerCommand( clientNum, "print \"^3Type ref_respawnrules [on/off].\n\"" );
		return;
	}

	trap_Argv( 1, arg, sizeof(arg) );
	if ( !Q_stricmp( arg, "on" ) ) {
		char buf[32];
		trap_Cvar_Set( "g_userespawnrules", "1" );
		trap_SendServerCommand( -1, "print \"^3Respawn Rules have been turned ON by the Referee.\n\"" );
		trap_Cvar_VariableStringBuffer( "g_RespawnsPerFlagCap", buf, sizeof(buf) );
		if ( atoi(buf) > 0 ) {
			trap_SendServerCommand( -1, va("print \"^3All players may respawn %i time(s) per flag capture.\n\"", atoi(buf)) );
		}
		trap_Cvar_VariableStringBuffer( "g_RespawnDelay", buf, sizeof(buf) );
		if ( atoi(buf) > 0 ) {
			trap_SendServerCommand( -1, va("print \"^3All players must wait %i seconds between respawns.\n\"", atoi(buf)) );
		}
	} else {
		trap_Cvar_Set( "g_userespawnrules", "0" );
		trap_SendServerCommand( -1, "print \"^3Respawn Rules have been turned OFF by the Referee.\n\"" );
	}
}

// ref_clearscore — zero out all team scores and player scores
void Cmd_RefClearscore_f( gentity_t *ent ) {
	int i;

	if ( !WFA_RequireReferee( ent ) ) return;

	level.teamScores[TEAM_RED] = 0;
	level.teamScores[TEAM_BLUE] = 0;
	trap_SetConfigstring( CS_SCORES1, "0" );
	trap_SetConfigstring( CS_SCORES2, "0" );

	for ( i = 0; i < level.maxclients; i++ ) {
		if ( g_entities[i].inuse && g_entities[i].client ) {
			g_entities[i].client->ps.persistant[PERS_SCORE] = 0;
		}
	}

	// reset domination points if any
	{
		gentity_t *e = NULL;
		while ( (e = G_Find( e, FOFS(classname), "dom_point" )) != NULL ) {
			// neutral them out
		}
	}

	CalculateRanks();
	trap_SendServerCommand( -1, "print \"^1Referee Cleared All Scores.\n\"" );
}

// ref_kick <playername|playerid>
void Cmd_RefKick_f( gentity_t *ent ) {
	int clientNum = ent - g_entities;
	char arg[MAX_STRING_TOKENS];
	int target;
	int i;

	if ( !WFA_RequireReferee( ent ) ) return;

	if ( trap_Argc() < 2 ) {
		trap_SendServerCommand( clientNum, "print \"^3Type ref_kick playername/id.\n\"" );
		return;
	}

	trap_Argv( 1, arg, sizeof(arg) );

	target = -1;
	// try as player id first
	{
		int id = atoi( arg );
		if ( id >= 0 && id < level.maxclients && g_entities[id].inuse && g_entities[id].client ) {
			target = id;
		}
	}
	if ( target < 0 ) {
		// try by name
		for ( i = 0; i < level.maxclients; i++ ) {
			if ( g_entities[i].inuse && g_entities[i].client &&
				 !Q_stricmp( g_entities[i].client->pers.netname, arg ) ) {
				target = i;
				break;
			}
		}
	}

	if ( target < 0 ) {
		trap_SendServerCommand( clientNum, "print \"^3Invalid Player Name or Player ID Number.\n\"" );
		return;
	}

	if ( target == wfaRefereeNum ) {
		trap_SendServerCommand( clientNum, "print \"^3The referee cannot be kicked off the server.\n\"" );
		return;
	}

	trap_SendConsoleCommand( EXEC_APPEND, va("clientkick %i\n", target) );
}

//==========================================================================
// Called when a client disconnects — clean up referee if they leave
//==========================================================================

void WFA_MatchClientDisconnect( int clientNum ) {
	// clear their map vote
	if ( wfaPlayerVote[clientNum] >= 0 ) {
		wfaMapVotes[wfaPlayerVote[clientNum]]--;
		wfaPlayerVote[clientNum] = -1;
		wfaPlayerVoteChanges[clientNum] = 0;
	}

	// if referee disconnects, clear referee
	if ( wfaRefereeNum == clientNum ) {
		wfaRefereeNum = -1;
		trap_SendServerCommand( -1, "print \"^3The Referee has disconnected.\n\"" );
	}
}

// ref_matchlimits [on/off] - g_matchLimits cvar (uses per-map limits from maplist)
void Cmd_RefMatchlimits_f( gentity_t *ent ) {
	int clientNum = ent - g_entities;
	char arg[16];

	if ( !WFA_RequireReferee( ent ) ) return;

	if ( trap_Argc() < 2 ) {
		trap_SendServerCommand( clientNum, "print \"^3Type ref_matchlimits [on/off].\n\"" );
		return;
	}

	trap_Argv( 1, arg, sizeof(arg) );
	if ( !Q_stricmp( arg, "on" ) ) {
		trap_Cvar_Set( "g_matchLimits", "1" );
	} else {
		trap_Cvar_Set( "g_matchLimits", "0" );
	}
}

// "ref_p" - shortcut for ref_password (seen in QVM strings)
// handled by routing in g_cmds.c
