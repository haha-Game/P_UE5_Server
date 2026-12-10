#include "Game/Bosses/BossImpactEffect.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Camera/PlayerCameraManager.h"
#include "Kismet/GameplayStatics.h"
#include "UObject/ConstructorHelpers.h"

UBossImpactShake::UBossImpactShake(const FObjectInitializer& InInitializer) : Super(InInitializer)
{
	bSingleInstance = true;
	SetRootShakePattern(CreateDefaultSubobject<UBossImpactPattern>(TEXT("ImpactPattern")));
}

void UBossImpactPattern::UpdateShakePatternImpl(const FCameraShakePatternUpdateParams& Params,
												FCameraShakePatternUpdateResult& OutResult)
{
	Age += Params.DeltaTime;
	const float Fade = FMath::Square(FMath::Max(0.f, 1.f - Age / .55f));
	OutResult.Location = FVector(0, FMath::Sin(Age * 83.f) * 3.f, FMath::Sin(Age * 67.f) * 5.f) * Fade;
	OutResult.Rotation = FRotator(FMath::Sin(Age * 57.f) * .65f, 0, FMath::Sin(Age * 71.f) * .3f) * Fade;
}

ABossImpactEffect::ABossImpactEffect()
{
	PrimaryActorTick.bCanEverTick = true;
	Dust = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("GroundDust"));
	SetRootComponent(Dust);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Plane(TEXT("/Engine/BasicShapes/Plane"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Art(TEXT("/Game/Asset/DesertBosses/VFX/M_BossDust"));
	Dust->SetStaticMesh(Plane.Object);
	Dust->SetMaterial(0, Art.Object);
	Dust->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Dust->SetCastShadow(false);
	Dust->SetCanEverAffectNavigation(false);
	Dust->SetReceivesDecals(false);
	Dust->SetCullDistance(12000.f);
}

void ABossImpactEffect::Emit(UWorld* InWorld, const FVector& InLocation, float InSize, float InShake)
{
	if (!InWorld)
		return;
	APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(InWorld, 0);
	const float Distance = Camera ? FVector::Dist(Camera->GetCameraLocation(), InLocation) : FLT_MAX;
	if (Distance > 10000.f)
		return;
	if (InShake > 0 && Camera && Distance < 6500.f)
		Camera->StartCameraShake(UBossImpactShake::StaticClass(), InShake * FMath::Square(1.f - Distance / 6500.f));
	ABossImpactEffect* Effect =
		InWorld->SpawnActor<ABossImpactEffect>(InLocation + FVector(0, 0, 20), FRotator::ZeroRotator);
	if (!Effect)
		return;
	Effect->Size = InSize;
	Effect->Material = Effect->Dust->CreateDynamicMaterialInstance(0);
	for (int32 i = 0; i < 12; ++i)
		Effect->Dust->AddInstance(FTransform::Identity);
	Effect->SetLifeSpan(1.35f);
}

void ABossImpactEffect::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Age += DeltaSeconds;
	const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(this, 0);
	const FQuat Facing =
		Camera ? FQuat::FindBetweenNormals(FVector::UpVector,
										   (Camera->GetCameraLocation() - GetActorLocation()).GetSafeNormal())
			   : FQuat::Identity;
	if (Material)
		Material->SetScalarParameterValue(TEXT("Fade"),
										  FMath::Clamp(Age * 12.f, 0.f, 1.f) * FMath::Max(0.f, 1.f - Age / 1.35f));
	for (int32 i = 0; i < 12; ++i)
	{
		const float Angle = i * 2.39996f;
		const float Radius = Size * (45.f + Age * 200.f) * (1.f + (i % 3) * .2f);
		const FVector Position(FMath::Cos(Angle) * Radius, FMath::Sin(Angle) * Radius, Size * (15.f + Age * 90.f));
		const float Scale = Size * (.65f + Age * 1.7f);
		Dust->UpdateInstanceTransform(i, FTransform(Facing, Position, FVector(Scale, Scale * .7f, 1)), false, false,
									  true);
	}
	Dust->MarkRenderStateDirty();
}
