#include "Game/UI/S1NicknameWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Components/TextBlock.h"

TSharedRef<SWidget> US1NicknameWidget::RebuildWidget()
{
	Txt_Name = WidgetTree->ConstructWidget<UTextBlock>();
	WidgetTree->RootWidget = Txt_Name;
	auto Font = Txt_Name->GetFont();
	Font.Size = 17;
	Font.OutlineSettings.OutlineSize = 2;
	Font.OutlineSettings.OutlineColor = FLinearColor::Black;
	Txt_Name->SetFont(Font);
	Txt_Name->SetColorAndOpacity(FLinearColor(1, .9f, .55f, 1));
	Txt_Name->SetJustification(ETextJustify::Center);
	Txt_Name->SetText(FText::FromString(DisplayName));
	return Super::RebuildWidget();
}

void US1NicknameWidget::SetNickname(const FString& InNickname)
{
	if (DisplayName == InNickname)
		return;
	DisplayName = InNickname;
	if (Txt_Name)
		Txt_Name->SetText(FText::FromString(DisplayName));
}
