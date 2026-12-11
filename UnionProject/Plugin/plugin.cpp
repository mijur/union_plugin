// LaresDialogFix - plugin Union 1.0m dla Gothic II: Noc Kruka (2.6, wersja Steam / PL)
//
// Naprawia znikajace / blokujace sie dialogi Laresa zwiazane z prowadzeniem
// bohatera (farma Onara, ornament Vatrasa -> portal, gesty las na wschodzie).
//
// Plugin NIE podmienia skryptow (Gothic.dat) - przechwytuje w silniku dwie funkcje:
//   oCInfo::InfoConditions()  - wybrane warunki dialogow Laresa liczone sa w C++,
//   oCInfo::Info()            - poprawka listy wyborow w "Dobra, chodzmy."
// Dzieki temu dziala od razu na istniejacych zapisach gry: korzysta wylacznie
// ze zmiennych, ktore juz sa w zapisie, a przy wczytaniu naprawia ich
// niespojne stany (zablokowane etapy prowadzenia).

#include "plugin.h"
#include "UnionAfx.h"
#include <string.h>
#include <math.h>

extern cppimport UnionCore::TSaveLoadGameInfo UnionCore::SaveLoadGameInfo;

using namespace Common;
using namespace UnionCore;
using namespace Vdfs32;

namespace LaresFix {

  // ---------------------------------------------------------------------------
  //  Stale ze skryptow
  // ---------------------------------------------------------------------------
  static const int SCR_FALSE   = 0;
  static const int SCR_TRUE    = 1;
  static const int LOG_RUNNING = 1;
  static const int LOG_SUCCESS = 2;

  // Promien (cm), w ktorym uznajemy, ze Lares "doszedl" do punktu docelowego.
  // Oryginalne skrypty wymagaly, aby Npc_GetNearestWP(self) zwrocil DOKLADNIE
  // dany waypoint - wystarczylo, ze Lares zatrzymal sie kawalek obok (np. przepychajac
  // sie z potworem lub innym NPC), i dialog nigdy sie nie pojawial.
  static const float ARRIVE_RADIUS = 700.0f;

  static bool g_enabled  = false; // czy skrypty pasuja do oryginalnego G2NK
  static bool g_checked  = false;

  // ---------------------------------------------------------------------------
  //  Dostep do skryptow
  // ---------------------------------------------------------------------------
  static bool NameIs( const zSTRING& a, const char* b ) {
    const char* raw = a.ToChar();
    return raw && b && _stricmp( raw, b ) == 0;
  }

  static zCPar_Symbol* Sym( const char* name ) {
    if( !parser )
      return Null;
    return parser->GetSymbol( zSTRING( name ) );
  }

  static int GetInt( const char* name ) {
    zCPar_Symbol* sym = Sym( name );
    if( !sym )
      return 0;
    int value = 0;
    sym->GetValue( value, 0 );
    return value;
  }

  static void SetInt( const char* name, int value ) {
    zCPar_Symbol* sym = Sym( name );
    if( sym )
      sym->SetValue( value, 0 );
  }

  static oCNpc* GetNpcFromSymbol( const char* name ) {
    zCPar_Symbol* sym = Sym( name );
    if( !sym )
      return Null;
    return (oCNpc*)sym->GetInstanceAdr();
  }

  static oCNpc* GetLares() {
    oCNpc* npc = GetNpcFromSymbol( "VLK_449_LARES" );
    if( npc && parser && npc->instanz == parser->GetIndex( zSTRING( "VLK_449_LARES" ) ) )
      return npc;
    return Null;
  }

  // Odpowiednik Npc_IsDead() (NULL traktujemy jak martwego - tak jak skrypty)
  static bool NpcIsDead( oCNpc* npc ) {
    if( !npc )
      return true;
    return npc->attribute[NPC_ATR_HITPOINTS] <= 0;
  }

  // Odpowiednik Npc_GetDistToWP()
  static float DistToWP( oCNpc* npc, const char* wpName ) {
    if( !npc || !ogame )
      return 1.0e9f;
    oCWorld* world = ogame->GetGameWorld();
    if( !world || !world->wayNet )
      return 1.0e9f;
    zCWaypoint* wp = world->wayNet->GetWaypoint( zSTRING( wpName ) );
    if( !wp )
      return 1.0e9f;
    zVEC3 a = npc->GetPositionWorld();
    zVEC3 b = wp->GetPositionWorld();
    float dx = a.n[0] - b.n[0];
    float dy = a.n[1] - b.n[1];
    float dz = a.n[2] - b.n[2];
    return sqrt( dx * dx + dy * dy + dz * dz );
  }

  static bool IsNear( oCNpc* npc, const char* wpName ) {
    return DistToWP( npc, wpName ) < ARRIVE_RADIUS;
  }

  static bool NpcIsInState( oCNpc* npc, const char* stateFunc ) {
    if( !npc || !parser )
      return false;
    int index = parser->GetIndex( zSTRING( stateFunc ) );
    if( index < 0 )
      return false;
    return npc->state.IsInState( index ) != 0;
  }

  static oCInfo* FindInfo( const char* name ) {
    if( !ogame )
      return Null;
    oCInfoManager* man = ogame->GetInfoManager();
    if( !man )
      return Null;
    for( zCListSort<oCInfo>* node = man->infoList.next; node; node = node->next ) {
      oCInfo* info = node->data;
      if( info && NameIs( info->name, name ) )
        return info;
    }
    return Null;
  }

  // Zmienne skryptowe uzywane przez Laresa
  static int ZuOnar()       { return GetInt( "LARESGUIDE_ZUONAR" ); }
  static int ZumPortal()    { return GetInt( "LARESGUIDE_ZUMPORTAL" ); }
  static int Forest()       { return GetInt( "LARESGUIDE_ORNAMENTFOREST" ); }
  static int WayToOnar()    { return GetInt( "LARES_WAYTOONAR" ); }
  static int Ornament2Sat() { return GetInt( "MIS_ADDON_LARES_ORNAMENT2SATURAS" ); }
  static int HelpForest()   { return GetInt( "RANGERHELP_ORNAMENTFOREST" ); }
  static int Angekommen()   { return GetInt( "LARES_ANGEKOMMEN" ); }
  static int SwitchedForest() { return GetInt( "ORNAMENT_SWITCHED_FOREST" ); }

  static bool PortalGuideActive() { int v = ZumPortal(); return v > 0 && v < 8; }
  static bool ForestGuideActive() { int v = Forest();    return v == 1 || v == 2; }
  static bool OnarGuideActive()   { return ZuOnar() == SCR_TRUE; }

  // Czy wyprawa do lasu moze byc (ponownie) zaproponowana:
  // 0 = nigdy nie zaczeta, 3 = zakonczona - ale jesli ornament w lesie nadal
  // nie zostal przestawiony, to znaczy, ze gracz odeslal Laresa ("Nie. Mozesz
  // juz sobie isc.") i w oryginale tracil te opcje na zawsze.
  static bool ForestTripAvailable() {
    int f = Forest();
    return HelpForest() == SCR_TRUE && SwitchedForest() == SCR_FALSE && ( f == 0 || f == 3 );
  }

  static bool OnarTripAvailable() {
    return WayToOnar() == SCR_TRUE && ZuOnar() != LOG_SUCCESS;
  }

  static bool PortalTripAvailable() {
    return Ornament2Sat() == LOG_RUNNING && Angekommen() == SCR_FALSE && ZumPortal() != 8;
  }

  // ---------------------------------------------------------------------------
  //  Weryfikacja, czy skrypty to oryginalne G2NK (a nie mod / nieoficjalna latka)
  // ---------------------------------------------------------------------------
  static void CheckScripts() {
    if( g_checked )
      return;
    g_checked = true;
    g_enabled = false;

    if( !parser )
      return;

    const char* required[] = {
      "VLK_449_LARES",
      "DIA_LARES_GONOW", "DIA_LARES_GUIDE",
      "DIA_ADDON_LARES_GOFORESTPRE", "DIA_ADDON_LARES_GOFOREST",
      "DIA_ADDON_LARES_ARRIVEDPORTAL",
      "LARESGUIDE_ZUONAR", "LARESGUIDE_ZUMPORTAL", "LARESGUIDE_ORNAMENTFOREST",
      "LARES_WAYTOONAR", "MIS_ADDON_LARES_ORNAMENT2SATURAS", "RANGERHELP_ORNAMENTFOREST",
      "LARES_ANGEKOMMEN", "ORNAMENT_SWITCHED_FOREST", "KAPITEL",
      "LARES_CANBRINGSCTOPLACES", "MIS_ADDON_LARES_COMETORANGERMEETING",
      "STONEGUARDIAN_ORNAMENT", "ZS_TALK"
    };
    for( uint i = 0; i < sizeof( required ) / sizeof( required[0] ); i++ ) {
      if( !Sym( required[i] ) ) {
        cmd << "LaresDialogFix: brak symbolu " << required[i] << " - plugin wylaczony (inne skrypty/mod)." << endl;
        return;
      }
    }

    // Nieoficjalna latka (g2nr unofficial update) i mody na niej oparte
    // maja te bledy juz poprawione w skryptach - wtedy nic nie robimy.
    if( Sym( "B_GETLARESLOCATION" ) || Sym( "B_LARESDISTRACTIONCHECK" ) ) {
      cmd << "LaresDialogFix: wykryto poprawione skrypty Laresa - plugin wylaczony." << endl;
      return;
    }

    g_enabled = true;
    cmd << "LaresDialogFix: aktywny." << endl;
  }

  // ---------------------------------------------------------------------------
  //  Nowe warunki dialogow
  // ---------------------------------------------------------------------------

  // "Dobra, chodzmy." (DIA_Lares_GoNow)
  // Blad oryginalu: warunek ((ZuOnar == FALSE) || (ZuOnar != LOG_SUCCESS))
  // ukrywal caly dialog po tym, jak Lares raz zaprowadzil gracza na farme Onara
  // - nie dalo sie juz z nim pojsc z ornamentem do Saturasa ani do lasu.
  static int Cond_GoNow() {
    if( !( WayToOnar() == SCR_TRUE || Ornament2Sat() == LOG_RUNNING || HelpForest() == SCR_TRUE ) )
      return SCR_FALSE;
    if( GetInt( "KAPITEL" ) >= 3 )
      return SCR_FALSE;
    // w trakcie prowadzenia do portalu / do lasu sa osobne dialogi
    if( PortalGuideActive() || ForestGuideActive() )
      return SCR_FALSE;

    // Te galezie dialogu tylko wyjasniaja, dlaczego Lares nie moze isc
    if( GetInt( "LARES_CANBRINGSCTOPLACES" ) == SCR_FALSE )
      return SCR_TRUE;
    if( GetInt( "MIS_ADDON_LARES_COMETORANGERMEETING" ) == LOG_RUNNING )
      return SCR_TRUE;

    // Pokazuj tylko wtedy, gdy faktycznie jest dokad isc
    // (prowadzenie na farme w toku tez - mozna je w ten sposob wznowic).
    if( OnarTripAvailable() || PortalTripAvailable() || ForestTripAvailable() )
      return SCR_TRUE;
    return SCR_FALSE;
  }

  // Lares doszedl na farme Onara (DIA_Lares_GUIDE)
  static int Cond_Guide( oCNpc* self ) {
    if( ZuOnar() != SCR_TRUE )
      return SCR_FALSE;
    if( PortalGuideActive() || ForestGuideActive() )
      return SCR_FALSE;
    return IsNear( self, "NW_TAVERNE_BIGFARM_05" ) ? SCR_TRUE : SCR_FALSE;
  }

  // Etapy prowadzenia do portalu (ornament Vatrasa -> Saturas)
  static int Cond_PortalStage( oCNpc* self, int stage, const char* wp ) {
    if( Ornament2Sat() != LOG_RUNNING )
      return SCR_FALSE;
    if( ZumPortal() != stage )
      return SCR_FALSE;
    return IsNear( self, wp ) ? SCR_TRUE : SCR_FALSE;
  }

  // Lares przy wejsciu do gestego lasu (DIA_Addon_Lares_GOFORESTPRE)
  static int Cond_GoForestPre( oCNpc* self ) {
    if( Forest() != 1 )
      return SCR_FALSE;
    return IsNear( self, "NW_CITY_TO_FARM2_04" ) ? SCR_TRUE : SCR_FALSE;
  }

  // Lares przy ornamencie w lesie (DIA_Addon_Lares_GOFOREST)
  static int Cond_GoForest( oCNpc* self ) {
    if( Forest() != 2 )
      return SCR_FALSE;
    if( !IsNear( self, "NW_FOREST_PATH_62" ) )
      return SCR_FALSE;
    if( !NpcIsDead( GetNpcFromSymbol( "STONEGUARDIAN_ORNAMENT" ) ) )
      return SCR_FALSE;
    if( SwitchedForest() == SCR_TRUE )
      return SCR_TRUE;
    return NpcIsInState( self, "ZS_TALK" ) ? SCR_TRUE : SCR_FALSE;
  }

  // Zwraca -1, jesli dany dialog nie jest obslugiwany przez plugin
  static int EvaluateCondition( oCInfo* info ) {
    const zSTRING& n = info->name;

    // szybki odsiew - interesuja nas wylacznie dialogi Laresa
    const char* rawName = n.ToChar();
    if( !rawName || !strstr( rawName, "LARES" ) )
      return -1;

    zCPar_Symbol* selfSym = Sym( "SELF" );
    oCNpc* self = selfSym ? (oCNpc*)selfSym->GetInstanceAdr() : Null;
    if( !self )
      self = GetLares();

    if( NameIs( n, "DIA_LARES_GONOW" ) )                              return Cond_GoNow();
    if( NameIs( n, "DIA_LARES_GUIDE" ) )                              return Cond_Guide( self );
    if( NameIs( n, "DIA_ADDON_LARES_ARRIVEDPORTALINTER1" ) )          return Cond_PortalStage( self, 1, "NW_CITY_TO_FOREST_11" );
    if( NameIs( n, "DIA_ADDON_LARES_ARRIVEDPORTALINTERWEITER" ) )     return Cond_PortalStage( self, 2, "NW_TAVERN_TO_FOREST_02" );
    if( NameIs( n, "DIA_ADDON_LARES_ARRIVEDPORTALINTERWEITER2" ) )    return Cond_PortalStage( self, 3, "NW_TAVERNE_TROLLAREA_14" );
    if( NameIs( n, "DIA_ADDON_LARES_ARRIVEDPORTALINTER2" ) )          return Cond_PortalStage( self, 4, "NW_TROLLAREA_PATH_58" );
    if( NameIs( n, "DIA_ADDON_LARES_ARRIVEDPORTALINTERWEITER3" ) )    return Cond_PortalStage( self, 5, "NW_TROLLAREA_PATH_47" );
    if( NameIs( n, "DIA_ADDON_LARES_ARRIVEDPORTALINTERWEITER4" ) )    return Cond_PortalStage( self, 6, "NW_TROLLAREA_RUINS_02" );
    if( NameIs( n, "DIA_ADDON_LARES_ARRIVEDPORTAL" ) )                return Cond_PortalStage( self, 7, "NW_TROLLAREA_RUINS_41" );
    if( NameIs( n, "DIA_ADDON_LARES_GOFORESTPRE" ) )                  return Cond_GoForestPre( self );
    if( NameIs( n, "DIA_ADDON_LARES_GOFOREST" ) )                     return Cond_GoForest( self );
    return -1;
  }

  // ---------------------------------------------------------------------------
  //  Naprawa stanu (nowa gra / wczytanie zapisu / zmiana poziomu)
  // ---------------------------------------------------------------------------

  // Dialog etapu, na ktorym aktualnie "stoi" prowadzenie, nie moze byc oznaczony
  // jako juz powiedziany - inaczej Lares czeka w miejscu na zawsze.
  static void UntellIf( const char* infoName, bool condition ) {
    if( !condition )
      return;
    oCInfo* info = FindInfo( infoName );
    if( info && info->told ) {
      info->told = FALSE;
      cmd << "LaresDialogFix: odblokowano dialog " << infoName << endl;
    }
  }

  static void RepairState() {
    CheckScripts();
    if( !g_enabled )
      return;

    // 1. Prowadzenie na farme Onara przerwane wyborem innego celu
    //    (w oryginale mozna bylo to zrobic) - zmienna zostawala na 1 i potem
    //    dialog farmy wyskakiwal w trakcie innej wedrowki. Cofamy je do 0,
    //    opcja "Na farme Onara." wraca do menu.
    if( OnarGuideActive() && ( PortalGuideActive() || ForestGuideActive() ) ) {
      SetInt( "LARESGUIDE_ZUONAR", 0 );
      cmd << "LaresDialogFix: naprawiono przerwane prowadzenie na farme." << endl;
    }

    // 2. Odblokuj dialog aktualnego etapu prowadzenia
    int zp = ZumPortal();
    UntellIf( "DIA_LARES_GUIDE",                            ZuOnar() == SCR_TRUE );
    UntellIf( "DIA_ADDON_LARES_ARRIVEDPORTALINTER1",        zp == 1 );
    UntellIf( "DIA_ADDON_LARES_ARRIVEDPORTALINTERWEITER",   zp == 2 );
    UntellIf( "DIA_ADDON_LARES_ARRIVEDPORTALINTERWEITER2",  zp == 3 );
    UntellIf( "DIA_ADDON_LARES_ARRIVEDPORTALINTER2",        zp == 4 );
    UntellIf( "DIA_ADDON_LARES_ARRIVEDPORTALINTERWEITER3",  zp == 5 );
    UntellIf( "DIA_ADDON_LARES_ARRIVEDPORTALINTERWEITER4",  zp == 6 );
    UntellIf( "DIA_ADDON_LARES_ARRIVEDPORTAL",              zp == 7 );
    UntellIf( "DIA_ADDON_LARES_GOFORESTPRE",                Forest() == 1 );
  }

  // ---------------------------------------------------------------------------
  //  Hooki
  // ---------------------------------------------------------------------------
  int  __fastcall Hook_oCInfo_InfoConditions( oCInfo* _this );
  void __fastcall Hook_oCInfo_Info( oCInfo* _this );

  Hook Ivk_oCInfo_InfoConditions = CreateHook( (void*)0x00703950, &Hook_oCInfo_InfoConditions, Hook_Detours );
  Hook Ivk_oCInfo_Info           = CreateHook( (void*)0x00703970, &Hook_oCInfo_Info,           Hook_Detours );

  int __fastcall Hook_oCInfo_InfoConditions( oCInfo* _this ) {
    CheckScripts();
    if( g_enabled && _this ) {
      int result = EvaluateCondition( _this );
      if( result >= 0 )
        return result;
    }
    return Ivk_oCInfo_InfoConditions( _this );
  }

  void __fastcall Hook_oCInfo_Info( oCInfo* _this ) {
    CheckScripts();
    if( !g_enabled || !_this || !NameIs( _this->name, "DIA_LARES_GONOW" ) ) {
      Ivk_oCInfo_Info( _this );
      return;
    }

    // Opcja "Na farme Onara." nie powinna wracac po tym, jak juz tam doszliscie
    // (DIA_Lares_GUIDE jest jednorazowy - Lares stalby potem na farmie na zawsze).
    // Skrypt sprawdza tylko LARES_WAYTOONAR, wiec na czas budowania listy
    // wyborow chwilowo go ukrywamy.
    int savedWayToOnar = WayToOnar();
    bool hideOnar = ( savedWayToOnar == SCR_TRUE && ZuOnar() == LOG_SUCCESS );
    if( hideOnar )
      SetInt( "LARES_WAYTOONAR", SCR_FALSE );

    // Wyprawa do lasu odrzucona wczesniej ("Nie. Mozesz juz sobie isc."),
    // a ornament nadal nie przestawiony - przywracamy opcje.
    bool reopenForest = ( Forest() == 3 && HelpForest() == SCR_TRUE && SwitchedForest() == SCR_FALSE );
    if( reopenForest ) {
      SetInt( "LARESGUIDE_ORNAMENTFOREST", 0 );
      UntellIf( "DIA_ADDON_LARES_GOFORESTPRE", true );
    }

    Ivk_oCInfo_Info( _this );

    if( hideOnar )
      SetInt( "LARES_WAYTOONAR", savedWayToOnar );
  }

} // namespace LaresFix

cexport void Game_Entry() {
}

cexport void Game_Init() {
  LaresFix::CheckScripts();
}

cexport void Game_Exit() {
}

cexport void Game_PreLoop() {
}

cexport void Game_Loop() {
}

cexport void Game_PostLoop() {
}

cexport void Game_MenuLoop() {
}

cexport void Game_SaveBegin() {
}

cexport void Game_SaveEnd() {
}

void LoadBegin() {
}

void LoadEnd() {
  LaresFix::RepairState();
}

cexport void Game_LoadBegin_NewGame() {
  LoadBegin();
}

cexport void Game_LoadEnd_NewGame() {
  LoadEnd();
}

cexport void Game_LoadBegin_SaveGame() {
  LoadBegin();
}

cexport void Game_LoadEnd_SaveGame() {
  LoadEnd();
}

cexport void Game_LoadBegin_ChangeLevel() {
  LoadBegin();
}

cexport void Game_LoadEnd_ChangeLevel() {
  LoadEnd();
}

cexport void Game_LoadBegin_Trigger() {
}

cexport void Game_LoadEnd_Trigger() {
}

cexport void Game_Pause() {
}

cexport void Game_Unpause() {
}

cexport void Game_DefineExternals() {
}

cexport void Game_ApplyOptions() {
}
