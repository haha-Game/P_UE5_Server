#include "Game/World/DesertWind.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "UObject/ConstructorHelpers.h"
#include "HAL/IConsoleManager.h"
#include "S1GameInstance.h"

static TAutoConsoleVariable<int32> CVarDesertWind(TEXT("s1.DesertWind"), 1,
												  TEXT("Enable local desert sand wind (0/1)."));

ADesertWind::ADesertWind()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = .25f;
	SetReplicates(false);
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("WindRoot")));
	Dust = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("GroundDust"));
	Grains = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("AirborneGrains"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Plane(TEXT("/Engine/BasicShapes/Plane"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> DustAsset(
		TEXT("/Game/Asset/Environment/DesertWind/M_DesertWindDust"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> GrainAsset(
		TEXT("/Game/Asset/Environment/DesertWind/M_DesertWindGrains"));
	for (auto* Part : {Dust.Get(), Grains.Get()})
	{
		Part->SetupAttachment(RootComponent);
		Part->SetStaticMesh(Plane.Object);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetGenerateOverlapEvents(false);
		Part->SetCanEverAffectNavigation(false);
		Part->SetCastShadow(false);
		Part->SetReceivesDecals(false);
		Part->SetCullDistances(1800, 2600);
		Part->InstancingRandomSeed = 74193;
	}
	Dust->SetMaterial(0, DustAsset.Object);
	Grains->SetMaterial(0, GrainAsset.Object);
}

void ADesertWind::BeginPlay()
{
	Super::BeginPlay();
	DustMaterial = Dust->CreateDynamicMaterialInstance(0);
	GrainMaterial = Grains->CreateDynamicMaterialInstance(0);
}

void ADesertWind::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0);
	const auto* GI = Cast<US1GameInstance>(GetGameInstance());
	const bool Enabled = CVarDesertWind.GetValueOnGameThread() != 0 && Pawn && Pawn->GetActorLocation().X < 90000.f &&
						 (!GI || GI->ChatRoomId <= 1);
	if (Enabled != Visible)
	{
		Visible = Enabled;
		Dust->SetVisibility(Visible);
		Grains->SetVisibility(Visible);
		LastCell = FIntPoint(MAX_int32, MAX_int32);
	}
	if (!Enabled)
		return;
	const FVector Center = Pawn->GetActorLocation();
	const FLinearColor MaterialCenter(Center.X, Center.Y, Center.Z);
	for (auto* Material : {DustMaterial.Get(), GrainMaterial.Get()})
	{
		if (!Material)
			continue;
		Material->SetVectorParameterValue(TEXT("WindCenter"), MaterialCenter);
		Material->SetScalarParameterValue(TEXT("Strength"), Strength);
	}
	const FIntPoint Cell(FMath::FloorToInt(Center.X / 600.f), FMath::FloorToInt(Center.Y / 600.f));
	if (Cell != LastCell)
	{
		LastCell = Cell;
		RefreshGround(Center, Pawn);
	}
}

void ADesertWind::RefreshGround(const FVector& InCenter, APawn* InPawn)
{
	Dust->ClearInstances();
	Grains->ClearInstances();
	FCollisionQueryParams Query(SCENE_QUERY_STAT(DesertWindGround), false, InPawn);
	for (int X = -3; X <= 3; ++X)
	{
		for (int Y = -3; Y <= 3; ++Y)
		{
			const int GridX = LastCell.X + X, GridY = LastCell.Y + Y;
			FRandomStream Random(HashCombine(GetTypeHash(GridX), GetTypeHash(GridY)));
			const FVector Sample(GridX * 600.f + 300.f + Random.FRandRange(-140.f, 140.f),
								 GridY * 600.f + 300.f + Random.FRandRange(-140.f, 140.f), InCenter.Z);
			FHitResult Ground;
			if (!GetWorld()->LineTraceSingleByObjectType(Ground, Sample + FVector(0, 0, 220),
														 Sample - FVector(0, 0, 1600),
														 FCollisionObjectQueryParams(ECC_WorldStatic), Query) ||
				Ground.ImpactNormal.Z < .65f)
				continue;
			// Exclude covered locations; dust must not blow inside buildings.
			FHitResult Roof;
			if (GetWorld()->LineTraceSingleByObjectType(Roof, Ground.ImpactPoint + FVector(0, 0, 100),
														Ground.ImpactPoint + FVector(0, 0, 900),
														FCollisionObjectQueryParams(ECC_WorldStatic), Query))
				continue;
			const FVector Base = Ground.ImpactPoint;
			Dust->AddInstance(FTransform(FRotator(0, 18.f, 0), Base + FVector(0, 0, Random.FRandRange(18.f, 42.f)),
										 FVector(Random.FRandRange(8.f, 12.f), Random.FRandRange(3.f, 5.f), 1)),
							  true);
			Grains->AddInstance(FTransform(FRotator(0, 18.f, 70.f), Base + FVector(0, 0, 100.f), FVector(7.f, 2.5f, 1)),
								true);
		}
	}
}

bool UDesertWindSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const auto* World = Cast<UWorld>(Outer);
	return World && (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE);
}

void UDesertWindSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (InWorld.GetNetMode() == NM_DedicatedServer || !InWorld.GetMapName().Contains(TEXT("L_DesertOpenField")))
		return;
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	InWorld.SpawnActor<ADesertWind>(FVector::ZeroVector, FRotator::ZeroRotator, Params);
}
