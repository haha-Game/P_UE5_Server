#include "Game/UI/S1LoginWidget.h"
#include "S1GameInstance.h"
#include "Game/UI/DesertHUD.h"
#include "Game/S1Player.h"
#include "Game/Combat/S1SkillComponent.h"
#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/ScaleBox.h"
#include "Components/SizeBox.h"
#include "Components/Image.h"
#include "Components/EditableTextBox.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/Slider.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "Kismet/GameplayStatics.h"
#include "Game/Character/S1AppearanceMesh.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Animation/AnimInstance.h"

US1LoginWidget::US1LoginWidget(const FObjectInitializer& InInitializer) : Super(InInitializer)
{
}

TSharedRef<SWidget> US1LoginWidget::RebuildWidget()
{
	auto* Root = WidgetTree->ConstructWidget<UCanvasPanel>();
	WidgetTree->RootWidget = Root;
	auto* Scale = WidgetTree->ConstructWidget<UScaleBox>();
	Scale->SetStretch(EStretch::ScaleToFit);
	auto* ScaleSlot = Root->AddChildToCanvas(Scale);
	ScaleSlot->SetAnchors(FAnchors(0, 0, 1, 1));
	ScaleSlot->SetOffsets(FMargin(0));
	auto* Size = WidgetTree->ConstructWidget<USizeBox>();
	Size->SetWidthOverride(1672);
	Size->SetHeightOverride(941);
	Scale->AddChild(Size);
	auto* Canvas = WidgetTree->ConstructWidget<UCanvasPanel>();
	Size->AddChild(Canvas);
	auto Place = [](UCanvasPanel* C, UWidget* W, FVector2D P, FVector2D S)
	{
		auto* Slot = C->AddChildToCanvas(W);
		Slot->SetPosition(P);
		Slot->SetSize(S);
	};
	auto Rect = [&](UCanvasPanel* C, FVector2D P, FVector2D S, FLinearColor Color)
	{
		auto* I = WidgetTree->ConstructWidget<UImage>();
		I->SetColorAndOpacity(Color);
		Place(C, I, P, S);
		return I;
	};
	auto Text = [&](UCanvasPanel* C, const TCHAR* T, int32 FontSize, FVector2D P, FVector2D S, FLinearColor Color)
	{
		auto* W = WidgetTree->ConstructWidget<UTextBlock>();
		auto F = W->GetFont();
		F.Size = FontSize;
		W->SetFont(F);
		W->SetText(FText::FromString(T));
		W->SetColorAndOpacity(Color);
		W->SetJustification(ETextJustify::Center);
		Place(C, W, P, S);
		return W;
	};
	auto Button = [&](UCanvasPanel* C, const TCHAR* Label, FVector2D P, FVector2D S)
	{
		auto* B = WidgetTree->ConstructWidget<UButton>();
		B->SetBackgroundColor(FLinearColor(.17f, .3f, .045f, 1));
		auto* T = WidgetTree->ConstructWidget<UTextBlock>();
		auto F = T->GetFont();
		F.Size = 27;
		T->SetFont(F);
		T->SetText(FText::FromString(Label));
		T->SetColorAndOpacity(FLinearColor(1, .95f, .8f, 1));
		T->SetJustification(ETextJustify::Center);
		B->AddChild(T);
		Place(C, B, P, S);
		return B;
	};
	Text(Canvas, TEXT("모래바람의 모험"), 38, {400, 38}, {872, 60}, FLinearColor(1, .88f, .52f, 1));
	LoginPanel = WidgetTree->ConstructWidget<UCanvasPanel>();
	Place(Canvas, LoginPanel, {536, 260}, {600, 440});
	Rect(LoginPanel, {0, 0}, {600, 440}, FLinearColor(.19f, .08f, .025f, 1));
	Rect(LoginPanel, {7, 7}, {586, 426}, FLinearColor(.66f, .4f, .14f, 1));
	Rect(LoginPanel, {13, 13}, {574, 414}, FLinearColor(.91f, .78f, .52f, .98f));
	Text(LoginPanel, TEXT("로그인"), 30, {40, 26}, {520, 48}, FLinearColor(.22f, .1f, .035f, 1));
	auto Field = [&](FName Name, const TCHAR* Hint, float Y, bool Secret)
	{
		auto* W = WidgetTree->ConstructWidget<UEditableTextBox>(UEditableTextBox::StaticClass(), Name);
		auto S = W->GetWidgetStyle();
		FSlateBrush Cream;
		Cream.DrawAs = ESlateBrushDrawType::Box;
		Cream.TintColor = FLinearColor(.98f, .92f, .78f, 1);
		S.SetBackgroundImageNormal(Cream);
		S.SetBackgroundImageHovered(Cream);
		S.SetBackgroundImageFocused(Cream);
		S.SetForegroundColor(FLinearColor(.2f, .1f, .04f, 1));
		S.SetPadding(FMargin(16, 8));
		auto F = S.TextStyle.Font;
		F.Size = 28;
		S.SetFont(F);
		W->SetWidgetStyle(S);
		W->SetHintText(FText::FromString(Hint));
		W->SetIsPassword(Secret);
		W->SetClearKeyboardFocusOnCommit(false);
		W->OnTextCommitted.AddDynamic(this, &US1LoginWidget::HandleCommitted);
		Place(LoginPanel, W, {45, Y}, {510, 68});
		return W;
	};
	Editable_Username = Field(TEXT("Editable_Username"), TEXT("아이디"), 100, false);
	Editable_Password = Field(TEXT("Editable_Password"), TEXT("비밀번호"), 190, true);
	Btn_Login = Button(LoginPanel, TEXT("로그인"), {45, 285}, {510, 70});
	Btn_Login->OnClicked.AddDynamic(this, &US1LoginWidget::HandleLogin);
	SelectionPanel = WidgetTree->ConstructWidget<UCanvasPanel>();
	Place(Canvas, SelectionPanel, {0, 0}, {1672, 941});
	SelectionPanel->SetVisibility(ESlateVisibility::Collapsed);
	Text(SelectionPanel, TEXT("함께 모험할 캐릭터를 클릭하세요"), 28, {300, 790}, {1072, 64},
		 FLinearColor(1, .9f, .65f, 1));
	CustomizePanel = WidgetTree->ConstructWidget<UCanvasPanel>();
	Place(Canvas, CustomizePanel, {1040, 170}, {530, 590});
	CustomizePanel->SetVisibility(ESlateVisibility::Collapsed);
	Rect(CustomizePanel, {0, 0}, {530, 590}, FLinearColor(.12f, .065f, .025f, .96f));
	Rect(CustomizePanel, {5, 5}, {520, 580}, FLinearColor(.83f, .68f, .43f, .98f));
	Txt_Selection = Text(CustomizePanel, TEXT(""), 20, {20, 24}, {490, 70}, FLinearColor(.2f, .09f, .03f, 1));
	Txt_Selection->SetAutoWrapText(true);
	Text(CustomizePanel, TEXT("닉네임"), 23, {30, 100}, {150, 40}, FLinearColor(.2f, .09f, .03f, 1));
	Editable_Nickname =
		WidgetTree->ConstructWidget<UEditableTextBox>(UEditableTextBox::StaticClass(), TEXT("Editable_Nickname"));
	Editable_Nickname->SetHintText(FText::FromString(TEXT("1~16자")));
	auto NameStyle = Editable_Username->GetWidgetStyle();
	NameStyle.SetPadding(FMargin(12, 6));
	Editable_Nickname->SetWidgetStyle(NameStyle);
	Place(CustomizePanel, Editable_Nickname, {35, 145}, {460, 58});
	const TCHAR* Labels[] = {TEXT("머리 크기"), TEXT("다리 길이"), TEXT("몸통 크기")};
	const float Min[] = {.8f, .9f, .85f}, Max[] = {1.3f, 1.2f, 1.2f};
	for (int32 i = 0; i < 3; ++i)
	{
		ProportionLabels.Add(
			Text(CustomizePanel, Labels[i], 20, {30, 225.f + i * 75}, {210, 32}, FLinearColor(.2f, .09f, .03f, 1)));
		auto* Slider = WidgetTree->ConstructWidget<USlider>();
		Slider->SetMinValue(Min[i]);
		Slider->SetMaxValue(Max[i]);
		Slider->SetStepSize(.01f);
		Slider->SetValue(1.f);
		Slider->OnValueChanged.AddDynamic(this, &US1LoginWidget::HandleProportions);
		Place(CustomizePanel, Slider, {240, 225.f + i * 75}, {250, 34});
		ProportionSliders.Add(Slider);
	}
	Btn_Enter = Button(CustomizePanel, TEXT("필드 입장"), {35, 475}, {460, 65});
	Btn_Enter->OnClicked.AddDynamic(this, &US1LoginWidget::HandleEnter);
	auto* Back = Button(CustomizePanel, TEXT("다른 캐릭터 선택"), {35, 410}, {460, 48});
	Back->OnClicked.AddDynamic(this, &US1LoginWidget::BackToCharacters);
	for (int32 i = 0; i < 4; ++i)
	{
		auto* Hit = WidgetTree->ConstructWidget<UButton>();
		auto Style = Hit->GetStyle();
		FSlateBrush Clear;
		Clear.DrawAs = ESlateBrushDrawType::NoDrawType;
		Style.SetNormal(Clear);
		Style.SetHovered(Clear);
		Style.SetPressed(Clear);
		Hit->SetStyle(Style);
		Place(Root, Hit, {0, 0}, {0, 0});
		Hit->SetVisibility(ESlateVisibility::Collapsed);
		CharacterHitButtons.Add(Hit);
	}
	CharacterHitButtons[0]->OnClicked.AddDynamic(this, &US1LoginWidget::SelectMage);
	CharacterHitButtons[1]->OnClicked.AddDynamic(this, &US1LoginWidget::SelectWarrior);
	CharacterHitButtons[2]->OnClicked.AddDynamic(this, &US1LoginWidget::SelectArcher);
	CharacterHitButtons[3]->OnClicked.AddDynamic(this, &US1LoginWidget::SelectRogue);
	Txt_Status = Text(Canvas, TEXT(""), 18, {450, 655}, {772, 40}, FLinearColor(1, .8f, .5f, 1));
	return Super::RebuildWidget();
}

void US1LoginWidget::CreatePreview()
{
	auto* W = GetWorld();
	if (!W || PreviewCamera)
		return;
	PreviewCamera = W->SpawnActor<ACameraActor>(FVector(13200, -800, 1120), FRotator(-12, 90, 0));
	PreviewCamera->GetCameraComponent()->SetFieldOfView(56);
	PreviewCamera->GetCameraComponent()->SetConstraintAspectRatio(false);
	if (auto* PC = GetOwningPlayer())
		PC->SetViewTarget(PreviewCamera);
	const int32 Professions[] = {0, 2, 1, 3};
	const TCHAR* Skins[] = {TEXT("Apple"), TEXT("Banana"), TEXT("Rabbit"), TEXT("Tree")};
	for (int32 i = 0; i < 4; ++i)
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		auto* P = W->SpawnActor<AS1Player>(FVector(13860 - i * 440, 900, 744), FRotator(0, -90, 0), Params);
		if (!P)
			continue;
		P->Tags.Add(TEXT("LoginPreview"));
		P->SetActorEnableCollision(false);
		P->GetCharacterMovement()->DisableMovement();
		P->GetMesh()->SetRelativeLocation(FVector(0, 0, -98));
		P->GetMesh()->SetRelativeRotation(FRotator(0, -90, 0));
		P->GetMesh()->SetRelativeScale3D(FVector(1.6f));
		P->GetMesh()->SetSkeletalMesh(LoadObject<USkeletalMesh>(
			nullptr, *FString::Printf(TEXT("/Game/Asset/PlayerSkins/%s/Combined/model"), Skins[i])));
		P->GetMesh()->SetAnimInstanceClass(LoadClass<UAnimInstance>(
			nullptr, TEXT("/Game/Blueprints/Player/Animation/ABP_CompanionStaff.ABP_CompanionStaff_C")));
		auto* Skills = NewObject<US1SkillComponent>(P);
		P->AddInstanceComponent(Skills);
		Skills->RegisterComponent();
		Skills->ConfigureProfession(Professions[i]);
		TArray<UStaticMeshComponent*> Weapons;
		P->GetComponents(Weapons);
		for (auto* Weapon : Weapons)
			Weapon->SetWorldScale3D(Weapon->GetComponentScale() * 2.f);
		PreviewPlayers.Add(P);
	}
}

void US1LoginWidget::SelectProfession(int32 InProfession)
{
	SelectedProfession = InProfession;
	FocusedCharacter = true;
	const FVector Saved = Proportions[InProfession];
	for (int32 i = 0; i < ProportionSliders.Num(); ++i)
		ProportionSliders[i]->SetValue(Saved[i]);
	HandleProportions(0);
	const TCHAR* Descriptions[] = {TEXT("마법사 · 지팡이 · 원거리 마법 6종 / 범위 마법 2종"),
								   TEXT("궁수 · 활과 화살통 · 단일 스킬 6종 / 범위 스킬 2종"),
								   TEXT("전사 · 장검 · 근접 스킬 6종 / 범위 스킬 2종"),
								   TEXT("도적 · 쌍단검 · 단일 스킬 6종 / 범위 스킬 2종")};
	if (Txt_Selection)
		Txt_Selection->SetText(FText::FromString(Descriptions[InProfession]));
	const int32 Order[] = {0, 2, 1, 3};
	for (int32 i = 0; i < ProfessionButtons.Num(); ++i)
		ProfessionButtons[i]->SetBackgroundColor(Order[i] == InProfession ? FLinearColor(.8f, .49f, .1f, 1)
																		  : FLinearColor(.13f, .19f, .08f, 1));
}

void US1LoginWidget::SelectMage()
{
	SelectProfession(0);
}

void US1LoginWidget::SelectWarrior()
{
	SelectProfession(2);
}

void US1LoginWidget::SelectArcher()
{
	SelectProfession(1);
}

void US1LoginWidget::SelectRogue()
{
	SelectProfession(3);
}

void US1LoginWidget::HandleEnter()
{
	if (auto* GI = Cast<US1GameInstance>(GetGameInstance()))
	{
		const FString Name = Editable_Nickname->GetText().ToString().TrimStartAndEnd();
		bool Valid = !Name.IsEmpty() && Name.Len() <= 16;
		for (TCHAR Ch : Name)
			if (FChar::IsControl(Ch))
				Valid = false;
		if (!Valid)
		{
			GI->LoginStatus = TEXT("닉네임을 1~16자로 입력해 주세요.");
			return;
		}
		GI->SelectedNickname = Name;
		GI->SelectedProportions = Proportions[SelectedProfession];
		GI->EnterWithProfession(SelectedProfession);
		PendingSeconds = 0;
	}
}

void US1LoginWidget::BackToCharacters()
{
	FocusedCharacter = false;
}

void US1LoginWidget::HandleProportions(float InValue)
{
	if (ProportionSliders.Num() != 3)
		return;
	FVector Values(ProportionSliders[0]->GetValue(), ProportionSliders[1]->GetValue(),
				   ProportionSliders[2]->GetValue());
	Proportions[SelectedProfession] = Values;
	const TCHAR* Labels[] = {TEXT("머리 크기"), TEXT("다리 길이"), TEXT("몸통 크기")};
	for (int32 i = 0; i < 3; ++i)
		ProportionLabels[i]->SetText(
			FText::FromString(FString::Printf(TEXT("%s  %.0f%%"), Labels[i], Values[i] * 100.f)));
	const int32 Order[] = {0, 2, 1, 3};
	for (int32 i = 0; i < PreviewPlayers.Num(); ++i)
		if (Order[i] == SelectedProfession)
			PreviewPlayers[i]->SetAppearance(TEXT(""), Values.X, Values.Y, Values.Z);
}

void US1LoginWidget::HandleLogin()
{
	if (auto* GI = Cast<US1GameInstance>(GetGameInstance()))
	{
		GI->SubmitLogin(Editable_Username->GetText().ToString(), Editable_Password->GetText().ToString());
		Editable_Password->SetText(FText::GetEmpty());
		PendingSeconds = 0;
	}
}

void US1LoginWidget::HandleCommitted(const FText& InText, ETextCommit::Type InMethod)
{
	if (InMethod == ETextCommit::OnEnter)
		HandleLogin();
}

void US1LoginWidget::NativeTick(const FGeometry& InGeometry, float InDeltaTime)
{
	Super::NativeTick(InGeometry, InDeltaTime);
	CreatePreview();
	auto* GI = Cast<US1GameInstance>(GetGameInstance());
	if (!GI)
		return;
	GI->HandleRecvPackets();
	if (GI->IsLoggedIn())
	{
		if (auto* PC = GetOwningPlayer())
			if (auto* HUD = Cast<ADesertHUD>(PC->GetHUD()))
				if (HUD->HUDWidget)
					HUD->HUDWidget->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		RemoveFromParent();
		return;
	}
	const bool Choosing = GI->IsAuthenticated();
	LoginPanel->SetVisibility(Choosing ? ESlateVisibility::Collapsed : ESlateVisibility::SelfHitTestInvisible);
	SelectionPanel->SetVisibility(Choosing && !FocusedCharacter ? ESlateVisibility::SelfHitTestInvisible
																: ESlateVisibility::Collapsed);
	CustomizePanel->SetVisibility(Choosing && FocusedCharacter ? ESlateVisibility::SelfHitTestInvisible
															   : ESlateVisibility::Collapsed);
	const int32 Order[] = {0, 2, 1, 3};
	FVector CameraTarget(13200, -800, 1120);
	FRotator CameraRotation(-12, 90, 0);
	for (int32 i = 0; i < PreviewPlayers.Num(); ++i)
	{
		AS1Player* P = PreviewPlayers[i];
		const bool Selected = Order[i] == SelectedProfession;
		P->SetActorHiddenInGame(Choosing && FocusedCharacter && !Selected);
		if (Choosing && FocusedCharacter && Selected)
		{
			CameraTarget = P->GetActorLocation() + FVector(-240, -900, 300);
			CameraRotation = FRotator(-12, 90, 0);
		}
		UButton* Hit = CharacterHitButtons[i];
		Hit->SetVisibility(Choosing && !FocusedCharacter ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
		if (Choosing && !FocusedCharacter)
		{
			FVector2D Top, Bottom;
			const FVector Head = P->GetMesh()->GetSocketLocation(TEXT("head_x")) + FVector(0, 0, 65);
			const FVector Feet = P->GetActorLocation() - FVector(0, 0, 100);
			UGameplayStatics::ProjectWorldToScreen(GetOwningPlayer(), Head, Top, true);
			UGameplayStatics::ProjectWorldToScreen(GetOwningPlayer(), Feet, Bottom, true);
			const float Dpi = UWidgetLayoutLibrary::GetViewportScale(this);
			auto* HitSlot = Cast<UCanvasPanelSlot>(Hit->Slot);
			HitSlot->SetPosition(FVector2D(Top.X - 95, Top.Y) / Dpi);
			HitSlot->SetSize(FVector2D(190, FMath::Max(80.f, Bottom.Y - Top.Y)) / Dpi);
		}
	}
	if (PreviewCamera)
	{
		PreviewCamera->SetActorLocation(
			FMath::VInterpTo(PreviewCamera->GetActorLocation(), CameraTarget, InDeltaTime, 5.f));
		PreviewCamera->SetActorRotation(
			FMath::RInterpTo(PreviewCamera->GetActorRotation(), CameraRotation, InDeltaTime, 5.f));
	}
	if (GI->LoginRequested || GI->EntryRequested)
	{
		PendingSeconds += InDeltaTime;
		if (PendingSeconds > 12)
		{
			GI->DisconnectFromGameServer();
			GI->LoginStatus = TEXT("연결 시간이 초과되었습니다. 다시 로그인해 주세요.");
		}
	}
	Btn_Login->SetIsEnabled(!GI->LoginRequested);
	Btn_Enter->SetIsEnabled(!GI->EntryRequested);
	Txt_Status->SetText(FText::FromString(GI->LoginStatus));
}

void US1LoginWidget::NativeDestruct()
{
	for (AS1Player* P : PreviewPlayers)
		if (IsValid(P))
			P->Destroy();
	PreviewPlayers.Empty();
	if (IsValid(PreviewCamera))
		PreviewCamera->Destroy();
	PreviewCamera = nullptr;
	Super::NativeDestruct();
}
