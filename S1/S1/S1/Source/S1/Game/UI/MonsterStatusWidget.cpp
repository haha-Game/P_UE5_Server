#include "Game/UI/MonsterStatusWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/ProgressBar.h"
#include "Components/TextBlock.h"
#include "Components/Border.h"

TSharedRef<SWidget> UMonsterStatusWidget::RebuildWidget()
{
	if (!WidgetTree->RootWidget)
	{
		Canvas = WidgetTree->ConstructWidget<UCanvasPanel>();
		WidgetTree->RootWidget = Canvas;
		UBorder* Frame = WidgetTree->ConstructWidget<UBorder>();
		Frame->SetBrushColor(FLinearColor(.32f, .20f, .07f, 1));
		UCanvasPanelSlot* FrameSlot = Canvas->AddChildToCanvas(Frame);
		FrameSlot->SetPosition(FVector2D(30, 42));
		FrameSlot->SetSize(FVector2D(140, 22));
		HealthBar = WidgetTree->ConstructWidget<UProgressBar>();
		HealthBar->SetFillColorAndOpacity(FLinearColor(.85f, .055f, .035f, 1));
		UCanvasPanelSlot* BarSlot = Canvas->AddChildToCanvas(HealthBar);
		BarSlot->SetPosition(FVector2D(32, 44));
		BarSlot->SetSize(FVector2D(136, 18));
		HealthText = WidgetTree->ConstructWidget<UTextBlock>();
		FSlateFontInfo Font = HealthText->GetFont();
		Font.Size = 12;
		Font.TypefaceFontName = TEXT("Bold");
		Font.OutlineSettings.OutlineSize = 1;
		HealthText->SetFont(Font);
		HealthText->SetJustification(ETextJustify::Center);
		UCanvasPanelSlot* TextSlot = Canvas->AddChildToCanvas(HealthText);
		TextSlot->SetPosition(FVector2D(30, 42));
		TextSlot->SetSize(FVector2D(140, 22));
		SetVisibility(ESlateVisibility::HitTestInvisible);
	}
	SetHealth(Health, MaxHealth);
	return Super::RebuildWidget();
}

void UMonsterStatusWidget::SetHealth(float InHealth, float InMaxHealth)
{
	Health = InHealth;
	MaxHealth = FMath::Max(1.f, InMaxHealth);
	if (HealthBar)
		HealthBar->SetPercent(FMath::Clamp(Health / MaxHealth, 0.f, 1.f));
	if (HealthText)
		HealthText->SetText(
			FText::FromString(FString::Printf(TEXT("%d / %d"), FMath::CeilToInt(Health), FMath::CeilToInt(MaxHealth))));
}

void UMonsterStatusWidget::ShowDamage(float InDamage)
{
	if (!Canvas || InDamage <= 0)
		return;
	// Bound the number of concurrent labels during rapid hits.
	if (DamageTexts.Num() >= 8)
	{
		DamageTexts[0]->RemoveFromParent();
		DamageTexts.RemoveAt(0);
		DamageAges.RemoveAt(0);
	}
	UTextBlock* Text = WidgetTree->ConstructWidget<UTextBlock>();
	FSlateFontInfo Font = Text->GetFont();
	Font.Size = 24;
	Font.TypefaceFontName = TEXT("Bold");
	Font.OutlineSettings.OutlineSize = 2;
	Font.OutlineSettings.OutlineColor = FLinearColor(.04f, .015f, .005f, 1);
	Text->SetFont(Font);
	Text->SetColorAndOpacity(FSlateColor(FLinearColor(1, .72f, .12f, 1)));
	Text->SetText(FText::FromString(FString::Printf(TEXT("-%d"), FMath::CeilToInt(InDamage))));
	UCanvasPanelSlot* DamageSlot = Canvas->AddChildToCanvas(Text);
	DamageSlot->SetPosition(FVector2D(155 + (DamageSerial++ % 3) * 12, 115));
	DamageSlot->SetSize(FVector2D(100, 40));
	DamageSlot->SetZOrder(5);
	DamageTexts.Add(Text);
	DamageAges.Add(0.f);
}

void UMonsterStatusWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	for (int32 i = DamageTexts.Num() - 1; i >= 0; --i)
	{
		DamageAges[i] += InDeltaTime;
		if (DamageAges[i] >= 1.f)
		{
			DamageTexts[i]->RemoveFromParent();
			DamageTexts.RemoveAt(i);
			DamageAges.RemoveAt(i);
			continue;
		}
		DamageTexts[i]->SetRenderTranslation(FVector2D(0, -55.f * DamageAges[i]));
		DamageTexts[i]->SetRenderOpacity(1.f - FMath::Clamp((DamageAges[i] - .5f) * 2.f, 0.f, 1.f));
	}
}

void UMonsterStatusWidget::ClearDamage()
{
	for (UTextBlock* Text : DamageTexts)
		if (Text)
			Text->RemoveFromParent();
	DamageTexts.Reset();
	DamageAges.Reset();
}
