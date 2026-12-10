#include "Game/Bosses/DesertBossPortal.h"
#include "Game/World/TempleSanctum.h"
#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "Components/StaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Kismet/GameplayStatics.h"
#include "UObject/ConstructorHelpers.h"
#include "Game/Combat/S1HealthComponent.h"
#include "NavigationSystem.h"
#include "Game/UI/DesertHUD.h"
#include "Game/Party/S1PartySubsystem.h"
#include "Game/Combat/S1SkillComponent.h"
#include "Game/World/SunTempleSubsystem.h"

TSharedRef<SWidget> UDesertPortalPrompt::RebuildWidget()
{
	if (!WidgetTree->RootWidget)
	{
		auto* Canvas = WidgetTree->ConstructWidget<UCanvasPanel>();
		WidgetTree->RootWidget = Canvas;
		auto* Panel = WidgetTree->ConstructWidget<UCanvasPanel>();
		auto* PanelSlot = Canvas->AddChildToCanvas(Panel);
		PanelSlot->SetAnchors(FAnchors(.5f, .65f));
		PanelSlot->SetAlignment(FVector2D(.5f, .5f));
		PanelSlot->SetSize(FVector2D(480, 180));
		auto* Back = WidgetTree->ConstructWidget<UBorder>();
		Back->SetBrushColor(FLinearColor(.025f, .018f, .04f, .97f));
		auto* BackSlot = Panel->AddChildToCanvas(Back);
		BackSlot->SetSize(FVector2D(480, 180));
		auto* Title = WidgetTree->ConstructWidget<UTextBlock>();
		Title->SetText(
			FText::FromString(Portal.IsValid() && Portal->FinalVictory ? TEXT("마을로 돌아가시겠습니까?")
							  : Portal.IsValid() && Portal->PersistentEntrance && !Portal->EntrancePrompt.IsEmpty()
								  ? *Portal->EntrancePrompt.ToString()
							  : SanctumGate.IsValid()					 ? TEXT("보스방에 입장하시겠습니까?")
							  : Portal.IsValid() && Portal->TempleReturn ? TEXT("신전으로 돌아가시겠습니까?")
							  : FollowInvite ? TEXT("파티원이 포탈로 이동했습니다. 따라가겠습니까?")
							  : Portal.IsValid() && Portal->WorldBoss ? TEXT("태양의 신전으로 입장하시겠습니까?")
																	  : TEXT("폭군의 영역으로 입장하시겠습니까?")));
		Title->SetJustification(ETextJustify::Center);
		FSlateFontInfo Font = Title->GetFont();
		Font.Size = FollowInvite ? 15 : 20;
		Title->SetFont(Font);
		auto* TitleSlot = Panel->AddChildToCanvas(Title);
		TitleSlot->SetPosition(FVector2D(15, 30));
		TitleSlot->SetSize(FVector2D(450, 50));
		for (int32 i = 0; i < 2; ++i)
		{
			auto* Button = WidgetTree->ConstructWidget<UButton>();
			auto* ButtonSlot = Panel->AddChildToCanvas(Button);
			ButtonSlot->SetPosition(FVector2D(60 + i * 200, 105));
			ButtonSlot->SetSize(FVector2D(160, 48));
			auto* Label = WidgetTree->ConstructWidget<UTextBlock>();
			Label->SetText(FText::FromString(i == 0 ? TEXT("예") : TEXT("아니요")));
			Button->AddChild(Label);
			if (i == 0)
				Button->OnClicked.AddDynamic(this, &UDesertPortalPrompt::Accept);
			else
				Button->OnClicked.AddDynamic(this, &UDesertPortalPrompt::Decline);
		}
		SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	}
	return Super::RebuildWidget();
}

void UDesertPortalPrompt::Accept()
{
	if (SanctumGate.IsValid())
	{
		SanctumGate->Respond(true);
		return;
	}
	if (FollowInvite)
	{
		if (auto* Party = GetWorld()->GetSubsystem<US1PartySubsystem>())
			Party->RespondPortalFollow(true);
	}
	else if (Portal.IsValid())
		Portal->Respond(true);
}

void UDesertPortalPrompt::Decline()
{
	if (SanctumGate.IsValid())
	{
		SanctumGate->Respond(false);
		return;
	}
	if (FollowInvite)
	{
		if (auto* Party = GetWorld()->GetSubsystem<US1PartySubsystem>())
			Party->RespondPortalFollow(false);
	}
	else if (Portal.IsValid())
		Portal->Respond(false);
}

ADesertBossPortal::ADesertBossPortal()
{
	PrimaryActorTick.bCanEverTick = true;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("PortalOrigin")));
	Gate = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PortalSurface"));
	Gate->SetupAttachment(GetRootComponent());
	VictoryHalo = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("VictoryHalo"));
	VictoryHalo->SetupAttachment(GetRootComponent());
	Motes = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("VictoryMotes"));
	Motes->SetupAttachment(GetRootComponent());
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Plane(TEXT("/Engine/BasicShapes/Plane"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> PortalArt(
		TEXT("/Game/Asset/DesertBosses/VFX/M_BossPortal"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Wisp(TEXT("/Game/Asset/DesertBosses/VFX/M_BossWisp"));
	VictoryHalo->SetStaticMesh(Plane.Object);
	VictoryHalo->SetMaterial(0, PortalArt.Object);
	VictoryHalo->SetVisibility(false);
	Gate->SetStaticMesh(Plane.Object);
	Gate->SetMaterial(0, PortalArt.Object);
	Motes->SetStaticMesh(Plane.Object);
	Motes->SetMaterial(0, Wisp.Object);
	for (UStaticMeshComponent* Part : {Gate.Get(), VictoryHalo.Get(), static_cast<UStaticMeshComponent*>(Motes.Get())})
	{
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetGenerateOverlapEvents(false);
		Part->SetCastShadow(false);
		Part->SetCanEverAffectNavigation(false);
		Part->SetReceivesDecals(false);
		Part->SetCullDistance(18000.f);
	}
	Gate->SetRelativeRotation(FRotator(90, 0, 0));
	Gate->SetRelativeLocation(FVector(0, 0, 230));
}

void ADesertBossPortal::BeginPlay()
{
	Super::BeginPlay();
	if (PersistentEntrance)
	{
		Initialize(false, Destination);
		SetLifeSpan(0.f);
		Age = 4.f;
	}
}

void ADesertBossPortal::Initialize(bool InWorldBoss, const FVector& InDestination)
{
	WorldBoss = InWorldBoss;
	Destination = InDestination;
	GateMaterial = Gate->CreateDynamicMaterialInstance(0);
	MoteMaterial = Motes->CreateDynamicMaterialInstance(0);
	const FLinearColor Color = FinalVictory ? FLinearColor(3.f, 1.65f, .25f)
							   : WorldBoss	? FLinearColor(3.f, .65f, .04f)
											: FLinearColor(.24f, 1.5f, .08f);
	if (GateMaterial)
		GateMaterial->SetVectorParameterValue(TEXT("Tint"), Color);
	if (MoteMaterial)
		MoteMaterial->SetVectorParameterValue(TEXT("Tint"), Color * (WorldBoss ? .65f : .18f));
	if (FinalVictory)
	{
		HaloMaterial = VictoryHalo->CreateDynamicMaterialInstance(0);
		if (HaloMaterial)
			HaloMaterial->SetVectorParameterValue(TEXT("Tint"), FLinearColor(.12f, 1.5f, 2.3f));
		VictoryHalo->SetVisibility(true);
		VictoryHalo->SetRelativeLocation(FVector(-8, 0, 300));
		if (MoteMaterial)
			MoteMaterial->SetVectorParameterValue(TEXT("Tint"), FLinearColor(2.f, 1.25f, .3f));
	}
	Motes->ClearInstances();
	for (int32 i = 0; i < 128; ++i)
		Motes->AddInstance(FTransform::Identity);
	SetLifeSpan(180.f);
}

void ADesertBossPortal::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Age += DeltaSeconds;
	const float Open = FMath::Clamp((Age - 2.5f) / 1.5f, 0.f, 1.f);
	Gate->SetRelativeScale3D(FVector(4.6f * Open, 6.5f * Open, 1.f));
	if (FinalVictory)
	{
		Gate->SetRelativeLocation(FVector(0, 0, 300));
		Gate->SetRelativeScale3D(FVector(6.2f * Open, 8.f * Open, 1));
		VictoryHalo->SetRelativeRotation(FRotator(90, 0, -Age * 18.f));
		VictoryHalo->SetRelativeScale3D(FVector(9.f * Open, 9.f * Open, 1));
		if (HaloMaterial)
			HaloMaterial->SetScalarParameterValue(TEXT("Age"), -Age * .6f);
	}
	if (GateMaterial)
		GateMaterial->SetScalarParameterValue(TEXT("Age"), Age);
	APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
	FVector View;
	FRotator Rotation;
	if (PC)
		PC->GetPlayerViewPoint(View, Rotation);
	const FQuat Facing = FQuat::FindBetweenNormals(FVector::UpVector, (View - GetActorLocation()).GetSafeNormal());
	for (int32 i = 0; i < Motes->GetInstanceCount(); ++i)
	{
		const float Seed = i * 2.39996f;
		FVector Position;
		float Size;
		if (FinalVictory)
		{
			const float T = FMath::Fmod(Age * .24f + i * .137f, 1.f), Angle = Seed + Age * 1.6f;
			const float Radius = Age < 4.f ? 650.f * (1.f - T) : 180.f + 60.f * FMath::Sin(T * PI);
			Position = FVector(FMath::Cos(Angle) * Radius, FMath::Sin(Angle) * Radius,
							   40.f + T * (Age < 4.f ? 1600.f : 700.f));
			Size = FMath::Sin(T * PI) * (Age < 4.f ? .8f : .22f);
		}
		else if (Age < 4.f)
		{
			if (WorldBoss)
			{
				const float T = FMath::Fmod(Age * .6f + i * .137f, 1.f);
				Position = FVector(FMath::Cos(Seed) * (350.f + (i % 7) * 100.f),
								   FMath::Sin(Seed) * (350.f + (i % 7) * 100.f), 40.f + T * 1400.f);
				Size = (1.f - T) * (1.f + (i % 4) * .45f);
			}
			else
			{
				const float T = FMath::Clamp(Age / 3.5f, 0.f, 1.f);
				const float Angle = Seed + Age * 4.5f;
				Position = FVector(FMath::Cos(Angle) * (1.f - T) * 950.f, FMath::Sin(Angle) * (1.f - T) * 950.f,
								   30.f + T * 650.f + (i % 9) * 35.f);
				Size = .6f + .6f * FMath::Sin(T * PI);
			}
		}
		else
		{
			const float Angle = Seed + Age * (WorldBoss ? 1.f : -1.8f);
			Position = FVector(0, FMath::Cos(Angle) * 205.f, 230.f + FMath::Sin(Angle) * 290.f);
			Size = i < 48 ? .12f + .07f * FMath::Sin(Age * 4.f + i) : 0.f;
		}
		Motes->UpdateInstanceTransform(i, FTransform(Facing, Position, FVector(Size, Size * (Age < 4 ? 2.8f : 1.f), 1)),
									   false, false, true);
	}
	Motes->MarkRenderStateDirty();
	APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	const US1HealthComponent* Health = Pawn ? Pawn->FindComponentByClass<US1HealthComponent>() : nullptr;
	const float Distance = Pawn ? FVector::Dist(Pawn->GetActorLocation(), GetActorLocation()) : FLT_MAX;
	if (Distance > 650.f || (Health && !Health->IsAlive()))
	{
		ClosePrompt();
		if (Distance > 800.f)
			Dismissed = false;
		return;
	}
	if (Age > 4.f && !Dismissed && !Prompt && PC && PC->IsLocalController())
	{
		Prompt = CreateWidget<UDesertPortalPrompt>(PC);
		Prompt->Portal = this;
		Prompt->AddToViewport(100);
		FInputModeGameAndUI Mode;
		Mode.SetWidgetToFocus(Prompt->TakeWidget());
		Mode.SetHideCursorDuringCapture(false);
		PC->SetInputMode(Mode);
		PC->bShowMouseCursor = true;
	}
}

void ADesertBossPortal::Respond(bool InAccept)
{
	APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
	ACharacter* Player = PC ? Cast<ACharacter>(PC->GetPawn()) : nullptr;
	Dismissed = true;
	if (InAccept && WorldBoss && Player && FVector::Dist(Player->GetActorLocation(), GetActorLocation()) <= 650.f)
	{
		auto* Temple = GetWorld()->GetSubsystem<USunTempleSubsystem>();
		if (!Temple || !Temple->EnterTemple(Player))
		{
			Dismissed = false;
			if (auto* HUD = Cast<ADesertHUD>(PC->GetHUD()); HUD && HUD->HUDWidget)
				HUD->HUDWidget->ShowCombatNotice(
					FText::FromString(TEXT("신전을 불러오는 중입니다. 잠시 후 다시 입장해 주세요.")));
		}
	}
	if (InAccept && !WorldBoss && Player && FVector::Dist(Player->GetActorLocation(), GetActorLocation()) <= 650.f)
	{
		FVector Target = Destination;
		FHitResult Hit;
		if (auto* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld()))
		{
			FNavLocation Projected;
			if (Nav->ProjectPointToNavigation(Target, Projected, FVector(1000, 1000, 3000)))
				Target = Projected.Location;
		}
		if (TempleReturn)
			Target = Destination;
		else if (GetWorld()->LineTraceSingleByObjectType(Hit, Target + FVector(0, 0, 3000),
														 Target - FVector(0, 0, 5000),
														 FCollisionObjectQueryParams(ECC_WorldStatic)))
			Target = Hit.ImpactPoint;
		Target.Z += Player->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 10.f;
		if (Player->TeleportTo(Target, Player->GetActorRotation()))
		{
			Player->GetCharacterMovement()->StopMovementImmediately();
			PC->SetControlRotation(PersistentEntrance ? ArrivalRotation : FRotator(-15.f, 0.f, 0.f));
			if (auto* Skills = Player->FindComponentByClass<US1SkillComponent>())
				Skills->CancelCast();
			if (auto* Party = GetWorld()->GetSubsystem<US1PartySubsystem>())
				Party->RequestPortalFollow(Player->GetActorLocation());
		}
	}
	ClosePrompt();
}

void ADesertBossPortal::ClosePrompt()
{
	if (!Prompt)
		return;
	Prompt->RemoveFromParent();
	Prompt = nullptr;
	if (APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0))
	{
		FInputModeGameAndUI Mode;
		Mode.SetHideCursorDuringCapture(false);
		PC->SetInputMode(Mode);
		PC->bShowMouseCursor = true;
	}
}

void ADesertBossPortal::EndPlay(const EEndPlayReason::Type InReason)
{
	ClosePrompt();
	Super::EndPlay(InReason);
}
