#include "Game/Combat/S1AreaSpell.h"
#include "Game/Combat/S1HealthComponent.h"
#include "Game/Monsters/DesertMonster.h"
#include "Components/StaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/StaticMesh.h"
#include "Engine/OverlapResult.h"
#include "Kismet/GameplayStatics.h"
#include "UObject/ConstructorHelpers.h"

AS1AreaSpell::AS1AreaSpell()
{
	PrimaryActorTick.bCanEverTick = true;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("AreaRoot")));
	ConstructorHelpers::FObjectFinder<UStaticMesh> Plane(TEXT("/Engine/BasicShapes/Plane"));
	ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere"));
	ConstructorHelpers::FObjectFinder<UStaticMesh> Cone(TEXT("/Engine/BasicShapes/Cone"));
	for (const TCHAR* Name : {TEXT("M_AreaGlyph"), TEXT("M_AreaFlame"), TEXT("M_AreaRock")})
	{
		ConstructorHelpers::FObjectFinder<UMaterialInterface> Material(
			*(FString(TEXT("/Game/Asset/Skills/Area/")) + Name));
		Materials.Add(Material.Object);
	}
	Glyph = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("GroundSigil"));
	Glyph->SetupAttachment(RootComponent);
	Glyph->SetStaticMesh(Plane.Object);
	for (int32 i = 0; i < 3; ++i)
	{
		auto* Ring = CreateDefaultSubobject<UStaticMeshComponent>(*FString::Printf(TEXT("ShockRing%d"), i));
		Ring->SetupAttachment(RootComponent);
		Ring->SetStaticMesh(Plane.Object);
		Rings.Add(Ring);
		auto* Meteor = CreateDefaultSubobject<UStaticMeshComponent>(*FString::Printf(TEXT("Meteor%d"), i));
		Meteor->SetupAttachment(RootComponent);
		Meteor->SetStaticMesh(Sphere.Object);
		Meteors.Add(Meteor);
		auto* Flame = CreateDefaultSubobject<UStaticMeshComponent>(*FString::Printf(TEXT("Flame%d"), i));
		Flame->SetupAttachment(RootComponent);
		Flame->SetStaticMesh(Cone.Object);
		Flames.Add(Flame);
	}
	Sparks = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Embers"));
	Sparks->SetupAttachment(RootComponent);
	Sparks->SetStaticMesh(Cone.Object);
	Sparks->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Sparks->SetCastShadow(false);
	Flash = CreateDefaultSubobject<UPointLightComponent>(TEXT("ImpactFlash"));
	Flash->SetupAttachment(RootComponent);
	Flash->SetRelativeLocation(FVector(0, 0, 150));
	Flash->SetAttenuationRadius(1100);
	Flash->SetCastShadows(false);
	Flash->SetIntensity(0);
	TArray<UStaticMeshComponent*> Parts = {Glyph};
	for (UStaticMeshComponent* Part : Rings)
		Parts.Add(Part);
	for (UStaticMeshComponent* Part : Meteors)
		Parts.Add(Part);
	for (UStaticMeshComponent* Part : Flames)
		Parts.Add(Part);
	for (auto* Part : Parts)
	{
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetCastShadow(false);
		Part->SetCanEverAffectNavigation(false);
		Part->SetReceivesDecals(false);
	}
}

void AS1AreaSpell::Initialize(int32 InSlot, float InDamage, bool InApplyDamage)
{
	Slot = InSlot;
	Damage = InDamage;
	ApplyDamage = InApplyDamage;
	Radius = Slot == 7 ? 650.f : 750.f;
	const FLinearColor Color = Slot == 7 ? FLinearColor(1.f, .55f, .025f) : FLinearColor(1.f, .075f, .008f);
	auto Assign = [this, Color](UStaticMeshComponent* Part, int32 MaterialIndex, float Mode)
	{
		if (!Materials.IsValidIndex(MaterialIndex) || !Materials[MaterialIndex])
			return;
		auto* MID = UMaterialInstanceDynamic::Create(Materials[MaterialIndex], this);
		Part->SetMaterial(0, MID);
		MID->SetVectorParameterValue(TEXT("Tint"), Color * 1.7f);
		MID->SetScalarParameterValue(TEXT("Mode"), Mode);
		DynamicMaterials.Add(MID);
	};
	Assign(Glyph, 0, 0);
	Glyph->SetRelativeLocation(FVector(0, 0, 5));
	Glyph->SetRelativeScale3D(FVector(Radius * 2 / 100.f));
	for (int32 i = 0; i < 3; ++i)
	{
		Assign(Rings[i], 0, 1);
		Rings[i]->SetRelativeLocation(FVector(0, 0, 8 + i * 3));
		Assign(Meteors[i], 2, 0);
		Assign(Flames[i], 1, 0);
		Meteors[i]->SetVisibility(Slot == 8);
		Flames[i]->SetVisibility(Slot == 8);
	}
	Assign(Sparks, 1, 0);
	for (int32 i = 0; i < 32; ++i)
		Sparks->AddInstance(FTransform(FRotator::ZeroRotator, FVector(0, 0, -100), FVector(.035f, .035f, .13f)));
	Flash->SetLightColor(Color);
	SetLifeSpan(4.2f);
}

void AS1AreaSpell::ApplyPulse(float InDamage)
{
	if (!ApplyDamage)
		return;
	TArray<FOverlapResult> Hits;
	FCollisionQueryParams Query(SCENE_QUERY_STAT(AreaSpell), false, GetOwner());
	const FVector Origin = GetActorLocation() + FVector(0, 0, 90);
	GetWorld()->OverlapMultiByObjectType(Hits, Origin, FQuat::Identity, FCollisionObjectQueryParams(ECC_Pawn),
										 FCollisionShape::MakeSphere(Radius), Query);
	TSet<AActor*> Seen;
	for (const auto& Hit : Hits)
	{
		AActor* Actor = Hit.GetActor();
		if (!Actor || !Actor->IsA<ADesertMonster>() || Seen.Contains(Actor))
			continue;
		Seen.Add(Actor);
		FHitResult Wall;
		FCollisionQueryParams Sight = Query;
		Sight.AddIgnoredActor(Actor);
		Sight.AddIgnoredActor(this);
		if (!GetWorld()->LineTraceSingleByChannel(Wall, Origin, Actor->GetActorLocation(), ECC_Visibility, Sight))
			UGameplayStatics::ApplyDamage(Actor, InDamage, GetInstigatorController(), this, nullptr);
	}
}

void AS1AreaSpell::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Age += DeltaSeconds;
	const float Impact = Slot == 7 ? .45f : 1.05f;
	if (Pulses == 0 && Age >= Impact)
	{
		ApplyPulse(Damage);
		++Pulses;
	}
	if (Slot == 8 && Pulses == 1 && Age >= 1.55f)
	{
		ApplyPulse(Damage * .4f);
		++Pulses;
	}
	if (Slot == 8 && Pulses == 2 && Age >= 2.05f)
	{
		ApplyPulse(Damage * .4f);
		++Pulses;
	}
	const float Fade = FMath::Clamp((4.f - Age) / 1.4f, 0.f, 1.f);
	for (UMaterialInstanceDynamic* MID : DynamicMaterials)
	{
		MID->SetScalarParameterValue(TEXT("Age"), Age);
		MID->SetScalarParameterValue(TEXT("Fade"), Fade);
	}
	Glyph->SetRelativeRotation(FRotator(0, Age * (Slot == 7 ? 32.f : -18.f), 0));
	for (int32 i = 0; i < 3; ++i)
	{
		const float Life = FMath::Max(0.f, Age - Impact - i * .16f);
		const float Scale = FMath::Clamp(Life * 1.8f, 0.f, 1.3f) * Radius * 2 / 100.f;
		Rings[i]->SetRelativeScale3D(FVector(Scale, Scale, 1));
		Rings[i]->SetVisibility(Life > 0 && Life < .85f);
		if (Slot == 8)
		{
			const float Start = .15f + i * .5f, End = 1.05f + i * .5f;
			const float Alpha = FMath::Clamp((Age - Start) / (End - Start), 0.f, 1.f);
			const FVector Landing = FVector(FMath::Cos(i * 2.094f), FMath::Sin(i * 2.094f), 0) * (i ? 260.f : 0.f);
			const FVector Position = Landing + FVector(-450.f * (1 - Alpha), 0, 1900.f * (1 - Alpha));
			Meteors[i]->SetVisibility(Age >= Start && Age < End);
			Flames[i]->SetVisibility(Age >= Start && Age < End);
			Meteors[i]->SetRelativeLocation(Position);
			Meteors[i]->SetRelativeScale3D(FVector(1.9f, 1.5f, 2.1f));
			Meteors[i]->SetRelativeRotation(FRotator(Age * 95.f, i * 82.f, Age * 35.f));
			const FVector TailDirection = FVector(-450.f, 0.f, 1900.f).GetSafeNormal();
			Flames[i]->SetRelativeLocation(Position + TailDirection * 280.f);
			Flames[i]->SetRelativeScale3D(FVector(2.6f, 2.6f, 8.f));
			Flames[i]->SetRelativeRotation(FQuat::FindBetweenNormals(FVector::UpVector, TailDirection));
		}
	}
	const float BurstAge = FMath::Max(0.f, Age - Impact);
	for (int32 i = 0; i < 32; ++i)
	{
		const float Phase = i * 2.399963f, Speed = 170.f + (i % 7) * 48.f;
		const FVector Pos = FVector(FMath::Cos(Phase) * Speed * BurstAge, FMath::Sin(Phase) * Speed * BurstAge,
									60.f + BurstAge * (280.f + i % 5 * 75.f) - 190.f * BurstAge * BurstAge);
		const float Size = BurstAge > 0 && Pos.Z > 0 ? .11f * Fade : 0.f;
		Sparks->UpdateInstanceTransform(
			i, FTransform(FRotator(i * 11.f, Age * 80.f + i * 31.f, 0), Pos, FVector(Size, Size, Size * 3.5f)), false,
			i == 31, true);
	}
	const float Pulse = FMath::Max(0.f, 1.f - FMath::Abs(Age - Impact) / .3f);
	Flash->SetIntensity(Pulse * 9000.f);
}
