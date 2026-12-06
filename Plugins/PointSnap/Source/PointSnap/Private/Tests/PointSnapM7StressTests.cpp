// Copyright 2026 NekrasovLE. All Rights Reserved.

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "UObject/Package.h"
#include "Engine/World.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Components/StaticMeshComponent.h"
#include "SnapSocketComponent.h"
#include "SnapControllerComponent.h"
#include "PointSnapFunctionLibrary.h"
#include "SnapSocketProfile.h"
#include "SnapInteractionMatrix.h"
#include "PointSnapSettings.h"
#include "SnapAssemblyPartInterface.h"
#include "Tests/SnapTestMockActor.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace PointSnapM7StressHelpers
{
	static UWorld* CreateTestWorld()
	{
		UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, FName(TEXT("PointSnapM7StressWorld")));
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

	static AStaticMeshActor* SpawnStressPart(
		UWorld* World,
		const FVector& Location,
		int32 SocketCount,
		bool bIsAssemblyBase = false,
		bool bTracking = false)
	{
		AStaticMeshActor* Actor = World->SpawnActor<AStaticMeshActor>(
			AStaticMeshActor::StaticClass(),
			FTransform(FRotator::ZeroRotator, Location, FVector::OneVector));
		if (!Actor) return nullptr;

		Actor->SetMobility(EComponentMobility::Movable);
		if (UStaticMeshComponent* SMC = Actor->GetStaticMeshComponent())
		{
			UStaticMesh* CubeMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
			if (CubeMesh)
			{
				SMC->SetStaticMesh(CubeMesh);
			}
			SMC->SetSimulatePhysics(false);
		}

		USnapControllerComponent* Ctrl = NewObject<USnapControllerComponent>(Actor, TEXT("SnapController"));
		Ctrl->bIsAssemblyBase = bIsAssemblyBase;
		Ctrl->bEnableAssemblyTracking = bTracking;
		Ctrl->RegisterComponent();

		USnapSocketProfile* BidirProfile = FindObject<USnapSocketProfile>(GetTransientPackage(), TEXT("StressTestBidirProfile"));
		if (!BidirProfile)
		{
			BidirProfile = NewObject<USnapSocketProfile>(GetTransientPackage(), TEXT("StressTestBidirProfile"));
			BidirProfile->bIsDirectional = false;
		}

		for (int32 i = 0; i < SocketCount; ++i)
		{
			const FName SocketName = *FString::Printf(TEXT("Socket_%d"), i);
			USnapSocketComponent* Socket = NewObject<USnapSocketComponent>(Actor, SocketName);
			Socket->SetupAttachment(Actor->GetRootComponent());
			Socket->SetRelativeLocation(FVector(50.0f * (i + 1), 0.0f, 0.0f));
			Socket->SocketProfile = BidirProfile;
			Socket->SocketRole = ESocketRole::Bidirectional;
			Socket->RegisterComponent();
		}

		return Actor;
	}

	static USnapSocketComponent* GetSocket(AActor* Actor, const FString& SocketName)
	{
		if (!Actor) return nullptr;
		TArray<USnapSocketComponent*> Sockets;
		Actor->GetComponents(Sockets);
		for (USnapSocketComponent* S : Sockets)
		{
			if (S && S->GetName().Contains(SocketName))
			{
				return S;
			}
		}
		return nullptr;
	}

	static bool Connect(USnapSocketComponent* A, USnapSocketComponent* B)
	{
		if (!A || !B) return false;
		A->SnapTo(B);
		return A->bIsOccupied && B->bIsOccupied;
	}
}

// ===================================================================
// Stress Test 1: Dynamic Middle-Part Detachment & Split Subassemblies
// ===================================================================

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPointSnapStressDynamicMiddleDetachmentTest,
	"PointSnap.Stress.DynamicMiddleDetachment",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FPointSnapStressDynamicMiddleDetachmentTest::RunTest(const FString& Parameters)
{
	UWorld* World = PointSnapM7StressHelpers::CreateTestWorld();
	TestNotNull(TEXT("Stress test world created"), World);
	if (!World) return false;

	// Build a 5-part chain:
	// PartA (AlwaysBase) <-> PartB (Auto) <-> PartC (Middle, Auto) <-> PartD (Auto) <-> PartE (AlwaysBase)
	AStaticMeshActor* PartA = PointSnapM7StressHelpers::SpawnStressPart(World, FVector(0.f, 0.f, 0.f), 1, true, false);
	AStaticMeshActor* PartB = PointSnapM7StressHelpers::SpawnStressPart(World, FVector(100.f, 0.f, 0.f), 2, false, false);
	AStaticMeshActor* PartC = PointSnapM7StressHelpers::SpawnStressPart(World, FVector(200.f, 0.f, 0.f), 2, false, false);
	AStaticMeshActor* PartD = PointSnapM7StressHelpers::SpawnStressPart(World, FVector(300.f, 0.f, 0.f), 2, false, false);
	AStaticMeshActor* PartE = PointSnapM7StressHelpers::SpawnStressPart(World, FVector(400.f, 0.f, 0.f), 1, true, false);

	// Connect A <-> B <-> C <-> D <-> E
	TestTrue(TEXT("Connect A to B"), PointSnapM7StressHelpers::Connect(
		PointSnapM7StressHelpers::GetSocket(PartA, TEXT("Socket_0")),
		PointSnapM7StressHelpers::GetSocket(PartB, TEXT("Socket_0"))));

	TestTrue(TEXT("Connect B to C"), PointSnapM7StressHelpers::Connect(
		PointSnapM7StressHelpers::GetSocket(PartB, TEXT("Socket_1")),
		PointSnapM7StressHelpers::GetSocket(PartC, TEXT("Socket_0"))));

	TestTrue(TEXT("Connect C to D"), PointSnapM7StressHelpers::Connect(
		PointSnapM7StressHelpers::GetSocket(PartC, TEXT("Socket_1")),
		PointSnapM7StressHelpers::GetSocket(PartD, TEXT("Socket_0"))));

	TestTrue(TEXT("Connect D to E"), PointSnapM7StressHelpers::Connect(
		PointSnapM7StressHelpers::GetSocket(PartD, TEXT("Socket_1")),
		PointSnapM7StressHelpers::GetSocket(PartE, TEXT("Socket_0"))));

	USnapControllerComponent* CtrlA = PartA->FindComponentByClass<USnapControllerComponent>();
	USnapControllerComponent* CtrlB = PartB->FindComponentByClass<USnapControllerComponent>();
	USnapControllerComponent* CtrlC = PartC->FindComponentByClass<USnapControllerComponent>();
	USnapControllerComponent* CtrlD = PartD->FindComponentByClass<USnapControllerComponent>();
	USnapControllerComponent* CtrlE = PartE->FindComponentByClass<USnapControllerComponent>();

	TestNotNull(TEXT("CtrlC valid"), CtrlC);

	// Verify all 5 parts are in the single assembly initially
	TestEqual(TEXT("Initial assembly has 5 parts"), CtrlC->GetAllConnectedAssemblyParts().Num(), 5);

	// Verify full path from PartA to PartE exists
	TArray<AActor*> PathAE;
	TestTrue(TEXT("Path exists from A to E before detachment"), UPointSnapFunctionLibrary::FindPathBetween(PartA, PartE, PathAE));
	TestEqual(TEXT("Path AE length is 5"), PathAE.Num(), 5);

	// Detach middle part PartC via DetachFromSocket(nullptr)
	CtrlC->DetachFromSocket(nullptr);

	// Assertions for Middle Part C
	TestFalse(TEXT("PartC is no longer snapped"), CtrlC->bIsSnapped);
	TestNull(TEXT("PartC has no attach parent"), PartC->GetAttachParentActor());
	TestEqual(TEXT("PartC connected parts is just itself"), CtrlC->GetAllConnectedAssemblyParts().Num(), 1);

	// Assertions for Left Subassembly (PartA <-> PartB)
	const TArray<AActor*> LeftParts = CtrlA->GetAllConnectedAssemblyParts();
	TestEqual(TEXT("Left subassembly has 2 parts"), LeftParts.Num(), 2);
	TestTrue(TEXT("Left contains PartA"), LeftParts.Contains(PartA));
	TestTrue(TEXT("Left contains PartB"), LeftParts.Contains(PartB));
	TestFalse(TEXT("Left does not contain PartC"), LeftParts.Contains(PartC));
	TestEqual(TEXT("Left subassembly canonical root is PartA (AlwaysBase)"), CtrlB->ResolveLogicalAssemblyRoot(), static_cast<AActor*>(PartA));

	// Assertions for Right Subassembly (PartD <-> PartE)
	const TArray<AActor*> RightParts = CtrlE->GetAllConnectedAssemblyParts();
	TestEqual(TEXT("Right subassembly has 2 parts"), RightParts.Num(), 2);
	TestTrue(TEXT("Right contains PartD"), RightParts.Contains(PartD));
	TestTrue(TEXT("Right contains PartE"), RightParts.Contains(PartE));
	TestFalse(TEXT("Right does not contain PartC"), RightParts.Contains(PartC));
	TestEqual(TEXT("Right subassembly canonical root is PartE (AlwaysBase)"), CtrlD->ResolveLogicalAssemblyRoot(), static_cast<AActor*>(PartE));

	// Verify tree building on both subassemblies
	FSnapAssemblyTree LeftTree;
	TestTrue(TEXT("Build left tree succeeded"), UPointSnapFunctionLibrary::GetAssemblyTree(PartB, LeftTree));
	TestEqual(TEXT("Left tree node count is 2"), LeftTree.TotalNodeCount, 2);
	TestEqual(TEXT("Left tree root is PartA"), LeftTree.RootActor.Get(), static_cast<AActor*>(PartA));

	FSnapAssemblyTree RightTree;
	TestTrue(TEXT("Build right tree succeeded"), UPointSnapFunctionLibrary::GetAssemblyTree(PartD, RightTree));
	TestEqual(TEXT("Right tree node count is 2"), RightTree.TotalNodeCount, 2);
	TestEqual(TEXT("Right tree root is PartE"), RightTree.RootActor.Get(), static_cast<AActor*>(PartE));

	// Path between A and E must now return false (separated by detachment)
	TArray<AActor*> SeparatedPath;
	TestFalse(TEXT("Path from A to E no longer exists after middle part detachment"), UPointSnapFunctionLibrary::FindPathBetween(PartA, PartE, SeparatedPath));

	PartA->Destroy();
	PartB->Destroy();
	PartC->Destroy();
	PartD->Destroy();
	PartE->Destroy();

	PointSnapM7StressHelpers::DestroyTestWorld(World);
	return true;
}

// ===================================================================
// Stress Test 2: Multi-Root Deterministic Tie-Breakers
// ===================================================================

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPointSnapStressMultiRootDeterministicTieBreakersTest,
	"PointSnap.Stress.MultiRootDeterministicTieBreakers",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FPointSnapStressMultiRootDeterministicTieBreakersTest::RunTest(const FString& Parameters)
{
	UWorld* World = PointSnapM7StressHelpers::CreateTestWorld();
	TestNotNull(TEXT("Stress test world created"), World);
	if (!World) return false;

	// Scenario A: Two AlwaysBase parts, but PartA has bTracking=true, PartB has bTracking=false
	AStaticMeshActor* PartA = PointSnapM7StressHelpers::SpawnStressPart(World, FVector(0.f, 0.f, 0.f), 1, true, true);
	AStaticMeshActor* PartB = PointSnapM7StressHelpers::SpawnStressPart(World, FVector(100.f, 0.f, 0.f), 1, true, false);

	PointSnapM7StressHelpers::Connect(
		PointSnapM7StressHelpers::GetSocket(PartA, TEXT("Socket_0")),
		PointSnapM7StressHelpers::GetSocket(PartB, TEXT("Socket_0")));

	USnapControllerComponent* CtrlA = PartA->FindComponentByClass<USnapControllerComponent>();
	USnapControllerComponent* CtrlB = PartB->FindComponentByClass<USnapControllerComponent>();

	TestEqual(TEXT("AlwaysBase with tracking wins over AlwaysBase without tracking (checked from A)"), CtrlA->ResolveLogicalAssemblyRoot(), static_cast<AActor*>(PartA));
	TestEqual(TEXT("AlwaysBase with tracking wins over AlwaysBase without tracking (checked from B)"), CtrlB->ResolveLogicalAssemblyRoot(), static_cast<AActor*>(PartA));

	PartA->Destroy();
	PartB->Destroy();

	// Scenario B: Two AlwaysBase parts with same tracking, but PartHub has 4 sockets, PartTip has 1 socket
	AStaticMeshActor* PartHub = PointSnapM7StressHelpers::SpawnStressPart(World, FVector(0.f, 0.f, 0.f), 4, true, false);
	AStaticMeshActor* PartTip = PointSnapM7StressHelpers::SpawnStressPart(World, FVector(100.f, 0.f, 0.f), 1, true, false);

	PointSnapM7StressHelpers::Connect(
		PointSnapM7StressHelpers::GetSocket(PartHub, TEXT("Socket_0")),
		PointSnapM7StressHelpers::GetSocket(PartTip, TEXT("Socket_0")));

	USnapControllerComponent* CtrlHub = PartHub->FindComponentByClass<USnapControllerComponent>();
	USnapControllerComponent* CtrlTip = PartTip->FindComponentByClass<USnapControllerComponent>();

	TestEqual(TEXT("Higher socket count wins between two AlwaysBase parts (checked from Hub)"), CtrlHub->ResolveLogicalAssemblyRoot(), static_cast<AActor*>(PartHub));
	TestEqual(TEXT("Higher socket count wins between two AlwaysBase parts (checked from Tip)"), CtrlTip->ResolveLogicalAssemblyRoot(), static_cast<AActor*>(PartHub));

	PartHub->Destroy();
	PartTip->Destroy();

	// Scenario C: Two AlwaysBase parts with same tracking and same socket count (2 sockets each),
	// in a chain: Other (Auto) <-> BaseMiddle (AlwaysBase) <-> BaseExtremity (AlwaysBase)
	// BaseExtremity has ActiveDegree == 1, BaseMiddle has ActiveDegree == 2.
	AStaticMeshActor* OtherPart = PointSnapM7StressHelpers::SpawnStressPart(World, FVector(0.f, 0.f, 0.f), 1, false, false);
	AStaticMeshActor* BaseMiddle = PointSnapM7StressHelpers::SpawnStressPart(World, FVector(100.f, 0.f, 0.f), 2, true, false);
	AStaticMeshActor* BaseExtremity = PointSnapM7StressHelpers::SpawnStressPart(World, FVector(200.f, 0.f, 0.f), 2, true, false);

	PointSnapM7StressHelpers::Connect(
		PointSnapM7StressHelpers::GetSocket(OtherPart, TEXT("Socket_0")),
		PointSnapM7StressHelpers::GetSocket(BaseMiddle, TEXT("Socket_0")));

	PointSnapM7StressHelpers::Connect(
		PointSnapM7StressHelpers::GetSocket(BaseMiddle, TEXT("Socket_1")),
		PointSnapM7StressHelpers::GetSocket(BaseExtremity, TEXT("Socket_0")));

	USnapControllerComponent* CtrlMiddle = BaseMiddle->FindComponentByClass<USnapControllerComponent>();
	USnapControllerComponent* CtrlExtremity = BaseExtremity->FindComponentByClass<USnapControllerComponent>();

	TestEqual(TEXT("Extremity (ActiveDegree==1) wins over intermediate AlwaysBase (checked from Middle)"), CtrlMiddle->ResolveLogicalAssemblyRoot(), static_cast<AActor*>(BaseExtremity));
	TestEqual(TEXT("Extremity (ActiveDegree==1) wins over intermediate AlwaysBase (checked from Extremity)"), CtrlExtremity->ResolveLogicalAssemblyRoot(), static_cast<AActor*>(BaseExtremity));

	OtherPart->Destroy();
	BaseMiddle->Destroy();
	BaseExtremity->Destroy();

	// Scenario D: Strictly identical candidates (same role, tracking, socket count, degree)
	// Must resolve identically regardless of which part is queried (lexical tie-breaker)
	AStaticMeshActor* Piece1 = PointSnapM7StressHelpers::SpawnStressPart(World, FVector(0.f, 0.f, 0.f), 1, true, false);
	AStaticMeshActor* Piece2 = PointSnapM7StressHelpers::SpawnStressPart(World, FVector(100.f, 0.f, 0.f), 1, true, false);

	PointSnapM7StressHelpers::Connect(
		PointSnapM7StressHelpers::GetSocket(Piece1, TEXT("Socket_0")),
		PointSnapM7StressHelpers::GetSocket(Piece2, TEXT("Socket_0")));

	USnapControllerComponent* Ctrl1 = Piece1->FindComponentByClass<USnapControllerComponent>();
	USnapControllerComponent* Ctrl2 = Piece2->FindComponentByClass<USnapControllerComponent>();

	AActor* RootFrom1 = Ctrl1->ResolveLogicalAssemblyRoot();
	AActor* RootFrom2 = Ctrl2->ResolveLogicalAssemblyRoot();

	TestNotNull(TEXT("RootFrom1 is non-null"), RootFrom1);
	TestNotNull(TEXT("RootFrom2 is non-null"), RootFrom2);
	TestEqual(TEXT("Multi-root resolution is 100% deterministic and symmetric"), RootFrom1, RootFrom2);

	Piece1->Destroy();
	Piece2->Destroy();

	PointSnapM7StressHelpers::DestroyTestWorld(World);
	return true;
}

// ===================================================================
// Stress Test 3: Closed Loops, Cycles & Complex Topologies
// ===================================================================

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPointSnapStressClosedLoopsAndComplexTopologiesTest,
	"PointSnap.Stress.ClosedLoopsAndComplexTopologies",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

bool FPointSnapStressClosedLoopsAndComplexTopologiesTest::RunTest(const FString& Parameters)
{
	UWorld* World = PointSnapM7StressHelpers::CreateTestWorld();
	TestNotNull(TEXT("Stress test world created"), World);
	if (!World) return false;

	// -------------------------------------------------------------------------
	// 1. Triangle Cycle (A <-> B <-> C <-> A)
	// -------------------------------------------------------------------------
	AStaticMeshActor* TriA = PointSnapM7StressHelpers::SpawnStressPart(World, FVector(0.f, 0.f, 0.f), 2, true, false);
	AStaticMeshActor* TriB = PointSnapM7StressHelpers::SpawnStressPart(World, FVector(50.f, 0.f, 0.f), 2, false, false);
	AStaticMeshActor* TriC = PointSnapM7StressHelpers::SpawnStressPart(World, FVector(25.f, 50.f, 0.f), 2, false, false);

	PointSnapM7StressHelpers::Connect(
		PointSnapM7StressHelpers::GetSocket(TriA, TEXT("Socket_0")),
		PointSnapM7StressHelpers::GetSocket(TriB, TEXT("Socket_0")));

	PointSnapM7StressHelpers::Connect(
		PointSnapM7StressHelpers::GetSocket(TriB, TEXT("Socket_1")),
		PointSnapM7StressHelpers::GetSocket(TriC, TEXT("Socket_0")));

	PointSnapM7StressHelpers::Connect(
		PointSnapM7StressHelpers::GetSocket(TriC, TEXT("Socket_1")),
		PointSnapM7StressHelpers::GetSocket(TriA, TEXT("Socket_1")));

	FSnapAssemblyTree TriTree;
	TestTrue(TEXT("GetAssemblyTree completes on triangle cycle"), UPointSnapFunctionLibrary::GetAssemblyTree(TriA, TriTree));
	TestEqual(TEXT("Triangle cycle has exactly 3 nodes"), TriTree.TotalNodeCount, 3);
	TestTrue(TEXT("Triangle cycle records loop-closing edge"), TriTree.LoopClosingConnections.Num() >= 1);

	// Test shortest path in triangle cycle: A -> C has direct connection
	TArray<AActor*> PathTri;
	TestTrue(TEXT("FindPathBetween finds path in triangle"), UPointSnapFunctionLibrary::FindPathBetween(TriA, TriC, PathTri));
	TestEqual(TEXT("Path length in triangle is 2 (direct edge)"), PathTri.Num(), 2);
	if (PathTri.Num() == 2)
	{
		TestEqual(TEXT("Path[0] is TriA"), PathTri[0], static_cast<AActor*>(TriA));
		TestEqual(TEXT("Path[1] is TriC"), PathTri[1], static_cast<AActor*>(TriC));
	}

	TriA->Destroy();
	TriB->Destroy();
	TriC->Destroy();

	// -------------------------------------------------------------------------
	// 2. Parallel Dual-Connection between 2 parts (Root <-> Part with 2 sockets each)
	// -------------------------------------------------------------------------
	AStaticMeshActor* DualA = PointSnapM7StressHelpers::SpawnStressPart(World, FVector(0.f, 0.f, 0.f), 2, true, false);
	AStaticMeshActor* DualB = PointSnapM7StressHelpers::SpawnStressPart(World, FVector(50.f, 0.f, 0.f), 2, false, false);

	PointSnapM7StressHelpers::Connect(
		PointSnapM7StressHelpers::GetSocket(DualA, TEXT("Socket_0")),
		PointSnapM7StressHelpers::GetSocket(DualB, TEXT("Socket_0")));

	PointSnapM7StressHelpers::Connect(
		PointSnapM7StressHelpers::GetSocket(DualA, TEXT("Socket_1")),
		PointSnapM7StressHelpers::GetSocket(DualB, TEXT("Socket_1")));

	FSnapAssemblyTree DualTree;
	TestTrue(TEXT("GetAssemblyTree completes on dual connection"), UPointSnapFunctionLibrary::GetAssemblyTree(DualA, DualTree));
	TestEqual(TEXT("Dual connection has exactly 2 nodes (no duplication)"), DualTree.TotalNodeCount, 2);
	TestTrue(TEXT("Dual connection recorded loop-closing edge"), DualTree.LoopClosingConnections.Num() >= 1);

	DualA->Destroy();
	DualB->Destroy();

	// -------------------------------------------------------------------------
	// 3. Figure-8 / Barbell Dual Loop:
	// Loop 1: LoopA <-> LoopB <-> LoopC <-> LoopA
	// Loop 2: LoopC <-> LoopD <-> LoopE <-> LoopC (LoopC is shared junction)
	// -------------------------------------------------------------------------
	AStaticMeshActor* LoopA = PointSnapM7StressHelpers::SpawnStressPart(World, FVector(0.f, 0.f, 0.f), 2, true, false);
	AStaticMeshActor* LoopB = PointSnapM7StressHelpers::SpawnStressPart(World, FVector(50.f, 0.f, 0.f), 2, false, false);
	AStaticMeshActor* LoopC = PointSnapM7StressHelpers::SpawnStressPart(World, FVector(50.f, 50.f, 0.f), 4, false, false);
	AStaticMeshActor* LoopD = PointSnapM7StressHelpers::SpawnStressPart(World, FVector(100.f, 50.f, 0.f), 2, false, false);
	AStaticMeshActor* LoopE = PointSnapM7StressHelpers::SpawnStressPart(World, FVector(100.f, 100.f, 0.f), 2, false, false);

	// Connect Loop 1
	PointSnapM7StressHelpers::Connect(
		PointSnapM7StressHelpers::GetSocket(LoopA, TEXT("Socket_0")),
		PointSnapM7StressHelpers::GetSocket(LoopB, TEXT("Socket_0")));
	PointSnapM7StressHelpers::Connect(
		PointSnapM7StressHelpers::GetSocket(LoopB, TEXT("Socket_1")),
		PointSnapM7StressHelpers::GetSocket(LoopC, TEXT("Socket_0")));
	PointSnapM7StressHelpers::Connect(
		PointSnapM7StressHelpers::GetSocket(LoopC, TEXT("Socket_1")),
		PointSnapM7StressHelpers::GetSocket(LoopA, TEXT("Socket_1")));

	// Connect Loop 2
	PointSnapM7StressHelpers::Connect(
		PointSnapM7StressHelpers::GetSocket(LoopC, TEXT("Socket_2")),
		PointSnapM7StressHelpers::GetSocket(LoopD, TEXT("Socket_0")));
	PointSnapM7StressHelpers::Connect(
		PointSnapM7StressHelpers::GetSocket(LoopD, TEXT("Socket_1")),
		PointSnapM7StressHelpers::GetSocket(LoopE, TEXT("Socket_0")));
	PointSnapM7StressHelpers::Connect(
		PointSnapM7StressHelpers::GetSocket(LoopE, TEXT("Socket_1")),
		PointSnapM7StressHelpers::GetSocket(LoopC, TEXT("Socket_3")));

	FSnapAssemblyTree Fig8Tree;
	TestTrue(TEXT("GetAssemblyTree completes on figure-8 double loop"), UPointSnapFunctionLibrary::GetAssemblyTree(LoopA, Fig8Tree));
	TestEqual(TEXT("Figure-8 double loop visits exactly 5 unique nodes"), Fig8Tree.TotalNodeCount, 5);
	TestTrue(TEXT("Figure-8 double loop records at least 2 loop-closing edges"), Fig8Tree.LoopClosingConnections.Num() >= 2);

	// Path from LoopA to LoopE must traverse through LoopC
	TArray<AActor*> PathAE;
	TestTrue(TEXT("FindPathBetween across double loop succeeds"), UPointSnapFunctionLibrary::FindPathBetween(LoopA, LoopE, PathAE));
	TestTrue(TEXT("Path crosses through shared hub LoopC"), PathAE.Contains(LoopC));

	LoopA->Destroy();
	LoopB->Destroy();
	LoopC->Destroy();
	LoopD->Destroy();
	LoopE->Destroy();

	PointSnapM7StressHelpers::DestroyTestWorld(World);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
