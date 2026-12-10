#include "Game/Arena/ArenaSubsystem.h"
#include "Game/S1Player.h"
#include "Game/Party/S1PartyCompanion.h"
#include "Game/Party/S1PartySubsystem.h"
#include "Game/Combat/S1SkillComponent.h"
#include "Game/Combat/S1HealthComponent.h"
#include "Game/UI/DesertHUD.h"
#include "S1GameInstance.h"
#include "ClientPacketHandler.h"
#include "Kismet/GameplayStatics.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "EngineUtils.h"
#include "AIController.h"
#include "Components/DecalComponent.h"
#include "Components/CapsuleComponent.h"
#include "Materials/MaterialInterface.h"
#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "Components/ProgressBar.h"

bool UArenaSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE);
}

int64 UArenaSubsystem::LocalId() const
{
	if (auto* P = Cast<AS1Player>(UGameplayStatics::GetPlayerPawn(this, 0)))
		return P->GetPlayerInfo()->object_id();
	return 0;
}

bool UArenaSubsystem::IsLocalParticipant() const
{
	const int64 Id = LocalId();
	return Phase && Id && (Fighters[0].Id == Id || Fighters[1].Id == Id);
}

bool UArenaSubsystem::IsParticipant(const AActor* InActor) const
{
	const auto* Player = Cast<AS1Player>(InActor);
	if (!Player || !Phase)
		return false;
	const int64 Id = const_cast<AS1Player*>(Player)->GetPlayerInfo()->object_id();
	return Id && (Id == Fighters[0].Id || Id == Fighters[1].Id);
}

AActor* UArenaSubsystem::FindFighter(int64 InId) const
{
	if (!InId)
		return nullptr;
	for (TActorIterator<AS1Player> It(GetWorld()); It; ++It)
		if (static_cast<int64>(It->GetPlayerInfo()->object_id()) == InId)
			return *It;
	return nullptr;
}

void UArenaSubsystem::Send(const FString& InCommand)
{
	auto* GI = Cast<US1GameInstance>(GetWorld()->GetGameInstance());
	if (!GI)
		return;
	Protocol::C_CHAT Packet;
	Packet.set_msg(TCHAR_TO_UTF8(*(TEXT("ARENA1 ") + InCommand)));
	GI->SendPacket(ClientPacketHandler::MakeSendBuffer(Packet));
}

void UArenaSubsystem::Join(bool InAI)
{
	if (!LocalId())
	{
		Notice = TEXT("서버에 연결 중입니다. 잠시 후 다시 시도해 주세요.");
	}
	else
	{
		Send(InAI ? TEXT("AI") : TEXT("RANDOM"));
		Notice = TEXT("");
	}
	if (!Notice.IsEmpty())
		if (auto* PC = UGameplayStatics::GetPlayerController(this, 0))
			if (auto* HUD = Cast<ADesertHUD>(PC->GetHUD()); HUD && HUD->HUDWidget)
				HUD->HUDWidget->ShowCombatNotice(FText::FromString(Notice));
}

void UArenaSubsystem::Leave()
{
	Send(TEXT("LEAVE"));
}

bool UArenaSubsystem::RequestSkill(int32 InSlot)
{
	if (!IsLocalParticipant())
		return false;
	if (Phase == 3 && Target.IsValid())
	{
		auto* Player = UGameplayStatics::GetPlayerPawn(this, 0);
		auto* Skills = Player ? Player->FindComponentByClass<US1SkillComponent>() : nullptr;
		if (Skills && Skills->Skills.IsValidIndex(InSlot - 1) && !Skills->IsCasting() &&
			Skills->GetCooldownRemaining(InSlot) <= 0 && Skills->Mana >= Skills->Skills[InSlot - 1].ManaCost &&
			Skills->IsTargetInSkillRange(Target.Get(), InSlot))
			Send(FString::Printf(TEXT("CAST %d"), InSlot));
	}
	return true;
}

bool UArenaSubsystem::SelectOpponent()
{
	if (!IsLocalParticipant())
		return false;
	auto* PC = UGameplayStatics::GetPlayerController(this, 0);
	FHitResult Hit;
	if (PC && PC->GetHitResultUnderCursor(ECC_Visibility, false, Hit) && IsParticipant(Hit.GetActor()) &&
		Hit.GetActor() != PC->GetPawn())
		Target = Hit.GetActor();
	return true;
}

void UArenaSubsystem::ApplyFighter(int32 InIndex, bool InTeleport)
{
	auto& F = Fighters[InIndex];
	auto* Player = Cast<AS1Player>(FindFighter(F.Id));
	if (!Player)
		return;
	if (Phase)
		Player->Tags.AddUnique(TEXT("ArenaParticipant"));
	else
		Player->Tags.Remove(TEXT("ArenaParticipant"));
	if (auto* Bot = Cast<AS1PartyCompanion>(Player))
	{
		Bot->ApplyArenaMotion(F.Position, F.Yaw, InTeleport, Phase != 0);
	}
	if (!Player->IsMyPlayer() && !Cast<AS1PartyCompanion>(Player))
	{
		Player->GetCharacterMovement()->SetComponentTickEnabled(!Phase);
		if (!Phase)
			Player->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
	}
	if (InTeleport)
	{
		if (!Player->IsMyPlayer())
		{
			Protocol::PosInfo Info;
			Info.set_object_id(F.Id);
			Info.set_x(F.Position.X);
			Info.set_y(F.Position.Y);
			Info.set_z(F.Position.Z);
			Info.set_yaw(F.Yaw);
			Info.set_state(Protocol::MOVE_STATE_IDLE);
			Player->SetDestInfo(Info);
		}
		if (auto* S = Player->FindComponentByClass<US1SkillComponent>())
			S->CancelCast();
		const FVector Old = Player->GetActorLocation();
		Player->SetActorLocation(F.Position, false, nullptr, ETeleportType::TeleportPhysics);
		Player->SetActorRotation(FRotator(0, F.Yaw, 0));
		Player->GetCharacterMovement()->Velocity = InTeleport ? FVector::ZeroVector : (F.Position - Old) * 10.f;
		Player->SetMoveState(!InTeleport && FVector::Dist2D(Old, F.Position) > 2 ? Protocol::MOVE_STATE_RUN
																				 : Protocol::MOVE_STATE_IDLE);
		if (InTeleport && Player->IsMyPlayer())
			if (auto* PC = Cast<APlayerController>(Player->GetController()))
				PC->SetControlRotation(FRotator(-15, F.Yaw, 0));
	}
	if (auto* H = Player->FindComponentByClass<US1HealthComponent>())
	{
		const float Previous = H->Health;
		H->Health = F.HP;
		if (Previous != F.HP)
			H->OnHealthChanged.Broadcast(H->Health, H->MaxHealth);
	}
	if (auto* S = Player->FindComponentByClass<US1SkillComponent>())
		S->Mana = F.MP;
}

void UArenaSubsystem::Receive(const FString& InMessage)
{
	TArray<FString> Tokens;
	InMessage.ParseIntoArrayWS(Tokens);
	if (Tokens.Num() < 3 || Tokens[0] != TEXT("ARENA1"))
		return;
	if (Tokens[1] == TEXT("CORRECT") && Tokens.Num() == 7)
	{
		if (FCString::Atoi64(*Tokens[2]) == LocalId())
			if (auto* Player = Cast<ACharacter>(FindFighter(LocalId())))
			{
				Player->GetCharacterMovement()->StopMovementImmediately();
				Player->SetActorLocation(
					FVector(FCString::Atof(*Tokens[3]), FCString::Atof(*Tokens[4]), FCString::Atof(*Tokens[5])), false,
					nullptr, ETeleportType::TeleportPhysics);
			}
		return;
	}
	if (Tokens[1] == TEXT("NOTICE"))
	{
		Notice = Tokens[2] == TEXT("BUSY")	  ? TEXT("투기장이 사용 중입니다. 경기가 끝난 후 신청해 주세요.")
				 : Tokens[2] == TEXT("NO_AI") ? TEXT("지금 매칭되는 상대가 없습니다")
											  : TEXT("투기장 안내원 가까이에서 신청해 주세요.");
		if (auto* PC = UGameplayStatics::GetPlayerController(this, 0))
			if (auto* H = Cast<ADesertHUD>(PC->GetHUD()); H && H->HUDWidget)
				H->HUDWidget->ShowCombatNotice(FText::FromString(Notice));
		return;
	}
	if (Tokens[1] == TEXT("CAST") && (Tokens.Num() == 4 || Tokens.Num() == 5))
	{
		const int64 Id = FCString::Atoi64(*Tokens[2]);
		const int32 Slot = FCString::Atoi(*Tokens[3]);
		auto* Actor = FindFighter(Id);
		auto* Enemy = FindFighter(Id == Fighters[0].Id ? Fighters[1].Id : Fighters[0].Id);
		if (!Actor || !Enemy)
			return;
		auto* Skills = Actor->FindComponentByClass<US1SkillComponent>();
		if (!Skills)
		{
			Skills = NewObject<US1SkillComponent>(Actor);
			Skills->RegisterComponent();
			Skills->ConfigureProfession(Id == Fighters[0].Id ? Fighters[0].Skin : Fighters[1].Skin);
		}
		if (!Slot)
			Skills->CancelCast();
		else
		{
			Skills->CastArenaSkill(Slot, Enemy);
			Skills->NetworkProjectileId = Tokens.Num() == 5 ? FCString::Strtoui64(*Tokens[4], nullptr, 10) : 0;
		}
		return;
	}
	if (Tokens[1] != TEXT("STATE") || Tokens.Num() != 24)
		return;
	const int32 OldPhase = Phase;
	const int64 OldSerial = Serial;
	Serial = FCString::Atoi64(*Tokens[2]);
	Phase = FCString::Atoi(*Tokens[3]);
	Remaining = FMath::Max(0.f, FCString::Atof(*Tokens[4]) * .001f);
	Winner = FCString::Atoi64(*Tokens[5]);
	LastSnapshot = GetWorld()->GetTimeSeconds();
	for (int i = 0; i < 2; ++i)
	{
		const int k = 6 + i * 9;
		auto& F = Fighters[i];
		const int64 OldId = F.Id;
		F.Id = FCString::Atoi64(*Tokens[k]);
		F.AI = FCString::Atoi(*Tokens[k + 1]) != 0;
		F.Skin = FCString::Atoi(*Tokens[k + 2]);
		F.HP = FCString::Atof(*Tokens[k + 3]);
		F.MP = FCString::Atof(*Tokens[k + 4]);
		F.Position =
			FVector(FCString::Atof(*Tokens[k + 5]), FCString::Atof(*Tokens[k + 6]), FCString::Atof(*Tokens[k + 7]));
		F.Yaw = FCString::Atof(*Tokens[k + 8]);
		ApplyFighter(i, Serial != OldSerial || OldId != F.Id || (OldPhase != Phase && (Phase == 0 || OldPhase == 0)));
	}
	if (OldPhase != Phase && (Phase == 4 || Phase == 0))
		for (auto& F : Fighters)
			if (auto* Actor = FindFighter(F.Id))
				if (auto* S = Actor->FindComponentByClass<US1SkillComponent>())
					S->CancelCast();
	if (OldPhase != 3 && Phase == 3)
		StartFlash = 1.f;
	if (IsLocalParticipant())
		Target = FindFighter(Fighters[0].Id == LocalId() ? Fighters[1].Id : Fighters[0].Id);
	if (!Phase)
		Target.Reset();
}

void UArenaSubsystem::Tick(float DeltaTime)
{
	if (Phase)
		for (auto& F : Fighters)
		{
			auto* Remote = Cast<AS1Player>(FindFighter(F.Id));
			if (!Remote || Remote->IsMyPlayer() || Cast<AS1PartyCompanion>(Remote))
				continue;
			const FVector Old = Remote->GetActorLocation();
			Remote->SetActorLocation(FMath::VInterpTo(Old, F.Position, DeltaTime, 12.f));
			Remote->SetActorRotation(
				FMath::RInterpTo(Remote->GetActorRotation(), FRotator(0, F.Yaw, 0), DeltaTime, 12.f));
			Remote->GetCharacterMovement()->Velocity =
				(Remote->GetActorLocation() - Old) / FMath::Max(DeltaTime, .001f);
			Remote->GetCharacterMovement()->SetMovementMode(Remote->IsNetworkAirborne() ? MOVE_Falling : MOVE_Walking);
			Remote->SetMoveState(Remote->IsNetworkAirborne()			 ? Protocol::MOVE_STATE_JUMP
								 : Remote->GetVelocity().Size2D() > 20.f ? Protocol::MOVE_STATE_RUN
																		 : Protocol::MOVE_STATE_IDLE);
			Remote->ConsumeMovementInputVector();
		}
	auto* PC = UGameplayStatics::GetPlayerController(this, 0);
	auto* Player = PC ? Cast<ACharacter>(PC->GetPawn()) : nullptr;
	if (!PC || !Player)
		return;
	if (IsLocalParticipant() && GetWorld()->GetTimeSeconds() - LastSnapshot > 8.f)
	{
		Phase = 0;
		Target.Reset();
		for (auto& F : Fighters)
			if (auto* Actor = FindFighter(F.Id))
				Actor->Tags.Remove(TEXT("ArenaParticipant"));
		Player->SetActorLocation(FVector(13200, -2300, 760), false, nullptr, ETeleportType::TeleportPhysics);
		if (auto* HUD = Cast<ADesertHUD>(PC->GetHUD()); HUD && HUD->HUDWidget)
			HUD->HUDWidget->ShowCombatNotice(FText::FromString(TEXT("서버 응답이 끊겨 투기장에서 나왔습니다.")));
	}
	const bool Active = IsLocalParticipant();
	const bool ShouldLock = Active && Phase != 3;
	if (Locked != ShouldLock)
	{
		Locked = ShouldLock;
		PC->SetIgnoreMoveInput(Locked);
		if (Locked)
		{
			Player->GetCharacterMovement()->StopMovementImmediately();
			Player->GetCharacterMovement()->DisableMovement();
			if (auto* S = Player->FindComponentByClass<US1SkillComponent>())
				S->CancelCast();
		}
		else
			Player->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
	}
	if (Active)
	{
		// Reapply the server position only when locked or correcting a large arena escape.
		const int Side = Fighters[0].Id == LocalId() ? 0 : 1;
		if (Locked || FVector::Dist2D(Player->GetActorLocation(), FVector(13200, 1100, 744)) > 1550)
			Player->SetActorLocation(Fighters[Side].Position, false, nullptr, ETeleportType::TeleportPhysics);
		if (!Widget)
		{
			Widget = CreateWidget<UArenaMatchWidget>(PC);
			Widget->AddToViewport(95);
		}
		Widget->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		Widget->Refresh(this);
		if (Target.IsValid())
		{
			if (!Marker)
			{
				Marker = NewObject<UDecalComponent>(Player);
				Marker->SetDecalMaterial(LoadObject<UMaterialInterface>(
					nullptr, TEXT("/Game/Asset/UI/DesertHUD/Materials/M_MonsterTargetRing")));
				Marker->DecalSize = FVector(35, 95, 95);
				Marker->SetFadeScreenSize(0);
				Marker->RegisterComponent();
			}
			Marker->SetWorldLocationAndRotation(
				FVector(Target->GetActorLocation().X, Target->GetActorLocation().Y, 649), FRotator(-90, 0, 0));
			Marker->SetVisibility(true);
		}
		if (GetWorld()->GetTimeSeconds() - LastSnapshot > 4.f)
		{
			Notice = TEXT("서버 응답을 기다리는 중입니다.");
		}
	}
	else
	{
		if (Widget)
			Widget->SetVisibility(ESlateVisibility::Collapsed);
		if (Marker)
			Marker->SetVisibility(false);
	}
	StartFlash = FMath::Max(0.f, StartFlash - DeltaTime);
	if (Phase >= 2)
		Remaining = FMath::Max(0.f, Remaining - DeltaTime);
}

void UArenaSubsystem::Deinitialize()
{
	if (Locked)
		if (auto* PC = UGameplayStatics::GetPlayerController(this, 0))
			PC->SetIgnoreMoveInput(false);
	if (Widget)
		Widget->RemoveFromParent();
	if (Marker)
		Marker->DestroyComponent();
	Super::Deinitialize();
}

TSharedRef<SWidget> UArenaMatchWidget::RebuildWidget()
{
	if (!WidgetTree->RootWidget)
	{
		auto* Canvas = WidgetTree->ConstructWidget<UCanvasPanel>();
		WidgetTree->RootWidget = Canvas;
		auto* Panel = WidgetTree->ConstructWidget<UCanvasPanel>();
		auto* PS = Canvas->AddChildToCanvas(Panel);
		PS->SetAnchors(FAnchors(.5f, 0));
		PS->SetAlignment(FVector2D(.5, 0));
		PS->SetPosition(FVector2D(0, 28));
		PS->SetSize(FVector2D(600, 110));
		auto* Back = WidgetTree->ConstructWidget<UBorder>();
		Back->SetBrushColor(FLinearColor(.045, .025, .015, .94));
		Panel->AddChildToCanvas(Back)->SetSize(FVector2D(600, 110));
		auto AddText = [&](const FVector2D& Position, const FVector2D& Size, int FontSize)
		{
			auto* T = WidgetTree->ConstructWidget<UTextBlock>();
			T->SetJustification(ETextJustify::Center);
			auto Font = T->GetFont();
			Font.Size = FontSize;
			T->SetFont(Font);
			auto* S = Panel->AddChildToCanvas(T);
			S->SetPosition(Position);
			S->SetSize(Size);
			return T;
		};
		Status = AddText(FVector2D(10, 8), FVector2D(580, 32), 21);
		Opponent = AddText(FVector2D(10, 43), FVector2D(580, 28), 18);
		Health = WidgetTree->ConstructWidget<UProgressBar>();
		Health->SetFillColorAndOpacity(FLinearColor(.85, .08, .06));
		auto* HS = Panel->AddChildToCanvas(Health);
		HS->SetPosition(FVector2D(24, 78));
		HS->SetSize(FVector2D(552, 18));
		Countdown = WidgetTree->ConstructWidget<UTextBlock>();
		auto Font = Countdown->GetFont();
		Font.Size = 60;
		Countdown->SetFont(Font);
		Countdown->SetColorAndOpacity(FSlateColor(FLinearColor(1, .8, .25)));
		Countdown->SetJustification(ETextJustify::Center);
		auto* CS = Canvas->AddChildToCanvas(Countdown);
		CS->SetAnchors(FAnchors(.5, .35));
		CS->SetAlignment(FVector2D(.5, .5));
		CS->SetSize(FVector2D(600, 100));
		ExitButton = WidgetTree->ConstructWidget<UButton>();
		auto* ES = Canvas->AddChildToCanvas(ExitButton);
		ES->SetAnchors(FAnchors(.5, .82));
		ES->SetAlignment(FVector2D(.5, .5));
		ES->SetSize(FVector2D(280, 46));
		auto* Label = WidgetTree->ConstructWidget<UTextBlock>();
		Label->SetText(FText::FromString(TEXT("매칭 취소 · 나가기")));
		auto ExitFont = Label->GetFont();
		ExitFont.Size = 20;
		Label->SetFont(ExitFont);
		ExitButton->AddChild(Label);
		ExitButton->OnClicked.AddDynamic(this, &UArenaMatchWidget::Leave);
	}
	return Super::RebuildWidget();
}

void UArenaMatchWidget::Refresh(UArenaSubsystem* A)
{
	if (!Status)
		return;
	const int Side = A->Fighters[0].Id == A->LocalId() ? 0 : 1;
	const auto& Enemy = A->Fighters[1 - Side];
	const TCHAR* Jobs[] = {TEXT("마법사"), TEXT("궁수"), TEXT("전사"), TEXT("도적")};
	FString S = A->Phase == 1	? TEXT("상대를 기다리는 중 · 파란 진영")
				: A->Phase == 2 ? TEXT("매칭 완료 · 잠시 후 시작합니다")
				: A->Phase == 4
					? TEXT("경기 종료 · 잠시 후 마을로 이동합니다")
					: FString::Printf(TEXT("1 : 1 투기장   |   남은 시간 %02d:%02d"),
									  FMath::CeilToInt(A->Remaining) / 60, FMath::CeilToInt(A->Remaining) % 60);
	Status->SetText(FText::FromString(S));
	Opponent->SetText(FText::FromString(Enemy.Id ? FString::Printf(TEXT("상대 %s %s   %.0f / 1,000"),
																   Enemy.AI ? TEXT("AI") : TEXT("플레이어"),
																   Jobs[FMath::Clamp(Enemy.Skin, 0, 3)], Enemy.HP)
												 : TEXT("다른 플레이어의 랜덤 매칭 신청을 기다립니다")));
	Health->SetPercent(Enemy.Id ? Enemy.HP / 1000 : 0);
	Countdown->SetText(FText::FromString(A->Phase == 2 ? FString::FromInt(FMath::Max(1, FMath::CeilToInt(A->Remaining)))
										 : A->Phase == 4	 ? (A->Winner == 0				? TEXT("무승부")
																: A->Winner == A->LocalId() ? TEXT("승리!")
																							: TEXT("패배"))
										 : A->StartFlash > 0 ? TEXT("시작!")
															 : TEXT("")));
	ExitButton->SetVisibility(A->Phase == 1 ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
}

void UArenaMatchWidget::Leave()
{
	if (auto* A = GetWorld()->GetSubsystem<UArenaSubsystem>())
		A->Leave();
}
