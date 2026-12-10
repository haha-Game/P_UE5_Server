#include "Game/UI/MapChatWidget.h"
#include "S1GameInstance.h"
#include "Game/S1MyPlayer.h"
#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Border.h"
#include "Components/TextBlock.h"
#include "Components/EditableTextBox.h"
#include "Components/ScrollBox.h"
#include "Components/Button.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Brushes/SlateColorBrush.h"
#include "Blueprint/WidgetBlueprintLibrary.h"

TSharedRef<SWidget> UMapChatWidget::RebuildWidget()
{
	if (!WidgetTree->RootWidget)
	{
		auto* Canvas = WidgetTree->ConstructWidget<UCanvasPanel>();
		WidgetTree->RootWidget = Canvas;
		auto Place = [&](UWidget* Widget, FVector2D Position, FVector2D Size)
		{
			auto* Slot = Canvas->AddChildToCanvas(Widget);
			Slot->SetPosition(Position);
			Slot->SetSize(Size);
		};
		auto* Frame = WidgetTree->ConstructWidget<UBorder>();
		Frame->SetBrushColor(FLinearColor(.38, .23, .08, .9));
		Place(Frame, {0, 0}, {440, 216});
		Frame->SetVisibility(ESlateVisibility::HitTestInvisible);
		auto* Back = WidgetTree->ConstructWidget<UBorder>();
		Back->SetBrushColor(FLinearColor(.025, .02, .015, .82));
		Place(Back, {2, 2}, {436, 212});
		Back->SetVisibility(ESlateVisibility::HitTestInvisible);
		Title = WidgetTree->ConstructWidget<UTextBlock>();
		Title->SetText(FText::FromString(TEXT("지역 채팅 · 연결 중")));
		auto Font = Title->GetFont();
		Font.Size = 15;
		Title->SetFont(Font);
		Title->SetColorAndOpacity(FSlateColor(FLinearColor(1, .78, .4)));
		Place(Title, {12, 7}, {416, 24});
		Title->SetVisibility(ESlateVisibility::HitTestInvisible);
		Scroll = WidgetTree->ConstructWidget<UScrollBox>();
		Place(Scroll, {10, 35}, {420, 132});
		History = WidgetTree->ConstructWidget<UTextBlock>();
		Font.Size = 14;
		History->SetFont(Font);
		History->SetWrapTextAt(400.f);
		History->SetColorAndOpacity(FSlateColor(FLinearColor(.95, .94, .89)));
		Scroll->AddChild(History);
		Input = WidgetTree->ConstructWidget<UEditableTextBox>(UEditableTextBox::StaticClass(), TEXT("ChatInput"));
		FEditableTextBoxStyle InputStyle = Input->GetWidgetStyle();
		Font.Size = 15;
		InputStyle.SetFont(Font);
		InputStyle.SetForegroundColor(FSlateColor(FLinearColor(.96f, .92f, .8f)));
		InputStyle.SetBackgroundImageNormal(FSlateColorBrush(FLinearColor(.055f, .04f, .025f)));
		InputStyle.SetBackgroundImageHovered(FSlateColorBrush(FLinearColor(.10f, .075f, .04f)));
		InputStyle.SetBackgroundImageFocused(FSlateColorBrush(FLinearColor(.12f, .09f, .05f)));
		Input->SetWidgetStyle(InputStyle);
		Input->SetHintText(FText::FromString(TEXT("Enter로 채팅 · 최대 200자")));
		Input->SetClearKeyboardFocusOnCommit(false);
		Input->OnTextCommitted.AddDynamic(this, &UMapChatWidget::Submit);
		Input->OnTextChanged.AddDynamic(this, &UMapChatWidget::TextChanged);
		Place(Input, {10, 175}, {350, 31});
		auto* Send = WidgetTree->ConstructWidget<UButton>();
		Place(Send, {365, 175}, {65, 31});
		auto* Label = WidgetTree->ConstructWidget<UTextBlock>();
		Label->SetText(FText::FromString(TEXT("전송")));
		Label->SetFont(Font);
		Send->AddChild(Label);
		Send->OnClicked.AddDynamic(this, &UMapChatWidget::SendClicked);
		SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	}
	return Super::RebuildWidget();
}

void UMapChatWidget::BeginChat()
{
	auto* GI = GetGameInstance<US1GameInstance>();
	auto* PC = GetOwningPlayer();
	if (!Input || !PC || !GI || !GI->IsLoggedIn())
		return;
	ScrollFrames = 3;
	if (!Editing)
	{
		Editing = true;
		PC->SetIgnoreMoveInput(true);
		PC->SetIgnoreLookInput(true);
		if (auto* Player = Cast<AS1MyPlayer>(PC->GetPawn()))
			Player->PrepareChatInput();
	}
	FInputModeUIOnly Mode;
	Mode.SetWidgetToFocus(Input->TakeWidget());
	Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	PC->SetInputMode(Mode);
	PC->bShowMouseCursor = true;
	Input->SetKeyboardFocus();
}

void UMapChatWidget::EndChat()
{
	if (!Editing)
		return;
	Editing = false;
	if (auto* PC = GetOwningPlayer())
	{
		PC->SetIgnoreMoveInput(false);
		PC->SetIgnoreLookInput(false);
		FInputModeGameAndUI Mode;
		Mode.SetHideCursorDuringCapture(false);
		Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		PC->SetInputMode(Mode);
		PC->bShowMouseCursor = true;
		UWidgetBlueprintLibrary::SetFocusToGameViewport();
	}
}

void UMapChatWidget::Submit(const FText& InText, ETextCommit::Type InMethod)
{
	if (InMethod == ETextCommit::OnEnter)
		SendClicked();
}

void UMapChatWidget::SendClicked()
{
	if (!Input)
		return;
	auto* GI = GetGameInstance<US1GameInstance>();
	const double Now = GetWorld()->GetTimeSeconds();
	const FString Message = Input->GetText().ToString().TrimStartAndEnd();
	if (Message.IsEmpty())
	{
		EndChat();
		return;
	}
	if (GI && Now - LastSent >= .5 && GI->SendChat(Message))
	{
		LastSent = Now;
		ScrollFrames = 3;
		Input->SetText(FText::GetEmpty());
		EndChat();
	}
}

void UMapChatWidget::TextChanged(const FText& InText)
{
	if (InText.ToString().Len() > 200)
		Input->SetText(FText::FromString(InText.ToString().Left(200)));
}

FReply UMapChatWidget::NativeOnPreviewKeyDown(const FGeometry& InGeometry, const FKeyEvent& InEvent)
{
	if (InEvent.GetKey() == EKeys::Escape)
	{
		if (Input)
			Input->SetText(FText::GetEmpty());
		EndChat();
		return FReply::Handled();
	}
	return Super::NativeOnPreviewKeyDown(InGeometry, InEvent);
}

void UMapChatWidget::NativeTick(const FGeometry& InGeometry, float InDeltaTime)
{
	Super::NativeTick(InGeometry, InDeltaTime);
	if (Input && Input->HasKeyboardFocus() && !Editing)
		BeginChat();
	if (auto* GI = GetGameInstance<US1GameInstance>(); GI && Revision != GI->ChatRevision && Title && History)
	{
		if (DisplayedRoom != GI->ChatRoomId)
		{
			DisplayedRoom = GI->ChatRoomId;
			if (Input)
				Input->SetText(FText::GetEmpty());
		}
		Revision = GI->ChatRevision;
		Title->SetText(FText::FromString(TEXT("지역 채팅 · ") + GI->ChatRoomName));
		History->SetText(FText::FromString(FString::Join(GI->ChatMessages, TEXT("\n"))));
		ScrollFrames = 3;
	}
	if (ScrollFrames > 0 && Scroll)
	{
		ForceLayoutPrepass();
		Scroll->ScrollToEnd();
		--ScrollFrames;
	}
}

void UMapChatWidget::NativeDestruct()
{
	EndChat();
	Super::NativeDestruct();
}
