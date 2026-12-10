#include "Game/Combat/S1SkillComponent.h"
#include "Game/Arena/ArenaSubsystem.h"
#include "Game/Combat/S1PveSubsystem.h"
#include "Game/Town/DesertTown.h"
#include "Game/Combat/S1SkillProjectile.h"
#include "Game/Combat/S1Targeting.h"
#include "Game/Combat/S1HealthComponent.h"
#include "Game/UI/DesertHUD.h"
#include "Components/InputComponent.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInterface.h"
#include "Engine/World.h"
#include "UObject/ConstructorHelpers.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Animation/AnimInstance.h"
#include "Engine/StaticMesh.h"
#include "Game/Combat/S1AreaSpell.h"
#include "Game/Combat/S1BasicAttackComponent.h"
#include "TimerManager.h"
#include "EngineUtils.h"
#include "Game/Combat/S1ProfessionAbility.h"
#include "Components/WidgetComponent.h"
#include "Components/CapsuleComponent.h"
#include "Game/UI/SkillCastWidget.h"
#include "Game/Party/S1PartySubsystem.h"
#include "Game/Party/S1PartyCompanion.h"
#include "Kismet/GameplayStatics.h"

US1SkillComponent::US1SkillComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickInterval = 0.f;
	ConstructorHelpers::FObjectFinder<UStaticMesh> StaffAsset(
		TEXT("/Game/Asset/PlayerSkins/Apple/Combat/Staff/SM_DesertStaff"));
	StaffMesh = StaffAsset.Object;
	ConstructorHelpers::FClassFinder<UAnimInstance> CastLayer(
		TEXT("/Game/Blueprints/Player/Animation/ABP_StaffCastLayer"));
	CastLayerClass = CastLayer.Class;
	const TCHAR* Names[] = {TEXT("Fire"), TEXT("Ice"),	  TEXT("Lightning"), TEXT("Venom"),
							TEXT("Wind"), TEXT("Arcane"), TEXT("Solar"),	 TEXT("Meteor")};
	const float Damage[] = {65, 32, 95, 75, 45, 110, 100, 180};
	const float Cooldown[] = {2, 4, 5, 6, 3, 7, 9, 14};
	const float Speed[] = {1500, 2100, 3000, 1100, 2400, 1700, 1300, 900};
	const float Radius[] = {28, 18, 22, 32, 40, 35, 50, 65};
	const float Blast[] = {150, 0, 0, 220, 0, 180, 300, 420};
	for (int32 i = 0; i < 8; ++i)
	{
		FS1SkillDefinition Skill;
		Skill.Name = Names[i];
		Skill.Damage = Damage[i];
		Skill.Cooldown = Cooldown[i];
		Skill.Speed = Speed[i];
		Skill.Radius = Radius[i];
		Skill.BlastRadius = Blast[i];
		Skill.ManaCost = 12.f + i * 6.f;
		// Native defaults retain cook dependencies even when the inherited Blueprint component is regenerated.
		ConstructorHelpers::FObjectFinder<UTexture2D> Icon(
			*(FString(TEXT("/Game/Asset/Skills/Icons/T_Skill_")) + Names[i]));
		ConstructorHelpers::FObjectFinder<UMaterialInterface> Effect(
			*(FString(TEXT("/Game/Asset/Skills/Materials/MI_")) + Names[i]));
		Skill.Icon = Icon.Object;
		Skill.Material = Effect.Object;
		Skills.Add(Skill);
	}
}

void US1SkillComponent::BeginPlay()
{
	Super::BeginPlay();
	if (ACharacter* Character = Cast<ACharacter>(GetOwner()))
	{
		if (StaffMesh && Character->GetMesh()->DoesSocketExist(TEXT("hand_r")))
		{
			Staff = NewObject<UStaticMeshComponent>(GetOwner(), TEXT("DesertStaff"));
			Staff->SetStaticMesh(StaffMesh);
			Staff->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Staff->SetupAttachment(Character->GetMesh(), TEXT("hand_r"));
			Staff->SetAbsolute(false, false, true);
			Staff->SetRelativeLocation(FVector::ZeroVector);
			Staff->SetRelativeRotation(StaffGripRotation);
			Staff->RegisterComponent();
		}
		if (CastLayerClass)
			Character->GetMesh()->SetOverridePostProcessAnimBP(CastLayerClass);
		CastDisplay = NewObject<UWidgetComponent>(Character, TEXT("SkillCastDisplay"));
		CastDisplay->SetupAttachment(Character->GetRootComponent());
		CastDisplay->SetRelativeLocation(
			FVector(0, 0, Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() - 5.f));
		CastDisplay->SetWidgetSpace(EWidgetSpace::Screen);
		CastDisplay->SetDrawSize(FVector2D(230, 48));
		CastDisplay->SetWidgetClass(USkillCastWidget::StaticClass());
		CastDisplay->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		CastDisplay->RegisterComponent();
		CastDisplay->InitWidget();
		CastDisplay->SetVisibility(false);
	}
	Mana = MaxMana;
	ReadyTimes.Init(0.f, Skills.Num());
	for (FS1SkillDefinition& Skill : Skills)
	{
		const FString Name = Skill.Name.ToString();
		if (!Skill.Icon)
			Skill.Icon = LoadObject<UTexture2D>(nullptr, *(TEXT("/Game/Asset/Skills/Icons/T_Skill_") + Name));
		if (!Skill.Material)
			Skill.Material =
				LoadObject<UMaterialInterface>(nullptr, *(TEXT("/Game/Asset/Skills/Materials/MI_") + Name));
	}
	if (Profession != ES1Profession::Mage)
		EquipProfession();
}

void US1SkillComponent::SelectTarget()
{
	if (auto* Arena = GetWorld()->GetSubsystem<UArenaSubsystem>(); Arena && Arena->SelectOpponent())
		return;
	if (auto* Pawn = Cast<APawn>(GetOwner());
		Pawn && ADesertTown::TryInteract(Cast<APlayerController>(Pawn->GetController())))
		return;
	if (US1PartySubsystem* Party = GetWorld()->GetSubsystem<US1PartySubsystem>())
		Party->SelectUnderCursor();
}

void US1SkillComponent::BindInput(UInputComponent* InInput)
{
	InInput->BindKey(EKeys::LeftMouseButton, IE_Pressed, this, &US1SkillComponent::SelectTarget);
	const FKey Keys[] = {EKeys::One,  EKeys::Two, EKeys::Three, EKeys::Four,
						 EKeys::Five, EKeys::Six, EKeys::Seven, EKeys::Eight};
	for (int32 i = 0; i < 8; ++i)
	{
		FInputKeyBinding Binding(FInputChord(Keys[i]), IE_Pressed);
		Binding.KeyDelegate.GetDelegateForManualSet().BindWeakLambda(this,
																	 [this, i]()
																	 {
																		 TryCast(i + 1);
																	 });
		InInput->KeyBindings.Add(Binding);
	}
}

float US1SkillComponent::GetCooldownRemaining(int32 InSlot) const
{
	return ReadyTimes.IsValidIndex(InSlot - 1) && GetWorld()
			   ? FMath::Max(0.f, ReadyTimes[InSlot - 1] - GetWorld()->GetTimeSeconds())
			   : 0.f;
}

bool US1SkillComponent::TryCast(int32 InSlot)
{
	if (auto* Arena = GetWorld()->GetSubsystem<UArenaSubsystem>(); Arena && Arena->IsParticipant(GetOwner()))
		return Arena->RequestSkill(InSlot);
	if (GetOwner()->ActorHasTag(TEXT("TempleLightTravel")))
		return false;
	APawn* Pawn = Cast<APawn>(GetOwner());
	US1HealthComponent* Health = GetOwner()->FindComponentByClass<US1HealthComponent>();
	const int32 Index = InSlot - 1;
	if (!Pawn || !Pawn->IsLocallyControlled() || !Pawn->HasAuthority() || !Health || !Health->IsAlive() ||
		!Skills.IsValidIndex(Index) || !ReadyTimes.IsValidIndex(Index))
		return false;
	US1PartySubsystem* Party = GetWorld()->GetSubsystem<US1PartySubsystem>();
	AActor* Selected = Party ? Party->GetSelectedTarget() : nullptr;
	if (!Selected)
	{
		APlayerController* PC = Cast<APlayerController>(Pawn->GetController());
		ADesertHUD* HUD = PC ? Cast<ADesertHUD>(PC->GetHUD()) : nullptr;
		if (HUD && HUD->HUDWidget)
			HUD->HUDWidget->ShowCombatNotice(NSLOCTEXT("DesertHUD", "NoEnemySelected", "선택한 적이 없습니다"));
		return false;
	}
	if (!IsTargetInSkillRange(Selected, InSlot))
	{
		ShowCastFailure(TEXT("range"));
		return false;
	}
	if (const US1BasicAttackComponent* Attack = GetOwner()->FindComponentByClass<US1BasicAttackComponent>();
		Attack && Attack->Attacking)
		return false;
	const FS1SkillDefinition& Skill = Skills[Index];
	const float Now = GetWorld()->GetTimeSeconds();
	if (IsCasting())
	{
		ShowCastFailure(TEXT("casting"));
		return false;
	}
	if (!Skill.Material)
	{
		ShowCastFailure(TEXT("not_ready"));
		return false;
	}
	if (Mana < Skill.ManaCost)
	{
		ShowCastFailure(TEXT("mana"));
		return false;
	}
	if (GetCooldownRemaining(InSlot) > 0 || Now < GlobalReadyTime)
	{
		ShowCastFailure(TEXT("cooldown"));
		return false;
	}
	if (US1PveSubsystem::Enabled(GetWorld()))
		return GetWorld()->GetSubsystem<US1PveSubsystem>()->RequestCast(GetOwner(), Selected, InSlot);
	if (InSlot < 7)
	{
		Mana -= Skill.ManaCost;
		ReadyTimes[Index] = Now + Skill.Cooldown;
		GlobalReadyTime = Now + 1.1f;
	}
	const FVector Target = InSlot == 7 ? Pawn->GetActorLocation() : Selected->GetActorLocation();
	CastAtTarget(InSlot, Target, true);
	PendingCastCost = InSlot >= 7;
	PendingActor = Selected;
	RequiresTarget = true;
	return true;
}

void US1SkillComponent::CastAtTarget(int32 InSlot, const FVector& InTarget, bool InApplyDamage)
{
	if (!Skills.IsValidIndex(InSlot - 1) || GetWorld()->GetTimerManager().IsTimerActive(CastTimer))
		return;
	PendingSlot = InSlot;
	PendingTarget = InTarget;
	PendingApplyDamage = InApplyDamage;
	PendingActor.Reset();
	RequiresTarget = false;
	PendingCastCost = false;
	CastStartLocation = GetOwner()->GetActorLocation();
	CastDuration = InSlot >= 7 ? 3.f : Profession == ES1Profession::Warrior ? .7f : .42f;
	LastCastStart = GetWorld()->GetTimeSeconds();
	GetWorld()->GetTimerManager().SetTimer(CastTimer, this, &US1SkillComponent::ReleaseCast, CastDuration, false);
}

bool US1SkillComponent::IsCasting() const
{
	return NetworkCast || (GetWorld() && GetWorld()->GetTimerManager().IsTimerActive(CastTimer));
}

float US1SkillComponent::GetCastRemaining() const
{
	return IsCasting() ? FMath::Max(0.f, GetWorld()->GetTimerManager().GetTimerRemaining(CastTimer)) : 0.f;
}

bool US1SkillComponent::HasCastMovement() const
{
	if (NetworkCast)
		return false;
	const ACharacter* Character = Cast<ACharacter>(GetOwner());
	if (!Character || CastDuration < 3.f)
		return false;
	if (Character->ActorHasTag(TEXT("ArenaParticipant")))
	{
		const auto* Player = Cast<AS1Player>(Character);
		if (Player && !const_cast<AS1Player*>(Player)->IsMyPlayer())
			return false;
	}
	return Character->GetVelocity().SizeSquared() > 25.f ||
		   !Character->GetPendingMovementInputVector().IsNearlyZero() ||
		   Character->GetCharacterMovement()->GetCurrentAcceleration().SizeSquared() > 1.f ||
		   FVector::DistSquared(Character->GetActorLocation(), CastStartLocation) > 9.f;
}

void US1SkillComponent::HideCastDisplay()
{
	if (!CastDisplay)
		return;
	if (UUserWidget* Display = CastDisplay->GetUserWidgetObject())
		Display->SetVisibility(ESlateVisibility::Collapsed);
	CastDisplay->SetVisibility(false);
}

void US1SkillComponent::CancelCast()
{
	NetworkProjectileId = 0;
	if (NetworkCast)
	{
		NetworkCast = false;
		GetWorld()->GetSubsystem<US1PveSubsystem>()->RequestCancel(GetOwner());
	}
	if (ArenaApprovedCast && PendingSlot >= 7 && ReadyTimes.IsValidIndex(PendingSlot - 1))
		ReadyTimes[PendingSlot - 1] = 0;
	ArenaApprovedCast = false;
	if (ApprovedAICast)
	{
		ApprovedAICast = false;
		if (ReadyTimes.IsValidIndex(PendingSlot - 1))
			ReadyTimes[PendingSlot - 1] = 0;
		if (auto* Party = GetWorld()->GetSubsystem<US1PartySubsystem>())
			Party->RequestCancelCast(Cast<AS1PartyCompanion>(GetOwner()));
	}
	GetWorld()->GetTimerManager().ClearTimer(CastTimer);
	PendingActor.Reset();
	PendingSlot = 0;
	LastCastStart = -100.f;
	PendingCastCost = false;
	RequiresTarget = false;
	UpdateNockedArrows();
	HideCastDisplay();
}

void US1SkillComponent::ReleaseCast()
{
	if (NetworkCast && !NetworkRelease)
		return;
	if (HasCastMovement())
	{
		CancelCast();
		return;
	}
	HideCastDisplay();
	if (RequiresTarget && !PendingActor.IsValid())
	{
		CancelCast();
		return;
	}
	APawn* Pawn = Cast<APawn>(GetOwner());
	US1HealthComponent* Health = GetOwner()->FindComponentByClass<US1HealthComponent>();
	if (!Pawn || !Health || !Health->IsAlive() || !Skills.IsValidIndex(PendingSlot - 1))
		return;
	if (PendingActor.IsValid() && !NetworkCast)
	{
		US1HealthComponent* TargetHealth = PendingActor->FindComponentByClass<US1HealthComponent>();
		if (!TargetHealth || !TargetHealth->IsAlive() || !IsTargetInSkillRange(PendingActor.Get(), PendingSlot))
		{
			CancelCast();
			return;
		}
		PendingTarget = PendingActor->GetActorLocation();
	}
	ApprovedAICast = false;
	if (ArenaApprovedCast)
	{
		ReadyTimes[PendingSlot - 1] = GetWorld()->GetTimeSeconds() + Skills[PendingSlot - 1].Cooldown;
		GlobalReadyTime = GetWorld()->GetTimeSeconds() + 1.1f;
		ArenaApprovedCast = false;
	}
	if (Profession != ES1Profession::Mage)
	{
		ReleaseProfessionSkill();
		return;
	}
	const FS1SkillDefinition& Skill = Skills[PendingSlot - 1];
	FActorSpawnParameters Params;
	Params.Owner = Pawn;
	Params.Instigator = Pawn;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (PendingSlot >= 7)
	{
		FVector Center = PendingSlot == 7 ? Pawn->GetActorLocation() : PendingTarget;
		FHitResult Ground;
		FCollisionQueryParams Query(SCENE_QUERY_STAT(AreaGround), false, Pawn);
		if (PendingActor.IsValid())
			Query.AddIgnoredActor(PendingActor.Get());
		// Query terrain object types, not the WorldStatic trace response on a monster capsule.
		if (!GetWorld()->LineTraceSingleByObjectType(Ground, Center + FVector(0, 0, 50), Center - FVector(0, 0, 3000),
													 FCollisionObjectQueryParams(ECC_WorldStatic), Query))
			return;
		Center = Ground.ImpactPoint;
		if (AS1AreaSpell* Area = GetWorld()->SpawnActor<AS1AreaSpell>(Center, FRotator::ZeroRotator, Params))
		{
			if (PendingCastCost)
			{
				Mana = FMath::Max(0.f, Mana - Skill.ManaCost);
				ReadyTimes[PendingSlot - 1] = GetWorld()->GetTimeSeconds() + Skill.Cooldown;
				GlobalReadyTime = GetWorld()->GetTimeSeconds() + .25f;
				PendingCastCost = false;
			}
			Area->Initialize(PendingSlot, Skill.Damage, PendingApplyDamage);
		}
		return;
	}
	const FVector Start = Staff ? Staff->GetComponentTransform().TransformPosition(FVector(0, 0, 85))
								: Pawn->GetActorLocation() + FVector(0, 0, 75);
	const FVector Direction = (PendingTarget - Start).GetSafeNormal();
	const int32 Count = PendingSlot == 2 ? 3 : 1;
	for (int32 i = 0; i < Count; ++i)
	{
		const FVector ShotDirection = Direction.RotateAngleAxis(Count == 3 ? (i - 1) * 8.f : 0.f, FVector::UpVector);
		if (AS1SkillProjectile* Shot =
				GetWorld()->SpawnActor<AS1SkillProjectile>(Start, ShotDirection.Rotation(), Params))
		{
			Shot->NetworkProjectileId = NetworkProjectileId;
			Shot->Initialize(Skill, ShotDirection, PendingSlot, PendingApplyDamage, PendingActor.Get());
		}
	}
}

void US1SkillComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorld()->GetTimerManager().ClearTimer(CastTimer);
	Super::EndPlay(EndPlayReason);
}

void US1SkillComponent::TickComponent(float DeltaTime, ELevelTick TickType,
									  FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	APawn* Pawn = Cast<APawn>(GetOwner());
	if (!Pawn)
		return;
	if (NetworkCast && CastDuration >= 3.f && Pawn->IsLocallyControlled() &&
		(!Pawn->GetPendingMovementInputVector().IsNearlyZero() || Pawn->GetVelocity().SizeSquared() > 25.f))
		CancelCast();
	if (IsCasting())
	{
		const auto* OwnerHealth = Pawn->FindComponentByClass<US1HealthComponent>();
		if (HasCastMovement() || !OwnerHealth || !OwnerHealth->IsAlive() ||
			(RequiresTarget && (!PendingActor.IsValid() || !PendingActor->FindComponentByClass<US1HealthComponent>() ||
								!PendingActor->FindComponentByClass<US1HealthComponent>()->IsAlive())))
			CancelCast();
	}
	UpdateNockedArrows();
	if (CastDisplay)
	{
		const APawn* Viewer = UGameplayStatics::GetPlayerPawn(this, 0);
		const bool ShowCast =
			IsCasting() && CastDuration >= 3.f && Viewer &&
			FVector::DistSquared(Viewer->GetActorLocation(), Pawn->GetActorLocation()) < FMath::Square(3000.f);
		if (ShowCast)
		{
			if (auto* Display = Cast<USkillCastWidget>(CastDisplay->GetUserWidgetObject()))
			{
				Display->Refresh(1.f - GetCastRemaining() / CastDuration, PendingSlot, GetCastRemaining(),
								 Profession == ES1Profession::Mage ? FString()
																   : Skills[PendingSlot - 1].Name.ToString());
				Display->SetVisibility(ESlateVisibility::HitTestInvisible);
			}
			CastDisplay->SetVisibility(true);
		}
		else
			HideCastDisplay();
	}
	if (!Pawn->IsLocallyControlled())
		return;
	US1HealthComponent* Health = GetOwner()->FindComponentByClass<US1HealthComponent>();
	if (!US1PveSubsystem::Enabled(GetWorld()) && Health && Health->IsAlive())
		Mana = FMath::Min(MaxMana, Mana + ManaRegeneration * DeltaTime);
	APlayerController* Player = Cast<APlayerController>(Pawn->GetController());
	ADesertHUD* HUD = Player ? Cast<ADesertHUD>(Player->GetHUD()) : nullptr;
	if (!HUD || !HUD->HUDWidget)
		return;
	UDesertHUDWidget* Widget = HUD->HUDWidget;
	if (Health && Widget->PlayerStatus)
		Widget->PlayerStatus->SetVitals(Health->Health, Health->MaxHealth, Mana, MaxMana);
	for (int32 i = 0; i < Skills.Num() && Widget->SkillSlots.IsValidIndex(i); ++i)
	{
		UDesertSkillSlotWidget* SlotWidget = Widget->SkillSlots[i];
		if (SlotWidget->IconTexture != Skills[i].Icon)
			SlotWidget->SetSkill(Skills[i].Name, Skills[i].Icon);
		const float SkillRemaining = GetCooldownRemaining(i + 1);
		const float GlobalRemaining = FMath::Max(0.f, GlobalReadyTime - GetWorld()->GetTimeSeconds());
		SlotWidget->SetCooldown(FMath::Max(SkillRemaining, GlobalRemaining),
								SkillRemaining >= GlobalRemaining ? Skills[i].Cooldown : 1.1f);
	}
}

void US1SkillComponent::CastArenaSkill(int32 InSlot, AActor* InTarget)
{
	if (!InTarget || !Skills.IsValidIndex(InSlot - 1))
		return;
	CancelCast();
	// Keep the local player's view and facing behavior identical to field spell casting.
	if (auto* Player = Cast<AS1Player>(GetOwner()); !Player || !Player->IsMyPlayer())
		GetOwner()->SetActorRotation(
			FRotator(0, (InTarget->GetActorLocation() - GetOwner()->GetActorLocation()).Rotation().Yaw, 0));
	CastAtTarget(InSlot, InTarget->GetActorLocation(), false);
	PendingActor = InTarget;
	RequiresTarget = true;
	PendingApplyDamage = false;
	ArenaApprovedCast = true;
	if (InSlot < 7)
		ReadyTimes[InSlot - 1] = GetWorld()->GetTimeSeconds() + CastDuration + Skills[InSlot - 1].Cooldown;
}

void US1SkillComponent::BeginNetworkCast(int32 InSlot, AActor* InTarget)
{
	if (!InTarget || !Skills.IsValidIndex(InSlot - 1))
		return;
	CancelNetworkCast();
	CastAtTarget(InSlot, InTarget->GetActorLocation(), false);
	PendingActor = InTarget;
	RequiresTarget = true;
	NetworkCast = true;
	if (auto* Bot = Cast<AS1PartyCompanion>(GetOwner()); Bot && Bot->Simulate)
	{
		if (auto* AI = Cast<AAIController>(Bot->GetController()))
			AI->StopMovement();
		Bot->GetCharacterMovement()->StopMovementImmediately();
	}
}

void US1SkillComponent::ReleaseNetworkCast(const FVector& InPoint)
{
	if (!NetworkCast)
		return;
	if (ReadyTimes.IsValidIndex(PendingSlot - 1))
		ReadyTimes[PendingSlot - 1] = GetWorld()->GetTimeSeconds() + Skills[PendingSlot - 1].Cooldown;
	PendingTarget = InPoint;
	NetworkRelease = true;
	ReleaseCast();
	NetworkRelease = false;
	NetworkCast = false;
	GetWorld()->GetTimerManager().ClearTimer(CastTimer);
	HideCastDisplay();
}

void US1SkillComponent::CancelNetworkCast()
{
	NetworkCast = false;
	CancelCast();
}

void US1SkillComponent::ApplyNetworkCooldown(int32 InSlot, float InSkillRemaining, float InGlobalRemaining)
{
	const float Now = GetWorld()->GetTimeSeconds();
	if (ReadyTimes.IsValidIndex(InSlot - 1) && InSkillRemaining > 0)
		ReadyTimes[InSlot - 1] = FMath::Max(ReadyTimes[InSlot - 1], Now + InSkillRemaining);
	if (InGlobalRemaining > 0)
		GlobalReadyTime = FMath::Max(GlobalReadyTime, Now + InGlobalRemaining);
}

void US1SkillComponent::ShowCastFailure(const FString& InReason)
{
	const APawn* Pawn = Cast<APawn>(GetOwner());
	if (!Pawn || !Pawn->IsLocallyControlled())
		return;
	auto* PC = Cast<APlayerController>(Pawn->GetController());
	auto* HUD = PC ? Cast<ADesertHUD>(PC->GetHUD()) : nullptr;
	if (!HUD || !HUD->HUDWidget)
		return;
	FText Message;
	if (InReason == TEXT("range"))
		Message = NSLOCTEXT("DesertHUD", "SkillOutOfRange", "대상이 스킬 사거리 밖에 있습니다");
	else if (InReason == TEXT("cooldown"))
		Message = NSLOCTEXT("DesertHUD", "SkillNotReady", "아직 재사용 대기 중입니다");
	else if (InReason == TEXT("mana"))
		Message = NSLOCTEXT("DesertHUD", "SkillLowMana", "마나가 부족합니다");
	else if (InReason == TEXT("safe"))
		Message = NSLOCTEXT("DesertHUD", "SkillSafeZone", "안전지대에서는 공격할 수 없습니다");
	else if (InReason == TEXT("casting"))
		Message = NSLOCTEXT("DesertHUD", "SkillCasting", "이미 스킬을 시전 중입니다");
	else if (InReason == TEXT("dead"))
		Message = NSLOCTEXT("DesertHUD", "SkillDead", "사망 상태에서는 스킬을 사용할 수 없습니다");
	else if (InReason == TEXT("target"))
		Message = NSLOCTEXT("DesertHUD", "SkillInvalidTarget", "대상이 사라졌거나 사망했습니다. 다시 선택해 주세요");
	else
		Message = NSLOCTEXT("DesertHUD", "SkillWaiting", "전투 정보를 준비 중입니다. 잠시 후 다시 시도해 주세요");
	HUD->HUDWidget->ShowCombatNotice(Message);
}

void US1SkillComponent::ConfirmProjectileImpact(UWorld* InWorld, uint64 InId, const FVector& InPoint)
{
	if (!InWorld || !InId)
		return;
	for (TActorIterator<AS1SkillProjectile> It(InWorld); It; ++It)
		if (It->NetworkProjectileId == InId)
			It->ConfirmImpact(InPoint);
	for (TActorIterator<AS1ProfessionAbility> It(InWorld); It; ++It)
		if (It->NetworkProjectileId == InId)
			It->ConfirmImpact(InPoint);
}
