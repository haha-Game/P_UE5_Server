#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "MonsterStatusWidget.generated.h"

class UCanvasPanel;
class UProgressBar;
class UTextBlock;

UCLASS()

class S1_API UMonsterStatusWidget : public UUserWidget
{
	GENERATED_BODY()
public:
	void SetHealth(float InHealth, float InMaxHealth);
	void ShowDamage(float InDamage);
	void ClearDamage();

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

private:
	UPROPERTY(Transient) TObjectPtr<UCanvasPanel> Canvas;
	UPROPERTY(Transient) TObjectPtr<UProgressBar> HealthBar;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> HealthText;
	UPROPERTY(Transient) TArray<TObjectPtr<UTextBlock>> DamageTexts;
	TArray<float> DamageAges;
	float Health = 200.f;
	float MaxHealth = 200.f;
	int32 DamageSerial = 0;
};
