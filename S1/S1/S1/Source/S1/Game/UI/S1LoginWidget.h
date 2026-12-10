#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "S1LoginWidget.generated.h"
UCLASS()

class S1_API US1LoginWidget : public UUserWidget
{
	GENERATED_BODY()
public:
	US1LoginWidget(const FObjectInitializer& InInitializer);

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeTick(const FGeometry& InGeometry, float InDeltaTime) override;
	virtual void NativeDestruct() override;
	UFUNCTION() void HandleLogin();
	UFUNCTION() void HandleCommitted(const FText& InText, ETextCommit::Type InMethod);
	UFUNCTION() void SelectMage();
	UFUNCTION() void SelectWarrior();
	UFUNCTION() void SelectArcher();
	UFUNCTION() void SelectRogue();
	UFUNCTION() void HandleEnter();
	UFUNCTION() void BackToCharacters();
	UFUNCTION() void HandleProportions(float InValue);
	UPROPERTY(Transient) TObjectPtr<class UCanvasPanel> CustomizePanel;
	UPROPERTY(Transient) TObjectPtr<class UEditableTextBox> Editable_Nickname;
	UPROPERTY(Transient) TArray<TObjectPtr<class USlider>> ProportionSliders;
	UPROPERTY(Transient) TArray<TObjectPtr<class UTextBlock>> ProportionLabels;
	UPROPERTY(Transient) TArray<TObjectPtr<class UButton>> CharacterHitButtons;
	FVector Proportions[4] = {FVector(1.f), FVector(1.f), FVector(1.f), FVector(1.f)};
	bool FocusedCharacter = false;
	void SelectProfession(int32 InProfession);
	void CreatePreview();
	UPROPERTY(Transient) TObjectPtr<class UEditableTextBox> Editable_Username;
	UPROPERTY(Transient) TObjectPtr<class UEditableTextBox> Editable_Password;
	UPROPERTY(Transient) TObjectPtr<class UButton> Btn_Login;
	UPROPERTY(Transient) TObjectPtr<class UButton> Btn_Enter;
	UPROPERTY(Transient) TObjectPtr<class UTextBlock> Txt_Status;
	UPROPERTY(Transient) TObjectPtr<class UTextBlock> Txt_Selection;
	UPROPERTY(Transient) TObjectPtr<class UCanvasPanel> LoginPanel;
	UPROPERTY(Transient) TObjectPtr<class UCanvasPanel> SelectionPanel;
	UPROPERTY(Transient) TArray<TObjectPtr<class UButton>> ProfessionButtons;
	UPROPERTY(Transient) TObjectPtr<class ACameraActor> PreviewCamera;
	UPROPERTY(Transient) TArray<TObjectPtr<class AS1Player>> PreviewPlayers;
	float PendingSeconds = 0.f;
	int32 SelectedProfession = 0;
};
