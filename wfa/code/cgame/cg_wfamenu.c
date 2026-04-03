/*
 * cg_wfamenu.c — WFA programmatic in-game menus
 *
 * Implements: class selection, specials, radio, disguise, drug/injection,
 * med-depot drug menus. Drawn on-screen with number key selection.
 */
#include "cg_local.h"
#include "../game/bg_public.h"
#include "../ui/keycodes.h"

//==========================================================================
// Menu data tables
//==========================================================================

typedef struct {
	const char *label;		// display text
	const char *command;	// console command to execute (NULL = dynamic)
} wfaMenuItem_t;

// Helper: get current team's radio sound directory
static const char *CG_RadioTeamDir( void ) {
	if ( cg.snap && cg.snap->ps.persistant[PERS_TEAM] == TEAM_RED )
		return "redradio";
	return "blueradio";
}

// Helper: get current team's class name for radio %s substitution
static const char *CG_RadioClassName( void ) {
	int classNum = cg.snap ? cg.snap->ps.stats[STAT_WFA_CLASS] : CLASS_NONE;
	if ( classNum > CLASS_NONE && classNum < CLASS_NUM_CLASSES )
		return BG_ClassName( classNum );
	return "Unknown";
}

//--------------------------------------------------------------------------
// Team menu items — static labels, dynamic commands built in key handler
//--------------------------------------------------------------------------
static const wfaMenuItem_t teamMenuItems[] = {
	{ NULL,              "team red" },		// label built dynamically (Team Red [%d])
	{ NULL,              "team blue" },		// label built dynamically (Team Blue [%d])
	{ "AUTOSELECT TEAM", NULL },			// auto-select built dynamically
	{ "Team Spectator",  "team spectator" },
	{ NULL, NULL }
};

//--------------------------------------------------------------------------
// Class menu — labels built dynamically to show counts [current/limit]
//--------------------------------------------------------------------------
static const char *classNames[] = {
	"Recon", "Sniper", "Arsonist", "Gunner", "Cyborg",
	"Marine", "Assassin", "Engineer", "Nurse"
};
static const char *classCommands[] = {
	"class recon", "class sniper", "class arsonist", "class gunner",
	"class cyborg", "class marine", "class assassin", "class engineer",
	"class nurse"
};

static const wfaMenuItem_t radioMenuItems[] = {
	{ "Offensive Comm",   "offensemenu" },
	{ "Defensive Comm",   "defensemenu" },
	{ "Report Comm",      "reportmenu" },
	{ NULL, NULL }
};

//--------------------------------------------------------------------------
// Offense radio — commands are built dynamically with team sound dir
//--------------------------------------------------------------------------
typedef struct {
	const char *label;
	const char *fmt;	// format string for command (use %s for team dir, %s for class name)
	int			argCount;	// 0 = no args, 1 = team dir only, 2 = team dir + class name
} wfaRadioItem_t;

static const wfaRadioItem_t offenseRadioItems[] = {
	{ "On Offense!",      "wforadio %s/o_on.wav %s On Offense!",               2 },
	{ "Attack Now!",      "wforadio %s/o_attack.wav Attack Now!",              1 },
	{ "Off. Strike!",     "wforadio %s/o_strike.wav Launching Offensive Strike!", 1 },
	{ "Have Flag!",       "wforadio %s/o_escort.wav Have Flag, Need Escort!",  1 },
	{ "Enemy Def Down!",  "wforadio %s/o_net.wav Enemy Defenses Are Down!",   1 },
	{ "Flag Exposed!",    "wforadio %s/o_flag.wav Enemy Flag Unprotected!",   1 },
	{ "On Patrol!",       "wforadio %s/s_patrol.wav %s On Patrol!",           2 },
	{ "At Meeting Pt!",   "wforadio %s/s_%s.wav At Meeting Point!",           2 },
	{ NULL, NULL, 0 }
};

static const wfaRadioItem_t defenseRadioItems[] = {
	{ "On Defense!",      "wfdradio %s/d_on.wav %s On Defense!",               2 },
	{ "Flag In Danger!",  "wfteamplay %s/d_danger.wav Flag In Danger!",       1 },
	{ "Flag Rm. Secure",  "wfdradio %s/d_secured.wav Flagroom Is Secure!",   1 },
	{ "Defense Set!",     "wfdradio %s/d_net.wav Defensive Network Set!",     1 },
	{ "Need More Def!",   "wfteamplay %s/d_need.wav We Need More Defense!",  1 },
	{ "Inc. Elevator",    "wfdradio %s/d_elevator.wav INCOMING: Elevator",    1 },
	{ "Inc. Ramp",        "wfdradio %s/d_ramp.wav INCOMING: Ramp",           1 },
	{ "Inc. Balcony",     "wfdradio %s/d_balcony.wav INCOMING: Balcony",     1 },
	{ "Inc. Water",       "wfdradio %s/d_water.wav INCOMING: Water",         1 },
	{ NULL, NULL, 0 }
};

static const wfaRadioItem_t reportRadioItems[] = {
	{ "Report For Duty",  "wfteamplay %s/s_%s.wav Reporting For Duty!",      2 },
	{ "Affirmative!",     "wfteamplay %s/s_affirm.wav Affirmative!",         1 },
	{ "Negative!",        "wfteamplay %s/s_neg.wav Negative!",               1 },
	{ "Assassin Seen!",   "wfteamplay %s/d_spy.wav WARNING: Assassin spotted!", 1 },
	{ "Kill Snipers!",    "wfteamplay %s/o_sniper.wav WARNING: Snipers in Midfield!", 1 },
	{ NULL, NULL, 0 }
};

//--------------------------------------------------------------------------
// Disguise menu (Assassin only)
//--------------------------------------------------------------------------
static const wfaMenuItem_t disguiseMenuItems[] = {
	{ "Recon",     "disguise recon" },
	{ "Sniper",    "disguise sniper" },
	{ "Arsonist",  "disguise arsonist" },
	{ "Gunner",    "disguise gunner" },
	{ "Cyborg",    "disguise cyborg" },
	{ "Marine",    "disguise marine" },
	{ "Engineer",  "disguise engineer" },
	{ "Nurse",     "disguise nurse" },
	{ NULL, NULL }
};

//--------------------------------------------------------------------------
// Drug menus
//--------------------------------------------------------------------------
static const wfaMenuItem_t drugMenuItems[] = {
	{ "Regeneration",  "setdrug 1" },
	{ "Resistance",    "setdrug 2" },
	{ "Jump",          "setdrug 3" },
	{ "Speed",         "setdrug 4" },
	{ "Damage",        "setdrug 5" },
	{ "Armor",         "setdrug 6" },
	{ "BioSphere",     "setdrug 7" },
	{ NULL, NULL }
};

static const wfaMenuItem_t medDepotMenuItems[] = {
	{ "Regeneration",  "depotdrug 1" },
	{ "Resistance",    "depotdrug 2" },
	{ "Jump",          "depotdrug 3" },
	{ "Speed",         "depotdrug 4" },
	{ "Damage",        "depotdrug 5" },
	{ "Armor",         "depotdrug 6" },
	{ "BioSphere",     "depotdrug 7" },
	{ NULL, NULL }
};

//--------------------------------------------------------------------------
// Per-class specials menus — every class gets Create Decoy
//--------------------------------------------------------------------------
static const wfaMenuItem_t reconSpecials[] = {
	{ "Create Decoy",   "decoy" },
	{ "Camera",          "spycam" },
	{ NULL, NULL }
};

static const wfaMenuItem_t sniperSpecials[] = {
	{ "Create Decoy",   "decoy" },
	{ NULL, NULL }
};

static const wfaMenuItem_t arsonistSpecials[] = {
	{ "Create Decoy",   "decoy" },
	{ "Defuse Plasma",   "defuse" },
	{ NULL, NULL }
};

static const wfaMenuItem_t gunnerSpecials[] = {
	{ "Create Decoy",   "decoy" },
	{ "Laser Defense",   "laserd" },
	{ "Alarm",           "alarm" },
	{ NULL, NULL }
};

static const wfaMenuItem_t cyborgSpecials[] = {
	{ "Create Decoy",       "decoy" },
	{ "Kamikaze",            "kamikaze" },
	{ "Short Plasmabomb",    "plasmabomb short" },
	{ "Med Plasmabomb",      "plasmabomb medium" },
	{ "Long Plasmabomb",     "plasmabomb long" },
	{ "Defuse Plasma",       "defuse" },
	{ NULL, NULL }
};

static const wfaMenuItem_t marineSpecials[] = {
	{ "Create Decoy",   "decoy" },
	{ "Alarm",           "alarm" },
	{ NULL, NULL }
};

static const wfaMenuItem_t spySpecials[] = {
	{ "Create Decoy",   "decoy" },
	{ "Cloak",           "cloak" },
	{ "Disguise",        "disguisemenu" },
	{ "Camera",          "spycam" },
	{ NULL, NULL }
};

static const wfaMenuItem_t engineerSpecials[] = {
	{ "Create Decoy",     "decoy" },
	{ "Sentry On/Off",    "sentry" },
	{ "Upgrade Sentry",   "sentry upgrade" },
	{ "Supply Depot",     "supplydepot" },
	{ "Alarm",            "alarm" },
	{ NULL, NULL }
};

static const wfaMenuItem_t nurseSpecials[] = {
	{ "Create Decoy",   "decoy" },
	{ "Injection Menu",  "drugmenu" },
	{ "Medical Depot",   "meddepot" },
	{ NULL, NULL }
};

static const wfaMenuItem_t *GetSpecialsForClass( int classNum ) {
	switch ( classNum ) {
		case CLASS_RECON:     return reconSpecials;
		case CLASS_SNIPER:    return sniperSpecials;
		case CLASS_ARSONIST:  return arsonistSpecials;
		case CLASS_GUNNER:    return gunnerSpecials;
		case CLASS_CYBORG:    return cyborgSpecials;
		case CLASS_MARINE:    return marineSpecials;
		case CLASS_SPY:       return spySpecials;
		case CLASS_ENGINEER:  return engineerSpecials;
		case CLASS_NURSE:     return nurseSpecials;
		default:              return NULL;
	}
}

//==========================================================================
// Menu state helpers
//==========================================================================

static int CG_CountMenuItems( const wfaMenuItem_t *items ) {
	int count = 0;
	if ( !items ) return 0;
	while ( items[count].label || items[count].command ) count++;
	return count;
}

static int CG_CountRadioItems( const wfaRadioItem_t *items ) {
	int count = 0;
	if ( !items ) return 0;
	while ( items[count].label ) count++;
	return count;
}

//==========================================================================
// Menu open/close
//==========================================================================

void CG_WFAMenuOpen( wfaMenuType_t type ) {
	if ( cg.wfaMenuActive && cg.wfaMenuType == type ) {
		// toggle off
		CG_WFAMenuClose();
		return;
	}
	// play open sound
	trap_S_StartLocalSound( cgs.media.menuOpenSound, CHAN_LOCAL_SOUND );

	cg.wfaMenuActive = qtrue;
	cg.wfaMenuType = type;
	cg.wfaMenuScroll = 0;
}

void CG_WFAMenuClose( void ) {
	if ( cg.wfaMenuActive ) {
		trap_S_StartLocalSound( cgs.media.menuCloseSound, CHAN_LOCAL_SOUND );
	}
	cg.wfaMenuActive = qfalse;
	cg.wfaMenuType = WFAMENU_NONE;
	cg.wfaMenuScroll = 0;
}

//==========================================================================
// Console command handlers — open specific menus
//==========================================================================

void CG_ClassMenu_f( void ) {
	if ( cg.snap && cg.snap->ps.persistant[PERS_TEAM] == TEAM_SPECTATOR ) {
		CG_Printf( "You must pick a team before you can chose a class.\n" );
		return;
	}
	CG_WFAMenuOpen( WFAMENU_CLASS );
}

void CG_TeamMenu_f( void ) {
	CG_WFAMenuOpen( WFAMENU_TEAM );
}

void CG_RadioMenu_f( void ) {
	CG_WFAMenuOpen( WFAMENU_RADIO );
}

void CG_SpecialMenu_f( void ) {
	int classNum = cg.snap ? cg.snap->ps.stats[STAT_WFA_CLASS] : CLASS_NONE;
	if ( classNum <= CLASS_NONE || classNum >= CLASS_NUM_CLASSES ) {
		CG_Printf( "You need a class to use specials.\n" );
		return;
	}
	if ( !GetSpecialsForClass( classNum ) ) {
		CG_Printf( "Your class has no specials.\n" );
		return;
	}
	CG_WFAMenuOpen( WFAMENU_SPECIAL );
}

void CG_DisguiseMenu_f( void ) {
	int classNum = cg.snap ? cg.snap->ps.stats[STAT_WFA_CLASS] : CLASS_NONE;
	if ( classNum != CLASS_SPY ) {
		CG_Printf( "Only assassins can disguise themselves.\n" );
		return;
	}
	CG_WFAMenuOpen( WFAMENU_DISGUISE );
}

void CG_DrugMenu_f( void ) {
	int classNum = cg.snap ? cg.snap->ps.stats[STAT_WFA_CLASS] : CLASS_NONE;
	if ( classNum != CLASS_NURSE ) {
		CG_Printf( "Only Nurses can administer drugs.\n" );
		return;
	}
	CG_WFAMenuOpen( WFAMENU_DRUG );
}

void CG_OffenseMenu_f( void ) {
	CG_WFAMenuOpen( WFAMENU_OFFENSE );
}

void CG_DefenseMenu_f( void ) {
	CG_WFAMenuOpen( WFAMENU_DEFENSE );
}

void CG_ReportMenu_f( void ) {
	CG_WFAMenuOpen( WFAMENU_REPORT );
}

void CG_MedDepotMenu_f( void ) {
	CG_WFAMenuOpen( WFAMENU_MEDDEPOT );
}

//==========================================================================
// Drawing
//==========================================================================

#define MENU_X				16
#define MENU_Y				100
#define MENU_ITEM_HEIGHT	16
#define MENU_WIDTH			280
#define MENU_BG_COLOR		{ 0.0f, 0.0f, 0.0f, 0.7f }
#define MENU_BORDER_COLOR	{ 0.5f, 0.5f, 0.5f, 1.0f }
#define MENU_TEXT_COLOR		{ 1.0f, 1.0f, 1.0f, 1.0f }
#define MENU_HEADER_COLOR	{ 1.0f, 0.67f, 0.0f, 1.0f }
#define MENU_GREY_COLOR		{ 0.5f, 0.5f, 0.5f, 0.7f }

static const char *MenuTitle( void ) {
	switch ( cg.wfaMenuType ) {
		case WFAMENU_CLASS:    return "Class Menu";
		case WFAMENU_RADIO:    return "Radio Menu";
		case WFAMENU_OFFENSE:  return "Offense Comm";
		case WFAMENU_DEFENSE:  return "Defense Comm";
		case WFAMENU_REPORT:   return "Report Comm";
		case WFAMENU_DISGUISE: return "Disguise Menu";
		case WFAMENU_DRUG:     return "Injection Menu";
		case WFAMENU_MEDDEPOT: return "Med-Depot Menu";
		case WFAMENU_SPECIAL:  return "Specials Menu";
		case WFAMENU_MAPVOTE:  return "Map Vote";
		case WFAMENU_TEAM:     return "Team Menu";
		default:               return "Menu";
	}
}

// Draw a standard menu from a wfaMenuItem_t table
static void CG_DrawSimpleMenu( const wfaMenuItem_t *items, int count, const char *title ) {
	float	x, y, w, h;
	int		i;
	vec4_t	bgColor    = MENU_BG_COLOR;
	vec4_t	borderColor = MENU_BORDER_COLOR;
	vec4_t	textColor  = MENU_TEXT_COLOR;
	vec4_t	headerColor = MENU_HEADER_COLOR;

	x = MENU_X;
	y = MENU_Y;
	w = MENU_WIDTH;
	h = (count + 3) * MENU_ITEM_HEIGHT;

	CG_FillRect( x, y, w, h, bgColor );
	CG_DrawRect( x, y, w, h, 1, borderColor );

	CG_DrawStringExt( x + 8, y + 4, title, headerColor, qfalse, qtrue,
		SMALLCHAR_WIDTH, SMALLCHAR_HEIGHT, 0 );
	y += MENU_ITEM_HEIGHT + 4;
	CG_FillRect( x + 4, y, w - 8, 1, borderColor );
	y += 4;

	for ( i = 0; i < count; i++ ) {
		const char *label = items[i].label ? items[i].label : "???";
		CG_DrawStringExt( x + 8, y, va( "%d. %s", i + 1, label ),
			textColor, qfalse, qtrue,
			SMALLCHAR_WIDTH, SMALLCHAR_HEIGHT, 0 );
		y += MENU_ITEM_HEIGHT;
	}

	y += 4;
	CG_DrawStringExt( x + 8, y, "0. Exit Menu", textColor, qfalse, qtrue,
		SMALLCHAR_WIDTH, SMALLCHAR_HEIGHT, 0 );
	y += MENU_ITEM_HEIGHT + 2;
	CG_DrawStringExt( x + 8, y, "Press ENTER or 0 To Exit",
		borderColor, qfalse, qtrue,
		SMALLCHAR_WIDTH, SMALLCHAR_HEIGHT, 0 );
}

// Draw a radio menu from a wfaRadioItem_t table
static void CG_DrawRadioMenu( const wfaRadioItem_t *items, int count, const char *title ) {
	float	x, y, w, h;
	int		i;
	vec4_t	bgColor    = MENU_BG_COLOR;
	vec4_t	borderColor = MENU_BORDER_COLOR;
	vec4_t	textColor  = MENU_TEXT_COLOR;
	vec4_t	headerColor = MENU_HEADER_COLOR;

	x = MENU_X;
	y = MENU_Y;
	w = MENU_WIDTH;
	h = (count + 3) * MENU_ITEM_HEIGHT;

	CG_FillRect( x, y, w, h, bgColor );
	CG_DrawRect( x, y, w, h, 1, borderColor );

	CG_DrawStringExt( x + 8, y + 4, title, headerColor, qfalse, qtrue,
		SMALLCHAR_WIDTH, SMALLCHAR_HEIGHT, 0 );
	y += MENU_ITEM_HEIGHT + 4;
	CG_FillRect( x + 4, y, w - 8, 1, borderColor );
	y += 4;

	for ( i = 0; i < count; i++ ) {
		CG_DrawStringExt( x + 8, y, va( "%d. %s", i + 1, items[i].label ),
			textColor, qfalse, qtrue,
			SMALLCHAR_WIDTH, SMALLCHAR_HEIGHT, 0 );
		y += MENU_ITEM_HEIGHT;
	}

	y += 4;
	CG_DrawStringExt( x + 8, y, "0. Exit Menu", textColor, qfalse, qtrue,
		SMALLCHAR_WIDTH, SMALLCHAR_HEIGHT, 0 );
	y += MENU_ITEM_HEIGHT + 2;
	CG_DrawStringExt( x + 8, y, "Press ENTER or 0 To Exit",
		borderColor, qfalse, qtrue,
		SMALLCHAR_WIDTH, SMALLCHAR_HEIGHT, 0 );
}

void CG_DrawWFAMenu( void ) {
	if ( !cg.wfaMenuActive ) {
		return;
	}

	//--------------------------------------------------------------
	// Map vote menu — special drawing
	//--------------------------------------------------------------
	if ( cg.wfaMenuType == WFAMENU_MAPVOTE ) {
		int mapCount = cg.wfaMapVoteCount;
		int page = cg.wfaMenuScroll;
		int startIdx = page * 9;
		int endIdx = startIdx + 9;
		int shown, i;
		float x, y, w, h;
		vec4_t bgColor    = MENU_BG_COLOR;
		vec4_t borderColor = MENU_BORDER_COLOR;
		vec4_t textColor  = MENU_TEXT_COLOR;
		vec4_t headerColor = MENU_HEADER_COLOR;
		vec4_t voteColor = { 0.0f, 1.0f, 0.0f, 1.0f };

		if ( endIdx > mapCount ) endIdx = mapCount;
		if ( endIdx > 26 ) endIdx = 26;
		shown = endIdx - startIdx;
		if ( shown < 0 ) shown = 0;

		x = MENU_X;
		y = MENU_Y;
		w = 320;
		h = (shown + 4) * MENU_ITEM_HEIGHT;

		CG_FillRect( x, y, w, h, bgColor );
		CG_DrawRect( x, y, w, h, 1, borderColor );

		CG_DrawStringExt( x + 8, y + 4, va("Map Vote (page %d/%d)", page + 1, (mapCount + 8) / 9),
			headerColor, qfalse, qtrue, SMALLCHAR_WIDTH, SMALLCHAR_HEIGHT, 0 );
		y += MENU_ITEM_HEIGHT + 4;
		CG_FillRect( x + 4, y, w - 8, 1, borderColor );
		y += 4;

		for ( i = startIdx; i < endIdx; i++ ) {
			const char *name = cg.wfaMapNames[i];
			int votes = cg.wfaMapVotes[i];
			if ( !name[0] || !Q_stricmp( name, "NONE" ) ) {
				CG_DrawStringExt( x + 8, y, va("%d. NONE", i - startIdx + 1),
					borderColor, qfalse, qtrue, SMALLCHAR_WIDTH, SMALLCHAR_HEIGHT, 0 );
			} else {
				CG_DrawStringExt( x + 8, y, va("%d. %-20s", i - startIdx + 1, name),
					textColor, qfalse, qtrue, SMALLCHAR_WIDTH, SMALLCHAR_HEIGHT, 0 );
				if ( votes > 0 ) {
					CG_DrawStringExt( x + 220, y, va("[%d]", votes),
						voteColor, qfalse, qtrue, SMALLCHAR_WIDTH, SMALLCHAR_HEIGHT, 0 );
				}
			}
			y += MENU_ITEM_HEIGHT;
		}

		y += 4;
		if ( page > 0 || endIdx < mapCount ) {
			CG_DrawStringExt( x + 8, y, "[-] Prev  [=] Next  [0] Exit",
				borderColor, qfalse, qtrue, SMALLCHAR_WIDTH, SMALLCHAR_HEIGHT, 0 );
		} else {
			CG_DrawStringExt( x + 8, y, "0. Exit",
				textColor, qfalse, qtrue, SMALLCHAR_WIDTH, SMALLCHAR_HEIGHT, 0 );
		}
		return;
	}

	//--------------------------------------------------------------
	// Team menu — dynamic labels with team counts
	//--------------------------------------------------------------
	if ( cg.wfaMenuType == WFAMENU_TEAM ) {
		int redCount = 0, blueCount = 0, i;
		float x, y, w, h;
		vec4_t bgColor    = MENU_BG_COLOR;
		vec4_t borderColor = MENU_BORDER_COLOR;
		vec4_t textColor  = MENU_TEXT_COLOR;
		vec4_t headerColor = MENU_HEADER_COLOR;
		vec4_t redColor   = { 1.0f, 0.2f, 0.2f, 1.0f };
		vec4_t blueColor  = { 0.2f, 0.2f, 1.0f, 1.0f };

		// count team members from clientinfo
		for ( i = 0; i < cgs.maxclients; i++ ) {
			if ( cgs.clientinfo[i].infoValid ) {
				if ( cgs.clientinfo[i].team == TEAM_RED ) redCount++;
				else if ( cgs.clientinfo[i].team == TEAM_BLUE ) blueCount++;
			}
		}

		x = MENU_X;
		y = MENU_Y;
		w = MENU_WIDTH;
		h = 7 * MENU_ITEM_HEIGHT;

		CG_FillRect( x, y, w, h, bgColor );
		CG_DrawRect( x, y, w, h, 1, borderColor );

		CG_DrawStringExt( x + 8, y + 4, "Team Menu", headerColor, qfalse, qtrue,
			SMALLCHAR_WIDTH, SMALLCHAR_HEIGHT, 0 );
		y += MENU_ITEM_HEIGHT + 4;
		CG_FillRect( x + 4, y, w - 8, 1, borderColor );
		y += 4;

		CG_DrawStringExt( x + 8, y, va("1. Team Red [%d]", redCount),
			redColor, qfalse, qtrue, SMALLCHAR_WIDTH, SMALLCHAR_HEIGHT, 0 );
		y += MENU_ITEM_HEIGHT;
		CG_DrawStringExt( x + 8, y, va("2. Team Blue [%d]", blueCount),
			blueColor, qfalse, qtrue, SMALLCHAR_WIDTH, SMALLCHAR_HEIGHT, 0 );
		y += MENU_ITEM_HEIGHT;
		CG_DrawStringExt( x + 8, y, "3. AUTOSELECT TEAM",
			textColor, qfalse, qtrue, SMALLCHAR_WIDTH, SMALLCHAR_HEIGHT, 0 );
		y += MENU_ITEM_HEIGHT;
		CG_DrawStringExt( x + 8, y, "4. Team Spectator",
			textColor, qfalse, qtrue, SMALLCHAR_WIDTH, SMALLCHAR_HEIGHT, 0 );
		y += MENU_ITEM_HEIGHT + 4;
		CG_DrawStringExt( x + 8, y, "0. Exit Menu",
			textColor, qfalse, qtrue, SMALLCHAR_WIDTH, SMALLCHAR_HEIGHT, 0 );
		return;
	}

	//--------------------------------------------------------------
	// Class menu — dynamic labels with class counts
	//--------------------------------------------------------------
	if ( cg.wfaMenuType == WFAMENU_CLASS ) {
		int i;
		float x, y, w, h;
		vec4_t bgColor    = MENU_BG_COLOR;
		vec4_t borderColor = MENU_BORDER_COLOR;
		vec4_t textColor  = MENU_TEXT_COLOR;
		vec4_t headerColor = MENU_HEADER_COLOR;
		vec4_t greyColor  = MENU_GREY_COLOR;
		int myTeam = cg.snap ? cg.snap->ps.persistant[PERS_TEAM] : TEAM_SPECTATOR;
		int classCounts[CLASS_NUM_CLASSES];

		// count classes on our team from clientinfo
		memset( classCounts, 0, sizeof(classCounts) );
		for ( i = 0; i < cgs.maxclients; i++ ) {
			if ( cgs.clientinfo[i].infoValid && cgs.clientinfo[i].team == myTeam ) {
				int cls = cgs.clientinfo[i].wfaClass;
				if ( cls > CLASS_NONE && cls < CLASS_NUM_CLASSES )
					classCounts[cls]++;
			}
		}

		x = MENU_X;
		y = MENU_Y;
		w = MENU_WIDTH;
		h = (9 + 3) * MENU_ITEM_HEIGHT;

		CG_FillRect( x, y, w, h, bgColor );
		CG_DrawRect( x, y, w, h, 1, borderColor );

		CG_DrawStringExt( x + 8, y + 4, "Class Menu", headerColor, qfalse, qtrue,
			SMALLCHAR_WIDTH, SMALLCHAR_HEIGHT, 0 );
		y += MENU_ITEM_HEIGHT + 4;
		CG_FillRect( x + 4, y, w - 8, 1, borderColor );
		y += 4;

		for ( i = 0; i < 9; i++ ) {
			int classIdx = i + 1;  // CLASS_RECON=1 through CLASS_NURSE=9
			int count = classCounts[classIdx];
			// TODO: when class limits are synced, show [count/limit] and grey out full classes
			if ( count > 0 ) {
				CG_DrawStringExt( x + 8, y, va("%d. %s [%d]", i + 1, classNames[i], count),
					textColor, qfalse, qtrue, SMALLCHAR_WIDTH, SMALLCHAR_HEIGHT, 0 );
			} else {
				CG_DrawStringExt( x + 8, y, va("%d. %s", i + 1, classNames[i]),
					textColor, qfalse, qtrue, SMALLCHAR_WIDTH, SMALLCHAR_HEIGHT, 0 );
			}
			y += MENU_ITEM_HEIGHT;
		}

		y += 4;
		CG_DrawStringExt( x + 8, y, "0. Exit Menu", textColor, qfalse, qtrue,
			SMALLCHAR_WIDTH, SMALLCHAR_HEIGHT, 0 );
		y += MENU_ITEM_HEIGHT + 2;
		CG_DrawStringExt( x + 8, y, "Press ENTER or 0 To Exit",
			borderColor, qfalse, qtrue, SMALLCHAR_WIDTH, SMALLCHAR_HEIGHT, 0 );
		return;
	}

	//--------------------------------------------------------------
	// Radio sub-menus (offense, defense, report) — use radio items
	//--------------------------------------------------------------
	if ( cg.wfaMenuType == WFAMENU_OFFENSE ) {
		CG_DrawRadioMenu( offenseRadioItems, CG_CountRadioItems(offenseRadioItems), MenuTitle() );
		return;
	}
	if ( cg.wfaMenuType == WFAMENU_DEFENSE ) {
		CG_DrawRadioMenu( defenseRadioItems, CG_CountRadioItems(defenseRadioItems), MenuTitle() );
		return;
	}
	if ( cg.wfaMenuType == WFAMENU_REPORT ) {
		CG_DrawRadioMenu( reportRadioItems, CG_CountRadioItems(reportRadioItems), MenuTitle() );
		return;
	}

	//--------------------------------------------------------------
	// All other menus — standard item tables
	//--------------------------------------------------------------
	{
		const wfaMenuItem_t *items = NULL;
		int count;

		switch ( cg.wfaMenuType ) {
			case WFAMENU_RADIO:    items = radioMenuItems; break;
			case WFAMENU_DISGUISE: items = disguiseMenuItems; break;
			case WFAMENU_DRUG:     items = drugMenuItems; break;
			case WFAMENU_MEDDEPOT: items = medDepotMenuItems; break;
			case WFAMENU_SPECIAL: {
				int classNum = cg.snap ? cg.snap->ps.stats[STAT_WFA_CLASS] : CLASS_NONE;
				items = GetSpecialsForClass( classNum );
				break;
			}
			default:
				CG_WFAMenuClose();
				return;
		}

		if ( !items ) {
			CG_WFAMenuClose();
			return;
		}
		count = CG_CountMenuItems( items );
		if ( count == 0 ) {
			CG_WFAMenuClose();
			return;
		}

		CG_DrawSimpleMenu( items, count, MenuTitle() );
	}
}

//==========================================================================
// Send a radio command with proper team sound directory
//==========================================================================
static void CG_SendRadioCommand( const wfaRadioItem_t *item ) {
	const char *teamDir = CG_RadioTeamDir();
	const char *className = CG_RadioClassName();
	char cmd[256];

	if ( item->argCount == 2 ) {
		Com_sprintf( cmd, sizeof(cmd), item->fmt, teamDir, className );
	} else {
		Com_sprintf( cmd, sizeof(cmd), item->fmt, teamDir );
	}

	trap_SendClientCommand( cmd );
}

//==========================================================================
// Key handling
//==========================================================================

qboolean CG_WFAMenuKey( int key ) {
	int		selection;

	if ( !cg.wfaMenuActive ) {
		return qfalse;
	}

	// Map vote menu keys
	if ( cg.wfaMenuType == WFAMENU_MAPVOTE ) {
		if ( key == K_ESCAPE || key == '0' || key == K_ENTER || key == K_KP_ENTER ) {
			CG_WFAMenuClose();
			cg.wfaMapVoteMenuActive = qfalse;
			return qtrue;
		}
		if ( key == '-' || key == K_MWHEELDOWN ) {
			if ( cg.wfaMenuScroll > 0 ) cg.wfaMenuScroll--;
			return qtrue;
		}
		if ( key == '=' || key == K_MWHEELUP ) {
			int maxPage = (cg.wfaMapVoteCount + 8) / 9 - 1;
			if ( maxPage < 0 ) maxPage = 0;
			if ( cg.wfaMenuScroll < maxPage ) cg.wfaMenuScroll++;
			return qtrue;
		}
		if ( key >= '1' && key <= '9' ) {
			int slot = cg.wfaMenuScroll * 9 + (key - '1');
			if ( slot < cg.wfaMapVoteCount && slot < 26 ) {
				trap_SendClientCommand( va("mvote %d", slot + 1) );
			}
			return qtrue;
		}
		return qtrue;
	}

	// ESC or 0 or ENTER closes menu
	if ( key == K_ESCAPE || key == '0' || key == K_ENTER || key == K_KP_ENTER ) {
		CG_WFAMenuClose();
		return qtrue;
	}

	// backspace also closes
	if ( key == K_BACKSPACE ) {
		CG_WFAMenuClose();
		return qtrue;
	}

	// number keys 1-9
	if ( key >= '1' && key <= '9' ) {
		selection = key - '1';

		// play select sound
		trap_S_StartLocalSound( cgs.media.menuSelectSound, CHAN_LOCAL_SOUND );

		//----------------------------------------------------------
		// Team menu
		//----------------------------------------------------------
		if ( cg.wfaMenuType == WFAMENU_TEAM ) {
			switch ( selection ) {
				case 0: trap_SendClientCommand( "team red" ); break;
				case 1: trap_SendClientCommand( "team blue" ); break;
				case 2: {
					// Auto-select: pick the team with fewer players
					int redCount = 0, blueCount = 0, i;
					for ( i = 0; i < cgs.maxclients; i++ ) {
						if ( cgs.clientinfo[i].infoValid ) {
							if ( cgs.clientinfo[i].team == TEAM_RED ) redCount++;
							else if ( cgs.clientinfo[i].team == TEAM_BLUE ) blueCount++;
						}
					}
					if ( redCount <= blueCount )
						trap_SendClientCommand( "team red" );
					else
						trap_SendClientCommand( "team blue" );
					break;
				}
				case 3: trap_SendClientCommand( "team spectator" ); break;
				default: return qtrue;
			}
			CG_WFAMenuClose();
			return qtrue;
		}

		//----------------------------------------------------------
		// Class menu
		//----------------------------------------------------------
		if ( cg.wfaMenuType == WFAMENU_CLASS ) {
			if ( selection >= 0 && selection < 9 ) {
				trap_SendClientCommand( classCommands[selection] );
				CG_WFAMenuClose();
			}
			return qtrue;
		}

		//----------------------------------------------------------
		// Radio sub-menus
		//----------------------------------------------------------
		if ( cg.wfaMenuType == WFAMENU_OFFENSE ) {
			int count = CG_CountRadioItems( offenseRadioItems );
			if ( selection < count ) {
				CG_SendRadioCommand( &offenseRadioItems[selection] );
				CG_WFAMenuClose();
			}
			return qtrue;
		}
		if ( cg.wfaMenuType == WFAMENU_DEFENSE ) {
			int count = CG_CountRadioItems( defenseRadioItems );
			if ( selection < count ) {
				CG_SendRadioCommand( &defenseRadioItems[selection] );
				CG_WFAMenuClose();
			}
			return qtrue;
		}
		if ( cg.wfaMenuType == WFAMENU_REPORT ) {
			int count = CG_CountRadioItems( reportRadioItems );
			if ( selection < count ) {
				CG_SendRadioCommand( &reportRadioItems[selection] );
				CG_WFAMenuClose();
			}
			return qtrue;
		}

		//----------------------------------------------------------
		// Radio top-level menu (submenu routing)
		//----------------------------------------------------------
		if ( cg.wfaMenuType == WFAMENU_RADIO ) {
			if ( selection == 0 ) CG_WFAMenuOpen( WFAMENU_OFFENSE );
			else if ( selection == 1 ) CG_WFAMenuOpen( WFAMENU_DEFENSE );
			else if ( selection == 2 ) CG_WFAMenuOpen( WFAMENU_REPORT );
			return qtrue;
		}

		//----------------------------------------------------------
		// All other menus — standard item tables
		//----------------------------------------------------------
		{
			const wfaMenuItem_t *items = NULL;
			int count;

			switch ( cg.wfaMenuType ) {
				case WFAMENU_DISGUISE: items = disguiseMenuItems; break;
				case WFAMENU_DRUG:     items = drugMenuItems; break;
				case WFAMENU_MEDDEPOT: items = medDepotMenuItems; break;
				case WFAMENU_SPECIAL: {
					int classNum = cg.snap ? cg.snap->ps.stats[STAT_WFA_CLASS] : CLASS_NONE;
					items = GetSpecialsForClass( classNum );
					break;
				}
				default:
					CG_WFAMenuClose();
					return qtrue;
			}

			if ( !items ) {
				CG_WFAMenuClose();
				return qtrue;
			}

			count = CG_CountMenuItems( items );
			if ( selection >= count ) {
				return qtrue;
			}

			// check if command opens a submenu
			if ( Q_stricmp( items[selection].command, "disguisemenu" ) == 0 ) {
				CG_WFAMenuOpen( WFAMENU_DISGUISE );
			} else if ( Q_stricmp( items[selection].command, "drugmenu" ) == 0 ) {
				CG_WFAMenuOpen( WFAMENU_DRUG );
			} else if ( Q_stricmp( items[selection].command, "meddepot" ) == 0 ) {
				CG_WFAMenuOpen( WFAMENU_MEDDEPOT );
			} else {
				trap_SendClientCommand( items[selection].command );
				CG_WFAMenuClose();
			}

			return qtrue;
		}
	}

	// eat all other keys when menu is open
	return qtrue;
}
