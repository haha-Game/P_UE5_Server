#include "Game/UI/S1ChatBubbleWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Brushes/SlateRoundedBoxBrush.h"

TSharedRef<SWidget> US1ChatBubbleWidget::RebuildWidget()
{
	if (!WidgetTree->RootWidget)
	{
		auto* Root = WidgetTree->ConstructWidget<UVerticalBox>();
		WidgetTree->RootWidget = Root;
		auto* Body = WidgetTree->ConstructWidget<UBorder>();
		Body->SetBrush(FSlateRoundedBoxBrush(FLinearColor(.98f, .96f, .88f, .98f), 12.f));
		Body->SetPadding(FMargin(14.f, 9.f));
		Root->AddChildToVerticalBox(Body);
		MessageText = WidgetTree->ConstructWidget<UTextBlock>();
		auto Font = MessageText->GetFont();
		Font.Size = 14;
		MessageText->SetFont(Font);
		MessageText->SetColorAndOpacity(FSlateColor(FLinearColor(.055f, .045f, .025f)));
		MessageText->SetWrapTextAt(250.f);
		MessageText->SetJustification(ETextJustify::Center);
		MessageText->SetText(FText::FromString(Message));
		Body->AddChild(MessageText);
		auto* Tail = WidgetTree->ConstructWidget<UTextBlock>();
		Tail->SetText(FText::FromString(TEXT("▼")));
		Font.Size = 13;
		Tail->SetFont(Font);
		Tail->SetColorAndOpacity(FSlateColor(FLinearColor(.98f, .96f, .88f, .98f)));
		Root->AddChildToVerticalBox(Tail)->SetHorizontalAlignment(HAlign_Center);
		SetVisibility(ESlateVisibility::HitTestInvisible);
	}
	return Super::RebuildWidget();
}

void US1ChatBubbleWidget::SetMessage(const FString& InMessage)
{
	Message = InMessage.Left(200);
	if (MessageText)
		MessageText->SetText(FText::FromString(Message));
}
