#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "S1PartyMenu.generated.h"
class UTextBlock;
class UButton;
class UCanvasPanel;

UCLASS()

class S1_API US1PartyMenu : public UUserWidget
{
	GENERATED_BODY()
public:
	void Show(int64 InTarget, const FString& InName, bool InIncoming, FVector2D InPosition, bool InKick = false);

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;

private:
	UFUNCTION() void Confirm();
	UFUNCTION() void Cancel();
	UPROPERTY() TObjectPtr<UTextBlock> Title;
	UPROPERTY() TObjectPtr<UTextBlock> ButtonText;
	UPROPERTY() TObjectPtr<UCanvasPanel> Panel;
	int64 TargetId = 0;
	bool Incoming = false;
	bool Kicking = false;
};
