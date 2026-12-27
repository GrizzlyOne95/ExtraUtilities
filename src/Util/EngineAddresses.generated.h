/*
 * AUTO-GENERATED FILE. DO NOT EDIT BY HAND.
 *
 * Source: exu.json
 * Regenerate with: python tools/generate_engine_addresses.py
 */
#pragma once

#include <cstddef>
#include <cstdint>

// Engine virtual addresses for every BZR x86 build exu.json describes.
//
// Each name below is a const reference into g_activeTable, the table of
// the running executable's build. src/Util/EngineBuildSelection.cpp fills
// it from the executable's PE time-date stamp in a library-level static
// initializer, before any EXU static initializer reads it. An entry the
// selected build does not have reads as 0, and an unknown executable
// leaves every entry 0. The values are only valid once the runtime build
// gate (BuildValidation / RuntimeGate) has accepted the executable; code
// that reads, calls or patches them must stay behind that gate and treat
// 0 as missing. tools/validate_hardening.py rejects engine-range literals
// anywhere else in src/.
namespace ExtraUtilities::EngineAddresses
{
	inline constexpr const char* kCatalogVersion = "2.2.301";
	inline constexpr unsigned kEntryCount = 506u;

	struct BuildAddresses
	{
		const char* label;
		const uint32_t* stamps;
		size_t stampCount;
		const uintptr_t* table; // kEntryCount entries, 0 = missing on this build
		unsigned present;
		// A build is only supported when every entry is present: feature code
		// calls and dereferences addresses directly, so a partial table fails
		// closed as a whole. missing lists the absent entries for the Init log.
		bool complete;
		const char* const* missing;
		size_t missingCount;
	};

	namespace Builds
	{
		// 2.2.301 (base build): 506 of 506 entries
		inline constexpr uint32_t k0_2_2_301_Stamps[] = { 0x58D9D6CCu };
		inline constexpr uintptr_t k0_2_2_301_Table[kEntryCount] =
		{
			0x0086EEF0u, // Lua::dummynode
			0x00831635u, // Lua::setnodevector
			0x004FF600u, // Lua::LuaCheckStatus
			0x00918310u, // GameUI::EscapeWrapperActive
			0x005D42E0u, // GameUI::MainShellWrapper
			0x005D4690u, // GameUI::PauseWrapper
			0x0091812Bu, // GameUI::PauseWrapperActive
			0x00887A64u, // GameUI::PauseWrapperLogFormat
			0x00918320u, // GameUI::UiCurrentScreen
			0x00918324u, // GameUI::MainShellWrapperActive
			0x00918328u, // GameUI::UiCurrentScreenType
			0x009454ECu, // GameUI::SingleplayerPauseRoot
			0x00945549u, // GameUI::MultiplayerPauseFlag
			0x0094557Cu, // GameUI::MultiplayerPauseRoot
			0x00823CE0u, // GameUI::FindFocusedTextEntry
			0x00624330u, // GameUI::ChatEntryInitSite
			0x0046CCC4u, // GameUI::AllyPromptInitSite
			0x02CC1B40u, // GameUI::TextEntryListHead
			0x02A1748Cu, // GameUI::ChatEntryNode
			0x0260D184u, // GameUI::AllyPromptNode
			0x006217F0u, // GameUI::KeyBindingLookup
			0x00620CC6u, // GameUI::KeyBindingParserWriteSite
			0x00918850u, // GameUI::KeyBindingTable
			0x008EAAE0u, // Camera::View_Record_MainCam
			0x008EAD10u, // Camera::zoomFactorFPP
			0x008EAB10u, // Camera::zoomFactorTPP
			0x008A2688u, // Camera::maxZoomFactor
			0x008A25FCu, // Camera::minZoomFactor
			0x008EABE0u, // Camera::viewFrustum
			0x02CECEA0u, // Camera::currentView
			0x0061D120u, // Camera::Set_View
			0x008203F0u, // Math::Matrix_Inverse
			0x00440300u, // Math::Vector_Unrotate
			0x009454B8u, // Cheats::editMode
			0x004A7709u, // Cheats::InfiniteAmmoHook
			0x005E10D7u, // Cheats::InfiniteScrapHook
			0x0060A8C6u, // Cheats::WeaponMaskCaptureHook
			0x00978E20u, // ControlPanel::p_controlPanel
			0x004A6CD0u, // ControlPanel::SelectOne
			0x004A6D50u, // ControlPanel::SelectNone
			0x004A6C70u, // ControlPanel::SelectAdd
			0x008E7C50u, // ControlPanel::CommandButtonMap
			0x00919868u, // ControlPanel::CommandControlsBegin
			0x008E7B00u, // ControlPanel::CommandNameTable
			0x0047C070u, // ControlPanel::HudPaletteSelector
			0x0094F4B0u, // ControlPanel::HudPaletteSelectorThis
			0x005C6FF0u, // ControlPanel::ScrapPilotHudDrawHook
			0x005C712Bu, // ControlPanel::ScrapLabelColorHook
			0x005C719Bu, // ControlPanel::ScrapValueColorHook
			0x005C72F1u, // ControlPanel::PilotLabelColorHook
			0x005C7361u, // ControlPanel::PilotValueColorHook
			0x0091829Cu, // ControlPanel::scrapLabelX
			0x009182A0u, // ControlPanel::scrapLabelY
			0x0091826Cu, // ControlPanel::scrapValueX
			0x00918270u, // ControlPanel::scrapValueY
			0x00918280u, // ControlPanel::pilotLabelX
			0x00918284u, // ControlPanel::pilotLabelY
			0x00918278u, // ControlPanel::pilotValueX
			0x0091827Cu, // ControlPanel::pilotValueY
			0x00871A80u, // Environment::gravityVector
			0x02CD94E4u, // Environment::timeOfDay
			0x02CEB830u, // Environment::sunDirection
			0x0068A230u, // Environment::SetTimeOfDay
			0x0067E0E0u, // Environment::RefreshTerrainMasterLight
			0x00683370u, // Environment::FogReset
			0x02CD9120u, // Environment::TrnFogColor
			0x00616521u, // Environment::SkyPassClearColour
			0x00869810u, // Environment::ViewportSetMaterialSchemeIat
			0x00681585u, // Environment::ViewportSchemeCallSite0
			0x00682AA0u, // Environment::ViewportSchemeCallSite1
			0x00682EA7u, // Environment::ViewportSchemeCallSite2
			0x009B7CD8u, // Environment::LightningFeature
			0x0087B934u, // Environment::LightningFeatureVftable
			0x009B7CA4u, // Environment::LightningBoltSet
			0x004FAB60u, // Environment::LightningAddBoltEmitter
			0x004FABB0u, // Environment::LightningBoltInit
			0x008F05C8u, // Environment::LavaMaterial
			0x004AB171u, // Environment::LavaDamageScaleSite
			0x0097838Cu, // Environment::ColorFade
			0x0049B4C0u, // Environment::ColorFadeSetGlare
			0x00462380u, // GameObject::GetHandle
			0x0260DB20u, // GameObject::GetObj_base
			0x004DA060u, // GameObject::GetObjByHandle
			0x0049F450u, // GameObject::SetTarget
			0x004DB930u, // GameObject::SetAsUser
			0x00917AFCu, // GameObject::p_userObject
			0x00920C78u, // GameObject::user_entity_ptr
			0x009183B8u, // GraphicsOptions::isFullscreen
			0x008E77A8u, // GraphicsOptions::uiScaling
			0x00572A70u, // Multiplayer::IsNetGameFunction
			0x00917F7Bu, // Multiplayer::isNetGame
			0x008E8D04u, // Multiplayer::lives
			0x009180D4u, // Multiplayer::myNetID
			0x02A17494u, // Multiplayer::showScoreboard
			0x006260F0u, // Multiplayer::UpdateLives
			0x005C833Bu, // Multiplayer::BuildObjectSyncBranch
			0x005C833Du, // Multiplayer::BuildObjectSyncCall
			0x0056F014u, // Multiplayer::SkipStartingRecycler
			0x00626130u, // Multiplayer::KillNotice
			0x005771B0u, // Multiplayer::FindNetPlayer
			0x00575510u, // Multiplayer::NetPlayerData
			0x005765E0u, // Multiplayer::NetPlayerName
			0x00575F80u, // Multiplayer::NetPlayerPing
			0x00575FF0u, // Multiplayer::NetPlayerLoss
			0x006265DAu, // Multiplayer::ScoreboardRowIdentity
			0x004B9AB0u, // Multiplayer::DistributedObjectGetGameObject
			0x00577B50u, // Multiplayer::NextNetPlayer
			0x00917F48u, // Multiplayer::NetSession
			0x00917F7Au, // Multiplayer::deathmatch
			0x00917F8Eu, // Multiplayer::syncJoin
			0x009175BFu, // Multiplayer::sniperOption
			0x008E8C0Eu, // Multiplayer::barracksOption
			0x00917FA4u, // Multiplayer::startLives
			0x008E7733u, // Multiplayer::commSatOption
			0x008E8C0Cu, // Multiplayer::splinterOption
			0x00917F44u, // Multiplayer::timeLimit
			0x00917F54u, // Multiplayer::killLimit
			0x004B8460u, // Ownership::SetLocal
			0x00461440u, // Ownership::AiProcessAttach
			0x00915694u, // Ownership::p_currentMission
			0x00884BB4u, // Ownership::NetProcess_vftable
			0x00920CA0u, // Ogre::terrain_masterlight
			0x00920EA0u, // Ogre::sceneManagerStructure
			0x025F8E4Cu, // Ogre::worldRenderOrigin
			0x0067E566u, // Ogre::SunTeardownLightDestroy
			0x0067D0C0u, // Ogre::RenderSceneTeardown
			0x009C915Cu, // Ordnance::OrdnanceClassList
			0x00586FF0u, // Ordnance::Build
			0x008A2858u, // Ordnance::coeffBallistic
			0x004803D4u, // Ordnance::VelocityInheritanceHook
			0x0048F658u, // Ordnance::CannonLeadPositionHook
			0x0048F639u, // Ordnance::CannonVelocityToleranceBranch
			0x0094672Cu, // PlayOption::userProfilePtr
			0x025CFA1Cu, // PlayOption::difficulty
			0x00917AF8u, // Objectives::Count
			0x00917A78u, // Objectives::Slots
			0x008EAAACu, // Radar::state
			0x008E77B0u, // Radar::scale
			0x008E7754u, // Radar::cockpitWireframeProjectionBase
			0x009173C0u, // Radar::cockpitWireframeProjectionRadius
			0x009782A0u, // Radar::radarLeftBase
			0x008E77A8u, // Radar::radarLeft
			0x008E77ACu, // Radar::radarBottom
			0x008E7918u, // Radar::commandPanelLeftBase
			0x008E7924u, // Radar::cockpitWireframeCenterX
			0x008E7928u, // Radar::cockpitWireframeCenterY
			0x00917388u, // Radar::edgeMinX
			0x0091738Cu, // Radar::edgeMaxX
			0x00917390u, // Radar::edgeMinZ
			0x00917394u, // Radar::edgeMaxZ
			0x00404CF0u, // Radar::RefreshCockpitWireframeAnchor
			0x00492EC0u, // Radar::RefreshLayout
			0x00460FC0u, // Radar::FindNamedPath
			0x0046AF20u, // Radar::RefreshEdgePathBounds
			0x0049325Fu, // Radar::RefreshLayoutCallSite0
			0x0049405Bu, // Radar::RefreshLayoutCallSite1
			0x004935CDu, // Radar::PresentationSine0
			0x004935EEu, // Radar::PresentationCosine1
			0x004935FBu, // Radar::PresentationSine2
			0x00493616u, // Radar::PresentationCosine3
			0x00493631u, // Radar::PresentationSine4
			0x0049364Bu, // Radar::PresentationCosine5
			0x00493B8Fu, // Radar::PresentationProject6
			0x00494069u, // Radar::PresentationBackdrop7
			0x004940C4u, // Radar::PresentationSine8
			0x004940F6u, // Radar::PresentationCosine9
			0x0049411Eu, // Radar::PresentationProject10
			0x004941A4u, // Radar::PresentationSine11
			0x004941DDu, // Radar::PresentationCosine12
			0x00494205u, // Radar::PresentationProject13
			0x0049446Fu, // Radar::PresentationProject14
			0x0049579Bu, // Radar::PresentationProject15
			0x00495902u, // Radar::PresentationProject16
			0x00495AE8u, // Radar::PresentationProject17
			0x00495E29u, // Radar::PresentationProject18
			0x00495F0Fu, // Radar::PresentationProject19
			0x008EAAB0u, // Radar::showRadar
			0x00687340u, // Radar::DrawLineStrip
			0x0068AF40u, // Radar::DrawLine
			0x00493E60u, // Radar::DrawTerrain
			0x00494074u, // Radar::TerrainDrawCall
			0x00495C03u, // Radar::HeightDrawCall
			0x00920EF4u, // Radar::drawDepth
			0x00686590u, // Radar::TexturedBegin
			0x00686600u, // Radar::TexturedFan
			0x006856E0u, // Radar::TexturedEnd
			0x00684CE0u, // Radar::RenderLive
			0x0049444Cu, // Radar::CompassLoopExit
			0x025CE778u, // Reticle::groundHit
			0x025CE77Cu, // Reticle::selectObject
			0x025CE714u, // Reticle::angle
			0x025CE79Cu, // Reticle::position
			0x00886B20u, // Reticle::range
			0x00979F40u, // Reticle::object
			0x025CE6F8u, // Reticle::matrix
			0x008E8F9Cu, // Satellite::state
			0x009C9194u, // Satellite::cursorPos
			0x009C91B4u, // Satellite::camPos
			0x009C9188u, // Satellite::clickPos
			0x009C91D0u, // Satellite::panSpeed
			0x00872400u, // Satellite::minZoom
			0x008723F4u, // Satellite::maxZoom
			0x009C91B0u, // Satellite::zoom
			0x0094672Cu, // SoundOptions::soundStruct1
			0x007A47B0u, // SmallCalls::ChatMessageAdd
			0x00821390u, // SmallCalls::MessageBoxAdd
			0x00821450u, // SmallCalls::MessageBoxAddColoured
			0x00920168u, // SmallCalls::MessageBoxPointer
			0x008EC708u, // SmallCalls::MessageGate
			0x008E7C9Cu, // SmallCalls::EjectSoundName
			0x004AE0E9u, // SmallCalls::HopOutSoundPush
			0x0049F500u, // SmallCalls::SatelliteAvailable
			0x005F91E0u, // SmallCalls::UnitSay
			0x005F8FB0u, // SmallCalls::UnitMsgFilename
			0x0043D1D0u, // SmallCalls::UnitVoQueue
			0x0043D4F0u, // SmallCalls::UnitVoKillQueue
			0x00915640u, // SmallCalls::UnitVoQueueHead
			0x0046D0C0u, // SmallCalls::GameObjectGetHitch
			0x0045D45Bu, // SmallCalls::MapBorderAiProcessBranch
			0x004FD190u, // SaveGame::SaveGame
			0x004FDC80u, // SaveGame::SaveShellGame
			0x008E86D8u, // SaveGame::saveGameDesc
			0x02CEEFE0u, // SaveGame::saveDirectory
			0x009173B7u, // SaveGame::missionSave
			0x009173B6u, // SaveGame::binarySave
			0x008EAAB4u, // SaveGame::binarySaveSwitch
			0x00462070u, // AiTargetSelect::VectorMagnitude
			0x00583500u, // AiTargetSelect::OffensiveProcess_ChooseAttackTarget
			0x00614020u, // AiTargetSelect::ScoutProcess_ChooseAttackTarget
			0x004634A5u, // AiTargetSelect::ScoreCall0
			0x00463593u, // AiTargetSelect::ScoreCall1
			0x00463670u, // AiTargetSelect::ScoreCall2
			0x00463A46u, // AiTargetSelect::ScoreCall3
			0x00463B34u, // AiTargetSelect::ScoreCall4
			0x00463C11u, // AiTargetSelect::ScoreCall5
			0x0088A6ECu, // AiTargetSelect::WingmanProcess_vftable
			0x0088A5C0u, // AiTargetSelect::RocketTankProcess_vftable
			0x0088AB9Cu, // AiTargetSelect::TankProcess_vftable
			0x0088B178u, // AiTargetSelect::BomberProcess_vftable
			0x0088AF98u, // AiTargetSelect::ScoutProcess_vftable
			0x0088A7DCu, // AiTargetSelect::RocketTankEnemy_vftable
			0x0088AC8Cu, // AiTargetSelect::RocketTankFriend_vftable
			0x0088AEA8u, // AiTargetSelect::TankEnemy_vftable
			0x0088B088u, // AiTargetSelect::TankFriend_vftable
			0x0088A8CCu, // AiTargetSelect::BomberEnemy_vftable
			0x0088A9BCu, // AiTargetSelect::BomberFriend_vftable
			0x0088AAACu, // AiTargetSelect::ScoutEnemy_vftable
			0x0088AD7Cu, // AiTargetSelect::ScoutFriend_vftable
			0x0088A4FCu, // ShotConvergence::Wingman_UpdateWeaponAimSlot
			0x00889418u, // ShotConvergence::TurretCraft_UpdateWeaponAimSlot
			0x005F0930u, // ShotConvergence::TurretCraft_UpdateWeaponAim
			0x0060F320u, // ShotConvergence::Walker_UpdateWeaponAim
			0x00417F60u, // ShotConvergence::Carrier_GetWeapon
			0x00681A00u, // ShotConvergence::RefreshWeaponTransform
			0x00480363u, // Callbacks::BulletInitHook
			0x00480771u, // Callbacks::BulletHitHook
			0x005E1016u, // Callbacks::AddScrapHook
			0x005A163Du, // Callbacks::PreGetInHook
			0x005A179Cu, // Callbacks::PreGetInVeto
			0x005AA1BCu, // Callbacks::PrePickupPowerupHook
			0x005AA280u, // Callbacks::PrePickupPowerupVeto
			0x005D6F90u, // Callbacks::PreSnipeHook
			0x005D708Bu, // Callbacks::PreSnipeVeto
			0x0062627Fu, // Callbacks::KillMessageHook
			0x004AD831u, // DeathCamera::ExplodePilotPushCameraCall
			0x004AD843u, // DeathCamera::ExplodePilotSetViewCall
			0x0061A000u, // DeathCamera::CameraPush
			0x0061CF30u, // DeathCamera::CameraSetFreeEye
			0x008EAAD8u, // DeathCamera::CameraMode
			0x008EACB8u, // DeathCamera::CameraAttachedBridge
			0x004AA6F6u, // ScreenFlash::CraftDamageFlashSite
			0x004AB273u, // ScreenFlash::CraftHeatFlashSite
			0x005A0D52u, // ScreenFlash::PersonDamageFlashSite
			0x005DC843u, // StatusHud::WeaponRowPlateSite
			0x005DCAB5u, // StatusHud::WeaponIconSite
			0x005DCB37u, // StatusHud::WeaponNameSite
			0x005DCDF4u, // StatusHud::HullLabelSite
			0x005DCEF5u, // StatusHud::HullBarSite
			0x005DD0C4u, // StatusHud::AmmoLabelSite
			0x005DD1C5u, // StatusHud::AmmoBarSite
			0x005DD2F8u, // StatusHud::AmmoShotsTextSite
			0x005DD3EEu, // StatusHud::AmmoCostMarkSite1
			0x005DD41Eu, // StatusHud::AmmoCostMarkSite2
			0x005DD44Eu, // StatusHud::AmmoCostMarkSite3
			0x005C7057u, // StatusHud::ScrapDrawBegin
			0x005C71D0u, // StatusHud::ScrapDrawResume
			0x005C71D0u, // StatusHud::PilotDrawBegin
			0x005C7397u, // StatusHud::PilotDrawResume
			0x00601C92u, // Turbo::TurboPatchBegin
			0x00601CA3u, // Turbo::TurboToleranceOperand
			0x00601CADu, // Turbo::TurboGateOperand
			0x0059D340u, // PersonRuntime::PersonSimulate
			0x008E8E94u, // PersonRuntime::PersonAnimEndTimeTable
			0x008E8EC4u, // PersonRuntime::PersonAnimFirstPersonRateTable
			0x008E8F24u, // PersonRuntime::PersonAnimNameTable
			0x008E8F60u, // PersonRuntime::PersonAnimWorldRateTable
			0x009198C0u, // PlayerInput::WeaponFireHeld
			0x009198C1u, // PlayerInput::WeaponFireAutoHeld
			0x0060A93Du, // PlayerInput::WeaponFireHeldRead
			0x0060A984u, // PlayerInput::WeaponFireAutoHeldRead
			0x0060A480u, // PlayerInput::UserProcessExecute
			0x0060A4C7u, // PlayerInput::UserControlClearRead
			0x0091989Cu, // PlayerInput::UserControls
			0x004377C0u, // Soundtrack::SelectTrack
			0x004378F0u, // Soundtrack::Start
			0x00437A70u, // Soundtrack::Stop
			0x004379D0u, // Soundtrack::Pause
			0x00437A20u, // Soundtrack::Resume
			0x00481A60u, // Soundtrack::ResourceSize
			0x008E75F4u, // Soundtrack::SelectedTrack
			0x008E75F8u, // Soundtrack::OggSlot
			0x00915580u, // Soundtrack::Started
			0x00915588u, // Soundtrack::Paused
			0x0043F2A0u, // Soundtrack::GetDSBuffer
			0x007855E0u, // Terrain::HeightAt
			0x0260D178u, // Pathing::CellArray
			0x0260D17Cu, // Pathing::RegionArray
			0x02CE99C0u, // Pathing::MinX
			0x02CE99A0u, // Pathing::MaxX
			0x02CD9984u, // Pathing::MinZ
			0x02CE99C4u, // Pathing::MaxZ
			0x02CC50E4u, // Pathing::GridScale
			0x00466450u, // Pathing::FindPath
			0x00460640u, // Pathing::PlanDtor
			0x00920F04u, // Pathing::AiRoot
			0x00931018u, // Pathing::AiOriginX
			0x00931020u, // Pathing::AiOriginZ
			0x00460390u, // MissionPaths::Ctor
			0x0094DE1Cu, // MissionPaths::PathList
			0x02CC1B2Cu, // Time::SimTimeSeconds
			0x02CC1B1Cu, // Time::Paused
			0x00492640u, // ChunkEffect::FullFragmentObject
			0x00876204u, // MobileArtillery::ArtilleryFriendVtable
			0x00876114u, // MobileArtillery::ArtilleryEnemyVtable
			0x00475B30u, // MobileArtillery::DoAttack
			0x00417C60u, // MobileArtillery::CleanAttack
			0x00476F90u, // MobileArtillery::ShouldAttack
			0x00583430u, // MobileArtillery::OffensiveShouldAttack
			0x006148B0u, // MobileArtillery::RocketTankInitAttack
			0x004DB510u, // MobileArtillery::IsFriend
			0x00468A70u, // PathBlock::BlockCells
			0x00469D77u, // PathBlock::ProcessBuildingsCall
			0x0046B18Au, // PathBlock::AddObjectCall
			0x0046B22Au, // PathBlock::DeleteObjectCall
			0x005AC047u, // PathBlock::DeployUnblockCallA
			0x005AC0A8u, // PathBlock::DeployUnblockCallB
			0x005AC95Bu, // PathBlock::DeployBlockCallA
			0x005AD46Du, // PathBlock::DeployBlockCallB
			0x005AFF38u, // PathBlock::DeployBlockCallC
			0x00468980u, // PathBlock::CellIsCliff
			0x00468890u, // PathBlock::CellIsSteep
			0x00468450u, // PathBlock::CellIsSlope
			0x0058D090u, // PathBlock::InvalidateStrips
			0x0062E650u, // PathBlock::ObjBoundingBox
			0x004E3620u, // PathBlock::GeoSelectLod
			0x00481A60u, // PathBlock::ResourceFileSize
			0x00589430u, // PathBlock::ParameterDbOpen
			0x00589530u, // PathBlock::ParameterDbClose
			0x00589620u, // PathBlock::ParameterDbGetString
			0x00446460u, // PathBlock::ParameterHash
			0x0260D178u, // PathBlock::CellTypeArray
			0x02CE99C0u, // PathBlock::GridMinX
			0x02CE99A0u, // PathBlock::GridMaxX
			0x02CD9984u, // PathBlock::GridMinZ
			0x02CE99C4u, // PathBlock::GridMaxZ
			0x02CC50E0u, // PathBlock::GridSize
			0x02CC50E4u, // PathBlock::GridScale
			0x0094DE74u, // PathBlock::BuildingAreaMap
			0x0094DE44u, // PathBlock::PerimeterAreaMap
			0x004675F0u, // PathBlock::AddCliffForce
			0x004B1606u, // PathBlock::WallPushCallA
			0x005FD2F5u, // PathBlock::WallPushCallB
			0x00602334u, // PathBlock::WallPushCallGoto
			0x00605B3Bu, // PathBlock::WallPushCallC
			0x0060678Bu, // PathBlock::WallPushCallD
			0x00606C0Bu, // PathBlock::WallPushCallE
			0x00607BFAu, // PathBlock::WallPushCallF
			0x00785730u, // PathBlock::HeightAndNormal
			0x00784180u, // PathBlock::TerrainCellHit
			0x00480505u, // PathBlock::ShellHeightCall
			0x00444FB6u, // PathBlock::FloorHeightCall
			0x00784A30u, // PathBlock::CellHitCallA
			0x00784ABAu, // PathBlock::CellHitCallB
			0x00784B86u, // PathBlock::CellHitCallC
			0x00784C10u, // PathBlock::CellHitCallD
			0x0077D640u, // PathBlock::GridHeightRaw
			0x00777730u, // PathBlock::TerrainChanged
			0x0077A18Cu, // PathBlock::DrawHeightCallA
			0x0077A60Du, // PathBlock::DrawHeightCallB
			0x0077A194u, // PathBlock::DrawHeightScaleA
			0x0077A615u, // PathBlock::DrawHeightScaleB
			0x004666C0u, // PathBlock::PlanUnitPath
			0x00466777u, // PathBlock::PlanCallA
			0x005B690Bu, // PathBlock::PlanCallB
			0x006010F5u, // PathBlock::PlanCallC
			0x0045D398u, // PathBlock::AiStepCall
			0x00480C5Au, // PathBlock::ModelHitCall
			0x00445380u, // PathBlock::ModelHit
			0x006040EBu, // PathBlock::SightCall
			0x00784620u, // PathBlock::TerrainRay
			0x005A43EEu, // PathBlock::ClearShotCall
			0x00480A30u, // PathBlock::ShotBlocked
			0x004436C0u, // Plant::ClsnSounds
			0x00480750u, // Plant::OrdnanceHit
			0x004927EBu, // Plant::CreateChunkletPoolCheck
			0x0047F330u, // Plant::BuildingExplode
			0x0062DE40u, // Plant::ObjSetFlag
			0x0068A2D0u, // Plant::RemoveLightSource
			0x004CB870u, // Plant::ExplosionFind
			0x004CB7B0u, // Plant::ExplosionBuild
			0x005C65A0u, // Plant::MakeScrapField
			0x00589920u, // Plant::ParameterDbGetBool
			0x004DC130u, // Plant::SetDamageFlags
			0x0049456Bu, // Plant::RadarGatherObject
			0x00494521u, // Plant::RadarGatherNext
			0x0050E2C8u, // Plant::MapRadarGatherObject
			0x0050E27Eu, // Plant::MapRadarGatherNext
			0x00587A60u, // Plant::ClickedOnObject
			0x00587A25u, // Plant::ClickedOnNext
			0x0045C4B0u, // Plant::GameObjectGetObjFlags
			0x005DEDD4u, // Plant::FindTargetFlagsCall
			0x005DF0F9u, // Plant::ValidateTargetFlagsCall
			0x004F416Eu, // Plant::SightObjectFlagsCall
			0x004A7230u, // Plant::ControlPanelSetCommandObject
			0x004A71E0u, // Plant::ControlPanelSetCommandPosition
			0x005BAA7Du, // Plant::ReticleSetCommandCall
			0x0047C330u, // BettyVoice::AmmoWarning
			0x0094F4B0u, // BettyVoice::bettyVoice
			0x004AA6A0u, // Craft::EffectiveDamageResistanceSite
			0x004A7800u, // WeaponControl::UnTriggerAll
			0x005FA6E0u, // VehicleControl::UnitProcessExecute
			0x0087ABE4u, // VehicleControl::HoverCraftVtable
			0x00511FC0u, // VehicleControl::FireSelected
			0x004D9880u, // VehicleControl::SetSelected
			0x00608AA0u, // VehicleControl::FireSpecial
			0x005F0750u, // SurfaceEffects::TurretPowerProbe
			0x005AECB0u, // ProducerEvents::StartBuild
			0x005AED80u, // ProducerEvents::CancelBuild
			0x005AF160u, // ProducerEvents::FinishBuild
			0x004732C0u, // ProducerEvents::ArmoryFinishBuild
			0x004723D0u, // ProducerEvents::IsBusy
			0x00575920u, // PlayerIdentity::NetPlayerCreate
			0x0073A6E0u, // PlayerIdentity::UserIdFromSteam
			0x0073A970u, // PlayerIdentity::UserIdToSteam
			0x004FF060u, // Placement::FindClass
			0x009B6394u, // Placement::ClassList
			0x00918370u, // Placement::TeamTable
			0x0049C560u, // Placement::ClassBounds
			0x00466E50u, // Placement::CanBuildHere
			0x0049C8F0u, // Placement::FindFloor
			0x005E0BC0u, // Placement::TeamGet
			0x005E1310u, // Placement::TeamIsAllied
			0x0049D3C5u, // Placement::PowerPlantListReference
			0x025CCE7Cu, // Placement::PowerPlantList
			0x0049D230u, // ConstructionPreview::GetCommand
			0x0049D335u, // ConstructionPreview::DisplayReference
			0x0049D29Du, // ConstructionPreview::MatrixReference
			0x009786D8u, // ConstructionPreview::Display
			0x005CA740u, // TowerPower::FindPowerSource
			0x0049BB2Fu, // TowerPower::CommTowerFindPowerCall
			0x005D0D0Fu, // TowerPower::ShieldTowerFindPowerCall
			0x005F0782u, // TowerPower::GunTowerFindPowerCall
			0x00600307u, // UnitAggression::SkillStore
			0x0058B650u, // CraftDeath::AddParticle
			0x004D10B0u, // CraftDeath::AddFireball
			0x004927D0u, // CraftDeath::CreateChunklet
			0x004AB395u, // CraftDeath::SimulateThisStore
			0x004AC758u, // CraftDeath::SimulateParticleCall
			0x004AC84Fu, // CraftDeath::SimulateFireballCall
			0x004AC900u, // CraftDeath::SimulateChunkletCall
			0x004AD085u, // CraftDeath::ExplodeThisStore
			0x004AD1CCu, // CraftDeath::ExplodeGroundBlastCall
			0x004AD44Du, // CraftDeath::ExplodeParticleCall
			0x004AD535u, // CraftDeath::ExplodeFireballCall
			0x004AD5CAu, // CraftDeath::ExplodeChunkletCall
			0x0068CA30u, // InterfacePresentation::Sprite
			0x00689D10u, // InterfacePresentation::Font
			0x0068AF70u, // InterfacePresentation::Fill
			0x00822DA0u, // InterfacePresentation::Time
			0x00920F08u, // InterfacePresentation::Names
			0x00920F00u, // InterfacePresentation::Count
			0x009173E8u, // InterfacePresentation::Rows
			0x009175A0u, // InterfacePresentation::Mouse
			0x009174E8u, // InterfacePresentation::LabelPoints
			0x008E7A00u, // InterfacePresentation::KeyWidth
			0x009173E0u, // InterfacePresentation::RowSideWidth
			0x00917560u, // InterfacePresentation::Current
			0x00917588u, // InterfacePresentation::Disabled
			0x00920EF4u, // InterfacePresentation::Depth
			0x004A0D91u, // InterfacePresentation::SelectionFillCall
			0x004A08E0u, // InterfacePresentation::Command
			0x0068C560u, // InterfacePresentation::Small
			0x00689EB0u, // InterfacePresentation::Scale
			0x025F8F40u, // InterfacePresentation::Rects
			0x004E9610u, // UnitPerformance::HealthPerformance
			0x004EC413u, // UnitPerformance::HoverCall
			0x005AC9B5u, // UnitPerformance::ProducerCall
			0x005AD841u, // UnitPerformance::ProducerDeployedCall
			0x005BEBD0u, // UnitPerformance::SavCall
			0x005F0EE9u, // UnitPerformance::TurretCraftCall
			0x005F30FEu, // UnitPerformance::TurretTankDeployingCall
			0x005F3BB1u, // UnitPerformance::TurretTankDeployedCall
			0x005F468Cu, // UnitPerformance::TurretTankPackingCall
			0x005F513Fu, // UnitPerformance::TurretTankPackingAimCall
			0x0060C6D5u, // UnitPerformance::WalkerCall
			0x0062DE80u, // UnitEffects::ClearTreeFlags
		};
	}

	// Base build first, then exu.json build_overlays in file order.
	inline constexpr BuildAddresses kBuilds[] =
	{
		{ "2.2.301", Builds::k0_2_2_301_Stamps, sizeof(Builds::k0_2_2_301_Stamps) / sizeof(uint32_t), Builds::k0_2_2_301_Table, 506u, true, nullptr, 0u }
	};
	inline constexpr size_t kBuildCount = sizeof(kBuilds) / sizeof(kBuilds[0]);

	// The running executable's table; all 0 until a build is selected.
	inline uintptr_t g_activeTable[kEntryCount] = {};

	namespace Lua
	{
		// Node (static, 32 zero bytes)
		inline const uintptr_t& dummynode = g_activeTable[0];
		// function: void __cdecl(lua_State*, Table*, int)
		inline const uintptr_t& setnodevector = g_activeTable[1];
		// function: bool __cdecl(int pcallCode, lua_State*, const char* message)
		inline const uintptr_t& LuaCheckStatus = g_activeTable[2];
	}

	namespace GameUI
	{
		// uint32_t*
		inline const uintptr_t& EscapeWrapperActive = g_activeTable[3];
		// function: void __cdecl()
		inline const uintptr_t& MainShellWrapper = g_activeTable[4];
		// function: void __cdecl(int dialog)
		inline const uintptr_t& PauseWrapper = g_activeTable[5];
		// uint8_t*
		inline const uintptr_t& PauseWrapperActive = g_activeTable[6];
		// const char* (.rdata)
		inline const uintptr_t& PauseWrapperLogFormat = g_activeTable[7];
		// void**
		inline const uintptr_t& UiCurrentScreen = g_activeTable[8];
		// uint32_t*
		inline const uintptr_t& MainShellWrapperActive = g_activeTable[9];
		// uint32_t*
		inline const uintptr_t& UiCurrentScreenType = g_activeTable[10];
		// void**
		inline const uintptr_t& SingleplayerPauseRoot = g_activeTable[11];
		// uint8_t*
		inline const uintptr_t& MultiplayerPauseFlag = g_activeTable[12];
		// void**
		inline const uintptr_t& MultiplayerPauseRoot = g_activeTable[13];
		// function: void* __cdecl()
		inline const uintptr_t& FindFocusedTextEntry = g_activeTable[14];
		// code: initialization identity site (not callable)
		inline const uintptr_t& ChatEntryInitSite = g_activeTable[15];
		// code: initialization identity site (not callable)
		inline const uintptr_t& AllyPromptInitSite = g_activeTable[16];
		// void** (legacy text editor list node)
		inline const uintptr_t& TextEntryListHead = g_activeTable[17];
		// void** (legacy text editor list node)
		inline const uintptr_t& ChatEntryNode = g_activeTable[18];
		// void** (legacy text editor list node)
		inline const uintptr_t& AllyPromptNode = g_activeTable[19];
		// function: uint8 __cdecl(int16 keyCode)
		inline const uintptr_t& KeyBindingLookup = g_activeTable[20];
		// code: table-write identity site (not callable)
		inline const uintptr_t& KeyBindingParserWriteSite = g_activeTable[21];
		// uint8[0x1000] (action id indexed by key code | 0x100 Ctrl | 0x200 Shift | 0x400 Alt | 0x800 Caps)
		inline const uintptr_t& KeyBindingTable = g_activeTable[22];
	}

	namespace Camera
	{
		// BZR_Camera*
		inline const uintptr_t& View_Record_MainCam = g_activeTable[23];
		// float*
		inline const uintptr_t& zoomFactorFPP = g_activeTable[24];
		// float*
		inline const uintptr_t& zoomFactorTPP = g_activeTable[25];
		// float*
		inline const uintptr_t& maxZoomFactor = g_activeTable[26];
		// float*
		inline const uintptr_t& minZoomFactor = g_activeTable[27];
		// void*
		inline const uintptr_t& viewFrustum = g_activeTable[28];
		// int*
		inline const uintptr_t& currentView = g_activeTable[29];
		// function: void __cdecl(tagENTITY*, int)
		inline const uintptr_t& Set_View = g_activeTable[30];
	}

	namespace Math
	{
		// function: void __cdecl(MAT_3D* out, MAT_3D* in)
		inline const uintptr_t& Matrix_Inverse = g_activeTable[31];
		// function: void __cdecl(VECTOR_3D* out, VECTOR_3D* vec, MAT_3D* mat)
		inline const uintptr_t& Vector_Unrotate = g_activeTable[32];
	}

	namespace Cheats
	{
		// bool*
		inline const uintptr_t& editMode = g_activeTable[33];
		// hook site (8 bytes)
		inline const uintptr_t& InfiniteAmmoHook = g_activeTable[34];
		// hook site (8 bytes)
		inline const uintptr_t& InfiniteScrapHook = g_activeTable[35];
		// hook site (9 bytes)
		inline const uintptr_t& WeaponMaskCaptureHook = g_activeTable[36];
	}

	namespace ControlPanel
	{
		// ControlPanel*
		inline const uintptr_t& p_controlPanel = g_activeTable[37];
		// function: void __thiscall(ControlPanel*, GameObject*)
		inline const uintptr_t& SelectOne = g_activeTable[38];
		// function: void __thiscall(ControlPanel*)
		inline const uintptr_t& SelectNone = g_activeTable[39];
		// function: void __thiscall(ControlPanel*, GameObject*)
		inline const uintptr_t& SelectAdd = g_activeTable[40];
		// unsigned char* [13] (static table)
		inline const uintptr_t& CommandButtonMap = g_activeTable[41];
		// COMMAND_CONTROLS (static, 52 bytes)
		inline const uintptr_t& CommandControlsBegin = g_activeTable[42];
		// struct { const char* name; int pad; } [26] (static table)
		inline const uintptr_t& CommandNameTable = g_activeTable[43];
		// function: char __thiscall(void*)
		inline const uintptr_t& HudPaletteSelector = g_activeTable[44];
		// void* (static object)
		inline const uintptr_t& HudPaletteSelectorThis = g_activeTable[45];
		// hook site (10 bytes)
		inline const uintptr_t& ScrapPilotHudDrawHook = g_activeTable[46];
		// hook site (6 bytes)
		inline const uintptr_t& ScrapLabelColorHook = g_activeTable[47];
		// hook site (7 bytes)
		inline const uintptr_t& ScrapValueColorHook = g_activeTable[48];
		// hook site (7 bytes)
		inline const uintptr_t& PilotLabelColorHook = g_activeTable[49];
		// hook site (7 bytes)
		inline const uintptr_t& PilotValueColorHook = g_activeTable[50];
		// int*
		inline const uintptr_t& scrapLabelX = g_activeTable[51];
		// int*
		inline const uintptr_t& scrapLabelY = g_activeTable[52];
		// int*
		inline const uintptr_t& scrapValueX = g_activeTable[53];
		// int*
		inline const uintptr_t& scrapValueY = g_activeTable[54];
		// int*
		inline const uintptr_t& pilotLabelX = g_activeTable[55];
		// int*
		inline const uintptr_t& pilotLabelY = g_activeTable[56];
		// int*
		inline const uintptr_t& pilotValueX = g_activeTable[57];
		// int*
		inline const uintptr_t& pilotValueY = g_activeTable[58];
	}

	namespace Environment
	{
		// VECTOR_3D*
		inline const uintptr_t& gravityVector = g_activeTable[59];
		// int*
		inline const uintptr_t& timeOfDay = g_activeTable[60];
		// VECTOR_3D*
		inline const uintptr_t& sunDirection = g_activeTable[61];
		// function: void __cdecl(int hourOfDay)
		inline const uintptr_t& SetTimeOfDay = g_activeTable[62];
		// function: void __cdecl()
		inline const uintptr_t& RefreshTerrainMasterLight = g_activeTable[63];
		// function (SetFog wrapper)
		inline const uintptr_t& FogReset = g_activeTable[64];
		// uint8_t[3]* (R, G, B)
		inline const uintptr_t& TrnFogColor = g_activeTable[65];
		// code site (sky pass clear)
		inline const uintptr_t& SkyPassClearColour = g_activeTable[66];
		// IAT slot (.rdata)
		inline const uintptr_t& ViewportSetMaterialSchemeIat = g_activeTable[67];
		// call site (call [IAT])
		inline const uintptr_t& ViewportSchemeCallSite0 = g_activeTable[68];
		// call site (call [IAT])
		inline const uintptr_t& ViewportSchemeCallSite1 = g_activeTable[69];
		// call site (call [IAT])
		inline const uintptr_t& ViewportSchemeCallSite2 = g_activeTable[70];
		// data (LightningFeature singleton)
		inline const uintptr_t& LightningFeature = g_activeTable[71];
		// vftable (LightningFeature)
		inline const uintptr_t& LightningFeatureVftable = g_activeTable[72];
		// data (BoltSet globals)
		inline const uintptr_t& LightningBoltSet = g_activeTable[73];
		// function (thiscall LightningFeature::AddBoltEmitter(target))
		inline const uintptr_t& LightningAddBoltEmitter = g_activeTable[74];
		// function (thiscall LightningFeature::BoltInit(emitter))
		inline const uintptr_t& LightningBoltInit = g_activeTable[75];
		// data (int lavaMat)
		inline const uintptr_t& LavaMaterial = g_activeTable[76];
		// patch site (mulss xmm0, [0x8a295c]; disp32 at +4)
		inline const uintptr_t& LavaDamageScaleSite = g_activeTable[77];
		// data (ColorFade singleton)
		inline const uintptr_t& ColorFade = g_activeTable[78];
		// function (thiscall ColorFade::SetGlare(float amount))
		inline const uintptr_t& ColorFadeSetGlare = g_activeTable[79];
	}

	namespace GameObject
	{
		// function: handle __thiscall(GameObject*)
		inline const uintptr_t& GetHandle = g_activeTable[80];
		// uintptr_t (base of object table)
		inline const uintptr_t& GetObj_base = g_activeTable[81];
		// function: GameObject* __cdecl(handle)
		inline const uintptr_t& GetObjByHandle = g_activeTable[82];
		// function: void __thiscall(GameObject* this, GameObject* target), ret 4
		inline const uintptr_t& SetTarget = g_activeTable[83];
		// function: void __thiscall(GameObject*)
		inline const uintptr_t& SetAsUser = g_activeTable[84];
		// void*
		inline const uintptr_t& p_userObject = g_activeTable[85];
		// tagENTITY**
		inline const uintptr_t& user_entity_ptr = g_activeTable[86];
	}

	namespace GraphicsOptions
	{
		// bool*
		inline const uintptr_t& isFullscreen = g_activeTable[87];
		// int*
		inline const uintptr_t& uiScaling = g_activeTable[88];
	}

	namespace Multiplayer
	{
		// function: int __cdecl(void)
		inline const uintptr_t& IsNetGameFunction = g_activeTable[89];
		// bool*
		inline const uintptr_t& isNetGame = g_activeTable[90];
		// int*
		inline const uintptr_t& lives = g_activeTable[91];
		// uint8_t*
		inline const uintptr_t& myNetID = g_activeTable[92];
		// bool*
		inline const uintptr_t& showScoreboard = g_activeTable[93];
		// function: void()
		inline const uintptr_t& UpdateLives = g_activeTable[94];
		// patch site (2-byte je)
		inline const uintptr_t& BuildObjectSyncBranch = g_activeTable[95];
		// patch site (11 bytes)
		inline const uintptr_t& BuildObjectSyncCall = g_activeTable[96];
		// patch site (5 bytes)
		inline const uintptr_t& SkipStartingRecycler = g_activeTable[97];
		// void __cdecl(int killedTeam, int killerTeam, char reason, int flag)
		inline const uintptr_t& KillNotice = g_activeTable[98];
		// void* __cdecl(unsigned short id)
		inline const uintptr_t& FindNetPlayer = g_activeTable[99];
		// void* __thiscall(void*, int slot)
		inline const uintptr_t& NetPlayerData = g_activeTable[100];
		// const char* __thiscall(void*)
		inline const uintptr_t& NetPlayerName = g_activeTable[101];
		// unsigned int __thiscall(void*)
		inline const uintptr_t& NetPlayerPing = g_activeTable[102];
		// int __thiscall(void*)
		inline const uintptr_t& NetPlayerLoss = g_activeTable[103];
		// code identity anchor
		inline const uintptr_t& ScoreboardRowIdentity = g_activeTable[104];
		// function: GameObject* __cdecl(unsigned int networkId)
		inline const uintptr_t& DistributedObjectGetGameObject = g_activeTable[105];
		// function: void* __cdecl(void* previousPlayer)
		inline const uintptr_t& NextNetPlayer = g_activeTable[106];
		// void** (session object)
		inline const uintptr_t& NetSession = g_activeTable[107];
		// bool*
		inline const uintptr_t& deathmatch = g_activeTable[108];
		// bool*
		inline const uintptr_t& syncJoin = g_activeTable[109];
		// bool*
		inline const uintptr_t& sniperOption = g_activeTable[110];
		// bool*
		inline const uintptr_t& barracksOption = g_activeTable[111];
		// int*
		inline const uintptr_t& startLives = g_activeTable[112];
		// bool*
		inline const uintptr_t& commSatOption = g_activeTable[113];
		// bool*
		inline const uintptr_t& splinterOption = g_activeTable[114];
		// int*
		inline const uintptr_t& timeLimit = g_activeTable[115];
		// int*
		inline const uintptr_t& killLimit = g_activeTable[116];
	}

	namespace Ownership
	{
		// function: void __thiscall(DistributedObject* = GameObject+0x18)
		inline const uintptr_t& SetLocal = g_activeTable[117];
		// function: void __cdecl(AiMission*, GameObject*)
		inline const uintptr_t& AiProcessAttach = g_activeTable[118];
		// AiMission**
		inline const uintptr_t& p_currentMission = g_activeTable[119];
		// vftable (.rdata)
		inline const uintptr_t& NetProcess_vftable = g_activeTable[120];
	}

	namespace Ogre
	{
		// void** (BZR EXE absolute)
		inline const uintptr_t& terrain_masterlight = g_activeTable[121];
		// void** (BZR EXE absolute)
		inline const uintptr_t& sceneManagerStructure = g_activeTable[122];
		// VECTOR_3D*
		inline const uintptr_t& worldRenderOrigin = g_activeTable[123];
		// patch site (2 bytes of cmp dword ptr [terrain_masterlight],0)
		inline const uintptr_t& SunTeardownLightDestroy = g_activeTable[124];
		// hook site (8 bytes: push ebp; mov ebp,esp; mov eax,[sceneManagerStructure])
		inline const uintptr_t& RenderSceneTeardown = g_activeTable[125];
	}

	namespace Ordnance
	{
		// uintptr_t (base of OrdnanceClass list)
		inline const uintptr_t& OrdnanceClassList = g_activeTable[126];
		// function: Ordnance* __thiscall(OrdnanceClass*, Mat3*, OBJ76*)
		inline const uintptr_t& Build = g_activeTable[127];
		// float*
		inline const uintptr_t& coeffBallistic = g_activeTable[128];
		// hook site (8 bytes)
		inline const uintptr_t& VelocityInheritanceHook = g_activeTable[129];
		// hook site (6 bytes)
		inline const uintptr_t& CannonLeadPositionHook = g_activeTable[130];
		// patch site (6-byte jbe)
		inline const uintptr_t& CannonVelocityToleranceBranch = g_activeTable[131];
	}

	namespace PlayOption
	{
		// void*
		inline const uintptr_t& userProfilePtr = g_activeTable[132];
		// uint8_t*
		inline const uintptr_t& difficulty = g_activeTable[133];
	}

	namespace Objectives
	{
		// uint32_t*
		inline const uintptr_t& Count = g_activeTable[134];
		// GameObject*[32]
		inline const uintptr_t& Slots = g_activeTable[135];
	}

	namespace Radar
	{
		// uint8_t*
		inline const uintptr_t& state = g_activeTable[136];
		// float*
		inline const uintptr_t& scale = g_activeTable[137];
		// float*
		inline const uintptr_t& cockpitWireframeProjectionBase = g_activeTable[138];
		// int*
		inline const uintptr_t& cockpitWireframeProjectionRadius = g_activeTable[139];
		// float*
		inline const uintptr_t& radarLeftBase = g_activeTable[140];
		// int*
		inline const uintptr_t& radarLeft = g_activeTable[141];
		// int*
		inline const uintptr_t& radarBottom = g_activeTable[142];
		// float*
		inline const uintptr_t& commandPanelLeftBase = g_activeTable[143];
		// int*
		inline const uintptr_t& cockpitWireframeCenterX = g_activeTable[144];
		// int*
		inline const uintptr_t& cockpitWireframeCenterY = g_activeTable[145];
		// float*
		inline const uintptr_t& edgeMinX = g_activeTable[146];
		// float*
		inline const uintptr_t& edgeMaxX = g_activeTable[147];
		// float*
		inline const uintptr_t& edgeMinZ = g_activeTable[148];
		// float*
		inline const uintptr_t& edgeMaxZ = g_activeTable[149];
		// function: void __cdecl()
		inline const uintptr_t& RefreshCockpitWireframeAnchor = g_activeTable[150];
		// function: void __cdecl(int screenHeight)
		inline const uintptr_t& RefreshLayout = g_activeTable[151];
		// function: RuntimePath* __cdecl(const char* name)
		inline const uintptr_t& FindNamedPath = g_activeTable[152];
		// function: void __thiscall(void* self)
		inline const uintptr_t& RefreshEdgePathBounds = g_activeTable[153];
		// call site (call RefreshLayout)
		inline const uintptr_t& RefreshLayoutCallSite0 = g_activeTable[154];
		// call site (call RefreshLayout)
		inline const uintptr_t& RefreshLayoutCallSite1 = g_activeTable[155];
		// radar-only presentation instruction
		inline const uintptr_t& PresentationSine0 = g_activeTable[156];
		// radar-only presentation instruction
		inline const uintptr_t& PresentationCosine1 = g_activeTable[157];
		// radar-only presentation instruction
		inline const uintptr_t& PresentationSine2 = g_activeTable[158];
		// radar-only presentation instruction
		inline const uintptr_t& PresentationCosine3 = g_activeTable[159];
		// radar-only presentation instruction
		inline const uintptr_t& PresentationSine4 = g_activeTable[160];
		// radar-only presentation instruction
		inline const uintptr_t& PresentationCosine5 = g_activeTable[161];
		// radar-only presentation instruction
		inline const uintptr_t& PresentationProject6 = g_activeTable[162];
		// radar-only presentation instruction
		inline const uintptr_t& PresentationBackdrop7 = g_activeTable[163];
		// radar-only presentation instruction
		inline const uintptr_t& PresentationSine8 = g_activeTable[164];
		// radar-only presentation instruction
		inline const uintptr_t& PresentationCosine9 = g_activeTable[165];
		// radar-only presentation instruction
		inline const uintptr_t& PresentationProject10 = g_activeTable[166];
		// radar-only presentation instruction
		inline const uintptr_t& PresentationSine11 = g_activeTable[167];
		// radar-only presentation instruction
		inline const uintptr_t& PresentationCosine12 = g_activeTable[168];
		// radar-only presentation instruction
		inline const uintptr_t& PresentationProject13 = g_activeTable[169];
		// radar-only presentation instruction
		inline const uintptr_t& PresentationProject14 = g_activeTable[170];
		// radar-only presentation instruction
		inline const uintptr_t& PresentationProject15 = g_activeTable[171];
		// radar-only presentation instruction
		inline const uintptr_t& PresentationProject16 = g_activeTable[172];
		// radar-only presentation instruction
		inline const uintptr_t& PresentationProject17 = g_activeTable[173];
		// radar-only presentation instruction
		inline const uintptr_t& PresentationProject18 = g_activeTable[174];
		// radar-only presentation instruction
		inline const uintptr_t& PresentationProject19 = g_activeTable[175];
		// int*
		inline const uintptr_t& showRadar = g_activeTable[176];
		// function: void __cdecl(const int* xy, int count, uint32_t argb)
		inline const uintptr_t& DrawLineStrip = g_activeTable[177];
		// function: void __cdecl(void* viewport, int x1,int y1,int x2,int y2,uint32_t color,int mode)
		inline const uintptr_t& DrawLine = g_activeTable[178];
		// function: void __thiscall(void*)
		inline const uintptr_t& DrawTerrain = g_activeTable[179];
		// call site
		inline const uintptr_t& TerrainDrawCall = g_activeTable[180];
		// call site
		inline const uintptr_t& HeightDrawCall = g_activeTable[181];
		// float*
		inline const uintptr_t& drawDepth = g_activeTable[182];
		// function: void __cdecl(const void* materialReference, float depth)
		inline const uintptr_t& TexturedBegin = g_activeTable[183];
		// function: void __cdecl(void* viewport, const float* verts, int count, uint32_t argb)
		inline const uintptr_t& TexturedFan = g_activeTable[184];
		// function: void __cdecl()
		inline const uintptr_t& TexturedEnd = g_activeTable[185];
		// function: int __cdecl(int)
		inline const uintptr_t& RenderLive = g_activeTable[186];
		// code reference
		inline const uintptr_t& CompassLoopExit = g_activeTable[187];
	}

	namespace Reticle
	{
		// int*
		inline const uintptr_t& groundHit = g_activeTable[188];
		// GameObject**
		inline const uintptr_t& selectObject = g_activeTable[189];
		// float*
		inline const uintptr_t& angle = g_activeTable[190];
		// VECTOR_3D*
		inline const uintptr_t& position = g_activeTable[191];
		// float*
		inline const uintptr_t& range = g_activeTable[192];
		// int*
		inline const uintptr_t& object = g_activeTable[193];
		// MAT_3D*
		inline const uintptr_t& matrix = g_activeTable[194];
	}

	namespace Satellite
	{
		// bool*
		inline const uintptr_t& state = g_activeTable[195];
		// VECTOR_3D*
		inline const uintptr_t& cursorPos = g_activeTable[196];
		// VECTOR_3D*
		inline const uintptr_t& camPos = g_activeTable[197];
		// VECTOR_3D*
		inline const uintptr_t& clickPos = g_activeTable[198];
		// float*
		inline const uintptr_t& panSpeed = g_activeTable[199];
		// float*
		inline const uintptr_t& minZoom = g_activeTable[200];
		// float*
		inline const uintptr_t& maxZoom = g_activeTable[201];
		// float*
		inline const uintptr_t& zoom = g_activeTable[202];
	}

	namespace SoundOptions
	{
		// uint8_t*
		inline const uintptr_t& soundStruct1 = g_activeTable[203];
	}

	namespace SmallCalls
	{
		// function: void __cdecl(int color, const char* text)
		inline const uintptr_t& ChatMessageAdd = g_activeTable[204];
		// function: void __cdecl(void* box, const char* text)
		inline const uintptr_t& MessageBoxAdd = g_activeTable[205];
		// function: void __cdecl(void* box, const char* text, uint32_t colour)
		inline const uintptr_t& MessageBoxAddColoured = g_activeTable[206];
		// void** (message box object pointer; NULL before the HUD message box exists)
		inline const uintptr_t& MessageBoxPointer = g_activeTable[207];
		// int32_t* (nonzero lets the sender-0 message path run)
		inline const uintptr_t& MessageGate = g_activeTable[208];
		// const char** (.data, initially -> "bail.wav" at 0x008782A0)
		inline const uintptr_t& EjectSoundName = g_activeTable[209];
		// code: push imm32 (5 bytes, imm -> "jump.wav" at 0x008783A0)
		inline const uintptr_t& HopOutSoundPush = g_activeTable[210];
		// function: int __cdecl(void) (returns 0/1 in eax)
		inline const uintptr_t& SatelliteAvailable = g_activeTable[211];
		// function: void __cdecl(GameObject* craft, int unitMsg, int unused)
		inline const uintptr_t& UnitSay = g_activeTable[212];
		// function: const char* __cdecl(GameObject* craft, int unitMsg)
		inline const uintptr_t& UnitMsgFilename = g_activeTable[213];
		// function: bool __cdecl(const char* name, void* owner, unsigned priority)
		inline const uintptr_t& UnitVoQueue = g_activeTable[214];
		// function: void __cdecl(int)
		inline const uintptr_t& UnitVoKillQueue = g_activeTable[215];
		// void** (head of the QueueCB list; NULL when nothing is playing or queued)
		inline const uintptr_t& UnitVoQueueHead = g_activeTable[216];
		// function: OBJ76* __thiscall(GameObject* this) (Building vtable slot 10)
		inline const uintptr_t& GameObjectGetHitch = g_activeTable[217];
		// code: jne rel8 (2 bytes, 75 0F)
		inline const uintptr_t& MapBorderAiProcessBranch = g_activeTable[218];
	}

	namespace SaveGame
	{
		// function (native mission save)
		inline const uintptr_t& SaveGame = g_activeTable[219];
		// function: slot-save wrapper around SaveGame
		inline const uintptr_t& SaveShellGame = g_activeTable[220];
		// char[] (save description buffer)
		inline const uintptr_t& saveGameDesc = g_activeTable[221];
		// char[0x1000] (engine save directory)
		inline const uintptr_t& saveDirectory = g_activeTable[222];
		// uint8_t* (bool; decoded at runtime, verification entry)
		inline const uintptr_t& missionSave = g_activeTable[223];
		// uint8_t* (bool; decoded at runtime, verification entry)
		inline const uintptr_t& binarySave = g_activeTable[224];
		// int32_t* (-binarysave option; decoded at runtime, verification entry)
		inline const uintptr_t& binarySaveSwitch = g_activeTable[225];
	}

	namespace AiTargetSelect
	{
		// function: float __cdecl(const float* vector)
		inline const uintptr_t& VectorMagnitude = g_activeTable[226];
		// function: GameObject* __thiscall(void* process, float* rangeLimit)
		inline const uintptr_t& OffensiveProcess_ChooseAttackTarget = g_activeTable[227];
		// function: GameObject* __thiscall(void* process, float* rangeLimit)
		inline const uintptr_t& ScoutProcess_ChooseAttackTarget = g_activeTable[228];
		// call site (call VectorMagnitude)
		inline const uintptr_t& ScoreCall0 = g_activeTable[229];
		// call site (call VectorMagnitude)
		inline const uintptr_t& ScoreCall1 = g_activeTable[230];
		// call site (call VectorMagnitude)
		inline const uintptr_t& ScoreCall2 = g_activeTable[231];
		// call site (call VectorMagnitude)
		inline const uintptr_t& ScoreCall3 = g_activeTable[232];
		// call site (call VectorMagnitude)
		inline const uintptr_t& ScoreCall4 = g_activeTable[233];
		// call site (call VectorMagnitude)
		inline const uintptr_t& ScoreCall5 = g_activeTable[234];
		// vftable (.rdata)
		inline const uintptr_t& WingmanProcess_vftable = g_activeTable[235];
		// vftable (.rdata)
		inline const uintptr_t& RocketTankProcess_vftable = g_activeTable[236];
		// vftable (.rdata)
		inline const uintptr_t& TankProcess_vftable = g_activeTable[237];
		// vftable (.rdata)
		inline const uintptr_t& BomberProcess_vftable = g_activeTable[238];
		// vftable (.rdata)
		inline const uintptr_t& ScoutProcess_vftable = g_activeTable[239];
		// vftable (.rdata)
		inline const uintptr_t& RocketTankEnemy_vftable = g_activeTable[240];
		// vftable (.rdata)
		inline const uintptr_t& RocketTankFriend_vftable = g_activeTable[241];
		// vftable (.rdata)
		inline const uintptr_t& TankEnemy_vftable = g_activeTable[242];
		// vftable (.rdata)
		inline const uintptr_t& TankFriend_vftable = g_activeTable[243];
		// vftable (.rdata)
		inline const uintptr_t& BomberEnemy_vftable = g_activeTable[244];
		// vftable (.rdata)
		inline const uintptr_t& BomberFriend_vftable = g_activeTable[245];
		// vftable (.rdata)
		inline const uintptr_t& ScoutEnemy_vftable = g_activeTable[246];
		// vftable (.rdata)
		inline const uintptr_t& ScoutFriend_vftable = g_activeTable[247];
	}

	namespace ShotConvergence
	{
		// vftable slot (.rdata, uintptr_t)
		inline const uintptr_t& Wingman_UpdateWeaponAimSlot = g_activeTable[248];
		// vftable slot (.rdata, uintptr_t)
		inline const uintptr_t& TurretCraft_UpdateWeaponAimSlot = g_activeTable[249];
		// function: void __thiscall(GameObject*, float)
		inline const uintptr_t& TurretCraft_UpdateWeaponAim = g_activeTable[250];
		// function: void __thiscall(GameObject*, float)
		inline const uintptr_t& Walker_UpdateWeaponAim = g_activeTable[251];
		// function: Weapon* __thiscall(void* carrier, int slot)
		inline const uintptr_t& Carrier_GetWeapon = g_activeTable[252];
		// function: void __cdecl(OBJ76*, MAT_3D*)
		inline const uintptr_t& RefreshWeaponTransform = g_activeTable[253];
	}

	namespace Callbacks
	{
		// hook site (6 bytes)
		inline const uintptr_t& BulletInitHook = g_activeTable[254];
		// hook site (6 bytes)
		inline const uintptr_t& BulletHitHook = g_activeTable[255];
		// hook site (6 bytes)
		inline const uintptr_t& AddScrapHook = g_activeTable[256];
		// hook site (7 bytes: call IsNetGame rel32; test eax,eax)
		inline const uintptr_t& PreGetInHook = g_activeTable[257];
		// code label (same stack depth as PreGetInHook)
		inline const uintptr_t& PreGetInVeto = g_activeTable[258];
		// hook site (7 bytes: mov ecx,[ebp-0x60]; push ecx; mov edx,[ebp-0x5C])
		inline const uintptr_t& PrePickupPowerupHook = g_activeTable[259];
		// code label (same stack depth as PrePickupPowerupHook before its push)
		inline const uintptr_t& PrePickupPowerupVeto = g_activeTable[260];
		// hook site (8 bytes: mov ecx,[ebp+8]; mov edx,[ecx]; mov ecx,[ebp+8])
		inline const uintptr_t& PreSnipeHook = g_activeTable[261];
		// code label (same stack depth as PreSnipeHook)
		inline const uintptr_t& PreSnipeVeto = g_activeTable[262];
		// hook site (8 bytes)
		inline const uintptr_t& KillMessageHook = g_activeTable[263];
	}

	namespace DeathCamera
	{
		// hook site (5 bytes: call rel32 to CameraPush)
		inline const uintptr_t& ExplodePilotPushCameraCall = g_activeTable[264];
		// hook site (5 bytes: call rel32 to CameraSetFreeEye, cdecl 1 arg, caller pops)
		inline const uintptr_t& ExplodePilotSetViewCall = g_activeTable[265];
		// function: int __cdecl(void)
		inline const uintptr_t& CameraPush = g_activeTable[266];
		// function: void __cdecl(void* renderBridge)
		inline const uintptr_t& CameraSetFreeEye = g_activeTable[267];
		// int32 (.data)
		inline const uintptr_t& CameraMode = g_activeTable[268];
		// void* (.data)
		inline const uintptr_t& CameraAttachedBridge = g_activeTable[269];
	}

	namespace ScreenFlash
	{
		// hook site (6 bytes: mov ecx, colorFade; the call opcode; the rel32 after it is left alone)
		inline const uintptr_t& CraftDamageFlashSite = g_activeTable[270];
		// hook site (6 bytes: mov ecx, colorFade; the call opcode; the rel32 after it is left alone)
		inline const uintptr_t& CraftHeatFlashSite = g_activeTable[271];
		// hook site (6 bytes: mov ecx, colorFade; the call opcode; the rel32 after it is left alone)
		inline const uintptr_t& PersonDamageFlashSite = g_activeTable[272];
	}

	namespace StatusHud
	{
		// hook site (5 bytes: call rel32; cdecl, caller pops)
		inline const uintptr_t& WeaponRowPlateSite = g_activeTable[273];
		// hook site (5 bytes: call rel32; cdecl, caller pops)
		inline const uintptr_t& WeaponIconSite = g_activeTable[274];
		// hook site (5 bytes: call rel32; cdecl, caller pops)
		inline const uintptr_t& WeaponNameSite = g_activeTable[275];
		// hook site (5 bytes: call rel32; cdecl, caller pops)
		inline const uintptr_t& HullLabelSite = g_activeTable[276];
		// hook site (5 bytes: call rel32; cdecl, caller pops)
		inline const uintptr_t& HullBarSite = g_activeTable[277];
		// hook site (5 bytes: call rel32; cdecl, caller pops)
		inline const uintptr_t& AmmoLabelSite = g_activeTable[278];
		// hook site (5 bytes: call rel32; cdecl, caller pops)
		inline const uintptr_t& AmmoBarSite = g_activeTable[279];
		// hook site (5 bytes: call rel32; cdecl, caller pops)
		inline const uintptr_t& AmmoShotsTextSite = g_activeTable[280];
		// hook site (5 bytes: call rel32; cdecl, caller pops)
		inline const uintptr_t& AmmoCostMarkSite1 = g_activeTable[281];
		// hook site (5 bytes: call rel32; cdecl, caller pops)
		inline const uintptr_t& AmmoCostMarkSite2 = g_activeTable[282];
		// hook site (5 bytes: call rel32; cdecl, caller pops)
		inline const uintptr_t& AmmoCostMarkSite3 = g_activeTable[283];
		// radar-independent scrap display branch site
		inline const uintptr_t& ScrapDrawBegin = g_activeTable[284];
		// code: resume at pilot layout computation
		inline const uintptr_t& ScrapDrawResume = g_activeTable[285];
		// pilot display block boundary (11 bytes)
		inline const uintptr_t& PilotDrawBegin = g_activeTable[286];
		// common draw-function cookie epilogue
		inline const uintptr_t& PilotDrawResume = g_activeTable[287];
	}

	namespace Turbo
	{
		// hook site (6 bytes)
		inline const uintptr_t& TurboPatchBegin = g_activeTable[288];
		// disp32 operand (float*)
		inline const uintptr_t& TurboToleranceOperand = g_activeTable[289];
		// disp32 operand (float*)
		inline const uintptr_t& TurboGateOperand = g_activeTable[290];
	}

	namespace PersonRuntime
	{
		// function: void __thiscall(Person*, float)
		inline const uintptr_t& PersonSimulate = g_activeTable[291];
		// float[12] (.data, read/write)
		inline const uintptr_t& PersonAnimEndTimeTable = g_activeTable[292];
		// float[12] (.data, read/write)
		inline const uintptr_t& PersonAnimFirstPersonRateTable = g_activeTable[293];
		// const char*[12] (.data, read/write)
		inline const uintptr_t& PersonAnimNameTable = g_activeTable[294];
		// float[12] (.data, read/write)
		inline const uintptr_t& PersonAnimWorldRateTable = g_activeTable[295];
	}

	namespace PlayerInput
	{
		// int8_t* (.data, level)
		inline const uintptr_t& WeaponFireHeld = g_activeTable[296];
		// int8_t* (.data, level)
		inline const uintptr_t& WeaponFireAutoHeld = g_activeTable[297];
		// code (UserProcess::Execute fire-byte read)
		inline const uintptr_t& WeaponFireHeldRead = g_activeTable[298];
		// code (UserProcess::Execute auto-fire-byte read)
		inline const uintptr_t& WeaponFireAutoHeldRead = g_activeTable[299];
		// function: void __thiscall(UserProcess*)
		inline const uintptr_t& UserProcessExecute = g_activeTable[300];
		// code (UserProcess USER_CTRL disabled-input clear)
		inline const uintptr_t& UserControlClearRead = g_activeTable[301];
		// uint8_t[56] (USER_CTRL)
		inline const uintptr_t& UserControls = g_activeTable[302];
	}

	namespace Soundtrack
	{
		// void (__cdecl*)(int,int,int,int)
		inline const uintptr_t& SelectTrack = g_activeTable[303];
		// void (__cdecl*)()
		inline const uintptr_t& Start = g_activeTable[304];
		// void (__cdecl*)()
		inline const uintptr_t& Stop = g_activeTable[305];
		// void (__cdecl*)()
		inline const uintptr_t& Pause = g_activeTable[306];
		// void (__cdecl*)()
		inline const uintptr_t& Resume = g_activeTable[307];
		// int (__cdecl*)(const char*)
		inline const uintptr_t& ResourceSize = g_activeTable[308];
		// int*
		inline const uintptr_t& SelectedTrack = g_activeTable[309];
		// int*
		inline const uintptr_t& OggSlot = g_activeTable[310];
		// int*
		inline const uintptr_t& Started = g_activeTable[311];
		// int*
		inline const uintptr_t& Paused = g_activeTable[312];
		// IDirectSoundBuffer* (__cdecl*)(int)
		inline const uintptr_t& GetDSBuffer = g_activeTable[313];
	}

	namespace Terrain
	{
		// function: double __cdecl(double x, double z)
		inline const uintptr_t& HeightAt = g_activeTable[314];
	}

	namespace Pathing
	{
		// uint8_t**
		inline const uintptr_t& CellArray = g_activeTable[315];
		// uint8_t**
		inline const uintptr_t& RegionArray = g_activeTable[316];
		// int32_t*
		inline const uintptr_t& MinX = g_activeTable[317];
		// int32_t*
		inline const uintptr_t& MaxX = g_activeTable[318];
		// int32_t*
		inline const uintptr_t& MinZ = g_activeTable[319];
		// int32_t*
		inline const uintptr_t& MaxZ = g_activeTable[320];
		// float*
		inline const uintptr_t& GridScale = g_activeTable[321];
		// void* (__cdecl*)(float x0, float z0, float x1, float z1, int mode, int team)
		inline const uintptr_t& FindPath = g_activeTable[322];
		// void (__thiscall*)(void* plan, int flags)
		inline const uintptr_t& PlanDtor = g_activeTable[323];
		// uint8_t***
		inline const uintptr_t& AiRoot = g_activeTable[324];
		// int32_t*
		inline const uintptr_t& AiOriginX = g_activeTable[325];
		// int32_t*
		inline const uintptr_t& AiOriginZ = g_activeTable[326];
	}

	namespace MissionPaths
	{
		// function: void* __thiscall(void* path, const char* label, int count)
		inline const uintptr_t& Ctor = g_activeTable[327];
		// std::list<AiPath*>* (MSVC 2013: _Myhead @+0, node {_Next @+0, _Prev @+4, _Myval @+8})
		inline const uintptr_t& PathList = g_activeTable[328];
	}

	namespace Time
	{
		// float*
		inline const uintptr_t& SimTimeSeconds = g_activeTable[329];
		// int32_t*
		inline const uintptr_t& Paused = g_activeTable[330];
	}

	namespace ChunkEffect
	{
		// function: void __thiscall(ChunkEffect*, OBJ76* root, const float* velocity, uint8_t preserve)
		inline const uintptr_t& FullFragmentObject = g_activeTable[331];
	}

	namespace MobileArtillery
	{
		// vftable (.rdata)
		inline const uintptr_t& ArtilleryFriendVtable = g_activeTable[332];
		// vftable (.rdata)
		inline const uintptr_t& ArtilleryEnemyVtable = g_activeTable[333];
		// function: void __thiscall(void* process)
		inline const uintptr_t& DoAttack = g_activeTable[334];
		// function: void __thiscall(void* process)
		inline const uintptr_t& CleanAttack = g_activeTable[335];
		// function: bool __thiscall(void* process, int state)
		inline const uintptr_t& ShouldAttack = g_activeTable[336];
		// function: bool __thiscall(void* process, int state)
		inline const uintptr_t& OffensiveShouldAttack = g_activeTable[337];
		// function: void __thiscall(void* process)
		inline const uintptr_t& RocketTankInitAttack = g_activeTable[338];
		// function: bool __thiscall(GameObject* me, GameObject* him)
		inline const uintptr_t& IsFriend = g_activeTable[339];
	}

	namespace PathBlock
	{
		// function: void __cdecl(GameObject*, bool block)
		inline const uintptr_t& BlockCells = g_activeTable[340];
		// hook site (5 bytes: call rel32 to BlockCells)
		inline const uintptr_t& ProcessBuildingsCall = g_activeTable[341];
		// hook site (5 bytes: call rel32 to BlockCells)
		inline const uintptr_t& AddObjectCall = g_activeTable[342];
		// hook site (5 bytes: call rel32 to BlockCells)
		inline const uintptr_t& DeleteObjectCall = g_activeTable[343];
		// hook site (5 bytes: call rel32 to BlockCells)
		inline const uintptr_t& DeployUnblockCallA = g_activeTable[344];
		// hook site (5 bytes: call rel32 to BlockCells)
		inline const uintptr_t& DeployUnblockCallB = g_activeTable[345];
		// hook site (5 bytes: call rel32 to BlockCells)
		inline const uintptr_t& DeployBlockCallA = g_activeTable[346];
		// hook site (5 bytes: call rel32 to BlockCells)
		inline const uintptr_t& DeployBlockCallB = g_activeTable[347];
		// hook site (5 bytes: call rel32 to BlockCells)
		inline const uintptr_t& DeployBlockCallC = g_activeTable[348];
		// function: bool __cdecl(int gridX, int gridZ)
		inline const uintptr_t& CellIsCliff = g_activeTable[349];
		// function: bool __cdecl(int gridX, int gridZ)
		inline const uintptr_t& CellIsSteep = g_activeTable[350];
		// function: bool __cdecl(int gridX, int gridZ)
		inline const uintptr_t& CellIsSlope = g_activeTable[351];
		// function: void __cdecl(float x0, float z0, float x1, float z1)
		inline const uintptr_t& InvalidateStrips = g_activeTable[352];
		// function: void __cdecl(OBJ76* root, float min[3], float max[3])
		inline const uintptr_t& ObjBoundingBox = g_activeTable[353];
		// function: bool(int) __cdecl(OBJ76*, int lod)
		inline const uintptr_t& GeoSelectLod = g_activeTable[354];
		// function: int __cdecl(const char* fileName)
		inline const uintptr_t& ResourceFileSize = g_activeTable[355];
		// function: ParameterDB* __thiscall(ParameterDB* self, const char* fileName)
		inline const uintptr_t& ParameterDbOpen = g_activeTable[356];
		// function: void __thiscall(ParameterDB* self)
		inline const uintptr_t& ParameterDbClose = g_activeTable[357];
		// function: const char* __thiscall(ParameterDB* self, uint32 sectionHash, uint32 keyHash)
		inline const uintptr_t& ParameterDbGetString = g_activeTable[358];
		// function: uint32 __cdecl(const char* text, uint32 seed)
		inline const uintptr_t& ParameterHash = g_activeTable[359];
		// uint8_t* (.data)
		inline const uintptr_t& CellTypeArray = g_activeTable[360];
		// int32
		inline const uintptr_t& GridMinX = g_activeTable[361];
		// int32
		inline const uintptr_t& GridMaxX = g_activeTable[362];
		// int32
		inline const uintptr_t& GridMinZ = g_activeTable[363];
		// int32
		inline const uintptr_t& GridMaxZ = g_activeTable[364];
		// float
		inline const uintptr_t& GridSize = g_activeTable[365];
		// float
		inline const uintptr_t& GridScale = g_activeTable[366];
		// std::map<GameObject*, Area> (MSVC: head node*, size)
		inline const uintptr_t& BuildingAreaMap = g_activeTable[367];
		// std::map<GameObject*, Area>
		inline const uintptr_t& PerimeterAreaMap = g_activeTable[368];
		// function: void __cdecl(GameObject*, const Vector* goal, float range, Vector* force)
		inline const uintptr_t& AddCliffForce = g_activeTable[369];
		// hook site (5 bytes: call rel32 to AddCliffForce)
		inline const uintptr_t& WallPushCallA = g_activeTable[370];
		// hook site (5 bytes: call rel32 to AddCliffForce)
		inline const uintptr_t& WallPushCallB = g_activeTable[371];
		// hook site (5 bytes: call rel32 to AddCliffForce)
		inline const uintptr_t& WallPushCallGoto = g_activeTable[372];
		// hook site (5 bytes: call rel32 to AddCliffForce)
		inline const uintptr_t& WallPushCallC = g_activeTable[373];
		// hook site (5 bytes: call rel32 to AddCliffForce)
		inline const uintptr_t& WallPushCallD = g_activeTable[374];
		// hook site (5 bytes: call rel32 to AddCliffForce)
		inline const uintptr_t& WallPushCallE = g_activeTable[375];
		// hook site (5 bytes: call rel32 to AddCliffForce)
		inline const uintptr_t& WallPushCallF = g_activeTable[376];
		// function: void __cdecl(double x, double z, float* height, float* normal)
		inline const uintptr_t& HeightAndNormal = g_activeTable[377];
		// function: int __cdecl(int cx, int cz, double x, double y, double z, float dx, float dy, float dz, float* t, float* normal)
		inline const uintptr_t& TerrainCellHit = g_activeTable[378];
		// hook site (5 bytes: call rel32)
		inline const uintptr_t& ShellHeightCall = g_activeTable[379];
		// hook site (5 bytes: call rel32)
		inline const uintptr_t& FloorHeightCall = g_activeTable[380];
		// hook site (5 bytes: call rel32)
		inline const uintptr_t& CellHitCallA = g_activeTable[381];
		// hook site (5 bytes: call rel32)
		inline const uintptr_t& CellHitCallB = g_activeTable[382];
		// hook site (5 bytes: call rel32)
		inline const uintptr_t& CellHitCallC = g_activeTable[383];
		// hook site (5 bytes: call rel32)
		inline const uintptr_t& CellHitCallD = g_activeTable[384];
		// function: int __cdecl(int gridX, int gridZ)
		inline const uintptr_t& GridHeightRaw = g_activeTable[385];
		// function: void __cdecl(int gridX0, int gridZ0, int gridX1, int gridZ1)
		inline const uintptr_t& TerrainChanged = g_activeTable[386];
		// hook site (5 bytes: call rel32)
		inline const uintptr_t& DrawHeightCallA = g_activeTable[387];
		// hook site (5 bytes: call rel32)
		inline const uintptr_t& DrawHeightCallB = g_activeTable[388];
		// patch site (12 bytes)
		inline const uintptr_t& DrawHeightScaleA = g_activeTable[389];
		// patch site (12 bytes)
		inline const uintptr_t& DrawHeightScaleB = g_activeTable[390];
		// function: void* __cdecl(void* unit, float x, float z)
		inline const uintptr_t& PlanUnitPath = g_activeTable[391];
		// hook site (5 bytes: call rel32)
		inline const uintptr_t& PlanCallA = g_activeTable[392];
		// hook site (5 bytes: call rel32)
		inline const uintptr_t& PlanCallB = g_activeTable[393];
		// hook site (5 bytes: call rel32)
		inline const uintptr_t& PlanCallC = g_activeTable[394];
		// code: mov eax, [edx+1Ch]; call eax (5 bytes)
		inline const uintptr_t& AiStepCall = g_activeTable[395];
		// code: call rel32
		inline const uintptr_t& ModelHitCall = g_activeTable[396];
		// function: int __cdecl(float x, y, z, dx, dy, dz, const Collision*, float t, OBJ76** part, float* tOut, float* normal, float radius, int useMesh)
		inline const uintptr_t& ModelHit = g_activeTable[397];
		// code: call rel32
		inline const uintptr_t& SightCall = g_activeTable[398];
		// function: int __cdecl(double x, double y, double z, float dx, float dy, float dz, float* t, float* normal)
		inline const uintptr_t& TerrainRay = g_activeTable[399];
		// code: call rel32
		inline const uintptr_t& ClearShotCall = g_activeTable[400];
		// bool __cdecl(const float* from, const float* direction, float* t, float* out, GameObject* object, float radius)
		inline const uintptr_t& ShotBlocked = g_activeTable[401];
	}

	namespace Plant
	{
		// hook site (6 bytes: push ebp; mov ebp,esp; sub esp,0x2C)
		inline const uintptr_t& ClsnSounds = g_activeTable[402];
		// hook site (9 bytes: push ebp; mov ebp,esp; sub esp,0xD0)
		inline const uintptr_t& OrdnanceHit = g_activeTable[403];
		// hook site (10 bytes: cmp dword ptr [eax+0x8028], 0x400)
		inline const uintptr_t& CreateChunkletPoolCheck = g_activeTable[404];
		// hook site (9 bytes: push ebp; mov ebp,esp; sub esp,0x124)
		inline const uintptr_t& BuildingExplode = g_activeTable[405];
		// function: void __cdecl(OBJ76* obj, uint32 flags)
		inline const uintptr_t& ObjSetFlag = g_activeTable[406];
		// function: void __cdecl(OBJ76* obj)
		inline const uintptr_t& RemoveLightSource = g_activeTable[407];
		// function: ExplosionClass* __cdecl(uint32 nameLo, uint32 nameHi)
		inline const uintptr_t& ExplosionFind = g_activeTable[408];
		// function: void __thiscall(ExplosionClass* self, MAT_3D* transform, OBJ76* owner), ret 8
		inline const uintptr_t& ExplosionBuild = g_activeTable[409];
		// function: void __cdecl(VECTOR_3D* position, int count)
		inline const uintptr_t& MakeScrapField = g_activeTable[410];
		// function: bool __thiscall(ParameterDB* self, uint32 sectionHash, uint32 keyHash, bool* out, bool defaultValue), ret 0x10
		inline const uintptr_t& ParameterDbGetBool = g_activeTable[411];
		// hook site (6 bytes: push ebp; mov ebp,esp; sub esp,0x0C)
		inline const uintptr_t& SetDamageFlags = g_activeTable[412];
		// hook site (6 bytes: mov [ebp-0x154], edx)
		inline const uintptr_t& RadarGatherObject = g_activeTable[413];
		// code reference (loop continue: iterator ++)
		inline const uintptr_t& RadarGatherNext = g_activeTable[414];
		// hook site (6 bytes: mov [ebp-0x150], edx)
		inline const uintptr_t& MapRadarGatherObject = g_activeTable[415];
		// code reference (loop continue: iterator ++)
		inline const uintptr_t& MapRadarGatherNext = g_activeTable[416];
		// hook site (6 bytes: mov [ebp-0x14], edx; mov ecx, [ebp-0x14])
		inline const uintptr_t& ClickedOnObject = g_activeTable[417];
		// code reference (loop continue: iterator ++)
		inline const uintptr_t& ClickedOnNext = g_activeTable[418];
		// function: uint32 __thiscall(GameObject* this)
		inline const uintptr_t& GameObjectGetObjFlags = g_activeTable[419];
		// call site (5 bytes: call GameObjectGetObjFlags)
		inline const uintptr_t& FindTargetFlagsCall = g_activeTable[420];
		// call site (5 bytes: call GameObjectGetObjFlags)
		inline const uintptr_t& ValidateTargetFlagsCall = g_activeTable[421];
		// call site (5 bytes: call GameObjectGetObjFlags)
		inline const uintptr_t& SightObjectFlagsCall = g_activeTable[422];
		// function: void __thiscall(ControlPanel* this, AiCommand cmd, GameObject* obj), ret 8
		inline const uintptr_t& ControlPanelSetCommandObject = g_activeTable[423];
		// function: void __thiscall(ControlPanel* this, AiCommand cmd, VECTOR_3D* pos), ret 8
		inline const uintptr_t& ControlPanelSetCommandPosition = g_activeTable[424];
		// call site (5 bytes: call ControlPanelSetCommandObject)
		inline const uintptr_t& ReticleSetCommandCall = g_activeTable[425];
	}

	namespace BettyVoice
	{
		// function: void __thiscall(BettyVoice*, GameObject*)
		inline const uintptr_t& AmmoWarning = g_activeTable[426];
		// BettyVoice (global object)
		inline const uintptr_t& bettyVoice = g_activeTable[427];
	}

	namespace Craft
	{
		// hook site (8 bytes, mid-function)
		inline const uintptr_t& EffectiveDamageResistanceSite = g_activeTable[428];
	}

	namespace WeaponControl
	{
		// function: void __thiscall(Carrier*)
		inline const uintptr_t& UnTriggerAll = g_activeTable[429];
	}

	namespace VehicleControl
	{
		// function: void __thiscall(UnitProcess*)
		inline const uintptr_t& UnitProcessExecute = g_activeTable[430];
		// vftable*
		inline const uintptr_t& HoverCraftVtable = g_activeTable[431];
		// function: void __thiscall(Carrier*)
		inline const uintptr_t& FireSelected = g_activeTable[432];
		// function: void __thiscall(Carrier*, uint32_t)
		inline const uintptr_t& SetSelected = g_activeTable[433];
		// function: void __thiscall(Carrier*)
		inline const uintptr_t& FireSpecial = g_activeTable[434];
	}

	namespace SurfaceEffects
	{
		// function identity only: TurretCraft power-source refresh
		inline const uintptr_t& TurretPowerProbe = g_activeTable[435];
	}

	namespace ProducerEvents
	{
		// bool __thiscall(void*, void*)
		inline const uintptr_t& StartBuild = g_activeTable[436];
		// bool __thiscall(void*)
		inline const uintptr_t& CancelBuild = g_activeTable[437];
		// void* __thiscall(void*)
		inline const uintptr_t& FinishBuild = g_activeTable[438];
		// void* __thiscall(void*)
		inline const uintptr_t& ArmoryFinishBuild = g_activeTable[439];
		// bool __thiscall(void*)
		inline const uintptr_t& IsBusy = g_activeTable[440];
	}

	namespace PlayerIdentity
	{
		// void* __thiscall(void*, const void*, uint16, const char*, int)
		inline const uintptr_t& NetPlayerCreate = g_activeTable[441];
		// void* __thiscall(void*, const void*)
		inline const uintptr_t& UserIdFromSteam = g_activeTable[442];
		// void* __thiscall(void*, void*)
		inline const uintptr_t& UserIdToSteam = g_activeTable[443];
	}

	namespace Placement
	{
		// void* __cdecl(const char*)
		inline const uintptr_t& FindClass = g_activeTable[444];
		// void**[2]
		inline const uintptr_t& ClassList = g_activeTable[445];
		// Team*[16]
		inline const uintptr_t& TeamTable = g_activeTable[446];
		// const float* __thiscall(void*)
		inline const uintptr_t& ClassBounds = g_activeTable[447];
		// bool __cdecl(const float*, const MAT_3D*)
		inline const uintptr_t& CanBuildHere = g_activeTable[448];
		// double __cdecl(VECTOR_3D_LONG)
		inline const uintptr_t& FindFloor = g_activeTable[449];
		// void* __cdecl(int)
		inline const uintptr_t& TeamGet = g_activeTable[450];
		// bool __thiscall(void*, int)
		inline const uintptr_t& TeamIsAllied = g_activeTable[451];
		// code reference
		inline const uintptr_t& PowerPlantListReference = g_activeTable[452];
		// vector<void*> (begin,end,capacity)
		inline const uintptr_t& PowerPlantList = g_activeTable[453];
	}

	namespace ConstructionPreview
	{
		// int __thiscall(void*, const Vector*)
		inline const uintptr_t& GetCommand = g_activeTable[454];
		// code reference
		inline const uintptr_t& DisplayReference = g_activeTable[455];
		// code reference
		inline const uintptr_t& MatrixReference = g_activeTable[456];
		// void*
		inline const uintptr_t& Display = g_activeTable[457];
	}

	namespace TowerPower
	{
		// function: uint32 __cdecl(const float* pos, int team, uint32 prevPowerHandle)
		inline const uintptr_t& FindPowerSource = g_activeTable[458];
		// hook site (5 bytes: call rel32; cdecl, caller pops)
		inline const uintptr_t& CommTowerFindPowerCall = g_activeTable[459];
		// hook site (5 bytes: call rel32; cdecl, caller pops)
		inline const uintptr_t& ShieldTowerFindPowerCall = g_activeTable[460];
		// hook site (5 bytes: call rel32; cdecl, caller pops)
		inline const uintptr_t& GunTowerFindPowerCall = g_activeTable[461];
	}

	namespace UnitAggression
	{
		// hook site (8 bytes: movss [ecx+0x98], xmm0; ECX = UnitTask, XMM0 = effective difficulty)
		inline const uintptr_t& SkillStore = g_activeTable[462];
	}

	namespace CraftDeath
	{
		// function: void __thiscall(ParticleEffect* self, VECTOR_3D* pos, VECTOR_3D* vel), ret 8
		inline const uintptr_t& AddParticle = g_activeTable[463];
		// function: void __thiscall(FireballEffect* self, VECTOR_3D* pos, VECTOR_3D* vel), ret 8
		inline const uintptr_t& AddFireball = g_activeTable[464];
		// function: void __thiscall(ChunkEffect* self, VECTOR_3D* pos, VECTOR_3D* vel, uint8), ret 0xC
		inline const uintptr_t& CreateChunklet = g_activeTable[465];
		// anchor (6 bytes: mov [ebp-0x148], ecx)
		inline const uintptr_t& SimulateThisStore = g_activeTable[466];
		// patch site (5 bytes: call AddParticle)
		inline const uintptr_t& SimulateParticleCall = g_activeTable[467];
		// patch site (5 bytes: call AddFireball)
		inline const uintptr_t& SimulateFireballCall = g_activeTable[468];
		// patch site (5 bytes: call CreateChunklet)
		inline const uintptr_t& SimulateChunkletCall = g_activeTable[469];
		// anchor (6 bytes: mov [ebp-0xC4], ecx)
		inline const uintptr_t& ExplodeThisStore = g_activeTable[470];
		// patch site (5 bytes: call ExplosionClass::Build)
		inline const uintptr_t& ExplodeGroundBlastCall = g_activeTable[471];
		// patch site (5 bytes: call AddParticle)
		inline const uintptr_t& ExplodeParticleCall = g_activeTable[472];
		// patch site (5 bytes: call AddFireball)
		inline const uintptr_t& ExplodeFireballCall = g_activeTable[473];
		// patch site (5 bytes: call CreateChunklet)
		inline const uintptr_t& ExplodeChunkletCall = g_activeTable[474];
	}

	namespace InterfacePresentation
	{
		// function
		inline const uintptr_t& Sprite = g_activeTable[475];
		// function
		inline const uintptr_t& Font = g_activeTable[476];
		// function
		inline const uintptr_t& Fill = g_activeTable[477];
		// function
		inline const uintptr_t& Time = g_activeTable[478];
		// data
		inline const uintptr_t& Names = g_activeTable[479];
		// data
		inline const uintptr_t& Count = g_activeTable[480];
		// data
		inline const uintptr_t& Rows = g_activeTable[481];
		// data
		inline const uintptr_t& Mouse = g_activeTable[482];
		// data
		inline const uintptr_t& LabelPoints = g_activeTable[483];
		// data
		inline const uintptr_t& KeyWidth = g_activeTable[484];
		// data
		inline const uintptr_t& RowSideWidth = g_activeTable[485];
		// data
		inline const uintptr_t& Current = g_activeTable[486];
		// data
		inline const uintptr_t& Disabled = g_activeTable[487];
		// data
		inline const uintptr_t& Depth = g_activeTable[488];
		// call site
		inline const uintptr_t& SelectionFillCall = g_activeTable[489];
		// function
		inline const uintptr_t& Command = g_activeTable[490];
		// function
		inline const uintptr_t& Small = g_activeTable[491];
		// function
		inline const uintptr_t& Scale = g_activeTable[492];
		// data
		inline const uintptr_t& Rects = g_activeTable[493];
	}

	namespace UnitPerformance
	{
		// function: float __cdecl(float healthRatio)
		inline const uintptr_t& HealthPerformance = g_activeTable[494];
		// hook site (call rel32, 5 bytes)
		inline const uintptr_t& HoverCall = g_activeTable[495];
		// hook site (call rel32, 5 bytes)
		inline const uintptr_t& ProducerCall = g_activeTable[496];
		// hook site (call rel32, 5 bytes)
		inline const uintptr_t& ProducerDeployedCall = g_activeTable[497];
		// hook site (call rel32, 5 bytes)
		inline const uintptr_t& SavCall = g_activeTable[498];
		// hook site (call rel32, 5 bytes)
		inline const uintptr_t& TurretCraftCall = g_activeTable[499];
		// hook site (call rel32, 5 bytes)
		inline const uintptr_t& TurretTankDeployingCall = g_activeTable[500];
		// hook site (call rel32, 5 bytes)
		inline const uintptr_t& TurretTankDeployedCall = g_activeTable[501];
		// hook site (call rel32, 5 bytes)
		inline const uintptr_t& TurretTankPackingCall = g_activeTable[502];
		// hook site (call rel32, 5 bytes)
		inline const uintptr_t& TurretTankPackingAimCall = g_activeTable[503];
		// hook site (call rel32, 5 bytes)
		inline const uintptr_t& WalkerCall = g_activeTable[504];
	}

	namespace UnitEffects
	{
		// function: void __cdecl(OBJ76* node, uint32_t flags)
		inline const uintptr_t& ClearTreeFlags = g_activeTable[505];
	}
}
