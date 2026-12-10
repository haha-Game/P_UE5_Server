#include "Game/UI/DesertHUD.h"
#include "Game/UI/MapChatWidget.h"
#include "Components/Button.h"
#include "Game/Combat/S1PveSubsystem.h"
#include "Game/UI/S1LoginWidget.h"
#include "S1GameInstance.h"
#include "UObject/ConstructorHelpers.h"
#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Image.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Components/ProgressBar.h"
#include "Components/TextBlock.h"
#include "Engine/Texture2D.h"
#include "GameFramework/PlayerController.h"
#include "Game/Combat/S1HealthComponent.h"
#include "Game/Party/S1PartySubsystem.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "Components/Border.h"
#include "Game/Bosses/DesertBoss.h"
#include "EngineUtils.h"
#include "Game/Combat/PlayerHitShake.h"
#include "Camera/PlayerCameraManager.h"

namespace DesertUI
{
	UTexture2D* Texture(const TCHAR* InName)
	{
		return LoadObject<UTexture2D>(
			nullptr, *FString::Printf(TEXT("/Game/Asset/UI/DesertHUD/Textures/%s.%s"), InName, InName));
	}

	UCanvasPanelSlot* Place(UCanvasPanel* InCanvas, UWidget* InWidget, FVector2D InPosition, FVector2D InSize,
							int32 InZ = 0)
	{
		UCanvasPanelSlot* Slot = InCanvas->AddChildToCanvas(InWidget);
		Slot->SetPosition(InPosition);
		Slot->SetSize(InSize);
		Slot->SetZOrder(InZ);
		return Slot;
	}

	UImage* Image(UWidgetTree* InTree, UCanvasPanel* InCanvas, FName InName, const TCHAR* InTexture,
				  FVector2D InPosition, FVector2D InSize, int32 InZ = 0)
	{
		UImage* Widget = InTree->ConstructWidget<UImage>(UImage::StaticClass(), InName);
		Widget->SetBrushFromTexture(Texture(InTexture));
		Place(InCanvas, Widget, InPosition, InSize, InZ);
		return Widget;
	}

	UTextBlock* Text(UWidgetTree* InTree, UCanvasPanel* InCanvas, FName InName, const FText& InText, int32 InFontSize,
					 FVector2D InPosition, FVector2D InSize, int32 InZ = 5)
	{
		UTextBlock* Widget = InTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), InName);
		FSlateFontInfo Font = Widget->GetFont();
		Font.Size = InFontSize;
		Font.TypefaceFontName = TEXT("Bold");
		Font.OutlineSettings.OutlineSize = 2;
		Font.OutlineSettings.OutlineColor = FLinearColor(0.025f, 0.018f, 0.012f, 1);
		Widget->SetFont(Font);
		Widget->SetColorAndOpacity(FSlateColor(FLinearColor(1, 0.96f, 0.84f)));
		Widget->SetText(InText);
		Place(InCanvas, Widget, InPosition, InSize, InZ);
		return Widget;
	}

	UProgressBar* Bar(UWidgetTree* InTree, UCanvasPanel* InCanvas, FName InName, const TCHAR* InTexture,
					  FVector2D InPosition, FVector2D InSize)
	{
		UProgressBar* Widget = InTree->ConstructWidget<UProgressBar>(UProgressBar::StaticClass(), InName);
		FProgressBarStyle Style;
		Style.BackgroundImage.DrawAs = ESlateBrushDrawType::NoDrawType;
		Style.FillImage.DrawAs = ESlateBrushDrawType::Image;
		Style.FillImage.SetResourceObject(Texture(InTexture));
		Style.FillImage.ImageSize = FVector2D(360, 36);
		Widget->SetWidgetStyle(Style);
		Widget->SetFillColorAndOpacity(FLinearColor::White);
		Widget->SetBorderPadding(FVector2D::ZeroVector);
		Widget->SetBarFillStyle(EProgressBarFillStyle::Mask);
		Place(InCanvas, Widget, InPosition, InSize, 1);
		return Widget;
	}
}

TSharedRef<SWidget> UDesertSkillSlotWidget::RebuildWidget()
{
	if (!WidgetTree->RootWidget)
	{
		UCanvasPanel* Canvas = WidgetTree->ConstructWidget<UCanvasPanel>();
		WidgetTree->RootWidget = Canvas;
		DesertUI::Image(WidgetTree, Canvas, TEXT("Img_Frame"), TEXT("T_SkillFrame"), {0, 0}, {88, 88});
		Img_Icon = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("Img_Icon"));
		Img_Icon->SetBrushFromTexture(IconTexture);
		Img_Icon->SetVisibility(IconTexture ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		DesertUI::Place(Canvas, Img_Icon, {10, 10}, {68, 68}, 1);
		Img_Cooldown = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("Img_Cooldown"));
		Img_Cooldown->SetColorAndOpacity(FLinearColor(0, 0, 0, .7f));
		DesertUI::Place(Canvas, Img_Cooldown, {10, 10}, {68, 68}, 2);
		Img_Cooldown->SetVisibility(ESlateVisibility::Collapsed);
		DesertUI::Text(WidgetTree, Canvas, TEXT("Txt_Key"), FText::AsNumber(SlotNumber), 20, {65, 5}, {22, 30});
		Txt_Cooldown =
			DesertUI::Text(WidgetTree, Canvas, TEXT("Txt_Cooldown"), FText::GetEmpty(), 24, {10, 27}, {68, 35});
		Txt_Cooldown->SetJustification(ETextJustify::Center);
		Txt_Cooldown->SetVisibility(ESlateVisibility::Collapsed);

		SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	}
	return Super::RebuildWidget();
}

void UDesertSkillSlotWidget::SetSkill(FName InSkillId, UTexture2D* InIcon)
{
	SkillId = InSkillId;
	IconTexture = InIcon;
	if (Img_Icon)
	{
		Img_Icon->SetBrushFromTexture(InIcon);
		Img_Icon->SetVisibility(InIcon ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}
}

void UDesertSkillSlotWidget::SetCooldown(float InRemaining, float InDuration)
{
	if (!Img_Cooldown || !Txt_Cooldown)
		return;
	const bool bActive = InRemaining > 0 && InDuration > 0;
	if (!bActive && Img_Cooldown->GetVisibility() == ESlateVisibility::Collapsed &&
		Txt_Cooldown->GetVisibility() == ESlateVisibility::Collapsed)
		return;
	Img_Cooldown->SetVisibility(bActive ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	Txt_Cooldown->SetVisibility(bActive ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	Txt_Cooldown->SetText(FText::AsNumber(FMath::CeilToInt(FMath::Max(0.f, InRemaining))));
	if (UCanvasPanelSlot* CooldownSlot = Cast<UCanvasPanelSlot>(Img_Cooldown->Slot))
	{
		const float Height = bActive ? 68 * FMath::Clamp(InRemaining / InDuration, 0.f, 1.f) : 0;
		CooldownSlot->SetSize({68, Height});
		CooldownSlot->SetPosition({10, 78 - Height});
	}
}

UDesertStatusWidget::UDesertStatusWidget(const FObjectInitializer& InInitializer) : Super(InInitializer)
{
	ConstructorHelpers::FObjectFinder<UMaterialInterface> Frame(
		TEXT("/Game/Asset/UI/DesertHUD/Materials/M_CircularPortrait.M_CircularPortrait"));
	PortraitMaterial = Frame.Object;
}

TSharedRef<SWidget> UDesertStatusWidget::RebuildWidget()
{
	if (!WidgetTree->RootWidget)
	{
		UCanvasPanel* Canvas = WidgetTree->ConstructWidget<UCanvasPanel>();
		WidgetTree->RootWidget = Canvas;
		if (bPartyRow)
		{
			DesertUI::Image(WidgetTree, Canvas, TEXT("Img_PartyFrame"), TEXT("T_PartyFrame"), {80, 7}, {240, 92});
			Bar_HP = DesertUI::Bar(WidgetTree, Canvas, TEXT("Bar_HP"), TEXT("T_Fill_HP"), {105, 43}, {188, 18});
			Bar_MP = DesertUI::Bar(WidgetTree, Canvas, TEXT("Bar_MP"), TEXT("T_Fill_MP"), {105, 67}, {188, 15});
			Txt_Name = DesertUI::Text(WidgetTree, Canvas, TEXT("Txt_Name"), PlayerName, 20, {105, 10}, {190, 30});
		}
		else
		{
			DesertUI::Image(WidgetTree, Canvas, TEXT("Img_HPFrame"), TEXT("T_StatusFrame"), {136, 28}, {420, 60});
			DesertUI::Image(WidgetTree, Canvas, TEXT("Img_MPFrame"), TEXT("T_StatusFrame"), {136, 82}, {420, 60});
			Bar_HP = DesertUI::Bar(WidgetTree, Canvas, TEXT("Bar_HP"), TEXT("T_StatusFill_HP"), {147, 39}, {381, 38});
			Bar_MP = DesertUI::Bar(WidgetTree, Canvas, TEXT("Bar_MP"), TEXT("T_StatusFill_MP"), {147, 93}, {381, 38});
			Txt_HP = DesertUI::Text(WidgetTree, Canvas, TEXT("Txt_HP"), FText::GetEmpty(), 26, {174, 38}, {350, 42});
			Txt_MP = DesertUI::Text(WidgetTree, Canvas, TEXT("Txt_MP"), FText::GetEmpty(), 26, {174, 92}, {350, 42});
			DesertUI::Image(WidgetTree, Canvas, TEXT("Img_LevelBadge"), TEXT("T_LevelBadge"), {5, 112}, {56, 56}, 4);
			Txt_Level =
				DesertUI::Text(WidgetTree, Canvas, TEXT("Txt_Level"), FText::GetEmpty(), 23, {7, 122}, {52, 36}, 6);
			Txt_Level->SetJustification(ETextJustify::Center);
		}
		if (bPartyRow)
			DesertUI::Image(WidgetTree, Canvas, TEXT("Img_PartyPortraitFrame"), TEXT("T_LevelBadge"), {0, 0},
							{106, 106}, 2);
		Img_Portrait = DesertUI::Image(WidgetTree, Canvas, TEXT("Img_Portrait"), TEXT("T_Portrait_Apple"),
									   bPartyRow ? FVector2D(12, 12) : FVector2D(0, 0),
									   bPartyRow ? FVector2D(82, 82) : FVector2D(170, 170), 3);
		if (!bPartyRow && PortraitMaterial)
		{
			PortraitInstance = UMaterialInstanceDynamic::Create(PortraitMaterial, this);
			PortraitInstance->SetTextureParameterValue(TEXT("Portrait"),
													   PortraitTexture ? PortraitTexture.Get()
																	   : DesertUI::Texture(TEXT("T_Portrait_Apple")));
			Img_Portrait->SetBrushFromMaterial(PortraitInstance);
		}
		SetVisibility(ESlateVisibility::HitTestInvisible);
	}
	RefreshUI();
	return Super::RebuildWidget();
}

void UDesertStatusWidget::SetVitals(float InHealth, float InMaxHealth, float InMana, float InMaxMana)
{
	if (Health == InHealth && MaxHealth == InMaxHealth && Mana == InMana && MaxMana == InMaxMana)
		return;
	MaxHealth = FMath::Max(0.f, InMaxHealth);
	MaxMana = FMath::Max(0.f, InMaxMana);
	Health = FMath::Clamp(InHealth, 0.f, MaxHealth);
	Mana = FMath::Clamp(InMana, 0.f, MaxMana);
	RefreshUI();
}

void UDesertStatusWidget::SetIdentity(FText InName, int32 InLevel, UTexture2D* InPortrait)
{
	if (PlayerName.EqualTo(InName) && PlayerLevel == InLevel && PortraitTexture == InPortrait)
		return;
	PlayerName = InName;
	PlayerLevel = InLevel;
	PortraitTexture = InPortrait;
	RefreshUI();
}

void UDesertStatusWidget::RefreshUI()
{
	if (Bar_HP)
		Bar_HP->SetPercent(MaxHealth > 0 ? FMath::Clamp(Health / MaxHealth, 0.f, 1.f) : 0);
	if (Bar_MP)
		Bar_MP->SetPercent(MaxMana > 0 ? FMath::Clamp(Mana / MaxMana, 0.f, 1.f) : 0);
	if (Txt_HP)
		Txt_HP->SetText(FText::Format(NSLOCTEXT("DesertHUD", "HP", "HP  {0} / {1}"),
									  FText::AsNumber(FMath::RoundToInt(Health)),
									  FText::AsNumber(FMath::RoundToInt(MaxHealth))));
	if (Txt_MP)
		Txt_MP->SetText(FText::Format(NSLOCTEXT("DesertHUD", "MP", "MP  {0} / {1}"),
									  FText::AsNumber(FMath::RoundToInt(Mana)),
									  FText::AsNumber(FMath::RoundToInt(MaxMana))));
	if (Txt_Level)
		Txt_Level->SetText(FText::AsNumber(PlayerLevel));
	if (Txt_Name)
		Txt_Name->SetText(PlayerName);
	if (Img_Portrait && PortraitTexture)
	{
		if (PortraitInstance)
			PortraitInstance->SetTextureParameterValue(TEXT("Portrait"), PortraitTexture);
		else
			Img_Portrait->SetBrushFromTexture(PortraitTexture);
	}
}

UDesertPartyMemberWidget::UDesertPartyMemberWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	bPartyRow = true;
	PlayerName = FText::FromString(TEXT("Party Member"));
}

UDesertHUDWidget::UDesertHUDWidget(const FObjectInitializer& InInitializer) : Super(InInitializer)
{
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> SandArt(
		TEXT("/Game/Asset/SandSovereign/VFX/M_SandScreen"));
	SandScreenAsset = SandArt.Object;
	for (const TCHAR* Name : {TEXT("Rabbit"), TEXT("Banana"), TEXT("Tree")})
	{
		ConstructorHelpers::FObjectFinder<UTexture2D> Portrait(
			*(FString(TEXT("/Game/Asset/UI/DesertHUD/Textures/T_Portrait_")) + Name));
		PartyPortraits.Add(Portrait.Object);
	}
}

TSharedRef<SWidget> UDesertHUDWidget::RebuildWidget()
{
	if (!WidgetTree->RootWidget)
	{
		UCanvasPanel* Canvas = WidgetTree->ConstructWidget<UCanvasPanel>();
		WidgetTree->RootWidget = Canvas;
		// Widget previews have no owning player; use this widget as the creation context.
		ChatWidget = CreateWidget<UMapChatWidget>(this, UMapChatWidget::StaticClass());
		if (ChatWidget)
		{
			if (UCanvasPanelSlot* ChatSlot = Canvas->AddChildToCanvas(ChatWidget))
			{
				ChatSlot->SetAnchors(FAnchors(0, 1));
				ChatSlot->SetAlignment(FVector2D(0, 1));
				ChatSlot->SetPosition(FVector2D(18, -122));
				ChatSlot->SetSize(FVector2D(440, 216));
				ChatSlot->SetZOrder(30);
			}
		}
		SandScreen = WidgetTree->ConstructWidget<UImage>();
		SandScreenMaterial = UMaterialInstanceDynamic::Create(SandScreenAsset, this);
		SandScreen->SetBrushFromMaterial(SandScreenMaterial);
		SandScreen->SetVisibility(ESlateVisibility::Collapsed);
		auto* SandSlot = Cast<UCanvasPanelSlot>(Canvas->AddChild(SandScreen));
		SandSlot->SetAnchors(FAnchors(0, 0, 1, 1));
		SandSlot->SetOffsets(FMargin(0));
		SandSlot->SetZOrder(-1);

		PlayerStatus = CreateWidget<UDesertStatusWidget>(this, StatusWidgetClass ? StatusWidgetClass.Get()
																				 : UDesertStatusWidget::StaticClass());
		DesertUI::Place(Canvas, PlayerStatus, {28, 24}, {560, 174});
		UCanvasPanel* Hotbar = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("Hotbar"));
		UCanvasPanelSlot* HotbarSlot = DesertUI::Place(Canvas, Hotbar, {0, -16}, {716, 100});
		HotbarSlot->SetAnchors(FAnchors(.5f, 1.f));
		HotbarSlot->SetAlignment({.5f, 1.f});
		DesertUI::Image(WidgetTree, Hotbar, TEXT("Img_HotbarFrame"), TEXT("T_HotbarFrame"), {0, 0}, {716, 100});
		const TCHAR* Examples[] = {TEXT("T_Icon_Sword"), TEXT("T_Icon_Fire"), TEXT("T_Icon_Ice"), TEXT("T_Icon_Heal"),
								   TEXT("T_Icon_Dash")};
		SkillSlots.Reset();
		for (int32 i = 0; i < 8; ++i)
		{
			UDesertSkillSlotWidget* SkillWidget = CreateWidget<UDesertSkillSlotWidget>(
				this, SkillSlotWidgetClass ? SkillSlotWidgetClass.Get() : UDesertSkillSlotWidget::StaticClass());
			SkillWidget->SlotNumber = i + 1;
			if (bShowExampleIcons && i < 5)
				SkillWidget->SetSkill(NAME_None, DesertUI::Texture(Examples[i]));
			DesertUI::Place(Hotbar, SkillWidget, {10.f + i * 87.f, 6}, {88, 88}, 1);
			SkillSlots.Add(SkillWidget);
		}
		BossPanel = WidgetTree->ConstructWidget<UCanvasPanel>();
		UCanvasPanelSlot* BossSlot = DesertUI::Place(Canvas, BossPanel, {0, 26}, {880, 128}, 12);
		BossSlot->SetAnchors(FAnchors(.5f, 0.f));
		BossSlot->SetAlignment(FVector2D(.5f, 0));
		auto* BossFrame = WidgetTree->ConstructWidget<UBorder>();
		BossFrame->SetBrushColor(FLinearColor(.48f, .27f, .065f, .95f));
		DesertUI::Place(BossPanel, BossFrame, {0, 0}, {880, 87});
		auto* BossBack = WidgetTree->ConstructWidget<UBorder>();
		BossBack->SetBrushColor(FLinearColor(.025f, .014f, .012f, .97f));
		DesertUI::Place(BossPanel, BossBack, {3, 3}, {874, 81});
		Txt_BossName =
			DesertUI::Text(WidgetTree, BossPanel, TEXT("Txt_BossName"), FText::GetEmpty(), 25, {12, 4}, {856, 34});
		Txt_BossName->SetJustification(ETextJustify::Center);
		Bar_BossHealth = WidgetTree->ConstructWidget<UProgressBar>();
		Bar_BossHealth->SetFillColorAndOpacity(FLinearColor(.7f, .018f, .012f));
		DesertUI::Place(BossPanel, Bar_BossHealth, {10, 41}, {860, 35}, 1);
		Txt_BossHealth =
			DesertUI::Text(WidgetTree, BossPanel, TEXT("Txt_BossHealth"), FText::GetEmpty(), 20, {10, 42}, {860, 32});
		Txt_BossHealth->SetJustification(ETextJustify::Center);
		Bar_BossCast = WidgetTree->ConstructWidget<UProgressBar>();
		Bar_BossCast->SetFillColorAndOpacity(FLinearColor(.95f, .44f, .035f));
		DesertUI::Place(BossPanel, Bar_BossCast, {80, 94}, {720, 28}, 1);
		Txt_BossCast =
			DesertUI::Text(WidgetTree, BossPanel, TEXT("Txt_BossCast"), FText::GetEmpty(), 18, {80, 93}, {720, 32});
		Txt_BossCast->SetJustification(ETextJustify::Center);
		BossPanel->SetVisibility(ESlateVisibility::Collapsed);
		Txt_CombatNotice =
			DesertUI::Text(WidgetTree, Canvas, TEXT("Txt_CombatNotice"), FText::GetEmpty(), 23, {0, 0}, {700, 48}, 20);
		Txt_CombatNotice->SetJustification(ETextJustify::Center);
		Txt_CombatNotice->SetColorAndOpacity(FSlateColor(FLinearColor(1.f, .45f, .3f)));
		UCanvasPanelSlot* NoticeSlot = Cast<UCanvasPanelSlot>(Txt_CombatNotice->Slot);
		NoticeSlot->SetAnchors(FAnchors(.5f, .23f));
		NoticeSlot->SetAlignment(FVector2D(.5f, .5f));
		Txt_CombatNotice->SetVisibility(ESlateVisibility::Collapsed);
		DeathPanel = WidgetTree->ConstructWidget<UCanvasPanel>();
		auto* DeathSlot = DesertUI::Place(Canvas, DeathPanel, {0, 0}, {500, 210}, 100);
		DeathSlot->SetAnchors(FAnchors(.5f, .5f));
		DeathSlot->SetAlignment(FVector2D(.5f, .5f));
		auto* DeathBack = WidgetTree->ConstructWidget<UBorder>();
		DeathBack->SetBrushColor(FLinearColor(.035f, .02f, .018f, .94f));
		DesertUI::Place(DeathPanel, DeathBack, {0, 0}, {500, 210});
		auto* DeathText = DesertUI::Text(WidgetTree, DeathPanel, TEXT("Txt_Death"),
										 FText::FromString(TEXT("사망하였습니다.")), 32, {20, 32}, {460, 55});
		DeathText->SetJustification(ETextJustify::Center);
		RespawnButton = WidgetTree->ConstructWidget<UButton>();
		RespawnButton->SetBackgroundColor(FLinearColor(.45f, .28f, .08f, 1.f));
		DesertUI::Place(DeathPanel, RespawnButton, {65, 120}, {370, 60}, 6);
		RespawnLabel = WidgetTree->ConstructWidget<UTextBlock>();
		RespawnLabel->SetText(FText::FromString(TEXT("마을에서 부활하기")));
		RespawnLabel->SetJustification(ETextJustify::Center);
		RespawnButton->AddChild(RespawnLabel);
		RespawnButton->OnClicked.AddUniqueDynamic(this, &UDesertHUDWidget::HandleTownRespawn);
		DeathPanel->SetVisibility(ESlateVisibility::Collapsed);
		SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	}
	return Super::RebuildWidget();
}

void UDesertHUDWidget::SetSkillSlot(int32 InSlotNumber, FName InSkillId, UTexture2D* InIcon)
{
	if (SkillSlots.IsValidIndex(InSlotNumber - 1))
		SkillSlots[InSlotNumber - 1]->SetSkill(InSkillId, InIcon);
}

TSharedRef<SWidget> UDesertPartyMemberWidget::RebuildWidget()
{
	auto Widget = Super::RebuildWidget();
	if (!Btn_Portrait)
	{
		auto* Canvas = Cast<UCanvasPanel>(WidgetTree->RootWidget);
		Btn_Portrait = WidgetTree->ConstructWidget<UButton>();
		auto Style = Btn_Portrait->GetStyle();
		FSlateBrush Clear;
		Clear.DrawAs = ESlateBrushDrawType::NoDrawType;
		Style.SetNormal(Clear);
		Style.SetHovered(Clear);
		Style.SetPressed(Clear);
		Btn_Portrait->SetStyle(Style);
		DesertUI::Place(Canvas, Btn_Portrait, {0, 0}, {106, 106}, 10);
		Btn_Portrait->OnClicked.AddDynamic(this, &UDesertPartyMemberWidget::HandlePortraitClicked);
	}
	SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	return Widget;
}

void UDesertPartyMemberWidget::HandlePortraitClicked()
{
	if (auto* Party = GetWorld()->GetSubsystem<US1PartySubsystem>())
		Party->ShowMemberMenu(MemberId);
}

void UDesertHUDWidget::SetPartyMembers(const TArray<FS1PartyMember>& InMembers)
{
	UCanvasPanel* Canvas = Cast<UCanvasPanel>(WidgetTree->RootWidget);
	if (!Canvas)
		return;
	const int32 Count = FMath::Min(3, InMembers.Num());
	while (PartyRows.Num() > Count)
	{
		PartyRows.Last()->RemoveFromParent();
		PartyRows.Pop();
	}
	while (PartyRows.Num() < Count)
	{
		auto* Row = CreateWidget<UDesertPartyMemberWidget>(this);
		DesertUI::Place(Canvas, Row, {28.f, 205.f + PartyRows.Num() * 115.f}, {340, 110});
		PartyRows.Add(Row);
	}
	const TCHAR* Portraits[] = {TEXT("T_Portrait_Apple"), TEXT("T_Portrait_Rabbit"), TEXT("T_Portrait_Banana"),
								TEXT("T_Portrait_Tree")};
	for (int32 i = 0; i < Count; ++i)
	{
		const FS1PartyMember& Member = InMembers[i];
		PartyRows[i]->MemberId = Member.Id;
		PartyRows[i]->SetIdentity(FText::FromString(Member.Name), 12,
								  DesertUI::Texture(Portraits[FMath::Clamp(Member.Skin, 0, 3)]));
		PartyRows[i]->SetVitals(Member.Health, Member.MaxHealth, Member.Mana, Member.MaxMana);
	}
}

void ADesertHUD::BeginPlay()
{
	Super::BeginPlay();
	APlayerController* Player = GetOwningPlayerController();
	if (!Player || !Player->IsLocalController() || IsRunningDedicatedServer())
		return;
	HUDWidget =
		CreateWidget<UDesertHUDWidget>(Player, HUDWidgetClass ? HUDWidgetClass.Get() : UDesertHUDWidget::StaticClass());
	if (HUDWidget)
		HUDWidget->AddToPlayerScreen(10);
	if (auto* GI = Cast<US1GameInstance>(GetGameInstance()); GI && !GI->IsLoggedIn())
	{
		if (HUDWidget)
			HUDWidget->SetVisibility(ESlateVisibility::Collapsed);
		auto* Login = CreateWidget<US1LoginWidget>(Player);
		Login->AddToPlayerScreen(1000);
		FInputModeUIOnly Mode;
		Mode.SetWidgetToFocus(Login->TakeWidget());
		Player->SetInputMode(Mode);
		Player->bShowMouseCursor = true;
	}
	Player->OnPossessedPawnChanged.AddUniqueDynamic(this, &ADesertHUD::HandlePawnChanged);
	HandlePawnChanged(nullptr, Player->GetPawn());
}

void ADesertHUD::HandlePawnChanged(APawn* InOldPawn, APawn* InNewPawn)
{
	if (ObservedHealth)
		ObservedHealth->OnHealthChanged.RemoveDynamic(this, &ADesertHUD::HandleHealthChanged);
	ObservedHealth = InNewPawn ? InNewPawn->FindComponentByClass<US1HealthComponent>() : nullptr;
	if (ObservedHealth)
	{
		ObservedHealth->OnHealthChanged.AddUniqueDynamic(this, &ADesertHUD::HandleHealthChanged);
		PreviousHealth = ObservedHealth->Health;
		HandleHealthChanged(ObservedHealth->Health, ObservedHealth->MaxHealth);
	}
}

void ADesertHUD::HandleHealthChanged(float InHealth, float InMaxHealth)
{
	if (HUDWidget && InHealth < PreviousHealth)
		HUDWidget->PlayDamagePulse((PreviousHealth - InHealth) / FMath::Max(1.f, InMaxHealth));
	PreviousHealth = InHealth;
	if (HUDWidget && HUDWidget->PlayerStatus)
	{
		HUDWidget->PlayerStatus->SetVitals(InHealth, InMaxHealth, HUDWidget->PlayerStatus->Mana,
										   HUDWidget->PlayerStatus->MaxMana);
	}
}

void ADesertHUD::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (APlayerController* Player = GetOwningPlayerController())
		Player->OnPossessedPawnChanged.RemoveDynamic(this, &ADesertHUD::HandlePawnChanged);
	if (ObservedHealth)
		ObservedHealth->OnHealthChanged.RemoveDynamic(this, &ADesertHUD::HandleHealthChanged);
	ObservedHealth = nullptr;
	if (HUDWidget)
		HUDWidget->RemoveFromParent();
	HUDWidget = nullptr;
	Super::EndPlay(EndPlayReason);
}

void UDesertHUDWidget::ShowCombatNotice(const FText& InMessage)
{
	if (!Txt_CombatNotice)
		return;
	Txt_CombatNotice->SetText(InMessage);
	Txt_CombatNotice->SetRenderOpacity(1.f);
	Txt_CombatNotice->SetVisibility(ESlateVisibility::HitTestInvisible);
	NoticeRemaining = 1.6f;
}

void UDesertHUDWidget::PlayDamagePulse(float InDamageFraction)
{
	const float Strength =
		FMath::GetMappedRangeValueClamped(FVector2D(.01f, .2f), FVector2D(.55f, 1.f), InDamageFraction);
	DamagePulseStrength = FMath::Max(Strength, DamagePulseStrength * DamagePulseRemaining / .7f);
	DamagePulseRemaining = .7f;
	if (DamageShakeCooldown <= 0.f)
	{
		if (APlayerController* Player = GetOwningPlayer();
			Player && Player->IsLocalController() && Player->PlayerCameraManager)
		{
			Player->PlayerCameraManager->StartCameraShake(UPlayerHitShake::StaticClass(), Strength);
			DamageShakeCooldown = .18f;
		}
	}
	InvalidateLayoutAndVolatility();
}

void UDesertHUDWidget::PlaySandBlindness(float InStrength)
{
	SandRemaining = 3.2f;
	SandStrength = FMath::Max(SandStrength, FMath::Clamp(InStrength, 0.f, 1.f));
	ShowCombatNotice(NSLOCTEXT("Sovereign", "SandInEyes", "모래가 시야를 가립니다! 폭풍 밖으로 이동하세요"));
}

void UDesertHUDWidget::HandleTownRespawn()
{
	if (auto* Pve = GetWorld()->GetSubsystem<US1PveSubsystem>(); Pve && Pve->RequestTownRespawn())
	{
		RespawnRetryTime = 3.f;
		RespawnButton->SetIsEnabled(false);
		RespawnLabel->SetText(FText::FromString(TEXT("부활 중...")));
	}
}

void UDesertHUDWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	DamageShakeCooldown = FMath::Max(0.f, DamageShakeCooldown - InDeltaTime);
	const APawn* SandViewer = GetOwningPlayerPawn();
	const auto* SandHealth = SandViewer ? SandViewer->FindComponentByClass<US1HealthComponent>() : nullptr;
	const bool Dead = SandHealth && !SandHealth->IsAlive();
	if (DeathPanel && ShowingDeath != Dead)
	{
		ShowingDeath = Dead;
		RespawnRetryTime = 0.f;
		DeathPanel->SetVisibility(Dead ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
		RespawnButton->SetIsEnabled(true);
		RespawnLabel->SetText(FText::FromString(TEXT("마을에서 부활하기")));
		if (auto* PC = GetOwningPlayer())
		{
			PC->bShowMouseCursor = true;
			if (Dead)
			{
				FInputModeUIOnly Mode;
				Mode.SetWidgetToFocus(RespawnButton->TakeWidget());
				PC->SetInputMode(Mode);
			}
			else
			{
				FInputModeGameAndUI Mode;
				Mode.SetHideCursorDuringCapture(false);
				PC->SetInputMode(Mode);
			}
		}
	}
	if (Dead && RespawnRetryTime > 0.f)
	{
		RespawnRetryTime = FMath::Max(0.f, RespawnRetryTime - InDeltaTime);
		if (RespawnRetryTime == 0.f)
		{
			RespawnButton->SetIsEnabled(true);
			RespawnLabel->SetText(FText::FromString(TEXT("마을에서 부활하기")));
		}
	}
	if (!SandViewer || (SandHealth && !SandHealth->IsAlive()) || SandViewer->ActorHasTag(TEXT("TempleLightTravel")))
		SandRemaining = 0.f;
	SandRemaining = FMath::Max(0.f, SandRemaining - InDeltaTime);
	const float SandTarget = SandStrength * FMath::Clamp(SandRemaining / 2.1f, 0.f, 1.f);
	SandOpacity = FMath::FInterpTo(SandOpacity, SandTarget, InDeltaTime, SandTarget > SandOpacity ? 9.f : 3.f);
	if (SandScreen && SandScreenMaterial)
	{
		SandScreen->SetVisibility(SandOpacity > .005f ? ESlateVisibility::HitTestInvisible
													  : ESlateVisibility::Collapsed);
		SandScreenMaterial->SetScalarParameterValue(TEXT("Strength"), SandOpacity);
	}
	if (SandRemaining <= 0.f)
		SandStrength = 0.f;

	BossRefreshTime -= InDeltaTime;
	if (BossRefreshTime <= 0.f)
	{
		BossRefreshTime = .15f;
		UpdateBossStatus();
	}
	if (NoticeRemaining > 0.f)
	{
		NoticeRemaining = FMath::Max(0.f, NoticeRemaining - InDeltaTime);
		if (Txt_CombatNotice)
		{
			Txt_CombatNotice->SetRenderOpacity(FMath::Clamp(NoticeRemaining / .35f, 0.f, 1.f));
			if (NoticeRemaining <= 0.f)
				Txt_CombatNotice->SetVisibility(ESlateVisibility::Collapsed);
		}
	}
	if (DamagePulseRemaining > 0.f)
	{
		DamagePulseRemaining = FMath::Max(0.f, DamagePulseRemaining - InDeltaTime);
		InvalidateLayoutAndVolatility();
	}
}

int32 UDesertHUDWidget::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry,
									const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
									int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const int32 LastLayer = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId,
											   InWidgetStyle, bParentEnabled);
	if (DamagePulseRemaining <= 0.f)
		return LastLayer;
	const FVector2D Size = AllottedGeometry.GetLocalSize();
	const float Age = .7f - DamagePulseRemaining;
	const float Impact = FMath::Clamp(1.f - Age / .28f, 0.f, 1.f);
	const float Echo = .38f * FMath::Max(0.f, 1.f - FMath::Abs(Age - .29f) / .17f);
	const float Pulse = DamagePulseStrength * FMath::Clamp(Impact + Echo, 0.f, 1.f);
	const FSlateBrush* Brush = FCoreStyle::Get().GetBrush(TEXT("WhiteBrush"));
	// One translucent layer avoids seams and overlapping strips at the corners.
	FSlateDrawElement::MakeBox(OutDrawElements, LastLayer + 1,
							   AllottedGeometry.ToPaintGeometry(FVector2f(Size), FSlateLayoutTransform()), Brush,
							   ESlateDrawEffect::None, FLinearColor(.65f, .005f, .005f, .24f * Pulse));
	return LastLayer + 1;
}

void UDesertHUDWidget::UpdateBossStatus()
{
	if (!BossPanel)
		return;
	APawn* Player = GetOwningPlayerPawn();
	if (!Player)
	{
		BossPanel->SetVisibility(ESlateVisibility::Collapsed);
		return;
	}
	ADesertBossEncounter* Chosen = nullptr;
	float Nearest = FLT_MAX;
	for (TActorIterator<ADesertBossEncounter> It(GetWorld()); It; ++It)
	{
		const float Distance = FVector::DistSquared2D(It->GetActorLocation(), Player->GetActorLocation());
		const float Radius = It->ZoneRadius + (DisplayedEncounter.Get() == *It ? 300.f : 0.f);
		if (Distance <= FMath::Square(Radius) && Distance < Nearest)
		{
			Chosen = *It;
			Nearest = Distance;
		}
	}
	DisplayedEncounter = Chosen;
	if (!Chosen)
	{
		BossPanel->SetVisibility(ESlateVisibility::Collapsed);
		return;
	}
	BossPanel->SetVisibility(ESlateVisibility::HitTestInvisible);
	ADesertBoss* Boss = Chosen->Boss;
	if (!IsValid(Boss))
	{
		Txt_BossName->SetText(NSLOCTEXT("DesertBoss", "Defeated", "보스 처치 완료"));
		Bar_BossHealth->SetPercent(0);
		Txt_BossHealth->SetText(
			FText::FromString(FString::Printf(TEXT("재등장까지 %d초"), FMath::CeilToInt(Chosen->RespawnRemaining))));
		Bar_BossCast->SetVisibility(ESlateVisibility::Collapsed);
		Txt_BossCast->SetText(FText::GetEmpty());
		return;
	}
	const US1HealthComponent* Health = Boss->FindComponentByClass<US1HealthComponent>();
	const float Ratio = Health ? Health->Health / FMath::Max(1.f, Health->MaxHealth) : 0.f;
	const FString Rank = Boss->WorldBoss ? TEXT("월드보스") : TEXT("정예 보스");
	Txt_BossName->SetText(FText::FromString(Rank + TEXT("  ·  ") + Boss->BossName.ToString() +
											(Boss->Enraged ? TEXT("  [격노]") : TEXT(""))));
	Bar_BossHealth->SetPercent(Ratio);
	Txt_BossHealth->SetText(FText::FromString(FString::Printf(
		TEXT("%s / %s    %.1f%%"), *FText::AsNumber(Health ? FMath::CeilToInt(Health->Health) : 0).ToString(),
		*FText::AsNumber(Health ? FMath::CeilToInt(Health->MaxHealth) : 0).ToString(), Ratio * 100.f)));
	const bool Casting = Boss->CastRemaining > 0.f;
	Bar_BossCast->SetVisibility(Casting ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	Bar_BossCast->SetPercent(Casting ? 1.f - Boss->CastRemaining / FMath::Max(.01f, Boss->CastDuration) : 0.f);
	Txt_BossCast->SetText(Casting ? Boss->CastName : FText::GetEmpty());
}
