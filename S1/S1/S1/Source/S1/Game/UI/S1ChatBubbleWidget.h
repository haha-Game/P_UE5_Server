#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "S1ChatBubbleWidget.generated.h"

UCLASS()

class S1_API US1ChatBubbleWidget : public UUserWidget
{
	GENERATED_BODY()
public:
	void SetMessage(const FString& InMessage);

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;

private:
	UPROPERTY() TObjectPtr<class UTextBlock> MessageText;
	FString Message;
};
