#include "Game/UI/SkillCastWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/ProgressBar.h"
#include "Components/TextBlock.h"

TSharedRef<SWidget> USkillCastWidget::RebuildWidget()
{
	if (!WidgetTree->RootWidget)
	{
		auto* Root = WidgetTree->ConstructWidget<UCanvasPanel>();
		WidgetTree->RootWidget = Root;
		Bar_Cast = WidgetTree->ConstructWidget<UProgressBar>();
		Bar_Cast->SetFillColorAndOpacity(FLinearColor(1.f, .6f, .07f));
		auto* BarSlot = Root->AddChildToCanvas(Bar_Cast);
		BarSlot->SetPosition(FVector2D(0, 26));
		BarSlot->SetSize(FVector2D(230, 18));
		Txt_Cast = WidgetTree->ConstructWidget<UTextBlock>();
		FSlateFontInfo Font = Txt_Cast->GetFont();
		Font.Size = 16;
		Font.OutlineSettings.OutlineSize = 2;
		Txt_Cast->SetFont(Font);
		Txt_Cast->SetJustification(ETextJustify::Center);
		auto* TextSlot = Root->AddChildToCanvas(Txt_Cast);
		TextSlot->SetSize(FVector2D(230, 26));
		SetVisibility(ESlateVisibility::HitTestInvisible);
	}
	return Super::RebuildWidget();
}

void USkillCastWidget::Refresh(float InProgress, int32 InSlot, float InRemaining, const FString& InName)
{
	if (Bar_Cast)
		Bar_Cast->SetPercent(InProgress);
	if (Txt_Cast)
		Txt_Cast->SetText(FText::FromString(FString::Printf(
			TEXT("%s  %.1f초"), InName.IsEmpty() ? (InSlot == 7 ? TEXT("태양 폭발") : TEXT("메테오")) : *InName,
			InRemaining)));
}
