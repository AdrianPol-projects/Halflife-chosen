/*
Online.cpp -- Half-Life Chosen: the ONLINE page (lobbies through the relay server)
MIT license (see game/cl_dll/chosen/LICENSE).

The lobby logic lives in the client library (game/cl_dll/chosen/online.cpp) behind its console
commands (online_host, online_join, online_list, online_leave). This page only runs those commands
and shows what the client library reports in two cvars: online_state (the last message) and
online_lobbies (the last list: name, host, players, max, playing, locked; a line each, fields
separated by tabs).
*/

#include "Framework.h"
#include "Action.h"
#include "Field.h"
#include "PicButton.h"
#include "Table.h"
#include "SpinControl.h"
#include "utlvector.h"
#include "StringArrayModel.h"

#define ART_BANNER "gfx/shell/head_multi"

namespace
{

struct lobby_t
{
	char name[32];
	char host[32];
	char players[16];
	char status[32];
};

// what a field may pass on inside a quoted console command
void CleanForCommand( char *out, size_t size, const char *in )
{
	size_t n = 0;
	for( ; *in && n + 1 < size; in++ )
		if( (unsigned char)*in >= 32 && *in != '"' && *in != ';' )
			out[n++] = *in;
	out[n] = 0;
}

void Field( const char *&p, char *out, size_t size )
{
	size_t n = 0;
	while( *p && *p != '\t' && *p != '\n' )
	{
		if( n + 1 < size ) out[n++] = *p;
		p++;
	}
	out[n] = 0;
	if( *p == '\t' ) p++;
}

class CMenuLobbyModel : public CMenuBaseModel, public CUtlVector<lobby_t>
{
public:
	void Update() override
	{
		const char *all = EngFuncs::GetCvarString( "online_lobbies" );
		if( !all ) all = "";
		if( !strcmp( all, last.String() ))
			return;
		last = all;
		RemoveAll();
		for( const char *p = all; *p; )
		{
			lobby_t l;
			char cur[8], max[8], playing[4], locked[4];
			Field( p, l.name, sizeof( l.name ));
			Field( p, l.host, sizeof( l.host ));
			Field( p, cur, sizeof( cur ));
			Field( p, max, sizeof( max ));
			Field( p, playing, sizeof( playing ));
			Field( p, locked, sizeof( locked ));
			while( *p && *p != '\n' ) p++;
			if( *p == '\n' ) p++;
			if( !l.name[0] ) continue;
			snprintf( l.players, sizeof( l.players ), "%s/%s", cur, max );
			snprintf( l.status, sizeof( l.status ), "%s%s", playing[0] == '1' ? L( "playing" ) : L( "waiting" ),
				locked[0] == '1' ? L( ", password" ) : "" );
			AddToTail( l );
		}
		changed = true;
	}
	int GetColumns() const override { return 4; }
	int GetRows() const override { return Count(); }
	const char *GetCellText( int line, int column ) override
	{
		switch( column )
		{
		case 0: return Element( line ).name;
		case 1: return Element( line ).host;
		case 2: return Element( line ).players;
		case 3: return Element( line ).status;
		}
		return NULL;
	}
	void OnActivateEntry( int line ) override;

	CUtlString last;
	bool changed = false;
};

} // namespace

class CMenuOnline : public CMenuFramework
{
public:
	CMenuOnline() : CMenuFramework( "CMenuOnline" ) { }

	void Show() override
	{
		CMenuFramework::Show();
		server.UpdateCvar( true );
		Refresh();
	}

	void Draw() override
	{
		lobbiesModel.Update();
		if( lobbiesModel.changed )
		{
			lobbiesModel.changed = false;
			lobbies.SetCurrentIndex( 0 );
		}
		Q_strncpy( stateText, EngFuncs::GetCvarString( "online_state" ), sizeof( stateText ));
		CMenuFramework::Draw();
	}

	void Refresh()
	{
		server.WriteCvar();
		EngFuncs::ClientCmd( false, "online_list\n" );
	}

	void SetPassword()
	{
		char pw[64];
		CleanForCommand( pw, sizeof( pw ), password.GetBuffer());
		EngFuncs::CvarSetString( "online_password", pw );
		server.WriteCvar();
	}

	void Host()
	{
		char name[64], map[64];
		CleanForCommand( name, sizeof( name ), lobbyName.GetBuffer());
		CleanForCommand( map, sizeof( map ), mapName.GetBuffer());
		if( !name[0] )
			Q_strncpy( name, EngFuncs::GetCvarString( "name" ), sizeof( name ));
		if( !map[0] || !EngFuncs::IsMapValid( map ))
		{
			UI_ShowMessageBox( L( "That map isn't in your game folder." ));
			return;
		}
		int players = atoi( maxPlayers.GetBuffer());
		int bots = atoi( botCount.GetBuffer());
		players = bound( 2, players, MAX_CLIENTS );
		bots = bound( 0, bots, MAX_CLIENTS - players );
		SetPassword();
		EngFuncs::CvarSetValue( "online_match", match.GetCurrentValue());
		EngFuncs::CvarSetValue( "online_mutator", mutator.GetCurrentValue());
		if( EngFuncs::GetCvarFloat( "host_serverstate" ))
			EngFuncs::HostEndGame( "starting new server" );
		EngFuncs::ClientCmdF( false, "online_host \"%s\" \"%s\" %d %d\n", name, map, players, bots );
	}

	void Join( int line )
	{
		if( !lobbiesModel.IsValidIndex( line ))
			return;
		SetPassword();
		EngFuncs::ClientCmdF( false, "online_join \"%s\"\n", lobbiesModel[line].name );
	}

	void JoinSelected() { Join( lobbies.GetCurrentIndex()); }
	void Leave() { EngFuncs::ClientCmd( false, "online_leave\n" ); }

	// who may join the host's running game (online_join_policy); a waiting player is let in here
	void PolicyChanged()
	{
		static const char *const policies[] = { "open", "ask", "closed" };
		EngFuncs::CvarSetString( "online_join_policy", policies[bound( 0, (int)policy.GetCurrentValue(), 2 )] );
	}
	void Allow() { EngFuncs::ClientCmd( false, "online_allow\n" ); }
	void Deny() { EngFuncs::ClientCmd( false, "online_deny\n" ); }

	CMenuField server, lobbyName, mapName, maxPlayers, botCount, password;
	CMenuSpinControl match, mutator, policy;
	CMenuTable lobbies;
	CMenuLobbyModel lobbiesModel;
	CMenuAction state;
	char stateText[256] = "";

private:
	void _Init() override;
	void _VidInit() override;
};

static CMenuOnline *s_pOnline;

void CMenuLobbyModel::OnActivateEntry( int line )
{
	if( s_pOnline ) s_pOnline->Join( line );
}

void CMenuOnline::_Init( void )
{
	s_pOnline = this;
	banner.SetPicture( ART_BANNER );
	AddItem( banner );

	// no button pictures for these in Half-Life's art: a path that doesn't exist draws the text
	AddButton( L( "Host lobby" ), L( "Open a lobby on the server and start the map; friends join it from here" ),
		"gfx/shell/btn_chosen_host", VoidCb( &CMenuOnline::Host ));
	AddButton( L( "Join lobby" ), L( "Join the lobby selected in the list" ), "gfx/shell/btn_chosen_join",
		VoidCb( &CMenuOnline::JoinSelected ));
	AddButton( L( "Refresh" ), L( "Ask the server for its lobbies" ), PC_REFRESH, VoidCb( &CMenuOnline::Refresh ));
	AddButton( L( "Leave lobby" ), L( "Leave the lobby you are in" ), "gfx/shell/btn_chosen_leave",
		VoidCb( &CMenuOnline::Leave ));
	AddButton( L( "Let in" ), L( "Your lobby: let in the player who asked to join (Join during game: I let them in)" ),
		"gfx/shell/btn_chosen_allow", VoidCb( &CMenuOnline::Allow ));
	AddButton( L( "Turn away" ), L( "Your lobby: the player who asked to join stays out" ), "gfx/shell/btn_chosen_deny",
		VoidCb( &CMenuOnline::Deny ));
	AddButton( L( "Done" ), L( "Go back to the Multiplayer menu" ), PC_DONE, VoidCb( &CMenuOnline::Hide ));

	server.szName = L( "Server (empty: the public one)" );
	server.iMaxLength = 63;
	server.LinkCvar( "online_server" );

	lobbyName.szName = L( "Lobby name" );
	lobbyName.iMaxLength = 24;
	lobbyName.SetBuffer( EngFuncs::GetCvarString( "name" ));

	mapName.szName = L( "GameUI_Map" );
	mapName.iMaxLength = 31;
	mapName.SetBuffer( "crossfire" );

	maxPlayers.szName = L( "GameUI_MaxPlayers" );
	maxPlayers.iMaxLength = 2;
	maxPlayers.bNumbersOnly = true;
	maxPlayers.SetBuffer( "8" );

	botCount.szName = L( "Bots" );
	botCount.iMaxLength = 2;
	botCount.bNumbersOnly = true;
	botCount.SetBuffer( "0" );

	password.szName = L( "GameUI_Password" );
	password.iMaxLength = 16;
	password.bHideInput = true;

	lobbies.SetCharSize( QM_SMALLFONT );
	lobbies.SetupColumn( 0, L( "Lobby" ), 0.35f );
	lobbies.SetupColumn( 1, L( "Host" ), 0.25f );
	lobbies.SetupColumn( 2, L( "Players" ), 0.15f );
	lobbies.SetupColumn( 3, L( "Status" ), 0.25f );
	lobbies.SetModel( &lobbiesModel );

	state.szName = stateText;
	state.iFlags |= QMF_INACTIVE;
	state.SetCharSize( QM_SMALLFONT );

	AddItem( lobbyName );
	AddItem( mapName );
	AddItem( maxPlayers );
	AddItem( botCount );
	AddItem( password );
	AddItem( server );
	static const char *matchStr[] = { L( "Deathmatch" ), L( "Gun Game" ), L( "Last Man Standing" ), L( "Juggernaut" ) };
	static CStringArrayModel matchModel( matchStr, V_ARRAYSIZE( matchStr ));
	match.szName = L( "Match" );
	match.Setup( &matchModel );
	match.SetCharSize( QM_SMALLFONT );
	match.SetCurrentValue( bound( 0, (int)EngFuncs::GetCvarFloat( "online_match" ), 3 ));
	static const char *mutatorStr[] = { L( "None" ), L( "Low gravity" ), L( "Vampire" ), L( "One-hit kills" ) };
	static CStringArrayModel mutatorModel( mutatorStr, V_ARRAYSIZE( mutatorStr ));
	mutator.szName = L( "Mutator" );
	mutator.Setup( &mutatorModel );
	mutator.SetCharSize( QM_SMALLFONT );
	mutator.SetCurrentValue( bound( 0, (int)EngFuncs::GetCvarFloat( "online_mutator" ), 3 ));
	static const char *policyStr[] = { L( "Join during game: anybody" ), L( "Join during game: I let them in" ), L( "Join during game: locked" ) };
	static CStringArrayModel policyModel( policyStr, V_ARRAYSIZE( policyStr ));
	policy.szName = L( "Players joining the running game" );
	policy.Setup( &policyModel );
	policy.SetCharSize( QM_SMALLFONT );
	{
		const char *p = EngFuncs::GetCvarString( "online_join_policy" );
		policy.SetCurrentValue( !strcmp( p, "ask" ) ? 1 : !strcmp( p, "closed" ) ? 2 : 0 );
	}
	policy.onChanged = VoidCb( &CMenuOnline::PolicyChanged );
	AddItem( match );
	AddItem( mutator );
	AddItem( policy );
	AddItem( lobbies );
	AddItem( state );
}

void CMenuOnline::_VidInit()
{
	lobbyName.SetRect( 350, 230, 205, 32 );
	mapName.SetRect( 350, 300, 205, 32 );
	maxPlayers.SetRect( 350, 370, 95, 32 );
	botCount.SetRect( 460, 370, 95, 32 );
	password.SetRect( 350, 440, 205, 32 );
	server.SetRect( 350, 510, 205, 32 );
	match.SetRect( 350, 580, 205, 32 );
	mutator.SetRect( 350, 650, 205, 32 );
	policy.SetRect( 350, 720, 205, 32 );
	lobbies.SetRect( 590, 230, -20, 400 );
	state.SetRect( 590, 650, -20, 32 );
}

ADD_MENU( menu_online, CMenuOnline, UI_Online_Menu );
