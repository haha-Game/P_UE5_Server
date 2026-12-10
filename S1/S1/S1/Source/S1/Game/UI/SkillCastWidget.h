#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "SkillCastWidget.generated.h"

UCLASS()

class S1_API USkillCastWidget : public UUserWidget
{
	GENERATED_BODY()
public:
	void Refresh(float InProgress, int32 InSlot, float InRemaining, const FString& InName = FString());

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;

private:
	UPROPERTY() TObjectPtr<class UProgressBar> Bar_Cast;
	UPROPERTY() TObjectPtr<class UTextBlock> Txt_Cast;
};
