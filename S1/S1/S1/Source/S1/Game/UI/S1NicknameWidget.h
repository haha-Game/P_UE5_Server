#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "S1NicknameWidget.generated.h"
UCLASS()

class S1_API US1NicknameWidget : public UUserWidget
{
	GENERATED_BODY()
public:
	void SetNickname(const FString& InNickname);

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	UPROPERTY(Transient) TObjectPtr<class UTextBlock> Txt_Name;
	FString DisplayName;
};
