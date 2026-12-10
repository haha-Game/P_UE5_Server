#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "GameFramework/HUD.h"
#include "DesertHUD.generated.h"

class UCanvasPanel;
class UMapChatWidget;
class UImage;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class UProgressBar;
class UTextBlock;
class UTexture2D;
class US1HealthComponent;
struct FS1PartyMember;

/** Presentation-only slot. Assign a real skill/icon later; no input or combat is bound. */
UCLASS(Blueprintable)

class S1_API UDesertSkillSlotWidget : public UUserWidget
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skill") int32 SlotNumber = 1;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skill") FName SkillId;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skill") TObjectPtr<UTexture2D> IconTexture;
	UFUNCTION(BlueprintCallable, Category = "Skill") void SetSkill(FName InSkillId, UTexture2D* InIcon);
	UFUNCTION(BlueprintCallable, Category = "Skill") void SetCooldown(float InRemaining, float InDuration);

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	UPROPERTY(Transient) TObjectPtr<UImage> Img_Icon;
	UPROPERTY(Transient) TObjectPtr<UImage> Img_Cooldown;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> Txt_Cooldown;
};

/** Example values are local UI data, not authoritative character attributes. */
UCLASS(Blueprintable)

class S1_API UDesertStatusWidget : public UUserWidget
{
	GENERATED_BODY()
public:
	UDesertStatusWidget(const FObjectInitializer& InInitializer);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Status") FText PlayerName;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Status") int32 PlayerLevel = 12;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Status") float Health = 780;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Status") float MaxHealth = 1000;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Status") float Mana = 240;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Status") float MaxMana = 400;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Status") TObjectPtr<UTexture2D> PortraitTexture;
	UFUNCTION(BlueprintCallable, Category = "Status")
	void SetVitals(float InHealth, float InMaxHealth, float InMana, float InMaxMana);
	UFUNCTION(BlueprintCallable, Category = "Status")
	void SetIdentity(FText InName, int32 InLevel, UTexture2D* InPortrait);

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	void RefreshUI();
	bool bPartyRow = false;
	UPROPERTY() TObjectPtr<UMaterialInterface> PortraitMaterial;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> PortraitInstance;
	UPROPERTY(Transient) TObjectPtr<UImage> Img_Portrait;
	UPROPERTY(Transient) TObjectPtr<UProgressBar> Bar_HP;
	UPROPERTY(Transient) TObjectPtr<UProgressBar> Bar_MP;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> Txt_HP;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> Txt_MP;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> Txt_Level;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> Txt_Name;
};

/** A party member row with a clickable portrait. */
UCLASS(Blueprintable)

class S1_API UDesertPartyMemberWidget : public UDesertStatusWidget
{
	GENERATED_BODY()
public:
	UDesertPartyMemberWidget(const FObjectInitializer& ObjectInitializer);
	int64 MemberId = 0;

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;

private:
	UFUNCTION() void HandlePortraitClicked();
	UPROPERTY(Transient) TObjectPtr<class UButton> Btn_Portrait;
};

UCLASS(Blueprintable)

class S1_API UDesertHUDWidget : public UUserWidget
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HUD") bool bShowExampleIcons = true;
	UPROPERTY(Transient) TObjectPtr<UMapChatWidget> ChatWidget;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HUD") TSubclassOf<UDesertStatusWidget> StatusWidgetClass;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HUD")
	TSubclassOf<UDesertSkillSlotWidget> SkillSlotWidgetClass;
	UPROPERTY(EditDefaultsOnly, Category = "HUD|Art") TArray<TObjectPtr<UTexture2D>> ArtResources;
	UDesertHUDWidget(const FObjectInitializer& InInitializer);
	UPROPERTY() TArray<TObjectPtr<UTexture2D>> PartyPortraits;
	UPROPERTY(BlueprintReadOnly, Transient, Category = "HUD") TObjectPtr<UDesertStatusWidget> PlayerStatus;
	UPROPERTY(BlueprintReadOnly, Transient, Category = "HUD") TArray<TObjectPtr<UDesertSkillSlotWidget>> SkillSlots;
	UFUNCTION(BlueprintCallable, Category = "HUD")
	void SetSkillSlot(int32 InSlotNumber, FName InSkillId, UTexture2D* InIcon);
	void SetPartyMembers(const TArray<FS1PartyMember>& InMembers);
	void ShowCombatNotice(const FText& InMessage);
	void PlayDamagePulse(float InDamageFraction = .05f);
	void PlaySandBlindness(float InStrength);
	UPROPERTY(Transient) TArray<TObjectPtr<UDesertPartyMemberWidget>> PartyRows;

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry,
							  const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements, int32 LayerId,
							  const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	UFUNCTION() void HandleTownRespawn();
	UPROPERTY(Transient) TObjectPtr<UCanvasPanel> DeathPanel;
	UPROPERTY(Transient) TObjectPtr<class UButton> RespawnButton;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> RespawnLabel;
	bool ShowingDeath = false;
	float RespawnRetryTime = 0.f;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> Txt_CombatNotice;
	float NoticeRemaining = 0.f;
	float DamagePulseRemaining = 0.f;
	float DamagePulseStrength = 0.f;
	float DamageShakeCooldown = 0.f;
	float SandRemaining = 0.f;
	float SandStrength = 0.f;
	float SandOpacity = 0.f;
	UPROPERTY() TObjectPtr<class UMaterialInterface> SandScreenAsset;
	UPROPERTY(Transient) TObjectPtr<class UMaterialInstanceDynamic> SandScreenMaterial;
	UPROPERTY(Transient) TObjectPtr<UImage> SandScreen;
	void UpdateBossStatus();
	float BossRefreshTime = 0.f;
	UPROPERTY(Transient) TObjectPtr<UCanvasPanel> BossPanel;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> Txt_BossName;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> Txt_BossHealth;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> Txt_BossCast;
	UPROPERTY(Transient) TObjectPtr<UProgressBar> Bar_BossHealth;
	UPROPERTY(Transient) TObjectPtr<UProgressBar> Bar_BossCast;
	TWeakObjectPtr<class ADesertBossEncounter> DisplayedEncounter;
};

UCLASS(Blueprintable)

class S1_API ADesertHUD : public AHUD
{
	GENERATED_BODY()
public:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "HUD") TSubclassOf<UDesertHUDWidget> HUDWidgetClass;
	UPROPERTY(BlueprintReadOnly, Transient, Category = "HUD") TObjectPtr<UDesertHUDWidget> HUDWidget;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	UFUNCTION() void HandlePawnChanged(APawn* InOldPawn, APawn* InNewPawn);
	UFUNCTION() void HandleHealthChanged(float InHealth, float InMaxHealth);
	UPROPERTY(Transient) TObjectPtr<US1HealthComponent> ObservedHealth;
	float PreviousHealth = 0.f;
};
