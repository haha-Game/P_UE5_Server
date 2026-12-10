#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Types/SlateEnums.h"
#include "MapChatWidget.generated.h"
class UEditableTextBox;
class UTextBlock;
class UScrollBox;
UCLASS()

class S1_API UMapChatWidget : public UUserWidget
{
	GENERATED_BODY()
public:
	void BeginChat();
	void EndChat();

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeTick(const FGeometry& InGeometry, float InDeltaTime) override;
	virtual FReply NativeOnPreviewKeyDown(const FGeometry& InGeometry, const FKeyEvent& InEvent) override;
	virtual void NativeDestruct() override;

private:
	UFUNCTION() void Submit(const FText& InText, ETextCommit::Type InMethod);
	UFUNCTION() void SendClicked();
	UFUNCTION() void TextChanged(const FText& InText);
	UPROPERTY() TObjectPtr<UEditableTextBox> Input;
	UPROPERTY() TObjectPtr<UTextBlock> Title;
	UPROPERTY() TObjectPtr<UTextBlock> History;
	UPROPERTY() TObjectPtr<UScrollBox> Scroll;
	int32 ScrollFrames = 0;
	bool Editing = false;
	uint64 Revision = MAX_uint64;
	uint32 DisplayedRoom = 0;
	double LastSent = -1;
};
