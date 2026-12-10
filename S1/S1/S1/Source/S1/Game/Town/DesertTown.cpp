#include "Game/Town/DesertTown.h"
#include "Game/Combat/S1PveSubsystem.h"
#include "Protocol.pb.h"
#include "S1GameInstance.h"
#include "Game/Arena/ArenaSubsystem.h"
#include "Game/Party/S1PartyCompanion.h"
#include "Game/Monsters/DesertMonster.h"
#include "Game/Combat/S1SkillComponent.h"
#include "AIController.h"
#include "NavigationSystem.h"
#include "Navigation/PathFollowingComponent.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "Animation/AnimSequence.h"
#include "Components/CapsuleComponent.h"
#include "Components/BoxComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/ButtonSlot.h"
#include "Components/TextBlock.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "Camera/PlayerCameraManager.h"

ADesertResident::ADesertResident()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.f;
	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;
	AIControllerClass = AAIController::StaticClass();
	GetCapsuleComponent()->InitCapsuleSize(34, 98);
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	GetCapsuleComponent()->SetCanEverAffectNavigation(false);
	GetMesh()->SetRelativeLocation(FVector(0, 0, -98));
	GetMesh()->SetRelativeRotation(FRotator(0, -90, 0));
	GetMesh()->SetRelativeScale3D(FVector(.8f));
	GetMesh()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	GetMesh()->SetCanEverAffectNavigation(false);
	GetCharacterMovement()->bOrientRotationToMovement = true;
	GetCharacterMovement()->RotationRate = FRotator(0, 240, 0);
	bUseControllerRotationYaw = false;
	GetCharacterMovement()->bUseRVOAvoidance = true;
	GetCharacterMovement()->AvoidanceConsiderationRadius = 250;
	Hat = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ResidentHat"));
	Hat->SetupAttachment(GetMesh());
	Hat->SetAbsolute(false, false, true);
	Hat->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Hat->SetCanEverAffectNavigation(false);
}

void ADesertResident::Configure(ADesertTown* InTown, int32 InSkin, int32 InRole, int32 InStyle)
{
	Town = InTown;
	ResidentRole = InRole;
	Home = GetActorLocation();
	Wait = FMath::FRandRange(1.f, 6.f);
	const TCHAR* Outfits[] = {TEXT("Merchant"), TEXT("Villager"), TEXT("Artisan")};
	const FString Outfit = ResidentRole == 1 ? TEXT("Guard") : Outfits[InStyle % 3];
	const FString Base = FString::Printf(TEXT("/Game/Asset/DesertTown/Residents/%s/%s"), *Outfit, *Outfit);
	GetMesh()->SetSkeletalMesh(LoadObject<USkeletalMesh>(nullptr, *Base));
	const FString MotionBase = TEXT("/Game/Asset/PlayerSkins/Apple/Combined/model");
	Idle = LoadObject<UAnimSequence>(nullptr, *(MotionBase + TEXT("IDLE")));
	Walk = LoadObject<UAnimSequence>(nullptr, *(MotionBase + TEXT("MOVE")));
	Run = LoadObject<UAnimSequence>(nullptr, *(MotionBase + TEXT("RUN")));
	GetMesh()->SetAnimationMode(EAnimationMode::AnimationSingleNode);
	GetMesh()->PlayAnimation(Idle, true);
	Playing = Idle;
	const TCHAR* HatName = ResidentRole == 1 ? TEXT("GuardHelmet") : InStyle % 2 ? TEXT("Turban") : TEXT("MerchantHat");
	Hat->SetStaticMesh(
		LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/Asset/DesertTown/SM_%s"), HatName)));
	GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	GetMesh()->bEnableUpdateRateOptimizations = false;
	GetMesh()->TickAnimation(0.f, false);
	GetMesh()->RefreshBoneTransforms();
	Hat->AttachToComponent(GetMesh(), FAttachmentTransformRules::SnapToTargetNotIncludingScale, TEXT("head_x"));
	Hat->SetWorldLocation(GetMesh()->GetSocketLocation(TEXT("head_x")) + FVector(0, 0, 23));
	Hat->SetWorldRotation(GetActorRotation());
	Hat->SetWorldScale3D(FVector(.8f));
	auto* Label = NewObject<UTextRenderComponent>(this, TEXT("ResidentRole"));
	Label->SetupAttachment(GetRootComponent());
	Label->SetRelativeLocation(FVector(0, 0, 145));
	Label->SetHorizontalAlignment(EHTA_Center);
	Label->SetWorldSize(18);
	Label->SetTextRenderColor(FColor(255, 222, 150));
	Label->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	const TCHAR* Names[] = {TEXT("Resident"), TEXT("Town Guard"), TEXT("Arena Guide - Click"),
							TEXT("Town Exit - Click")};
	Label->SetText(FText::FromString(Names[FMath::Clamp(ResidentRole, 0, 3)]));
	Label->RegisterComponent();
	// Decorative equipment follows the existing rig without changing the shared character assets.
	if (ResidentRole == 1)
	{
		auto* Spear = NewObject<UStaticMeshComponent>(this, TEXT("GuardSpear"));
		Spear->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Asset/DesertTown/SM_GuardSpear")));
		Spear->SetupAttachment(GetMesh(), TEXT("hand_r"));
		Spear->SetAbsolute(false, false, true);
		Spear->SetRelativeRotation(FRotator(26, 165, -166));
		Spear->SetWorldScale3D(FVector(.8f));
		Spear->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Spear->SetCanEverAffectNavigation(false);
		Spear->RegisterComponent();
	}
	else if (ResidentRole == 0 && InStyle % 2 == 0)
	{
		auto* Pack = NewObject<UStaticMeshComponent>(this, TEXT("TravelPack"));
		Pack->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Asset/DesertTown/SM_Backpack")));
		Pack->SetupAttachment(GetMesh(), TEXT("spine_03_x"));
		Pack->SetAbsolute(false, false, true);
		Pack->SetWorldScale3D(FVector(.9f));
		Pack->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Pack->SetCanEverAffectNavigation(false);
		Pack->RegisterComponent();
		Pack->SetWorldLocation(GetMesh()->GetSocketLocation(TEXT("spine_03_x")) - GetActorForwardVector() * 17.f);
		Pack->SetWorldRotation(GetActorRotation() + FRotator(0, 90, 0));
	}
}

void ADesertResident::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!Town)
		return;
	if (NetworkReady)
	{
		const FVector Before = GetActorLocation();
		FVector Position = NetworkPosition;
		FRotator Rotation(0, NetworkYaw, 0);
		MotionBuffer.Evaluate(GetWorld()->GetTimeSeconds() - .26, Position, Rotation);
		SetActorLocation(Position, false, nullptr, ETeleportType::TeleportPhysics);
		SetActorRotation(Rotation);
		GetCharacterMovement()->Velocity = (GetActorLocation() - Before) / FMath::Max(DeltaSeconds, .001f);
	}
	// Accessories inherit the evaluated bone transform every rendered frame.
	if (auto* PC = GetWorld()->GetFirstPlayerController())
	{
		const float ViewDistance =
			FVector::DistSquared(PC->PlayerCameraManager->GetCameraLocation(), GetActorLocation());
		GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;
		GetMesh()->SetComponentTickInterval(ViewDistance < FMath::Square(3000.f)   ? 0.f
											: ViewDistance < FMath::Square(6000.f) ? 1.f / 30.f
																				   : .1f);
		if (auto* Label = FindComponentByClass<UTextRenderComponent>())
			Label->SetWorldRotation(
				(PC->PlayerCameraManager->GetCameraLocation() - Label->GetComponentLocation()).Rotation());
	}
	const float Speed = GetVelocity().Size2D();
	UAnimSequence* Desired = Speed > 240 ? Run.Get() : Speed > 8 ? Walk.Get() : Idle.Get();
	MotionState = Speed > 240 ? TEXT("RUN") : Speed > 8 ? TEXT("MOVE") : TEXT("IDLE");
	if (Desired && Desired != Playing)
	{
		GetMesh()->PlayAnimation(Desired, true);
		Playing = Desired;
	}
	if (NetworkReady || US1PveSubsystem::Enabled(GetWorld()))
		return;
	if (FVector::Dist2D(GetActorLocation(), Town->GetActorLocation()) > Town->SafeRadius - 150)
	{
		GetCharacterMovement()->StopMovementImmediately();
		if (auto* ControllerAI = Cast<AAIController>(GetController()))
			ControllerAI->StopMovement();
		SetActorLocation(Home, false, nullptr, ETeleportType::TeleportPhysics);
		Travelling = false;
		Wait = 3;
	}
	if (ResidentRole >= 2)
		return;
	AAIController* AI = Cast<AAIController>(GetController());
	if (!AI)
		return;
	if (Travelling)
	{
		if (AI->GetMoveStatus() == EPathFollowingStatus::Idle)
		{
			Travelling = false;
			Wait = FMath::FRandRange(2.f, 7.f);
		}
		return;
	}
	Wait -= DeltaSeconds;
	if (Wait > 0)
		return;
	FVector Destination;
	if (!Town->PickDestination(ResidentRole == 1 ? Home : Town->GetActorLocation(), ResidentRole == 1 ? 450.f : 4800.f,
							   Destination))
	{
		Wait = 2;
		return;
	}
	Running = ResidentRole == 0 && FMath::FRand() < .2f;
	GetCharacterMovement()->MaxWalkSpeed = Running ? 330 : 135;
	Travelling = AI->MoveToLocation(Destination, 75, true, true, true, false, nullptr, false) !=
				 EPathFollowingRequestResult::Failed;
	Wait = Travelling ? 0 : 2;
}

ADesertTown::ADesertTown()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = .2f;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("TownCenter")));
}

FVector ADesertTown::GroundAt(const FVector& InPoint) const
{
	FHitResult Hit;
	FCollisionQueryParams Query(SCENE_QUERY_STAT(TownGround), false, this);
	if (GetWorld()->LineTraceSingleByObjectType(Hit, InPoint + FVector(0, 0, 5000), InPoint - FVector(0, 0, 5000),
												FCollisionObjectQueryParams(ECC_WorldStatic), Query))
		return Hit.ImpactPoint;
	return InPoint;
}

bool ADesertTown::IsProtected(const UWorld* InWorld, const FVector& InPoint)
{
	if (!InWorld)
		return false;
	for (TActorIterator<ADesertTown> It(const_cast<UWorld*>(InWorld)); It; ++It)
		if (FVector::DistSquared2D(InPoint, It->GetActorLocation()) < FMath::Square(It->SafeRadius))
			return true;
	return false;
}

bool ADesertTown::PickDestination(const FVector& InOrigin, float InRadius, FVector& OutPoint) const
{
	auto* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	if (!Nav)
		return false;
	for (int32 i = 0; i < 18; ++i)
	{
		FNavLocation Candidate;
		if (!Nav->GetRandomReachablePointInRadius(InOrigin, InRadius, Candidate))
			continue;
		if (FVector::Dist2D(Candidate.Location, GetActorLocation()) > SafeRadius - 600 ||
			FVector::Dist2D(Candidate.Location, ArenaCenter) < 2600)
			continue;
		OutPoint = Candidate.Location;
		return true;
	}
	return false;
}

void ADesertTown::BeginPlay()
{
	Super::BeginPlay();
	if (!HasAuthority())
		return;
	// A closed, tall pawn-only ring also seals the gate; camera and skill traces pass through it.
	for (int32 i = 0; i < 48; ++i)
	{
		const float Angle = 2.f * PI * i / 48.f;
		auto* Wall = NewObject<UBoxComponent>(this, *FString::Printf(TEXT("ArenaBarrier_%02d"), i));
		Wall->SetupAttachment(GetRootComponent());
		Wall->SetBoxExtent(FVector(45.f, 165.f, 2000.f));
		Wall->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		Wall->SetCollisionObjectType(ECC_WorldStatic);
		Wall->SetCollisionResponseToAllChannels(ECR_Ignore);
		Wall->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
		Wall->SetCanEverAffectNavigation(true);
		Wall->SetHiddenInGame(true);
		Wall->RegisterComponent();
		Wall->SetWorldLocation(ArenaCenter + FVector(FMath::Cos(Angle) * 2300.f, FMath::Sin(Angle) * 2300.f, 1500.f));
		Wall->SetWorldRotation(FRotator(0, FMath::RadiansToDegrees(Angle), 0));
	}
	if (US1PveSubsystem::Enabled(GetWorld()))
		return; // Residents are spawned from server IDs.
	for (int32 i = 0; i < 21; ++i)
	{
		int32 ResidentRole = i < 4 ? 1 : i == 20 ? 2 : i == 21 ? 3 : 0;
		FVector Position;
		if (i == 20)
			Position = Entrance;
		else if (i == 21)
			Position = ArenaCenter + FVector(0, -1250, 0);
		else if (i < 4)
			Position = GetActorLocation() + FVector(i % 2 ? 700 : -700, i < 2 ? -5200 : 4900, 0);
		else if (!PickDestination(GetActorLocation(), 4700, Position))
			Position = GetActorLocation() + FVector(-1000 + (i % 4) * 400, -2000 + (i / 4) * 400, 0);
		Position = GroundAt(Position) + FVector(0, 0, 100);
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
		if (auto* NPC = GetWorld()->SpawnActor<ADesertResident>(
				Position, FRotator(0, ResidentRole == 2 ? -90.f : 90.f, 0), Params))
		{
			NPC->Configure(this, i % 4, ResidentRole, i);
			Residents.Add(NPC);
		}
	}
}

void ADesertTown::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	// Network-driven actors can bypass physical sweeps. Keep non-participants outside too.
	auto* Arena = GetWorld()->GetSubsystem<UArenaSubsystem>();
	for (TActorIterator<ACharacter> It(GetWorld()); It; ++It)
	{
		if (It->ActorHasTag(TEXT("LoginPreview")))
			continue;
		if (US1PveSubsystem::Enabled(GetWorld()) && (Cast<AS1PartyCompanion>(*It) || Cast<ADesertResident>(*It)))
			continue;
		if (Arena && Arena->IsParticipant(*It))
			continue;
		FVector Offset = It->GetActorLocation() - ArenaCenter;
		Offset.Z = 0;
		if (Offset.SizeSquared() >= FMath::Square(2250.f))
			continue;
		if (auto* AI = Cast<AAIController>(It->GetController()))
			AI->StopMovement();
		It->GetCharacterMovement()->StopMovementImmediately();
		const FVector Direction = Offset.IsNearlyZero() ? FVector(0, -1, 0) : Offset.GetSafeNormal();
		FVector Outside = GroundAt(ArenaCenter + Direction * 2500.f);
		Outside.Z += It->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 5.f;
		It->SetActorLocation(Outside, false, nullptr, ETeleportType::TeleportPhysics);
	}
	if (Prompt && (!PromptPlayer.IsValid() || !PromptPlayer->GetPawn() ||
				   FVector::Dist2D(PromptPlayer->GetPawn()->GetActorLocation(),
								   Leaving ? ArenaCenter + FVector(0, -1250, 0) : Entrance) > 700))
		Respond(false);
	for (TActorIterator<ADesertMonster> It(GetWorld()); It; ++It)
	{
		if (It->IsDying() || It->NetworkId)
			continue;
		FVector Offset = It->GetActorLocation() - GetActorLocation();
		Offset.Z = 0;
		const float Limit = SafeRadius + It->GetCapsuleComponent()->GetScaledCapsuleRadius();
		if (Offset.SizeSquared() > FMath::Square(Limit))
			continue;
		const FVector Direction = Offset.IsNearlyZero() ? FVector::ForwardVector : Offset.GetSafeNormal();
		FVector Outside = GroundAt(GetActorLocation() + Direction * (Limit + 250));
		Outside.Z += It->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 5;
		It->StopAttack();
		It->GetCharacterMovement()->StopMovementImmediately();
		It->SetActorLocation(Outside, false, nullptr, ETeleportType::TeleportPhysics);
		It->HomeLocation = Outside;
		if (auto* AI = Cast<AAIController>(It->GetController()))
		{
			AI->StopMovement();
			AI->ClearFocus(EAIFocusPriority::Gameplay);
			if (AI->GetBlackboardComponent())
				AI->GetBlackboardComponent()->ClearValue(TEXT("TargetActor"));
		}
	}
}

bool ADesertTown::TryInteract(APlayerController* InPlayer)
{
	if (!InPlayer || !InPlayer->GetPawn())
		return false;
	FHitResult Hit;
	if (!InPlayer->GetHitResultUnderCursor(ECC_Visibility, false, Hit))
		return false;
	auto* NPC = Cast<ADesertResident>(Hit.GetActor());
	if (!NPC)
		return false;
	if (NPC->ResidentRole >= 2 && NPC->Town &&
		FVector::Dist2D(InPlayer->GetPawn()->GetActorLocation(), NPC->GetActorLocation()) <= 450 &&
		InPlayer->LineOfSightTo(NPC))
		NPC->Town->OpenPrompt(InPlayer, NPC->ResidentRole == 3);
	return true;
}

void ADesertTown::OpenPrompt(APlayerController* InPlayer, bool InExit)
{
	if (Prompt || !InPlayer)
		return;
	PromptPlayer = InPlayer;
	Leaving = InExit;
	Prompt = CreateWidget<UDesertTownPrompt>(InPlayer);
	Prompt->Town = this;
	Prompt->ExitArena = InExit;
	Prompt->AddToViewport(110);
	FInputModeGameAndUI Mode;
	Mode.SetWidgetToFocus(Prompt->TakeWidget());
	Mode.SetHideCursorDuringCapture(false);
	InPlayer->SetInputMode(Mode);
	InPlayer->bShowMouseCursor = true;
}

void ADesertTown::Respond(bool InAccept)
{
	APlayerController* PC = PromptPlayer.Get();
	if (!Prompt)
		return;
	if (InAccept && PC && PC->GetPawn())
	{
		if (auto* Skills = PC->GetPawn()->FindComponentByClass<US1SkillComponent>())
			Skills->CancelCast();
		if (!Leaving)
		{
			if (auto* Arena = GetWorld()->GetSubsystem<UArenaSubsystem>())
				Arena->Join(false);
		}
		else if (auto* Arena = GetWorld()->GetSubsystem<UArenaSubsystem>(); Arena && Arena->IsLocalParticipant())
			Arena->Leave();
		else
		{
			FVector Destination = GroundAt(Entrance + FVector(0, -200, 0)) + FVector(0, 0, 105);
			PC->GetPawn()->TeleportTo(Destination, FRotator(0, 0, 0));
		}
	}
	Prompt->RemoveFromParent();
	Prompt = nullptr;
	PromptPlayer.Reset();
	if (PC)
	{
		FInputModeGameAndUI Mode;
		Mode.SetHideCursorDuringCapture(false);
		PC->SetInputMode(Mode);
		PC->bShowMouseCursor = true;
	}
}

void ADesertTown::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	Respond(false);
	Super::EndPlay(EndPlayReason);
}

TSharedRef<SWidget> UDesertTownPrompt::RebuildWidget()
{
	if (!WidgetTree->RootWidget)
	{
		auto* Canvas = WidgetTree->ConstructWidget<UCanvasPanel>();
		WidgetTree->RootWidget = Canvas;
		auto* Panel = WidgetTree->ConstructWidget<UCanvasPanel>();
		auto* PanelSlot = Canvas->AddChildToCanvas(Panel);
		PanelSlot->SetAnchors(FAnchors(.5f, .5f));
		PanelSlot->SetAlignment(FVector2D(.5f, .5f));
		PanelSlot->SetSize(FVector2D(480, 190));
		auto* Back = WidgetTree->ConstructWidget<UBorder>();
		Back->SetBrushColor(FLinearColor(.08, .045, .025, .98));
		Panel->AddChildToCanvas(Back)->SetSize(FVector2D(480, 190));
		auto* Close = WidgetTree->ConstructWidget<UButton>();
		auto* CloseSlot = Panel->AddChildToCanvas(Close);
		CloseSlot->SetPosition(FVector2D(438, 5));
		CloseSlot->SetSize(FVector2D(36, 30));
		auto* CloseText = WidgetTree->ConstructWidget<UTextBlock>();
		CloseText->SetText(FText::FromString(TEXT("X")));
		auto CloseFont = CloseText->GetFont();
		CloseFont.Size = 18;
		CloseText->SetFont(CloseFont);
		CloseText->SetJustification(ETextJustify::Center);
		auto* Content = Cast<UButtonSlot>(Close->AddChild(CloseText));
		Content->SetPadding(FMargin(0));
		Content->SetHorizontalAlignment(HAlign_Center);
		Content->SetVerticalAlignment(VAlign_Center);
		Close->OnClicked.AddDynamic(this, &UDesertTownPrompt::Decline);
		auto* Title = WidgetTree->ConstructWidget<UTextBlock>();
		Title->SetText(
			FText::FromString(ExitArena ? TEXT("마을로 돌아가시겠습니까?") : TEXT("1대1 투기장 · 매칭 방식 선택")));
		Title->SetJustification(ETextJustify::Center);
		auto Font = Title->GetFont();
		Font.Size = 21;
		Title->SetFont(Font);
		auto* TS = Panel->AddChildToCanvas(Title);
		TS->SetPosition(FVector2D(15, 35));
		TS->SetSize(FVector2D(450, 45));
		for (int32 i = 0; i < 2; ++i)
		{
			auto* Button = WidgetTree->ConstructWidget<UButton>();
			auto* BS = Panel->AddChildToCanvas(Button);
			BS->SetPosition(FVector2D(60 + i * 200, 115));
			BS->SetSize(FVector2D(160, 45));
			auto* Text = WidgetTree->ConstructWidget<UTextBlock>();
			Text->SetText(FText::FromString(ExitArena ? (i ? TEXT("아니요") : TEXT("예"))
													  : (i ? TEXT("AI 매칭") : TEXT("랜덤 매칭"))));
			Button->AddChild(Text);
			if (i && !ExitArena)
				Button->OnClicked.AddDynamic(this, &UDesertTownPrompt::MatchAI);
			else if (i)
				Button->OnClicked.AddDynamic(this, &UDesertTownPrompt::Decline);
			else
				Button->OnClicked.AddDynamic(this, &UDesertTownPrompt::Accept);
		}
	}
	return Super::RebuildWidget();
}

void UDesertTownPrompt::Accept()
{
	if (Town.IsValid())
		Town->Respond(true);
}

void UDesertTownPrompt::Decline()
{
	if (Town.IsValid())
		Town->Respond(false);
}

void UDesertTownPrompt::MatchAI()
{
	if (auto* Arena = GetWorld()->GetSubsystem<UArenaSubsystem>())
		Arena->Join(true);
	if (Town.IsValid())
		Town->Respond(false);
}

void ADesertResident::ApplyNetworkMotion(const FVector& InLocation, float InYaw)
{
	if (!NetworkReady)
	{
		if (auto* AI = Cast<AAIController>(GetController()))
		{
			AI->StopMovement();
			AI->UnPossess();
			AI->Destroy();
		}
		GetCharacterMovement()->DisableMovement();
		GetCharacterMovement()->SetComponentTickEnabled(false);
		SetActorLocation(InLocation, false, nullptr, ETeleportType::TeleportPhysics);
		SetActorRotation(FRotator(0, InYaw, 0));
	}
	NetworkPosition = InLocation;
	NetworkYaw = InYaw;
	NetworkReady = true;
	MotionBuffer.Add(GetWorld()->GetTimeSeconds(), InLocation, FRotator(0, InYaw, 0));
}

void ADesertTown::ApplyNpcSnapshot(const Protocol::S_NPC_STATE& InState)
{
	auto* GI = Cast<US1GameInstance>(GetWorld()->GetGameInstance());
	if (!GI || InState.room_id() != GI->ChatRoomId)
		return;
	for (const auto& N : InState.npcs())
	{
		if (!N.id() || N.id() > 128)
			continue;
		const int32 Index = static_cast<int32>(N.id() - 1);
		if (Residents.Num() <= Index)
			Residents.SetNum(Index + 1);
		FVector Position(N.pos().x(), N.pos().y(), N.pos().z());
		if (!IsValid(Residents[Index]))
		{
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			auto* NPC = GetWorld()->SpawnActor<ADesertResident>(Position, FRotator(0, N.pos().yaw(), 0), Params);
			if (!NPC)
				continue;
			NPC->NetworkId = N.id();
			NPC->Configure(this, N.style() % 4, N.role(), N.style());
			Residents[Index] = NPC;
		}
		Residents[Index]->ApplyNetworkMotion(Position, N.pos().yaw());
	}
}
