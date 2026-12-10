#include "Game/World/SunTempleSubsystem.h"
#include "Game/Bosses/DesertBoss.h"
#include "Kismet/GameplayStatics.h"
#include "Game/World/TempleSanctum.h"
#include "Engine/StaticMeshActor.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Level.h"
#include "Engine/LevelStreamingDynamic.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Game/Bosses/DesertBossPortal.h"
#include "Game/Combat/S1SkillComponent.h"
#include "Game/Party/S1PartySubsystem.h"

bool USunTempleSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE);
}

void USunTempleSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (!InWorld.GetMapName().Contains(TEXT("L_DesertOpenField")))
		return;
	bool Success = false;
	TempleStream = ULevelStreamingDynamic::LoadLevelInstanceBySoftObjectPtr(
		&InWorld, TempleAsset, FVector::ZeroVector, FRotator::ZeroRotator, Success, TEXT("SunTempleInterior"));
	if (Success && TempleStream)
	{
		TempleStream->OnLevelShown.AddDynamic(this, &USunTempleSubsystem::TempleShown);
	}
	SanctumStream = ULevelStreamingDynamic::LoadLevelInstanceBySoftObjectPtr(
		&InWorld, SanctumAsset, FVector::ZeroVector, FRotator::ZeroRotator, Success, TEXT("SunSanctumInterior"));
	if (Success && SanctumStream)
		SanctumStream->OnLevelShown.AddDynamic(this, &USunTempleSubsystem::SanctumShown);
}

void USunTempleSubsystem::TempleShown()
{
	if (ReturnGateCreated)
		return;
	AddFlames(TempleStream);
	GetWorld()->SpawnActor<ATempleSanctumGate>(FVector(109500, 0, 1206), FRotator::ZeroRotator);
	ADesertBossPortal* Gate =
		GetWorld()->SpawnActor<ADesertBossPortal>(FVector(100450, 1250, 10), FRotator::ZeroRotator);
	if (Gate)
	{
		Gate->Initialize(false, FVector(21600, 11000, 800));
		Gate->SetLifeSpan(0.f);
		ReturnGateCreated = true;
	}
}

bool USunTempleSubsystem::EnterTemple(ACharacter* InPlayer)
{
	if (!InPlayer || !TempleStream || !TempleStream->IsLevelVisible())
		return false;
	if (!InPlayer->TeleportTo(FVector(100500, 0, 110), FRotator::ZeroRotator))
		return false;
	InPlayer->GetCharacterMovement()->StopMovementImmediately();
	if (APlayerController* PC = Cast<APlayerController>(InPlayer->GetController()))
		PC->SetControlRotation(FRotator(-10, 0, 0));
	if (US1SkillComponent* Skills = InPlayer->FindComponentByClass<US1SkillComponent>())
		Skills->CancelCast();
	if (US1PartySubsystem* Party = GetWorld()->GetSubsystem<US1PartySubsystem>())
		Party->RequestPortalFollow(InPlayer->GetActorLocation());
	return true;
}

void USunTempleSubsystem::AddFlames(ULevelStreamingDynamic* InStream)
{
	if (!InStream || !InStream->GetLoadedLevel())
		return;
	UStaticMesh* Bowl = LoadObject<UStaticMesh>(
		nullptr,
		TEXT("/Game/Asset/SunTemple/Kit/SM_FlameBrazier/SM_FlameBrazier/StaticMeshes/SM_FlameBrazier.SM_FlameBrazier"));
	for (AActor* Actor : InStream->GetLoadedLevel()->Actors)
	{
		auto* MeshActor = Cast<AStaticMeshActor>(Actor);
		if (!MeshActor || !MeshActor->GetStaticMeshComponent()->GetStaticMesh())
			continue;
		const FString Name = MeshActor->GetStaticMeshComponent()->GetStaticMesh()->GetName();
		if (Name != TEXT("SM_SunBrazier") && Name != TEXT("SM_FlameBrazier"))
			continue;
		if (Bowl)
		{
			auto* Component = MeshActor->GetStaticMeshComponent();
			Component->SetMobility(EComponentMobility::Movable);
			Component->SetStaticMesh(Bowl);
		}
		GetWorld()->SpawnActor<ATempleBrazierFlame>(
			Actor->GetActorLocation() + FVector(0, 0, 120 * Actor->GetActorScale3D().Z), FRotator::ZeroRotator);
	}
}

void USunTempleSubsystem::SanctumShown()
{
	if (SanctumReady)
		return;
	SanctumReady = true;
	AddFlames(SanctumStream);
	if (UClass* BossClass = SovereignClass.LoadSynchronous())
	{
		const FTransform SpawnTransform(FRotator(0, 180, 0), FVector(150000, 0, 10));
		auto* Encounter = GetWorld()->SpawnActorDeferred<ADesertBossEncounter>(
			ADesertBossEncounter::StaticClass(), SpawnTransform, nullptr, nullptr,
			ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (Encounter)
		{
			Encounter->BossClass = BossClass;
			Encounter->ZoneRadius = 4650.f;
			Encounter->RespawnDelay = 240.f;
			UGameplayStatics::FinishSpawningActor(Encounter, SpawnTransform);
		}
	}
	if (auto* Gate = GetWorld()->SpawnActor<ADesertBossPortal>(FVector(146650, 1600, 10), FRotator::ZeroRotator))
	{
		Gate->Initialize(false, FVector(108400, 0, 1200));
		Gate->TempleReturn = true;
		Gate->SetLifeSpan(0.f);
	}
}

bool USunTempleSubsystem::BeginSanctumTravel(ACharacter* InCharacter, const FVector& InDestination, bool InFollow)
{
	if (!IsValid(InCharacter) || !SanctumReady || !SanctumStream || !SanctumStream->IsLevelVisible())
		return false;
	auto* Travel = GetWorld()->SpawnActor<ATempleLightTravel>();
	if (!Travel)
		return false;
	if (!Travel->Initialize(InCharacter, InDestination, InFollow))
	{
		Travel->Destroy();
		return false;
	}
	return true;
}
