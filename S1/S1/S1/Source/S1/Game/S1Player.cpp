// Fill out your copyright notice in the Description page of Project Settings.

#include "Game/S1Player.h"
#include "Game/Character/S1AppearanceMesh.h"
#include "Components/WidgetComponent.h"
#include "Game/UI/S1NicknameWidget.h"
#include "Game/UI/S1ChatBubbleWidget.h"
#include "Kismet/GameplayStatics.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/InputComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Controller.h"
#include "GameFramework/SpringArmComponent.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "S1MyPlayer.h"
#include "Game/Combat/S1HealthComponent.h"
#include "Game/Combat/S1DeathComponent.h"

AS1Player::AS1Player(const FObjectInitializer& InInitializer)
	: Super(InInitializer.SetDefaultSubobjectClass<US1AppearanceMesh>(ACharacter::MeshComponentName))
{
	CreateDefaultSubobject<US1DeathComponent>(TEXT("DeathComponent"));
	NicknameDisplay = CreateDefaultSubobject<UWidgetComponent>(TEXT("NicknameDisplay"));
	NicknameDisplay->SetupAttachment(GetRootComponent());
	NicknameDisplay->SetWidgetSpace(EWidgetSpace::Screen);
	NicknameDisplay->SetDrawSize(FVector2D(240, 36));
	NicknameDisplay->SetWidgetClass(US1NicknameWidget::StaticClass());
	NicknameDisplay->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	NicknameDisplay->SetVisibility(false);
	// Set size for collision capsule
	GetCapsuleComponent()->InitCapsuleSize(42.f, 96.0f);

	// Don't rotate when the controller rotates. Let that just affect the camera.
	bUseControllerRotationPitch = false;
	bUseControllerRotationYaw = false;
	bUseControllerRotationRoll = false;

	// Configure character movement
	GetCharacterMovement()->bOrientRotationToMovement = true;			 // Character moves in the direction of input...
	GetCharacterMovement()->RotationRate = FRotator(0.0f, 500.0f, 0.0f); // ...at this rotation rate

	// Note: For faster iteration times these variables, and many more, can be tweaked in the Character Blueprint
	// instead of recompiling to adjust them
	GetCharacterMovement()->JumpZVelocity = 700.f;
	GetCharacterMovement()->AirControl = 0.35f;
	GetCharacterMovement()->MaxWalkSpeed = 500.f;
	GetCharacterMovement()->MinAnalogWalkSpeed = 20.f;
	GetCharacterMovement()->BrakingDecelerationWalking = 2000.f;

	GetCharacterMovement()->bRunPhysicsWithNoController = true;

	PlayerInfo = new Protocol::PosInfo();
	DestInfo = new Protocol::PosInfo();
}

AS1Player::~AS1Player()
{
	delete PlayerInfo;
	delete DestInfo;
	PlayerInfo = nullptr;
	DestInfo = nullptr;
}

void AS1Player::BeginPlay()
{
	Super::BeginPlay();
	// Other characters should not shorten the local camera spring arm.
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	GetMesh()->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);

	{
		FVector Location = GetActorLocation();
		DestInfo->set_x(Location.X);
		DestInfo->set_y(Location.Y);
		DestInfo->set_z(Location.Z);
		DestInfo->set_yaw(GetControlRotation().Yaw);

		SetMoveState(Protocol::MOVE_STATE_IDLE);
	}
}

void AS1Player::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (ChatBubbleDisplay)
	{
		auto* Local = UGameplayStatics::GetPlayerPawn(this, 0);
		const bool Visible =
			GetWorld()->GetTimeSeconds() < ChatBubbleUntil && !IsHidden() && !ActorHasTag(TEXT("LoginPreview")) &&
			Local && FVector::DistSquared(Local->GetActorLocation(), GetActorLocation()) < FMath::Square(2500.f);
		ChatBubbleDisplay->SetVisibility(Visible);
		if (Visible)
			ChatBubbleDisplay->SetWorldLocation(GetMesh()->GetSocketLocation(TEXT("head_x")) + FVector(0, 0, 85.f));
	}

	if (NicknameDisplay && !Nickname.IsEmpty())
	{
		auto* Local = UGameplayStatics::GetPlayerPawn(this, 0);
		NicknameDisplay->SetVisibility(
			!ActorHasTag(TEXT("LoginPreview")) &&
			(!Local || FVector::DistSquared(Local->GetActorLocation(), GetActorLocation()) < FMath::Square(2500.f)));
		NicknameDisplay->SetWorldLocation(GetMesh()->GetSocketLocation(TEXT("head_x")) + FVector(0, 0, 48.f));
	}

	{
		FVector Location = GetActorLocation();
		PlayerInfo->set_x(Location.X);
		PlayerInfo->set_y(Location.Y);
		PlayerInfo->set_z(Location.Z);
		PlayerInfo->set_yaw(GetActorRotation().Yaw);
	}

	if (!IsMyPlayer() && !ActorHasTag(TEXT("ArenaParticipant")) && RemoteSamples.Num() > 0)
	{
		auto* Movement = GetCharacterMovement();
		Movement->SetComponentTickEnabled(false);
		const double RenderTime = GetWorld()->GetTimeSeconds() - .22;
		while (RemoteSamples.Num() > 2 && RemoteSamples[1].Time <= RenderTime)
			RemoteSamples.RemoveAt(0);
		const FRemoteSample& A = RemoteSamples[0];
		// Use the two samples bracketing RenderTime, not the newest packet.
		const FRemoteSample& B = RemoteSamples[RemoteSamples.Num() > 1 ? 1 : 0];
		const float Alpha =
			A.Time < B.Time ? FMath::Clamp(float((RenderTime - A.Time) / (B.Time - A.Time)), 0.f, 1.f) : 1.f;
		const FVector Old = GetActorLocation();
		const FVector Position = FMath::Lerp(A.Position, B.Position, Alpha);
		SetActorLocation(Position, false, nullptr, ETeleportType::TeleportPhysics);
		SetActorRotation(FRotator(0, A.Yaw + FMath::FindDeltaAngleDegrees(A.Yaw, B.Yaw) * Alpha, 0));
		Movement->SetMovementMode(IsNetworkAirborne() ? MOVE_Falling : MOVE_Walking);
		Movement->Velocity = (Position - Old) / FMath::Max(DeltaSeconds, .001f);
		ConsumeMovementInputVector();
	}
}

bool AS1Player::IsMyPlayer()
{
	return Cast<AS1MyPlayer>(this) != nullptr;
}

void AS1Player::SetMoveState(Protocol::MoveState State)
{
	if (PlayerInfo->state() == State)
		return;

	PlayerInfo->set_state(State);

	// TODO
}

void AS1Player::SetPlayerInfo(const Protocol::PosInfo& Info)
{
	if (PlayerInfo->object_id() != 0)
	{
		assert(PlayerInfo->object_id() == Info.object_id());
	}

	PlayerInfo->CopyFrom(Info);
	DestInfo->CopyFrom(Info);
	RemoteSamples.Reset();

	FVector Location(Info.x(), Info.y(), Info.z());
	SetActorLocation(Location);
	SetActorRotation(FRotator(0.f, Info.yaw(), 0.f));
}

void AS1Player::SetDestInfo(const Protocol::PosInfo& Info)
{
	if (PlayerInfo->object_id() != 0)
	{
		assert(PlayerInfo->object_id() == Info.object_id());
	}

	const FVector Position(Info.x(), Info.y(), Info.z());
	if (!IsMyPlayer())
	{
		if (FVector::DistSquared(GetActorLocation(), Position) > FMath::Square(1800.f))
		{
			RemoteSamples.Reset();
			SetActorLocation(Position, false, nullptr, ETeleportType::TeleportPhysics);
		}
		FRemoteSample Sample;
		Sample.Time = GetWorld()->GetTimeSeconds();
		Sample.Position = Position;
		Sample.Yaw = Info.yaw();
		// We held the last position while updates were absent. Do not reinterpret
		// that idle time as travel when movement resumes (it would jump on arrival).
		if (RemoteSamples.Num() > 0 && Sample.Time - RemoteSamples.Last().Time > .22)
		{
			FRemoteSample Hold = RemoteSamples.Last();
			Hold.Time = Sample.Time - .20;
			RemoteSamples.Add(Hold);
		}
		// TCP packets dispatched in one game frame share a timestamp. Keep the newest
		// position for that instant instead of interpolating through zero-duration samples.
		if (RemoteSamples.Num() > 0 && RemoteSamples.Last().Time == Sample.Time)
			RemoteSamples.Last() = Sample;
		else
			RemoteSamples.Add(Sample);
		if (RemoteSamples.Num() > 16)
			RemoteSamples.RemoveAt(0);
	}
	// Dest에 최종 상태 복사.
	DestInfo->CopyFrom(Info);

	// 상태만 바로 적용하자.
	SetMoveState(Info.state());
}

void AS1Player::SetAppearance(const FString& InNickname, float InHead, float InLeg, float InTorso)
{
	Nickname = InNickname;
	if (auto* Appearance = Cast<US1AppearanceMesh>(GetMesh()))
		Appearance->SetProportions(InHead, InLeg, InTorso);
	if (NicknameDisplay)
	{
		NicknameDisplay->InitWidget();
		if (auto* Widget = Cast<US1NicknameWidget>(NicknameDisplay->GetUserWidgetObject()))
			Widget->SetNickname(Nickname);
	}
}

void AS1Player::ShowChatBubble(const FString& InMessage)
{
	if (InMessage.IsEmpty() || !GetWorld())
		return;
	if (!ChatBubbleDisplay)
	{
		ChatBubbleDisplay = NewObject<UWidgetComponent>(this, TEXT("ChatBubbleDisplay"));
		ChatBubbleDisplay->SetupAttachment(GetRootComponent());
		ChatBubbleDisplay->SetWidgetSpace(EWidgetSpace::Screen);
		ChatBubbleDisplay->SetDrawAtDesiredSize(true);
		ChatBubbleDisplay->SetPivot(FVector2D(.5f, 1.f));
		ChatBubbleDisplay->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		ChatBubbleDisplay->SetWidgetClass(US1ChatBubbleWidget::StaticClass());
		ChatBubbleDisplay->RegisterComponent();
	}
	ChatBubbleDisplay->InitWidget();
	if (auto* Bubble = Cast<US1ChatBubbleWidget>(ChatBubbleDisplay->GetUserWidgetObject()))
		Bubble->SetMessage(InMessage);
	ChatBubbleUntil = GetWorld()->GetTimeSeconds() + 10.;
	ChatBubbleDisplay->SetWorldLocation(GetMesh()->GetSocketLocation(TEXT("head_x")) + FVector(0, 0, 85.f));
}

void AS1Player::ClearChatBubble()
{
	ChatBubbleUntil = 0;
	if (ChatBubbleDisplay)
		ChatBubbleDisplay->SetVisibility(false);
}
