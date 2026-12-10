#include "Game/Party/S1PartyMenu.h"
#include "Game/Party/S1PartySubsystem.h"
#include "Blueprint/WidgetTree.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"

TSharedRef<SWidget> US1PartyMenu::RebuildWidget()
{
	if (!WidgetTree->RootWidget)
	{
		auto* Root = WidgetTree->ConstructWidget<UCanvasPanel>();
		WidgetTree->RootWidget = Root;
		Panel = WidgetTree->ConstructWidget<UCanvasPanel>();
		auto* PanelSlot = Root->AddChildToCanvas(Panel);
		PanelSlot->SetSize(FVector2D(230, 150));
		auto Place = [this](UWidget* Widget, FVector2D Position, FVector2D Size)
		{
			auto* Slot = Panel->AddChildToCanvas(Widget);
			Slot->SetPosition(Position);
			Slot->SetSize(Size);
		};
		auto* Background = WidgetTree->ConstructWidget<UBorder>();
		Background->SetBrushColor(FLinearColor(.045f, .026f, .015f, .97f));
		Place(Background, {0, 0}, {230, 150});
		Title = WidgetTree->ConstructWidget<UTextBlock>();
		Place(Title, {14, 10}, {205, 32});
		auto* Accept = WidgetTree->ConstructWidget<UButton>();
		Accept->SetBackgroundColor(FLinearColor(.5f, .29f, .08f));
		Place(Accept, {12, 48}, {206, 40});
		ButtonText = WidgetTree->ConstructWidget<UTextBlock>();
		Accept->AddChild(ButtonText);
		Accept->OnClicked.AddDynamic(this, &US1PartyMenu::Confirm);
		auto* Decline = WidgetTree->ConstructWidget<UButton>();
		Place(Decline, {12, 96}, {206, 36});
		auto* Label = WidgetTree->ConstructWidget<UTextBlock>();
		Label->SetText(FText::FromString(TEXT("닫기")));
		Decline->AddChild(Label);
		Decline->OnClicked.AddDynamic(this, &US1PartyMenu::Cancel);
		SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	}
	return Super::RebuildWidget();
}

void US1PartyMenu::Show(int64 InTarget, const FString& InName, bool InIncoming, FVector2D InPosition, bool InKick)
{
	TargetId = InTarget;
	Incoming = InIncoming;
	Kicking = InKick;
	TakeWidget();
	Title->SetText(FText::FromString(InName));
	ButtonText->SetText(FText::FromString(InKick	   ? TEXT("강퇴하기")
										  : InIncoming ? TEXT("파티 수락")
													   : TEXT("파티 신청")));
	const float Scale = UWidgetLayoutLibrary::GetViewportScale(this);
	const FVector2D Size = UWidgetLayoutLibrary::GetViewportSize(this) / FMath::Max(.1f, Scale);
	const FVector2D Position = InPosition / FMath::Max(.1f, Scale);
	Cast<UCanvasPanelSlot>(Panel->Slot)
		->SetPosition(FVector2D(FMath::Clamp(Position.X, 0.f, FMath::Max(0.f, Size.X - 240)),
								FMath::Clamp(Position.Y, 0.f, FMath::Max(0.f, Size.Y - 160))));
	SetVisibility(ESlateVisibility::SelfHitTestInvisible);
}

void US1PartyMenu::Confirm()
{
	if (US1PartySubsystem* Party = GetWorld()->GetSubsystem<US1PartySubsystem>())
	{
		Party->SendAction(Kicking ? 12 : Incoming ? 6 : 1, TargetId);
		Party->CloseMenu();
	}
}

void US1PartyMenu::Cancel()
{
	if (US1PartySubsystem* Party = GetWorld()->GetSubsystem<US1PartySubsystem>())
	{
		if (Incoming)
			Party->SendAction(7);
		Party->CloseMenu();
	}
}
