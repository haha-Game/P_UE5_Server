#include "Game/World/TempleSanctum.h"
#include "Game/World/SunTempleSubsystem.h"
#include "Game/Bosses/DesertBossPortal.h"
#include "Game/Combat/S1SkillComponent.h"
#include "Game/Combat/S1HealthComponent.h"
#include "Game/Party/S1PartySubsystem.h"
#include "Game/UI/DesertHUD.h"
#include "Components/StaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"
#include "Camera/CameraComponent.h"
#include "Components/WidgetComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Kismet/GameplayStatics.h"
#include "AIController.h"
#include "BrainComponent.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	void Cosmetic(UStaticMeshComponent* InMesh)
	{
		InMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		InMesh->SetGenerateOverlapEvents(false);
		InMesh->SetCastShadow(false);
		if (!InMesh->GetOwner()->HasAnyFlags(RF_ClassDefaultObject))
			InMesh->SetCanEverAffectNavigation(false);
		InMesh->SetReceivesDecals(false);
	}

	const FVector SunFocus(111030, 0, 2550);
}

ATempleBrazierFlame::ATempleBrazierFlame()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = .04f;
	Flames = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("FlameTongues"));
	SetRootComponent(Flames);
	Embers = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("RisingEmbers"));
	Embers->SetupAttachment(Flames);
	Glow = CreateDefaultSubobject<UPointLightComponent>(TEXT("FlickeringFirelight"));
	Glow->SetupAttachment(Flames);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Plane(TEXT("/Engine/BasicShapes/Plane"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Fire(TEXT("/Game/Asset/SunTemple/VFX/M_TempleFlame"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Spark(TEXT("/Game/Asset/DesertBosses/VFX/M_BossWisp"));
	Flames->SetStaticMesh(Plane.Object);
	Flames->SetMaterial(0, Fire.Object);
	Embers->SetStaticMesh(Plane.Object);
	Embers->SetMaterial(0, Spark.Object);
	Cosmetic(Flames);
	Cosmetic(Embers);
	Glow->SetLightColor(FLinearColor(1.f, .22f, .025f));
	Glow->SetIntensity(700.f);
	Glow->SetAttenuationRadius(650.f);
	Glow->SetCastShadows(false);
}

void ATempleBrazierFlame::BeginPlay()
{
	Super::BeginPlay();
	Phase = FMath::FRand() * 10.f;
	for (int32 i = 0; i < 7; ++i)
		Flames->AddInstance(FTransform::Identity);
	for (int32 i = 0; i < 14; ++i)
		Embers->AddInstance(FTransform::Identity);
	if (auto* Material = Embers->CreateDynamicMaterialInstance(0))
		Material->SetVectorParameterValue(TEXT("Tint"), FLinearColor(4.f, 1.1f, .06f));
}

void ATempleBrazierFlame::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(this, 0);
	const float Distance = Camera ? FVector::DistSquared(Camera->GetCameraLocation(), GetActorLocation()) : FLT_MAX;
	const bool Nearby = Distance < FMath::Square(6500.f);
	Flames->SetVisibility(Nearby);
	Embers->SetVisibility(Nearby);
	Glow->SetVisibility(Nearby);
	if (!Nearby)
		return;
	const float Time = GetWorld()->GetTimeSeconds() + Phase;
	// Vertical billboard: the base stays planted inside the bowl.
	FVector Direction = Camera->GetCameraLocation() - GetActorLocation();
	Direction.Z = 0;
	const FQuat Billboard = FQuat::FindBetweenNormals(
		FVector::UpVector, (Camera->GetCameraLocation() - GetActorLocation()).GetSafeNormal());
	for (int32 i = 0; i < 7; ++i)
	{
		const float Angle = i * 2.39996f;
		const float Height = (i == 0 ? 190.f : 125.f) * (1.f + .12f * FMath::Sin(Time * 5.f + i));
		const FVector Position(i ? FMath::Cos(Angle) * 30.f : 0, i ? FMath::Sin(Angle) * 30.f : 0, Height * .47f);
		// Plane local Y is kept vertical, its normal faces the camera horizontally.
		const FVector Normal = Direction.GetSafeNormal();
		const FQuat Upright = FRotationMatrix::MakeFromYZ(FVector::UpVector, Normal).ToQuat();
		Flames->UpdateInstanceTransform(i, FTransform(Upright, Position, FVector(i ? .7f : 1.05f, Height / 100.f, 1)),
										false, false, true);
	}
	for (int32 i = 0; i < 14; ++i)
	{
		const float T = FMath::Fmod(Time * .35f + i * .137f, 1.f);
		const float Angle = i * 2.39996f + T * 2.f;
		const FVector Position(FMath::Cos(Angle) * (20 + T * 70), FMath::Sin(Angle) * (20 + T * 70), 50 + T * 310);
		Embers->UpdateInstanceTransform(i, FTransform(Billboard, Position, FVector(.035f, .09f, 1) * (1.f - T)), false,
										false, true);
	}
	Flames->MarkRenderStateDirty();
	Embers->MarkRenderStateDirty();
	Glow->SetIntensity(650.f + 140.f * FMath::Sin(Time * 11) + 70.f * FMath::Sin(Time * 17));
}

ATempleLightTravel::ATempleLightTravel()
{
	PrimaryActorTick.bCanEverTick = true;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("TravelOrigin")));
	TravelCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("TravelCamera"));
	TravelCamera->SetupAttachment(GetRootComponent());
	TravelCamera->SetConstraintAspectRatio(false);
	Core = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("CharacterLight"));
	Core->SetupAttachment(GetRootComponent());
	Trails = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("SpiralLightTrails"));
	Trails->SetupAttachment(GetRootComponent());
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Plane(TEXT("/Engine/BasicShapes/Plane"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Light(TEXT("/Game/Asset/SunTemple/VFX/M_TravelCore"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Wisp(TEXT("/Game/Asset/DesertBosses/VFX/M_BossWisp"));
	Core->SetStaticMesh(Sphere.Object);
	Core->SetMaterial(0, Light.Object);
	Cosmetic(Core);
	Trails->SetStaticMesh(Plane.Object);
	Trails->SetMaterial(0, Wisp.Object);
	Cosmetic(Trails);
}

bool ATempleLightTravel::Initialize(ACharacter* InCharacter, const FVector& InDestination, bool InFollow)
{
	if (!IsValid(InCharacter) || InCharacter->Tags.Contains(TEXT("TempleLightTravel")))
		return false;
	Character = InCharacter;
	Destination = InDestination;
	Follow = InFollow;
	Start = Character->GetActorLocation() + FVector(0, 0, 40);
	OriginalScale = Character->GetMesh()->GetRelativeScale3D();
	OriginalVisible = Character->GetMesh()->IsVisible();
	TArray<USceneComponent*> AttachedComponents;
	Character->GetMesh()->GetChildrenComponents(true, AttachedComponents);
	for (auto* Child : AttachedComponents)
		if (Child->IsVisible())
			VisibleChildren.Add(Child);
	OriginalTick = Character->IsActorTickEnabled();
	OriginalMode = Character->GetCharacterMovement()->MovementMode;
	Character->Tags.AddUnique(TEXT("TempleLightTravel"));
	Character->GetCharacterMovement()->StopMovementImmediately();
	Character->GetCharacterMovement()->DisableMovement();
	Character->SetActorTickEnabled(false);
	if (auto* Skills = Character->FindComponentByClass<US1SkillComponent>())
		Skills->CancelCast();
	if (auto* PC = Cast<APlayerController>(Character->GetController()))
	{
		OriginalView = PC->GetControlRotation();
		PC->SetIgnoreMoveInput(true);
		PC->SetIgnoreLookInput(true);
		if (PC->IsLocalController())
		{
			OriginalViewTarget = PC->GetViewTarget();
			FVector CameraLocation;
			PC->GetPlayerViewPoint(CameraLocation, OriginalCameraRotation);
			CameraOffset = CameraLocation - Start;
			TravelCamera->SetWorldLocationAndRotation(CameraLocation, OriginalCameraRotation);
			TravelCamera->SetFieldOfView(PC->PlayerCameraManager->GetFOVAngle());
			PC->SetViewTarget(this);
		}
	}
	if (auto* AI = Cast<AAIController>(Character->GetController()))
	{
		AI->StopMovement();
		if (AI->GetBrainComponent())
			AI->GetBrainComponent()->PauseLogic(TEXT("Temple travel"));
	}
	TArray<UWidgetComponent*> Widgets;
	Character->GetComponents(Widgets);
	for (auto* Widget : Widgets)
		if (Widget->IsVisible())
		{
			VisibleWidgets.Add(Widget);
			Widget->SetVisibility(false);
		}
	TrailMaterial = Trails->CreateDynamicMaterialInstance(0);
	if (TrailMaterial)
		TrailMaterial->SetVectorParameterValue(TEXT("Tint"), FLinearColor(7.f, 3.2f, .35f));
	for (int32 i = 0; i < 64; ++i)
		Trails->AddInstance(FTransform::Identity);
	return true;
}

void ATempleLightTravel::RestoreCharacter()
{
	if (Restored || !IsValid(Character))
		return;
	Restored = true;
	Character->GetMesh()->SetRelativeScale3D(OriginalScale);
	Character->GetMesh()->SetVisibility(OriginalVisible, false);
	for (const auto& Child : VisibleChildren)
		if (IsValid(Child))
			Child->SetVisibility(true, false);
	for (UWidgetComponent* Widget : VisibleWidgets)
		if (IsValid(Widget))
			Widget->SetVisibility(true);
	Character->SetActorTickEnabled(OriginalTick);
	Character->GetCharacterMovement()->SetMovementMode(static_cast<EMovementMode>(OriginalMode));
	Character->Tags.Remove(TEXT("TempleLightTravel"));
	if (auto* PC = Cast<APlayerController>(Character->GetController()))
	{
		PC->SetViewTarget(OriginalViewTarget.IsValid() ? OriginalViewTarget.Get() : Character.Get());
		PC->SetIgnoreMoveInput(false);
		PC->SetIgnoreLookInput(false);
		PC->SetControlRotation(OriginalView);
		PC->PlayerCameraManager->StartCameraFade(1, 0, .55f, FLinearColor(1, .75f, .35f), false, false);
	}
	if (Character->IsPlayerControlled())
		if (auto* Party = GetWorld()->GetSubsystem<US1PartySubsystem>())
			Party->EndCameraLook();
	if (auto* AI = Cast<AAIController>(Character->GetController()))
		if (AI->GetBrainComponent())
			AI->GetBrainComponent()->ResumeLogic(TEXT("Temple arrival"));
}

void ATempleLightTravel::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Age += DeltaSeconds;
	if (!IsValid(Character))
	{
		Destroy();
		return;
	}
	const float T = FMath::Clamp((Age - .4f) / 1.8f, 0.f, 1.f);
	const float Ease = T * T;
	const FVector Bend(0, FMath::Sin(T * 2 * PI) * 240.f * (1 - T), FMath::Sin(T * PI) * 380.f);
	const FVector Position = FMath::Lerp(Start, SunFocus, Ease) + Bend;
	if (auto* PC = Cast<APlayerController>(Character->GetController()); PC && PC->IsLocalController())
	{
		const FVector CameraPosition = Position + CameraOffset * (1.f - .45f * Ease);
		TravelCamera->SetWorldLocation(CameraPosition);
		const FQuat Aim = (Position - CameraPosition).Rotation().Quaternion();
		TravelCamera->SetWorldRotation(
			FQuat::Slerp(OriginalCameraRotation.Quaternion(), Aim, FMath::SmoothStep(0.f, .75f, Age)));
	}
	Core->SetWorldLocation(Position);
	Core->SetWorldScale3D(FVector((.3f + .7f * FMath::Clamp(Age * 2, 0.f, 1.f)) * (1.f - .8f * T)));
	Character->GetMesh()->SetRelativeScale3D(OriginalScale * FMath::Max(.02f, 1.f - Age / .6f));
	if (Age > .55f)
		Character->GetMesh()->SetVisibility(false, true);
	const auto* Camera = UGameplayStatics::GetPlayerCameraManager(this, 0);
	for (int32 i = 0; i < 64; ++i)
	{
		const float Tail = FMath::Clamp(T - (i % 16) * .012f, 0.f, 1.f);
		const float Angle = Age * 11.f + i * 2.39996f;
		const float Radius = (1 - Tail) * (45 + (i % 4) * 15);
		FVector Point = FMath::Lerp(Start, SunFocus, Tail * Tail) +
						FVector(0, FMath::Sin(Tail * 2 * PI) * 240.f * (1 - Tail), FMath::Sin(Tail * PI) * 380.f);
		Point += FVector(FMath::Cos(Angle) * Radius, FMath::Sin(Angle) * Radius, FMath::Sin(Angle * .7f) * Radius);
		const FQuat Facing =
			Camera ? FQuat::FindBetweenNormals(FVector::UpVector, (Camera->GetCameraLocation() - Point).GetSafeNormal())
				   : FQuat::Identity;
		Trails->UpdateInstanceTransform(i, FTransform(Facing, Point, FVector(.12f, .7f, 1) * (1.f - .7f * T)), true,
										false, true);
	}
	Trails->MarkRenderStateDirty();
	if (Age >= 2.f && !Faded)
	{
		Faded = true;
		if (auto* PC = Cast<APlayerController>(Character->GetController()))
			PC->PlayerCameraManager->StartCameraFade(0, 1, .35f, FLinearColor(1, .75f, .35f), false, true);
	}
	if (Age >= 2.4f)
	{
		if (Character->TeleportTo(Destination, FRotator::ZeroRotator))
		{
			RestoreCharacter();
			if (auto* PC = Cast<APlayerController>(Character->GetController()))
				PC->SetControlRotation(FRotator(-12, 0, 0));
			if (Follow)
				if (auto* Party = GetWorld()->GetSubsystem<US1PartySubsystem>())
					Party->RequestPortalFollow(Destination);
			Destroy();
		}
		else if (Age > 3.2f)
		{
			RestoreCharacter();
			Destroy();
		}
	}
}

void ATempleLightTravel::EndPlay(const EEndPlayReason::Type InReason)
{
	RestoreCharacter();
	Super::EndPlay(InReason);
}

ATempleSanctumGate::ATempleSanctumGate()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = .1f;
	Seal = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("FloorSunSeal"));
	SetRootComponent(Seal);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Plane(TEXT("/Engine/BasicShapes/Plane"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Art(TEXT("/Game/Asset/SunTemple/VFX/M_SanctumSeal"));
	Seal->SetStaticMesh(Plane.Object);
	Seal->SetMaterial(0, Art.Object);
	Seal->SetRelativeScale3D(FVector(17, 17, 1));
	Cosmetic(Seal);
}

void ATempleSanctumGate::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	auto* PC = UGameplayStatics::GetPlayerController(this, 0);
	auto* Player = PC ? Cast<ACharacter>(PC->GetPawn()) : nullptr;
	if (!Player)
	{
		ClosePrompt();
		return;
	}
	const float Distance = FVector::Dist2D(Player->GetActorLocation(), GetActorLocation());
	const auto* Health = Player->FindComponentByClass<US1HealthComponent>();
	if (Distance > 820 || FMath::Abs(Player->GetActorLocation().Z - GetActorLocation().Z) > 250 ||
		Player->Tags.Contains(TEXT("TempleLightTravel")) || (Health && !Health->IsAlive()))
	{
		ClosePrompt();
		if (Distance > 950)
			Dismissed = false;
		return;
	}
	if (!Prompt && !Dismissed)
	{
		Prompt = CreateWidget<UDesertPortalPrompt>(PC);
		Prompt->SanctumGate = this;
		Prompt->AddToViewport(110);
		if (auto* Party = GetWorld()->GetSubsystem<US1PartySubsystem>())
			Party->EndCameraLook();
		FInputModeGameAndUI Mode;
		Mode.SetWidgetToFocus(Prompt->TakeWidget());
		Mode.SetHideCursorDuringCapture(false);
		PC->SetInputMode(Mode);
		PC->bShowMouseCursor = true;
	}
}

void ATempleSanctumGate::Respond(bool InAccept)
{
	Dismissed = true;
	ClosePrompt();
	if (!InAccept)
		return;
	auto* Player = Cast<ACharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	if (!Player || FVector::Dist2D(Player->GetActorLocation(), GetActorLocation()) > 820)
		return;
	if (auto* Temple = GetWorld()->GetSubsystem<USunTempleSubsystem>())
	{
		if (!Temple->BeginSanctumTravel(Player, FVector(145800, 0, 110), true))
		{
			Dismissed = false;
			if (auto* PC = Cast<APlayerController>(Player->GetController()))
				if (auto* HUD = Cast<ADesertHUD>(PC->GetHUD()); HUD && HUD->HUDWidget)
					HUD->HUDWidget->ShowCombatNotice(
						FText::FromString(TEXT("보스방을 불러오는 중입니다. 잠시만 기다려 주세요.")));
		}
	}
}

void ATempleSanctumGate::ClosePrompt()
{
	if (!Prompt)
		return;
	Prompt->RemoveFromParent();
	Prompt = nullptr;
	if (auto* PC = UGameplayStatics::GetPlayerController(this, 0))
	{
		FInputModeGameAndUI Mode;
		Mode.SetHideCursorDuringCapture(false);
		PC->SetInputMode(Mode);
		PC->bShowMouseCursor = true;
	}
}

void ATempleSanctumGate::EndPlay(const EEndPlayReason::Type InReason)
{
	ClosePrompt();
	Super::EndPlay(InReason);
}
