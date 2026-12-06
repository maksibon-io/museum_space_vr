// Copyright 2026 NekrasovLE. All Rights Reserved.

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "UObject/Package.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Components/StaticMeshComponent.h"
#include "Sound/SoundWave.h"
#include "Haptics/HapticFeedbackEffect_Curve.h"
#include "SnapSocketComponent.h"
#include "SnapDynamicMeshComponent.h"
#include "SnapControllerComponent.h"
#include "PointSnapFunctionLibrary.h"
#include "PointSnapWorldSubsystem.h"
#include "SnapAssemblyGraph.h"
#include "SnapGhostPreviewManager.h"
#include "SnapSocketProfile.h"
#include "SnapInteractionMatrix.h"
#include "PointSnapSettings.h"
#include "SnapAssemblyPartInterface.h"
#include "SnapGrabbableInterface.h"
#include "Tests/SnapTestMockActor.h"

#if WITH_EDITOR
#include "Engine/SimpleConstructionScript.h"
#include "Engine/SCS_Node.h"
#include "Engine/BlueprintGeneratedClass.h"
#endif

#if WITH_DEV_AUTOMATION_TESTS

namespace PointSnapTestHelpers
{
	static UWorld* CreateTestWorld()
	{
		UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, FName(TEXT("PointSnapTestWorld")));
		if (World && GEngine)
		{
			FWorldContext& WorldContext = GEngine->CreateNewWorldContext(EWorldType::Game);
			WorldContext.SetCurrentWorld(World);
			World->InitializeActorsForPlay(FURL());
			World->BeginPlay();
		}
		return World;
	}

	static void DestroyTestWorld(UWorld* World)
	{
		if (World && GEngine)
		{
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
		}
	}

	static USnapSocketComponent* FindSocketByName(AActor* Actor, const FString& NamePart)
	{
		if (!Actor)
		{
			return nullptr;
		}
		TArray<USnapSocketComponent*> Sockets;
		Actor->GetComponents(Sockets);
		for (USnapSocketComponent* S : Sockets)
		{
			if (S && S->GetName().Contains(NamePart))
			{
				return S;
			}
		}
		return nullptr;
	}

	static AStaticMeshActor* SpawnTestPart(UWorld* World, const FVector& Location, const FVector& WorldScale, bool bSimulatePhysics = true)
	{
		AStaticMeshActor* Actor = World->SpawnActor<AStaticMeshActor>(AStaticMeshActor::StaticClass(), FTransform(FRotator::ZeroRotator, Location, FVector::OneVector));
		if (Actor && Actor->GetStaticMeshComponent())
		{
			Actor->SetMobility(EComponentMobility::Movable);
			UStaticMesh* CubeMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
			if (CubeMesh)
			{
				Actor->GetStaticMeshComponent()->SetStaticMesh(CubeMesh);
			}
			Actor->GetStaticMeshComponent()->SetWorldScale3D(WorldScale);
			Actor->GetStaticMeshComponent()->SetSimulatePhysics(bSimulatePhysics);
		}
		return Actor;
	}

	static USnapSocketProfile* CreateTestProfile(
		const TCHAR* ProfileName,
		bool bIsDirectional = true,
		float SnapRadius = 10.0f,
		float SearchRadius = 20.0f,
		ESocketRollMode RollMode = ESocketRollMode::Fixed,
		int32 RollSnapSteps = 4)
	{
		USnapSocketProfile* Profile = FindObject<USnapSocketProfile>(GetTransientPackage(), ProfileName);
		if (!Profile)
		{
			Profile = NewObject<USnapSocketProfile>(GetTransientPackage(), ProfileName);
		}
		Profile->bIsDirectional = bIsDirectional;
		Profile->SnapRadius = SnapRadius;
		Profile->SearchRadius = SearchRadius;
		Profile->RollMode = RollMode;
		Profile->RollSnapSteps = RollSnapSteps;
		return Profile;
	}

	static AStaticMeshActor* SpawnMultiSocketPart(
		UWorld* World,
		const FVector& Location,
		int32 SocketCount,
		bool bIsAssemblyBase = false,
		bool bTracking = false)
	{
		AStaticMeshActor* Actor = SpawnTestPart(World, Location, FVector::OneVector, false);
		USnapControllerComponent* Ctrl = NewObject<USnapControllerComponent>(Actor, TEXT("Controller"));
		Ctrl->bIsAssemblyBase = bIsAssemblyBase;
		Ctrl->bEnableAssemblyTracking = bTracking;
		Ctrl->RegisterComponent();

		USnapSocketProfile* BidirProfile = CreateTestProfile(TEXT("TestMultiSocketBidirProfile"), false);
		for (int32 i = 0; i < SocketCount; ++i)
		{
			FName SockName(*FString::Printf(TEXT("Socket_%d"), i));
			USnapSocketComponent* Sock = NewObject<USnapSocketComponent>(Actor, SockName);
			Sock->SocketProfile = BidirProfile;
			Sock->SocketRole = ESocketRole::Bidirectional;
			Sock->RegisterComponent();
		}
		return Actor;
	}

	static bool ConnectSockets(USnapSocketComponent* SocketA, USnapSocketComponent* SocketB)
	{
		if (!SocketA || !SocketB) return false;
		SocketA->SnapTo(SocketB);
		return SocketA->bIsOccupied && SocketB->bIsOccupied;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPointSnapSocketTransformAndGhostTest,
	"PointSnap.Math.SocketTransformAndGhostPositioning",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FPointSnapSocketTransformAndGhostTest::RunTest(const FString& Parameters)
{
	UWorld* World = PointSnapTestHelpers::CreateTestWorld();
	TestNotNull(TEXT("Test world created"), World);
	if (!World)
	{
		return false;
	}

	// 1. Self-contained programmatic test with non-uniform scale (0.15, 0.15, 0.40) and +-90 deg pitched sockets
	{
		USnapSocketProfile* EngineProfile = PointSnapTestHelpers::CreateTestProfile(TEXT("TestEngineProfile"));
		AStaticMeshActor* BaseEngine = PointSnapTestHelpers::SpawnTestPart(World, FVector::ZeroVector, FVector(0.15f, 0.15f, 0.15f), true);
		USnapSocketComponent* BaseSocket = NewObject<USnapSocketComponent>(BaseEngine, TEXT("SnapSocket"));
		BaseSocket->SetupAttachment(BaseEngine->GetRootComponent());
		BaseSocket->SetRelativeLocation(FVector(0.0f, 0.0f, 66.666667f));
		BaseSocket->SetRelativeRotation(FRotator(90.0f, 0.0f, 0.0f));
		BaseSocket->SetRelativeScale3D(FVector(40.0f, 40.0f, 40.0f));
		BaseSocket->SocketProfile = EngineProfile;
		BaseSocket->SocketRole = ESocketRole::Receiver;
		BaseSocket->RegisterComponent();

		AStaticMeshActor* OilBase = PointSnapTestHelpers::SpawnTestPart(World, FVector(0.0f, 0.0f, 35.0f), FVector(0.15f, 0.15f, 0.40f), true);
		USnapSocketComponent* OilEngineSocket = NewObject<USnapSocketComponent>(OilBase, TEXT("EngineSocket"));
		OilEngineSocket->SetupAttachment(OilBase->GetRootComponent());
		OilEngineSocket->SetRelativeLocation(FVector(2.314585f, 0.0f, -52.423965f));
		OilEngineSocket->SetRelativeRotation(FRotator(-90.0f, 0.0f, 0.0f));
		OilEngineSocket->SocketProfile = EngineProfile;
		OilEngineSocket->SocketRole = ESocketRole::Plug;
		OilEngineSocket->RegisterComponent();

		USnapControllerComponent* OilCtrl = NewObject<USnapControllerComponent>(OilBase, TEXT("SnapController"));
		OilCtrl->RegisterComponent();

		const FVector TargetSocketWorldLoc = BaseSocket->GetComponentLocation();
		const FTransform DockTransform = OilEngineSocket->CalculateDockingActorTransform(BaseSocket);

		// Base socket is at Z = 10.0, OilBase socket is 20.97 cm below OilBase center (-52.424 * 0.40 = -20.970).
		// Therefore, OilBase center MUST be at Z = 10.0 + 20.970 = 30.970 cm (NOT sunken at 10.0 or 17.86 cm!).
		TestTrue(
			FString::Printf(TEXT("Programmatic OilBase docked Z (%.3f) is ~30.97 cm, not sunken at Engine socket"), DockTransform.GetLocation().Z),
			FMath::IsNearlyEqual(DockTransform.GetLocation().Z, 30.97f, 0.1f)
		);

		OilCtrl->NotifyGrabbed();
		OilCtrl->TickComponent(0.016f, LEVELTICK_All, nullptr);

		TestTrue(TEXT("Programmatic OilBase found Engine candidate"), OilCtrl->bHasCandidate && OilCtrl->bCanSnap);
		TestTrue(
			TEXT("DesiredSnapTransform matches CalculateDockingActorTransform"),
			OilCtrl->DesiredSnapTransform.GetLocation().Equals(DockTransform.GetLocation(), 0.05f)
		);

		OilBase->SetActorTransform(DockTransform);
		const float SocketDistAfterDock = FVector::Dist(OilEngineSocket->GetComponentLocation(), TargetSocketWorldLoc);
		const float ForwardDot = FVector::DotProduct(OilEngineSocket->GetForwardVector(), BaseSocket->GetForwardVector());

		TestTrue(TEXT("Sockets meet flush after docking"), SocketDistAfterDock < 0.05f);
		TestTrue(TEXT("Sockets face directly opposite after docking"), ForwardDot <= -0.999f);

		// Verify RollMode::Stepped (4 steps = 90 deg increments) and RollMode::Free360
		EngineProfile->RollMode = ESocketRollMode::Stepped;
		EngineProfile->RollSnapSteps = 4;
		OilBase->SetActorRotation(FRotator(0.0f, 80.0f, 0.0f)); // ~80 deg yaw around vertical Z (socket X axis)
		const FTransform SteppedTransform = OilEngineSocket->CalculateDockingActorTransform(BaseSocket);
		const float SteppedYaw = FMath::UnwindDegrees(SteppedTransform.GetRotation().Rotator().Yaw);
		TestTrue(
			FString::Printf(TEXT("Stepped RollMode (4 steps) snaps 80 deg yaw to nearest 90 deg step (Actual=%.2f)"), FMath::Abs(SteppedYaw)),
			FMath::IsNearlyEqual(FMath::Abs(SteppedYaw), 90.0f, 1.0f)
		);

		EngineProfile->RollMode = ESocketRollMode::Free360;
		OilBase->SetActorRotation(FRotator(0.0f, 37.0f, 0.0f));
		const FTransform FreeRollTransform = OilEngineSocket->CalculateDockingActorTransform(BaseSocket);
		const FVector CurrentSocketUp = OilEngineSocket->GetComponentQuat().GetAxisZ();
		OilBase->SetActorTransform(FreeRollTransform);
		const FVector DockedSocketUp = OilEngineSocket->GetComponentQuat().GetAxisZ();
		TestTrue(
			TEXT("Free360 RollMode preserves arbitrary 37 deg roll orientation without twisting"),
			FVector::DotProduct(CurrentSocketUp, DockedSocketUp) >= 0.999f
		);

		// Verify holding the Plug rotated at any wrist angle within SearchRadius STILL shows the blue ghost,
		// while snapping (green ReadyToSnap ghost) enforces AngleToleranceDegrees via IsFacing!
		EngineProfile->SearchRadius = 60.0f;
		OilBase->SetActorLocationAndRotation(FVector(0.0f, 0.0f, 35.0f), FRotator(180.0f, 0.0f, 0.0f));
		OilCtrl->TickComponent(0.016f, LEVELTICK_All, nullptr);
		TestTrue(TEXT("Holding Plug rotated 180 deg in hand at 46cm socket distance within SearchRadius still shows blue ghost"), OilCtrl->bHasCandidate);
		TestFalse(TEXT("Holding Plug at 46cm outside SnapRadius and misaligned cannot snap"), OilCtrl->bCanSnap);

		OilBase->SetActorLocationAndRotation(FVector(0.0f, 0.0f, -5.0f), FRotator(180.0f, 0.0f, 0.0f));
		OilCtrl->TickComponent(0.016f, LEVELTICK_All, nullptr);
		TestTrue(TEXT("Holding Plug rotated 180 deg in hand within SnapRadius still shows blue ghost"), OilCtrl->bHasCandidate);
		TestFalse(TEXT("Holding Plug rotated 180 deg outside AngleToleranceDegrees blocks snapping (bCanSnap == false)"), OilCtrl->bCanSnap);

		OilBase->SetActorLocationAndRotation(FVector(-10.0f, 0.0f, 30.0f), FRotator(30.0f, 0.0f, 0.0f));
		OilCtrl->TickComponent(0.016f, LEVELTICK_All, nullptr);
		TestTrue(TEXT("Holding Plug tilted 30 deg within SnapRadius and 45 deg AngleToleranceDegrees shows green ghost and can snap"), OilCtrl->bHasCandidate && OilCtrl->bCanSnap);

		// Verify two-handed VR hold: when BOTH BaseEngine and OilBase are attached to the same APawn (VRPawn left & right controllers),
		// the ghost does NOT disappear!
		APawn* DummyVRPawn = World->SpawnActor<APawn>(APawn::StaticClass(), FTransform::Identity);
		if (DummyVRPawn)
		{
			USceneComponent* PawnRoot = NewObject<USceneComponent>(DummyVRPawn, TEXT("VROrigin"));
			DummyVRPawn->SetRootComponent(PawnRoot);
			PawnRoot->RegisterComponent();

			BaseEngine->AttachToComponent(PawnRoot, FAttachmentTransformRules::KeepWorldTransform);
			OilBase->SetActorLocationAndRotation(FVector(0.0f, 0.0f, 35.0f), FRotator::ZeroRotator);
			OilBase->AttachToComponent(PawnRoot, FAttachmentTransformRules::KeepWorldTransform);

			OilCtrl->TickComponent(0.016f, LEVELTICK_All, nullptr);
			TestTrue(TEXT("Ghost remains visible when both parts are held in hands of the same VRPawn"), OilCtrl->bHasCandidate && OilCtrl->bCanSnap);

			BaseEngine->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
			OilBase->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
			DummyVRPawn->Destroy();
		}

		// Verify holding the Receiver (BaseEngine) in hand near a Plug (OilBase) does NOT project an unwanted ghost onto the Plug!
		OilCtrl->NotifyDropped();
		OilBase->SetActorLocationAndRotation(FVector(0.0f, 0.0f, 35.0f), FRotator::ZeroRotator);
		USnapControllerComponent* BaseEngineCtrl = NewObject<USnapControllerComponent>(BaseEngine, TEXT("BaseEngineCtrl"));
		BaseEngineCtrl->RegisterComponent();
		BaseEngineCtrl->NotifyGrabbed();
		BaseEngineCtrl->TickComponent(0.016f, LEVELTICK_All, nullptr);
		TestFalse(TEXT("Holding Receiver part near Plug part does NOT project unwanted ghost onto Plug"), BaseEngineCtrl->bHasCandidate);

		BaseEngine->Destroy();
		OilBase->Destroy();
	}

	// 2. If project Blueprints BP_Engine and BP_OilBase are present, verify them directly as well
	UClass* EngineBPClass = StaticLoadClass(AActor::StaticClass(), nullptr, TEXT("/Game/Blueprints/BP_Engine.BP_Engine_C"), nullptr, LOAD_NoWarn, nullptr);
	UClass* OilBaseBPClass = StaticLoadClass(AActor::StaticClass(), nullptr, TEXT("/Game/Blueprints/BP_OilBase.BP_OilBase_C"), nullptr, LOAD_NoWarn, nullptr);

	if (EngineBPClass && OilBaseBPClass)
	{
		AActor* EngineActor = World->SpawnActor<AActor>(EngineBPClass, FTransform(FRotator::ZeroRotator, FVector::ZeroVector));
		AActor* OilBaseActor = World->SpawnActor<AActor>(OilBaseBPClass, FTransform(FRotator::ZeroRotator, FVector(0.0f, 0.0f, 35.0f)));

		USnapSocketComponent* EngineSocketOnEngine = PointSnapTestHelpers::FindSocketByName(EngineActor, TEXT("SnapSocket"));
		USnapSocketComponent* EngineSocketOnOilBase = PointSnapTestHelpers::FindSocketByName(OilBaseActor, TEXT("EngineSocket"));

		if (EngineSocketOnEngine && EngineSocketOnOilBase)
		{
			const FTransform DockTransform = EngineSocketOnOilBase->CalculateDockingActorTransform(EngineSocketOnEngine);
			TestTrue(
				FString::Printf(TEXT("BP_OilBase docked Z (%.3f) is ~30.97 cm"), DockTransform.GetLocation().Z),
				FMath::IsNearlyEqual(DockTransform.GetLocation().Z, 30.97f, 0.1f)
			);

			if (USnapControllerComponent* OilBaseBPCtrl = OilBaseActor->FindComponentByClass<USnapControllerComponent>())
			{
				OilBaseBPCtrl->NotifyGrabbed();
				OilBaseBPCtrl->TickComponent(0.016f, LEVELTICK_All, nullptr);
				TestTrue(TEXT("BP_OilBase Blueprint shows ghost on BP_Engine when grabbed in hand"), OilBaseBPCtrl->bHasCandidate && OilBaseBPCtrl->bCanSnap);
			}
		}
	}

	PointSnapTestHelpers::DestroyTestWorld(World);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPointSnapSubAssemblyDockingTest,
	"PointSnap.Assembly.SubAssemblyDocking",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FPointSnapSubAssemblyDockingTest::RunTest(const FString& Parameters)
{
	UWorld* World = PointSnapTestHelpers::CreateTestWorld();
	TestNotNull(TEXT("Test world created"), World);
	if (!World)
	{
		return false;
	}

	// Self-contained programmatic multi-part assembly test (Engine + OilBase + Stab + Nose with non-uniform scales)
	AStaticMeshActor* EngineActor = PointSnapTestHelpers::SpawnTestPart(World, FVector::ZeroVector, FVector(0.15f, 0.15f, 0.15f), true);
	USnapSocketProfile* SubEngineProf = PointSnapTestHelpers::CreateTestProfile(TEXT("TestSubEngineProf"));
	USnapSocketProfile* SubStabBaseProf = PointSnapTestHelpers::CreateTestProfile(TEXT("TestSubStabBaseProf"));
	USnapSocketProfile* SubStabProf = PointSnapTestHelpers::CreateTestProfile(TEXT("TestSubStabProf"));
	USnapSocketProfile* SubNoseProf = PointSnapTestHelpers::CreateTestProfile(TEXT("TestSubNoseProf"));

	USnapSocketComponent* EngineSocketOnEngine = NewObject<USnapSocketComponent>(EngineActor, TEXT("SnapSocket"));
	EngineSocketOnEngine->SetupAttachment(EngineActor->GetRootComponent());
	EngineSocketOnEngine->SetRelativeLocation(FVector(0.0f, 0.0f, 66.666667f));
	EngineSocketOnEngine->SetRelativeRotation(FRotator(90.0f, 0.0f, 0.0f));
	EngineSocketOnEngine->SocketProfile = SubEngineProf;
	EngineSocketOnEngine->SocketRole = ESocketRole::Receiver;
	EngineSocketOnEngine->RegisterComponent();

	USnapControllerComponent* EngineCtrl = NewObject<USnapControllerComponent>(EngineActor, TEXT("EngineCtrl"));
	EngineCtrl->bEnableAssemblyTracking = true;
	EngineCtrl->RegisterComponent();

	AStaticMeshActor* OilBaseActor = PointSnapTestHelpers::SpawnTestPart(World, FVector(0.0f, 0.0f, 200.0f), FVector(0.15f, 0.15f, 0.40f), true);
	USnapSocketComponent* EngineSocketOnOilBase = NewObject<USnapSocketComponent>(OilBaseActor, TEXT("EngineSocket"));
	EngineSocketOnOilBase->SetupAttachment(OilBaseActor->GetRootComponent());
	EngineSocketOnOilBase->SetRelativeLocation(FVector(2.314585f, 0.0f, -52.423965f));
	EngineSocketOnOilBase->SetRelativeRotation(FRotator(-90.0f, 0.0f, 0.0f));
	EngineSocketOnOilBase->SocketProfile = SubEngineProf;
	EngineSocketOnOilBase->SocketRole = ESocketRole::Plug;
	EngineSocketOnOilBase->RegisterComponent();

	USnapSocketComponent* OilBaseStabSocket = NewObject<USnapSocketComponent>(OilBaseActor, TEXT("Stab"));
	OilBaseStabSocket->SetupAttachment(OilBaseActor->GetRootComponent());
	OilBaseStabSocket->SetRelativeLocation(FVector(0.0f, 46.666667f, -25.0f));
	OilBaseStabSocket->SetRelativeRotation(FRotator(0.0f, 90.0f, 0.0f));
	OilBaseStabSocket->SocketProfile = SubStabBaseProf;
	OilBaseStabSocket->SocketRole = ESocketRole::Receiver;
	OilBaseStabSocket->RegisterComponent();

	// Register cross-profile rule (StabBase <-> Stab) in Project Settings 2D Matrix
	UPointSnapSettings* MutableSettings = GetMutableDefault<UPointSnapSettings>();
	const TArray<FSnapPairInteractionRule> SavedInlineRules = MutableSettings->InlineRules;
	MutableSettings->GetOrCreateRuleMutable(SubStabBaseProf, SubStabProf).bCanConnect = true;

	USnapSocketComponent* OilBaseNoseSocket = NewObject<USnapSocketComponent>(OilBaseActor, TEXT("NoseSocket"));
	OilBaseNoseSocket->SetupAttachment(OilBaseActor->GetRootComponent());
	OilBaseNoseSocket->SetRelativeLocation(FVector(2.314585f, 0.0f, 52.576035f));
	OilBaseNoseSocket->SetRelativeRotation(FRotator(90.0f, 0.0f, 0.0f));
	OilBaseNoseSocket->SocketProfile = SubNoseProf;
	OilBaseNoseSocket->SocketRole = ESocketRole::Receiver;
	OilBaseNoseSocket->RegisterComponent();

	USnapControllerComponent* OilBaseCtrl = NewObject<USnapControllerComponent>(OilBaseActor, TEXT("OilBaseCtrl"));
	OilBaseCtrl->RegisterComponent();

	AStaticMeshActor* StabActor = PointSnapTestHelpers::SpawnTestPart(World, FVector(0.0f, 20.0f, 190.0f), FVector(0.05f, 0.10f, 0.12f), true);
	USnapSocketComponent* StabSocket = NewObject<USnapSocketComponent>(StabActor, TEXT("SnapSocket"));
	StabSocket->SetupAttachment(StabActor->GetRootComponent());
	StabSocket->SetRelativeLocation(FVector(0.0f, 50.0f, 0.0f));
	StabSocket->SetRelativeRotation(FRotator(0.0f, 90.0f, 0.0f));
	StabSocket->SocketProfile = SubStabProf;
	StabSocket->SocketRole = ESocketRole::Plug;
	StabSocket->RegisterComponent();

	USnapControllerComponent* StabCtrl = NewObject<USnapControllerComponent>(StabActor, TEXT("StabCtrl"));
	StabCtrl->RegisterComponent();

	AStaticMeshActor* NoseActor = PointSnapTestHelpers::SpawnTestPart(World, FVector(0.0f, 0.0f, 230.0f), FVector(0.15f, 0.15f, 0.15f), true);
	USnapSocketComponent* NoseSocket = NewObject<USnapSocketComponent>(NoseActor, TEXT("SnapSocket"));
	NoseSocket->SetupAttachment(NoseActor->GetRootComponent());
	NoseSocket->SetRelativeLocation(FVector(0.0f, 0.0f, -46.666667f));
	NoseSocket->SetRelativeRotation(FRotator(-90.0f, 0.0f, 0.0f));
	NoseSocket->SocketProfile = SubNoseProf;
	NoseSocket->SocketRole = ESocketRole::Plug;
	NoseSocket->RegisterComponent();

	USnapControllerComponent* NoseCtrl = NewObject<USnapControllerComponent>(NoseActor, TEXT("NoseCtrl"));
	NoseCtrl->RegisterComponent();

	// Step 1: Dock Stab onto OilBase
	StabActor->SetActorTransform(StabSocket->CalculateDockingActorTransform(OilBaseStabSocket));
	StabCtrl->NotifyGrabbed();
	StabCtrl->TickComponent(0.016f, LEVELTICK_All, nullptr);
	TestTrue(TEXT("Stab found candidate on OilBase"), StabCtrl->bHasCandidate && StabCtrl->bCanSnap);
	StabCtrl->NotifyDropped();
	StabCtrl->TickComponent(0.5f, LEVELTICK_All, nullptr);

	TestEqual(TEXT("Stab is attached to OilBase"), StabActor->GetAttachParentActor(), static_cast<AActor*>(OilBaseActor));
	TestTrue(TEXT("Stab world scale preserved after snapping to OilBase"), StabActor->GetActorScale3D().Equals(FVector(0.05f, 0.10f, 0.12f), 0.005f));

	// Step 2: Dock Nose onto OilBase with Stepped RollMode at 90 deg Yaw
	SubNoseProf->RollMode = ESocketRollMode::Stepped;
	SubNoseProf->RollSnapSteps = 4;
	NoseActor->SetActorRotation(FRotator(0.0f, 90.0f, 0.0f));
	NoseActor->SetActorTransform(NoseSocket->CalculateDockingActorTransform(OilBaseNoseSocket));
	NoseCtrl->NotifyGrabbed();
	NoseCtrl->TickComponent(0.016f, LEVELTICK_All, nullptr);
	TestTrue(TEXT("Nose found candidate on OilBase"), NoseCtrl->bHasCandidate && NoseCtrl->bCanSnap);
	NoseCtrl->NotifyDropped();
	NoseCtrl->TickComponent(0.5f, LEVELTICK_All, nullptr);

	TestEqual(TEXT("Nose is attached to OilBase"), NoseActor->GetAttachParentActor(), static_cast<AActor*>(OilBaseActor));
	TestTrue(TEXT("Nose world scale preserved after snapping to OilBase"), NoseActor->GetActorScale3D().Equals(FVector(0.15f, 0.15f, 0.15f), 0.005f));
	const float NoseYawBeforeDock = FMath::UnwindDegrees(NoseActor->GetActorRotation().Yaw);
	TestTrue(FString::Printf(TEXT("Nose docked at 90 deg Stepped Roll (Yaw=%.2f)"), NoseYawBeforeDock), FMath::IsNearlyEqual(FMath::Abs(NoseYawBeforeDock), 90.0f, 1.0f));

	const FVector StabLocAtZ200 = StabActor->GetActorLocation();
	const FVector NoseLocAtZ200 = NoseActor->GetActorLocation();

	// Step 3: Grab the sub-assembly BY THE CHILD PART (NoseActor!), move it so OilBase is near Engine at Z = 35, and drop Nose to snap OilBase onto Engine!
	NoseCtrl->NotifyGrabbed();
	// Move NoseActor down by 165 cm (so OilBase moves from Z=200 down to Z=35)
	NoseActor->SetActorLocation(NoseActor->GetActorLocation() - FVector(0.0f, 0.0f, 165.0f));
	NoseCtrl->TickComponent(0.016f, LEVELTICK_All, nullptr);

	TestTrue(TEXT("Holding sub-assembly by child part (Nose) found Engine candidate via OilBase's Plug socket"), NoseCtrl->bHasCandidate && NoseCtrl->bCanSnap);
	TestEqual(TEXT("CandidateHeldSocket is OilBase's EngineSocket"), NoseCtrl->CandidateHeldSocket.Get(), EngineSocketOnOilBase);

	NoseCtrl->NotifyDropped();
	TestTrue(TEXT("Sub-assembly held by Nose started magnetic snap interpolation"), NoseCtrl->bIsInterpolating);

	NoseCtrl->TickComponent(0.1f, LEVELTICK_All, nullptr);
	NoseCtrl->TickComponent(0.5f, LEVELTICK_All, nullptr);

	TestEqual(TEXT("OilBase is attached to Engine"), OilBaseActor->GetAttachParentActor(), static_cast<AActor*>(EngineActor));
	TestTrue(
		FString::Printf(TEXT("OilBase world scale preserved (%s) after attaching to Engine"), *OilBaseActor->GetActorScale3D().ToString()),
		OilBaseActor->GetActorScale3D().Equals(FVector(0.15f, 0.15f, 0.40f), 0.005f)
	);
	TestTrue(
		TEXT("OilBase EngineSocket is flush with Engine SnapSocket"),
		FVector::Dist(EngineSocketOnOilBase->GetComponentLocation(), EngineSocketOnEngine->GetComponentLocation()) < 0.05f
	);

	// Verify Nose preserved its 90 deg Stepped Roll angle during sub-assembly pickup and docking!
	const float NoseYawAfterDock = FMath::UnwindDegrees(NoseActor->GetActorRotation().Yaw);
	TestTrue(
		FString::Printf(TEXT("Nose preserved its 90 deg Stepped Roll after sub-assembly docking (Yaw=%.2f)"), NoseYawAfterDock),
		FMath::IsNearlyEqual(FMath::Abs(NoseYawAfterDock), 90.0f, 1.0f)
	);

	// Verify Stab and Nose moved down with OilBase and did NOT hang in mid-air at Z ~ 200!
	TestEqual(TEXT("Stab remains attached to OilBase after OilBase docks to Engine"), StabActor->GetAttachParentActor(), static_cast<AActor*>(OilBaseActor));
	TestEqual(TEXT("Nose remains attached to OilBase after OilBase docks to Engine"), NoseActor->GetAttachParentActor(), static_cast<AActor*>(OilBaseActor));

	const float StabSocketDist = FVector::Dist(StabSocket->GetComponentLocation(), OilBaseStabSocket->GetComponentLocation());
	const float NoseSocketDist = FVector::Dist(NoseSocket->GetComponentLocation(), OilBaseNoseSocket->GetComponentLocation());

	TestTrue(
		FString::Printf(TEXT("Stab did NOT hang in mid-air (Z=%.2f vs old Z=%.2f, SocketDist=%.4f)"), StabActor->GetActorLocation().Z, StabLocAtZ200.Z, StabSocketDist),
		StabSocketDist < 0.05f && FMath::Abs(StabActor->GetActorLocation().Z - StabLocAtZ200.Z) > 100.0f
	);
	TestTrue(
		FString::Printf(TEXT("Nose did NOT hang in mid-air (Z=%.2f vs old Z=%.2f, SocketDist=%.4f)"), NoseActor->GetActorLocation().Z, NoseLocAtZ200.Z, NoseSocketDist),
		NoseSocketDist < 0.05f && FMath::Abs(NoseActor->GetActorLocation().Z - NoseLocAtZ200.Z) > 100.0f
	);

	UPrimitiveComponent* StabPrim = Cast<UPrimitiveComponent>(StabActor->GetRootComponent());
	UPrimitiveComponent* NosePrim = Cast<UPrimitiveComponent>(NoseActor->GetRootComponent());
	UPrimitiveComponent* OilBasePrim = Cast<UPrimitiveComponent>(OilBaseActor->GetRootComponent());
	auto IsIndependentlySimulating = [](const UPrimitiveComponent* Prim) -> bool
	{
		if (!Prim) return false;
		const FBodyInstance* OwnBI = Prim->GetBodyInstance(NAME_None, false);
		return OwnBI ? OwnBI->bSimulatePhysics : false;
	};
	TestFalse(TEXT("Stab does not simulate physics independently while docked"), IsIndependentlySimulating(StabPrim));
	TestFalse(TEXT("Nose does not simulate physics independently while docked"), IsIndependentlySimulating(NosePrim));
	TestFalse(TEXT("OilBase does not simulate physics independently while docked"), IsIndependentlySimulating(OilBasePrim));
	TestTrue(TEXT("Stab is welded into compound rigid body while docked"), StabPrim && StabPrim->IsWelded());
	TestTrue(TEXT("Nose is welded into compound rigid body while docked"), NosePrim && NosePrim->IsWelded());
	TestTrue(TEXT("OilBase is welded into compound rigid body while docked"), OilBasePrim && OilBasePrim->IsWelded());
	TestEqual(TEXT("Docked child restores QueryAndPhysics collision for compound physics body"), StabPrim ? StabPrim->GetCollisionEnabled() : ECollisionEnabled::NoCollision, ECollisionEnabled::QueryAndPhysics);

	TestEqual(TEXT("Engine USnapControllerComponent sees all 4 connected parts"), EngineCtrl->GetAllConnectedAssemblyParts().Num(), 4);

	// Step 4: Verify detaching Stab via DetachFromSocket does NOT detach OilBase from Engine or Nose from OilBase, and re-enables physics + QueryAndPhysics on Stab
	StabCtrl->DetachFromSocket();
	TestNull(TEXT("Stab is no longer attached to OilBase after DetachFromSocket"), StabActor->GetAttachParentActor());
	TestTrue(TEXT("Stab physics re-enabled after detaching into world so it does not float"), StabPrim && StabPrim->IsSimulatingPhysics());
	TestEqual(TEXT("Detached free root restores QueryAndPhysics collision"), StabPrim ? StabPrim->GetCollisionEnabled() : ECollisionEnabled::NoCollision, ECollisionEnabled::QueryAndPhysics);
	TestEqual(TEXT("OilBase remains attached to Engine after Stab detaches"), OilBaseActor->GetAttachParentActor(), static_cast<AActor*>(EngineActor));
	TestEqual(TEXT("Nose remains attached to OilBase after Stab detaches"), NoseActor->GetAttachParentActor(), static_cast<AActor*>(OilBaseActor));

	// Step 5: Verify single-handed detachment when Engine is anchored as AlwaysBase (stationary stand/mount)
	EngineCtrl->bIsAssemblyBase = true;
	OilBaseCtrl->NotifyGrabbed();
	TestTrue(TEXT("Grabbing OilBase with one hand while Engine is AlwaysBase enters tension mode without pulling Engine"), OilBaseCtrl->bIsTwoHandedTensionActive);
	TestNull(TEXT("AlwaysBase Engine was NOT attached as a child of OilBase"), EngineActor->GetAttachParentActor());

	// Pull OilBase 25 cm up (beyond DetachTensionDistance = 18 cm) with one hand
	OilBaseActor->SetActorLocation(OilBaseActor->GetActorLocation() + FVector(0.0f, 0.0f, 25.0f));
	OilBaseCtrl->TickComponent(0.016f, LEVELTICK_All, nullptr);
	TestFalse(TEXT("EngineSocket detached from AlwaysBase Engine after single-handed tension pull"), EngineSocketOnOilBase->bIsOccupied);
	TestNull(TEXT("OilBase detached from AlwaysBase Engine"), OilBaseActor->GetAttachParentActor());
	TestEqual(TEXT("Nose remained attached to OilBase after pulling OilBase off AlwaysBase Engine"), NoseActor->GetAttachParentActor(), static_cast<AActor*>(OilBaseActor));
	TestTrue(TEXT("AlwaysBase Engine stayed stationary at origin"), EngineActor->GetActorLocation().IsNearlyZero(0.01f));

	MutableSettings->InlineRules = SavedInlineRules;
	PointSnapTestHelpers::DestroyTestWorld(World);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPointSnapCompatibilityAndTypingTest,
	"PointSnap.Socket.CompatibilityAndTyping",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FPointSnapCompatibilityAndTypingTest::RunTest(const FString& Parameters)
{
	UWorld* World = PointSnapTestHelpers::CreateTestWorld();
	TestNotNull(TEXT("Test world created"), World);
	if (!World)
	{
		return false;
	}

	AActor* ActorA = World->SpawnActor<AStaticMeshActor>();
	AActor* ActorB = World->SpawnActor<AStaticMeshActor>();
	AActor* ActorC = World->SpawnActor<AStaticMeshActor>();

	USnapSocketComponent* SocketA1 = NewObject<USnapSocketComponent>(ActorA, TEXT("SocketA1"));
	SocketA1->SetupAttachment(ActorA->GetRootComponent());
	SocketA1->RegisterComponent();

	USnapSocketComponent* SocketA2 = NewObject<USnapSocketComponent>(ActorA, TEXT("SocketA2"));
	SocketA2->SetupAttachment(ActorA->GetRootComponent());
	SocketA2->RegisterComponent();

	USnapSocketComponent* SocketB = NewObject<USnapSocketComponent>(ActorB, TEXT("SocketB"));
	SocketB->SetupAttachment(ActorB->GetRootComponent());
	SocketB->RegisterComponent();

	USnapSocketComponent* SocketC = NewObject<USnapSocketComponent>(ActorC, TEXT("SocketC"));
	SocketC->SetupAttachment(ActorC->GetRootComponent());
	SocketC->RegisterComponent();

	USnapSocketProfile* JointProf = PointSnapTestHelpers::CreateTestProfile(TEXT("TestCompatJointProf"));
	USnapSocketProfile* OilBottomProf = PointSnapTestHelpers::CreateTestProfile(TEXT("TestCompatOilBottomProf"));
	USnapSocketProfile* EngineProf = PointSnapTestHelpers::CreateTestProfile(TEXT("TestCompatEngineProf"));

	// 1. Default role is Receiver; two Receivers of same profile must NOT be compatible
	SocketA1->SocketProfile = JointProf;
	SocketB->SocketProfile = JointProf;
	TestEqual(TEXT("Default SocketRole is Receiver"), SocketA1->SocketRole, ESocketRole::Receiver);
	TestFalse(TEXT("Receiver + Receiver is rejected"), SocketA1->IsCompatibleWith(SocketB));

	// 2. Plug + Plug must NOT be compatible
	SocketA1->SocketRole = ESocketRole::Plug;
	SocketB->SocketRole = ESocketRole::Plug;
	TestFalse(TEXT("Plug + Plug is rejected"), SocketA1->IsCompatibleWith(SocketB));

	// 3. Plug + Receiver with matching profile is compatible
	SocketB->SocketRole = ESocketRole::Receiver;
	TestTrue(TEXT("Plug + Receiver with matching profile is compatible"), SocketA1->IsCompatibleWith(SocketB));
	TestTrue(TEXT("Receiver + Plug symmetry holds"), SocketB->IsCompatibleWith(SocketA1));

	// 4. Same-actor sockets are always rejected even if Plug + Receiver and same profile
	SocketA2->SocketProfile = JointProf;
	SocketA2->SocketRole = ESocketRole::Receiver;
	TestFalse(TEXT("Sockets on the same actor are rejected"), SocketA1->IsCompatibleWith(SocketA2));

	// 5. Sockets on different actors within the same attached hierarchy are rejected
	ActorC->AttachToActor(ActorA, FAttachmentTransformRules::KeepWorldTransform);
	SocketC->SocketProfile = JointProf;
	SocketC->SocketRole = ESocketRole::Receiver;
	TestFalse(TEXT("Sockets on actors in the same attachment hierarchy are rejected"), SocketA1->IsCompatibleWith(SocketC));
	ActorC->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	TestTrue(TEXT("Sockets become compatible once detached from shared hierarchy"), SocketA1->IsCompatibleWith(SocketC));

	// 6. Cross-profile compatibility via 2D Interaction Matrix (UPointSnapSettings)
	UPointSnapSettings* MutableSettings = GetMutableDefault<UPointSnapSettings>();
	const TArray<FSnapPairInteractionRule> SavedInlineRules = MutableSettings->InlineRules;

	SocketA1->SocketProfile = OilBottomProf;
	SocketA1->SocketRole = ESocketRole::Plug;
	SocketB->SocketProfile = EngineProf;
	SocketB->SocketRole = ESocketRole::Receiver;

	TestFalse(TEXT("Cross-profile OilBottom <-> Engine rejected without matrix rule"), SocketA1->IsCompatibleWith(SocketB));

	FSnapPairInteractionRule CrossRule;
	CrossRule.ProfileA = OilBottomProf;
	CrossRule.ProfileB = EngineProf;
	CrossRule.bCanConnect = true;
	MutableSettings->InlineRules.Add(CrossRule);

	TestTrue(TEXT("Cross-profile OilBottom (Plug) compatible with Engine (Receiver) once enabled in Matrix"), SocketA1->IsCompatibleWith(SocketB));

	// If Engine socket is changed to Plug, Plug + Plug must still be rejected!
	SocketB->SocketRole = ESocketRole::Plug;
	TestFalse(TEXT("Cross-profile rejects Plug + Plug even when profiles match in Matrix"), SocketA1->IsCompatibleWith(SocketB));

	// Restore settings
	MutableSettings->InlineRules = SavedInlineRules;
	PointSnapTestHelpers::DestroyTestWorld(World);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPointSnapCompoundCollisionRestorationTest,
	"PointSnap.Physics.CompoundCollisionRestoration",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FPointSnapCompoundCollisionRestorationTest::RunTest(const FString& Parameters)
{
	UWorld* World = PointSnapTestHelpers::CreateTestWorld();
	TestNotNull(TEXT("Test world created"), World);
	if (!World)
	{
		return false;
	}

	USnapSocketProfile* ChassisMountProf = PointSnapTestHelpers::CreateTestProfile(TEXT("TestChassisMountProf"));
	USnapSocketProfile* WingTipProf = PointSnapTestHelpers::CreateTestProfile(TEXT("TestWingTipProf"));

	// 1. Spawn Root (Chassis) part at Z = 100 with physics enabled
	AStaticMeshActor* RootActor = PointSnapTestHelpers::SpawnTestPart(World, FVector(0.0f, 0.0f, 100.0f), FVector::OneVector, true);
	USnapSocketComponent* RootSocket = NewObject<USnapSocketComponent>(RootActor, TEXT("RootSocket"));
	RootSocket->SetupAttachment(RootActor->GetRootComponent());
	RootSocket->SetRelativeLocation(FVector(0.0f, 50.0f, 0.0f));
	RootSocket->SetRelativeRotation(FRotator(0.0f, 90.0f, 0.0f));
	RootSocket->SocketProfile = ChassisMountProf;
	RootSocket->SocketRole = ESocketRole::Receiver;
	RootSocket->RegisterComponent();

	USnapControllerComponent* RootCtrl = NewObject<USnapControllerComponent>(RootActor, TEXT("RootCtrl"));
	RootCtrl->RegisterComponent();

	// 2. Spawn Child (Wing) part at Z = 150 with physics enabled
	AStaticMeshActor* ChildActor = PointSnapTestHelpers::SpawnTestPart(World, FVector(0.0f, 50.0f, 150.0f), FVector(0.5f, 0.5f, 0.5f), true);
	USnapSocketComponent* ChildRootSocket = NewObject<USnapSocketComponent>(ChildActor, TEXT("ChildRootSocket"));
	ChildRootSocket->SetupAttachment(ChildActor->GetRootComponent());
	ChildRootSocket->SetRelativeLocation(FVector(0.0f, -50.0f, 0.0f));
	ChildRootSocket->SetRelativeRotation(FRotator(0.0f, -90.0f, 0.0f));
	ChildRootSocket->SocketProfile = ChassisMountProf;
	ChildRootSocket->SocketRole = ESocketRole::Plug;
	ChildRootSocket->RegisterComponent();

	USnapSocketComponent* ChildWingSocket = NewObject<USnapSocketComponent>(ChildActor, TEXT("ChildWingSocket"));
	ChildWingSocket->SetupAttachment(ChildActor->GetRootComponent());
	ChildWingSocket->SetRelativeLocation(FVector(0.0f, 50.0f, 0.0f));
	ChildWingSocket->SetRelativeRotation(FRotator(0.0f, 90.0f, 0.0f));
	ChildWingSocket->SocketProfile = WingTipProf;
	ChildWingSocket->SocketRole = ESocketRole::Receiver;
	ChildWingSocket->RegisterComponent();

	USnapControllerComponent* ChildCtrl = NewObject<USnapControllerComponent>(ChildActor, TEXT("ChildCtrl"));
	ChildCtrl->RegisterComponent();

	// 3. Spawn Grandchild (Missile) part at Z = 200 with physics enabled
	AStaticMeshActor* GrandchildActor = PointSnapTestHelpers::SpawnTestPart(World, FVector(0.0f, 100.0f, 200.0f), FVector(0.2f, 0.2f, 0.2f), true);
	USnapSocketComponent* GrandchildSocket = NewObject<USnapSocketComponent>(GrandchildActor, TEXT("GrandchildSocket"));
	GrandchildSocket->SetupAttachment(GrandchildActor->GetRootComponent());
	GrandchildSocket->SetRelativeLocation(FVector(0.0f, -50.0f, 0.0f));
	GrandchildSocket->SetRelativeRotation(FRotator(0.0f, -90.0f, 0.0f));
	GrandchildSocket->SocketProfile = WingTipProf;
	GrandchildSocket->SocketRole = ESocketRole::Plug;
	GrandchildSocket->RegisterComponent();

	USnapControllerComponent* GrandchildCtrl = NewObject<USnapControllerComponent>(GrandchildActor, TEXT("GrandchildCtrl"));
	GrandchildCtrl->RegisterComponent();

	UPrimitiveComponent* RootPrim = Cast<UPrimitiveComponent>(RootActor->GetRootComponent());
	UPrimitiveComponent* ChildPrim = Cast<UPrimitiveComponent>(ChildActor->GetRootComponent());
	UPrimitiveComponent* GrandchildPrim = Cast<UPrimitiveComponent>(GrandchildActor->GetRootComponent());

	// Dock Child onto Root
	ChildActor->SetActorTransform(ChildRootSocket->CalculateDockingActorTransform(RootSocket));
	ChildCtrl->NotifyGrabbed();
	ChildCtrl->TickComponent(0.016f, LEVELTICK_All, nullptr);
	ChildCtrl->NotifyDropped();
	ChildCtrl->TickComponent(0.5f, LEVELTICK_All, nullptr);

	TestEqual(TEXT("Child attached to Root"), ChildActor->GetAttachParentActor(), static_cast<AActor*>(RootActor));

	// Dock Grandchild onto Child
	GrandchildActor->SetActorTransform(GrandchildSocket->CalculateDockingActorTransform(ChildWingSocket));
	GrandchildCtrl->NotifyGrabbed();
	GrandchildCtrl->TickComponent(0.016f, LEVELTICK_All, nullptr);
	GrandchildCtrl->NotifyDropped();
	GrandchildCtrl->TickComponent(0.5f, LEVELTICK_All, nullptr);

	TestEqual(TEXT("Grandchild attached to Child"), GrandchildActor->GetAttachParentActor(), static_cast<AActor*>(ChildActor));

	auto IsIndependentlySimulating = [](const UPrimitiveComponent* Prim) -> bool
	{
		if (!Prim) return false;
		const FBodyInstance* OwnBI = Prim->GetBodyInstance(NAME_None, false);
		return OwnBI ? OwnBI->bSimulatePhysics : false;
	};

	// Verification 1: Docking completion (FinishSnap) welds attached children into compound rigid body
	TestTrue(TEXT("Root simulates physics after docking"), RootPrim && RootPrim->IsSimulatingPhysics());
	TestEqual(TEXT("Root has QueryAndPhysics collision"), RootPrim ? RootPrim->GetCollisionEnabled() : ECollisionEnabled::NoCollision, ECollisionEnabled::QueryAndPhysics);

	TestFalse(TEXT("Child does not simulate physics independently while docked"), IsIndependentlySimulating(ChildPrim));
	TestTrue(TEXT("Child is welded into compound rigid body while docked"), ChildPrim && ChildPrim->IsWelded());
	TestEqual(TEXT("Child restores QueryAndPhysics collision for compound physics body"), ChildPrim ? ChildPrim->GetCollisionEnabled() : ECollisionEnabled::NoCollision, ECollisionEnabled::QueryAndPhysics);

	TestFalse(TEXT("Grandchild does not simulate physics independently while docked"), IsIndependentlySimulating(GrandchildPrim));
	TestTrue(TEXT("Grandchild is welded into compound rigid body while docked"), GrandchildPrim && GrandchildPrim->IsWelded());
	TestEqual(TEXT("Grandchild restores QueryAndPhysics collision for compound physics body"), GrandchildPrim ? GrandchildPrim->GetCollisionEnabled() : ECollisionEnabled::NoCollision, ECollisionEnabled::QueryAndPhysics);

	// Verification 2: Picking up assembly and releasing it (ReleaseAssemblyPickedUpByThisPart) restores compound collision
	RootCtrl->NotifyGrabbed();
	TestFalse(TEXT("Root physics disabled while grabbed"), RootPrim && RootPrim->IsSimulatingPhysics());
	TestEqual(TEXT("Root collision switched to QueryOnly while held"), RootPrim ? RootPrim->GetCollisionEnabled() : ECollisionEnabled::NoCollision, ECollisionEnabled::QueryOnly);
	TestEqual(TEXT("Child collision switched to QueryOnly while held"), ChildPrim ? ChildPrim->GetCollisionEnabled() : ECollisionEnabled::NoCollision, ECollisionEnabled::QueryOnly);

	RootCtrl->NotifyDropped();
	TestTrue(TEXT("Root simulates physics after assembly release"), RootPrim && RootPrim->IsSimulatingPhysics());
	TestEqual(TEXT("Root restores QueryAndPhysics after assembly release"), RootPrim ? RootPrim->GetCollisionEnabled() : ECollisionEnabled::NoCollision, ECollisionEnabled::QueryAndPhysics);

	TestFalse(TEXT("Child remains non-simulating independently after assembly release"), IsIndependentlySimulating(ChildPrim));
	TestTrue(TEXT("Child is re-welded into compound rigid body after assembly release"), ChildPrim && ChildPrim->IsWelded());
	TestEqual(TEXT("Child restores QueryAndPhysics collision after assembly release"), ChildPrim ? ChildPrim->GetCollisionEnabled() : ECollisionEnabled::NoCollision, ECollisionEnabled::QueryAndPhysics);

	TestFalse(TEXT("Grandchild remains non-simulating independently after assembly release"), IsIndependentlySimulating(GrandchildPrim));
	TestTrue(TEXT("Grandchild is re-welded into compound rigid body after assembly release"), GrandchildPrim && GrandchildPrim->IsWelded());
	TestEqual(TEXT("Grandchild restores QueryAndPhysics collision after assembly release"), GrandchildPrim ? GrandchildPrim->GetCollisionEnabled() : ECollisionEnabled::NoCollision, ECollisionEnabled::QueryAndPhysics);

	// Verification 3: Detaching Child into world restores independent simulation & QueryAndPhysics on Child
	ChildCtrl->DetachFromSocket(ChildRootSocket);
	TestNull(TEXT("Child detached from Root"), ChildActor->GetAttachParentActor());
	TestTrue(TEXT("Detached Child simulates physics"), ChildPrim && ChildPrim->IsSimulatingPhysics());
	TestEqual(TEXT("Detached Child has QueryAndPhysics"), ChildPrim ? ChildPrim->GetCollisionEnabled() : ECollisionEnabled::NoCollision, ECollisionEnabled::QueryAndPhysics);

	// Grandchild should still be attached to Child as a compound child
	TestEqual(TEXT("Grandchild remains attached to Child"), GrandchildActor->GetAttachParentActor(), static_cast<AActor*>(ChildActor));
	TestFalse(TEXT("Grandchild does not simulate physics independently"), IsIndependentlySimulating(GrandchildPrim));
	TestTrue(TEXT("Grandchild is welded into Child compound rigid body"), GrandchildPrim && GrandchildPrim->IsWelded());
	TestEqual(TEXT("Grandchild keeps QueryAndPhysics in Child compound body"), GrandchildPrim ? GrandchildPrim->GetCollisionEnabled() : ECollisionEnabled::NoCollision, ECollisionEnabled::QueryAndPhysics);

	PointSnapTestHelpers::DestroyTestWorld(World);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPointSnapInitialPhysicsStatePreservationTest,
	"PointSnap.Physics.InitialPhysicsStatePreservation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FPointSnapInitialPhysicsStatePreservationTest::RunTest(const FString& Parameters)
{
	UWorld* World = PointSnapTestHelpers::CreateTestWorld();
	TestNotNull(TEXT("Test world created"), World);
	if (!World)
	{
		return false;
	}

	// 1. Spawn TableActor with bSimulatePhysics = false (anchored / static table fixture)
	AStaticMeshActor* TableActor = PointSnapTestHelpers::SpawnTestPart(World, FVector::ZeroVector, FVector::OneVector, false);
	UPrimitiveComponent* TablePrim = Cast<UPrimitiveComponent>(TableActor->GetRootComponent());
	TestNotNull(TEXT("Table root component exists"), TablePrim);
	TestFalse(TEXT("Table initially does NOT simulate physics"), TablePrim && TablePrim->IsSimulatingPhysics());

	USnapSocketProfile* FixtureMountProf = PointSnapTestHelpers::CreateTestProfile(TEXT("TestFixtureMountProf"));

	USnapSocketComponent* TableSocket = NewObject<USnapSocketComponent>(TableActor, TEXT("TableSocket"));
	TableSocket->SetupAttachment(TableActor->GetRootComponent());
	TableSocket->SetRelativeLocation(FVector(0.0f, 0.0f, 50.0f));
	TableSocket->SetRelativeRotation(FRotator(90.0f, 0.0f, 0.0f));
	TableSocket->SocketProfile = FixtureMountProf;
	TableSocket->SocketRole = ESocketRole::Receiver;
	TableSocket->RegisterComponent();

	USnapControllerComponent* TableCtrl = NewObject<USnapControllerComponent>(TableActor, TEXT("TableCtrl"));
	TableCtrl->RegisterComponent();

	// 2. Spawn DynamicPart with bSimulatePhysics = true
	AStaticMeshActor* DynamicPart = PointSnapTestHelpers::SpawnTestPart(World, FVector(0.0f, 0.0f, 80.0f), FVector::OneVector, true);
	UPrimitiveComponent* DynamicPrim = Cast<UPrimitiveComponent>(DynamicPart->GetRootComponent());
	TestNotNull(TEXT("Dynamic part root component exists"), DynamicPrim);
	TestTrue(TEXT("Dynamic part initially simulates physics"), DynamicPrim && DynamicPrim->IsSimulatingPhysics());

	USnapSocketComponent* PartSocket = NewObject<USnapSocketComponent>(DynamicPart, TEXT("PartSocket"));
	PartSocket->SetupAttachment(DynamicPart->GetRootComponent());
	PartSocket->SetRelativeLocation(FVector(0.0f, 0.0f, -50.0f));
	PartSocket->SetRelativeRotation(FRotator(-90.0f, 0.0f, 0.0f));
	PartSocket->SocketProfile = FixtureMountProf;
	PartSocket->SocketRole = ESocketRole::Plug;
	PartSocket->RegisterComponent();

	USnapControllerComponent* DynamicCtrl = NewObject<USnapControllerComponent>(DynamicPart, TEXT("DynamicCtrl"));
	DynamicCtrl->RegisterComponent();

	// Test Scenario A: Grabbing and dropping TableActor alone outside snap range
	TableCtrl->NotifyGrabbed();
	TableCtrl->NotifyDropped();
	TestFalse(TEXT("TableActor does NOT enable physics simulation after direct drop"), TablePrim && TablePrim->IsSimulatingPhysics());

	// Test Scenario B: Docking dynamic part onto static TableActor
	DynamicPart->SetActorTransform(PartSocket->CalculateDockingActorTransform(TableSocket));
	DynamicCtrl->NotifyGrabbed();
	DynamicCtrl->TickComponent(0.016f, LEVELTICK_All, nullptr);
	DynamicCtrl->NotifyDropped();
	DynamicCtrl->TickComponent(0.5f, LEVELTICK_All, nullptr);

	TestEqual(TEXT("DynamicPart attached to TableActor"), DynamicPart->GetAttachParentActor(), static_cast<AActor*>(TableActor));
	TestFalse(TEXT("TableActor does NOT enable physics after part docks to it"), TablePrim && TablePrim->IsSimulatingPhysics());
	TestFalse(TEXT("DynamicPart does not simulate physics while docked to TableActor"), DynamicPrim && DynamicPrim->IsSimulatingPhysics());

	// Test Scenario C: Grabbing TableActor with attached part and releasing assembly
	TableCtrl->NotifyGrabbed();
	TableCtrl->NotifyDropped();
	TestFalse(TEXT("TableActor does NOT enable physics after assembly release"), TablePrim && TablePrim->IsSimulatingPhysics());
	TestFalse(TEXT("DynamicPart still attached to TableActor"), DynamicPrim && DynamicPrim->IsSimulatingPhysics());

	// Test Scenario D: Detaching DynamicPart from TableActor
	DynamicCtrl->DetachFromSocket();
	TestNull(TEXT("DynamicPart detached from TableActor"), DynamicPart->GetAttachParentActor());
	TestFalse(TEXT("TableActor remains non-simulating after part detaches"), TablePrim && TablePrim->IsSimulatingPhysics());
	TestTrue(TEXT("DynamicPart restores initial physics simulation (true) after detach"), DynamicPrim && DynamicPrim->IsSimulatingPhysics());

	PointSnapTestHelpers::DestroyTestWorld(World);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPointSnapBidirectionalSymmetricTrackingTest,
	"PointSnap.Socket.BidirectionalSymmetricTracking",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FPointSnapBidirectionalSymmetricTrackingTest::RunTest(const FString& Parameters)
{
	UWorld* World = PointSnapTestHelpers::CreateTestWorld();
	TestNotNull(TEXT("Test world created"), World);
	if (!World)
	{
		return false;
	}

	USnapSocketProfile* PipeProf = PointSnapTestHelpers::CreateTestProfile(TEXT("TestUniversalPipeProf"), false, 25.0f, 40.0f);

	// 1. Spawn Actor 1 (Left hand) and Actor 2 (Right hand)
	AStaticMeshActor* Actor1 = PointSnapTestHelpers::SpawnTestPart(World, FVector(-7.0f, 0.0f, 100.0f), FVector::OneVector, true);
	USnapSocketComponent* Socket1 = NewObject<USnapSocketComponent>(Actor1, TEXT("Socket1"));
	Socket1->SetupAttachment(Actor1->GetRootComponent());
	Socket1->SetRelativeLocation(FVector(0.0f, 0.0f, 0.0f));
	Socket1->SetRelativeRotation(FRotator(0.0f, 0.0f, 0.0f)); // Forward = +X
	Socket1->SocketProfile = PipeProf;
	Socket1->SocketRole = ESocketRole::Bidirectional;
	Socket1->RegisterComponent();

	USnapControllerComponent* Ctrl1 = NewObject<USnapControllerComponent>(Actor1, TEXT("Ctrl1"));
	Ctrl1->HoldingHandSource = FName(TEXT("Left"));
	Ctrl1->RegisterComponent();

	AStaticMeshActor* Actor2 = PointSnapTestHelpers::SpawnTestPart(World, FVector(7.0f, 0.0f, 100.0f), FVector::OneVector, true);
	USnapSocketComponent* Socket2 = NewObject<USnapSocketComponent>(Actor2, TEXT("Socket2"));
	Socket2->SetupAttachment(Actor2->GetRootComponent());
	Socket2->SetRelativeLocation(FVector(0.0f, 0.0f, 0.0f));
	Socket2->SetRelativeRotation(FRotator(0.0f, 180.0f, 0.0f)); // Forward = -X (facing Socket 1 directly)
	Socket2->SocketProfile = PipeProf;
	Socket2->SocketRole = ESocketRole::Bidirectional;
	Socket2->RegisterComponent();

	USnapControllerComponent* Ctrl2 = NewObject<USnapControllerComponent>(Actor2, TEXT("Ctrl2"));
	Ctrl2->HoldingHandSource = FName(TEXT("Right"));
	Ctrl2->RegisterComponent();

	// 2. Both parts held in hands within snap range (14 cm apart, SnapRadius = 25 cm)
	Ctrl1->NotifyGrabbed();
	Ctrl2->NotifyGrabbed();
	Ctrl1->TickComponent(0.016f, LEVELTICK_All, nullptr);
	Ctrl2->TickComponent(0.016f, LEVELTICK_All, nullptr);

	// Phase 1: Symmetric Candidate Verification
	TestTrue(TEXT("Left controller has candidate"), Ctrl1->bHasCandidate);
	TestTrue(TEXT("Left controller can snap"), Ctrl1->bCanSnap);
	TestEqual(TEXT("Left controller targets Socket2"), Ctrl1->CandidateTargetSocket.Get(), Socket2);

	TestTrue(TEXT("Right controller has candidate"), Ctrl2->bHasCandidate);
	TestTrue(TEXT("Right controller can snap"), Ctrl2->bCanSnap);
	TestEqual(TEXT("Right controller targets Socket1"), Ctrl2->CandidateTargetSocket.Get(), Socket1);

	// Phase 2: Visual Cue — Ghost with Motion Priority
	// Subcase 2.1: Stationary hands — exactly one ghost shown (fallback to !IsBaseRelativeTo)
	Ctrl1->SetSmoothedMovementSpeed(0.0f);
	Ctrl2->SetSmoothedMovementSpeed(0.0f);
	Ctrl1->TickComponent(0.016f, LEVELTICK_All, nullptr);
	Ctrl2->TickComponent(0.016f, LEVELTICK_All, nullptr);

	TestFalse(TEXT("Stationary Base (Left) ghost is hidden to avoid visual overlap"), Ctrl1->GetGhostActor() && !Ctrl1->GetGhostActor()->IsHidden());
	TestTrue(TEXT("Stationary Guest (Right) ghost is visible"), Ctrl2->GetGhostActor() && !Ctrl2->GetGhostActor()->IsHidden());

	// Subcase 2.2: Move Left Hand (speed 25.0 cm/s > 5.0 cm/s threshold)
	Ctrl1->SetSmoothedMovementSpeed(25.0f);
	Ctrl2->SetSmoothedMovementSpeed(0.0f);
	Ctrl1->TickComponent(0.016f, LEVELTICK_All, nullptr);
	Ctrl2->TickComponent(0.016f, LEVELTICK_All, nullptr);

	TestTrue(TEXT("Left hand has motion priority over Right hand"), Ctrl1->HasMotionPriorityOver(Ctrl2));
	TestFalse(TEXT("Right hand does not have motion priority over Left hand"), Ctrl2->HasMotionPriorityOver(Ctrl1));
	TestTrue(TEXT("Moving Left hand displays ghost preview"), Ctrl1->GetGhostActor() && !Ctrl1->GetGhostActor()->IsHidden());
	TestFalse(TEXT("Stationary Right hand hides ghost preview"), Ctrl2->GetGhostActor() && !Ctrl2->GetGhostActor()->IsHidden());

	// Phase 3: Release Hand 1 (Left Hand) docks to Hand 2 (Right Hand)
	Ctrl1->TickComponent(0.016f, LEVELTICK_All, nullptr);
	Ctrl2->TickComponent(0.016f, LEVELTICK_All, nullptr);

	Ctrl1->NotifyDropped();
	TestTrue(TEXT("Releasing Left hand starts magnetic snap interpolation"), Ctrl1->bIsInterpolating);

	// Tick interpolation through to completion
	Ctrl1->TickComponent(0.1f, LEVELTICK_All, nullptr);
	Ctrl1->TickComponent(0.3f, LEVELTICK_All, nullptr);

	TestEqual(TEXT("Actor 1 docked and attached to Actor 2"), Actor1->GetAttachParentActor(), static_cast<AActor*>(Actor2));
	TestFalse(TEXT("Actor 1 interpolation finished"), Ctrl1->bIsInterpolating);
	TestTrue(TEXT("Socket 1 occupied"), Socket1->bIsOccupied);
	TestTrue(TEXT("Socket 2 occupied"), Socket2->bIsOccupied);

	// Phase 5: Reverse Symmetry — Detach, position within range, and release Hand 2 (Right Hand)
	Ctrl1->DetachFromSocket();
	TestNull(TEXT("Actor 1 detached from Actor 2"), Actor1->GetAttachParentActor());

	Actor1->SetActorLocation(FVector(-7.0f, 0.0f, 100.0f));
	Actor2->SetActorLocation(FVector(7.0f, 0.0f, 100.0f));

	Ctrl1->NotifyGrabbed();
	Ctrl2->NotifyGrabbed();
	Ctrl1->TickComponent(0.016f, LEVELTICK_All, nullptr);
	Ctrl2->TickComponent(0.016f, LEVELTICK_All, nullptr);

	TestTrue(TEXT("Re-acquired candidate on Left"), Ctrl1->bHasCandidate && Ctrl1->bCanSnap);
	TestTrue(TEXT("Re-acquired candidate on Right"), Ctrl2->bHasCandidate && Ctrl2->bCanSnap);

	Ctrl2->NotifyDropped();
	TestTrue(TEXT("Releasing Right hand starts magnetic snap interpolation"), Ctrl2->bIsInterpolating);

	Ctrl2->TickComponent(0.1f, LEVELTICK_All, nullptr);
	Ctrl2->TickComponent(0.3f, LEVELTICK_All, nullptr);

	TestEqual(TEXT("Actor 2 docked and attached to Actor 1"), Actor2->GetAttachParentActor(), static_cast<AActor*>(Actor1));
	TestFalse(TEXT("Actor 2 interpolation finished"), Ctrl2->bIsInterpolating);
	TestTrue(TEXT("Socket 1 occupied"), Socket1->bIsOccupied);
	TestTrue(TEXT("Socket 2 occupied"), Socket2->bIsOccupied);

	PointSnapTestHelpers::DestroyTestWorld(World);
	return true;
}

// 7. Assembly Validation Modes (AllSocketsOccupied vs RequiredSocketsOccupied)
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPointSnapAssemblyValidationModesTest,
	"PointSnap.Assembly.ValidationModes",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FPointSnapAssemblyValidationModesTest::RunTest(const FString& Parameters)
{
	UWorld* World = PointSnapTestHelpers::CreateTestWorld();

	AStaticMeshActor* Actor = PointSnapTestHelpers::SpawnTestPart(World, FVector::ZeroVector, FVector::OneVector);
	USnapControllerComponent* Ctrl = NewObject<USnapControllerComponent>(Actor, TEXT("Ctrl"));
	Ctrl->bEnableAssemblyTracking = true;
	Ctrl->RegisterComponent();

	USnapSocketComponent* SocketA = NewObject<USnapSocketComponent>(Actor, TEXT("PortA"));
	SocketA->RegisterComponent();

	USnapSocketComponent* SocketB = NewObject<USnapSocketComponent>(Actor, TEXT("PortB"));
	SocketB->RegisterComponent();

	// Case 1: AllSocketsOccupied mode
	Ctrl->ValidationMode = ESnapValidationMode::AllSocketsOccupied;
	TestFalse(TEXT("Initially incomplete when sockets unoccupied"), Ctrl->CheckIsFullyAssembled());

	SocketA->bIsOccupied = true;
	TestFalse(TEXT("Still incomplete when only PortA occupied in AllSocketsOccupied mode"), Ctrl->CheckIsFullyAssembled());

	// Case 2: RequiredSocketsOccupied mode
	Ctrl->ValidationMode = ESnapValidationMode::RequiredSocketsOccupied;
	Ctrl->RequiredSocketNames.Empty();
	Ctrl->RequiredSocketNames.Add(FName(TEXT("PortA")));
	TestTrue(TEXT("Complete when only required PortA is occupied"), Ctrl->CheckIsFullyAssembled());

	Ctrl->RequiredSocketNames.Add(FName(TEXT("PortB")));
	TestFalse(TEXT("Incomplete when PortB is also required but unoccupied"), Ctrl->CheckIsFullyAssembled());

	SocketB->bIsOccupied = true;
	TestTrue(TEXT("Complete when both required PortA and PortB are occupied"), Ctrl->CheckIsFullyAssembled());

	// Case 3: Available socket names resolution (including SCS editor context)
	TArray<FName> AvailableSockets = Ctrl->GetAvailableSocketNames();
	TestEqual(TEXT("Found 2 available sockets on actor"), AvailableSockets.Num(), 2);
	TestTrue(TEXT("Contains PortA"), AvailableSockets.Contains(FName(TEXT("PortA"))));
	TestTrue(TEXT("Contains PortB"), AvailableSockets.Contains(FName(TEXT("PortB"))));

#if WITH_EDITOR
	UBlueprintGeneratedClass* TestBPGC = NewObject<UBlueprintGeneratedClass>();
	USimpleConstructionScript* SCS = NewObject<USimpleConstructionScript>(TestBPGC);
	TestBPGC->SimpleConstructionScript = SCS;

	USCS_Node* Node1 = NewObject<USCS_Node>(SCS);
	Node1->ComponentClass = USnapSocketComponent::StaticClass();
	Node1->SetVariableName(FName(TEXT("SCS_Socket_Front")), false);
	SCS->AddNode(Node1);

	USCS_Node* Node2 = NewObject<USCS_Node>(SCS);
	Node2->ComponentClass = USnapSocketComponent::StaticClass();
	Node2->SetVariableName(FName(TEXT("SCS_Socket_Rear")), false);
	SCS->AddNode(Node2);

	USnapControllerComponent* TemplateCtrl = NewObject<USnapControllerComponent>(TestBPGC, TEXT("TemplateCtrl"));
	TArray<FName> SCSSockets = TemplateCtrl->GetAvailableSocketNames();
	TestTrue(TEXT("Contains SCS_Socket_Front"), SCSSockets.Contains(FName(TEXT("SCS_Socket_Front"))));
	TestTrue(TEXT("Contains SCS_Socket_Rear"), SCSSockets.Contains(FName(TEXT("SCS_Socket_Rear"))));
#endif

	PointSnapTestHelpers::DestroyTestWorld(World);
	return true;
}

// 8. Recursive Sub-Assembly Completion Validation
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPointSnapSubAssemblyCompletionTest,
	"PointSnap.Assembly.SubAssemblyCompletionValidation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FPointSnapSubAssemblyCompletionTest::RunTest(const FString& Parameters)
{
	UWorld* World = PointSnapTestHelpers::CreateTestWorld();

	// Root Actor (e.g. Rocket Body)
	AStaticMeshActor* RootActor = PointSnapTestHelpers::SpawnTestPart(World, FVector::ZeroVector, FVector::OneVector);
	USnapControllerComponent* RootCtrl = NewObject<USnapControllerComponent>(RootActor, TEXT("RootCtrl"));
	RootCtrl->bEnableAssemblyTracking = true;
	RootCtrl->ValidationMode = ESnapValidationMode::AllSocketsOccupied;
	RootCtrl->RegisterComponent();

	USnapSocketComponent* RootSocket = NewObject<USnapSocketComponent>(RootActor, TEXT("RootSocket"));
	RootSocket->RegisterComponent();

	// Sub-Assembly Actor (e.g. Stage 2 with its own tracking enabled)
	AStaticMeshActor* SubActor = PointSnapTestHelpers::SpawnTestPart(World, FVector(0.0f, 0.0f, 100.0f), FVector::OneVector);
	USnapControllerComponent* SubCtrl = NewObject<USnapControllerComponent>(SubActor, TEXT("SubCtrl"));
	SubCtrl->bEnableAssemblyTracking = true;
	SubCtrl->ValidationMode = ESnapValidationMode::AllSocketsOccupied;
	SubCtrl->RegisterComponent();

	USnapSocketComponent* SubParentSocket = NewObject<USnapSocketComponent>(SubActor, TEXT("SubParentSocket"));
	SubParentSocket->RegisterComponent();

	USnapSocketComponent* SubChildSocket = NewObject<USnapSocketComponent>(SubActor, TEXT("SubChildSocket"));
	SubChildSocket->RegisterComponent();

	// Connect SubParentSocket to RootSocket
	RootSocket->bIsOccupied = true;
	RootSocket->ConnectedComponent = SubParentSocket;
	SubParentSocket->bIsOccupied = true;
	SubParentSocket->ConnectedComponent = RootSocket;
	SubActor->AttachToActor(RootActor, FAttachmentTransformRules::KeepWorldTransform);

	// Root checks completion: SubActor still has unoccupied SubChildSocket
	TestFalse(TEXT("Root reports incomplete while connected sub-assembly has empty socket"), RootCtrl->CheckIsFullyAssembled());

	// Now complete the sub-assembly
	SubChildSocket->bIsOccupied = true;
	TestTrue(TEXT("Root reports complete when connected sub-assembly completes its own sockets"), RootCtrl->CheckIsFullyAssembled());

	PointSnapTestHelpers::DestroyTestWorld(World);
	return true;
}

// 9. Completion and Broken Delegates Broadcast
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPointSnapAssemblyDelegatesTest,
	"PointSnap.Assembly.CompletionAndBrokenDelegates",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FPointSnapAssemblyDelegatesTest::RunTest(const FString& Parameters)
{
	UWorld* World = PointSnapTestHelpers::CreateTestWorld();

	AStaticMeshActor* Actor = PointSnapTestHelpers::SpawnTestPart(World, FVector::ZeroVector, FVector::OneVector);
	USnapControllerComponent* Ctrl = NewObject<USnapControllerComponent>(Actor, TEXT("Ctrl"));
	Ctrl->bEnableAssemblyTracking = true;
	Ctrl->ValidationMode = ESnapValidationMode::AllSocketsOccupied;
	Ctrl->RegisterComponent();

	USnapSocketComponent* Socket = NewObject<USnapSocketComponent>(Actor, TEXT("Socket"));
	Socket->RegisterComponent();

	ASnapTestMockActor* DelegateListener = World->SpawnActor<ASnapTestMockActor>();
	TestNotNull(TEXT("Delegate listener spawned"), DelegateListener);
	if (DelegateListener)
	{
		Ctrl->OnSubAssemblyCompleted.AddDynamic(DelegateListener, &ASnapTestMockActor::HandleSubAssemblyCompleted);
		Ctrl->OnFullAssemblyCompleted.AddDynamic(DelegateListener, &ASnapTestMockActor::HandleFullAssemblyCompleted);
		Ctrl->OnAssemblyBroken.AddDynamic(DelegateListener, &ASnapTestMockActor::HandleAssemblyBroken);
	}

	Ctrl->bIsFullyAssembled = false;

	// Simulate socket occupation and state evaluation
	Socket->bIsOccupied = true;
	const bool bCompleted = Ctrl->EvaluateAssemblyState(nullptr);
	TestTrue(TEXT("EvaluateAssemblyState reports completed"), bCompleted);
	TestTrue(TEXT("Ctrl bIsFullyAssembled marked true"), Ctrl->bIsFullyAssembled);
	if (DelegateListener)
	{
		TestEqual(TEXT("OnSubAssemblyCompleted fired once"), DelegateListener->SubAssemblyCompletedCount, 1);
		TestEqual(TEXT("OnFullAssemblyCompleted fired once"), DelegateListener->FullAssemblyCompletedCount, 1);
		TestEqual(TEXT("OnAssemblyBroken has not fired yet"), DelegateListener->AssemblyBrokenCount, 0);
	}

	// Simulate socket detachment and break evaluation
	Socket->bIsOccupied = false;
	const bool bAfterBreak = Ctrl->EvaluateAssemblyState(Actor);
	TestFalse(TEXT("EvaluateAssemblyState reports broken/incomplete"), bAfterBreak);
	TestFalse(TEXT("Ctrl bIsFullyAssembled marked false"), Ctrl->bIsFullyAssembled);
	if (DelegateListener)
	{
		TestEqual(TEXT("OnAssemblyBroken fired once"), DelegateListener->AssemblyBrokenCount, 1);
		TestEqual(TEXT("OnAssemblyBroken reports Actor as broken part"), DelegateListener->LastBrokenDetachedPart.Get(), static_cast<AActor*>(Actor));
	}

	PointSnapTestHelpers::DestroyTestWorld(World);
	return true;
}

// 10. Role Enforcement (Male / Female / Bidirectional)
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPointSnapRoleEnforcementTest,
	"PointSnap.Socket.RoleEnforcement",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FPointSnapRoleEnforcementTest::RunTest(const FString& Parameters)
{
	UWorld* World = PointSnapTestHelpers::CreateTestWorld();

	USnapSocketProfile* StandardProfile = PointSnapTestHelpers::CreateTestProfile(TEXT("StandardPort"), true);
	USnapSocketProfile* BidirProfile = PointSnapTestHelpers::CreateTestProfile(TEXT("BidirPort"), false);

	AStaticMeshActor* ActorMale1 = PointSnapTestHelpers::SpawnTestPart(World, FVector(0.0f, 0.0f, 0.0f), FVector::OneVector);
	USnapSocketComponent* Male1 = NewObject<USnapSocketComponent>(ActorMale1, TEXT("Male1"));
	Male1->SocketProfile = StandardProfile;
	Male1->SocketRole = ESocketRole::Plug; // Male
	Male1->RegisterComponent();

	AStaticMeshActor* ActorMale2 = PointSnapTestHelpers::SpawnTestPart(World, FVector(50.0f, 0.0f, 0.0f), FVector::OneVector);
	USnapSocketComponent* Male2 = NewObject<USnapSocketComponent>(ActorMale2, TEXT("Male2"));
	Male2->SocketProfile = StandardProfile;
	Male2->SocketRole = ESocketRole::Plug; // Male
	Male2->RegisterComponent();

	AStaticMeshActor* ActorFemale = PointSnapTestHelpers::SpawnTestPart(World, FVector(100.0f, 0.0f, 0.0f), FVector::OneVector);
	USnapSocketComponent* Female = NewObject<USnapSocketComponent>(ActorFemale, TEXT("Female"));
	Female->SocketProfile = StandardProfile;
	Female->SocketRole = ESocketRole::Receiver; // Female
	Female->RegisterComponent();

	AStaticMeshActor* ActorBidir1 = PointSnapTestHelpers::SpawnTestPart(World, FVector(150.0f, 0.0f, 0.0f), FVector::OneVector);
	USnapSocketComponent* Bidir1 = NewObject<USnapSocketComponent>(ActorBidir1, TEXT("Bidir1"));
	Bidir1->SocketProfile = BidirProfile;
	Bidir1->SocketRole = ESocketRole::Bidirectional;
	Bidir1->RegisterComponent();

	AStaticMeshActor* ActorBidir2 = PointSnapTestHelpers::SpawnTestPart(World, FVector(200.0f, 0.0f, 0.0f), FVector::OneVector);
	USnapSocketComponent* Bidir2 = NewObject<USnapSocketComponent>(ActorBidir2, TEXT("Bidir2"));
	Bidir2->SocketProfile = BidirProfile;
	Bidir2->SocketRole = ESocketRole::Bidirectional;
	Bidir2->RegisterComponent();

	TestFalse(TEXT("Male cannot dock to Male"), Male1->IsCompatibleWith(Male2));
	TestTrue(TEXT("Male docks to Female"), Male1->IsCompatibleWith(Female));
	TestTrue(TEXT("Female docks to Male"), Female->IsCompatibleWith(Male1));
	TestTrue(TEXT("Bidirectional docks to Bidirectional"), Bidir1->IsCompatibleWith(Bidir2));
	TestFalse(TEXT("Bidirectional does not dock to incompatible Male"), Bidir1->IsCompatibleWith(Male1));

	PointSnapTestHelpers::DestroyTestWorld(World);
	return true;
}

// 11. Angle Tolerance Cone Test
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPointSnapAngleToleranceConeTest,
	"PointSnap.Socket.AngleToleranceCone",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FPointSnapAngleToleranceConeTest::RunTest(const FString& Parameters)
{
	UWorld* World = PointSnapTestHelpers::CreateTestWorld();

	USnapSocketProfile* AngleProf1 = PointSnapTestHelpers::CreateTestProfile(TEXT("TestAngleProf1"));
	AngleProf1->AngleToleranceDegrees = 15.0f;
	USnapSocketProfile* AngleProf2 = PointSnapTestHelpers::CreateTestProfile(TEXT("TestAngleProf2"));
	AngleProf2->AngleToleranceDegrees = 15.0f;

	AStaticMeshActor* Actor1 = PointSnapTestHelpers::SpawnTestPart(World, FVector::ZeroVector, FVector::OneVector);
	USnapSocketComponent* Socket1 = NewObject<USnapSocketComponent>(Actor1, TEXT("Socket1"));
	Socket1->SocketProfile = AngleProf1;
	Socket1->RegisterComponent();

	AStaticMeshActor* Actor2 = PointSnapTestHelpers::SpawnTestPart(World, FVector(10.0f, 0.0f, 0.0f), FVector::OneVector);
	USnapSocketComponent* Socket2 = NewObject<USnapSocketComponent>(Actor2, TEXT("Socket2"));
	Socket2->SocketProfile = AngleProf2;
	Socket2->RegisterComponent();

	// Case 1: Perfectly facing opposite (Forward vectors (1,0,0) and (-1,0,0) -> dot = -1.0, angle = 0)
	Socket1->SetWorldRotation(FRotator::ZeroRotator); // forward = (1, 0, 0)
	Socket2->SetWorldRotation(FRotator(0.0f, 180.0f, 0.0f)); // forward = (-1, 0, 0)
	TestTrue(TEXT("Sockets facing directly opposite are within 15 deg tolerance cone"), Socket1->IsFacing(Socket2));

	// Case 2: Rotate Socket2 by 45 deg -> angle diff = 45 deg > 15 deg tolerance
	Socket2->SetWorldRotation(FRotator(0.0f, 135.0f, 0.0f));
	TestFalse(TEXT("Sockets rotated by 45 deg exceed 15 deg tolerance cone"), Socket1->IsFacing(Socket2));

	// Case 3: Relax tolerance on Profile1 to 60 deg -> 45 deg is now accepted
	AngleProf1->AngleToleranceDegrees = 60.0f;
	TestTrue(TEXT("Sockets rotated by 45 deg accepted when tolerance is relaxed to 60 deg"), Socket1->IsFacing(Socket2));

	PointSnapTestHelpers::DestroyTestWorld(World);
	return true;
}

// 12. Matrix Feedback & Tension Rule Symmetry Lookup
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPointSnapMatrixFeedbackAndTensionLookupTest,
	"PointSnap.Matrix.FeedbackAndTensionLookup",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FPointSnapMatrixFeedbackAndTensionLookupTest::RunTest(const FString& Parameters)
{
	UPointSnapSettings* Settings = GetMutableDefault<UPointSnapSettings>();
	const TArray<TSoftObjectPtr<USnapSocketProfile>> SavedProfiles = Settings->RegisteredProfiles;
	const TArray<FSnapPairInteractionRule> SavedInline = Settings->InlineRules;
	const TSoftObjectPtr<USnapInteractionMatrix> SavedMatrix = Settings->DefaultInteractionMatrix;

	Settings->DefaultInteractionMatrix.Reset();
	Settings->InlineRules.Empty();

	USnapSocketProfile* HeavyPipeProf = PointSnapTestHelpers::CreateTestProfile(TEXT("TestHeavyPipeProf"));
	USnapSocketProfile* PumpValveProf = PointSnapTestHelpers::CreateTestProfile(TEXT("TestPumpValveProf"));

	FSnapPairInteractionRule& HeavyPipeRule = Settings->GetOrCreateRuleMutable(HeavyPipeProf, PumpValveProf);
	HeavyPipeRule.bCanConnect = true;
	HeavyPipeRule.DetachTensionDistance = 32.0f;

	// Symmetrical lookup: (A, B) and (B, A) must resolve to the same rule and tension threshold
	const FSnapPairInteractionRule* ForwardRule = Settings->FindInteractionRule(HeavyPipeProf, PumpValveProf);
	const FSnapPairInteractionRule* ReverseRule = Settings->FindInteractionRule(PumpValveProf, HeavyPipeProf);
	TestNotNull(TEXT("Forward rule resolved"), ForwardRule);
	TestNotNull(TEXT("Reverse rule resolved"), ReverseRule);
	if (ForwardRule && ReverseRule)
	{
		TestEqual(TEXT("Forward DetachTensionDistance matches configured 32 cm"), ForwardRule->DetachTensionDistance, 32.0f);
		TestEqual(TEXT("Reverse DetachTensionDistance matches configured 32 cm"), ReverseRule->DetachTensionDistance, 32.0f);
	}

	Settings->RegisteredProfiles = SavedProfiles;
	Settings->InlineRules = SavedInline;
	Settings->DefaultInteractionMatrix = SavedMatrix;
	return true;
}

// 13. Live Sync from USnapSocketProfile DataAsset to Sockets & Effective Role
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPointSnapSocketProfileInlineSyncTest,
	"PointSnap.Socket.ProfileInlineSync",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FPointSnapSocketProfileInlineSyncTest::RunTest(const FString& Parameters)
{
	UWorld* World = PointSnapTestHelpers::CreateTestWorld();
	TestNotNull(TEXT("World created for profile live sync test"), World);
	if (!World)
	{
		return false;
	}

	USnapSocketProfile* Profile = NewObject<USnapSocketProfile>(GetTransientPackage(), TEXT("LiveSyncProfile"));
	Profile->GhostMode = ESnapGhostMode::Cylinder;
	Profile->ConnectorCylinderRadius = 2.0f;
	Profile->ConnectorCylinderLength = 4.0f;
	Profile->bIsDirectional = false;

	AStaticMeshActor* Actor = PointSnapTestHelpers::SpawnTestPart(World, FVector::ZeroVector, FVector::OneVector);
	USnapSocketComponent* Socket = NewObject<USnapSocketComponent>(Actor, TEXT("LiveSyncSocket"));
	Socket->SocketProfile = Profile;
	Socket->RegisterComponent();

	// Non-directional profile forces effective role to Bidirectional
	Socket->SocketRole = ESocketRole::Plug;
	TestEqual(TEXT("Non-directional socket resolves GetEffectiveRole() as Bidirectional"), Socket->GetEffectiveRole(), ESocketRole::Bidirectional);
	Socket->SocketRole = ESocketRole::Bidirectional;

#if WITH_EDITOR
	// Editing profile in a separate tab must immediately propagate to referencing sockets
	Profile->bIsDirectional = true;
	Profile->ConnectorCylinderRadius = 5.5f;
	Profile->ConnectorCylinderLength = 11.0f;
	FProperty* DirProp = FindFProperty<FProperty>(USnapSocketProfile::StaticClass(), GET_MEMBER_NAME_CHECKED(USnapSocketProfile, bIsDirectional));
	FPropertyChangedEvent ChangedEvent(DirProp);
	Profile->PostEditChangeProperty(ChangedEvent);

	TestTrue(TEXT("Socket bIsDirectional synced live from Profile"), Socket->bIsDirectional);
	TestEqual(TEXT("Directional socket switched from Bidirectional to Receiver"), Socket->GetEffectiveRole(), ESocketRole::Receiver);
	TestEqual(TEXT("Socket GetConnectorCylinderRadius reads live updated 5.5 cm"), Socket->GetConnectorCylinderRadius(), 5.5f);
	TestEqual(TEXT("Socket GetConnectorCylinderLength reads live updated 11.0 cm"), Socket->GetConnectorCylinderLength(), 11.0f);
#endif

	PointSnapTestHelpers::DestroyTestWorld(World);
	return true;
}

// 14. Two-Handed Grab Tension Physics and Detachment
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPointSnapTwoHandedTensionTest,
	"PointSnap.Physics.TwoHandedTensionDetach",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FPointSnapTwoHandedTensionTest::RunTest(const FString& Parameters)
{
	UWorld* World = PointSnapTestHelpers::CreateTestWorld();

	AStaticMeshActor* Actor1 = PointSnapTestHelpers::SpawnTestPart(World, FVector::ZeroVector, FVector::OneVector);
	USnapControllerComponent* Ctrl1 = NewObject<USnapControllerComponent>(Actor1, TEXT("Ctrl1"));
	Ctrl1->bOverride_EnableTensionDisassembly = true;
	Ctrl1->bEnableTensionDisassembly = true;
	Ctrl1->RegisterComponent();

	AStaticMeshActor* Actor2 = PointSnapTestHelpers::SpawnTestPart(World, FVector(10.0f, 0.0f, 0.0f), FVector::OneVector);
	USnapControllerComponent* Ctrl2 = NewObject<USnapControllerComponent>(Actor2, TEXT("Ctrl2"));
	Ctrl2->bOverride_EnableTensionDisassembly = true;
	Ctrl2->bEnableTensionDisassembly = true;
	Ctrl2->RegisterComponent();

	USnapSocketComponent* Socket1 = NewObject<USnapSocketComponent>(Actor1, TEXT("Socket1"));
	Socket1->RegisterComponent();
	USnapSocketComponent* Socket2 = NewObject<USnapSocketComponent>(Actor2, TEXT("Socket2"));
	Socket2->RegisterComponent();

	// Dock Actor2 to Actor1
	Socket1->bIsOccupied = true;
	Socket1->ConnectedComponent = Socket2;
	Socket2->bIsOccupied = true;
	Socket2->ConnectedComponent = Socket1;
	Actor2->AttachToActor(Actor1, FAttachmentTransformRules::KeepWorldTransform);

	TestEqual(TEXT("Initially Actor2 attached to Actor1"), Actor2->GetAttachParentActor(), static_cast<AActor*>(Actor1));

	// Isolate test from project DefaultEngine.ini overrides
	UPointSnapSettings* MutableSettings = GetMutableDefault<UPointSnapSettings>();
	const float SavedTensionDistance = MutableSettings ? MutableSettings->DefaultDetachTensionDistance : 18.0f;
	if (MutableSettings)
	{
		MutableSettings->DefaultDetachTensionDistance = 18.0f;
	}

	// Test tension calculation against DefaultDetachTensionDistance (18.0 cm)
	const float EffectiveThreshold = Ctrl1->GetEffectiveDetachTensionDistance();
	const float LowTensionDistance = 10.0f;
	TestTrue(TEXT("Low tension distance is below default detach threshold"), LowTensionDistance < EffectiveThreshold);

	const float HighTensionDistance = 35.0f;
	TestTrue(TEXT("High tension distance exceeds default detach threshold"), HighTensionDistance >= EffectiveThreshold);

	Ctrl1->DetachFromSocket(Socket1);
	TestNull(TEXT("Actor2 detached after exceeding tension threshold"), Actor2->GetAttachParentActor());

	if (MutableSettings)
	{
		MutableSettings->DefaultDetachTensionDistance = SavedTensionDistance;
	}

	PointSnapTestHelpers::DestroyTestWorld(World);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPointSnapCopySocketSettingsTest,
	"PointSnap.Editor.CopySocketSettingsFromSibling",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FPointSnapCopySocketSettingsTest::RunTest(const FString& Parameters)
{
	UWorld* World = PointSnapTestHelpers::CreateTestWorld();

	AStaticMeshActor* Actor = PointSnapTestHelpers::SpawnTestPart(World, FVector::ZeroVector, FVector::OneVector);

	USnapSocketProfile* DockProfile = PointSnapTestHelpers::CreateTestProfile(TEXT("DockCopy"), true);
	DockProfile->SnapRadius = 42.0f;
	DockProfile->SearchRadius = 84.0f;
	DockProfile->AngleToleranceDegrees = 22.5f;
	DockProfile->RollMode = ESocketRollMode::Stepped;
	DockProfile->RollSnapSteps = 6;
	DockProfile->GhostMode = ESnapGhostMode::MeshGhost;
	DockProfile->ConnectorCylinderRadius = 3.5f;
	DockProfile->ConnectorCylinderLength = 7.0f;

	USnapSocketComponent* SocketA = NewObject<USnapSocketComponent>(Actor, TEXT("MainDock"));
	SocketA->SocketProfile = DockProfile;
	SocketA->SocketRole = ESocketRole::Plug;
	SocketA->bDrawArrow = false;
	SocketA->ArrowSize = 44.0f;
	SocketA->bShowGhost = false;
	SocketA->RegisterComponent();

	USnapSocketComponent* SocketB = NewObject<USnapSocketComponent>(Actor, TEXT("SecondaryDock"));
	SocketB->RegisterComponent();

	// 1. Copy Settings directly
	SocketB->CopySettingsFrom(SocketA);

	TestEqual(TEXT("SocketProfile copied"), SocketB->SocketProfile.Get(), DockProfile);
	TestEqual(TEXT("SocketRole copied"), SocketB->SocketRole, ESocketRole::Plug);
	TestEqual(TEXT("SnapRadius via profile copied"), SocketB->GetSnapRadius(), 42.0f);
	TestEqual(TEXT("SearchRadius via profile copied"), SocketB->GetSearchRadius(), 84.0f);
	TestEqual(TEXT("AngleToleranceDegrees via profile copied"), SocketB->GetAngleToleranceDegrees(), 22.5f);
	TestEqual(TEXT("RollMode via profile copied"), SocketB->GetRollMode(), ESocketRollMode::Stepped);
	TestEqual(TEXT("RollSnapSteps via profile copied"), SocketB->GetRollSnapSteps(), 6);
	TestFalse(TEXT("bDrawArrow copied"), SocketB->bDrawArrow);
	TestEqual(TEXT("ArrowSize copied"), SocketB->ArrowSize, 44.0f);
	TestFalse(TEXT("bShowGhost copied"), SocketB->bShowGhost);
	TestEqual(TEXT("GhostMode via profile copied"), SocketB->GetGhostMode(), ESnapGhostMode::MeshGhost);
	TestEqual(TEXT("ConnectorCylinderRadius via profile copied"), SocketB->GetConnectorCylinderRadius(), 3.5f);
	TestEqual(TEXT("ConnectorCylinderLength via profile copied"), SocketB->GetConnectorCylinderLength(), 7.0f);

	// 2. Unique identification preserved
	TestEqual(TEXT("SocketB retains its own FName"), SocketB->GetFName(), FName(TEXT("SecondaryDock")));

	PointSnapTestHelpers::DestroyTestWorld(World);
	return true;
}

// ===================================================================
// V2 Data Layer Tests: USnapSocketProfile
// ===================================================================

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPointSnapSocketProfileTest,
	"PointSnap.Data.SocketProfile",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FPointSnapSocketProfileTest::RunTest(const FString& Parameters)
{
	UWorld* World = PointSnapTestHelpers::CreateTestWorld();
	TestNotNull(TEXT("Test world created"), World);
	if (!World)
	{
		return false;
	}

	// 1. Instantiation and Default Values Verification
	USnapSocketProfile* Profile = NewObject<USnapSocketProfile>(GetTransientPackage(), TEXT("TestSocketProfile"));
	TestNotNull(TEXT("Profile instantiated via NewObject"), Profile);
	if (!Profile)
	{
		PointSnapTestHelpers::DestroyTestWorld(World);
		return false;
	}

	// Core Identification Defaults
	TestTrue(TEXT("Default bIsDirectional is true"), Profile->bIsDirectional);

	// Geometry & Magnetics Defaults (V2 tightening)
	TestEqual(TEXT("Default SnapRadius is 10.0 cm"), Profile->SnapRadius, 10.0f);
	TestEqual(TEXT("Default SearchRadius is 20.0 cm"), Profile->SearchRadius, 20.0f);
	TestEqual(TEXT("Default AngleToleranceDegrees is 45.0 deg"), Profile->AngleToleranceDegrees, 45.0f);
	TestEqual(TEXT("Default RollMode is Fixed"), Profile->RollMode, ESocketRollMode::Fixed);
	TestEqual(TEXT("Default RollSnapSteps is 4"), Profile->RollSnapSteps, 4);

	// Ghost Defaults
	TestEqual(TEXT("Default GhostMode is Cylinder"), Profile->GhostMode, ESnapGhostMode::Cylinder);
	TestEqual(TEXT("Default ConnectorCylinderRadius is 2.0 cm"), Profile->ConnectorCylinderRadius, 2.0f);
	TestEqual(TEXT("Default ConnectorCylinderLength is 4.0 cm"), Profile->ConnectorCylinderLength, 4.0f);
	TestNull(TEXT("Default GhostMaterial is null"), Profile->GhostMaterial.Get());
	TestNull(TEXT("Default ReadyToSnapMaterial is null"), Profile->ReadyToSnapMaterial.Get());
	TestEqual(TEXT("Default GhostScale is 1.0"), Profile->GhostScale, 1.0f);

	// Fallback Feedback Defaults
	TestNull(TEXT("Default SnapSound is null"), Profile->DefaultSnapSound.Get());
	TestNull(TEXT("Default DetachSound is null"), Profile->DefaultDetachSound.Get());
	TestNull(TEXT("Default SnapHaptic is null"), Profile->DefaultSnapHaptic.Get());
	TestNull(TEXT("Default DetachHaptic is null"), Profile->DefaultDetachHaptic.Get());

	// 2. Property Mutation and Reading
	Profile->bIsDirectional = false;
	Profile->SnapRadius = 15.0f;
	Profile->SearchRadius = 35.0f;
	Profile->AngleToleranceDegrees = 25.0f;
	Profile->RollMode = ESocketRollMode::Stepped;
	Profile->RollSnapSteps = 8;
	Profile->GhostMode = ESnapGhostMode::MeshGhost;
	Profile->ConnectorCylinderRadius = 3.5f;
	Profile->ConnectorCylinderLength = 7.0f;

	TestFalse(TEXT("Updated bIsDirectional read back"), Profile->bIsDirectional);
	TestEqual(TEXT("Updated SnapRadius read back"), Profile->SnapRadius, 15.0f);
	TestEqual(TEXT("Updated SearchRadius read back"), Profile->SearchRadius, 35.0f);
	TestEqual(TEXT("Updated AngleToleranceDegrees read back"), Profile->AngleToleranceDegrees, 25.0f);
	TestEqual(TEXT("Updated RollMode read back"), Profile->RollMode, ESocketRollMode::Stepped);
	TestEqual(TEXT("Updated RollSnapSteps read back"), Profile->RollSnapSteps, 8);
	TestEqual(TEXT("Updated GhostMode read back"), Profile->GhostMode, ESnapGhostMode::MeshGhost);
	TestEqual(TEXT("Updated ConnectorCylinderRadius read back"), Profile->ConnectorCylinderRadius, 3.5f);
	TestEqual(TEXT("Updated ConnectorCylinderLength read back"), Profile->ConnectorCylinderLength, 7.0f);

	// 3. Component Delegation via Getters
	AStaticMeshActor* PartActor = PointSnapTestHelpers::SpawnTestPart(World, FVector::ZeroVector, FVector::OneVector);
	USnapSocketComponent* Socket = NewObject<USnapSocketComponent>(PartActor, TEXT("InlineTestSocket"));
	Socket->SocketProfile = Profile;
	Socket->RegisterComponent();

	// Verify that component getters reflect profile values
	TestEqual(TEXT("Socket reads EffectiveProfile"), Socket->GetEffectiveProfile(), static_cast<const USnapSocketProfile*>(Profile));
	TestFalse(TEXT("Socket reads bIsDirectional from Profile"), Socket->bIsDirectional);
	TestEqual(TEXT("Socket reads SnapRadius from Profile"), Socket->GetSnapRadius(), 15.0f);
	TestEqual(TEXT("Socket reads SearchRadius from Profile"), Socket->GetSearchRadius(), 35.0f);
	TestEqual(TEXT("Socket reads AngleToleranceDegrees from Profile"), Socket->GetAngleToleranceDegrees(), 25.0f);
	TestEqual(TEXT("Socket reads RollMode from Profile"), Socket->GetRollMode(), ESocketRollMode::Stepped);
	TestEqual(TEXT("Socket reads RollSnapSteps from Profile"), Socket->GetRollSnapSteps(), 8);
	TestEqual(TEXT("Socket reads GhostMode from Profile"), Socket->GetGhostMode(), ESnapGhostMode::MeshGhost);
	TestEqual(TEXT("Socket reads ConnectorCylinderRadius from Profile"), Socket->GetConnectorCylinderRadius(), 3.5f);
	TestEqual(TEXT("Socket reads ConnectorCylinderLength from Profile"), Socket->GetConnectorCylinderLength(), 7.0f);

	// 4. Registering/creating a socket with SocketProfile == nullptr auto-assigns DefaultSocketProfile
	USnapSocketComponent* DefaultSocket = NewObject<USnapSocketComponent>(PartActor, TEXT("DefaultProfileTestSocket"));
	DefaultSocket->RegisterComponent();
	const USnapSocketProfile* ExpectedDefaultProfile = UPointSnapSettings::Get() ? UPointSnapSettings::Get()->ResolveEffectiveProfile(nullptr) : nullptr;
	TestEqual(TEXT("Newly created SocketProfile auto-assigns DefaultSocketProfile"), static_cast<const USnapSocketProfile*>(DefaultSocket->SocketProfile.Get()), ExpectedDefaultProfile);
	TestEqual(TEXT("GetEffectiveProfile() resolves DefaultSocketProfile"), DefaultSocket->GetEffectiveProfile(), ExpectedDefaultProfile);

	PointSnapTestHelpers::DestroyTestWorld(World);
	return true;
}

// ===================================================================
// V2 Data Layer Tests: USnapInteractionMatrix
// ===================================================================

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPointSnapInteractionMatrixTest,
	"PointSnap.Data.InteractionMatrix",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FPointSnapInteractionMatrixTest::RunTest(const FString& Parameters)
{
	USnapInteractionMatrix* Matrix = NewObject<USnapInteractionMatrix>(GetTransientPackage(), TEXT("TestInteractionMatrix"));
	TestNotNull(TEXT("Interaction matrix instantiated via NewObject"), Matrix);
	if (!Matrix)
	{
		return false;
	}

	USnapSocketProfile* ProfMount = PointSnapTestHelpers::CreateTestProfile(TEXT("MatrixMount"));
	USnapSocketProfile* ProfScope = PointSnapTestHelpers::CreateTestProfile(TEXT("MatrixScope"));
	USnapSocketProfile* ProfPipe = PointSnapTestHelpers::CreateTestProfile(TEXT("MatrixPipe"));
	USnapSocketProfile* ProfHV = PointSnapTestHelpers::CreateTestProfile(TEXT("MatrixHV"));
	USnapSocketProfile* ProfWater = PointSnapTestHelpers::CreateTestProfile(TEXT("MatrixWater"));
	USnapSocketProfile* ProfUnknown = PointSnapTestHelpers::CreateTestProfile(TEXT("MatrixUnknown"));
	USnapSocketProfile* ProfFoo = PointSnapTestHelpers::CreateTestProfile(TEXT("MatrixFoo"));
	USnapSocketProfile* ProfBar = PointSnapTestHelpers::CreateTestProfile(TEXT("MatrixBar"));

	// 1. Initial State
	TestEqual(TEXT("Fresh matrix has 0 rules"), Matrix->Rules.Num(), 0);
	TestFalse(TEXT("CanInteract on empty matrix returns false for arbitrary profiles"), Matrix->CanInteract(ProfFoo, ProfBar));
	TestNull(TEXT("FindRule on empty matrix returns null"), Matrix->FindRule(ProfFoo, ProfBar));

	// 2. Asymmetric Pair Registration and Lookup (ProfileA != ProfileB)
	{
		FSnapPairInteractionRule AsymRule;
		AsymRule.ProfileA = ProfMount;
		AsymRule.ProfileB = ProfScope;
		AsymRule.bCanConnect = true;
		AsymRule.DetachTensionDistance = 24.0f;
		Matrix->AddRule(AsymRule);

		TestEqual(TEXT("Matrix rules count is 1"), Matrix->Rules.Num(), 1);

		// Direct Query: (Mount, Scope)
		TestTrue(TEXT("Mount and Scope can interact"), Matrix->CanInteract(ProfMount, ProfScope));

		// Inverted Query: (Scope, Mount) — symmetric lookup for asymmetric pair
		TestTrue(TEXT("Scope and Mount can interact (order invariant)"), Matrix->CanInteract(ProfScope, ProfMount));

		// Metadata Retrieval
		const FSnapPairInteractionRule* FoundDirect = Matrix->FindRule(ProfMount, ProfScope);
		TestNotNull(TEXT("FindRule(Mount, Scope) returned valid pointer"), FoundDirect);
		if (FoundDirect)
		{
			TestTrue(TEXT("Rule allows connection"), FoundDirect->bCanConnect);
			TestEqual(TEXT("DetachTensionDistance is 24.0 cm"), FoundDirect->DetachTensionDistance, 24.0f);
		}

		const FSnapPairInteractionRule* FoundInverted = Matrix->FindRule(ProfScope, ProfMount);
		TestNotNull(TEXT("FindRule(Scope, Mount) returned valid pointer"), FoundInverted);
		if (FoundInverted)
		{
			TestEqual(TEXT("Inverted rule points to same tension distance"), FoundInverted->DetachTensionDistance, 24.0f);
		}
	}

	// 3. Symmetric Pair Registration (ProfileA == ProfileB)
	{
		FSnapPairInteractionRule SymRule;
		SymRule.ProfileA = ProfPipe;
		SymRule.ProfileB = ProfPipe;
		SymRule.bCanConnect = true;
		SymRule.DetachTensionDistance = 14.5f;
		Matrix->AddRule(SymRule);

		TestTrue(TEXT("UniversalPipe can interact with UniversalPipe"), Matrix->CanInteract(ProfPipe, ProfPipe));
		const FSnapPairInteractionRule* FoundPipe = Matrix->FindRule(ProfPipe, ProfPipe);
		TestNotNull(TEXT("FindRule for symmetric pair returned valid pointer"), FoundPipe);
		if (FoundPipe)
		{
			TestEqual(TEXT("Symmetric pair tension distance is 14.5 cm"), FoundPipe->DetachTensionDistance, 14.5f);
		}
	}

	// 4. Explicit Negative / Blacklist Rule (bCanConnect = false)
	{
		FSnapPairInteractionRule ForbiddenRule;
		ForbiddenRule.ProfileA = ProfHV;
		ForbiddenRule.ProfileB = ProfWater;
		ForbiddenRule.bCanConnect = false;
		ForbiddenRule.DetachTensionDistance = 0.0f;
		Matrix->AddRule(ForbiddenRule);

		TestFalse(TEXT("HighVoltage cannot connect to WaterLine"), Matrix->CanInteract(ProfHV, ProfWater));
		TestFalse(TEXT("WaterLine cannot connect to HighVoltage (inverted)"), Matrix->CanInteract(ProfWater, ProfHV));

		const FSnapPairInteractionRule* FoundForbidden = Matrix->FindRule(ProfHV, ProfWater);
		TestNotNull(TEXT("FindRule finds the explicit negative rule"), FoundForbidden);
		if (FoundForbidden)
		{
			TestFalse(TEXT("Explicit rule bCanConnect is false"), FoundForbidden->bCanConnect);
		}
	}

	// 5. Unknown / Unregistered Profiles
	TestFalse(TEXT("Mount cannot connect to UnknownProfile"), Matrix->CanInteract(ProfMount, ProfUnknown));
	TestFalse(TEXT("Scope cannot connect to UnknownProfile"), Matrix->CanInteract(ProfScope, ProfUnknown));
	TestFalse(TEXT("Two completely unknown profiles cannot interact"), Matrix->CanInteract(ProfFoo, ProfBar));
	TestNull(TEXT("FindRule on unregistered profiles returns null"), Matrix->FindRule(ProfFoo, ProfBar));
	TestFalse(TEXT("nullptr cannot interact with nullptr"), Matrix->CanInteract(nullptr, nullptr));

	return true;
}

// ===================================================================
// V2 Assembly Tests: DeterministicRootSelection
// ===================================================================

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPointSnapDeterministicRootSelectionTest,
	"PointSnap.Assembly.DeterministicRootSelection",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FPointSnapDeterministicRootSelectionTest::RunTest(const FString& Parameters)
{
	UWorld* World = PointSnapTestHelpers::CreateTestWorld();
	TestNotNull(TEXT("Test world created"), World);
	if (!World)
	{
		return false;
	}

	// -------------------------------------------------------------------------
	// Scenario 1: AlwaysBase Priority over AssemblyTracking and Socket Count
	// -------------------------------------------------------------------------
	AStaticMeshActor* PartA_Base = PointSnapTestHelpers::SpawnMultiSocketPart(
		World, FVector(0.0f, 0.0f, 0.0f), 1, true, false);
	AStaticMeshActor* PartB_Track = PointSnapTestHelpers::SpawnMultiSocketPart(
		World, FVector(100.0f, 0.0f, 0.0f), 2, false, true);
	AStaticMeshActor* PartC_Hub = PointSnapTestHelpers::SpawnMultiSocketPart(
		World, FVector(200.0f, 0.0f, 0.0f), 4, false, false);

	USnapSocketComponent* SocketA0 = PointSnapTestHelpers::FindSocketByName(PartA_Base, TEXT("Socket_0"));
	USnapSocketComponent* SocketB0 = PointSnapTestHelpers::FindSocketByName(PartB_Track, TEXT("Socket_0"));
	USnapSocketComponent* SocketB1 = PointSnapTestHelpers::FindSocketByName(PartB_Track, TEXT("Socket_1"));
	USnapSocketComponent* SocketC0 = PointSnapTestHelpers::FindSocketByName(PartC_Hub, TEXT("Socket_0"));

	TestTrue(TEXT("Connect PartA to PartB"), PointSnapTestHelpers::ConnectSockets(SocketA0, SocketB0));
	TestTrue(TEXT("Connect PartB to PartC"), PointSnapTestHelpers::ConnectSockets(SocketB1, SocketC0));

	USnapControllerComponent* CtrlA = PartA_Base->FindComponentByClass<USnapControllerComponent>();
	USnapControllerComponent* CtrlB = PartB_Track->FindComponentByClass<USnapControllerComponent>();
	USnapControllerComponent* CtrlC = PartC_Hub->FindComponentByClass<USnapControllerComponent>();

	TestNotNull(TEXT("CtrlA valid"), CtrlA);
	TestNotNull(TEXT("CtrlB valid"), CtrlB);
	TestNotNull(TEXT("CtrlC valid"), CtrlC);

	if (CtrlA && CtrlB && CtrlC)
	{
		// AlwaysBase MUST win over AssemblyTracking and Hub (4 sockets)
		TestEqual(TEXT("PartA resolves PartA as root (AlwaysBase)"), CtrlA->ResolveLogicalAssemblyRoot(), static_cast<AActor*>(PartA_Base));
		TestEqual(TEXT("PartB resolves PartA as root (AlwaysBase)"), CtrlB->ResolveLogicalAssemblyRoot(), static_cast<AActor*>(PartA_Base));
		TestEqual(TEXT("PartC resolves PartA as root (AlwaysBase)"), CtrlC->ResolveLogicalAssemblyRoot(), static_cast<AActor*>(PartA_Base));
		TestEqual(TEXT("FunctionLibrary resolves PartA as root"), UPointSnapFunctionLibrary::GetAssemblyRoot(PartC_Hub), static_cast<AActor*>(PartA_Base));
	}

	// -------------------------------------------------------------------------
	// Scenario 2: AssemblyTracking Priority over Socket Count
	// -------------------------------------------------------------------------
	if (CtrlA)
	{
		CtrlA->bIsAssemblyBase = false;
		TestEqual(TEXT("PartB (Tracking) wins over PartC (Hub) when AlwaysBase is removed"), CtrlA->ResolveLogicalAssemblyRoot(), static_cast<AActor*>(PartB_Track));
		TestEqual(TEXT("PartC resolves PartB as root"), CtrlC->ResolveLogicalAssemblyRoot(), static_cast<AActor*>(PartB_Track));
		TestEqual(TEXT("FunctionLibrary resolves PartB as root"), UPointSnapFunctionLibrary::GetAssemblyRoot(PartA_Base), static_cast<AActor*>(PartB_Track));
	}

	// -------------------------------------------------------------------------
	// Scenario 3: Socket Count (Hub) Priority when no AlwaysBase and no Tracking
	// -------------------------------------------------------------------------
	if (CtrlB)
	{
		CtrlB->bEnableAssemblyTracking = false;
		TestEqual(TEXT("PartC (Hub 4 sockets) wins when tracking disabled"), CtrlA->ResolveLogicalAssemblyRoot(), static_cast<AActor*>(PartC_Hub));
		TestEqual(TEXT("PartB resolves PartC as root"), CtrlB->ResolveLogicalAssemblyRoot(), static_cast<AActor*>(PartC_Hub));
		TestEqual(TEXT("PartC resolves itself as root"), CtrlC->ResolveLogicalAssemblyRoot(), static_cast<AActor*>(PartC_Hub));
	}

	PartA_Base->Destroy();
	PartB_Track->Destroy();
	PartC_Hub->Destroy();

	// -------------------------------------------------------------------------
	// Scenario 4: Linear Chain Extremity & Lexical Tie-Breaker
	// -------------------------------------------------------------------------
	AStaticMeshActor* PieceA = PointSnapTestHelpers::SpawnMultiSocketPart(
		World, FVector(0.0f, 0.0f, 0.0f), 2, false, false);
	AStaticMeshActor* PieceB = PointSnapTestHelpers::SpawnMultiSocketPart(
		World, FVector(100.0f, 0.0f, 0.0f), 2, false, false);
	AStaticMeshActor* PieceC = PointSnapTestHelpers::SpawnMultiSocketPart(
		World, FVector(200.0f, 0.0f, 0.0f), 2, false, false);

	USnapSocketComponent* PieceASock1 = PointSnapTestHelpers::FindSocketByName(PieceA, TEXT("Socket_1"));
	USnapSocketComponent* PieceBSock0 = PointSnapTestHelpers::FindSocketByName(PieceB, TEXT("Socket_0"));
	USnapSocketComponent* PieceBSock1 = PointSnapTestHelpers::FindSocketByName(PieceB, TEXT("Socket_1"));
	USnapSocketComponent* PieceCSock0 = PointSnapTestHelpers::FindSocketByName(PieceC, TEXT("Socket_0"));

	PointSnapTestHelpers::ConnectSockets(PieceASock1, PieceBSock0);
	PointSnapTestHelpers::ConnectSockets(PieceBSock1, PieceCSock0);

	USnapControllerComponent* CtrlPieceA = PieceA->FindComponentByClass<USnapControllerComponent>();
	USnapControllerComponent* CtrlPieceB = PieceB->FindComponentByClass<USnapControllerComponent>();
	USnapControllerComponent* CtrlPieceC = PieceC->FindComponentByClass<USnapControllerComponent>();

	AActor* ResolvedRoot = CtrlPieceB->ResolveLogicalAssemblyRoot();
	TestNotNull(TEXT("ResolvedRoot for linear chain is non-null"), ResolvedRoot);

	// Extremity rule: Root MUST be an extremity (PieceA or PieceC), NOT the intermediate piece PieceB!
	TestTrue(
		TEXT("Extremity chosen as root for linear chain (PieceA or PieceC, not PieceB)"),
		ResolvedRoot == PieceA || ResolvedRoot == PieceC
	);
	TestFalse(TEXT("Intermediate piece PieceB is NOT chosen as root"), ResolvedRoot == PieceB);

	// Symmetrical: all three pieces agree on the exact same root
	TestEqual(TEXT("PieceA agrees on root"), CtrlPieceA->ResolveLogicalAssemblyRoot(), ResolvedRoot);
	TestEqual(TEXT("PieceC agrees on root"), CtrlPieceC->ResolveLogicalAssemblyRoot(), ResolvedRoot);

	PointSnapTestHelpers::DestroyTestWorld(World);
	return true;
}

// ===================================================================
// V2 Assembly Tests: TreeConstruction
// ===================================================================

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPointSnapAssemblyTreeConstructionTest,
	"PointSnap.Assembly.TreeConstruction",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FPointSnapAssemblyTreeConstructionTest::RunTest(const FString& Parameters)
{
	UWorld* World = PointSnapTestHelpers::CreateTestWorld();
	TestNotNull(TEXT("Test world created"), World);
	if (!World)
	{
		return false;
	}

	// =========================================================================
	// Part 1: Linear Branch Chain (TrackA -> TrackB -> TrackC)
	// =========================================================================
	AStaticMeshActor* TrackA = PointSnapTestHelpers::SpawnMultiSocketPart(
		World, FVector(0.0f, 0.0f, 0.0f), 1, true, false);
	AStaticMeshActor* TrackB = PointSnapTestHelpers::SpawnMultiSocketPart(
		World, FVector(100.0f, 0.0f, 0.0f), 2, false, false);
	AStaticMeshActor* TrackC = PointSnapTestHelpers::SpawnMultiSocketPart(
		World, FVector(200.0f, 0.0f, 0.0f), 1, false, false);

	USnapSocketComponent* SockA0 = PointSnapTestHelpers::FindSocketByName(TrackA, TEXT("Socket_0"));
	USnapSocketComponent* SockB0 = PointSnapTestHelpers::FindSocketByName(TrackB, TEXT("Socket_0"));
	USnapSocketComponent* SockB1 = PointSnapTestHelpers::FindSocketByName(TrackB, TEXT("Socket_1"));
	USnapSocketComponent* SockC0 = PointSnapTestHelpers::FindSocketByName(TrackC, TEXT("Socket_0"));

	PointSnapTestHelpers::ConnectSockets(SockA0, SockB0);
	PointSnapTestHelpers::ConnectSockets(SockB1, SockC0);

	FSnapAssemblyTree TreeA;
	const bool bTreeSuccess = UPointSnapFunctionLibrary::GetAssemblyTree(TrackA, TreeA);
	TestTrue(TEXT("GetAssemblyTree succeeded for linear chain"), bTreeSuccess);

	// Validate tree high-level metrics
	TestEqual(TEXT("TotalNodeCount is 3"), TreeA.TotalNodeCount, 3);
	TestEqual(TEXT("BranchCount is 1"), TreeA.BranchCount, 1);
	TestEqual(TEXT("MaxDepth is 2"), TreeA.MaxDepth, 2);
	TestEqual(TEXT("RootActor is TrackA (AlwaysBase)"), TreeA.RootActor.Get(), static_cast<AActor*>(TrackA));
	TestEqual(TEXT("Branches array has 1 branch"), TreeA.Branches.Num(), 1);
	TestEqual(TEXT("Nodes array has 3 nodes"), TreeA.Nodes.Num(), 3);

	if (TreeA.Branches.Num() > 0)
	{
		const FSnapAssemblyBranch& Branch0 = TreeA.Branches[0];
		TestEqual(TEXT("Branch 0 OriginSocketName is Socket_0"), Branch0.OriginSocketName, FName(TEXT("Socket_0")));
		TestEqual(TEXT("Branch 0 NodeCount is 2 (excluding root)"), Branch0.NodeCount, 2);
		TestEqual(TEXT("SequentialNodeIndices has 2 entries"), Branch0.SequentialNodeIndices.Num(), 2);

		if (Branch0.SequentialNodeIndices.Num() == 2)
		{
			const int32 NodeIndexB = Branch0.SequentialNodeIndices[0];
			const int32 NodeIndexC = Branch0.SequentialNodeIndices[1];

			TestEqual(TEXT("First branch node is TrackB"), TreeA.Nodes[NodeIndexB].PartActor.Get(), static_cast<AActor*>(TrackB));
			TestEqual(TEXT("Second branch node is TrackC"), TreeA.Nodes[NodeIndexC].PartActor.Get(), static_cast<AActor*>(TrackC));
			TestEqual(TEXT("TipNodeIndex points to TrackC"), Branch0.TipNodeIndex, NodeIndexC);

			// Depth checks
			TestEqual(TEXT("TrackB Depth is 1"), TreeA.Nodes[NodeIndexB].Depth, 1);
			TestEqual(TEXT("TrackC Depth is 2"), TreeA.Nodes[NodeIndexC].Depth, 2);

			// Leaf detection
			TestFalse(TEXT("TrackB (intermediate, degree 2) is NOT leaf"), TreeA.Nodes[NodeIndexB].bIsLeaf);
			TestTrue(TEXT("TrackC (tip, degree 1) IS leaf"), TreeA.Nodes[NodeIndexC].bIsLeaf);
		}
	}

	// Validate Root node
	const int32 RootNodeIdx = TreeA.Nodes.IndexOfByPredicate([TrackA](const FSnapTreeNode& N) {
		return N.PartActor.Get() == TrackA;
	});
	TestTrue(TEXT("Root node found in Nodes array"), RootNodeIdx != INDEX_NONE);
	if (RootNodeIdx != INDEX_NONE)
	{
		TestEqual(TEXT("Root node Depth is 0"), TreeA.Nodes[RootNodeIdx].Depth, 0);
		TestFalse(TEXT("Root node is NOT leaf in multi-part chain"), TreeA.Nodes[RootNodeIdx].bIsLeaf);
		TestEqual(TEXT("Root node has 1 child"), TreeA.Nodes[RootNodeIdx].ChildNodeIndices.Num(), 1);
	}

	// Symmetrical check: querying tree from TrackC produces identical metrics
	FSnapAssemblyTree TreeC;
	UPointSnapFunctionLibrary::GetAssemblyTree(TrackC, TreeC);
	TestEqual(TEXT("Tree queried from TrackC has RootActor TrackA"), TreeC.RootActor.Get(), static_cast<AActor*>(TrackA));
	TestEqual(TEXT("Tree queried from TrackC has TotalNodeCount 3"), TreeC.TotalNodeCount, 3);
	TestEqual(TEXT("Tree queried from TrackC has BranchCount 1"), TreeC.BranchCount, 1);

	TrackA->Destroy();
	TrackB->Destroy();
	TrackC->Destroy();

	// =========================================================================
	// Part 2: Multi-Branch Star Topology (Hub with 3 branches)
	// =========================================================================
	AStaticMeshActor* Hub = PointSnapTestHelpers::SpawnMultiSocketPart(
		World, FVector(0.0f, 0.0f, 0.0f), 3, true, false);
	AStaticMeshActor* Arm1 = PointSnapTestHelpers::SpawnMultiSocketPart(
		World, FVector(50.0f, 0.0f, 0.0f), 2, false, false);
	AStaticMeshActor* Motor1 = PointSnapTestHelpers::SpawnMultiSocketPart(
		World, FVector(100.0f, 0.0f, 0.0f), 1, false, false);
	AStaticMeshActor* Arm2 = PointSnapTestHelpers::SpawnMultiSocketPart(
		World, FVector(-50.0f, 0.0f, 0.0f), 1, false, false);
	AStaticMeshActor* Tail = PointSnapTestHelpers::SpawnMultiSocketPart(
		World, FVector(0.0f, 50.0f, 0.0f), 1, false, false);

	PointSnapTestHelpers::ConnectSockets(
		PointSnapTestHelpers::FindSocketByName(Hub, TEXT("Socket_0")),
		PointSnapTestHelpers::FindSocketByName(Arm1, TEXT("Socket_0")));
	PointSnapTestHelpers::ConnectSockets(
		PointSnapTestHelpers::FindSocketByName(Arm1, TEXT("Socket_1")),
		PointSnapTestHelpers::FindSocketByName(Motor1, TEXT("Socket_0")));

	PointSnapTestHelpers::ConnectSockets(
		PointSnapTestHelpers::FindSocketByName(Hub, TEXT("Socket_1")),
		PointSnapTestHelpers::FindSocketByName(Arm2, TEXT("Socket_0")));

	PointSnapTestHelpers::ConnectSockets(
		PointSnapTestHelpers::FindSocketByName(Hub, TEXT("Socket_2")),
		PointSnapTestHelpers::FindSocketByName(Tail, TEXT("Socket_0")));

	FSnapAssemblyTree StarTree;
	UPointSnapFunctionLibrary::GetAssemblyTree(Hub, StarTree);

	TestEqual(TEXT("Star tree TotalNodeCount is 5"), StarTree.TotalNodeCount, 5);
	TestEqual(TEXT("Star tree BranchCount is 3"), StarTree.BranchCount, 3);
	TestEqual(TEXT("Star tree MaxDepth is 2 (Motor1)"), StarTree.MaxDepth, 2);

	int32 LeafCount = 0;
	for (const FSnapTreeNode& Node : StarTree.Nodes)
	{
		if (Node.bIsLeaf)
		{
			LeafCount++;
		}
	}
	TestEqual(TEXT("Star tree has exactly 3 leaves (Motor1, Arm2, Tail)"), LeafCount, 3);

	Hub->Destroy();
	Arm1->Destroy();
	Motor1->Destroy();
	Arm2->Destroy();
	Tail->Destroy();

	// =========================================================================
	// Part 3: Cycle / Ring Topology (Cycle Protection)
	// =========================================================================
	AStaticMeshActor* Ring0 = PointSnapTestHelpers::SpawnMultiSocketPart(World, FVector(0.0f, 0.0f, 0.0f), 2, true, false);
	AStaticMeshActor* Ring1 = PointSnapTestHelpers::SpawnMultiSocketPart(World, FVector(50.0f, 0.0f, 0.0f), 2, false, false);
	AStaticMeshActor* Ring2 = PointSnapTestHelpers::SpawnMultiSocketPart(World, FVector(50.0f, 50.0f, 0.0f), 2, false, false);
	AStaticMeshActor* Ring3 = PointSnapTestHelpers::SpawnMultiSocketPart(World, FVector(0.0f, 50.0f, 0.0f), 2, false, false);

	PointSnapTestHelpers::ConnectSockets(
		PointSnapTestHelpers::FindSocketByName(Ring0, TEXT("Socket_0")),
		PointSnapTestHelpers::FindSocketByName(Ring1, TEXT("Socket_0")));
	PointSnapTestHelpers::ConnectSockets(
		PointSnapTestHelpers::FindSocketByName(Ring1, TEXT("Socket_1")),
		PointSnapTestHelpers::FindSocketByName(Ring2, TEXT("Socket_0")));
	PointSnapTestHelpers::ConnectSockets(
		PointSnapTestHelpers::FindSocketByName(Ring2, TEXT("Socket_1")),
		PointSnapTestHelpers::FindSocketByName(Ring3, TEXT("Socket_0")));
	PointSnapTestHelpers::ConnectSockets(
		PointSnapTestHelpers::FindSocketByName(Ring3, TEXT("Socket_1")),
		PointSnapTestHelpers::FindSocketByName(Ring0, TEXT("Socket_1")));

	FSnapAssemblyTree RingTree;
	const bool bRingSuccess = UPointSnapFunctionLibrary::GetAssemblyTree(Ring0, RingTree);
	TestTrue(TEXT("GetAssemblyTree completes on cyclic ring"), bRingSuccess);
	TestEqual(TEXT("Ring tree visits exactly 4 nodes (no duplicates)"), RingTree.TotalNodeCount, 4);
	TestTrue(TEXT("Ring tree recorded LoopClosingConnections >= 1"), RingTree.LoopClosingConnections.Num() >= 1);

	Ring0->Destroy();
	Ring1->Destroy();
	Ring2->Destroy();
	Ring3->Destroy();

	PointSnapTestHelpers::DestroyTestWorld(World);
	return true;
}

// ===================================================================
// V2 Assembly Tests: PartPositionInfo
// ===================================================================

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPointSnapPartPositionInfoTest,
	"PointSnap.Assembly.PartPositionInfo",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FPointSnapPartPositionInfoTest::RunTest(const FString& Parameters)
{
	UWorld* World = PointSnapTestHelpers::CreateTestWorld();
	TestNotNull(TEXT("Test world created"), World);
	if (!World)
	{
		return false;
	}

	// 1. Build a 3-part linear assembly: RootPart -> MiddlePart -> TipPart
	AStaticMeshActor* RootPart = PointSnapTestHelpers::SpawnMultiSocketPart(
		World, FVector(0.0f, 0.0f, 0.0f), 1, true, false);
	AStaticMeshActor* MiddlePart = PointSnapTestHelpers::SpawnMultiSocketPart(
		World, FVector(100.0f, 0.0f, 0.0f), 2, false, false);
	AStaticMeshActor* TipPart = PointSnapTestHelpers::SpawnMultiSocketPart(
		World, FVector(200.0f, 0.0f, 0.0f), 1, false, false);

	USnapSocketComponent* RootSock = PointSnapTestHelpers::FindSocketByName(RootPart, TEXT("Socket_0"));
	USnapSocketComponent* MidSock0 = PointSnapTestHelpers::FindSocketByName(MiddlePart, TEXT("Socket_0"));
	USnapSocketComponent* MidSock1 = PointSnapTestHelpers::FindSocketByName(MiddlePart, TEXT("Socket_1"));
	USnapSocketComponent* TipSock = PointSnapTestHelpers::FindSocketByName(TipPart, TEXT("Socket_0"));

	PointSnapTestHelpers::ConnectSockets(RootSock, MidSock0);
	PointSnapTestHelpers::ConnectSockets(MidSock1, TipSock);

	USnapControllerComponent* MidCtrl = MiddlePart->FindComponentByClass<USnapControllerComponent>();

	// 2. Test querying Root Node
	FSnapPartPositionInfo RootPos;
	const bool bRootSuccess = UPointSnapFunctionLibrary::GetMyAssemblyPosition(RootPart, RootPos);
	TestTrue(TEXT("GetMyAssemblyPosition succeeded for RootPart"), bRootSuccess);
	TestEqual(TEXT("RootPart RootActor is self"), RootPos.RootActor.Get(), static_cast<AActor*>(RootPart));
	TestEqual(TEXT("RootPart Depth is 0"), RootPos.Depth, 0);
	TestTrue(TEXT("RootPart bIsRoot is true"), RootPos.bIsRoot);
	TestFalse(TEXT("RootPart bIsLeaf is false (has child)"), RootPos.bIsLeaf);
	TestNull(TEXT("RootPart ParentPart is null"), RootPos.ParentPart.Get());
	TestEqual(TEXT("RootPart has 1 child"), RootPos.ChildParts.Num(), 1);
	if (RootPos.ChildParts.Num() > 0)
	{
		TestEqual(TEXT("RootPart child is MiddlePart"), RootPos.ChildParts[0].Get(), static_cast<AActor*>(MiddlePart));
	}

	// 3. Test querying Intermediate Node in a Chain
	FSnapPartPositionInfo MidPos;
	const bool bMidSuccess = UPointSnapFunctionLibrary::GetMyAssemblyPosition(MiddlePart, MidPos);
	TestTrue(TEXT("GetMyAssemblyPosition succeeded for MiddlePart"), bMidSuccess);
	TestEqual(TEXT("MiddlePart RootActor is RootPart"), MidPos.RootActor.Get(), static_cast<AActor*>(RootPart));
	TestEqual(TEXT("MiddlePart Depth is 1"), MidPos.Depth, 1);
	TestEqual(TEXT("MiddlePart BranchIndex is 0"), MidPos.BranchIndex, 0);
	TestEqual(TEXT("MiddlePart SequentialIndex is 1"), MidPos.SequentialIndex, 1);
	TestEqual(TEXT("MiddlePart StepInBranch is 0"), MidPos.StepInBranch, 0);
	TestFalse(TEXT("MiddlePart bIsRoot is false"), MidPos.bIsRoot);
	TestFalse(TEXT("MiddlePart bIsLeaf is false"), MidPos.bIsLeaf);
	TestEqual(TEXT("MiddlePart ParentPart is RootPart"), MidPos.ParentPart.Get(), static_cast<AActor*>(RootPart));
	TestEqual(TEXT("MiddlePart has 1 child"), MidPos.ChildParts.Num(), 1);
	if (MidPos.ChildParts.Num() > 0)
	{
		TestEqual(TEXT("MiddlePart child is TipPart"), MidPos.ChildParts[0].Get(), static_cast<AActor*>(TipPart));
	}

	if (MidCtrl)
	{
		FSnapPartPositionInfo MidCompPos;
		TestTrue(TEXT("MidCtrl->GetMyAssemblyPosition succeeded"), MidCtrl->GetMyAssemblyPosition(MidCompPos));
		TestEqual(TEXT("Component position Depth matches static function library"), MidCompPos.Depth, MidPos.Depth);
		TestEqual(TEXT("Component position SequentialIndex matches"), MidCompPos.SequentialIndex, MidPos.SequentialIndex);
	}

	// 4. Test querying Tip / End Node in a Chain
	FSnapPartPositionInfo TipPos;
	const bool bTipSuccess = UPointSnapFunctionLibrary::GetMyAssemblyPosition(TipPart, TipPos);
	TestTrue(TEXT("GetMyAssemblyPosition succeeded for TipPart"), bTipSuccess);
	TestEqual(TEXT("TipPart RootActor is RootPart"), TipPos.RootActor.Get(), static_cast<AActor*>(RootPart));
	TestEqual(TEXT("TipPart Depth is 2"), TipPos.Depth, 2);
	TestEqual(TEXT("TipPart BranchIndex is 0"), TipPos.BranchIndex, 0);
	TestEqual(TEXT("TipPart SequentialIndex is 2"), TipPos.SequentialIndex, 2);
	TestEqual(TEXT("TipPart StepInBranch is 1"), TipPos.StepInBranch, 1);
	TestFalse(TEXT("TipPart bIsRoot is false"), TipPos.bIsRoot);
	TestTrue(TEXT("TipPart bIsLeaf is true"), TipPos.bIsLeaf);
	TestEqual(TEXT("TipPart ParentPart is MiddlePart"), TipPos.ParentPart.Get(), static_cast<AActor*>(MiddlePart));
	TestEqual(TEXT("TipPart has 0 children"), TipPos.ChildParts.Num(), 0);

	RootPart->Destroy();
	MiddlePart->Destroy();
	TipPart->Destroy();

	// 5. Edge Case: Disconnected Standalone Part
	AStaticMeshActor* StandalonePart = PointSnapTestHelpers::SpawnMultiSocketPart(
		World, FVector(500.0f, 0.0f, 0.0f), 2, false, false);

	FSnapPartPositionInfo StandalonePos;
	const bool bStandaloneSuccess = UPointSnapFunctionLibrary::GetMyAssemblyPosition(StandalonePart, StandalonePos);

	TestFalse(TEXT("GetMyAssemblyPosition returns false for standalone disconnected part"), bStandaloneSuccess);
	TestNull(TEXT("Standalone position RootActor is null"), StandalonePos.RootActor.Get());
	TestEqual(TEXT("Standalone position Depth is 0"), StandalonePos.Depth, 0);
	TestFalse(TEXT("Standalone position bIsLeaf is false on failed query"), StandalonePos.bIsLeaf);

	StandalonePart->Destroy();
	PointSnapTestHelpers::DestroyTestWorld(World);
	return true;
}

// ===================================================================
// V2 Signal Bus Tests: PropagateAssemblySignal
// ===================================================================

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPointSnapSignalPropagationTest,
	"PointSnap.SignalBus.PropagateAssemblySignal",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FPointSnapSignalPropagationTest::RunTest(const FString& Parameters)
{
	UWorld* World = PointSnapTestHelpers::CreateTestWorld();
	TestNotNull(TEXT("Test world created"), World);
	if (!World) return false;

	// 1. Spawn a 3-part chain of mock actors implementing ISnapAssemblyPartInterface
	ASnapTestMockActor* PartA = World->SpawnActor<ASnapTestMockActor>(ASnapTestMockActor::StaticClass(), FTransform(FVector(0.f, 0.f, 0.f)));
	ASnapTestMockActor* PartB = World->SpawnActor<ASnapTestMockActor>(ASnapTestMockActor::StaticClass(), FTransform(FVector(100.f, 0.f, 0.f)));
	ASnapTestMockActor* PartC = World->SpawnActor<ASnapTestMockActor>(ASnapTestMockActor::StaticClass(), FTransform(FVector(200.f, 0.f, 0.f)));

	USnapSocketComponent* SockA_Out = NewObject<USnapSocketComponent>(PartA, TEXT("Port_Out"));
	SockA_Out->RegisterComponent();

	USnapSocketComponent* SockB_In = NewObject<USnapSocketComponent>(PartB, TEXT("Port_In"));
	SockB_In->RegisterComponent();
	USnapSocketComponent* SockB_Out = NewObject<USnapSocketComponent>(PartB, TEXT("Port_Out"));
	SockB_Out->RegisterComponent();

	USnapSocketComponent* SockC_In = NewObject<USnapSocketComponent>(PartC, TEXT("Port_In"));
	SockC_In->RegisterComponent();
	USnapSocketComponent* SockC_Loop = NewObject<USnapSocketComponent>(PartC, TEXT("Port_Loop"));
	SockC_Loop->RegisterComponent();

	USnapSocketComponent* SockA_Loop = NewObject<USnapSocketComponent>(PartA, TEXT("Port_Loop"));
	SockA_Loop->RegisterComponent();

	// Connect A <-> B
	SockA_Out->bIsOccupied = true;
	SockA_Out->ConnectedComponent = SockB_In;
	SockB_In->bIsOccupied = true;
	SockB_In->ConnectedComponent = SockA_Out;
	PartB->AttachToActor(PartA, FAttachmentTransformRules::KeepWorldTransform);

	// Connect B <-> C
	SockB_Out->bIsOccupied = true;
	SockB_Out->ConnectedComponent = SockC_In;
	SockC_In->bIsOccupied = true;
	SockC_In->ConnectedComponent = SockB_Out;
	PartC->AttachToActor(PartB, FAttachmentTransformRules::KeepWorldTransform);

	// 2. Spawn an isolated, disconnected mock actor
	ASnapTestMockActor* DisconnectedPart = World->SpawnActor<ASnapTestMockActor>(ASnapTestMockActor::StaticClass(), FTransform(FVector(500.f, 0.f, 0.f)));
	USnapSocketComponent* SockD_Unused = NewObject<USnapSocketComponent>(DisconnectedPart, TEXT("Port_Unused"));
	SockD_Unused->RegisterComponent();

	// 3. Test Signal Propagation from Root (PartA)
	const FName SignalName(TEXT("Engine.Throttle"));
	const float ExpectedStrength = 0.85f;
	UStaticMesh* PayloadObject = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));

	const int32 ReachedParts = UPointSnapFunctionLibrary::PropagateAssemblySignal(PartA, SignalName, ExpectedStrength, PayloadObject);

	// Assertions for connected parts
	TestTrue(TEXT("Reached count should be at least 2 (connected parts B and C)"), ReachedParts >= 2);

	TestEqual(TEXT("PartB received 1 signal"), PartB->ReceivedSignalCount, 1);
	TestEqual(TEXT("PartB signal name matches"), PartB->LastSignalName, SignalName);
	TestEqual(TEXT("PartB signal strength matches"), PartB->LastSignalStrength, ExpectedStrength);
	TestEqual(TEXT("PartB payload matches"), PartB->LastPayload.Get(), static_cast<UObject*>(PayloadObject));

	TestEqual(TEXT("PartC received 1 signal"), PartC->ReceivedSignalCount, 1);
	TestEqual(TEXT("PartC signal name matches"), PartC->LastSignalName, SignalName);
	TestEqual(TEXT("PartC signal strength matches"), PartC->LastSignalStrength, ExpectedStrength);
	TestEqual(TEXT("PartC payload matches"), PartC->LastPayload.Get(), static_cast<UObject*>(PayloadObject));

	// Disconnected actor must NEVER receive signal
	TestEqual(TEXT("Disconnected actor received 0 signals"), DisconnectedPart->ReceivedSignalCount, 0);

	// 4. Test Loop / Cycle Protection (Close ring C -> A)
	SockC_Loop->bIsOccupied = true;
	SockC_Loop->ConnectedComponent = SockA_Loop;
	SockA_Loop->bIsOccupied = true;
	SockA_Loop->ConnectedComponent = SockC_Loop;

	const int32 LoopReached = UPointSnapFunctionLibrary::PropagateAssemblySignal(PartA, FName(TEXT("System.Ping")), 1.0f, nullptr);
	TestTrue(TEXT("Signal in cyclic assembly completed without hanging"), LoopReached >= 2);
	TestEqual(TEXT("PartB received exactly 1 additional signal"), PartB->ReceivedSignalCount, 2);

	// 5. Nullptr safety
	const int32 NullReached = UPointSnapFunctionLibrary::PropagateAssemblySignal(nullptr, FName(TEXT("Test")), 1.0f, nullptr);
	TestEqual(TEXT("Null sender returns 0"), NullReached, 0);

	PointSnapTestHelpers::DestroyTestWorld(World);
	return true;
}

// ===================================================================
// V2 Signal Bus Tests: AssemblyPathfinding
// ===================================================================

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPointSnapAssemblyPathfindingTest,
	"PointSnap.SignalBus.AssemblyPathfinding",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FPointSnapAssemblyPathfindingTest::RunTest(const FString& Parameters)
{
	UWorld* World = PointSnapTestHelpers::CreateTestWorld();
	TestNotNull(TEXT("Test world created"), World);
	if (!World) return false;

	// 1. Build a 3-actor linear chain: ActorA <-> ActorB <-> ActorC
	AStaticMeshActor* ActorA = PointSnapTestHelpers::SpawnTestPart(World, FVector(0.f, 0.f, 0.f), FVector(1.f), false);
	AStaticMeshActor* ActorB = PointSnapTestHelpers::SpawnTestPart(World, FVector(50.f, 0.f, 0.f), FVector(1.f), false);
	AStaticMeshActor* ActorC = PointSnapTestHelpers::SpawnTestPart(World, FVector(100.f, 0.f, 0.f), FVector(1.f), false);

	USnapSocketComponent* SockA = NewObject<USnapSocketComponent>(ActorA, TEXT("SocketA"));
	SockA->RegisterComponent();

	USnapSocketComponent* SockB1 = NewObject<USnapSocketComponent>(ActorB, TEXT("SocketB1"));
	SockB1->RegisterComponent();
	USnapSocketComponent* SockB2 = NewObject<USnapSocketComponent>(ActorB, TEXT("SocketB2"));
	SockB2->RegisterComponent();

	USnapSocketComponent* SockC = NewObject<USnapSocketComponent>(ActorC, TEXT("SocketC"));
	SockC->RegisterComponent();

	// Connect A <-> B
	SockA->bIsOccupied = true;
	SockA->ConnectedComponent = SockB1;
	SockB1->bIsOccupied = true;
	SockB1->ConnectedComponent = SockA;

	// Connect B <-> C
	SockB2->bIsOccupied = true;
	SockB2->ConnectedComponent = SockC;
	SockC->bIsOccupied = true;
	SockC->ConnectedComponent = SockB2;

	// 2. Disconnected actor
	AStaticMeshActor* ActorD = PointSnapTestHelpers::SpawnTestPart(World, FVector(300.f, 0.f, 0.f), FVector(1.f), false);
	USnapSocketComponent* SockD = NewObject<USnapSocketComponent>(ActorD, TEXT("SocketD"));
	SockD->RegisterComponent();

	// Case 1: Forward path A -> C
	TArray<AActor*> PathAC;
	const bool bFoundAC = UPointSnapFunctionLibrary::FindPathBetween(ActorA, ActorC, PathAC);
	TestTrue(TEXT("Path between A and C found"), bFoundAC);
	TestEqual(TEXT("Path length between A and C is 3"), PathAC.Num(), 3);
	if (PathAC.Num() == 3)
	{
		TestEqual(TEXT("Path[0] is ActorA"), PathAC[0], static_cast<AActor*>(ActorA));
		TestEqual(TEXT("Path[1] is ActorB"), PathAC[1], static_cast<AActor*>(ActorB));
		TestEqual(TEXT("Path[2] is ActorC"), PathAC[2], static_cast<AActor*>(ActorC));
	}

	// Case 2: Reverse path C -> A
	TArray<AActor*> PathCA;
	const bool bFoundCA = UPointSnapFunctionLibrary::FindPathBetween(ActorC, ActorA, PathCA);
	TestTrue(TEXT("Reverse path between C and A found"), bFoundCA);
	TestEqual(TEXT("Reverse path length is 3"), PathCA.Num(), 3);
	if (PathCA.Num() == 3)
	{
		TestEqual(TEXT("Path[0] is ActorC"), PathCA[0], static_cast<AActor*>(ActorC));
		TestEqual(TEXT("Path[1] is ActorB"), PathCA[1], static_cast<AActor*>(ActorB));
		TestEqual(TEXT("Path[2] is ActorA"), PathCA[2], static_cast<AActor*>(ActorA));
	}

	// Case 3: Self-path A -> A
	TArray<AActor*> PathAA;
	const bool bFoundAA = UPointSnapFunctionLibrary::FindPathBetween(ActorA, ActorA, PathAA);
	TestTrue(TEXT("Self-path A -> A returns true"), bFoundAA);
	TestEqual(TEXT("Self-path length is 1"), PathAA.Num(), 1);

	// Case 4: Disconnected actor A -> D
	TArray<AActor*> PathAD;
	const bool bFoundAD = UPointSnapFunctionLibrary::FindPathBetween(ActorA, ActorD, PathAD);
	TestFalse(TEXT("Path to disconnected actor returns false"), bFoundAD);
	TestEqual(TEXT("Disconnected path is empty"), PathAD.Num(), 0);

	// Case 5: Null pointer handling
	TArray<AActor*> NullPath;
	TestFalse(TEXT("Null start returns false"), UPointSnapFunctionLibrary::FindPathBetween(nullptr, ActorC, NullPath));
	TestFalse(TEXT("Null target returns false"), UPointSnapFunctionLibrary::FindPathBetween(ActorA, nullptr, NullPath));

	PointSnapTestHelpers::DestroyTestWorld(World);
	return true;
}

// ===================================================================
// V2 Signal Bus Tests: PortAndDegreeNavigation
// ===================================================================

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPointSnapPortAndDegreeNavigationTest,
	"PointSnap.SignalBus.PortAndDegreeNavigation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FPointSnapPortAndDegreeNavigationTest::RunTest(const FString& Parameters)
{
	UWorld* World = PointSnapTestHelpers::CreateTestWorld();
	TestNotNull(TEXT("Test world created"), World);
	if (!World) return false;

	// Build a branching tree:
	// Root (A) -> Middle (B) -> Junction (C) -> Branch1 (D)
	//                                        -> Branch2 (E)
	AStaticMeshActor* ActorA = PointSnapTestHelpers::SpawnTestPart(World, FVector(0.f, 0.f, 0.f), FVector(1.f), false);
	AStaticMeshActor* ActorB = PointSnapTestHelpers::SpawnTestPart(World, FVector(50.f, 0.f, 0.f), FVector(1.f), false);
	AStaticMeshActor* ActorC = PointSnapTestHelpers::SpawnTestPart(World, FVector(100.f, 0.f, 0.f), FVector(1.f), false);
	AStaticMeshActor* ActorD = PointSnapTestHelpers::SpawnTestPart(World, FVector(150.f, 50.f, 0.f), FVector(1.f), false);
	AStaticMeshActor* ActorE = PointSnapTestHelpers::SpawnTestPart(World, FVector(150.f, -50.f, 0.f), FVector(1.f), false);
	AStaticMeshActor* ActorF = PointSnapTestHelpers::SpawnTestPart(World, FVector(300.f, 0.f, 0.f), FVector(1.f), false);

	// Root sockets (1 socket)
	USnapSocketComponent* SockA_Out = NewObject<USnapSocketComponent>(ActorA, TEXT("Port_A_Out"));
	SockA_Out->RegisterComponent();

	// Middle sockets (2 sockets)
	USnapSocketComponent* SockB_In = NewObject<USnapSocketComponent>(ActorB, TEXT("Port_B_In"));
	SockB_In->RegisterComponent();
	USnapSocketComponent* SockB_Out = NewObject<USnapSocketComponent>(ActorB, TEXT("Port_B_Out"));
	SockB_Out->RegisterComponent();

	// Junction sockets (3 sockets)
	USnapSocketComponent* SockC_In = NewObject<USnapSocketComponent>(ActorC, TEXT("Port_C_In"));
	SockC_In->RegisterComponent();
	USnapSocketComponent* SockC_Branch1 = NewObject<USnapSocketComponent>(ActorC, TEXT("Port_C_Branch1"));
	SockC_Branch1->RegisterComponent();
	USnapSocketComponent* SockC_Branch2 = NewObject<USnapSocketComponent>(ActorC, TEXT("Port_C_Branch2"));
	SockC_Branch2->RegisterComponent();

	// Leaf D (1 socket)
	USnapSocketComponent* SockD_In = NewObject<USnapSocketComponent>(ActorD, TEXT("Port_D_In"));
	SockD_In->RegisterComponent();

	// Leaf E (1 socket)
	USnapSocketComponent* SockE_In = NewObject<USnapSocketComponent>(ActorE, TEXT("Port_E_In"));
	SockE_In->RegisterComponent();

	// Disconnected F (2 unused sockets)
	USnapSocketComponent* SockF_1 = NewObject<USnapSocketComponent>(ActorF, TEXT("Port_F_1"));
	SockF_1->RegisterComponent();
	USnapSocketComponent* SockF_2 = NewObject<USnapSocketComponent>(ActorF, TEXT("Port_F_2"));
	SockF_2->RegisterComponent();

	// Establish connections:
	// A <-> B
	SockA_Out->bIsOccupied = true;
	SockA_Out->ConnectedComponent = SockB_In;
	SockB_In->bIsOccupied = true;
	SockB_In->ConnectedComponent = SockA_Out;

	// B <-> C
	SockB_Out->bIsOccupied = true;
	SockB_Out->ConnectedComponent = SockC_In;
	SockC_In->bIsOccupied = true;
	SockC_In->ConnectedComponent = SockB_Out;

	// C <-> D
	SockC_Branch1->bIsOccupied = true;
	SockC_Branch1->ConnectedComponent = SockD_In;
	SockD_In->bIsOccupied = true;
	SockD_In->ConnectedComponent = SockC_Branch1;

	// C <-> E
	SockC_Branch2->bIsOccupied = true;
	SockC_Branch2->ConnectedComponent = SockE_In;
	SockE_In->bIsOccupied = true;
	SockE_In->ConnectedComponent = SockC_Branch2;

	// 1. Verify GetConnectedPartAtPort
	TestEqual(TEXT("A's Port_A_Out connects to B"), UPointSnapFunctionLibrary::GetConnectedPartAtPort(ActorA, FName(TEXT("Port_A_Out"))), static_cast<AActor*>(ActorB));
	TestEqual(TEXT("B's Port_B_In connects to A"), UPointSnapFunctionLibrary::GetConnectedPartAtPort(ActorB, FName(TEXT("Port_B_In"))), static_cast<AActor*>(ActorA));
	TestEqual(TEXT("B's Port_B_Out connects to C"), UPointSnapFunctionLibrary::GetConnectedPartAtPort(ActorB, FName(TEXT("Port_B_Out"))), static_cast<AActor*>(ActorC));
	TestEqual(TEXT("C's Port_C_Branch1 connects to D"), UPointSnapFunctionLibrary::GetConnectedPartAtPort(ActorC, FName(TEXT("Port_C_Branch1"))), static_cast<AActor*>(ActorD));
	TestEqual(TEXT("C's Port_C_Branch2 connects to E"), UPointSnapFunctionLibrary::GetConnectedPartAtPort(ActorC, FName(TEXT("Port_C_Branch2"))), static_cast<AActor*>(ActorE));

	// Unoccupied / invalid ports
	TestNull(TEXT("F's unoccupied port returns nullptr"), UPointSnapFunctionLibrary::GetConnectedPartAtPort(ActorF, FName(TEXT("Port_F_1"))));
	TestNull(TEXT("Nonexistent port returns nullptr"), UPointSnapFunctionLibrary::GetConnectedPartAtPort(ActorA, FName(TEXT("NonExistentPort"))));
	TestNull(TEXT("Null actor returns nullptr"), UPointSnapFunctionLibrary::GetConnectedPartAtPort(nullptr, FName(TEXT("Port_A_Out"))));

	// 2. Verify GetConnectionDegree
	TestEqual(TEXT("Root ActorA has connection degree 1"), UPointSnapFunctionLibrary::GetConnectionDegree(ActorA), 1);
	TestEqual(TEXT("Middle ActorB has connection degree 2"), UPointSnapFunctionLibrary::GetConnectionDegree(ActorB), 2);

	const int32 DegreeC = UPointSnapFunctionLibrary::GetConnectionDegree(ActorC);
	TestTrue(TEXT("Junction ActorC has connection degree >= 3"), DegreeC >= 3);
	TestEqual(TEXT("Junction ActorC has connection degree 3"), DegreeC, 3);

	TestEqual(TEXT("Leaf ActorD has connection degree 1"), UPointSnapFunctionLibrary::GetConnectionDegree(ActorD), 1);
	TestEqual(TEXT("Leaf ActorE has connection degree 1"), UPointSnapFunctionLibrary::GetConnectionDegree(ActorE), 1);
	TestEqual(TEXT("Disconnected ActorF has connection degree 0"), UPointSnapFunctionLibrary::GetConnectionDegree(ActorF), 0);
	TestEqual(TEXT("Null actor has connection degree 0"), UPointSnapFunctionLibrary::GetConnectionDegree(nullptr), 0);

	PointSnapTestHelpers::DestroyTestWorld(World);
	return true;
}

// ===================================================================
// Adversarial Challenge Tests: Signal Bus Recursion & Re-entrancy
// ===================================================================

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPointSnapSignalBusRecursionReentrancyTest,
	"PointSnap.Stress.SignalBusRecursionReentrancy",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FPointSnapSignalBusRecursionReentrancyTest::RunTest(const FString& Parameters)
{
	UWorld* World = PointSnapTestHelpers::CreateTestWorld();
	TestNotNull(TEXT("Test world created"), World);
	if (!World) return false;

	// Spawn two mock actors in mutual connection
	ASnapTestMockActor* PartA = World->SpawnActor<ASnapTestMockActor>(ASnapTestMockActor::StaticClass(), FTransform(FVector(0.f, 0.f, 0.f)));
	ASnapTestMockActor* PartB = World->SpawnActor<ASnapTestMockActor>(ASnapTestMockActor::StaticClass(), FTransform(FVector(100.f, 0.f, 0.f)));

	USnapSocketComponent* SockA = NewObject<USnapSocketComponent>(PartA, TEXT("SockA"));
	SockA->RegisterComponent();
	USnapSocketComponent* SockB = NewObject<USnapSocketComponent>(PartB, TEXT("SockB"));
	SockB->RegisterComponent();

	SockA->bIsOccupied = true;
	SockA->ConnectedComponent = SockB;
	SockB->bIsOccupied = true;
	SockB->ConnectedComponent = SockA;
	PartB->AttachToActor(PartA, FAttachmentTransformRules::KeepWorldTransform);

	// Setup adversarial recursive loop: PartA re-emits signal when receiving "RecursivePing"
	int32 ReentrancyCount = 0;
	PartA->CustomSignalHandler = [&](ASnapTestMockActor* Self, FName SignalName, float Strength, UObject* Payload)
	{
		if (SignalName == FName(TEXT("RecursivePing")))
		{
			ReentrancyCount++;
			// Re-entrant call back into the assembly signal bus
			UPointSnapFunctionLibrary::PropagateAssemblySignal(Self, SignalName, Strength + 1.0f, Payload);
		}
	};

	// Execute signal: should halt cleanly when MaxSignalRecursionDepth (16) is reached
	AddExpectedMessage(TEXT("Max recursion depth"), EAutomationExpectedMessageFlags::Contains, 1);
	const int32 InitialReached = UPointSnapFunctionLibrary::PropagateAssemblySignal(PartA, FName(TEXT("RecursivePing")), 1.0f, nullptr);

	// The recursion limit (16) must prevent stack overflow and terminate recursion safely.
	// Initial call is depth 1, recurses up to depth 16. At depth 16 it logs warning and returns 0.
	TestEqual(TEXT("Reentrancy handler invoked exactly 16 times before recursion guard aborted"), ReentrancyCount, 16);
	TestTrue(TEXT("PropagateAssemblySignal terminated safely without stack overflow"), InitialReached > 0);

	// Adversarial follow-up: verify thread-local recursion depth counter was restored to 0!
	PartA->CustomSignalHandler = nullptr;
	const int32 PostSignalsA = PartA->ReceivedSignalCount;
	const int32 CleanReached = UPointSnapFunctionLibrary::PropagateAssemblySignal(PartA, FName(TEXT("PostTest")), 1.0f, nullptr);
	TestTrue(TEXT("Subsequent signal propagates normally after recursive loop abort"), CleanReached >= 2);
	TestEqual(TEXT("PartA received clean signal after recursion recovery"), PartA->ReceivedSignalCount, PostSignalsA + 1);

	PointSnapTestHelpers::DestroyTestWorld(World);
	return true;
}

// ===================================================================
// Adversarial Challenge Tests: Signal Bus Mid-Transit Actor Deletion
// ===================================================================

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPointSnapSignalBusMidTransitDeletionTest,
	"PointSnap.Stress.SignalBusMidTransitDeletion",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FPointSnapSignalBusMidTransitDeletionTest::RunTest(const FString& Parameters)
{
	UWorld* World = PointSnapTestHelpers::CreateTestWorld();
	TestNotNull(TEXT("Test world created"), World);
	if (!World) return false;

	// Case 1: Partner actor destroyed mid-propagation by prior recipient
	ASnapTestMockActor* PartA = World->SpawnActor<ASnapTestMockActor>(ASnapTestMockActor::StaticClass(), FTransform(FVector(0.f, 0.f, 0.f)));
	ASnapTestMockActor* PartB = World->SpawnActor<ASnapTestMockActor>(ASnapTestMockActor::StaticClass(), FTransform(FVector(100.f, 0.f, 0.f)));
	ASnapTestMockActor* PartC = World->SpawnActor<ASnapTestMockActor>(ASnapTestMockActor::StaticClass(), FTransform(FVector(200.f, 0.f, 0.f)));

	USnapSocketComponent* SockA_Out = NewObject<USnapSocketComponent>(PartA, TEXT("Port_Out"));
	SockA_Out->RegisterComponent();
	USnapSocketComponent* SockB_In = NewObject<USnapSocketComponent>(PartB, TEXT("Port_In"));
	SockB_In->RegisterComponent();
	USnapSocketComponent* SockB_Out = NewObject<USnapSocketComponent>(PartB, TEXT("Port_Out"));
	SockB_Out->RegisterComponent();
	USnapSocketComponent* SockC_In = NewObject<USnapSocketComponent>(PartC, TEXT("Port_In"));
	SockC_In->RegisterComponent();

	SockA_Out->bIsOccupied = true;
	SockA_Out->ConnectedComponent = SockB_In;
	SockB_In->bIsOccupied = true;
	SockB_In->ConnectedComponent = SockA_Out;
	PartB->AttachToActor(PartA, FAttachmentTransformRules::KeepWorldTransform);

	SockB_Out->bIsOccupied = true;
	SockB_Out->ConnectedComponent = SockC_In;
	SockC_In->bIsOccupied = true;
	SockC_In->ConnectedComponent = SockB_Out;
	PartC->AttachToActor(PartB, FAttachmentTransformRules::KeepWorldTransform);

	// PartA's callback destroys PartB mid-transit!
	PartA->CustomSignalHandler = [&](ASnapTestMockActor* Self, FName SignalName, float Strength, UObject* Payload)
	{
		if (IsValid(PartB))
		{
			PartB->Destroy();
		}
	};

	const int32 Reached1 = UPointSnapFunctionLibrary::PropagateAssemblySignal(PartA, FName(TEXT("DestroyPartnerTest")), 1.0f, nullptr);

	// Verify PartA received signal, PartB was destroyed before it could execute, PartC survived and received signal!
	TestEqual(TEXT("PartA received 1 signal"), PartA->ReceivedSignalCount, 1);
	TestFalse(TEXT("PartB is destroyed / pending kill"), IsValid(PartB));
	TestEqual(TEXT("PartB was destroyed before receiving signal"), PartB ? PartB->ReceivedSignalCount : 0, 0);
	TestEqual(TEXT("PartC survived and received 1 signal"), PartC->ReceivedSignalCount, 1);
	TestEqual(TEXT("Total reached count equals surviving recipients (PartA + PartC)"), Reached1, 2);

	// Case 2: Sender actor destroys itself mid-propagation
	ASnapTestMockActor* PartD = World->SpawnActor<ASnapTestMockActor>(ASnapTestMockActor::StaticClass(), FTransform(FVector(300.f, 0.f, 0.f)));
	ASnapTestMockActor* PartE = World->SpawnActor<ASnapTestMockActor>(ASnapTestMockActor::StaticClass(), FTransform(FVector(400.f, 0.f, 0.f)));

	USnapSocketComponent* SockD = NewObject<USnapSocketComponent>(PartD, TEXT("SockD"));
	SockD->RegisterComponent();
	USnapSocketComponent* SockE = NewObject<USnapSocketComponent>(PartE, TEXT("SockE"));
	SockE->RegisterComponent();

	SockD->bIsOccupied = true;
	SockD->ConnectedComponent = SockE;
	SockE->bIsOccupied = true;
	SockE->ConnectedComponent = SockD;
	PartE->AttachToActor(PartD, FAttachmentTransformRules::KeepWorldTransform);

	PartD->CustomSignalHandler = [&](ASnapTestMockActor* Self, FName SignalName, float Strength, UObject* Payload)
	{
		Self->Destroy();
	};

	const int32 Reached2 = UPointSnapFunctionLibrary::PropagateAssemblySignal(PartD, FName(TEXT("SelfDestructTest")), 1.0f, nullptr);
	TestFalse(TEXT("PartD destroyed itself"), IsValid(PartD));
	TestEqual(TEXT("PartE received signal even though sender destroyed itself"), PartE->ReceivedSignalCount, 1);
	TestTrue(TEXT("Reached count completed safely"), Reached2 >= 1);

	PointSnapTestHelpers::DestroyTestWorld(World);
	return true;
}

// ===================================================================
// Adversarial Challenge Tests: Matrix-Governed Two-Handed Tension Detach
// ===================================================================

class USnapControllerTestAccessor : public USnapControllerComponent
{
public:
	using USnapControllerComponent::UpdateTwoHandedTension;
	using USnapControllerComponent::UpdateCandidateTracking;
	using USnapControllerComponent::SyncConnectedSubAssemblyHierarchy;
	using USnapControllerComponent::ScanForBestCandidate;
	using USnapControllerComponent::EndPlay;
};

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPointSnapTwoHandedTensionMatrixGovernedTest,
	"PointSnap.Physics.StressTwoHandedTensionMatrixGoverned",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FPointSnapTwoHandedTensionMatrixGovernedTest::RunTest(const FString& Parameters)
{
	UWorld* World = PointSnapTestHelpers::CreateTestWorld();
	TestNotNull(TEXT("Test world created"), World);
	if (!World) return false;

	AStaticMeshActor* Actor1 = PointSnapTestHelpers::SpawnTestPart(World, FVector::ZeroVector, FVector::OneVector);
	USnapControllerComponent* Ctrl1 = NewObject<USnapControllerComponent>(Actor1, TEXT("Ctrl1"));
	Ctrl1->bOverride_EnableTensionDisassembly = true;
	Ctrl1->bEnableTensionDisassembly = true;
	Ctrl1->RegisterComponent();

	AStaticMeshActor* Actor2 = PointSnapTestHelpers::SpawnTestPart(World, FVector::ZeroVector, FVector::OneVector);
	USnapControllerComponent* Ctrl2 = NewObject<USnapControllerComponent>(Actor2, TEXT("Ctrl2"));
	Ctrl2->bOverride_EnableTensionDisassembly = true;
	Ctrl2->bEnableTensionDisassembly = true;
	Ctrl2->RegisterComponent();

	USnapSocketProfile* TensionProfA = PointSnapTestHelpers::CreateTestProfile(TEXT("MatrixTensionA"));
	USnapSocketProfile* TensionProfB = PointSnapTestHelpers::CreateTestProfile(TEXT("MatrixTensionB"));

	USnapSocketComponent* Socket1 = NewObject<USnapSocketComponent>(Actor1, TEXT("Socket1"));
	Socket1->SocketProfile = TensionProfA;
	Socket1->RegisterComponent();
	Socket1->SetWorldLocation(FVector(0.f, 0.f, 0.f));

	USnapSocketComponent* Socket2 = NewObject<USnapSocketComponent>(Actor2, TEXT("Socket2"));
	Socket2->SocketProfile = TensionProfB;
	Socket2->RegisterComponent();
	Socket2->SetWorldLocation(FVector(0.f, 0.f, 0.f));

	// Connect Socket1 and Socket2
	Socket1->bIsOccupied = true;
	Socket1->ConnectedComponent = Socket2;
	Socket2->bIsOccupied = true;
	Socket2->ConnectedComponent = Socket1;
	Actor2->AttachToActor(Actor1, FAttachmentTransformRules::KeepWorldTransform);

	// Setup USnapInteractionMatrix with a stricter detachment threshold of 12.0cm (< default 18.0cm)
	USnapInteractionMatrix* Matrix = NewObject<USnapInteractionMatrix>(GetTransientPackage(), TEXT("TestTensionMatrixAsset"));
	FSnapPairInteractionRule TensionRule;
	TensionRule.ProfileA = TensionProfA;
	TensionRule.ProfileB = TensionProfB;
	TensionRule.bCanConnect = true;
	TensionRule.DetachTensionDistance = 12.0f;
	Matrix->AddRule(TensionRule);

	UPointSnapSettings* MutableSettings = GetMutableDefault<UPointSnapSettings>();
	const TSoftObjectPtr<USnapInteractionMatrix> SavedMatrix = MutableSettings->DefaultInteractionMatrix;
	MutableSettings->DefaultInteractionMatrix = Matrix;

	USnapControllerTestAccessor* Accessor1 = static_cast<USnapControllerTestAccessor*>(Ctrl1);

	// Simulate two-handed grab
	Ctrl1->bIsHeld = true;
	Ctrl2->bIsHeld = true;
	Ctrl1->bIsTwoHandedTensionActive = true;

	// Sub-test 1: Displace by 8.0cm (< 12.0cm matrix threshold)
	Socket2->SetWorldLocation(FVector(8.0f, 0.0f, 0.0f));
	Accessor1->UpdateTwoHandedTension(0.016f);

	TestTrue(TEXT("Sockets still occupied at 8cm displacement"), Socket1->bIsOccupied && Socket2->bIsOccupied);
	TestEqual(TEXT("Actor2 remains attached to Actor1 at 8cm"), Actor2->GetAttachParentActor(), static_cast<AActor*>(Actor1));
	TestTrue(TEXT("Two-handed tension remains active"), Ctrl1->bIsTwoHandedTensionActive);

	// Sub-test 2: Displace by 14.0cm (> 12.0cm matrix threshold, though < 18.0cm fallback)
	Socket2->SetWorldLocation(FVector(14.0f, 0.0f, 0.0f));
	Accessor1->UpdateTwoHandedTension(0.016f);

	TestFalse(TEXT("Socket1 detached at 14cm exceeding matrix 12cm threshold"), Socket1->bIsOccupied);
	TestNull(TEXT("Actor2 detached from Actor1 after exceeding matrix threshold"), Actor2->GetAttachParentActor());
	TestFalse(TEXT("Two-handed tension deactivated upon detachment"), Ctrl1->bIsTwoHandedTensionActive);

	// Sub-test 3: Matrix rule specifies a LOOSER threshold (35.0cm) while fallback is 18.0cm
	// Re-dock
	Socket1->bIsOccupied = true;
	Socket1->ConnectedComponent = Socket2;
	Socket2->bIsOccupied = true;
	Socket2->ConnectedComponent = Socket1;
	Actor2->AttachToActor(Actor1, FAttachmentTransformRules::KeepWorldTransform);
	TensionRule.DetachTensionDistance = 35.0f; // Matrix threshold 35cm
	Matrix->AddRule(TensionRule);

	Ctrl1->bIsHeld = true;
	Ctrl2->bIsHeld = true;
	Ctrl1->bIsTwoHandedTensionActive = true;

	// Displace by 25.0cm (> 18.0cm default fallback, but < 35.0cm matrix threshold)
	Socket2->SetWorldLocation(FVector(25.0f, 0.0f, 0.0f));
	Accessor1->UpdateTwoHandedTension(0.016f);

	TestTrue(TEXT("Still attached at 25cm because matrix threshold is 35cm"), Socket1->bIsOccupied);
	TestEqual(TEXT("Actor2 still attached to Actor1"), Actor2->GetAttachParentActor(), static_cast<AActor*>(Actor1));

	// Displace by 38.0cm (>= 35.0cm matrix threshold) -> detaches!
	Socket2->SetWorldLocation(FVector(38.0f, 0.0f, 0.0f));
	Accessor1->UpdateTwoHandedTension(0.016f);

	TestFalse(TEXT("Detached at 38cm exceeding matrix 35cm threshold"), Socket1->bIsOccupied);
	TestNull(TEXT("Actor2 detached"), Actor2->GetAttachParentActor());

	// Cleanup
	MutableSettings->DefaultInteractionMatrix = SavedMatrix;
	PointSnapTestHelpers::DestroyTestWorld(World);
	return true;
}

// ===================================================================
// V2 Rework Verification Tests: 2D Matrix Default Same-Type, GetLinearChainFromBranch & Live AssemblyTree
// ===================================================================

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPointSnapV2ReworkFeaturesTest,
	"PointSnap.V2.MatrixSameTypeChainAndLiveTree",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FPointSnapV2ReworkFeaturesTest::RunTest(const FString& Parameters)
{
	// 1. Project Settings 2D Matrix: same-profile works out-of-the-box; cross-profile requires rule
	UPointSnapSettings* Settings = GetMutableDefault<UPointSnapSettings>();
	const TArray<TSoftObjectPtr<USnapSocketProfile>> SavedProfiles = Settings->RegisteredProfiles;
	const TArray<FSnapPairInteractionRule> SavedInline = Settings->InlineRules;
	const TSoftObjectPtr<USnapInteractionMatrix> SavedMatrix = Settings->DefaultInteractionMatrix;

	Settings->DefaultInteractionMatrix.Reset();
	Settings->InlineRules.Empty();

	USnapSocketProfile* ProfPipe = PointSnapTestHelpers::CreateTestProfile(TEXT("V2Pipe"));
	USnapSocketProfile* ProfPump = PointSnapTestHelpers::CreateTestProfile(TEXT("V2PumpNozzle"));
	USnapSocketProfile* ProfRail = PointSnapTestHelpers::CreateTestProfile(TEXT("V2Rail"), false);

	TestTrue(TEXT("Same profile 'Pipe' <-> 'Pipe' compatible out of the box without any rules"), Settings->AreProfilesCompatible(ProfPipe, ProfPipe));
	TestFalse(TEXT("Different profiles 'Pipe' <-> 'PumpNozzle' incompatible without rule"), Settings->AreProfilesCompatible(ProfPipe, ProfPump));

	// Enable cross-profile in matrix
	Settings->GetOrCreateRuleMutable(ProfPipe, ProfPump).bCanConnect = true;
	TestTrue(TEXT("Different profiles 'Pipe' <-> 'PumpNozzle' compatible once enabled in Matrix"), Settings->AreProfilesCompatible(ProfPipe, ProfPump));

	// Explicitly disable same-profile in matrix
	Settings->GetOrCreateRuleMutable(ProfPipe, ProfPipe).bCanConnect = false;
	TestFalse(TEXT("Same profile 'Pipe' <-> 'Pipe' blocked when explicitly disabled in Matrix"), Settings->AreProfilesCompatible(ProfPipe, ProfPipe));

	// 2. Live AssemblyTree update and GetLinearChainFromBranch
	UWorld* World = PointSnapTestHelpers::CreateTestWorld();
	TestNotNull(TEXT("Test world created"), World);
	if (!World)
	{
		Settings->RegisteredProfiles = SavedProfiles;
		Settings->InlineRules = SavedInline;
		Settings->DefaultInteractionMatrix = SavedMatrix;
		return false;
	}

	AStaticMeshActor* Base = PointSnapTestHelpers::SpawnTestPart(World, FVector::ZeroVector, FVector::OneVector);
	USnapControllerComponent* BaseCtrl = NewObject<USnapControllerComponent>(Base, TEXT("BaseCtrl"));
	BaseCtrl->bIsAssemblyBase = true;
	BaseCtrl->RegisterComponent();
	USnapSocketComponent* BaseSock = NewObject<USnapSocketComponent>(Base, TEXT("BaseOut"));
	BaseSock->SocketProfile = ProfRail;
	BaseSock->SocketRole = ESocketRole::Bidirectional;
	BaseSock->RegisterComponent();

	AStaticMeshActor* Rail1 = PointSnapTestHelpers::SpawnTestPart(World, FVector(100.f, 0.f, 0.f), FVector::OneVector);
	USnapControllerComponent* Rail1Ctrl = NewObject<USnapControllerComponent>(Rail1, TEXT("Rail1Ctrl"));
	Rail1Ctrl->RegisterComponent();
	USnapSocketComponent* R1In = NewObject<USnapSocketComponent>(Rail1, TEXT("R1In"));
	R1In->SocketProfile = ProfRail;
	R1In->SocketRole = ESocketRole::Bidirectional;
	R1In->RegisterComponent();
	USnapSocketComponent* R1Out = NewObject<USnapSocketComponent>(Rail1, TEXT("R1Out"));
	R1Out->SocketProfile = ProfRail;
	R1Out->SocketRole = ESocketRole::Bidirectional;
	R1Out->RegisterComponent();

	AStaticMeshActor* Rail2 = PointSnapTestHelpers::SpawnTestPart(World, FVector(200.f, 0.f, 0.f), FVector::OneVector);
	USnapControllerComponent* Rail2Ctrl = NewObject<USnapControllerComponent>(Rail2, TEXT("Rail2Ctrl"));
	Rail2Ctrl->RegisterComponent();
	USnapSocketComponent* R2In = NewObject<USnapSocketComponent>(Rail2, TEXT("R2In"));
	R2In->SocketProfile = ProfRail;
	R2In->SocketRole = ESocketRole::Bidirectional;
	R2In->RegisterComponent();

	R1In->SnapTo(BaseSock);
	Rail1->AttachToActor(Base, FAttachmentTransformRules::KeepWorldTransform);
	R2In->SnapTo(R1Out);
	Rail2->AttachToActor(Rail1, FAttachmentTransformRules::KeepWorldTransform);
	USnapControllerComponent::NotifyHierarchyAssemblyChanged(Base, Rail2, true);

	TestEqual(TEXT("Base live AssemblyTree TotalNodeCount is 3"), BaseCtrl->AssemblyTree.TotalNodeCount, 3);
	TestEqual(TEXT("Base live AssemblyTree BranchCount is 1"), BaseCtrl->AssemblyTree.BranchCount, 1);

	TArray<AActor*> LinearChain;
	const bool bGotChain = UPointSnapFunctionLibrary::GetLinearChainFromBranch(BaseCtrl->AssemblyTree, 0, LinearChain);
	TestTrue(TEXT("GetLinearChainFromBranch succeeded"), bGotChain);
	TestEqual(TEXT("Linear chain contains 2 branch nodes (Rail1 -> Rail2)"), LinearChain.Num(), 2);
	if (LinearChain.Num() == 2)
	{
		TestEqual(TEXT("Chain[0] is Rail1"), LinearChain[0], static_cast<AActor*>(Rail1));
		TestEqual(TEXT("Chain[1] is Rail2"), LinearChain[1], static_cast<AActor*>(Rail2));
	}

	PointSnapTestHelpers::DestroyTestWorld(World);
	Settings->RegisteredProfiles = SavedProfiles;
	Settings->InlineRules = SavedInline;
	Settings->DefaultInteractionMatrix = SavedMatrix;
	return true;
}

// ===================================================================
// Visuals Tests: 3D Dynamic Arrow & Cylinder Ghost (No Duplicates)
// ===================================================================

#if WITH_EDITOR
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPointSnapArrowNoDuplicateAndLiveToggleTest,
	"PointSnap.Visuals.ArrowNoDuplicateAndLiveToggle",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FPointSnapArrowNoDuplicateAndLiveToggleTest::RunTest(const FString& Parameters)
{
	UWorld* EditorWorld = UWorld::CreateWorld(EWorldType::Editor, false, FName(TEXT("PointSnapArrowEditorWorld")));
	TestNotNull(TEXT("Editor test world created"), EditorWorld);
	if (!EditorWorld || !GEngine)
	{
		return false;
	}

	FWorldContext& WorldContext = GEngine->CreateNewWorldContext(EWorldType::Editor);
	WorldContext.SetCurrentWorld(EditorWorld);

	AStaticMeshActor* Actor = PointSnapTestHelpers::SpawnTestPart(EditorWorld, FVector::ZeroVector, FVector::OneVector);
	USnapSocketComponent* Socket = NewObject<USnapSocketComponent>(Actor, TEXT("ArrowSocket"));
	Socket->bDrawArrow = true;
	Socket->ArrowSize = 1.0f;
	Socket->ArrowColor = FColor(0, 220, 255);
	Socket->RegisterComponent();

	auto FindByTag = [Actor](const FName& Tag) -> TArray<USnapDynamicMeshComponent*>
	{
		TArray<USnapDynamicMeshComponent*> All;
		Actor->GetComponents<USnapDynamicMeshComponent>(All);
		TArray<USnapDynamicMeshComponent*> Filtered;
		for (USnapDynamicMeshComponent* Comp : All)
		{
			if (Comp && Comp->ComponentTags.Contains(Tag))
			{
				Filtered.Add(Comp);
			}
		}
		return Filtered;
	};

	TArray<USnapDynamicMeshComponent*> Arrows = FindByTag(FName(TEXT("PointSnap_EditorArrow")));
	TArray<USnapDynamicMeshComponent*> Cylinders = FindByTag(FName(TEXT("PointSnap_EditorCylinder")));
	TestEqual(TEXT("Initial registration creates exactly 1 dynamic arrow mesh"), Arrows.Num(), 1);
	TestEqual(TEXT("Initial registration creates exactly 1 dynamic cylinder preview mesh"), Cylinders.Num(), 1);
	if (Arrows.Num() == 1)
	{
		TestTrue(TEXT("Initial dynamic arrow mesh is visible"), Arrows[0]->IsVisible());
	}
	if (Cylinders.Num() == 1)
	{
		TestTrue(TEXT("Initial dynamic cylinder preview mesh is visible"), Cylinders[0]->IsVisible());
	}

	// Simulate rapid slider scaling + re-registration (Blueprint preview rebuilds)
	for (int32 Step = 1; Step <= 5; ++Step)
	{
		Socket->ArrowSize = 0.5f * Step;
		Socket->ArrowColor = (Step % 2 == 0) ? FColor::Red : FColor::Green;
		Socket->DrawEditorGizmos();
		Socket->UnregisterComponent();
		Socket->RegisterComponent();
	}

	Arrows = FindByTag(FName(TEXT("PointSnap_EditorArrow")));
	Cylinders = FindByTag(FName(TEXT("PointSnap_EditorCylinder")));
	TestEqual(TEXT("After repeated scaling and re-registration, still exactly 1 dynamic arrow mesh (no duplicates)"), Arrows.Num(), 1);
	TestEqual(TEXT("After repeated scaling and re-registration, still exactly 1 dynamic cylinder preview mesh (no duplicates)"), Cylinders.Num(), 1);

	// Toggle bDrawArrow and bShowGhost off/on without recompile and verify live visibility update via DrawEditorGizmos
	Socket->bDrawArrow = false;
	Socket->bShowGhost = false;
	Socket->DrawEditorGizmos();
	Arrows = FindByTag(FName(TEXT("PointSnap_EditorArrow")));
	Cylinders = FindByTag(FName(TEXT("PointSnap_EditorCylinder")));
	TestEqual(TEXT("Still 1 dynamic arrow mesh when hidden"), Arrows.Num(), 1);
	TestEqual(TEXT("Still 1 dynamic cylinder mesh when hidden"), Cylinders.Num(), 1);
	if (Arrows.Num() == 1)
	{
		TestFalse(TEXT("Dynamic arrow mesh hidden immediately when bDrawArrow=false"), Arrows[0]->IsVisible());
	}
	if (Cylinders.Num() == 1)
	{
		TestFalse(TEXT("Dynamic cylinder mesh hidden immediately when bShowGhost=false"), Cylinders[0]->IsVisible());
	}

	Socket->bDrawArrow = true;
	Socket->bShowGhost = true;
	Socket->DrawEditorGizmos();
	Arrows = FindByTag(FName(TEXT("PointSnap_EditorArrow")));
	Cylinders = FindByTag(FName(TEXT("PointSnap_EditorCylinder")));
	TestEqual(TEXT("Still 1 dynamic arrow mesh when re-shown"), Arrows.Num(), 1);
	TestEqual(TEXT("Still 1 dynamic cylinder mesh when re-shown"), Cylinders.Num(), 1);
	if (Arrows.Num() == 1)
	{
		TestTrue(TEXT("Dynamic arrow mesh visible immediately when bDrawArrow=true"), Arrows[0]->IsVisible());
	}
	if (Cylinders.Num() == 1)
	{
		TestTrue(TEXT("Dynamic cylinder mesh visible immediately when bShowGhost=true"), Cylinders[0]->IsVisible());
	}

	TestTrue(TEXT("bCanPreviewCylinderGhost is true when profile GhostMode is Cylinder"), Socket->bCanPreviewCylinderGhost);
	USnapSocketProfile* MeshProfile = PointSnapTestHelpers::CreateTestProfile(TEXT("MeshModePreviewCheckProfile"));
	MeshProfile->GhostMode = ESnapGhostMode::MeshGhost;
	Socket->SocketProfile = MeshProfile;
	Socket->SyncWithProfile();
	TestFalse(TEXT("bCanPreviewCylinderGhost is false when profile GhostMode is MeshGhost"), Socket->bCanPreviewCylinderGhost);

	GEngine->DestroyWorldContext(EditorWorld);
	EditorWorld->DestroyWorld(false);
	return true;
}
#endif // WITH_EDITOR

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPointSnapCylinderGhostVisualTest,
	"PointSnap.Visuals.CylinderGhostNoDuplicates",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FPointSnapCylinderGhostVisualTest::RunTest(const FString& Parameters)
{
	UWorld* World = PointSnapTestHelpers::CreateTestWorld();
	TestNotNull(TEXT("Test world created"), World);
	if (!World)
	{
		return false;
	}

	USnapSocketProfile* CylProfile = PointSnapTestHelpers::CreateTestProfile(TEXT("CylinderGhostTestProfile"), true, 12.0f, 30.0f);
	CylProfile->GhostMode = ESnapGhostMode::Cylinder;
	CylProfile->ConnectorCylinderRadius = 3.5f;
	CylProfile->ConnectorCylinderLength = 8.0f;

	AStaticMeshActor* BaseActor = PointSnapTestHelpers::SpawnTestPart(World, FVector::ZeroVector, FVector::OneVector);
	USnapSocketComponent* BaseSocket = NewObject<USnapSocketComponent>(BaseActor, TEXT("BaseReceiver"));
	BaseSocket->SocketProfile = CylProfile;
	BaseSocket->SocketRole = ESocketRole::Receiver;
	BaseSocket->RegisterComponent();

	AStaticMeshActor* HeldActor = PointSnapTestHelpers::SpawnTestPart(World, FVector(20.0f, 0.0f, 0.0f), FVector::OneVector);
	HeldActor->SetActorRotation(FRotator(0.0f, 180.0f, 0.0f));
	USnapControllerTestAccessor* Ctrl = NewObject<USnapControllerTestAccessor>(HeldActor, TEXT("HeldCtrl"));
	Ctrl->RegisterComponent();

	USnapSocketComponent* HeldSocket = NewObject<USnapSocketComponent>(HeldActor, TEXT("HeldPlug"));
	HeldSocket->SocketProfile = CylProfile;
	HeldSocket->SocketRole = ESocketRole::Plug;
	HeldSocket->RegisterComponent();

	Ctrl->bIsHeld = true;

	// Run candidate tracking multiple times (simulating multiple frames in hand)
	for (int32 Frame = 0; Frame < 5; ++Frame)
	{
		Ctrl->UpdateCandidateTracking();
	}

	TArray<AStaticMeshActor*> GhostActors;
	for (TActorIterator<AStaticMeshActor> It(World); It; ++It)
	{
		AStaticMeshActor* Candidate = *It;
		if (Candidate && Candidate != BaseActor && Candidate != HeldActor && Candidate->FindComponentByClass<USnapDynamicMeshComponent>())
		{
			GhostActors.Add(Candidate);
		}
	}

	TestEqual(TEXT("Exactly 1 ghost actor with dynamic cylinder mesh created across multiple frames"), GhostActors.Num(), 1);
	if (GhostActors.Num() == 1)
	{
		AStaticMeshActor* Ghost = GhostActors[0];
		TArray<USnapDynamicMeshComponent*> DynMeshes;
		Ghost->GetComponents<USnapDynamicMeshComponent>(DynMeshes);
		TestEqual(TEXT("Ghost actor has exactly 1 USnapDynamicMeshComponent (no duplicates)"), DynMeshes.Num(), 1);
		if (DynMeshes.Num() == 1)
		{
			TestTrue(TEXT("Dynamic cylinder ghost mesh is visible in Cylinder mode"), DynMeshes[0]->IsVisible());
		}
		if (UStaticMeshComponent* StaticComp = Ghost->GetStaticMeshComponent())
		{
			TestFalse(TEXT("Ghost static mesh is hidden in Cylinder mode"), StaticComp->IsVisible());
		}

		// Switch to MeshGhost mode and verify cylinder hides while static mesh shows
		CylProfile->GhostMode = ESnapGhostMode::MeshGhost;
		Ctrl->UpdateCandidateTracking();
		if (DynMeshes.Num() == 1)
		{
			TestFalse(TEXT("Dynamic cylinder ghost mesh hidden in MeshGhost mode"), DynMeshes[0]->IsVisible());
		}
		if (UStaticMeshComponent* StaticComp = Ghost->GetStaticMeshComponent())
		{
			TestTrue(TEXT("Ghost static mesh visible in MeshGhost mode"), StaticComp->IsVisible());
		}
	}

	PointSnapTestHelpers::DestroyTestWorld(World);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPointSnapControllerSettingsOverridesAndStaticBaseTest,
	"PointSnap.Controller.SettingsOverridesAndStaticBase",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FPointSnapControllerSettingsOverridesAndStaticBaseTest::RunTest(const FString& Parameters)
{
	UWorld* World = PointSnapTestHelpers::CreateTestWorld();
	TestNotNull(TEXT("Test world created"), World);
	if (!World) return false;

	UPointSnapSettings* Settings = GetMutableDefault<UPointSnapSettings>();
	TestNotNull(TEXT("PointSnapSettings available"), Settings);
	if (!Settings)
	{
		PointSnapTestHelpers::DestroyTestWorld(World);
		return false;
	}

	const float SavedDuration = Settings->DefaultSnapDuration;
	const bool SavedShowGhost = Settings->bDefaultShowGhostPreview;
	const bool SavedPickUp = Settings->bDefaultGrabAttachedPartPicksUpAssembly;
	const bool SavedTension = Settings->bDefaultEnableTensionDisassembly;
	const bool SavedPreserve = Settings->bDefaultPreserveInitialPhysicsState;

	Settings->DefaultSnapDuration = 0.55f;
	Settings->bDefaultShowGhostPreview = false;
	Settings->bDefaultGrabAttachedPartPicksUpAssembly = false;
	Settings->bDefaultEnableTensionDisassembly = false;
	Settings->bDefaultPreserveInitialPhysicsState = false;

	AStaticMeshActor* MovablePart = PointSnapTestHelpers::SpawnTestPart(World, FVector::ZeroVector, FVector::OneVector, false);
	MovablePart->SetMobility(EComponentMobility::Movable);
	USnapControllerComponent* Ctrl = NewObject<USnapControllerComponent>(MovablePart, TEXT("Ctrl"));
	Ctrl->RegisterComponent();

	// 1. Without overrides, GetEffective* must read from UPointSnapSettings
	TestEqual(TEXT("Effective SnapDuration falls back to PointSnapSettings"), Ctrl->GetEffectiveSnapDuration(), 0.55f);
	TestFalse(TEXT("Effective ShowGhostPreview falls back to PointSnapSettings"), Ctrl->GetEffectiveShowGhostPreview());
	TestFalse(TEXT("Effective GrabAttachedPartPicksUpAssembly falls back to PointSnapSettings"), Ctrl->GetEffectiveGrabAttachedPartPicksUpAssembly());
	TestFalse(TEXT("Effective EnableTensionDisassembly falls back to PointSnapSettings"), Ctrl->GetEffectiveEnableTensionDisassembly());
	TestFalse(TEXT("Effective PreserveInitialPhysicsState falls back to PointSnapSettings"), Ctrl->GetEffectivePreserveInitialPhysicsState());

	// 2. With bOverride_* enabled, local controller values take precedence
	Ctrl->bOverride_SnapDuration = true;
	Ctrl->SnapDuration = 0.12f;
	Ctrl->bOverride_ShowGhostPreview = true;
	Ctrl->bShowGhostPreview = true;
	Ctrl->bOverride_GrabAttachedPartPicksUpAssembly = true;
	Ctrl->bGrabAttachedPartPicksUpAssembly = true;
	Ctrl->bOverride_EnableTensionDisassembly = true;
	Ctrl->bEnableTensionDisassembly = true;
	Ctrl->bOverride_PreserveInitialPhysicsState = true;
	Ctrl->bPreserveInitialPhysicsState = true;

	TestEqual(TEXT("Overridden SnapDuration takes precedence"), Ctrl->GetEffectiveSnapDuration(), 0.12f);
	TestTrue(TEXT("Overridden ShowGhostPreview takes precedence"), Ctrl->GetEffectiveShowGhostPreview());
	TestTrue(TEXT("Overridden GrabAttachedPartPicksUpAssembly takes precedence"), Ctrl->GetEffectiveGrabAttachedPartPicksUpAssembly());
	TestTrue(TEXT("Overridden EnableTensionDisassembly takes precedence"), Ctrl->GetEffectiveEnableTensionDisassembly());
	TestTrue(TEXT("Overridden PreserveInitialPhysicsState takes precedence"), Ctrl->GetEffectivePreserveInitialPhysicsState());

	// 3. Mobility != Movable automatically makes actor an effective base even with bIsAssemblyBase == false
	TestFalse(TEXT("Movable part with bIsAssemblyBase=false is not effectively base"), Ctrl->IsEffectivelyBase());
	MovablePart->SetMobility(EComponentMobility::Static);
	TestTrue(TEXT("Static part is automatically treated as effectively base"), Ctrl->IsEffectivelyBase());
	MovablePart->SetMobility(EComponentMobility::Movable);
	Ctrl->bIsAssemblyBase = true;
	TestTrue(TEXT("Movable part with bIsAssemblyBase=true is effectively base"), Ctrl->IsEffectivelyBase());

	Settings->DefaultSnapDuration = SavedDuration;
	Settings->bDefaultShowGhostPreview = SavedShowGhost;
	Settings->bDefaultGrabAttachedPartPicksUpAssembly = SavedPickUp;
	Settings->bDefaultEnableTensionDisassembly = SavedTension;
	Settings->bDefaultPreserveInitialPhysicsState = SavedPreserve;

	PointSnapTestHelpers::DestroyTestWorld(World);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPointSnapCandidateAndProximityEventsTest,
	"PointSnap.Controller.CandidateAndProximityEvents",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FPointSnapCandidateAndProximityEventsTest::RunTest(const FString& Parameters)
{
	UWorld* World = PointSnapTestHelpers::CreateTestWorld();
	TestNotNull(TEXT("Test world created"), World);
	if (!World) return false;

	USnapSocketProfile* Profile = PointSnapTestHelpers::CreateTestProfile(TEXT("ProximityTestProfile"), true);
	Profile->SnapRadius = 20.0f;
	Profile->GhostMode = ESnapGhostMode::MeshGhost;
	Profile->GhostScale = 2.0f;
	Profile->bScaleGhostByProximity = true;
	Profile->GhostProximityMinScale = 0.4f;
	Profile->SearchRadius = 60.0f;

	AStaticMeshActor* BaseActor = PointSnapTestHelpers::SpawnTestPart(World, FVector::ZeroVector, FVector::OneVector, false);
	USnapControllerComponent* BaseCtrl = NewObject<USnapControllerComponent>(BaseActor, TEXT("BaseCtrl"));
	BaseCtrl->bIsAssemblyBase = true;
	BaseCtrl->RegisterComponent();

	USnapSocketComponent* TargetSock = NewObject<USnapSocketComponent>(BaseActor, TEXT("TargetSock"));
	TargetSock->SetupAttachment(BaseActor->GetRootComponent());
	TargetSock->SocketProfile = Profile;
	TargetSock->SocketRole = ESocketRole::Receiver;
	TargetSock->SetRelativeRotation(FRotator::ZeroRotator);
	TargetSock->RegisterComponent();

	AStaticMeshActor* HeldActor = PointSnapTestHelpers::SpawnTestPart(World, FVector(50.0f, 0.0f, 0.0f), FVector::OneVector, false);
	USnapControllerTestAccessor* HeldCtrl = NewObject<USnapControllerTestAccessor>(HeldActor, TEXT("HeldCtrl"));
	HeldCtrl->RegisterComponent();

	USnapSocketComponent* HeldSock = NewObject<USnapSocketComponent>(HeldActor, TEXT("HeldSock"));
	HeldSock->SetupAttachment(HeldActor->GetRootComponent());
	HeldSock->SocketProfile = Profile;
	HeldSock->SocketRole = ESocketRole::Plug;
	HeldSock->SetRelativeRotation(FRotator(0.0f, 180.0f, 0.0f));
	HeldSock->RegisterComponent();

	HeldCtrl->bIsHeld = true;

	// 1. Outside SnapDistance (50 cm > 20 cm) but within SearchRadius (60 cm) -> candidate present, ProximityAlpha == 0.0
	HeldCtrl->UpdateCandidateTracking();
	TestTrue(TEXT("Candidate detected within SearchRadius"), HeldCtrl->bHasCandidate);
	TestFalse(TEXT("Cannot snap yet outside SnapDistance"), HeldCtrl->bCanSnap);
	TestEqual(TEXT("CandidateHeldSocket exposes held socket"), HeldCtrl->CandidateHeldSocket.Get(), HeldSock);
	TestEqual(TEXT("CandidateTargetSocket exposes target socket"), HeldCtrl->CandidateTargetSocket.Get(), TargetSock);
	TestEqual(TEXT("Candidate socket profile matches"), HeldCtrl->CandidateTargetSocket->GetEffectiveProfile(), static_cast<const USnapSocketProfile*>(Profile));
	TestEqual(TEXT("ProximityAlpha is 0.0 outside SnapDistance"), HeldCtrl->SnapProximityAlpha, 0.0f);

	// 1B. Outside profile SearchRadius (70 cm > 60 cm) even though within GhostPreviewMaxDistance (250 cm) -> no candidate
	HeldActor->SetActorLocation(FVector(70.0f, 0.0f, 0.0f));
	HeldCtrl->UpdateCandidateTracking();
	TestFalse(TEXT("Candidate cleared outside profile SearchRadius (70 cm > 60 cm)"), HeldCtrl->bHasCandidate);
	TestFalse(TEXT("Cannot snap outside SearchRadius"), HeldCtrl->bCanSnap);

	// 2. Halfway inside SnapDistance (10 cm / 20 cm) -> ProximityAlpha == 0.5
	HeldActor->SetActorLocation(FVector(10.0f, 0.0f, 0.0f));
	HeldCtrl->UpdateCandidateTracking();
	TestTrue(TEXT("Can snap inside SnapDistance"), HeldCtrl->bCanSnap);
	TestTrue(TEXT("ProximityAlpha is ~0.5 at half SnapDistance"), FMath::IsNearlyEqual(HeldCtrl->SnapProximityAlpha, 0.5f, 0.01f));
	if (AStaticMeshActor* Ghost = HeldCtrl->GetGhostActor())
	{
		TestTrue(TEXT("Ghost scale lerps to ~1.2 at half SnapDistance"), FMath::IsNearlyEqual(Ghost->GetActorScale3D().X, 1.2f, 0.02f));
	}

	// 3. Centered at target socket (0 cm) -> ProximityAlpha == 1.0
	HeldActor->SetActorLocation(FVector::ZeroVector);
	HeldCtrl->UpdateCandidateTracking();
	TestTrue(TEXT("ProximityAlpha is 1.0 at target center"), FMath::IsNearlyEqual(HeldCtrl->SnapProximityAlpha, 1.0f, 0.01f));
	if (AStaticMeshActor* Ghost = HeldCtrl->GetGhostActor())
	{
		TestTrue(TEXT("Ghost scale shrinks to GhostProximityMinScale (0.4) at center"), FMath::IsNearlyEqual(Ghost->GetActorScale3D().X, 0.4f, 0.02f));
	}

	// 4. Verify GhostPreviewMaxDistance (250 cm default) caps oversized profile SearchRadius (400 cm)
	Profile->SearchRadius = 400.0f;
	HeldActor->SetActorLocation(FVector(200.0f, 0.0f, 0.0f));
	HeldCtrl->UpdateCandidateTracking();
	TestTrue(TEXT("Candidate present at 200 cm when SearchRadius=400 cm and GhostPreviewMaxDistance=250 cm"), HeldCtrl->bHasCandidate);

	HeldActor->SetActorLocation(FVector(300.0f, 0.0f, 0.0f));
	HeldCtrl->UpdateCandidateTracking();
	TestFalse(TEXT("GhostPreviewMaxDistance (250 cm) caps profile SearchRadius (400 cm) at 300 cm"), HeldCtrl->bHasCandidate);
	TestNull(TEXT("CandidateHeldSocket cleared"), HeldCtrl->CandidateHeldSocket.Get());
	TestNull(TEXT("CandidateTargetSocket cleared"), HeldCtrl->CandidateTargetSocket.Get());
	TestEqual(TEXT("ProximityAlpha reset to 0.0 when candidate lost"), HeldCtrl->SnapProximityAlpha, 0.0f);

	// 5. Move far away beyond GhostPreviewMaxDistance -> candidate remains cleared
	HeldActor->SetActorLocation(FVector(5000.0f, 0.0f, 0.0f));
	HeldCtrl->UpdateCandidateTracking();
	TestFalse(TEXT("Candidate cleared out of range"), HeldCtrl->bHasCandidate);
	TestNull(TEXT("CandidateHeldSocket cleared"), HeldCtrl->CandidateHeldSocket.Get());
	TestNull(TEXT("CandidateTargetSocket cleared"), HeldCtrl->CandidateTargetSocket.Get());
	TestEqual(TEXT("ProximityAlpha reset to 0.0 when candidate lost"), HeldCtrl->SnapProximityAlpha, 0.0f);

	PointSnapTestHelpers::DestroyTestWorld(World);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPointSnapSyncProfilesPrunesDeletedAssetsTest,
	"PointSnap.Data.SyncProfilesPrunesDeletedAssets",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FPointSnapSyncProfilesPrunesDeletedAssetsTest::RunTest(const FString& Parameters)
{
	USnapSocketProfile* LiveProfile = PointSnapTestHelpers::CreateTestProfile(TEXT("SyncPruneLiveProfile"), true);
	const TSoftObjectPtr<USnapSocketProfile> LivePtr(LiveProfile);
	const TSoftObjectPtr<USnapSocketProfile> DeletedPtr(FSoftObjectPath(TEXT("/Game/PointSnap_Test_Deleted/DA_DeletedProfile.DA_DeletedProfile")));

	// 1. USnapInteractionMatrix prunes deleted asset paths while keeping live transient profiles
	USnapInteractionMatrix* Matrix = NewObject<USnapInteractionMatrix>(GetTransientPackage());
	Matrix->RegisteredProfiles.Add(LivePtr);
	Matrix->RegisteredProfiles.Add(DeletedPtr);

	FSnapPairInteractionRule LiveRule;
	LiveRule.ProfileA = LivePtr;
	LiveRule.ProfileB = LivePtr;
	Matrix->Rules.Add(LiveRule);

	FSnapPairInteractionRule DeadRule;
	DeadRule.ProfileA = LivePtr;
	DeadRule.ProfileB = DeletedPtr;
	Matrix->Rules.Add(DeadRule);

	Matrix->SyncProfilesFromRulesAndAssets();

	const bool bMatrixHasLive = Matrix->RegisteredProfiles.ContainsByPredicate([&LivePtr](const TSoftObjectPtr<USnapSocketProfile>& P)
	{
		return P.ToSoftObjectPath() == LivePtr.ToSoftObjectPath();
	});
	const bool bMatrixHasDeleted = Matrix->RegisteredProfiles.ContainsByPredicate([&DeletedPtr](const TSoftObjectPtr<USnapSocketProfile>& P)
	{
		return P.ToSoftObjectPath() == DeletedPtr.ToSoftObjectPath();
	});
	TestTrue(TEXT("Matrix keeps live transient profile after sync"), bMatrixHasLive);
	TestFalse(TEXT("Matrix prunes deleted profile path after sync"), bMatrixHasDeleted);
	TestEqual(TEXT("Matrix keeps only valid live rule after sync"), Matrix->Rules.Num(), 1);

	// 2. UPointSnapSettings prunes deleted asset paths from RegisteredProfiles and InlineRules
	UPointSnapSettings* Settings = GetMutableDefault<UPointSnapSettings>();
	TestNotNull(TEXT("PointSnapSettings available"), Settings);
	if (!Settings)
	{
		return false;
	}

	const TArray<TSoftObjectPtr<USnapSocketProfile>> SavedProfiles = Settings->RegisteredProfiles;
	const TArray<FSnapPairInteractionRule> SavedRules = Settings->InlineRules;

	Settings->RegisteredProfiles.Add(DeletedPtr);
	Settings->InlineRules.Add(DeadRule);
	Settings->SyncProfilesFromRulesAndAssets();

	const bool bSettingsHasDeleted = Settings->RegisteredProfiles.ContainsByPredicate([&DeletedPtr](const TSoftObjectPtr<USnapSocketProfile>& P)
	{
		return P.ToSoftObjectPath() == DeletedPtr.ToSoftObjectPath();
	});
	const bool bSettingsHasDeadRule = Settings->InlineRules.ContainsByPredicate([&DeletedPtr](const FSnapPairInteractionRule& R)
	{
		return R.ProfileA.ToSoftObjectPath() == DeletedPtr.ToSoftObjectPath() ||
		       R.ProfileB.ToSoftObjectPath() == DeletedPtr.ToSoftObjectPath();
	});

	TestFalse(TEXT("Settings prunes deleted profile path after sync"), bSettingsHasDeleted);
	TestFalse(TEXT("Settings prunes rule referencing deleted profile after sync"), bSettingsHasDeadRule);

	Settings->RegisteredProfiles = SavedProfiles;
	Settings->InlineRules = SavedRules;
	return true;
}

// ===================================================================
// Regression Tests: Compound Pipe Physics No-Creep, Stand Anchoring,
// Directional Role Fallback, and Mid-Interpolation Target Vanish
// ===================================================================

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPointSnapCompoundAssemblyNoCreepTest,
	"PointSnap.Physics.CompoundAssemblyNoCreep",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FPointSnapCompoundAssemblyNoCreepTest::RunTest(const FString& Parameters)
{
	UWorld* World = PointSnapTestHelpers::CreateTestWorld();
	TestNotNull(TEXT("Test world created"), World);
	if (!World)
	{
		return false;
	}

	// 1. Static floor at Z = -50 (top surface at Z = 0)
	AStaticMeshActor* Floor = PointSnapTestHelpers::SpawnTestPart(World, FVector(0.0f, 0.0f, -50.0f), FVector(20.0f, 20.0f, 1.0f), false);
	Floor->SetMobility(EComponentMobility::Static);

	USnapSocketProfile* PipeProfile = PointSnapTestHelpers::CreateTestProfile(TEXT("PipeNoCreepProfile"), false);

	// 2. Two pipes with overlapping meshes at the joint (socket inside mesh bounds at +/-40 cm instead of +/-50 cm)
	AStaticMeshActor* PipeA = PointSnapTestHelpers::SpawnTestPart(World, FVector(0.0f, 0.0f, 55.0f), FVector(1.0f, 1.0f, 1.0f), true);
	USnapSocketComponent* SockA = NewObject<USnapSocketComponent>(PipeA, TEXT("SockA"));
	SockA->SetupAttachment(PipeA->GetRootComponent());
	SockA->SetRelativeLocation(FVector(40.0f, 0.0f, 0.0f));
	SockA->SetRelativeRotation(FRotator::ZeroRotator);
	SockA->SocketProfile = PipeProfile;
	SockA->RegisterComponent();
	USnapControllerComponent* CtrlA = NewObject<USnapControllerComponent>(PipeA, TEXT("CtrlA"));
	CtrlA->RegisterComponent();

	AStaticMeshActor* PipeB = PointSnapTestHelpers::SpawnTestPart(World, FVector(80.0f, 0.0f, 55.0f), FVector(1.0f, 1.0f, 1.0f), true);
	USnapSocketComponent* SockB = NewObject<USnapSocketComponent>(PipeB, TEXT("SockB"));
	SockB->SetupAttachment(PipeB->GetRootComponent());
	SockB->SetRelativeLocation(FVector(-40.0f, 0.0f, 0.0f));
	SockB->SetRelativeRotation(FRotator(0.0f, 180.0f, 0.0f));
	SockB->SocketProfile = PipeProfile;
	SockB->RegisterComponent();
	USnapControllerComponent* CtrlB = NewObject<USnapControllerComponent>(PipeB, TEXT("CtrlB"));
	CtrlB->RegisterComponent();

	// 3. Snap PipeB onto PipeA and drop onto floor
	PipeB->SetActorTransform(SockB->CalculateDockingActorTransform(SockA));
	CtrlB->NotifyGrabbed();
	CtrlB->TickComponent(0.016f, LEVELTICK_All, nullptr);
	CtrlB->NotifyDropped();
	CtrlB->TickComponent(0.5f, LEVELTICK_All, nullptr);

	UPrimitiveComponent* PrimB = Cast<UPrimitiveComponent>(PipeB->GetRootComponent());
	TestTrue(TEXT("Overlapping PipeB is welded into PipeA compound body"), PrimB && PrimB->IsWelded());

	// 4. Step Chaos physics for 1.5 seconds (90 frames at 60Hz)
	for (int32 i = 0; i < 45; ++i)
	{
		World->Tick(LEVELTICK_All, 1.0f / 60.0f);
	}
	const FVector PosAfterSettle = PipeA->GetActorLocation();

	for (int32 i = 0; i < 45; ++i)
	{
		World->Tick(LEVELTICK_All, 1.0f / 60.0f);
	}
	const FVector PosFinal = PipeA->GetActorLocation();

	const float HorizontalDrift = FVector::Dist2D(PosAfterSettle, PosFinal);
	TestTrue(
		FString::Printf(TEXT("Welded pipe assembly does not creep across floor (drift = %.3f cm)"), HorizontalDrift),
		HorizontalDrift < 0.5f);

	PointSnapTestHelpers::DestroyTestWorld(World);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPointSnapNonGrabbableStandNotLiftedTest,
	"PointSnap.Controller.NonGrabbableStandNotLiftedByBattery",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FPointSnapNonGrabbableStandNotLiftedTest::RunTest(const FString& Parameters)
{
	UWorld* World = PointSnapTestHelpers::CreateTestWorld();
	TestNotNull(TEXT("Test world created"), World);
	if (!World)
	{
		return false;
	}

	USnapSocketProfile* BatteryProfile = PointSnapTestHelpers::CreateTestProfile(TEXT("BatteryStandProfile"), true);

	// 1. Movable Stand WITHOUT GrabComponent, WITHOUT SimulatePhysics, and with bIsAssemblyBase = false
	AStaticMeshActor* StandActor = PointSnapTestHelpers::SpawnTestPart(World, FVector(0.0f, 0.0f, 0.0f), FVector::OneVector, false);
	StandActor->SetMobility(EComponentMobility::Movable);
	USnapSocketComponent* StandSock = NewObject<USnapSocketComponent>(StandActor, TEXT("StandSocket"));
	StandSock->SetupAttachment(StandActor->GetRootComponent());
	StandSock->SetRelativeLocation(FVector(0.0f, 0.0f, 50.0f));
	StandSock->SetRelativeRotation(FRotator(90.0f, 0.0f, 0.0f));
	StandSock->SocketProfile = BatteryProfile;
	StandSock->SocketRole = ESocketRole::Receiver;
	StandSock->RegisterComponent();
	USnapControllerComponent* StandCtrl = NewObject<USnapControllerComponent>(StandActor, TEXT("StandCtrl"));
	StandCtrl->bIsAssemblyBase = false;
	StandCtrl->bEnableAssemblyTracking = true;
	StandCtrl->RegisterComponent();

	// 2. Battery WITH GrabComponent and SimulatePhysics = true
	AStaticMeshActor* BatteryActor = PointSnapTestHelpers::SpawnTestPart(World, FVector(0.0f, 0.0f, 100.0f), FVector::OneVector, true);
	USnapTestMockGrabComponent* GrabComp = NewObject<USnapTestMockGrabComponent>(BatteryActor, TEXT("MockGrabComponent"));
	GrabComp->RegisterComponent();
	USnapSocketComponent* BatterySock = NewObject<USnapSocketComponent>(BatteryActor, TEXT("BatterySocket"));
	BatterySock->SetupAttachment(BatteryActor->GetRootComponent());
	BatterySock->SetRelativeLocation(FVector(0.0f, 0.0f, -50.0f));
	BatterySock->SetRelativeRotation(FRotator(-90.0f, 0.0f, 0.0f));
	BatterySock->SocketProfile = BatteryProfile;
	BatterySock->SocketRole = ESocketRole::Plug;
	BatterySock->RegisterComponent();
	USnapControllerComponent* BatteryCtrl = NewObject<USnapControllerComponent>(BatteryActor, TEXT("BatteryCtrl"));
	BatteryCtrl->RegisterComponent();

	// Initialize BeginPlay so CachedGrabComponents and initial physics state are populated as in real VR gameplay
	StandActor->DispatchBeginPlay();
	BatteryActor->DispatchBeginPlay();

	// Snap Battery onto Stand
	BatteryActor->SetActorTransform(BatterySock->CalculateDockingActorTransform(StandSock));
	GrabComp->bIsHeld = true;
	BatteryCtrl->TickComponent(0.016f, LEVELTICK_All, nullptr);
	GrabComp->bIsHeld = false;
	BatteryCtrl->TickComponent(0.016f, LEVELTICK_All, nullptr);
	BatteryCtrl->TickComponent(0.5f, LEVELTICK_All, nullptr);

	TestEqual(TEXT("Battery docked onto Stand"), BatteryActor->GetAttachParentActor(), static_cast<AActor*>(StandActor));
	const FVector StandInitialLoc = StandActor->GetActorLocation();

	// Grab Battery while docked to Stand
	GrabComp->bIsHeld = true;
	BatteryCtrl->TickComponent(0.016f, LEVELTICK_All, nullptr);

	TestTrue(TEXT("Battery enters tension mode instead of lifting Stand"), BatteryCtrl->bIsTwoHandedTensionActive);
	TestNull(TEXT("Stand was NOT attached as a child of Battery"), StandActor->GetAttachParentActor());
	TestTrue(TEXT("Stand remained stationary"), StandActor->GetActorLocation().Equals(StandInitialLoc, 0.01f));

	// Pull Battery beyond DetachTensionDistance -> detaches cleanly
	BatteryActor->SetActorLocation(BatteryActor->GetActorLocation() + FVector(0.0f, 0.0f, 25.0f));
	BatteryCtrl->TickComponent(0.016f, LEVELTICK_All, nullptr);
	TestFalse(TEXT("Battery detached from Stand after tension pull"), BatterySock->bIsOccupied);
	TestTrue(TEXT("Stand still did not move"), StandActor->GetActorLocation().Equals(StandInitialLoc, 0.01f));

	PointSnapTestHelpers::DestroyTestWorld(World);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPointSnapDirectionalRoleFallbackTest,
	"PointSnap.Socket.DirectionalRoleFallbackAfterProfileChange",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FPointSnapDirectionalRoleFallbackTest::RunTest(const FString& Parameters)
{
	UWorld* World = PointSnapTestHelpers::CreateTestWorld();
	TestNotNull(TEXT("Test world created"), World);
	if (!World)
	{
		return false;
	}

	USnapSocketProfile* DirectionalProf = PointSnapTestHelpers::CreateTestProfile(TEXT("DirFallbackProf"), true);
	AStaticMeshActor* Actor = PointSnapTestHelpers::SpawnTestPart(World, FVector::ZeroVector, FVector::OneVector, false);

	USnapSocketComponent* Sock = NewObject<USnapSocketComponent>(Actor, TEXT("Sock"));
	Sock->SetupAttachment(Actor->GetRootComponent());
	Sock->SocketProfile = DirectionalProf;
	Sock->SocketRole = ESocketRole::Bidirectional; // stale role from before profile became directional
	Sock->RegisterComponent();

	// Even if SocketRole was reset to Bidirectional after RegisterComponent
	Sock->SocketRole = ESocketRole::Bidirectional;
	TestEqual(TEXT("GetEffectiveRole falls back to Receiver for directional profile"), Sock->GetEffectiveRole(), ESocketRole::Receiver);

	PointSnapTestHelpers::DestroyTestWorld(World);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPointSnapTargetVanishedMidInterpolationTest,
	"PointSnap.Controller.TargetVanishedMidInterpolationRestoresAssembly",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FPointSnapTargetVanishedMidInterpolationTest::RunTest(const FString& Parameters)
{
	UWorld* World = PointSnapTestHelpers::CreateTestWorld();
	TestNotNull(TEXT("Test world created"), World);
	if (!World)
	{
		return false;
	}

	USnapSocketProfile* Prof = PointSnapTestHelpers::CreateTestProfile(TEXT("VanishInterpProf"), false);

	// Sub-assembly: PipeA <-> PipeB
	AStaticMeshActor* PipeA = PointSnapTestHelpers::SpawnTestPart(World, FVector(-100.0f, 0.0f, 100.0f), FVector::OneVector, true);
	USnapSocketComponent* SockA = NewObject<USnapSocketComponent>(PipeA, TEXT("SockA"));
	SockA->SetupAttachment(PipeA->GetRootComponent());
	SockA->SetRelativeLocation(FVector(50.0f, 0.0f, 0.0f));
	SockA->SocketProfile = Prof;
	SockA->RegisterComponent();
	USnapControllerComponent* CtrlA = NewObject<USnapControllerComponent>(PipeA, TEXT("CtrlA"));
	CtrlA->RegisterComponent();

	AStaticMeshActor* PipeB = PointSnapTestHelpers::SpawnTestPart(World, FVector(0.0f, 0.0f, 100.0f), FVector::OneVector, true);
	USnapSocketComponent* SockB_Left = NewObject<USnapSocketComponent>(PipeB, TEXT("SockB_Left"));
	SockB_Left->SetupAttachment(PipeB->GetRootComponent());
	SockB_Left->SetRelativeLocation(FVector(-50.0f, 0.0f, 0.0f));
	SockB_Left->SetRelativeRotation(FRotator(0.0f, 180.0f, 0.0f));
	SockB_Left->SocketProfile = Prof;
	SockB_Left->RegisterComponent();

	USnapSocketComponent* SockB_Right = NewObject<USnapSocketComponent>(PipeB, TEXT("SockB_Right"));
	SockB_Right->SetupAttachment(PipeB->GetRootComponent());
	SockB_Right->SetRelativeLocation(FVector(50.0f, 0.0f, 0.0f));
	SockB_Right->SocketProfile = Prof;
	SockB_Right->RegisterComponent();

	USnapControllerComponent* CtrlB = NewObject<USnapControllerComponent>(PipeB, TEXT("CtrlB"));
	CtrlB->RegisterComponent();

	// Target PipeC
	AStaticMeshActor* PipeC = PointSnapTestHelpers::SpawnTestPart(World, FVector(105.0f, 0.0f, 100.0f), FVector::OneVector, true);
	USnapSocketComponent* SockC = NewObject<USnapSocketComponent>(PipeC, TEXT("SockC"));
	SockC->SetupAttachment(PipeC->GetRootComponent());
	SockC->SetRelativeLocation(FVector(-50.0f, 0.0f, 0.0f));
	SockC->SetRelativeRotation(FRotator(0.0f, 180.0f, 0.0f));
	SockC->SocketProfile = Prof;
	SockC->RegisterComponent();
	USnapControllerComponent* CtrlC = NewObject<USnapControllerComponent>(PipeC, TEXT("CtrlC"));
	CtrlC->RegisterComponent();

	// Connect PipeA <-> PipeB
	SockA->SnapTo(SockB_Left);

	// Hold PipeB (carries PipeA) near PipeC, then drop to start interpolation
	CtrlB->NotifyGrabbed();
	CtrlB->TickComponent(0.016f, LEVELTICK_All, nullptr);
	TestTrue(TEXT("PipeB found PipeC candidate"), CtrlB->bHasCandidate && CtrlB->bCanSnap);
	CtrlB->NotifyDropped();
	TestTrue(TEXT("PipeB started interpolating"), CtrlB->bIsInterpolating);

	// Destroy PipeC mid-interpolation
	PipeC->Destroy();
	CtrlB->TickComponent(0.016f, LEVELTICK_All, nullptr);

	UPrimitiveComponent* PrimA = Cast<UPrimitiveComponent>(PipeA->GetRootComponent());
	UPrimitiveComponent* PrimB = Cast<UPrimitiveComponent>(PipeB->GetRootComponent());
	TestFalse(TEXT("Interpolation stopped when target vanished"), CtrlB->bIsInterpolating);
	TestTrue(TEXT("PipeB restored physics simulation"), PrimB && PrimB->IsSimulatingPhysics());
	TestEqual(TEXT("PipeA restored QueryAndPhysics collision"), PrimA ? PrimA->GetCollisionEnabled() : ECollisionEnabled::NoCollision, ECollisionEnabled::QueryAndPhysics);
	TestTrue(TEXT("PipeA re-welded into PipeB compound body"), PrimA && PrimA->IsWelded());

	PointSnapTestHelpers::DestroyTestWorld(World);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPointSnapMultiPrimitiveRootReWeldsTest,
	"PointSnap.Physics.MultiPrimitiveRootReWeldsChildPrimitives",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FPointSnapMultiPrimitiveRootReWeldsTest::RunTest(const FString& Parameters)
{
	UWorld* World = PointSnapTestHelpers::CreateTestWorld();
	TestNotNull(TEXT("Test world created"), World);
	if (!World) return false;

	AStaticMeshActor* Part = PointSnapTestHelpers::SpawnTestPart(World, FVector(0.0f, 0.0f, 100.0f), FVector::OneVector, true);
	UStaticMeshComponent* RootMesh = Part->GetStaticMeshComponent();

	UStaticMeshComponent* SecondaryMesh = NewObject<UStaticMeshComponent>(Part, TEXT("SecondaryMesh"));
	SecondaryMesh->SetStaticMesh(RootMesh->GetStaticMesh());
	SecondaryMesh->SetMobility(EComponentMobility::Movable);
	SecondaryMesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	SecondaryMesh->SetCollisionProfileName(TEXT("PhysicsActor"));
	SecondaryMesh->SetupAttachment(RootMesh);
	SecondaryMesh->SetRelativeLocation(FVector(40.0f, 0.0f, 0.0f));
	SecondaryMesh->RegisterComponent();

	USnapControllerComponent* Ctrl = NewObject<USnapControllerComponent>(Part, TEXT("Ctrl"));
	Ctrl->RegisterComponent();
	Part->DispatchBeginPlay();

	// Grabbing disables physics/collision and unwelds SecondaryMesh; dropping must re-weld it
	Ctrl->NotifyGrabbed();
	TestFalse(TEXT("SecondaryMesh unwelded while held"), SecondaryMesh->IsWelded());

	Ctrl->NotifyDropped();
	TestTrue(TEXT("RootMesh restored physics simulation"), RootMesh->IsSimulatingPhysics());
	TestTrue(TEXT("SecondaryMesh re-welded to RootMesh on drop"), SecondaryMesh->IsWelded());

	PointSnapTestHelpers::DestroyTestWorld(World);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPointSnapAnchoredStandNeverReparentedTest,
	"PointSnap.Controller.AnchoredStandNeverReparentedInSyncHierarchy",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FPointSnapAnchoredStandNeverReparentedTest::RunTest(const FString& Parameters)
{
	UWorld* World = PointSnapTestHelpers::CreateTestWorld();
	TestNotNull(TEXT("Test world created"), World);
	if (!World) return false;

	USnapSocketProfile* BatteryProfile = PointSnapTestHelpers::CreateTestProfile(TEXT("StandNoReparentProf"), true);

	// Non-grabbable, non-simulating stand with bIsAssemblyBase = false
	AStaticMeshActor* StandActor = PointSnapTestHelpers::SpawnTestPart(World, FVector::ZeroVector, FVector::OneVector, false);
	StandActor->SetMobility(EComponentMobility::Movable);
	USnapSocketComponent* StandSock = NewObject<USnapSocketComponent>(StandActor, TEXT("StandSock"));
	StandSock->SetupAttachment(StandActor->GetRootComponent());
	StandSock->SocketProfile = BatteryProfile;
	StandSock->SocketRole = ESocketRole::Receiver;
	StandSock->RegisterComponent();
	USnapControllerComponent* StandCtrl = NewObject<USnapControllerComponent>(StandActor, TEXT("StandCtrl"));
	StandCtrl->bIsAssemblyBase = false;
	StandCtrl->RegisterComponent();

	// Grabbable battery with bOverride_EnableTensionDisassembly = true, plus a third part attached to battery
	AStaticMeshActor* BatteryActor = PointSnapTestHelpers::SpawnTestPart(World, FVector(0.0f, 0.0f, 100.0f), FVector::OneVector, true);
	USnapTestMockGrabComponent* GrabComp = NewObject<USnapTestMockGrabComponent>(BatteryActor, TEXT("MockGrab"));
	GrabComp->RegisterComponent();
	USnapSocketComponent* BatSock = NewObject<USnapSocketComponent>(BatteryActor, TEXT("BatSock"));
	BatSock->SetupAttachment(BatteryActor->GetRootComponent());
	BatSock->SocketProfile = BatteryProfile;
	BatSock->SocketRole = ESocketRole::Plug;
	BatSock->SetRelativeRotation(FRotator(0.0f, 180.0f, 0.0f));
	BatSock->RegisterComponent();
	USnapControllerTestAccessor* BatCtrl = NewObject<USnapControllerTestAccessor>(BatteryActor, TEXT("BatCtrl"));
	BatCtrl->bOverride_EnableTensionDisassembly = true;
	BatCtrl->bEnableTensionDisassembly = false; // Even if tension is disabled, Stand must not be reparented
	BatCtrl->RegisterComponent();

	StandActor->DispatchBeginPlay();
	BatteryActor->DispatchBeginPlay();

	BatSock->SnapTo(StandSock);
	BatteryActor->AttachToActor(StandActor, FAttachmentTransformRules::KeepWorldTransform);

	// Directly invoke SyncConnectedSubAssemblyHierarchy on BatteryActor
	BatCtrl->SyncConnectedSubAssemblyHierarchy();
	TestNull(TEXT("StandActor was NOT reparented under BatteryActor"), StandActor->GetAttachParentActor());

	PointSnapTestHelpers::DestroyTestWorld(World);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPointSnapIsBaseRelativeToEffectiveRoleTest,
	"PointSnap.Controller.IsBaseRelativeToUsesEffectiveRole",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FPointSnapIsBaseRelativeToEffectiveRoleTest::RunTest(const FString& Parameters)
{
	UWorld* World = PointSnapTestHelpers::CreateTestWorld();
	TestNotNull(TEXT("Test world created"), World);
	if (!World) return false;

	USnapSocketProfile* NonDirProfile = PointSnapTestHelpers::CreateTestProfile(TEXT("NonDirBaseRoleProf"), false);

	AStaticMeshActor* ActorA = PointSnapTestHelpers::SpawnTestPart(World, FVector::ZeroVector, FVector::OneVector, false);
	USnapControllerComponent* CtrlA = NewObject<USnapControllerComponent>(ActorA, TEXT("CtrlA"));
	CtrlA->RegisterComponent();
	USnapSocketComponent* SockA = NewObject<USnapSocketComponent>(ActorA, TEXT("SockA"));
	SockA->SetupAttachment(ActorA->GetRootComponent());
	SockA->SocketProfile = NonDirProfile;
	SockA->RegisterComponent();
	SockA->SocketRole = ESocketRole::Receiver; // stale serialized role

	AStaticMeshActor* ActorB = PointSnapTestHelpers::SpawnTestPart(World, FVector(100.0f, 0.0f, 0.0f), FVector::OneVector, false);
	USnapControllerComponent* CtrlB = NewObject<USnapControllerComponent>(ActorB, TEXT("CtrlB"));
	CtrlB->RegisterComponent();
	USnapSocketComponent* SockB = NewObject<USnapSocketComponent>(ActorB, TEXT("SockB"));
	SockB->SetupAttachment(ActorB->GetRootComponent());
	SockB->SocketProfile = NonDirProfile;
	SockB->RegisterComponent();
	SockB->SocketRole = ESocketRole::Plug; // stale serialized role

	// Neither should claim Base based on stale serialized Receiver/Plug roles when profile is non-directional
	TestFalse(TEXT("ActorA does not falsely claim Base from stale Receiver role"), CtrlA->IsBaseRelativeTo(ActorB));
	TestFalse(TEXT("ActorB does not claim Base"), CtrlB->IsBaseRelativeTo(ActorA));

	PointSnapTestHelpers::DestroyTestWorld(World);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPointSnapGrabbableInterfaceComponentTest,
	"PointSnap.Grab.GrabbableInterfaceOnComponent",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FPointSnapGrabbableInterfaceComponentTest::RunTest(const FString& Parameters)
{
	UWorld* World = PointSnapTestHelpers::CreateTestWorld();
	TestNotNull(TEXT("Test world created"), World);
	if (!World) return false;

	// Create a dummy hand actor with a scene component to verify re-attachment on detach
	AActor* HandActor = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform(FVector(50.0f, 0.0f, 100.0f)));
	USceneComponent* HandRoot = NewObject<USceneComponent>(HandActor, TEXT("HandRoot"));
	HandActor->SetRootComponent(HandRoot);
	HandRoot->RegisterComponent();

	USnapSocketProfile* TestProfile = PointSnapTestHelpers::CreateTestProfile(TEXT("GrabInterfaceTestProf"), true);

	// Stationary stand without grab provider
	AStaticMeshActor* StandActor = PointSnapTestHelpers::SpawnTestPart(World, FVector::ZeroVector, FVector::OneVector, false);
	USnapControllerComponent* StandCtrl = NewObject<USnapControllerComponent>(StandActor, TEXT("StandCtrl"));
	StandCtrl->RegisterComponent();
	USnapSocketComponent* StandSock = NewObject<USnapSocketComponent>(StandActor, TEXT("StandSock"));
	StandSock->SetupAttachment(StandActor->GetRootComponent());
	StandSock->SocketProfile = TestProfile;
	StandSock->SocketRole = ESocketRole::Receiver;
	StandSock->RegisterComponent();

	// Part with formal ISnapGrabbableInterface component
	AStaticMeshActor* PartActor = PointSnapTestHelpers::SpawnTestPart(World, FVector(0.0f, 0.0f, 100.0f), FVector::OneVector, true);
	USnapTestInterfaceGrabComponent* GrabComp = NewObject<USnapTestInterfaceGrabComponent>(PartActor, TEXT("InterfaceGrab"));
	GrabComp->GrabbingHand = FName(TEXT("Right"));
	GrabComp->AttachTarget = HandRoot;
	GrabComp->RegisterComponent();
	USnapSocketComponent* PartSock = NewObject<USnapSocketComponent>(PartActor, TEXT("PartSock"));
	PartSock->SetupAttachment(PartActor->GetRootComponent());
	PartSock->SocketProfile = TestProfile;
	PartSock->SocketRole = ESocketRole::Plug;
	PartSock->RegisterComponent();
	USnapControllerComponent* PartCtrl = NewObject<USnapControllerComponent>(PartActor, TEXT("PartCtrl"));
	PartCtrl->RegisterComponent();

	StandActor->DispatchBeginPlay();
	PartActor->DispatchBeginPlay();

	// Snap part flush to stand so distance is 0 cm (below tension detach threshold)
	PartActor->SetActorTransform(PartSock->CalculateDockingActorTransform(StandSock));
	PartSock->SnapTo(StandSock);
	PartActor->AttachToActor(StandActor, FAttachmentTransformRules::KeepWorldTransform);
	TestTrue(TEXT("Part socket is snapped to stand socket"), PartSock->bIsOccupied);

	// Grab via ISnapGrabbableInterface
	GrabComp->bGrabbed = true;
	PartCtrl->TickComponent(0.016f, ELevelTick::LEVELTICK_All, nullptr);

	TestTrue(TEXT("Controller detects grab via ISnapGrabbableInterface component"), PartCtrl->bIsHeld);
	TestEqual(TEXT("Controller detects hand name via ISnapGrabbableInterface"), PartCtrl->HoldingHandSource, FName(TEXT("Right")));
	TestTrue(TEXT("Non-grabbable stand is recognized as anchored base relative to interface-grabbable part"), PartCtrl->HasAnchoredBasePartInAssembly());
	TestTrue(TEXT("Two-handed/base tension mode activates when grabbing part attached to anchored stand"), PartCtrl->bIsTwoHandedTensionActive);

	// Detach while still held: should re-attach to HandRoot from GetSnapGrabAttachComponent()
	PartCtrl->DetachFromSocket(PartSock);
	TestEqual(TEXT("Detached part re-attaches to GetSnapGrabAttachComponent()"), PartActor->GetRootComponent()->GetAttachParent(), HandRoot);

	// Release grab
	GrabComp->bGrabbed = false;
	PartCtrl->TickComponent(0.016f, ELevelTick::LEVELTICK_All, nullptr);
	TestFalse(TEXT("Controller detects release via ISnapGrabbableInterface component"), PartCtrl->bIsHeld);

	PointSnapTestHelpers::DestroyTestWorld(World);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPointSnapGrabbableInterfaceActorTest,
	"PointSnap.Grab.GrabbableInterfaceOnActor",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FPointSnapGrabbableInterfaceActorTest::RunTest(const FString& Parameters)
{
	UWorld* World = PointSnapTestHelpers::CreateTestWorld();
	TestNotNull(TEXT("Test world created"), World);
	if (!World) return false;

	ASnapTestGrabbableActor* PartActor = World->SpawnActor<ASnapTestGrabbableActor>(ASnapTestGrabbableActor::StaticClass(), FTransform::Identity);
	PartActor->GrabbingHand = FName(TEXT("Mouse"));
	USnapControllerComponent* PartCtrl = NewObject<USnapControllerComponent>(PartActor, TEXT("PartCtrl"));
	PartCtrl->RegisterComponent();
	PartActor->DispatchBeginPlay();

	TestFalse(TEXT("Initially not held"), PartCtrl->bIsHeld);

	PartActor->bGrabbed = true;
	PartCtrl->TickComponent(0.016f, ELevelTick::LEVELTICK_All, nullptr);
	TestTrue(TEXT("Controller detects grab directly on Actor implementing ISnapGrabbableInterface"), PartCtrl->bIsHeld);
	TestEqual(TEXT("Controller detects custom input source name (Mouse)"), PartCtrl->HoldingHandSource, FName(TEXT("Mouse")));

	PartActor->bGrabbed = false;
	PartCtrl->TickComponent(0.016f, ELevelTick::LEVELTICK_All, nullptr);
	TestFalse(TEXT("Controller detects release directly on Actor"), PartCtrl->bIsHeld);

	PointSnapTestHelpers::DestroyTestWorld(World);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPointSnapSettingsAndMatrixCoverageTest,
	"PointSnap.Data.SettingsAndMatrixCoverage",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FPointSnapSettingsAndMatrixCoverageTest::RunTest(const FString& Parameters)
{
	UPointSnapSettings* Settings = GetMutableDefault<UPointSnapSettings>();
	TestNotNull(TEXT("Settings CDO exists"), Settings);
	if (!Settings) return false;

	// Save original settings state to restore cleanly at end
	const TSoftObjectPtr<USnapSocketProfile> SavedDefaultProfile = Settings->DefaultSocketProfile;
	const TSoftObjectPtr<USnapInteractionMatrix> SavedDefaultMatrix = Settings->DefaultInteractionMatrix;
	const TArray<TSoftObjectPtr<USnapSocketProfile>> SavedRegistered = Settings->RegisteredProfiles;
	const TArray<FSnapPairInteractionRule> SavedInline = Settings->InlineRules;

	USnapSocketProfile* ProfA = PointSnapTestHelpers::CreateTestProfile(TEXT("CovSettingsProfA"), false);
	USnapSocketProfile* ProfB = PointSnapTestHelpers::CreateTestProfile(TEXT("CovSettingsProfB"), false);

	// 1. ResolveEffectiveProfile: explicit, default, and null fallback
	TestEqual(TEXT("Resolve explicit profile"), Settings->ResolveEffectiveProfile(ProfA), const_cast<const USnapSocketProfile*>(ProfA));
	Settings->DefaultSocketProfile = nullptr;
	TestNull(TEXT("Resolve null when DefaultSocketProfile is null"), Settings->ResolveEffectiveProfile(nullptr));
	TestNull(TEXT("FindInteractionRule returns null when profiles cannot resolve"), Settings->FindInteractionRule(nullptr, nullptr));
	TestFalse(TEXT("AreProfilesCompatible returns false when profiles cannot resolve"), Settings->AreProfilesCompatible(nullptr, nullptr));

	// 2. Same profile vs different profile without rules
	Settings->DefaultInteractionMatrix = nullptr;
	Settings->InlineRules.Empty();
	TestTrue(TEXT("Same profile compatible by default"), Settings->AreProfilesCompatible(ProfA, ProfA));
	TestFalse(TEXT("Different profiles incompatible by default"), Settings->AreProfilesCompatible(ProfA, ProfB));

	// 3. RegisterProfile, GetOrCreateRuleMutable, SyncProfilesFromRulesAndAssets on Settings
	Settings->RegisterProfile(ProfA);
	FSnapPairInteractionRule& InlineRule = Settings->GetOrCreateRuleMutable(ProfA, ProfB);
	InlineRule.bCanConnect = true;
	TestTrue(TEXT("Inline rule enables compatibility"), Settings->AreProfilesCompatible(ProfA, ProfB));

	// 4. USnapInteractionMatrix methods
	USnapInteractionMatrix* Matrix = NewObject<USnapInteractionMatrix>(GetTransientPackage(), TEXT("CovMatrix"));
	Matrix->RegisterProfile(ProfA);
	FSnapPairInteractionRule& MatrixRule = Matrix->GetOrCreateRuleMutable(ProfA, ProfB);
	MatrixRule.bCanConnect = false;
	Matrix->SyncProfilesFromRulesAndAssets();
	TestFalse(TEXT("Matrix CanInteract false on nullptr"), Matrix->CanInteract(nullptr, ProfA));
	TestFalse(TEXT("Matrix CanInteract false on nullptr B"), Matrix->CanInteract(ProfA, nullptr));
	TestTrue(TEXT("Matrix CanInteract true on same profile without disabling rule"), Matrix->CanInteract(ProfA, ProfA));
	TestFalse(TEXT("Matrix rule disables ProfA-ProfB"), Matrix->CanInteract(ProfA, ProfB));

	// 5. Settings SyncProfilesFromRulesAndAssets with DefaultSocketProfile & DefaultInteractionMatrix
	Settings->DefaultSocketProfile = ProfA;
	Settings->DefaultInteractionMatrix = Matrix;
	Settings->SyncProfilesFromRulesAndAssets();
	TestFalse(TEXT("Matrix overrides inline rule"), Settings->AreProfilesCompatible(ProfA, ProfB));

	// Restore original settings
	Settings->DefaultSocketProfile = SavedDefaultProfile;
	Settings->DefaultInteractionMatrix = SavedDefaultMatrix;
	Settings->RegisteredProfiles = SavedRegistered;
	Settings->InlineRules = SavedInline;
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPointSnapFunctionLibraryEdgeCasesTest,
	"PointSnap.FunctionLibrary.EdgeCasesAndSocketOnlyParts",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FPointSnapFunctionLibraryEdgeCasesTest::RunTest(const FString& Parameters)
{
	UWorld* World = PointSnapTestHelpers::CreateTestWorld();
	TestNotNull(TEXT("Test world created"), World);
	if (!World) return false;

	// Null guards
	TestTrue(TEXT("CalculateDockingTransform null returns Identity"),
		UPointSnapFunctionLibrary::CalculateDockingTransform(nullptr, nullptr).Equals(FTransform::Identity));
	TestFalse(TEXT("AreSocketsCompatibleAndFacing null returns false"),
		UPointSnapFunctionLibrary::AreSocketsCompatibleAndFacing(nullptr, nullptr));
	TestEqual(TEXT("GetAllConnectedAssemblyParts null returns empty"),
		UPointSnapFunctionLibrary::GetAllConnectedAssemblyParts(nullptr).Num(), 0);
	TestNull(TEXT("GetAssemblyController null returns null"),
		UPointSnapFunctionLibrary::GetAssemblyController(nullptr));
	TestNull(TEXT("GetConnectedPartAtPort null returns null"),
		UPointSnapFunctionLibrary::GetConnectedPartAtPort(nullptr, NAME_None));
	TestEqual(TEXT("GetConnectionDegree null returns 0"),
		UPointSnapFunctionLibrary::GetConnectionDegree(nullptr), 0);
	FSnapPartPositionInfo PosInfo;
	TestFalse(TEXT("GetMyAssemblyPosition null returns false"),
		UPointSnapFunctionLibrary::GetMyAssemblyPosition(nullptr, PosInfo));
	TestNull(TEXT("GetAssemblyRoot null returns null"),
		UPointSnapFunctionLibrary::GetAssemblyRoot(nullptr));
	FSnapAssemblyTree Tree;
	TestFalse(TEXT("GetAssemblyTree null returns false"),
		UPointSnapFunctionLibrary::GetAssemblyTree(nullptr, Tree));
	TArray<AActor*> Path;
	TestFalse(TEXT("FindPathBetween null returns false"),
		UPointSnapFunctionLibrary::FindPathBetween(nullptr, nullptr, Path));

	USnapSocketProfile* Prof = PointSnapTestHelpers::CreateTestProfile(TEXT("FuncLibCovProf"), false);

	// 1. Socket-only pair (NO USnapControllerComponent anywhere)
	AStaticMeshActor* SocketOnlyA = PointSnapTestHelpers::SpawnTestPart(World, FVector::ZeroVector, FVector::OneVector, false);
	USnapSocketComponent* SockOnlyA = NewObject<USnapSocketComponent>(SocketOnlyA, TEXT("PortA"));
	SockOnlyA->SetupAttachment(SocketOnlyA->GetRootComponent());
	SockOnlyA->SocketProfile = Prof;
	SockOnlyA->RegisterComponent();

	AStaticMeshActor* SocketOnlyB = PointSnapTestHelpers::SpawnTestPart(World, FVector(50.0f, 0.0f, 0.0f), FVector::OneVector, false);
	USnapSocketComponent* SockOnlyB = NewObject<USnapSocketComponent>(SocketOnlyB, TEXT("PortB"));
	SockOnlyB->SetupAttachment(SocketOnlyB->GetRootComponent());
	SockOnlyB->SocketProfile = Prof;
	SockOnlyB->SetRelativeRotation(FRotator(0.0f, 180.0f, 0.0f));
	SockOnlyB->RegisterComponent();

	// Isolated checks
	TestFalse(TEXT("Isolated socket-only GetMyAssemblyPosition returns false"),
		UPointSnapFunctionLibrary::GetMyAssemblyPosition(SocketOnlyA, PosInfo));
	TestNull(TEXT("GetConnectedPartAtPort NAME_None returns null"),
		UPointSnapFunctionLibrary::GetConnectedPartAtPort(SocketOnlyA, NAME_None));
	TestNull(TEXT("GetConnectedPartAtPort unoccupied returns null"),
		UPointSnapFunctionLibrary::GetConnectedPartAtPort(SocketOnlyA, TEXT("PortA")));
	TestTrue(TEXT("FindPathBetween same actor returns 1-element path"),
		UPointSnapFunctionLibrary::FindPathBetween(SocketOnlyA, SocketOnlyA, Path) && Path.Num() == 1);

	// Compatibility, facing, and docking transform
	TestTrue(TEXT("Sockets compatible and facing"),
		UPointSnapFunctionLibrary::AreSocketsCompatibleAndFacing(SockOnlyA, SockOnlyB));
	FTransform DockXform = UPointSnapFunctionLibrary::CalculateDockingTransform(SockOnlyB, SockOnlyA);
	TestTrue(TEXT("CalculateDockingTransform produces finite location"), !DockXform.GetLocation().ContainsNaN());

	// Snap socket-only pair (still no controllers)
	SockOnlyB->SnapTo(SockOnlyA);
	TestEqual(TEXT("GetConnectionDegree is 1"), UPointSnapFunctionLibrary::GetConnectionDegree(SocketOnlyA), 1);
	TestEqual(TEXT("GetConnectedPartAtPort returns partner"),
		UPointSnapFunctionLibrary::GetConnectedPartAtPort(SocketOnlyA, TEXT("PortA")), static_cast<AActor*>(SocketOnlyB));
	TestEqual(TEXT("GetAssemblyRoot without controllers returns self"),
		UPointSnapFunctionLibrary::GetAssemblyRoot(SocketOnlyA), static_cast<AActor*>(SocketOnlyA));
	TestFalse(TEXT("GetAssemblyTree without controllers returns false"),
		UPointSnapFunctionLibrary::GetAssemblyTree(SocketOnlyA, Tree));
	TestFalse(TEXT("GetMyAssemblyPosition without controllers returns false"),
		UPointSnapFunctionLibrary::GetMyAssemblyPosition(SocketOnlyA, PosInfo));

	// 2. Attach a 3rd actor WITH USnapControllerComponent (bEnableAssemblyTracking = false, then true)
	USnapSocketComponent* SockOnlyB2 = NewObject<USnapSocketComponent>(SocketOnlyB, TEXT("PortB2"));
	SockOnlyB2->SetupAttachment(SocketOnlyB->GetRootComponent());
	SockOnlyB2->SocketProfile = Prof;
	SockOnlyB2->SetRelativeLocation(FVector(0.0f, 50.0f, 0.0f));
	SockOnlyB2->RegisterComponent();

	AStaticMeshActor* ControlledC = PointSnapTestHelpers::SpawnTestPart(World, FVector(50.0f, 100.0f, 0.0f), FVector::OneVector, true);
	USnapSocketComponent* SockC = NewObject<USnapSocketComponent>(ControlledC, TEXT("PortC"));
	SockC->SetupAttachment(ControlledC->GetRootComponent());
	SockC->SocketProfile = Prof;
	SockC->SetRelativeRotation(FRotator(0.0f, 180.0f, 0.0f));
	SockC->RegisterComponent();
	USnapControllerComponent* CtrlC = NewObject<USnapControllerComponent>(ControlledC, TEXT("CtrlC"));
	CtrlC->bEnableAssemblyTracking = false;
	CtrlC->RegisterComponent();
	ControlledC->DispatchBeginPlay();

	SockC->SnapTo(SockOnlyB2);
	ControlledC->AttachToActor(SocketOnlyB, FAttachmentTransformRules::KeepWorldTransform);
	SocketOnlyB->AttachToActor(SocketOnlyA, FAttachmentTransformRules::KeepWorldTransform);

	// Fallback when no controller has bEnableAssemblyTracking
	TestEqual(TEXT("GetAssemblyController fallback returns own controller"),
		UPointSnapFunctionLibrary::GetAssemblyController(ControlledC), CtrlC);

	// Enable tracking -> GetAssemblyController finds it from any socket-only part
	CtrlC->bEnableAssemblyTracking = true;
	TestEqual(TEXT("GetAssemblyController finds tracking controller from socket-only part"),
		UPointSnapFunctionLibrary::GetAssemblyController(SocketOnlyA), CtrlC);

	// GetMyAssemblyPosition for socket-only part connected to assembly with controller (covers root & non-root)
	TestTrue(TEXT("GetMyAssemblyPosition succeeds for socket-only root"),
		UPointSnapFunctionLibrary::GetMyAssemblyPosition(SocketOnlyA, PosInfo));
	TestTrue(TEXT("GetMyAssemblyPosition succeeds for socket-only middle part"),
		UPointSnapFunctionLibrary::GetMyAssemblyPosition(SocketOnlyB, PosInfo));

	// GetAssemblyTree when root (SocketOnlyA) has NO controller -> fallback finds CtrlC
	TestTrue(TEXT("GetAssemblyTree succeeds via fallback controller scan"),
		UPointSnapFunctionLibrary::GetAssemblyTree(SocketOnlyA, Tree));
	TestEqual(TEXT("Assembly tree has 3 nodes"), Tree.Nodes.Num(), 3);

	PointSnapTestHelpers::DestroyTestWorld(World);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPointSnapSocketGettersAndFeedbackTest,
	"PointSnap.Socket.ProfileGettersAndFeedback",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FPointSnapSocketGettersAndFeedbackTest::RunTest(const FString& Parameters)
{
	UWorld* World = PointSnapTestHelpers::CreateTestWorld();
	TestNotNull(TEXT("Test world created"), World);
	if (!World) return false;

	UPointSnapSettings* Settings = GetMutableDefault<UPointSnapSettings>();
	const TSoftObjectPtr<USnapSocketProfile> SavedDefaultProfile = Settings->DefaultSocketProfile;

	// Spawn a PlayerController so PlayHapticFeedback exercises Left / Right / AnyHand
	APlayerController* PC = World->SpawnActor<APlayerController>(APlayerController::StaticClass(), FTransform::Identity);
	TestNotNull(TEXT("PlayerController spawned"), PC);

	AStaticMeshActor* ActorA = PointSnapTestHelpers::SpawnTestPart(World, FVector::ZeroVector, FVector::OneVector, false);
	USnapControllerComponent* CtrlA = NewObject<USnapControllerComponent>(ActorA, TEXT("CtrlA"));
	CtrlA->RegisterComponent();
	USnapSocketComponent* SockA = NewObject<USnapSocketComponent>(ActorA, TEXT("SockA"));
	SockA->SetupAttachment(ActorA->GetRootComponent());
	SockA->RegisterComponent();

	// 1. Test all fallback defaults when both SocketProfile and DefaultSocketProfile are null
	Settings->DefaultSocketProfile = nullptr;
	SockA->SocketProfile = nullptr;
	TestEqual(TEXT("Default SnapRadius"), SockA->GetSnapRadius(), 10.0f);
	TestEqual(TEXT("Default SearchRadius"), SockA->GetSearchRadius(), 20.0f);
	TestEqual(TEXT("Default AngleToleranceDegrees"), SockA->GetAngleToleranceDegrees(), 45.0f);
	TestEqual(TEXT("Default RollMode"), SockA->GetRollMode(), ESocketRollMode::Fixed);
	TestEqual(TEXT("Default RollSnapSteps"), SockA->GetRollSnapSteps(), 4);
	TestEqual(TEXT("Default GhostMode"), SockA->GetGhostMode(), ESnapGhostMode::Cylinder);
	TestEqual(TEXT("Default ConnectorCylinderRadius"), SockA->GetConnectorCylinderRadius(), 2.0f);
	TestEqual(TEXT("Default ConnectorCylinderLength"), SockA->GetConnectorCylinderLength(), 4.0f);
	TestNull(TEXT("Default GhostMaterial"), SockA->GetGhostMaterial());
	TestNull(TEXT("Default ReadyToSnapMaterial"), SockA->GetReadyToSnapMaterial());
	TestEqual(TEXT("Default GhostScale"), SockA->GetGhostScale(), 1.0f);
	TestFalse(TEXT("IsFacing(nullptr) returns false"), SockA->IsFacing(nullptr));
	TestTrue(TEXT("CalculateDockingActorTransform(nullptr) returns Identity"),
		SockA->CalculateDockingActorTransform(nullptr).Equals(FTransform::Identity));

	// 2. Test with configured profile + SyncWithProfile role transitions
	USnapSocketProfile* DirProf = PointSnapTestHelpers::CreateTestProfile(TEXT("SocketGetterDirProf"), true, 12.0f, 30.0f, ESocketRollMode::Stepped, 6);
	DirProf->AngleToleranceDegrees = 35.0f;
	DirProf->ConnectorCylinderRadius = 3.5f;
	DirProf->ConnectorCylinderLength = 7.0f;
	DirProf->GhostScale = 1.25f;
	USoundWave* DummySnapSound = NewObject<USoundWave>(GetTransientPackage(), TEXT("DummySnapSound"));
	USoundWave* DummyDetachSound = NewObject<USoundWave>(GetTransientPackage(), TEXT("DummyDetachSound"));
	UHapticFeedbackEffect_Curve* DummyHaptic = NewObject<UHapticFeedbackEffect_Curve>(GetTransientPackage(), TEXT("DummyHaptic"));
	DirProf->DefaultSnapSound = DummySnapSound;
	DirProf->DefaultDetachSound = DummyDetachSound;
	DirProf->DefaultSnapHaptic = DummyHaptic;
	DirProf->DefaultDetachHaptic = DummyHaptic;

	SockA->SocketProfile = DirProf;
	SockA->SocketRole = ESocketRole::Bidirectional;
	SockA->SyncWithProfile();
	TestEqual(TEXT("Directional SyncWithProfile converts Bidirectional to Receiver"), SockA->SocketRole, ESocketRole::Receiver);
	TestEqual(TEXT("Profile SnapRadius"), SockA->GetSnapRadius(), 12.0f);
	TestEqual(TEXT("Profile SearchRadius"), SockA->GetSearchRadius(), 30.0f);
	TestEqual(TEXT("Profile AngleToleranceDegrees"), SockA->GetAngleToleranceDegrees(), 35.0f);
	TestEqual(TEXT("Profile RollMode"), SockA->GetRollMode(), ESocketRollMode::Stepped);
	TestEqual(TEXT("Profile RollSnapSteps"), SockA->GetRollSnapSteps(), 6);
	TestEqual(TEXT("Profile ConnectorCylinderRadius"), SockA->GetConnectorCylinderRadius(), 3.5f);
	TestEqual(TEXT("Profile ConnectorCylinderLength"), SockA->GetConnectorCylinderLength(), 7.0f);
	TestEqual(TEXT("Profile GhostScale"), SockA->GetGhostScale(), 1.25f);

	// 3. Test CalculateDockingActorTransform when Held=Fixed and Target=Stepped
	USnapSocketProfile* FixedProf = PointSnapTestHelpers::CreateTestProfile(TEXT("SocketGetterFixedProf"), true, 12.0f, 30.0f, ESocketRollMode::Fixed, 4);
	AStaticMeshActor* ActorB = PointSnapTestHelpers::SpawnTestPart(World, FVector(50.0f, 0.0f, 0.0f), FVector::OneVector, false);
	USnapSocketComponent* SockB = NewObject<USnapSocketComponent>(ActorB, TEXT("SockB"));
	SockB->SetupAttachment(ActorB->GetRootComponent());
	SockB->SocketProfile = FixedProf;
	SockB->SocketRole = ESocketRole::Plug;
	SockB->SetRelativeRotation(FRotator(0.0f, 180.0f, 30.0f));
	SockB->RegisterComponent();
	FTransform SteppedDock = SockB->CalculateDockingActorTransform(SockA);
	TestTrue(TEXT("Stepped target docking transform is valid"), !SteppedDock.GetLocation().ContainsNaN());

	// 4. Test Sound & Haptic feedback across AnyHand, Left, Right
	CtrlA->bIsHeld = false;
	SockA->PlaySnapCompletedFeedback(SockB); // AnyHand
	SockA->PlaySnapDetachedFeedback(SockB);  // AnyHand

	CtrlA->bIsHeld = true;
	CtrlA->HoldingHandSource = FName(TEXT("Left"));
	SockA->PlaySnapCompletedFeedback(SockB); // Left

	CtrlA->HoldingHandSource = FName(TEXT("Right"));
	SockA->PlaySnapDetachedFeedback(SockB);  // Right

	// 5. Non-directional SyncWithProfile resets role to Bidirectional
	USnapSocketProfile* NonDirProf = PointSnapTestHelpers::CreateTestProfile(TEXT("SocketGetterNonDirProf"), false);
	SockA->SocketProfile = NonDirProf;
	SockA->SyncWithProfile();
	TestEqual(TEXT("Non-directional SyncWithProfile resets role to Bidirectional"), SockA->SocketRole, ESocketRole::Bidirectional);

	Settings->DefaultSocketProfile = SavedDefaultProfile;
	PointSnapTestHelpers::DestroyTestWorld(World);
	return true;
}

#if WITH_EDITOR
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPointSnapEditorGizmosAndPropertyEditTest,
	"PointSnap.Editor.GizmosAndPropertyEdit",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FPointSnapEditorGizmosAndPropertyEditTest::RunTest(const FString& Parameters)
{
	UWorld* EditorWorld = UWorld::CreateWorld(EWorldType::Editor, false, FName(TEXT("PointSnapGizmoEditorWorld")));
	TestNotNull(TEXT("Editor world created"), EditorWorld);
	if (!EditorWorld) return false;

	USnapSocketProfile* SteppedProf = PointSnapTestHelpers::CreateTestProfile(TEXT("EditorGizmoSteppedProf"), true, 12.0f, 25.0f, ESocketRollMode::Stepped, 4);
	SteppedProf->GhostMode = ESnapGhostMode::Cylinder;
	SteppedProf->ConnectorCylinderRadius = 3.0f;
	SteppedProf->ConnectorCylinderLength = 6.0f;

	AStaticMeshActor* Actor = EditorWorld->SpawnActor<AStaticMeshActor>(AStaticMeshActor::StaticClass(), FTransform::Identity);
	USnapSocketComponent* Sock = NewObject<USnapSocketComponent>(Actor, TEXT("GizmoSock"));
	Sock->SetupAttachment(Actor->GetRootComponent());
	Sock->SocketProfile = SteppedProf;
	Sock->bDrawArrow = true;
	Sock->bShowGhost = true;
	Sock->bDrawSearchRadius = true;
	Sock->bDrawSnapRadius = true;
	Sock->bDrawAngleToleranceCone = true;
	Sock->RegisterComponent();

	// TickComponent in Editor world triggers DrawEditorGizmos (spheres, cone, stepped roll marks)
	Sock->TickComponent(0.016f, ELevelTick::LEVELTICK_All, nullptr);

	// PostEditChangeProperty for SocketProfile
	FProperty* ProfileProp = FindFProperty<FProperty>(USnapSocketComponent::StaticClass(), GET_MEMBER_NAME_CHECKED(USnapSocketComponent, SocketProfile));
	if (ProfileProp)
	{
		FPropertyChangedEvent ProfileEvent(ProfileProp);
		Sock->PostEditChangeProperty(ProfileEvent);
	}

	// PostEditChangeProperty for SocketRole: Bidirectional on directional profile clamps to Receiver
	Sock->SocketRole = ESocketRole::Bidirectional;
	FProperty* RoleProp = FindFProperty<FProperty>(USnapSocketComponent::StaticClass(), GET_MEMBER_NAME_CHECKED(USnapSocketComponent, SocketRole));
	if (RoleProp)
	{
		FPropertyChangedEvent RoleEvent(RoleProp);
		Sock->PostEditChangeProperty(RoleEvent);
	}
	TestEqual(TEXT("PostEditChangeProperty clamps Bidirectional to Receiver"), Sock->SocketRole, ESocketRole::Receiver);

	// Destroy component to exercise OnComponentDestroyed cleanup
	Sock->DestroyComponent();

	EditorWorld->DestroyWorld(false);
	return true;
}
#endif // WITH_EDITOR

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPointSnapControllerOverridesRootPromotionAndEndPlayTest,
	"PointSnap.Controller.OverridesRootPromotionAndEndPlay",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FPointSnapControllerOverridesRootPromotionAndEndPlayTest::RunTest(const FString& Parameters)
{
	UWorld* World = PointSnapTestHelpers::CreateTestWorld();
	TestNotNull(TEXT("Test world created"), World);
	if (!World) return false;

	// 1. Root promotion in BeginPlay: plain USceneComponent root with simulating UStaticMeshComponent child
	AActor* PromoActor = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform(FVector(0.0f, 0.0f, 100.0f)));
	USceneComponent* SceneRoot = NewObject<USceneComponent>(PromoActor, TEXT("DefaultSceneRoot"));
	PromoActor->SetRootComponent(SceneRoot);
	SceneRoot->RegisterComponent();
	SceneRoot->SetWorldLocation(FVector(0.0f, 0.0f, 100.0f));

	UStaticMeshComponent* ChildMesh = NewObject<UStaticMeshComponent>(PromoActor, TEXT("ChildMesh"));
	ChildMesh->SetupAttachment(SceneRoot);
	if (UStaticMesh* CubeMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")))
	{
		ChildMesh->SetStaticMesh(CubeMesh);
	}
	ChildMesh->SetMobility(EComponentMobility::Movable);
	ChildMesh->SetSimulatePhysics(true);
	ChildMesh->RegisterComponent();

	USnapSocketProfile* Prof = PointSnapTestHelpers::CreateTestProfile(TEXT("CtrlCovProf"), false, 15.0f, 40.0f);
	USnapSocketComponent* PromoSock = NewObject<USnapSocketComponent>(PromoActor, TEXT("PromoSock"));
	PromoSock->SetupAttachment(SceneRoot);
	PromoSock->SocketProfile = Prof;
	PromoSock->RegisterComponent();

	USnapControllerTestAccessor* Ctrl = NewObject<USnapControllerTestAccessor>(PromoActor, TEXT("PromoCtrl"));
	Ctrl->RegisterComponent();
	PromoActor->DispatchBeginPlay();

	TestEqual(TEXT("BeginPlay promoted ChildMesh to RootComponent"), PromoActor->GetRootComponent(), static_cast<USceneComponent*>(ChildMesh));
	TestEqual(TEXT("Child socket re-attached to promoted root"), PromoSock->GetAttachParent(), static_cast<USceneComponent*>(ChildMesh));

	// 2. All bOverride_* getters
	Ctrl->bOverride_SnapDuration = true;
	Ctrl->SnapDuration = 0.25f;
	TestEqual(TEXT("Override SnapDuration"), Ctrl->GetEffectiveSnapDuration(), 0.25f);

	Ctrl->bOverride_ShowGhostPreview = true;
	Ctrl->bShowGhostPreview = false;
	TestFalse(TEXT("Override ShowGhostPreview"), Ctrl->GetEffectiveShowGhostPreview());

	Ctrl->bOverride_GrabAttachedPartPicksUpAssembly = true;
	Ctrl->bGrabAttachedPartPicksUpAssembly = false;
	TestFalse(TEXT("Override GrabAttachedPartPicksUpAssembly"), Ctrl->GetEffectiveGrabAttachedPartPicksUpAssembly());

	Ctrl->bOverride_EnableTensionDisassembly = true;
	Ctrl->bEnableTensionDisassembly = false;
	TestFalse(TEXT("Override EnableTensionDisassembly"), Ctrl->GetEffectiveEnableTensionDisassembly());

	Ctrl->bOverride_PreserveInitialPhysicsState = true;
	Ctrl->bPreserveInitialPhysicsState = false;
	TestFalse(TEXT("Override PreserveInitialPhysicsState"), Ctrl->GetEffectivePreserveInitialPhysicsState());

	TestTrue(TEXT("DetachTensionDistance positive"), Ctrl->GetEffectiveDetachTensionDistance() > 0.0f);
	Ctrl->GetEffectiveShowAllAvailableGhosts();
	TestTrue(TEXT("MaxVisibleGhosts positive"), Ctrl->GetEffectiveMaxVisibleGhosts() > 0);
	TestTrue(TEXT("GhostPreviewMaxDistance positive"), Ctrl->GetEffectiveGhostPreviewMaxDistance() > 0.0f);

	// 3. ScanForBestCandidate (none found when not held / alone, then found when held near target)
	USnapSocketComponent* OutHeld = nullptr;
	USnapSocketComponent* OutTarget = nullptr;
	FTransform OutXform;
	TestFalse(TEXT("ScanForBestCandidate false when alone"), Ctrl->ScanForBestCandidate(OutHeld, OutTarget, OutXform));

	AStaticMeshActor* TargetActor = PointSnapTestHelpers::SpawnTestPart(World, FVector(20.0f, 0.0f, 100.0f), FVector::OneVector, false);
	USnapSocketComponent* TargetSock = NewObject<USnapSocketComponent>(TargetActor, TEXT("TargetSock"));
	TargetSock->SetupAttachment(TargetActor->GetRootComponent());
	TargetSock->SocketProfile = Prof;
	TargetSock->SetRelativeRotation(FRotator(0.0f, 180.0f, 0.0f));
	TargetSock->RegisterComponent();
	USnapControllerTestAccessor* TargetCtrl = NewObject<USnapControllerTestAccessor>(TargetActor, TEXT("TargetCtrl"));
	TargetCtrl->RegisterComponent();
	TargetActor->DispatchBeginPlay();

	Ctrl->bOverride_ShowGhostPreview = false;
	Ctrl->NotifyGrabbed();
	TestTrue(TEXT("ScanForBestCandidate true near target"), Ctrl->ScanForBestCandidate(OutHeld, OutTarget, OutXform));
	TestEqual(TEXT("ScanForBestCandidate picked TargetSock"), OutTarget, TargetSock);

	// 4. HasMotionPriorityOver: nullptr, both moving with diff > hysteresis, and within hysteresis
	TestTrue(TEXT("HasMotionPriorityOver(nullptr) is true"), Ctrl->HasMotionPriorityOver(nullptr));
	Ctrl->SetSmoothedMovementSpeed(50.0f);
	TargetCtrl->SetSmoothedMovementSpeed(20.0f);
	TestTrue(TEXT("Faster controller wins motion priority"), Ctrl->HasMotionPriorityOver(TargetCtrl));
	TestFalse(TEXT("Slower controller loses motion priority"), TargetCtrl->HasMotionPriorityOver(Ctrl));

	// Within hysteresis: deterministic tie-break
	TargetCtrl->SetSmoothedMovementSpeed(49.0f);
	Ctrl->HasMotionPriorityOver(TargetCtrl);

	// 5. Spawn a ghost via UpdateCandidateTracking and test EndPlay cleanup while snapped
	Ctrl->UpdateCandidateTracking();
	PromoSock->SnapTo(TargetSock);
	Ctrl->bIsSnapped = true;
	Ctrl->EndPlay(EEndPlayReason::Destroyed);
	TestFalse(TEXT("EndPlay detached socket"), PromoSock->bIsOccupied);

	PointSnapTestHelpers::DestroyTestWorld(World);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPointSnapTwoHandedHandoffAnchoredReleaseAndDualGhostTest,
	"PointSnap.Controller.TwoHandedHandoffAnchoredReleaseAndDualGhost",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FPointSnapTwoHandedHandoffAnchoredReleaseAndDualGhostTest::RunTest(const FString& Parameters)
{
	UWorld* World = PointSnapTestHelpers::CreateTestWorld();
	TestNotNull(TEXT("Test world created"), World);
	if (!World) return false;

	USnapSocketProfile* DualProf = PointSnapTestHelpers::CreateTestProfile(TEXT("DualGhostHandoffProf"), false, 15.0f, 50.0f);
	DualProf->GhostMode = ESnapGhostMode::Cylinder;
	DualProf->bShowCylinderGhostOnBothSockets = true;

	// 1. Two-handed handoff on release (Case 1 in OnRelease)
	AStaticMeshActor* PartA = PointSnapTestHelpers::SpawnTestPart(World, FVector::ZeroVector, FVector::OneVector, true);
	USnapSocketComponent* SockA = NewObject<USnapSocketComponent>(PartA, TEXT("SockA"));
	SockA->SetupAttachment(PartA->GetRootComponent());
	SockA->SocketProfile = DualProf;
	SockA->RegisterComponent();
	USnapControllerTestAccessor* CtrlA = NewObject<USnapControllerTestAccessor>(PartA, TEXT("CtrlA"));
	CtrlA->bOverride_ShowGhostPreview = true;
	CtrlA->bShowGhostPreview = true;
	CtrlA->RegisterComponent();

	AStaticMeshActor* PartB = PointSnapTestHelpers::SpawnTestPart(World, FVector(30.0f, 0.0f, 0.0f), FVector::OneVector, true);
	USnapSocketComponent* SockB = NewObject<USnapSocketComponent>(PartB, TEXT("SockB"));
	SockB->SetupAttachment(PartB->GetRootComponent());
	SockB->SocketProfile = DualProf;
	SockB->SetRelativeRotation(FRotator(0.0f, 180.0f, 0.0f));
	SockB->RegisterComponent();
	USnapControllerTestAccessor* CtrlB = NewObject<USnapControllerTestAccessor>(PartB, TEXT("CtrlB"));
	CtrlB->RegisterComponent();

	PartA->DispatchBeginPlay();
	PartB->DispatchBeginPlay();

	// First exercise Dual Cylinder Ghost while PartA is held near PartB
	CtrlA->NotifyGrabbed();
	CtrlA->UpdateCandidateTracking();
	TestTrue(TEXT("Dual cylinder ghost candidate detected"), CtrlA->bHasCandidate);

	// Snap PartA and PartB together, hold both, then release PartA -> handoff to PartB
	SockA->SnapTo(SockB);
	PartA->AttachToActor(PartB, FAttachmentTransformRules::KeepWorldTransform);
	CtrlA->bIsSnapped = true;
	CtrlB->bIsSnapped = true;
	CtrlB->NotifyGrabbed();
	CtrlB->bIsTwoHandedTensionActive = true;
	CtrlA->NotifyDropped();
	TestFalse(TEXT("PartA released"), CtrlA->bIsHeld);
	TestFalse(TEXT("Remaining held PartB exited two-handed tension"), CtrlB->bIsTwoHandedTensionActive);
	TestTrue(TEXT("Parts remain snapped during two-handed handoff"), SockA->bIsOccupied && SockB->bIsOccupied);

	// Release PartB cleanly
	CtrlB->NotifyDropped();

	// 2. Anchored socket-only base release snap-back (Case 1B fallback in NotifyDropped)
	AStaticMeshActor* SocketOnlyStand = PointSnapTestHelpers::SpawnTestPart(World, FVector(0.0f, 200.0f, 0.0f), FVector::OneVector, false);
	SocketOnlyStand->SetMobility(EComponentMobility::Static);
	USnapSocketComponent* StandSock = NewObject<USnapSocketComponent>(SocketOnlyStand, TEXT("StandSock"));
	StandSock->SetupAttachment(SocketOnlyStand->GetRootComponent());
	StandSock->SocketProfile = DualProf;
	StandSock->RegisterComponent();

	AStaticMeshActor* DockedPart = PointSnapTestHelpers::SpawnTestPart(World, FVector(0.0f, 200.0f, 0.0f), FVector::OneVector, true);
	USnapSocketComponent* DockedSock = NewObject<USnapSocketComponent>(DockedPart, TEXT("DockedSock"));
	DockedSock->SetupAttachment(DockedPart->GetRootComponent());
	DockedSock->SocketProfile = DualProf;
	DockedSock->SetRelativeRotation(FRotator(0.0f, 180.0f, 0.0f));
	DockedSock->RegisterComponent();
	USnapControllerTestAccessor* DockedCtrl = NewObject<USnapControllerTestAccessor>(DockedPart, TEXT("DockedCtrl"));
	DockedCtrl->RegisterComponent();
	DockedPart->DispatchBeginPlay();

	DockedSock->SnapTo(StandSock);
	DockedPart->AttachToActor(SocketOnlyStand, FAttachmentTransformRules::KeepWorldTransform);
	DockedCtrl->bIsSnapped = true;

	// Grab, pull slightly (less than detach threshold), and release -> snaps back to StandSock
	DockedCtrl->NotifyGrabbed();
	DockedPart->SetActorLocation(FVector(2.0f, 200.0f, 0.0f));
	DockedCtrl->NotifyDropped();
	TestTrue(TEXT("DockedPart remained snapped to anchored socket-only stand"), DockedSock->bIsOccupied);
	TestEqual(TEXT("DockedPart re-attached to SocketOnlyStand"), DockedPart->GetAttachParentActor(), static_cast<AActor*>(SocketOnlyStand));

	PointSnapTestHelpers::DestroyTestWorld(World);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPointSnapFinishSnapAbortsIfTargetOccupiedTest,
	"PointSnap.Controller.FinishSnapAbortsIfTargetOccupied",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FPointSnapFinishSnapAbortsIfTargetOccupiedTest::RunTest(const FString& Parameters)
{
	UWorld* World = PointSnapTestHelpers::CreateTestWorld();
	TestNotNull(TEXT("Test world created"), World);
	if (!World) return false;

	USnapSocketProfile* Prof = PointSnapTestHelpers::CreateTestProfile(TEXT("DoubleDockRaceProf"), false, 15.0f, 40.0f);

	AStaticMeshActor* Host = PointSnapTestHelpers::SpawnTestPart(World, FVector::ZeroVector, FVector::OneVector, false);
	USnapSocketComponent* HostSock = NewObject<USnapSocketComponent>(Host, TEXT("HostSock"));
	HostSock->SetupAttachment(Host->GetRootComponent());
	HostSock->SocketProfile = Prof;
	HostSock->RegisterComponent();

	AStaticMeshActor* Part1 = PointSnapTestHelpers::SpawnTestPart(World, FVector(10.0f, 0.0f, 0.0f), FVector::OneVector, true);
	USnapSocketComponent* Sock1 = NewObject<USnapSocketComponent>(Part1, TEXT("Sock1"));
	Sock1->SetupAttachment(Part1->GetRootComponent());
	Sock1->SocketProfile = Prof;
	Sock1->SetRelativeRotation(FRotator(0.0f, 180.0f, 0.0f));
	Sock1->RegisterComponent();
	USnapControllerTestAccessor* Ctrl1 = NewObject<USnapControllerTestAccessor>(Part1, TEXT("Ctrl1"));
	Ctrl1->bOverride_SnapDuration = true;
	Ctrl1->SnapDuration = 0.2f;
	Ctrl1->RegisterComponent();

	AStaticMeshActor* Part2 = PointSnapTestHelpers::SpawnTestPart(World, FVector(10.0f, 0.0f, 0.0f), FVector::OneVector, true);
	USnapSocketComponent* Sock2 = NewObject<USnapSocketComponent>(Part2, TEXT("Sock2"));
	Sock2->SetupAttachment(Part2->GetRootComponent());
	Sock2->SocketProfile = Prof;
	Sock2->SetRelativeRotation(FRotator(0.0f, 180.0f, 0.0f));
	Sock2->RegisterComponent();

	Part1->DispatchBeginPlay();

	// Part1 acquires candidate and starts interpolating
	Ctrl1->NotifyGrabbed();
	Ctrl1->UpdateCandidateTracking();
	TestTrue(TEXT("Part1 can snap to HostSock"), Ctrl1->bCanSnap);
	Ctrl1->NotifyDropped();
	TestTrue(TEXT("Part1 started interpolating"), Ctrl1->bIsInterpolating);

	// Mid-interpolation, Part2 snaps into HostSock first!
	Sock2->SnapTo(HostSock);
	TestTrue(TEXT("HostSock is now occupied by Part2"), HostSock->bIsOccupied && HostSock->ConnectedComponent.Get() == Sock2);

	// Advance interpolation past SnapDuration -> FinishSnap must abort without overwriting HostSock
	Ctrl1->TickComponent(0.3f, ELevelTick::LEVELTICK_All, nullptr);
	TestFalse(TEXT("Part1 stopped interpolating"), Ctrl1->bIsInterpolating);
	TestFalse(TEXT("Part1 did not double-dock"), Sock1->bIsOccupied);
	TestEqual(TEXT("HostSock remains exclusively connected to Part2"), HostSock->ConnectedComponent.Get(), Sock2);

	PointSnapTestHelpers::DestroyTestWorld(World);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPointSnapWorldSubsystemIsolationTest,
	"PointSnap.Subsystem.WorldIsolationAndStaleCleanup",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FPointSnapWorldSubsystemIsolationTest::RunTest(const FString& Parameters)
{
	UWorld* WorldA = PointSnapTestHelpers::CreateTestWorld();
	UWorld* WorldB = UWorld::CreateWorld(EWorldType::Game, false, FName(TEXT("PointSnapTestWorldB")));
	if (WorldB && GEngine)
	{
		FWorldContext& WorldContextB = GEngine->CreateNewWorldContext(EWorldType::Game);
		WorldContextB.SetCurrentWorld(WorldB);
		WorldB->InitializeActorsForPlay(FURL());
		WorldB->BeginPlay();
	}
	TestNotNull(TEXT("WorldA created"), WorldA);
	TestNotNull(TEXT("WorldB created"), WorldB);
	if (!WorldA || !WorldB) return false;

	UPointSnapWorldSubsystem* SubA = WorldA->GetSubsystem<UPointSnapWorldSubsystem>();
	UPointSnapWorldSubsystem* SubB = WorldB->GetSubsystem<UPointSnapWorldSubsystem>();
	TestNotNull(TEXT("Subsystem exists in WorldA"), SubA);
	TestNotNull(TEXT("Subsystem exists in WorldB"), SubB);
	TestTrue(TEXT("Subsystems are distinct per world"), SubA != SubB);

	USnapSocketProfile* Prof = PointSnapTestHelpers::CreateTestProfile(TEXT("SubIsoProf"), false);

	AStaticMeshActor* ActorA = PointSnapTestHelpers::SpawnTestPart(WorldA, FVector::ZeroVector, FVector::OneVector, false);
	USnapSocketComponent* SockA = NewObject<USnapSocketComponent>(ActorA, TEXT("SockA"));
	SockA->SetupAttachment(ActorA->GetRootComponent());
	SockA->SocketProfile = Prof;
	SockA->RegisterComponent();

	AStaticMeshActor* ActorB = PointSnapTestHelpers::SpawnTestPart(WorldB, FVector::ZeroVector, FVector::OneVector, false);
	USnapSocketComponent* SockB = NewObject<USnapSocketComponent>(ActorB, TEXT("SockB"));
	SockB->SetupAttachment(ActorB->GetRootComponent());
	SockB->SocketProfile = Prof;
	SockB->RegisterComponent();

	TestEqual(TEXT("WorldA has 1 registered socket"), SubA->GetRegisteredSocketCount(), 1);
	TestEqual(TEXT("WorldB has 1 registered socket"), SubB->GetRegisteredSocketCount(), 1);

	// Null guards and compaction
	SubA->RegisterSocket(nullptr);
	SubA->UnregisterSocket(nullptr);
	TestEqual(TEXT("Null register/unregister leaves count unchanged"), SubA->GetRegisteredSocketCount(), 1);
	TestEqual(TEXT("CompactStaleSockets returns 0 when all valid"), SubA->CompactStaleSockets(), 0);

	// Destroying ActorA automatically unregisters SockA from WorldA without touching WorldB
	ActorA->Destroy();
	TestEqual(TEXT("WorldA socket count drops to 0 on actor destroy"), SubA->GetRegisteredSocketCount(), 0);
	TestEqual(TEXT("WorldB socket count remains 1"), SubB->GetRegisteredSocketCount(), 1);

	PointSnapTestHelpers::DestroyTestWorld(WorldB);
	PointSnapTestHelpers::DestroyTestWorld(WorldA);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPointSnapDynamicScalePreservedOnDetachTest,
	"PointSnap.Physics.DynamicScalePreservedOnDetach",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FPointSnapDynamicScalePreservedOnDetachTest::RunTest(const FString& Parameters)
{
	UWorld* World = PointSnapTestHelpers::CreateTestWorld();
	TestNotNull(TEXT("Test world created"), World);
	if (!World) return false;

	USnapSocketProfile* Prof = PointSnapTestHelpers::CreateTestProfile(TEXT("DynScaleProf"), false, 15.0f, 40.0f);

	AStaticMeshActor* Host = PointSnapTestHelpers::SpawnTestPart(World, FVector::ZeroVector, FVector(2.0f, 2.0f, 2.0f), false);
	USnapSocketComponent* HostSock = NewObject<USnapSocketComponent>(Host, TEXT("HostSock"));
	HostSock->SetupAttachment(Host->GetRootComponent());
	HostSock->SocketProfile = Prof;
	HostSock->RegisterComponent();

	AStaticMeshActor* Part = PointSnapTestHelpers::SpawnTestPart(World, FVector(10.0f, 0.0f, 0.0f), FVector::OneVector, true);
	USnapSocketComponent* PartSock = NewObject<USnapSocketComponent>(Part, TEXT("PartSock"));
	PartSock->SetupAttachment(Part->GetRootComponent());
	PartSock->SocketProfile = Prof;
	PartSock->SetRelativeRotation(FRotator(0.0f, 180.0f, 0.0f));
	PartSock->RegisterComponent();
	USnapControllerTestAccessor* Ctrl = NewObject<USnapControllerTestAccessor>(Part, TEXT("Ctrl"));
	Ctrl->bOverride_SnapDuration = true;
	Ctrl->SnapDuration = 0.05f;
	Ctrl->RegisterComponent();

	Part->DispatchBeginPlay();

	// Dynamically rescale Part at runtime AFTER BeginPlay (1.0 -> 1.5)
	const FVector RuntimeScale(1.5f, 1.5f, 1.5f);
	Part->SetActorScale3D(RuntimeScale);

	// Dock into scaled Host via interpolation -> FinishSnap captures PreSnapWorldScale = 1.5
	Ctrl->NotifyGrabbed();
	Ctrl->UpdateCandidateTracking();
	TestTrue(TEXT("Candidate found for scaled part"), Ctrl->bCanSnap);
	Ctrl->NotifyDropped();
	Ctrl->TickComponent(0.1f, ELevelTick::LEVELTICK_All, nullptr);
	TestTrue(TEXT("Part snapped"), PartSock->bIsOccupied);

	// Detach -> must restore RuntimeScale (1.5), NOT BeginPlay scale (1.0)!
	Ctrl->DetachFromSocket(nullptr);
	TestTrue(TEXT("Detached part preserves dynamic runtime scale"),
		Part->GetActorScale3D().Equals(RuntimeScale, 0.01f));

	PointSnapTestHelpers::DestroyTestWorld(World);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPointSnapSmartTickTest,
	"PointSnap.Controller.SmartTickDisablesOnIdleBaseAndWakesOnGrab",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FPointSnapSmartTickTest::RunTest(const FString& Parameters)
{
	UWorld* World = PointSnapTestHelpers::CreateTestWorld();
	TestNotNull(TEXT("Test world created"), World);
	if (!World) return false;

	// 1. Stationary base without grab provider -> tick disabled in BeginPlay
	AStaticMeshActor* BaseActor = PointSnapTestHelpers::SpawnTestPart(World, FVector::ZeroVector, FVector::OneVector, false);
	USnapControllerComponent* BaseCtrl = NewObject<USnapControllerComponent>(BaseActor, TEXT("BaseCtrl"));
	BaseCtrl->bIsAssemblyBase = true;
	BaseCtrl->RegisterComponent();
	BaseActor->DispatchBeginPlay();
	TestFalse(TEXT("Stationary base disables tick in BeginPlay"), BaseCtrl->IsComponentTickEnabled());

	// 2. Grabbable part with ISnapGrabbableInterface -> tick stays enabled for polling
	ASnapTestGrabbableActor* GrabActor = World->SpawnActor<ASnapTestGrabbableActor>(ASnapTestGrabbableActor::StaticClass(), FTransform::Identity);
	USnapControllerComponent* GrabCtrl = NewObject<USnapControllerComponent>(GrabActor, TEXT("GrabCtrl"));
	GrabCtrl->RegisterComponent();
	GrabActor->DispatchBeginPlay();
	TestTrue(TEXT("Grabbable part keeps tick enabled"), GrabCtrl->IsComponentTickEnabled());

	// 3. Non-grabbable non-base actor -> tick sleeps, wakes up on NotifyGrabbed(), sleeps again when released & idle
	AStaticMeshActor* ManualActor = PointSnapTestHelpers::SpawnTestPart(World, FVector(50.0f, 0.0f, 0.0f), FVector::OneVector, true);
	USnapControllerComponent* ManualCtrl = NewObject<USnapControllerComponent>(ManualActor, TEXT("ManualCtrl"));
	ManualCtrl->RegisterComponent();
	ManualActor->DispatchBeginPlay();
	TestFalse(TEXT("Manual actor without grabber starts with tick disabled"), ManualCtrl->IsComponentTickEnabled());

	ManualCtrl->NotifyGrabbed();
	TestTrue(TEXT("NotifyGrabbed wakes tick"), ManualCtrl->IsComponentTickEnabled());

	ManualCtrl->NotifyDropped();
	ManualCtrl->TickComponent(0.016f, ELevelTick::LEVELTICK_All, nullptr);
	TestFalse(TEXT("Tick goes back to sleep after release when idle"), ManualCtrl->IsComponentTickEnabled());

	PointSnapTestHelpers::DestroyTestWorld(World);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPointSnapAssemblyGraphUnitTest,
	"PointSnap.Graph.CyclesDisconnectedAndMixedControllers",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FPointSnapAssemblyGraphUnitTest::RunTest(const FString& Parameters)
{
	UWorld* World = PointSnapTestHelpers::CreateTestWorld();
	TestNotNull(TEXT("Test world created"), World);
	if (!World) return false;

	USnapSocketProfile* Prof = PointSnapTestHelpers::CreateTestProfile(TEXT("GraphUnitProf"), false);

	// Triangle cycle A <-> B <-> C <-> A (socket-only actors) + isolated D
	auto MakeTwoSocketActor = [&](const FVector& Loc) -> AStaticMeshActor*
	{
		AStaticMeshActor* A = PointSnapTestHelpers::SpawnTestPart(World, Loc, FVector::OneVector, false);
		USnapSocketComponent* S1 = NewObject<USnapSocketComponent>(A, TEXT("S1"));
		S1->SetupAttachment(A->GetRootComponent());
		S1->SocketProfile = Prof;
		S1->RegisterComponent();
		USnapSocketComponent* S2 = NewObject<USnapSocketComponent>(A, TEXT("S2"));
		S2->SetupAttachment(A->GetRootComponent());
		S2->SocketProfile = Prof;
		S2->RegisterComponent();
		return A;
	};

	AStaticMeshActor* A = MakeTwoSocketActor(FVector(0, 0, 0));
	AStaticMeshActor* B = MakeTwoSocketActor(FVector(50, 0, 0));
	AStaticMeshActor* C = MakeTwoSocketActor(FVector(25, 50, 0));
	AStaticMeshActor* D = MakeTwoSocketActor(FVector(200, 0, 0));

	PointSnapTestHelpers::FindSocketByName(A, TEXT("S1"))->SnapTo(PointSnapTestHelpers::FindSocketByName(B, TEXT("S1")));
	PointSnapTestHelpers::FindSocketByName(B, TEXT("S2"))->SnapTo(PointSnapTestHelpers::FindSocketByName(C, TEXT("S1")));
	PointSnapTestHelpers::FindSocketByName(C, TEXT("S2"))->SnapTo(PointSnapTestHelpers::FindSocketByName(A, TEXT("S2")));

	// 1. CollectConnectedParts handles cycle without infinite loop
	const TArray<AActor*> Parts = FSnapAssemblyGraph::CollectConnectedParts(A);
	TestEqual(TEXT("Triangle has 3 connected parts"), Parts.Num(), 3);
	TestFalse(TEXT("Disconnected actor D not in triangle"), Parts.Contains(D));

	// 2. BuildAssemblyTree records cycle back-edge cleanly
	const FSnapAssemblyTree Tree = FSnapAssemblyGraph::BuildAssemblyTree(A);
	TestEqual(TEXT("Tree has 3 nodes"), Tree.TotalNodeCount, 3);
	TestEqual(TEXT("Tree recorded 1 loop-closing edge"), Tree.LoopClosingConnections.Num(), 1);

	// 3. FindPathBetween across cycle and to disconnected actor
	TArray<AActor*> Path;
	TestTrue(TEXT("Path exists from A to C"), FSnapAssemblyGraph::FindPathBetween(A, C, Path));
	TestEqual(TEXT("Shortest path A->C has length 2"), Path.Num(), 2);
	TestFalse(TEXT("No path from A to disconnected D"), FSnapAssemblyGraph::FindPathBetween(A, D, Path));

	// 4. FillPartPositionFromTree null & missing actor guards
	FSnapPartPositionInfo Pos;
	TestFalse(TEXT("FillPartPositionFromTree returns false for disconnected D"), FSnapAssemblyGraph::FillPartPositionFromTree(Tree, D, Pos));
	TestFalse(TEXT("FillPartPositionFromTree returns false for nullptr"), FSnapAssemblyGraph::FillPartPositionFromTree(Tree, nullptr, Pos));
	TestTrue(TEXT("GetPartPosition succeeds for part in cycle"), FSnapAssemblyGraph::GetPartPosition(B, Pos));

	PointSnapTestHelpers::DestroyTestWorld(World);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPointSnapGhostPreviewManagerUnitTest,
	"PointSnap.Ghost.PoolReuseOffsetMeshAndMaterialCache",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FPointSnapGhostPreviewManagerUnitTest::RunTest(const FString& Parameters)
{
	UWorld* World = PointSnapTestHelpers::CreateTestWorld();
	TestNotNull(TEXT("Test world created"), World);
	if (!World) return false;

	// Actor with a non-root offset StaticMeshComponent to exercise SetGhostActorTransform offset path
	AActor* SourceActor = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity);
	USceneComponent* Root = NewObject<USceneComponent>(SourceActor, TEXT("Root"));
	SourceActor->SetRootComponent(Root);
	Root->RegisterComponent();

	UStaticMeshComponent* OffsetMesh = NewObject<UStaticMeshComponent>(SourceActor, TEXT("OffsetMesh"));
	OffsetMesh->SetupAttachment(Root);
	OffsetMesh->SetRelativeLocation(FVector(10.0f, 0.0f, 0.0f));
	if (UStaticMesh* CubeMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")))
	{
		OffsetMesh->SetStaticMesh(CubeMesh);
	}
	OffsetMesh->RegisterComponent();

	FSnapGhostPreviewManager Manager;
	Manager.Prewarm(World, SourceActor, SourceActor);
	TestEqual(TEXT("Prewarm created 1 pooled ghost"), Manager.GetPoolSize(), 1);
	TestNotNull(TEXT("Primary ghost exists"), Manager.GetPrimaryGhostActor());

	// Material caching: repeated calls return identical pointers
	UMaterialInterface* Avail1 = Manager.GetMaterialAvailable(SourceActor);
	UMaterialInterface* Avail2 = Manager.GetMaterialAvailable(SourceActor);
	TestNotNull(TEXT("Available material loaded"), Avail1);
	TestEqual(TEXT("Available material is cached"), Avail1, Avail2);

	UMaterialInterface* Ready1 = Manager.GetMaterialReady(SourceActor);
	UMaterialInterface* Ready2 = Manager.GetMaterialReady(SourceActor);
	TestNotNull(TEXT("Ready material loaded"), Ready1);
	TestEqual(TEXT("Ready material is cached"), Ready1, Ready2);

	// Offset mesh transform alignment
	AStaticMeshActor* Ghost0 = Manager.GetOrCreateGhostActor(World, SourceActor, 0);
	Manager.SetGhostActorTransform(Ghost0, FTransform(FVector(100.0f, 0.0f, 0.0f)), SourceActor);
	TestTrue(TEXT("Offset mesh ghost positioned at actor target + local offset (110, 0, 0)"),
		Ghost0->GetActorLocation().Equals(FVector(110.0f, 0.0f, 0.0f), 0.1f));

	// Pool expansion + respawn when externally destroyed + Cleanup
	AStaticMeshActor* Ghost1 = Manager.GetOrCreateGhostActor(World, SourceActor, 1);
	TestEqual(TEXT("Pool expanded to 2"), Manager.GetPoolSize(), 2);
	TestNotNull(TEXT("Ghost1 spawned"), Ghost1);
	Ghost1->Destroy();
	AStaticMeshActor* RespawnedGhost1 = Manager.GetOrCreateGhostActor(World, SourceActor, 1);
	TestTrue(TEXT("Destroyed pooled ghost was respawned"), IsValid(RespawnedGhost1));

	Manager.HideAll();
	TestTrue(TEXT("Ghost0 hidden"), Ghost0->IsHidden());
	Manager.Cleanup();
	TestEqual(TEXT("Cleanup empties pool"), Manager.GetPoolSize(), 0);

	PointSnapTestHelpers::DestroyTestWorld(World);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
